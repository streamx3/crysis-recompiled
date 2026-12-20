/* lowres.c: is 0x00010000..0x7FFFFFFF (the 32-bit addresses a Windows game uses) this program's own from
   the first line of main, and does anything else ever land there?

   Build variants (macOS; on Linux none of them apply and the probe reserves the range at its first line):
     -DLR_SEGMENT  the program carries a zero-fill segment LR_LOW over 0x00010000..0x7FFFFFFF, which the
                   kernel maps before any other code runs. Link with -Wl,-segaddr,LR_LOW,0x10000; add
                   -Wl,-segprot,LR_LOW,rw-,--- to make it inaccessible until used, like a Windows reserve.
     -DLR_REEXEC   if the loader slid the image (a PIE), run this program again once, in place, with
                   address randomisation off (posix_spawn, POSIX_SPAWN_SETEXEC | _POSIX_SPAWN_DISABLE_ASLR).
     -DLR_DYLIB    no main: a dynamic library that exports lr_main(), loaded by lrstub.c (the stub owns
                   the range).
   Without a segment, whatever is free in the range is reserved (inaccessible) at the first line of main.

   In order: (1) every memory region in the range at the first line; (2) the free parts reserved; (3) the
   10 needed addresses and 127 steps of 16 MiB used in place, and 4 KiB protection; (4) phase A: where the
   image, the loader, the C library, the main stack, thread-local storage, malloc(64), malloc(1 GiB), mmap
   of 64 KiB and 1 GiB without a hint, 3 new threads' stacks, a small library and a 512 MiB library (a
   zero-fill array) land; (5) phase B: 20 modules released and mapped again as a loader would, 3 pieces
   replaced in place, then the same measurements with a new library; (6) phase C: 3 holes released and
   left open on purpose, then the same: what lands in an open hole. After each phase every region in the
   range is classified: own (the segment, or memory this probe mapped there, tags 240/241 on macOS) or
   foreign. Phase C is reported apart: it shows what a runtime must not do.

   Arguments: --map also prints every region of the whole address space at the end. --extra also times what
   a runtime's memory layer does (commit, first touch, decommit of 1000 pieces of 64 KiB; which ways of
   giving memory back zero-fill it) and runs bench.c's mem32 loop on a malloc block and on 0x30000000 by
   absolute 32-bit address, in this thread and in a new one (in the stub build: code in the dylib).
   Libraries: lowres-libA/B/C and lowres-big (.dylib or .so) in the directory of argv[0] or $LOWRES_LIBDIR.
   Last line: RESULT lowres mode=... entry=owned|free|unmappable|taken ... verdict=pass|fail */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#include <libproc.h>
#include <mach-o/dyld.h>
#include <mach-o/dyld_images.h>
#include <mach-o/getsect.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <spawn.h>
#include <sys/sysctl.h>
#ifndef _POSIX_SPAWN_DISABLE_ASLR
#define _POSIX_SPAWN_DISABLE_ASLR 0x0100
#endif
#define LIBEXT ".dylib"
#else
#define LIBEXT ".so"
#endif
#ifdef __linux__
#include <sys/auxv.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#endif
#ifndef MAP_ANON
#define MAP_ANON MAP_ANONYMOUS
#endif

#define LO 0x00010000ull
#define HI 0x80000000ull
#define CHUNK 0x10000ull
#define TAG_MOD 240 /* VM_MEMORY_APPLICATION_SPECIFIC_1: pieces this probe mapped */
#define TAG_RES 241 /* pieces this probe reserved */

#if defined(__APPLE__) && defined(LR_SEGMENT) && !defined(LR_DYLIB)
/* nothing refers to the symbol; -segaddr places the segment */
__asm__(".zerofill LR_LOW,LR_LOW,_lr_low_segment,0x7FFF0000,12");
#endif

#ifdef LR_BIG_TEXT
/* 1 MiB of read-only data in __TEXT: an image larger than the 60 KiB a PIE has below the segment */
__attribute__((used)) static const char lr_big_text[1 << 20] = {1};
#endif

#ifdef __APPLE__
#define ANON_FD(tag) VM_MAKE_TAG(tag)
#else
#define ANON_FD(tag) (-1)
#endif

typedef struct {
    uint64_t start, end;
    int prot, maxprot, tag;
    char name[40];
} Region;

typedef struct {
    uint64_t a, b;
} Span;

#define ENTRY_MAX 128
#define MAXREG 16384
static Region *g_reg;          /* mmap'd after the reservation (a small image matters for -DLR_REEXEC) */
static Span g_holes[8];
static int g_nholes;
static uint64_t g_seg_lo, g_seg_hi; /* LR_LOW where it was loaded, 0 if none */
static _Thread_local int g_tls = 7;
static char g_libdir[1024];
static char g_mode[64];

/* ------------------------------------------------------------------ regions */
#ifdef __linux__
static char g_maps[1 << 20];
#endif

static void base_name(char *dst, size_t n, const char *path) {
    const char *s = strrchr(path, '/');
    snprintf(dst, n, "%s", s ? s + 1 : path);
}

/* the regions that end above lo and start below hi, in address order; no malloc */
static int walk(uint64_t lo, uint64_t hi, Region *out, int max, int *trunc) {
    int n = 0;
    *trunc = 0;
#ifdef __APPLE__
    mach_vm_address_t addr = lo;
    for (;;) {
        mach_vm_size_t size = 0;
        natural_t depth = 0;
        vm_region_submap_info_data_64_t info;
        mach_msg_type_number_t cnt = VM_REGION_SUBMAP_INFO_COUNT_64;
        if (mach_vm_region_recurse(mach_task_self(), &addr, &size, &depth, (vm_region_recurse_info_t)&info, &cnt) !=
            KERN_SUCCESS)
            break;
        if (addr >= hi)
            break;
        if (n == max) {
            *trunc = 1;
            break;
        }
        Region *r = &out[n++];
        r->start = addr;
        r->end = addr + size;
        r->prot = info.protection;
        r->maxprot = info.max_protection;
        r->tag = info.user_tag;
        r->name[0] = 0;
        if (info.is_submap)
            snprintf(r->name, sizeof r->name, "(submap)");
        else {
            /* the file behind this region, if any; proc_regionfilename() would name the next file mapping
               for anonymous memory, so the region's own start is checked */
            struct proc_regionwithpathinfo rp;
            if (proc_pidinfo(getpid(), PROC_PIDREGIONPATHINFO, addr, &rp, sizeof rp) == (int)sizeof rp &&
                rp.prp_prinfo.pri_address == addr && rp.prp_vip.vip_path[0])
                base_name(r->name, sizeof r->name, rp.prp_vip.vip_path);
        }
        if (addr + size < addr)
            break;
        addr += size;
    }
#elif defined(__linux__)
    int fd = open("/proc/self/maps", O_RDONLY);
    ssize_t len = 0, k;
    if (fd < 0)
        return 0;
    while (len < (ssize_t)sizeof g_maps - 1 && (k = read(fd, g_maps + len, sizeof g_maps - 1 - len)) > 0)
        len += k;
    close(fd);
    g_maps[len] = 0;
    for (char *line = g_maps; line && *line;) {
        char *nl = strchr(line, '\n');
        if (nl)
            *nl = 0;
        unsigned long long s, e;
        char perms[8] = "";
        int off = 0;
        if (sscanf(line, "%llx-%llx %7s %*s %*s %*s %n", &s, &e, perms, &off) >= 3 && e > lo && s < hi) {
            if (n == max) {
                *trunc = 1;
                break;
            }
            Region *r = &out[n++];
            r->start = s;
            r->end = e;
            r->prot = (perms[0] == 'r' ? PROT_READ : 0) | (perms[1] == 'w' ? PROT_WRITE : 0) |
                      (perms[2] == 'x' ? PROT_EXEC : 0);
            r->maxprot = 7;
            r->tag = 0;
            r->name[0] = 0;
            if (off > 0 && line[off])
                base_name(r->name, sizeof r->name, line + off);
        }
        line = nl ? nl + 1 : NULL;
    }
#endif
    return n;
}

static void prot_str(char *s, int p) {
    s[0] = (p & PROT_READ) ? 'r' : '-';
    s[1] = (p & PROT_WRITE) ? 'w' : '-';
    s[2] = (p & PROT_EXEC) ? 'x' : '-';
    s[3] = 0;
}

static void print_region(const char *prefix, const Region *r) {
    char p[4], m[4];
    prot_str(p, r->prot);
    prot_str(m, r->maxprot);
    printf("%s 0x%09llx-0x%09llx %s/%s tag=%d%s%s\n", prefix, (unsigned long long)r->start,
           (unsigned long long)r->end, p, m, r->tag, r->name[0] ? " " : "", r->name);
}

static int in_hole(const Region *r) {
    for (int i = 0; i < g_nholes; i++)
        if (r->start < g_holes[i].b && r->end > g_holes[i].a)
            return 1;
    return 0;
}

/* own: the segment, or (after the probe's reservation) memory the probe mapped; never a file mapping
   and never anything in a hole the probe opened */
static int is_own(const Region *r, int at_entry) {
    if (in_hole(r) || r->name[0])
        return 0;
#ifdef __APPLE__
    if (r->tag == TAG_MOD || r->tag == TAG_RES)
        return !at_entry;
    return r->tag == 0 && g_seg_hi && r->start >= g_seg_lo && r->end <= g_seg_hi;
#else
    return !at_entry;
#endif
}

/* foreign regions in [LO,HI) now; prints them with PREFIX */
static int foreign_now(const char *prefix, int *in_holes) {
    int trunc, n = walk(LO, HI, g_reg, MAXREG, &trunc), f = 0;
    char pre[64];
    snprintf(pre, sizeof pre, "foreign.%s:", prefix);
    if (in_holes)
        *in_holes = 0;
    for (int i = 0; i < n; i++)
        if (!is_own(&g_reg[i], 0)) {
            f++;
            if (in_holes && in_hole(&g_reg[i]))
                (*in_holes)++;
            print_region(pre, &g_reg[i]);
        }
    if (trunc)
        printf("foreign.%s: region list truncated at %d\n", prefix, MAXREG);
    return f;
}

/* ------------------------------------------------------------------ mapping */
static int reserve_span(uint64_t a, uint64_t b) {
#ifdef __APPLE__
    vm_address_t x = (vm_address_t)a;
    if (vm_allocate(mach_task_self(), &x, (vm_size_t)(b - a), VM_FLAGS_FIXED | VM_MAKE_TAG(TAG_RES)) != KERN_SUCCESS)
        return 0;
    mprotect((void *)(uintptr_t)a, b - a, PROT_NONE);
    return 1;
#else
    void *p = mmap((void *)(uintptr_t)a, b - a, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE | MAP_FIXED_NOREPLACE,
                   -1, 0);
    if (p == (void *)(uintptr_t)a)
        return 1;
    if (p != MAP_FAILED)
        munmap(p, b - a);
    return 0;
#endif
}

/* map [a,a+len) read-write at exactly a without replacing anything: 1 = the hint was taken, 2 = only a
   fixed request worked, 0 = the address is taken */
static int map_exact(uint64_t a, uint64_t len) {
    void *p = mmap((void *)(uintptr_t)a, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, ANON_FD(TAG_MOD), 0);
    if (p == (void *)(uintptr_t)a)
        return 1;
    if (p != MAP_FAILED)
        munmap(p, len);
#ifdef __APPLE__
    vm_address_t x = (vm_address_t)a;
    if (vm_allocate(mach_task_self(), &x, (vm_size_t)len, VM_FLAGS_FIXED | VM_MAKE_TAG(TAG_MOD)) == KERN_SUCCESS)
        return 2;
#else
    p = mmap((void *)(uintptr_t)a, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == (void *)(uintptr_t)a)
        return 2;
    if (p != MAP_FAILED)
        munmap(p, len);
#endif
    return 0;
}

static sigjmp_buf g_jmp;
static void on_fault(int sig) {
    siglongjmp(g_jmp, sig);
}

/* 1 if a byte can be written at a and read back; a fault is caught */
static int write_ok(uint64_t a) {
    struct sigaction sa, o1, o2;
    volatile int ok = 0;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_fault;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, &o1);
    sigaction(SIGBUS, &sa, &o2);
    if (sigsetjmp(g_jmp, 1) == 0) {
        volatile unsigned char *p = (volatile unsigned char *)(uintptr_t)a;
        *p = 0x5a;
        ok = *p == 0x5a;
    }
    sigaction(SIGSEGV, &o1, NULL);
    sigaction(SIGBUS, &o2, NULL);
    return ok;
}

/* the region at a: its protection, or -1 if nothing is mapped there, -2 if it is not own */
static int own_prot_at(uint64_t a) {
    Region r;
    int trunc;
    if (walk(a, a + 1, &r, 1, &trunc) != 1 || r.start > a)
        return -1;
    if (!is_own(&r, 0))
        return -2;
    return r.prot & 7;
}

/* 1 if all of [a,a+len) is own memory: no gap, nothing foreign. The probe never releases, replaces or
   writes memory that fails this. */
static int span_own(uint64_t a, uint64_t len) {
    Region r[64];
    int trunc, n = walk(a, a + len, r, 64, &trunc);
    uint64_t cur = a;
    for (int i = 0; i < n; i++) {
        if (r[i].start > cur || !is_own(&r[i], 0))
            return 0;
        cur = r[i].end;
        if (cur >= a + len)
            return 1;
    }
    return !trunc && cur >= a + len;
}

/* use [a,a+len) in place: make it writable if it is not, write and read the first and last byte, put
   the protection back. Never touches memory that is not own. */
static int use_in_place(uint64_t a, uint64_t len, char *why, size_t wn) {
    int prot = own_prot_at(a), ok;
    if (prot == -1 || prot == -2 || !span_own(a, len)) {
        snprintf(why, wn, "%s", prot == -1 ? "nothing mapped" : "not own");
        return 0;
    }
    if (!(prot & PROT_WRITE) && mprotect((void *)(uintptr_t)a, len, PROT_READ | PROT_WRITE) != 0) {
        snprintf(why, wn, "mprotect rw errno=%d", errno);
        return 0;
    }
    ok = write_ok(a) && write_ok(a + len - 1);
    if (!(prot & PROT_WRITE))
        mprotect((void *)(uintptr_t)a, len, prot);
    snprintf(why, wn, "%s, was %s", ok ? "ok" : "write faulted", (prot & PROT_WRITE) ? "rw" : "inaccessible");
    return ok;
}

/* 4 KiB protection in place at base (own): make base+0x1000..+0x1fff read-only, expect faults there only */
static const char *prot4k_test(uint64_t base) {
    char why[64];
    if (!use_in_place(base, CHUNK, why, sizeof why))
        return "fail";
    int prot = own_prot_at(base);
    if (mprotect((void *)(uintptr_t)base, CHUNK, PROT_READ | PROT_WRITE) != 0)
        return "fail";
    int r = mprotect((void *)(uintptr_t)(base + 0x1000), 0x1000, PROT_READ);
    int a = write_ok(base), b = write_ok(base + 0x1000), c = write_ok(base + 0x2000);
    printf("prot4k: at 0x%llx mprotect(+0x1000, 4 KiB, READ)=%d, writable +0x0000=%d +0x1000=%d +0x2000=%d (want 1 0 1)\n",
           (unsigned long long)base, r, a, b, c);
    mprotect((void *)(uintptr_t)base, CHUNK, prot >= 0 ? prot : PROT_NONE);
    if (r != 0 || b)
        return "fail";
    return (a && c) ? "ok" : "coarse";
}

/* ------------------------------------------------------------------ where things land */
static int g_low_total;

static void land(const char *phase, const char *what, const void *p, uint64_t len, int *nlow) {
    uint64_t a = (uint64_t)(uintptr_t)p;
    if (!p || p == MAP_FAILED) {
        printf("land.%s.%s: failed\n", phase, what);
        return;
    }
    int low = a < HI && a + (len ? len : 1) > LO;
    if (len > 1)
        printf("land.%s.%s: 0x%llx +0x%llx %s\n", phase, what, (unsigned long long)a, (unsigned long long)len,
               low ? "LOW" : "high");
    else
        printf("land.%s.%s: 0x%llx %s\n", phase, what, (unsigned long long)a, low ? "LOW" : "high");
    if (low) {
        (*nlow)++;
        g_low_total++;
    }
}

typedef struct {
    void *local, *tls, *stack_lo;
    size_t stack_len;
} ThreadInfo;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cv = PTHREAD_COND_INITIALIZER;
static int g_ready, g_release;

static void *thread_fn(void *arg) {
    ThreadInfo *ti = arg;
    volatile int local = 0;
    ti->local = (void *)&local;
    ti->tls = (void *)&g_tls;
    g_tls++;
#ifdef __APPLE__
    ti->stack_len = pthread_get_stacksize_np(pthread_self());
    ti->stack_lo = (char *)pthread_get_stackaddr_np(pthread_self()) - ti->stack_len;
#elif defined(__linux__)
    pthread_attr_t at;
    if (pthread_getattr_np(pthread_self(), &at) == 0) {
        void *sa;
        size_t ss;
        if (pthread_attr_getstack(&at, &sa, &ss) == 0) {
            ti->stack_lo = sa;
            ti->stack_len = ss;
        }
        pthread_attr_destroy(&at);
    }
#endif
    pthread_mutex_lock(&g_mu);
    g_ready++;
    pthread_cond_broadcast(&g_cv);
    while (!g_release)
        pthread_cond_wait(&g_cv, &g_mu);
    pthread_mutex_unlock(&g_mu);
    return NULL;
}

static void *open_lib(const char *name, char *err, size_t en) {
    char path[1200];
    snprintf(path, sizeof path, "%s/%s%s", g_libdir, name, LIBEXT);
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        const char *e = dlerror();
        snprintf(err, en, "%s", e ? e : "?");
    }
    return h;
}

/* allocate everything, print where it landed, check the range for foreign regions, free; returns the
   number of things that landed in the range */
static int measure(const char *P, const char *libname, int big, int *foreign, int *in_holes) {
    int nlow = 0;
    char err[300], what[48];
    void *m64 = malloc(64);
    if (m64) /* gcc 13 warns that land() may read uninitialised bytes otherwise */
        memset(m64, 0, 64);
    land(P, "malloc64", m64, 64, &nlow);
    void *m1g = malloc(1ull << 30);
    land(P, "malloc1g", m1g, 1ull << 30, &nlow);
    void *p64k = mmap(NULL, CHUNK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    land(P, "mmap64k", p64k, CHUNK, &nlow);
    void *p1g = mmap(NULL, 1ull << 30, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    land(P, "mmap1g", p1g, 1ull << 30, &nlow);
    void *ph = mmap((void *)0x20000000, CHUNK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    land(P, "mmap64k_hint_0x20000000", ph, CHUNK, &nlow);

    pthread_t th[3];
    ThreadInfo ti[3];
    int nth = 0;
    memset(ti, 0, sizeof ti);
    g_ready = 0;
    g_release = 0;
    for (int i = 0; i < 3; i++)
        if (pthread_create(&th[i], NULL, thread_fn, &ti[i]) == 0)
            nth++;
        else
            printf("land.%s.thread%d: pthread_create failed\n", P, i + 1);
    pthread_mutex_lock(&g_mu);
    while (g_ready < nth)
        pthread_cond_wait(&g_cv, &g_mu);
    pthread_mutex_unlock(&g_mu);
    for (int i = 0; i < nth; i++) {
        snprintf(what, sizeof what, "thread%d_stack", i + 1);
        land(P, what, ti[i].stack_lo ? ti[i].stack_lo : ti[i].local, ti[i].stack_len, &nlow);
        snprintf(what, sizeof what, "thread%d_tls", i + 1);
        land(P, what, ti[i].tls, 4, &nlow);
    }

    void *h = open_lib(libname, err, sizeof err);
    if (h) {
        int (*fn)(int) = (int (*)(int))dlsym(h, "lr_lib_fn");
        void *(*tl)(void) = (void *(*)(void))dlsym(h, "lr_lib_tls");
        /* the code's own address: dladdr() names the main executable for any address inside its segment */
        if (fn) {
            land(P, "lib_code", (void *)fn, 0, &nlow);
            printf("lib %s: lr_lib_fn(3)=%d\n", libname, fn(3));
        }
        if (tl)
            land(P, "lib_tls", tl(), 4, &nlow);
    } else
        printf("land.%s.lib: dlopen failed: %s\n", P, err);
    if (big) {
        void *hb = open_lib("lowres-big", err, sizeof err);
        if (hb) {
            void *(*st)(void) = (void *(*)(void))dlsym(hb, "lr_big_start");
            unsigned long (*sz)(void) = (unsigned long (*)(void))dlsym(hb, "lr_big_size");
            if (st && sz) {
                volatile char *b = st();
                unsigned long n = sz();
                b[0] = 1;
                b[n - 1] = 1;
                land(P, "lib512m_array", (void *)b, n, &nlow);
                land(P, "lib512m_code", (void *)st, 0, &nlow);
            }
        } else
            printf("land.%s.lib512m: dlopen failed: %s\n", P, err);
    }

    *foreign = foreign_now(P, in_holes);

    pthread_mutex_lock(&g_mu);
    g_release = 1;
    pthread_cond_broadcast(&g_cv);
    pthread_mutex_unlock(&g_mu);
    for (int i = 0; i < nth; i++)
        pthread_join(th[i], NULL);
    free(m1g);
    free(m64);
    if (p64k != MAP_FAILED)
        munmap(p64k, CHUNK);
    if (p1g != MAP_FAILED)
        munmap(p1g, 1ull << 30);
    if (ph != MAP_FAILED)
        munmap(ph, CHUNK);
    return nlow;
}

/* ------------------------------------------------------------------ --extra: the memory layer and absolute addresses */
static double now_s(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* what a runtime's memory layer does with pieces of the range, timed over 1000 pieces of 64 KiB that were
   never touched, and which ways of giving memory back leave zero-filled pages on the next touch */
static void extra_memory_layer(void) {
    const uint64_t base = 0x60000000ull, n = 1000;
    double t0, t[6];
    int fails = 0;
    if (!span_own(base, n * CHUNK)) {
        printf("memlayer: skipped, 0x%llx +%llu x 64 KiB is not all own\n", (unsigned long long)base,
               (unsigned long long)n);
        return;
    }
    int prot0 = own_prot_at(base);
    t0 = now_s();
    for (uint64_t i = 0; i < n; i++)
        fails += mprotect((void *)(uintptr_t)(base + i * CHUNK), CHUNK, PROT_READ | PROT_WRITE) != 0;
    t[0] = now_s() - t0;
    t0 = now_s();
    for (uint64_t i = 0; i < n; i++)
        for (uint64_t p = 0; p < CHUNK; p += 0x1000)
            *(volatile unsigned char *)(uintptr_t)(base + i * CHUNK + p) = 1;
    t[1] = now_s() - t0;
    t0 = now_s();
    for (uint64_t i = 0; i < n; i++)
        fails += mmap((void *)(uintptr_t)(base + i * CHUNK), CHUNK, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_FIXED,
                      ANON_FD(TAG_RES), 0) == MAP_FAILED;
    t[2] = now_s() - t0;
    t0 = now_s();
    for (uint64_t i = 0; i < n; i++)
        fails += mmap((void *)(uintptr_t)(base + i * CHUNK), CHUNK, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANON | MAP_FIXED, ANON_FD(TAG_MOD), 0) == MAP_FAILED;
    t[3] = now_s() - t0;
    t0 = now_s();
    for (uint64_t i = 0; i < n; i++)
        for (uint64_t p = 0; p < CHUNK; p += 0x1000)
            *(volatile unsigned char *)(uintptr_t)(base + i * CHUNK + p) = 2;
    t[4] = now_s() - t0;
    t0 = now_s();
    for (uint64_t i = 0; i < n; i++)
        fails += madvise((void *)(uintptr_t)(base + i * CHUNK), CHUNK, MADV_DONTNEED) != 0;
    t[5] = now_s() - t0;
    printf("memlayer: 1000 pieces of 64 KiB, microseconds per piece: mprotect none->rw (never touched) %.2f, "
           "first touch of its 16 pages %.2f, MAP_FIXED back to none %.2f, MAP_FIXED rw %.2f, touch again %.2f, "
           "madvise DONTNEED %.2f (failures %d)\n",
           t[0] * 1e6 / n, t[1] * 1e6 / n, t[2] * 1e6 / n, t[3] * 1e6 / n, t[4] * 1e6 / n, t[5] * 1e6 / n, fails);

    /* zero fill: fill a piece with 0xAB, give it back one way, count the bytes that are not zero */
    struct {
        const char *name;
        int how;
    } ways[] = {{"mprotect_none_then_rw", 0}, {"madvise_dontneed", 1}, {"madvise_free", 2},
#ifdef MADV_FREE_REUSABLE
                {"madvise_free_reusable", 3},
#endif
                {"mmap_fixed_new", 4}};
    for (size_t w = 0; w < sizeof ways / sizeof ways[0]; w++) {
        unsigned char *p = (unsigned char *)(uintptr_t)(base + w * CHUNK);
        int rc = 0;
        memset(p, 0xAB, CHUNK);
        switch (ways[w].how) {
        case 0:
            rc = mprotect(p, CHUNK, PROT_NONE) || mprotect(p, CHUNK, PROT_READ | PROT_WRITE);
            break;
        case 1:
            rc = madvise(p, CHUNK, MADV_DONTNEED);
            break;
        case 2:
#ifdef MADV_FREE
            rc = madvise(p, CHUNK, MADV_FREE);
#else
            rc = -2;
#endif
            break;
        case 3:
#ifdef MADV_FREE_REUSABLE
            rc = madvise(p, CHUNK, MADV_FREE_REUSABLE);
#endif
            break;
        case 4:
            rc = mmap(p, CHUNK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, ANON_FD(TAG_MOD), 0) ==
                 MAP_FAILED;
            break;
        }
        size_t nz = 0;
        for (size_t i = 0; i < CHUNK; i++)
            nz += p[i] != 0;
#ifdef MADV_FREE_REUSE
        if (ways[w].how == 3)
            madvise(p, CHUNK, MADV_FREE_REUSE);
#endif
        printf("zerofill.%s: %s (%zu of 65536 bytes not zero, rc=%d)\n", ways[w].name, nz ? "KEPT" : "zero", nz, rc);
    }
    /* back to how it was */
    for (uint64_t i = 0; i < n; i++)
        mmap((void *)(uintptr_t)(base + i * CHUNK), CHUNK, prot0 >= 0 ? prot0 : PROT_NONE,
             MAP_PRIVATE | MAP_ANON | MAP_FIXED, ANON_FD(TAG_RES), 0);
}

/* bench.c's mem32 loop: on a malloc block (base + offset) and on the range itself by absolute 32-bit address */
#define MEMBLK (64u << 20)
#define MEM32_N 20000000ull
typedef struct {
    uint32_t eax, ecx, edx, ebx, esp, ebp, esi, edi;
} Regs;
#define MEM32_BODY(M)                                                                                             \
    Regs r;                                                                                                       \
    r.eax = seed;                                                                                                 \
    r.ecx = 0;                                                                                                    \
    r.edx = 0x1000;                                                                                               \
    r.ebx = 0x12345678;                                                                                           \
    r.esp = MEMBLK - 0x1000;                                                                                      \
    r.ebp = r.esp;                                                                                                \
    r.esi = 0x00400000;                                                                                           \
    r.edi = 0x00800000;                                                                                           \
    for (uint64_t i = 0; i < n; i++) {                                                                            \
        r.ecx = M(r.esi + (r.eax & 0xfffc));                                                                      \
        r.edx = r.ecx ^ r.ebx;                                                                                    \
        r.edx += M(r.edi + 8);                                                                                    \
        if ((int32_t)r.edx < (int32_t)r.ecx)                                                                      \
            r.ebx = (r.ebx << 3) | (r.ebx >> 29);                                                                 \
        else                                                                                                      \
            r.ebx ^= r.edx >> 5;                                                                                  \
        M(r.edi + (r.ecx & 0x3ffc)) = r.edx;                                                                      \
        M(r.esp - 4) = r.eax;                                                                                     \
        r.eax = r.eax * 1103515245u + 12345u;                                                                     \
        r.esi += 4;                                                                                               \
        r.esi &= 0x00ffffff;                                                                                      \
    }                                                                                                             \
    return (uint64_t)r.eax ^ ((uint64_t)r.ebx << 32) ^ r.edx;

static uint8_t *g_memblk;
#define M32H(a) (*(uint32_t *)(g_memblk + ((uint32_t)(a) & (MEMBLK - 4))))
/* the game address is the host address: 0x30000000..0x33FFFFFF, zero-extended */
#define M32A(a) (*(uint32_t *)(uintptr_t)(0x30000000u | ((uint32_t)(a) & (MEMBLK - 4))))
__attribute__((noinline)) static uint64_t mem32_heap(uint64_t n, uint32_t seed) {
    MEM32_BODY(M32H)
}
__attribute__((noinline)) static uint64_t mem32_abs(uint64_t n, uint32_t seed) {
    MEM32_BODY(M32A)
}
static double best_of_3(uint64_t (*f)(uint64_t, uint32_t), uint64_t *sum) {
    double best = 1e30;
    for (int r = 0; r < 3; r++) {
        double t0 = now_s();
        *sum ^= f(MEM32_N, 0x9e3779b9u + (uint32_t)r);
        double t = now_s() - t0;
        if (t < best)
            best = t;
    }
    return best * 1e9 / (double)MEM32_N;
}
static double g_thread_ns;
static uint64_t g_thread_sum;
static void *mem32_thread(void *arg) {
    (void)arg;
    g_thread_ns = best_of_3(mem32_abs, &g_thread_sum);
    return NULL;
}
static void extra_mem32(void) {
    const uint64_t a = 0x30000000ull;
    uint64_t s1 = 0, s2 = 0;
    if (!span_own(a, MEMBLK)) {
        printf("mem32: skipped, 0x30000000 +64 MiB is not all own\n");
        return;
    }
    int prot0 = own_prot_at(a);
    g_memblk = calloc(1, MEMBLK);
    if (!g_memblk || mprotect((void *)(uintptr_t)a, MEMBLK, PROT_READ | PROT_WRITE) != 0) {
        printf("mem32: skipped, no memory\n");
        return;
    }
    double h = best_of_3(mem32_heap, &s1), b = best_of_3(mem32_abs, &s2);
    pthread_t th;
    int tok = pthread_create(&th, NULL, mem32_thread, NULL) == 0;
    if (tok)
        pthread_join(th, NULL);
    printf("mem32.heap: %.3f ns per iteration (malloc block, base + offset; checksum %016llx)\n", h,
           (unsigned long long)s1);
    printf("mem32.abs_0x30000000: %.3f ns per iteration (absolute 32-bit addresses; checksum %016llx)\n", b,
           (unsigned long long)s2);
    if (tok)
        printf("mem32.abs_0x30000000_thread: %.3f ns per iteration (the same in a thread created here; checksum "
               "%016llx)\n",
               g_thread_ns, (unsigned long long)g_thread_sum);
    else
        printf("mem32.abs_0x30000000_thread: pthread_create failed\n");
    free(g_memblk);
    mmap((void *)(uintptr_t)a, MEMBLK, prot0 >= 0 ? prot0 : PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_FIXED,
         ANON_FD(TAG_RES), 0);
}

/* ------------------------------------------------------------------ main */
#if defined(__APPLE__) && defined(LR_REEXEC) && !defined(LR_DYLIB)
static int g_reexec_rc = -1; /* -1 not needed, 0 done, >0 posix_spawn's error */
static void maybe_reexec(char **argv) {
    char path[4096];
    uint32_t n = sizeof path;
    posix_spawnattr_t at;
    if (_dyld_get_image_vmaddr_slide(0) == 0 || getenv("LR_REEXEC_DONE"))
        return;
    if (_NSGetExecutablePath(path, &n) != 0 || posix_spawnattr_init(&at) != 0) {
        g_reexec_rc = 999;
        return;
    }
    setenv("LR_REEXEC_DONE", "1", 1);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETEXEC | _POSIX_SPAWN_DISABLE_ASLR);
    g_reexec_rc = posix_spawn(NULL, path, NULL, &at, argv, *_NSGetEnviron()); /* returns only on failure */
}
#endif

#ifdef LR_DYLIB
__attribute__((visibility("default"))) int lr_main(int argc, char **argv);
#else
static
#endif
int lr_main(int argc, char **argv) {
    Region entry[ENTRY_MAX];
    int entry_n, entry_trunc, i;
    volatile int local = 0;
#if defined(__APPLE__) && defined(LR_REEXEC) && !defined(LR_DYLIB)
    maybe_reexec(argv);
#endif
    /* (1) the first thing: what is in the range before this program does anything */
    entry_n = walk(LO, HI, entry, ENTRY_MAX, &entry_trunc);

#ifdef __APPLE__
    {
        unsigned long sz = 0;
        uint8_t *s = getsegmentdata((const struct mach_header_64 *)_dyld_get_image_header(0), "LR_LOW", &sz);
        if (s && sz) {
            g_seg_lo = (uint64_t)(uintptr_t)s;
            g_seg_hi = g_seg_lo + sz;
        }
    }
#endif
    uint64_t covered = 0, foreign_bytes = 0;
    int entry_foreign = 0;
    for (i = 0; i < entry_n; i++) {
        uint64_t a = entry[i].start < LO ? LO : entry[i].start, b = entry[i].end > HI ? HI : entry[i].end;
        if (is_own(&entry[i], 1))
            covered += b - a;
        else {
            entry_foreign++;
            foreign_bytes += b - a;
        }
    }

    /* (2) reserve what is free */
    uint64_t gap_bytes = 0;
    int gaps = 0, gap_fail = 0;
    {
        Region tmp[ENTRY_MAX];
        int trunc, n = walk(LO, HI, tmp, ENTRY_MAX, &trunc);
        uint64_t cur = LO;
        for (i = 0; i <= n && cur < HI; i++) {
            uint64_t next = i < n ? (tmp[i].start < HI ? tmp[i].start : HI) : HI;
            if (next > cur) {
                gaps++;
                if (reserve_span(cur, next))
                    gap_bytes += next - cur;
                else
                    gap_fail++;
            }
            if (i < n && tmp[i].end > cur)
                cur = tmp[i].end;
        }
    }

    setvbuf(stdout, NULL, _IOLBF, 0);
    alarm(120);
    g_reg = mmap(NULL, MAXREG * sizeof(Region), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (g_reg == MAP_FAILED) {
        printf("RESULT lowres failed: no memory for the region list\n");
        return 1;
    }
    {
        const char *d = getenv("LOWRES_LIBDIR");
        if (d && *d)
            snprintf(g_libdir, sizeof g_libdir, "%s", d);
        else {
            snprintf(g_libdir, sizeof g_libdir, "%s", argv[0]);
            char *s = strrchr(g_libdir, '/');
            if (s)
                *s = 0;
            else
                snprintf(g_libdir, sizeof g_libdir, ".");
        }
    }
    snprintf(g_mode, sizeof g_mode, "%s%s%s",
#ifdef LR_DYLIB
             "stub+dylib",
#else
             "program",
#endif
#if defined(__APPLE__) && defined(LR_SEGMENT)
             "+segment",
#else
             "",
#endif
#if defined(__APPLE__) && defined(LR_REEXEC)
             "+reexec"
#else
             ""
#endif
    );
    printf("mode: %s\n", g_mode);
    printf("page: %ld, sizeof(void*): %d\n", sysconf(_SC_PAGESIZE), (int)sizeof(void *));
#ifdef __APPLE__
    {
        int tr = -1;
        size_t tl = sizeof tr;
        if (sysctlbyname("sysctl.proc_translated", &tr, &tl, NULL, 0) != 0)
            tr = -1;
        printf("translated: %d (1 = running under Rosetta 2)\n", tr);
        printf("image slide: 0x%llx\n", (unsigned long long)_dyld_get_image_vmaddr_slide(0));
    }
#endif
#if defined(__APPLE__) && defined(LR_REEXEC) && !defined(LR_DYLIB)
    printf("reexec: %s\n", getenv("LR_REEXEC_DONE") ? "done (this is the second exec)"
                           : g_reexec_rc > 0       ? "posix_spawn failed"
                                                   : "not needed (no slide)");
    if (g_reexec_rc > 0)
        printf("reexec: posix_spawn error %d (%s)\n", g_reexec_rc, strerror(g_reexec_rc));
#endif
    if (g_seg_hi)
        printf("segment LR_LOW: 0x%llx-0x%llx\n", (unsigned long long)g_seg_lo, (unsigned long long)g_seg_hi);
    else
        printf("segment LR_LOW: none\n");
    for (i = 0; i < entry_n; i++)
        print_region(is_own(&entry[i], 1) ? "entry own:" : "entry FOREIGN:", &entry[i]);
    if (entry_trunc)
        printf("entry: region list truncated at %d\n", ENTRY_MAX);
    printf("entry: %d regions in 0x%llx-0x%llx, %d foreign, own 0x%llx bytes, free 0x%llx bytes in %d gaps "
           "(reserved at once: 0x%llx bytes, %d failed)\n",
           entry_n, LO, HI, entry_foreign, (unsigned long long)covered,
           (unsigned long long)(HI - LO - covered - foreign_bytes), gaps, (unsigned long long)gap_bytes, gap_fail);
    /* taken: something else is in the range; unmappable: a free part could not be reserved (for example
       under a 4 GB __PAGEZERO); free: nothing there, reserved at once; owned: the segment covers it */
    const char *entry_state = entry_foreign ? "taken" : gap_fail ? "unmappable" : gaps ? "free" : "owned";

    /* (3) the needed addresses and the sweep, in place */
    static const uint64_t need[10] = {0x00010000, 0x00400000, 0x10000000, 0x20000000, 0x30000000,
                                      0x39000000, 0x60000000, 0x70000000, 0x7FFE0000, 0x7FFF0000};
    int need_ok = 0, sweep_ok = 0, sweep_n = 0;
    char why[80], first_miss[120] = "";
    for (i = 0; i < 10; i++) {
        int ok = use_in_place(need[i], CHUNK, why, sizeof why);
        need_ok += ok;
        printf("addr 0x%08llx: %s %s\n", (unsigned long long)need[i], ok ? "HIT" : "MISS", why);
    }
    for (uint64_t a = 0x01000000; a < HI; a += 0x01000000) {
        int ok = use_in_place(a, CHUNK, why, sizeof why);
        sweep_n++;
        sweep_ok += ok;
        if (!ok && !first_miss[0])
            snprintf(first_miss, sizeof first_miss, "0x%08llx %s", (unsigned long long)a, why);
    }
    printf("sweep: %d/%d of the 16 MiB steps 0x01000000..0x7F000000 usable in place%s%s\n", sweep_ok, sweep_n,
           first_miss[0] ? ", first miss " : "", first_miss);
    const char *prot4k = prot4k_test(0x20000000);
    int extra = 0;
    for (i = 1; i < argc; i++)
        extra |= !strcmp(argv[i], "--extra");
    if (extra) {
        extra_memory_layer();
        extra_mem32();
    }

    /* (4) phase A: where everything lands once the range is reserved */
    int low_start = 0;
    {
        Dl_info di;
        if (dladdr((void *)&lr_main, &di))
            land("start", "image", di.dli_fbase, 0, &low_start);
        land("start", "image_code", (void *)&lr_main, 0, &low_start);
#ifdef __APPLE__
        land("start", "main_executable", _dyld_get_image_header(0), 0, &low_start);
        struct task_dyld_info dinfo;
        mach_msg_type_number_t cnt = TASK_DYLD_INFO_COUNT;
        if (task_info(mach_task_self(), TASK_DYLD_INFO, (task_info_t)&dinfo, &cnt) == KERN_SUCCESS &&
            dinfo.all_image_info_addr) {
            const struct dyld_all_image_infos *ai = (const void *)(uintptr_t)dinfo.all_image_info_addr;
            land("start", "loader", ai->dyldImageLoadAddress, 0, &low_start);
        } else
            printf("land.start.loader: unknown (TASK_DYLD_INFO failed)\n");
#elif defined(__linux__)
        land("start", "loader", (void *)getauxval(AT_BASE), 0, &low_start);
#endif
        void *mf = dlsym(RTLD_DEFAULT, "malloc");
        if (mf && dladdr(mf, &di))
            land("start", "libc", di.dli_fbase, 0, &low_start);
        land("start", "main_stack", (void *)&local, 0, &low_start);
        land("start", "main_tls", (void *)&g_tls, 4, &low_start);
#ifdef __APPLE__
        /* Rosetta's own memory (tags 230-239) and its runtime's file mapping, anywhere */
        int trunc, n = walk(0, ~0ull, g_reg, MAXREG, &trunc), rn = 0;
        uint64_t rlo = 0, flo = 0;
        for (i = 0; i < n; i++) {
            if (g_reg[i].tag >= 230 && g_reg[i].tag <= 239) {
                if (!rn || g_reg[i].start < rlo)
                    rlo = g_reg[i].start;
                rn++;
            }
            if (!strcmp(g_reg[i].name, "runtime") && (!flo || g_reg[i].start < flo))
                flo = g_reg[i].start;
        }
        printf("rosetta: %d regions with tags 230-239 in the whole address space\n", rn);
        if (rn)
            land("start", "rosetta_lowest_tagged", (void *)(uintptr_t)rlo, 0, &low_start);
        if (flo)
            land("start", "rosetta_runtime_file", (void *)(uintptr_t)flo, 0, &low_start);
#endif
    }
    int foreign_a, foreign_b, foreign_c, holes_taken;
    int low_a = measure("A", "lowres-libA", 1, &foreign_a, NULL);

    /* (5) phase B: a loader places 20 modules: release each piece, map it again at the same address */
    uint64_t mods[20][2];
    mods[0][0] = 0x00400000;
    mods[0][1] = 0x00800000; /* the program */
    mods[1][0] = 0x10000000;
    mods[1][1] = 0x01000000;
    for (i = 2; i < 19; i++) {
        mods[i][0] = 0x30000000ull + (uint64_t)(i - 2) * 0x00800000ull;
        mods[i][1] = 0x00100000ull * (uint64_t)(1 + i % 7);
    }
    mods[19][0] = 0x7FFE0000;
    mods[19][1] = 0x00010000; /* Windows' shared page */
    int mods_ok = 0, mods_hint = 0, mods_fixed = 0;
    for (i = 0; i < 20; i++) {
        uint64_t a = mods[i][0], len = mods[i][1];
        int r = span_own(a, len) ? munmap((void *)(uintptr_t)a, len) : -2; /* -2: something else is there */
        int how = r == 0 ? map_exact(a, len) : 0;
        int ok = how && write_ok(a) && write_ok(a + len - 1);
        /* a PE loader's protections: the header read-only, a "code" part read-only, the rest read-write */
        if (ok && mprotect((void *)(uintptr_t)a, 0x1000, PROT_READ) == 0 &&
            mprotect((void *)(uintptr_t)(a + 0x1000), len / 2 - 0x1000, PROT_READ) == 0)
            ok = !write_ok(a) && !write_ok(a + 0x1000) && write_ok(a + len / 2);
        else
            ok = 0;
        mods_ok += ok;
        mods_hint += how == 1;
        mods_fixed += how == 2;
        if (!ok || i == 0 || i == 19)
            printf("module %2d at 0x%08llx +0x%llx: munmap=%d mapped=%s %s\n", i, (unsigned long long)a,
                   (unsigned long long)len, r, how == 1 ? "hint" : how == 2 ? "fixed" : "NO", ok ? "ok" : "FAIL");
    }
    printf("modules: %d/20 released, mapped again at the same address and protected (hint %d, fixed %d)\n",
           mods_ok, mods_hint, mods_fixed);
    /* replace in place, without a gap: MAP_FIXED over own memory, then back to inaccessible */
    int repl_ok = 0;
    for (i = 0; i < 3; i++) {
        uint64_t a = 0x50000000ull + (uint64_t)i * 0x04000000ull, len = 0x00100000;
        if (!span_own(a, len))
            continue;
        void *p = mmap((void *)(uintptr_t)a, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED,
                       ANON_FD(TAG_MOD), 0);
        int ok = p == (void *)(uintptr_t)a && write_ok(a) && write_ok(a + len - 1);
        void *q = mmap((void *)(uintptr_t)a, len, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, ANON_FD(TAG_RES), 0);
        ok = ok && q == (void *)(uintptr_t)a && !write_ok(a);
        repl_ok += ok;
    }
    printf("replace: %d/3 pieces mapped read-write with MAP_FIXED over the reservation and back to inaccessible\n",
           repl_ok);
    int low_b = measure("B", "lowres-libB", 0, &foreign_b, NULL);

    /* (6) phase C: holes left open on purpose (munmap without mapping again) */
    static const uint64_t holes[3][2] = {{0x00010000, 0x003F0000}, {0x01000000, 0x01000000}, {0x40000000, 0x10000000}};
    for (i = 0; i < 3; i++) {
        if (!span_own(holes[i][0], holes[i][1]))
            printf("holes: 0x%08llx not opened: not all own\n", (unsigned long long)holes[i][0]);
        else if (munmap((void *)(uintptr_t)holes[i][0], holes[i][1]) == 0) {
            g_holes[g_nholes].a = holes[i][0];
            g_holes[g_nholes].b = holes[i][0] + holes[i][1];
            g_nholes++;
        }
    }
    printf("holes: %d of 3 opened (0x00010000 +0x3F0000, 0x01000000 +16 MiB, 0x40000000 +256 MiB)\n", g_nholes);
    int low_c = measure("C", "lowres-libC", 0, &foreign_c, &holes_taken);
    for (i = 0; i < g_nholes; i++) { /* close them again: whatever took a piece keeps it */
        Region tmp[64];
        int trunc, n = walk(g_holes[i].a, g_holes[i].b, tmp, 64, &trunc);
        uint64_t cur = g_holes[i].a;
        for (int j = 0; j <= n && cur < g_holes[i].b; j++) {
            uint64_t next = j < n ? (tmp[j].start < g_holes[i].b ? tmp[j].start : g_holes[i].b) : g_holes[i].b;
            if (next > cur)
                reserve_span(cur, next);
            if (j < n && tmp[j].end > cur)
                cur = tmp[j].end;
        }
    }
    g_nholes = 0;

    int want_map = 0;
    for (i = 1; i < argc; i++)
        want_map |= !strcmp(argv[i], "--map");
    if (want_map) {
        int trunc, n = walk(0, ~0ull, g_reg, MAXREG, &trunc);
        printf("map: %d regions in the whole address space%s\n", n, trunc ? " (truncated)" : "");
        for (i = 0; i < n; i++)
            print_region("map:", &g_reg[i]);
    }

    int pass = strcmp(entry_state, "taken") && need_ok == 10 && sweep_ok == sweep_n && low_start == 0 && low_a == 0 &&
               foreign_a == 0 && mods_ok == 20 && repl_ok == 3 && low_b == 0 && foreign_b == 0;
    printf("RESULT lowres mode=%s entry=%s entry_foreign=%d needed=%d/10 sweep=%d/%d prot4k=%s start_low=%d "
           "a_low=%d a_foreign=%d modules=%d/20 replace=%d/3 b_low=%d b_foreign=%d c_low=%d c_in_holes=%d "
           "verdict=%s\n",
           g_mode, entry_state, entry_foreign, need_ok, sweep_ok, sweep_n, prot4k, low_start, low_a, foreign_a,
           mods_ok, repl_ok, low_b, foreign_b, low_c, holes_taken, pass ? "pass" : "fail");
    (void)foreign_c;
    return 0;
}

#ifndef LR_DYLIB
int main(int argc, char **argv) {
    return lr_main(argc, argv);
}
#endif
