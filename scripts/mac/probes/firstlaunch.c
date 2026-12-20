/* firstlaunch.c: the main of the first-launch test programs (step S8 of mac-test.sh).
   The script generates, in the build folder, fl-decl.inc (FL_STAMP, unique per build, and a declaration of
   each code copy's driver) and fl-all.inc (one direct call to every driver), and links this file with N
   copies of code in the style of translated code (gencode.awk). Without -DFL_ALL main calls one function;
   with it, every function once. It prints the time it spent running that code and, under Rosetta 2, the
   size of the translation files (.aot) the process has mapped: a cached translation in use shows as a
   short code time on the second launch, not by the file alone.
     -DFL_SEGMENT  (macOS) the image carries the low-range segment LR_LOW (link with -segaddr/-segprot)
     -DFL_DYLIB    build as the dylib behind lrstub.c: the entry is lr_main(), not main()
   Output: "firstlaunch: <stamp> x=<checksum> ran=<s> low=<1|0|-1>" and "aot: ...". */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#endif
#include "fl-decl.inc"

#if defined(__APPLE__) && defined(FL_SEGMENT) && !defined(FL_DYLIB)
__asm__(".zerofill LR_LOW,LR_LOW,_lr_low_segment,0x7FFF0000,12");
#endif

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

#ifdef __APPLE__
/* bytes mapped from files whose name ends in .aot, how many such files, and the largest file's size */
static void aot_report(void) {
    mach_vm_address_t a = 0;
    unsigned long long mapped = 0, largest = 0;
    int regions = 0;
    for (;;) {
        mach_vm_size_t sz = 0;
        natural_t depth = 0;
        vm_region_submap_info_data_64_t info;
        mach_msg_type_number_t cnt = VM_REGION_SUBMAP_INFO_COUNT_64;
        if (mach_vm_region_recurse(mach_task_self(), &a, &sz, &depth, (vm_region_recurse_info_t)&info, &cnt) !=
            KERN_SUCCESS)
            break;
        struct proc_regionwithpathinfo rp;
        if (!info.is_submap &&
            proc_pidinfo(getpid(), PROC_PIDREGIONPATHINFO, a, &rp, sizeof rp) == (int)sizeof rp &&
            rp.prp_prinfo.pri_address == a) {
            size_t l = strlen(rp.prp_vip.vip_path);
            if (l > 4 && !strcmp(rp.prp_vip.vip_path + l - 4, ".aot")) {
                mapped += sz;
                regions++;
                if ((unsigned long long)rp.prp_vip.vip_vi.vi_stat.vst_size > largest)
                    largest = (unsigned long long)rp.prp_vip.vip_vi.vi_stat.vst_size;
            }
        }
        a += sz;
    }
    printf("aot: regions=%d mapped=%llu largest_file=%llu\n", regions, mapped, largest);
}
#endif

#ifdef FL_DYLIB
__attribute__((visibility("default"))) int lr_main(int argc, char **argv);
int lr_main(int argc, char **argv)
#else
int main(int argc, char **argv)
#endif
{
    (void)argv;
    uint8_t *m = calloc(1, 64u << 20);
    uint32_t x = (uint32_t)argc;
    if (!m)
        return 1;
    double t0 = now();
#ifdef FL_ALL
#include "fl-all.inc"
#else
    x = zzqq0x0(m, x);
#endif
    double t1 = now();
    int low = -1;
#if defined(__APPLE__) && (defined(FL_SEGMENT) || defined(FL_DYLIB))
    /* the low range: this image or the stub owns it (never touched in a plain build) */
    if (mprotect((void *)0x10000, 0x1000, PROT_READ | PROT_WRITE) == 0) {
        *(volatile uint8_t *)0x10000 = 1;
        low = 1;
    } else
        low = 0;
#endif
    printf("firstlaunch: %s x=%u ran=%.6f low=%d\n", FL_STAMP, x, t1 - t0, low);
#ifdef __APPLE__
    aot_report();
#endif
    return 0;
}
