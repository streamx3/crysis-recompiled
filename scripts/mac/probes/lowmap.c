/* lowmap.c: can this process map memory at the 32-bit addresses a Windows game uses?
   Never replaces an existing mapping (no MAP_FIXED); never writes outside its own mappings.
   Last line, always: RESULT lowmap page=<n> hits=<k>/12 sweep=<k>/<n> reserve2g=<ok|fail:code>
   prot4k=<ok|coarse|fail|skipped>

   macOS only, with -DLOWRES_STATIC and -Wl,-segaddr,MACTEST_LOW,0x10000: the program carries a
   zero-fill segment over 0x00010000..0x7FFFFFFF, which the kernel maps when the program starts,
   before any library can take those addresses (how Wine's loader reserved low memory on macOS).
   The probe then checks that the addresses are usable in place, that a piece can be released and
   mapped again, and reports reserve2g=ok-static. */
#define _GNU_SOURCE
#include <errno.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#endif
#ifdef __linux__
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000
#endif
#endif

#define CHUNK 0x10000u /* 64 KiB */

#if defined(__APPLE__) && defined(LOWRES_STATIC)
#define STATIC_MODE 1
#define STATIC_LO 0x00010000u
#define STATIC_HI 0x80000000u
#ifndef MACTEST_NO_ZEROFILL_ASM
/* nothing refers to the symbol: the addresses are used directly (the segment is placed by -segaddr) */
__asm__(".zerofill MACTEST_LOW,MACTEST_LOW,_mactest_low,0x7FFF0000,14");
#endif
#endif

static char g_how[160]; /* how the last attempt went, for the log */

/* Ask for len bytes read-write exactly at addr without replacing anything. Returns 1 on success. */
static int map_at(uintptr_t addr, size_t len, int prot) {
    void *p = mmap((void *)addr, len, prot, MAP_PRIVATE | MAP_ANON, -1, 0);
    char hint[64];
    if (p == (void *)addr) {
        snprintf(g_how, sizeof g_how, "hint=landed");
        return 1;
    }
    if (p == MAP_FAILED)
        snprintf(hint, sizeof hint, "hint=failed errno=%d", errno);
    else {
        snprintf(hint, sizeof hint, "hint=elsewhere %p", p);
        munmap(p, len);
    }
#ifdef __APPLE__
    {
        vm_address_t a = (vm_address_t)addr;
        kern_return_t kr = vm_allocate(mach_task_self(), &a, (vm_size_t)len, VM_FLAGS_FIXED);
        if (kr == KERN_SUCCESS && a == (vm_address_t)addr) {
            if (prot != (PROT_READ | PROT_WRITE))
                mprotect((void *)addr, len, prot);
            snprintf(g_how, sizeof g_how, "%s fixed=vm_allocate ok", hint);
            return 1;
        }
        if (kr == KERN_SUCCESS)
            vm_deallocate(mach_task_self(), a, (vm_size_t)len);
        snprintf(g_how, sizeof g_how, "%s fixed=vm_allocate kr=%d", hint, (int)kr);
        return 0;
    }
#elif defined(__linux__)
    p = mmap((void *)addr, len, prot, MAP_PRIVATE | MAP_ANON | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == (void *)addr) {
        snprintf(g_how, sizeof g_how, "%s fixed=noreplace ok", hint);
        return 1;
    }
    if (p == MAP_FAILED)
        snprintf(g_how, sizeof g_how, "%s fixed=noreplace errno=%d", hint, errno);
    else { /* an old kernel took the flag as a hint */
        snprintf(g_how, sizeof g_how, "%s fixed=noreplace ignored (%p)", hint, p);
        munmap(p, len);
    }
    return 0;
#else
    snprintf(g_how, sizeof g_how, "%s fixed=unsupported", hint);
    return 0;
#endif
}

static void unmap_at(uintptr_t addr, size_t len) {
    munmap((void *)addr, len); /* munmap releases vm_allocate'd memory too */
}

/* map, write and read back one byte, unmap */
static int try_addr(uintptr_t addr) {
    if (!map_at(addr, CHUNK, PROT_READ | PROT_WRITE))
        return 0;
    volatile unsigned char *b = (volatile unsigned char *)addr;
    b[0] = 0x5a;
    b[CHUNK - 1] = 0xa5;
    int ok = b[0] == 0x5a && b[CHUNK - 1] == 0xa5;
    unmap_at(addr, CHUNK);
    if (!ok)
        strncat(g_how, " readback=bad", sizeof g_how - strlen(g_how) - 1);
    return ok;
}

static sigjmp_buf g_jmp;
static void on_fault(int sig) {
    siglongjmp(g_jmp, sig);
}

/* returns 1 if writing to p faulted */
static int write_faults(volatile unsigned char *p) {
    int sig = sigsetjmp(g_jmp, 1);
    if (sig == 0) {
        *p = 1;
        return 0;
    }
    return 1;
}

/* need_map = 0: base is already mapped read-write (a static segment) and stays mapped */
static const char *prot4k_test(uintptr_t base, int need_map) {
    struct sigaction sa, old_segv, old_bus;
    const char *res;
    if (need_map && !map_at(base, CHUNK, PROT_READ | PROT_WRITE)) {
        printf("prot4k: could not map 0x%08lx again (%s)\n", (unsigned long)base, g_how);
        return "fail";
    }
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_fault;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, &old_segv);
    sigaction(SIGBUS, &sa, &old_bus);
    volatile unsigned char *b = (volatile unsigned char *)base;
    /* 1: an unaligned (on a 16 KiB page) 4 KiB piece, 0x1000..0x1fff */
    errno = 0;
    int r1 = mprotect((void *)(base + 0x1000), 0x1000, PROT_READ);
    int e1 = errno;
    printf("prot4k: mprotect(base+0x1000, 0x1000, READ) = %d errno=%d (%s)\n", r1, r1 ? e1 : 0,
           r1 ? strerror(e1) : "ok");
    if (r1 == 0) {
        int f_prev = write_faults(b + 0x0000);
        int f_this = write_faults(b + 0x1000);
        int f_next = write_faults(b + 0x2000);
        printf("prot4k: write faults: base+0x0000=%d base+0x1000=%d base+0x2000=%d (want 0 1 0)\n", f_prev,
               f_this, f_next);
        if (!f_this)
            res = "fail";
        else if (f_prev || f_next)
            res = "coarse";
        else
            res = "ok";
    } else {
        /* 2: the first 4 KiB of the (aligned) mapping */
        errno = 0;
        int r2 = mprotect((void *)base, 0x1000, PROT_READ);
        int e2 = errno;
        printf("prot4k: mprotect(base, 0x1000, READ) = %d errno=%d (%s)\n", r2, r2 ? e2 : 0,
               r2 ? strerror(e2) : "ok");
        if (r2 != 0)
            res = "fail";
        else {
            int f_this = write_faults(b + 0x0000);
            int f_next = write_faults(b + 0x1000);
            printf("prot4k: write faults: base+0x0000=%d base+0x1000=%d (want 1 0)\n", f_this, f_next);
            /* even if the aligned piece works exactly, an unaligned 4 KiB piece cannot be
               protected: page granularity is coarser than 4 KiB */
            res = f_this ? "coarse" : "fail";
        }
    }
    mprotect((void *)base, CHUNK, PROT_READ | PROT_WRITE);
    sigaction(SIGSEGV, &old_segv, NULL);
    sigaction(SIGBUS, &old_bus, NULL);
    if (need_map)
        unmap_at(base, CHUNK);
    return res;
}

/* reserve [lo, hi) inaccessible without replacing anything, report, release */
static void reserve_range(uintptr_t lo, uintptr_t hi, char *res, size_t rlen) {
    size_t len = hi - lo;
#ifdef __APPLE__
    vm_address_t a = (vm_address_t)lo;
    kern_return_t kr = vm_allocate(mach_task_self(), &a, (vm_size_t)len, VM_FLAGS_FIXED);
    if (kr == KERN_SUCCESS) {
        mprotect((void *)lo, len, PROT_NONE);
        snprintf(res, rlen, "ok");
        vm_deallocate(mach_task_self(), a, (vm_size_t)len);
    } else
        snprintf(res, rlen, "fail:kr=%d", (int)kr);
#elif defined(__linux__)
    void *p = mmap((void *)lo, len, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == (void *)lo) {
        snprintf(res, rlen, "ok");
        munmap(p, len);
    } else if (p == MAP_FAILED)
        snprintf(res, rlen, "fail:errno=%d", errno);
    else {
        snprintf(res, rlen, "fail:elsewhere");
        munmap(p, len);
    }
#else
    (void)len;
    snprintf(res, rlen, "fail:unsupported");
#endif
}

#ifdef STATIC_MODE
/* write one byte at addr and read it back; 0 if the write faults (handlers must be installed) */
static int touch_ok(uintptr_t addr) {
    volatile unsigned char *b = (volatile unsigned char *)addr;
    if (write_faults(b))
        return 0;
    return *b == 1;
}

/* The low 2 GB is this program's own zero-fill segment: test it in place. Prints the RESULT line. */
static void static_mode(long page, const uintptr_t *addrs) {
    struct sigaction sa, old_segv, old_bus;
    int hits = 0, low_hits = 0, low_n = 0, sweep_ok = 0, sweep_n = 0;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_fault;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, &old_segv);
    sigaction(SIGBUS, &sa, &old_bus);
    printf("static: zero-fill segment MACTEST_LOW expected at 0x%08lx..0x%08lx\n", (unsigned long)STATIC_LO,
           (unsigned long)(STATIC_HI - 1));
    for (int i = 0; i < 12; i++) {
        int ok;
        if (addrs[i] >= STATIC_LO && addrs[i] < STATIC_HI) {
            low_n++;
            ok = touch_ok(addrs[i]) && touch_ok(addrs[i] + CHUNK - 1);
            low_hits += ok;
            printf("addr 0x%08lx: %s static-segment%s\n", (unsigned long)addrs[i], ok ? "HIT" : "MISS",
                   ok ? "" : " (write faulted: the segment is not there)");
        } else {
            ok = try_addr(addrs[i]);
            printf("addr 0x%08lx: %s %s\n", (unsigned long)addrs[i], ok ? "HIT" : "MISS", g_how);
        }
        hits += ok;
    }
    for (uintptr_t a = 0x01000000u; a < STATIC_HI; a += 0x01000000u) {
        sweep_n++;
        sweep_ok += touch_ok(a);
    }
    printf("sweep: %d/%d of the 16 MiB steps 0x01000000..0x7F000000 writable inside the static segment\n",
           sweep_ok, sweep_n);

    /* release one piece and map it again, as a loader does when it places a module */
    int remap_ok = 0;
    {
        uintptr_t a = 0x30000000u;
        int r = munmap((void *)a, CHUNK);
        int e = r ? errno : 0;
        int faults_after = r == 0 ? write_faults((volatile unsigned char *)a) : -1;
        int m = r == 0 ? map_at(a, CHUNK, PROT_READ | PROT_WRITE) : 0;
        int t = m ? touch_ok(a) : 0;
        remap_ok = r == 0 && faults_after == 1 && m && t;
        printf("static_remap 0x%08lx: munmap=%d errno=%d, write faults after release=%d (want 1), map again=%d (%s), "
               "writable=%d: %s\n",
               (unsigned long)a, r, e, faults_after, m, m ? g_how : (r == 0 ? g_how : "not tried"), t,
               remap_ok ? "ok" : "fail");
    }
    /* make one piece inaccessible and accessible again in place */
    {
        uintptr_t a = 0x39000000u;
        int r1 = mprotect((void *)a, CHUNK, PROT_NONE);
        int f = r1 == 0 ? write_faults((volatile unsigned char *)a) : -1;
        int r2 = mprotect((void *)a, CHUNK, PROT_READ | PROT_WRITE);
        int t = r2 == 0 ? touch_ok(a) : 0;
        printf("static_protect 0x%08lx: PROT_NONE=%d, write faults=%d (want 1), back to RW=%d, writable=%d\n",
               (unsigned long)a, r1, f, r2, t);
    }
    sigaction(SIGSEGV, &old_segv, NULL);
    sigaction(SIGBUS, &old_bus, NULL);

    printf("prot4k: testing in place at 0x20000000\n");
    const char *prot4k = prot4k_test(0x20000000u, 0);
    int all = low_hits == low_n && sweep_ok == sweep_n && remap_ok;
    printf("reserve_game 0x00400000..0x7fff0000 static segment: %s\n", all ? "ok" : "fail");
    printf("RESULT lowmap page=%ld hits=%d/12 sweep=%d/%d reserve2g=%s prot4k=%s\n", page, hits, sweep_ok,
           sweep_n, all ? "ok-static" : "fail:static", prot4k);
}
#endif

int main(void) {
    static const uintptr_t addrs[12] = {0x00010000u, 0x00400000u, 0x10000000u, 0x20000000u,
                                        0x30000000u, 0x39000000u, 0x60000000u, 0x70000000u,
                                        0x7FFE0000u, 0x80000000u, 0xC0000000u, 0xFFFF0000u};
    alarm(60);
    setvbuf(stdout, NULL, _IOLBF, 0);
    long page = sysconf(_SC_PAGESIZE);
    printf("page: %ld\n", page);
    printf("sizeof(void*): %d\n", (int)sizeof(void *));
    {
        int local = 0;
        void *heap = malloc(64);
        printf("code_near: 0x%lx (main), stack_near: 0x%lx, heap_near: 0x%lx\n", (unsigned long)(uintptr_t)&main,
               (unsigned long)(uintptr_t)&local, (unsigned long)(uintptr_t)heap);
        free(heap);
    }

#ifdef STATIC_MODE
    static_mode(page, addrs);
    return 0;
#endif

    int hits = 0;
    uintptr_t first_low = 0;
    for (int i = 0; i < 12; i++) {
        int ok = try_addr(addrs[i]);
        printf("addr 0x%08lx: %s %s\n", (unsigned long)addrs[i], ok ? "HIT" : "MISS", g_how);
        if (ok) {
            hits++;
            if (!first_low && addrs[i] < 0x80000000u)
                first_low = addrs[i];
        }
    }

    int sweep_ok = 0, sweep_n = 0;
    uintptr_t run_start = 0, run_end = 0;
    int in_run = 0;
    char first_miss[200] = "";
    for (uintptr_t a = 0x01000000u; a <= 0xFF000000u; a += 0x01000000u) {
        int ok = try_addr(a);
        sweep_n++;
        if (ok) {
            sweep_ok++;
            if (!first_low && a < 0x80000000u)
                first_low = a;
            if (!in_run) {
                run_start = a;
                in_run = 1;
            }
            run_end = a + 0x01000000u;
        } else {
            if (!first_miss[0])
                snprintf(first_miss, sizeof first_miss, "0x%08lx %s", (unsigned long)a, g_how);
            if (in_run) {
                printf("mappable: 0x%08lx-0x%08lx\n", (unsigned long)run_start, (unsigned long)(run_end - 1));
                in_run = 0;
            }
        }
    }
    if (in_run)
        printf("mappable: 0x%08lx-0x%08lx\n", (unsigned long)run_start, (unsigned long)(run_end - 1));
    printf("sweep: %d/%d of the 16 MiB steps 0x01000000..0xFF000000 mappable\n", sweep_ok, sweep_n);
    if (first_miss[0])
        printf("sweep first miss: %s\n", first_miss);

    /* the whole low 2 GB at once, inaccessible (a reservation); then the range the game's modules
       and Windows' shared page need, in case this program's own image or libraries sit below
       0x00400000 (code_near above shows where the program itself was put) */
    char reserve[32], reserve_game[32];
    reserve_range(0x00010000u, 0x7FFF0000u, reserve, sizeof reserve);
    printf("reserve 0x00010000..0x7fff0000 PROT_NONE: %s\n", reserve);
    reserve_range(0x00400000u, 0x7FFF0000u, reserve_game, sizeof reserve_game);
    printf("reserve_game 0x00400000..0x7fff0000 PROT_NONE: %s\n", reserve_game);

    const char *prot4k = "skipped";
    if (first_low) {
        printf("prot4k: testing at 0x%08lx\n", (unsigned long)first_low);
        prot4k = prot4k_test(first_low, 1);
    } else
        printf("prot4k: skipped, no low address could be mapped\n");

    printf("RESULT lowmap page=%ld hits=%d/12 sweep=%d/%d reserve2g=%s prot4k=%s\n", page, hits, sweep_ok,
           sweep_n, reserve, prot4k);
    return 0;
}
