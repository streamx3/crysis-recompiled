/* lrhost.c: runs a graphics probe in the process shape the game will have on the Mac.
 *
 * Part of the Mac graphics probe (scripts/mac/gfx, see README.md there). No game code.
 * UNTESTED on macOS: written and run on Linux x86-64 only.
 *
 * The game's program on the Mac is a small x86-64 stub that owns 0x00010000..0x7FFFFFFF before any other code
 * runs, and loads the real program as a dynamic library (the recipe of scripts/mac/probes/lrstub.c, measured in
 * docs/experiments/2026-12-mac-test-2.md). This file is such a stub for the probes:
 *
 *   - macOS: a zero-fill segment LR_LOW over 0x00010000..0x7FFFFFFF (link flags in build-mac.sh, the same as the
 *     second Mac test's stub); Linux: the same range reserved with PROT_NONE as the first thing in main.
 *   - it loads "<its own path>.dylib" (macOS) or "<its own path>.so" (Linux), for example bin/vkcaps-lr-x86_64
 *     loads bin/vkcaps-lr-x86_64.dylib, and calls the library's lr_main(argc, argv);
 *   - before that it stores lr_scan() in the library's variable lr_scan_hook. The probes (built with -DLR_DYLIB)
 *     call it at fixed points: entry, after_device, after_frames (d3d9probe), end.
 *
 * lr_scan(WHERE) prints KEY=VALUE lines:
 *   LR.WHERE.low_foreign=N          regions in 0x00010000..0x7FFFFFFF that are not the stub's own reservation
 *                                   (0 is the good answer: nothing the system, the driver or the frameworks
 *                                   mapped landed in the game's range)
 *   LR.WHERE.foreign.K=0x..-0x.. prot/maxprot tag=T name   each such region (at most 32 are listed)
 *   LR.WHERE.below4g=N              regions in 0x80000000..0xFFFFFFFF: host memory that now sits below 4 GB
 *                                   (on Linux host memory is normally above 4 GB; code that tells guest from
 *                                   host pointers by "fits in 32 bits" would misjudge these)
 *   LR.WHERE.signals=...            signals with a handler that is not the default: "N:handler" or "N:ignore"
 *                                   (a driver or framework that takes SIGUSR1, SIGSEGV or SIGBUS matters to the
 *                                   runtime, which uses them)
 * and at start: LR.reserve=..., LR.load=ok|fail ..., LR.load_ms= (on the Mac this includes Rosetta translating
 * the library on its first launch).
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libproc.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
__asm__(".zerofill LR_LOW,LR_LOW,_lr_low_segment,0x7FFF0000,12");
#define LIBEXT ".dylib"
#else
#define LIBEXT ".so"
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#endif
#ifndef MAP_ANON
#define MAP_ANON MAP_ANONYMOUS
#endif

#define LO 0x00010000ull
#define HI 0x80000000ull
#define TOP4G 0x100000000ull

typedef struct {
    uint64_t start, end;
    int prot, maxprot, tag;
    char name[40];
} Region;

#define MAXREG 4096
static Region g_reg[MAXREG];
static uint64_t g_own_lo, g_own_hi; /* the stub's own reservation */
#ifdef __linux__
static char g_maps[1 << 20];
#endif

static void base_name(char *dst, size_t n, const char *path) {
    const char *s = strrchr(path, '/');
    snprintf(dst, n, "%s", s ? s + 1 : path);
}

/* the regions that end above lo and start below hi, in address order (the walk of scripts/mac/probes/lowres.c) */
static int walk(uint64_t lo, uint64_t hi, Region *out, int max) {
    int n = 0;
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
        if (addr >= hi || n == max)
            break;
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
            if (n == max)
                break;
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

/* own: inside the stub's reservation, no file behind it, no access (the reservation is never used by a probe) */
static int is_own(const Region *r) {
    return g_own_hi && r->start >= g_own_lo && r->end <= g_own_hi && !r->name[0] && r->prot == 0;
}

static void lr_scan(const char *where) {
    int n = walk(LO, HI, g_reg, MAXREG), foreign = 0, listed = 0;
    for (int i = 0; i < n; i++) {
        if (is_own(&g_reg[i]))
            continue;
        foreign++;
        if (listed < 32) {
            char p[4], m[4];
            prot_str(p, g_reg[i].prot);
            prot_str(m, g_reg[i].maxprot);
            printf("LR.%s.foreign.%d=0x%09llx-0x%09llx %s/%s tag=%d%s%s\n", where, listed,
                   (unsigned long long)g_reg[i].start, (unsigned long long)g_reg[i].end, p, m, g_reg[i].tag,
                   g_reg[i].name[0] ? " " : "", g_reg[i].name);
            listed++;
        }
    }
    printf("LR.%s.low_foreign=%d\n", where, foreign);
    printf("LR.%s.below4g=%d\n", where, walk(HI, TOP4G, g_reg, MAXREG));
    char sig[512];
    size_t o = 0;
    sig[0] = 0;
    for (int s = 1; s < 32 && o < sizeof sig - 16; s++) {
        struct sigaction sa;
        if (sigaction(s, NULL, &sa) != 0)
            continue;
        int info = (sa.sa_flags & SA_SIGINFO) != 0;
        if (!info && sa.sa_handler == SIG_DFL)
            continue;
        o += (size_t)snprintf(sig + o, sizeof sig - o, "%s%d:%s", o ? " " : "", s,
                              !info && sa.sa_handler == SIG_IGN ? "ignore" : "handler");
    }
    printf("LR.%s.signals=%s\n", where, o ? sig : "none");
    fflush(stdout);
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

int main(int argc, char **argv) {
    char path[4096];
#ifdef __APPLE__
    {
        unsigned long sz = 0;
        uint8_t *s = getsegmentdata((const struct mach_header_64 *)_dyld_get_image_header(0), "LR_LOW", &sz);
        if (s && sz) {
            g_own_lo = (uint64_t)(uintptr_t)s;
            g_own_hi = g_own_lo + sz;
        }
    }
#else
    {
        void *p = mmap((void *)(uintptr_t)LO, HI - LO, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE | MAP_FIXED_NOREPLACE,
                       -1, 0);
        if (p == (void *)(uintptr_t)LO) {
            g_own_lo = LO;
            g_own_hi = HI;
        } else if (p != MAP_FAILED)
            munmap(p, HI - LO);
    }
#endif
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (g_own_hi)
        printf("LR.reserve=0x%09llx-0x%09llx\n", (unsigned long long)g_own_lo, (unsigned long long)g_own_hi);
    else
        printf("LR.reserve=none (the segment is missing or the range was taken; every region there counts as foreign)\n");
#ifdef __APPLE__
    uint32_t n = sizeof path - 8;
    if (_NSGetExecutablePath(path, &n) != 0)
        snprintf(path, sizeof path, "%s", argv[0]);
#else
    ssize_t k = readlink("/proc/self/exe", path, sizeof path - 8);
    if (k > 0)
        path[k] = 0;
    else
        snprintf(path, sizeof path, "%s", argv[0]);
#endif
    strncat(path, LIBEXT, sizeof path - strlen(path) - 1);
    double t0 = now_ms();
    void *h = dlopen(path, RTLD_NOW | RTLD_GLOBAL);
    double t1 = now_ms();
    if (!h) {
        const char *e = dlerror();
        printf("LR.load=fail %s\n", e ? e : "?");
        printf("RESULT lrhost could not load the probe library\n");
        return 2;
    }
    printf("LR.load=ok %s\n", strrchr(path, '/') ? strrchr(path, '/') + 1 : path);
    printf("LR.load_ms=%.1f\n", t1 - t0);
    void (**hook)(const char *) = (void (**)(const char *))dlsym(h, "lr_scan_hook");
    int (*m)(int, char **) = (int (*)(int, char **))dlsym(h, "lr_main");
    printf("LR.hook=%s\n", hook ? "yes" : "no (the library was built without -DLR_DYLIB)");
    if (!m) {
        printf("RESULT lrhost: no lr_main in the library\n");
        return 2;
    }
    if (hook)
        *hook = lr_scan;
    return m(argc, argv);
}
