# mac-test summary

Verdicts (KEY=VALUE, one per line):

```text
LOWMEM_ARM64_NATIVE=no
LOWMEM_ARM64_RESERVED=no
LOWMEM_X86_64_ROSETTA=partial
LOWMEM_X86_64_ROSETTA_RESERVED=partial
PROT4K_ARM64=skipped
PROT4K_X86_64_ROSETTA=ok
FP_BASIC_DIFF=0
FP_PC_DIFF=0
FP_RC_DIFF=0
FP_SW_DIFF=0
FP_TRANS_DIFF=3
FP_DIFF=3
FP_LINES=212
SSE_DIFF=0
SSE_MXCSR_DIFF=0
SSE_APPROX_DIFF=3
AVX2_DIFF=not-run
ROSETTA_INSTALLED=yes
BENCH_RATIO_int=1.23
BENCH_RATIO_double=1.80
BENCH_RATIO_longdouble=64.81
BENCH_RATIO_mem32=1.25
BENCH_RATIO_call=1.69
BENCH_RATIO_atomic=1.00
BENCH_RATIO_sse_neon=0.98
BENCH_X87_OVER_SSE2_ld_st_f32=30.09
BENCH_X87_OVER_SSE2_ld_st_f64=227.88
BENCH_X87_OVER_SSE2_add=21.78
BENCH_X87_OVER_SSE2_mul=17.46
BENCH_X87_OVER_SSE2_xch=11.36
BENCH_X87_OVER_SSE2_comi=32.15
BENCH_X87_OVER_SSE2_ild_ist_i32=53.94
LOWRES_RECIPE=pass (pass=20/20 distinct_results=1)
LOWRES_FALLBACK=pass (pass=20/20 distinct_results=1)
LAUNCH_HELLO_FIRST=0.312
LAUNCH_RECIPE_80_ALL_FIRST=5.219
LAUNCH_RECIPE_80_ALL_SECOND=0.082
LAUNCH_RECIPE_200_ALL_FIRST=12.413
LAUNCH_RECIPE_200_ALL_SECOND=0.195
TOOLKIT_SYNTAX_arm64=ok=1 failed=38 skipped=0
TOOLKIT_SYNTAX_x86_64=ok=13 failed=26 skipped=0
TOOLKIT_PORT_x86_64=ok=30 failed=9 errors=16
OS=macos
HW_ARCH=arm64
STAMP=20261220-145643
MACTEST_VERSION=2
RUN_SECONDS=145
```

## S0 system

The host, its compiler and the tools a later port could use.

```text
MACTEST_VERSION=2
OS=macos
HW_ARCH=arm64
UNAME_M=arm64
UNAME_SR=Darwin 27.3.0
NO_DOWNLOAD=0
MACOS_VERSION=27.3
MACOS_BUILD=26C62
CPU=Apple M1 Pro
MEM_GB=32
CORES_PHYSICAL=8
CORES_LOGICAL=8
CORES_PERF=6
CORES_EFFICIENCY=2
PAGESIZE=16384
SHELL_TRANSLATED=0
HW_OPTIONAL_ARM64=1
CLT_INSTALLED=1
CLT_PATH=/Applications/Xcode.app/Contents/Developer
DISPLAY_LINES=Chipset Model: Apple M1 Pro;Metal Support: Metal 4;Resolution: 5120 x 2880 (5K/UHD+ - Ultra High Definition Plus)
GETCONF_PAGESIZE=16384
HAVE_CC=1
CC=clang
ARCHES=arm64 x86_64
CC_VERSION=Apple clang version 21.0.0 (clang-2100.5.3.3)
ROSETTA_FILE=present
ROSETTA_RUN_RC=0
ROSETTA_RUN_OUTPUT=hello from x86_64
ROSETTA_INSTALLED=yes
TOOL_BREW=yes Homebrew 7.0.21-188-g72d3935
TOOL_CMAKE=yes cmake version 4.5.1
TOOL_NINJA=yes 1.13.2
TOOL_PKG_CONFIG=yes 3.0.11
TOOL_PYTHON3=yes Python 3.15.3
TOOL_GIT=yes git version 2.56.1
LIB_SDL3=yes 3.4.22
LIB_SDL2=yes 2.32.76
TOOL_VULKANINFO=no
LIB_MOLTENVK=yes (brew)
APP_CROSSOVER=no
APP_WHISKY=no
TOOL_WINE=no
TOOL_WINE64=no
TOOL_GAMEPORTINGTOOLKIT=no
STEP_SECONDS=1
```

## S1 low memory (lowmap.c)

Can the game's 32-bit addresses (0x00400000-0x7FFE0000) be mapped as they are: yes means all 8 needed addresses and the whole low 2 GB reservation worked.
A partial verdict with RESERVE_GAME=ok means only the area below 0x00400000 was taken, for example by the probe's own image (IMAGE shows where it was put).
The _RESERVED verdicts are for the variant whose own zero-fill segment covers 0x00010000-0x7FFFFFFF from the start: yes means that range was usable in place and a piece could be released and mapped again.

```text
LOWMAP_ARM64_DEFAULT_FLAGS=-arch arm64 
LOWMAP_ARM64_DEFAULT_LINK=0
LOWMAP_ARM64_DEFAULT_PAGEZERO=0x0000000100000000
LOWMAP_ARM64_DEFAULT_TEXT_VMADDR=0x0000000100000000
LOWMAP_ARM64_DEFAULT_RUN=0
LOWMAP_ARM64_DEFAULT_RESULT=RESULT lowmap page=16384 hits=0/12 sweep=0/255 reserve2g=fail:kr=1 prot4k=skipped
LOWMAP_ARM64_DEFAULT_RESERVE_GAME=fail:kr=1
LOWMAP_ARM64_DEFAULT_IMAGE=code_near: 0x100ab4548 (main), stack_near: 0x16f34a660, heap_near: 0x10103d2b0
LOWMAP_ARM64_DEFAULT_NEED=0/8
LOWMAP_ARM64_PZ4000_FLAGS=-arch arm64 -Wl,-pagezero_size,0x4000
LOWMAP_ARM64_PZ4000_LINK=0
LOWMAP_ARM64_PZ4000_PAGEZERO=0x0000000000004000
LOWMAP_ARM64_PZ4000_TEXT_VMADDR=0x0000000000004000
LOWMAP_ARM64_PZ4000_RUN=signal 9 (KILL: killed by the kernel, the watchdog or code signing)
LOWMAP_ARM64_PZ4000_RESULT=none
LOWMAP_ARM64_PZ4000_OUTPUT=
LOWMAP_ARM64_PZ4000_RESERVE_GAME=
LOWMAP_ARM64_PZ4000_IMAGE=
LOWMAP_ARM64_PZ4000_NEED=0/8
LOWMAP_ARM64_PZ1000_FLAGS=-arch arm64 -Wl,-pagezero_size,0x1000
LOWMAP_ARM64_PZ1000_LINK=0
LOWMAP_ARM64_PZ1000_PAGEZERO=0x0000000000004000
LOWMAP_ARM64_PZ1000_TEXT_VMADDR=0x0000000000004000
LOWMAP_ARM64_PZ1000_RUN=signal 9 (KILL: killed by the kernel, the watchdog or code signing)
LOWMAP_ARM64_PZ1000_RESULT=none
LOWMAP_ARM64_PZ1000_OUTPUT=
LOWMAP_ARM64_PZ1000_RESERVE_GAME=
LOWMAP_ARM64_PZ1000_IMAGE=
LOWMAP_ARM64_PZ1000_NEED=0/8
LOWMAP_ARM64_PZ10000_FLAGS=-arch arm64 -Wl,-pagezero_size,0x10000
LOWMAP_ARM64_PZ10000_LINK=0
LOWMAP_ARM64_PZ10000_PAGEZERO=0x0000000000010000
LOWMAP_ARM64_PZ10000_TEXT_VMADDR=0x0000000000010000
LOWMAP_ARM64_PZ10000_RUN=signal 9 (KILL: killed by the kernel, the watchdog or code signing)
LOWMAP_ARM64_PZ10000_RESULT=none
LOWMAP_ARM64_PZ10000_OUTPUT=
LOWMAP_ARM64_PZ10000_RESERVE_GAME=
LOWMAP_ARM64_PZ10000_IMAGE=
LOWMAP_ARM64_PZ10000_NEED=0/8
LOWMAP_ARM64_PZ4000_HIGH_FLAGS=-arch arm64 -Wl,-pagezero_size,0x4000 -Wl,-image_base,0x100000000
LOWMAP_ARM64_PZ4000_HIGH_LINK=0
LOWMAP_ARM64_PZ4000_HIGH_PAGEZERO=0x0000000000004000
LOWMAP_ARM64_PZ4000_HIGH_TEXT_VMADDR=0x0000000000004000
LOWMAP_ARM64_PZ4000_HIGH_RUN=signal 9 (KILL: killed by the kernel, the watchdog or code signing)
LOWMAP_ARM64_PZ4000_HIGH_RESULT=none
LOWMAP_ARM64_PZ4000_HIGH_OUTPUT=
LOWMAP_ARM64_PZ4000_HIGH_RESERVE_GAME=
LOWMAP_ARM64_PZ4000_HIGH_IMAGE=
LOWMAP_ARM64_PZ4000_HIGH_NEED=0/8
LOWMAP_ARM64_PZ4000_RESERVE_FLAGS=-arch arm64 -DLOWRES_STATIC -Wl,-pagezero_size,0x4000 -Wl,-image_base,0x100000000 -Wl,-segaddr,MACTEST_LOW,0x10000
LOWMAP_ARM64_PZ4000_RESERVE_LINK=0
LOWMAP_ARM64_PZ4000_RESERVE_PAGEZERO=0x0000000000004000
LOWMAP_ARM64_PZ4000_RESERVE_TEXT_VMADDR=0x0000000000004000
LOWMAP_ARM64_PZ4000_RESERVE_RUN=signal 9 (KILL: killed by the kernel, the watchdog or code signing)
LOWMAP_ARM64_PZ4000_RESERVE_RESULT=none
LOWMAP_ARM64_PZ4000_RESERVE_OUTPUT=
LOWMAP_ARM64_PZ4000_RESERVE_RESERVE_GAME=
LOWMAP_ARM64_PZ4000_RESERVE_IMAGE=
LOWMAP_ARM64_PZ4000_RESERVE_NEED=0/8
LOWMAP_X86_64_DEFAULT_FLAGS=-arch x86_64 
LOWMAP_X86_64_DEFAULT_LINK=0
LOWMAP_X86_64_DEFAULT_PAGEZERO=0x0000000100000000
LOWMAP_X86_64_DEFAULT_TEXT_VMADDR=0x0000000100000000
LOWMAP_X86_64_DEFAULT_RUN=0
LOWMAP_X86_64_DEFAULT_RESULT=RESULT lowmap page=4096 hits=0/12 sweep=0/255 reserve2g=fail:kr=1 prot4k=skipped
LOWMAP_X86_64_DEFAULT_RESERVE_GAME=fail:kr=1
LOWMAP_X86_64_DEFAULT_IMAGE=code_near: 0x100f2c560 (main), stack_near: 0x306375700, heap_near: 0x7fc681704e00
LOWMAP_X86_64_DEFAULT_NEED=0/8
LOWMAP_X86_64_PZ1000_FLAGS=-arch x86_64 -Wl,-pagezero_size,0x1000
LOWMAP_X86_64_PZ1000_LINK=0
LOWMAP_X86_64_PZ1000_PAGEZERO=0x0000000000001000
LOWMAP_X86_64_PZ1000_TEXT_VMADDR=0x0000000000001000
LOWMAP_X86_64_PZ1000_RUN=0
LOWMAP_X86_64_PZ1000_RESULT=RESULT lowmap page=4096 hits=11/12 sweep=255/255 reserve2g=fail:kr=1 prot4k=ok
LOWMAP_X86_64_PZ1000_RESERVE_GAME=ok
LOWMAP_X86_64_PZ1000_IMAGE=code_near: 0x13c560 (main), stack_near: 0x20456f710, heap_near: 0x7ff643f04e00
LOWMAP_X86_64_PZ1000_NEED=8/8
LOWMAP_X86_64_PZ1000_HIGH_FLAGS=-arch x86_64 -Wl,-pagezero_size,0x1000 -Wl,-image_base,0x100000000
LOWMAP_X86_64_PZ1000_HIGH_LINK=0
LOWMAP_X86_64_PZ1000_HIGH_PAGEZERO=0x0000000000001000
LOWMAP_X86_64_PZ1000_HIGH_TEXT_VMADDR=0x0000000000001000
LOWMAP_X86_64_PZ1000_HIGH_RUN=0
LOWMAP_X86_64_PZ1000_HIGH_RESULT=RESULT lowmap page=4096 hits=10/12 sweep=251/255 reserve2g=fail:kr=1 prot4k=ok
LOWMAP_X86_64_PZ1000_HIGH_RESERVE_GAME=fail:kr=1
LOWMAP_X86_64_PZ1000_HIGH_IMAGE=code_near: 0x4b05560 (main), stack_near: 0x20d8746f0, heap_near: 0x7f77cf704e80
LOWMAP_X86_64_PZ1000_HIGH_NEED=7/8
LOWMAP_X86_64_PZ1000_RESERVE_FLAGS=-arch x86_64 -DLOWRES_STATIC -Wl,-pagezero_size,0x1000 -Wl,-image_base,0x100000000 -Wl,-segaddr,MACTEST_LOW,0x10000
LOWMAP_X86_64_PZ1000_RESERVE_LINK=0
LOWMAP_X86_64_PZ1000_RESERVE_PAGEZERO=0x0000000000001000
LOWMAP_X86_64_PZ1000_RESERVE_TEXT_VMADDR=0x0000000000001000
LOWMAP_X86_64_PZ1000_RESERVE_RUN=0
LOWMAP_X86_64_PZ1000_RESERVE_RESULT=RESULT lowmap page=4096 hits=10/12 sweep=127/127 reserve2g=fail:static prot4k=ok
LOWMAP_X86_64_PZ1000_RESERVE_RESERVE_GAME=fail
LOWMAP_X86_64_PZ1000_RESERVE_IMAGE=code_near: 0x1f55f0 (main), stack_near: 0x28489a7b0, heap_near: 0x7fc376704e80
LOWMAP_X86_64_PZ1000_RESERVE_NEED=8/8
LOWMEM_ARM64_NATIVE=no
LOWMEM_ARM64_RESERVED=no
LOWMEM_X86_64_ROSETTA=partial
LOWMEM_X86_64_ROSETTA_RESERVED=partial
PROT4K_ARM64=skipped
PROT4K_X86_64_ROSETTA=ok
STEP_SECONDS=3
```

## S7 low range recipe (lowres.c)

Can a program own 0x00010000-0x7FFFFFFF from the first line of main under Rosetta 2, and does anything else land there (lowres.c)? Each candidate runs once with --map --extra (raw/lowres-NAME.txt) and 20 times (raw/lowres-NAME-runs.txt).
LOWRES_RECIPE is candidate 3 by 1: a non-PIE stub with the zero-fill segment LR_LOW that loads the real program as a dylib. A segment in the program's own image costs Rosetta's cached translation: see step S8.
Phase C (holes left open on purpose) is not part of the verdict: PHASE_C_LOW lists what landed in an open hole.

```text
LOWRES_PIE_V1_FLAGS=-arch x86_64 -Wl,-pagezero_size,0x1000
LOWRES_PIE_V1_LINK=0
LOWRES_PIE_V1_LINK_MSG=
LOWRES_PIE_V1_SEGMENTS=__PAGEZERO@0x0000000000000000+0x0000000000001000 __TEXT@0x0000000000001000+0x0000000000006000 __DATA_CONST@0x0000000000007000+0x0000000000001000 __DATA@0x0000000000008000+0x0000000000001000 __LINKEDIT@0x0000000000009000+0x0000000000001000 
LOWRES_PIE_V1_RUN=0
LOWRES_PIE_V1_RESULT=mode=program entry=taken entry_foreign=33 needed=9/10 sweep=127/127 prot4k=ok start_low=4 a_low=0 a_foreign=33 modules=20/20 replace=3/3 b_low=0 b_foreign=33 c_low=3 c_in_holes=9 verdict=fail
LOWRES_PIE_V1_IMAGE=0x2db000 LOW
LOWRES_PIE_V1_LOADER=0x100539000 high
LOWRES_PIE_V1_ENTRY=33 regions in 0x10000-0x80000000, 33 foreign, own 0x0 bytes, free 0x7ff6b000 bytes in 2 gaps (reserved at once: 0x7fca0000 bytes, 1 failed)
LOWRES_PIE_V1_PHASE_C_LOW=mmap64k@0x1000000 mmap64k_hint_0x20000000@0x40000000 lib_code@0x1013410 
LOWRES_PIE_V1_RUNS=pass=0/20 distinct_results=4
LOWRES_PIE_V1_DISTINCT_ADDRESSES=image=20 loader=20 thread1=20 lib=1 mmap64k=1 
LOWRES_NOPIE_NOSEG_FLAGS=-arch x86_64 -Wl,-no_pie -Wl,-pagezero_size,0x10000 -Wl,-image_base,0x200000000
LOWRES_NOPIE_NOSEG_LINK=0
LOWRES_NOPIE_NOSEG_LINK_MSG=ld: warning: -no_pie is deprecated when targeting new OS versions
LOWRES_NOPIE_NOSEG_SEGMENTS=__PAGEZERO@0x0000000000000000+0x0000000000010000 __TEXT@0x0000000200000000+0x0000000000006000 __DATA@0x0000000200006000+0x0000000000001000 __LINKEDIT@0x0000000200007000+0x0000000000001000 
LOWRES_NOPIE_NOSEG_RUN=0
LOWRES_NOPIE_NOSEG_RESULT=mode=program entry=taken entry_foreign=25 needed=9/10 sweep=127/127 prot4k=ok start_low=0 a_low=0 a_foreign=25 modules=20/20 replace=3/3 b_low=0 b_foreign=25 c_low=3 c_in_holes=9 verdict=fail
LOWRES_NOPIE_NOSEG_IMAGE=0x200000000 high
LOWRES_NOPIE_NOSEG_LOADER=0x3000c4000 high
LOWRES_NOPIE_NOSEG_ENTRY=25 regions in 0x10000-0x80000000, 25 foreign, own 0x0 bytes, free 0x7ff83000 bytes in 1 gaps (reserved at once: 0x7ff83000 bytes, 0 failed)
LOWRES_NOPIE_NOSEG_PHASE_C_LOW=mmap64k@0x1000000 mmap64k_hint_0x20000000@0x40000000 lib_code@0x1013410 
LOWRES_NOPIE_NOSEG_RUNS=pass=0/20 distinct_results=1
LOWRES_NOPIE_NOSEG_DISTINCT_ADDRESSES=image=1 loader=20 thread1=20 lib=1 mmap64k=1 
LOWRES_NOPIE_SEG_RW_FLAGS=-arch x86_64 -DLR_SEGMENT -Wl,-no_pie -Wl,-pagezero_size,0x10000 -Wl,-image_base,0x200000000 -Wl,-segaddr,LR_LOW,0x10000
LOWRES_NOPIE_SEG_RW_LINK=0
LOWRES_NOPIE_SEG_RW_LINK_MSG=ld: warning: -no_pie is deprecated when targeting new OS versions
LOWRES_NOPIE_SEG_RW_SEGMENTS=__PAGEZERO@0x0000000000000000+0x0000000000010000 __TEXT@0x0000000200000000+0x0000000000006000 __DATA@0x0000000200006000+0x0000000000001000 LR_LOW@0x0000000000010000+0x000000007fff0000 __LINKEDIT@0x0000000200007000+0x0000000000001000 
LOWRES_NOPIE_SEG_RW_RUN=0
LOWRES_NOPIE_SEG_RW_RESULT=mode=program+segment entry=owned entry_foreign=0 needed=10/10 sweep=127/127 prot4k=ok start_low=0 a_low=0 a_foreign=0 modules=20/20 replace=3/3 b_low=0 b_foreign=0 c_low=3 c_in_holes=9 verdict=pass
LOWRES_NOPIE_SEG_RW_IMAGE=0x200000000 high
LOWRES_NOPIE_SEG_RW_LOADER=0x300189000 high
LOWRES_NOPIE_SEG_RW_ENTRY=16 regions in 0x10000-0x80000000, 0 foreign, own 0x7fff0000 bytes, free 0x0 bytes in 0 gaps (reserved at once: 0x0 bytes, 0 failed)
LOWRES_NOPIE_SEG_RW_PHASE_C_LOW=mmap64k@0x10000 mmap64k_hint_0x20000000@0x40000000 lib_code@0x23410 
LOWRES_NOPIE_SEG_RW_RUNS=pass=20/20 distinct_results=1
LOWRES_NOPIE_SEG_RW_DISTINCT_ADDRESSES=image=1 loader=19 thread1=19 lib=1 mmap64k=1 
LOWRES_NOPIE_SEG_FLAGS=-arch x86_64 -DLR_SEGMENT -Wl,-no_pie -Wl,-pagezero_size,0x10000 -Wl,-image_base,0x200000000 -Wl,-segaddr,LR_LOW,0x10000 -Wl,-segprot,LR_LOW,rw-,---
LOWRES_NOPIE_SEG_LINK=0
LOWRES_NOPIE_SEG_LINK_MSG=ld: warning: -no_pie is deprecated when targeting new OS versions
LOWRES_NOPIE_SEG_SEGMENTS=__PAGEZERO@0x0000000000000000+0x0000000000010000 __TEXT@0x0000000200000000+0x0000000000006000 __DATA@0x0000000200006000+0x0000000000001000 LR_LOW@0x0000000000010000+0x000000007fff0000 __LINKEDIT@0x0000000200007000+0x0000000000001000 
LOWRES_NOPIE_SEG_RUN=0
LOWRES_NOPIE_SEG_RESULT=mode=program+segment entry=owned entry_foreign=0 needed=10/10 sweep=127/127 prot4k=ok start_low=0 a_low=0 a_foreign=0 modules=20/20 replace=3/3 b_low=0 b_foreign=0 c_low=3 c_in_holes=9 verdict=pass
LOWRES_NOPIE_SEG_IMAGE=0x200000000 high
LOWRES_NOPIE_SEG_LOADER=0x3001ce000 high
LOWRES_NOPIE_SEG_ENTRY=16 regions in 0x10000-0x80000000, 0 foreign, own 0x7fff0000 bytes, free 0x0 bytes in 0 gaps (reserved at once: 0x0 bytes, 0 failed)
LOWRES_NOPIE_SEG_PHASE_C_LOW=mmap64k@0x10000 mmap64k_hint_0x20000000@0x40000000 lib_code@0x23410 
LOWRES_NOPIE_SEG_RUNS=pass=20/20 distinct_results=1
LOWRES_NOPIE_SEG_DISTINCT_ADDRESSES=image=1 loader=20 thread1=20 lib=1 mmap64k=1 
LOWRES_PIE_SEG_REEXEC_FLAGS=-arch x86_64 -DLR_SEGMENT -DLR_REEXEC -Wl,-pagezero_size,0x1000 -Wl,-segaddr,LR_LOW,0x10000 -Wl,-segprot,LR_LOW,rw-,---
LOWRES_PIE_SEG_REEXEC_LINK=0
LOWRES_PIE_SEG_REEXEC_LINK_MSG=
LOWRES_PIE_SEG_REEXEC_SEGMENTS=__PAGEZERO@0x0000000000000000+0x0000000000001000 __TEXT@0x0000000000001000+0x0000000000006000 __DATA_CONST@0x0000000000007000+0x0000000000001000 __DATA@0x0000000000008000+0x0000000000001000 LR_LOW@0x0000000000010000+0x000000007fff0000 __LINKEDIT@0x0000000080000000+0x0000000000002000 
LOWRES_PIE_SEG_REEXEC_RUN=0
LOWRES_PIE_SEG_REEXEC_RESULT=mode=program+segment+reexec entry=owned entry_foreign=0 needed=10/10 sweep=127/127 prot4k=ok start_low=0 a_low=0 a_foreign=0 modules=20/20 replace=3/3 b_low=0 b_foreign=0 c_low=3 c_in_holes=9 verdict=pass
LOWRES_PIE_SEG_REEXEC_IMAGE=0x1000 high
LOWRES_PIE_SEG_REEXEC_LOADER=0x180002000 high
LOWRES_PIE_SEG_REEXEC_ENTRY=16 regions in 0x10000-0x80000000, 0 foreign, own 0x7fff0000 bytes, free 0x0 bytes in 0 gaps (reserved at once: 0x0 bytes, 0 failed)
LOWRES_PIE_SEG_REEXEC_PHASE_C_LOW=mmap64k@0x10000 mmap64k_hint_0x20000000@0x40000000 lib_code@0x23410 
LOWRES_PIE_SEG_REEXEC_RUNS=pass=20/20 distinct_results=1
LOWRES_PIE_SEG_REEXEC_DISTINCT_ADDRESSES=image=1 loader=1 thread1=1 lib=1 mmap64k=1 
LOWRES_PIE_SEG_REEXEC_1MB_FLAGS=-arch x86_64 -DLR_SEGMENT -DLR_REEXEC -DLR_BIG_TEXT -Wl,-pagezero_size,0x1000 -Wl,-segaddr,LR_LOW,0x10000 -Wl,-segprot,LR_LOW,rw-,---
LOWRES_PIE_SEG_REEXEC_1MB_LINK=1
LOWRES_PIE_SEG_REEXEC_1MB_LINK_MSG=ld: custom segments overlap: __TEXT(0x1000-0x107000) LR_LOW(0x10000-0x80000000) | clang: error: linker command failed with exit code 1 (use -v to see invocation)
LOWRES_PIE_SEG_REEXEC_1MB_RESULT=not-run (did not build)
LOWRES_STUB_NOPIE_FLAGS=-arch x86_64 -Wl,-no_pie -Wl,-pagezero_size,0x10000 -Wl,-image_base,0x200000000 -Wl,-segaddr,LR_LOW,0x10000 -Wl,-segprot,LR_LOW,rw-,---
LOWRES_STUB_NOPIE_LINK=0
LOWRES_STUB_NOPIE_LINK_MSG=ld: warning: -no_pie is deprecated when targeting new OS versions
LOWRES_STUB_NOPIE_SEGMENTS=__PAGEZERO@0x0000000000000000+0x0000000000010000 __TEXT@0x0000000200000000+0x0000000000001000 __DATA@0x0000000200001000+0x0000000000001000 LR_LOW@0x0000000000010000+0x000000007fff0000 __LINKEDIT@0x0000000200002000+0x0000000000001000 
LOWRES_STUB_NOPIE_RUN=0
LOWRES_STUB_NOPIE_RESULT=mode=stub+dylib entry=owned entry_foreign=0 needed=10/10 sweep=127/127 prot4k=ok start_low=0 a_low=0 a_foreign=0 modules=20/20 replace=3/3 b_low=0 b_foreign=0 c_low=3 c_in_holes=9 verdict=pass
LOWRES_STUB_NOPIE_IMAGE=0x80076000 high
LOWRES_STUB_NOPIE_LOADER=0x300250000 high
LOWRES_STUB_NOPIE_ENTRY=16 regions in 0x10000-0x80000000, 0 foreign, own 0x7fff0000 bytes, free 0x0 bytes in 0 gaps (reserved at once: 0x0 bytes, 0 failed)
LOWRES_STUB_NOPIE_PHASE_C_LOW=mmap64k@0x10000 mmap64k_hint_0x20000000@0x40000000 lib_code@0x23410 
LOWRES_STUB_NOPIE_RUNS=pass=20/20 distinct_results=1
LOWRES_STUB_NOPIE_DISTINCT_ADDRESSES=image=1 loader=20 thread1=20 lib=1 mmap64k=1 
LOWRES_STUB_REEXEC_FLAGS=-arch x86_64 -DLR_REEXEC -Wl,-pagezero_size,0x1000 -Wl,-segaddr,LR_LOW,0x10000 -Wl,-segprot,LR_LOW,rw-,---
LOWRES_STUB_REEXEC_LINK=0
LOWRES_STUB_REEXEC_LINK_MSG=
LOWRES_STUB_REEXEC_SEGMENTS=__PAGEZERO@0x0000000000000000+0x0000000000001000 __TEXT@0x0000000000001000+0x0000000000001000 __DATA_CONST@0x0000000000002000+0x0000000000001000 LR_LOW@0x0000000000010000+0x000000007fff0000 __LINKEDIT@0x0000000080000000+0x0000000000001000 
LOWRES_STUB_REEXEC_RUN=0
LOWRES_STUB_REEXEC_RESULT=mode=stub+dylib entry=owned entry_foreign=0 needed=10/10 sweep=127/127 prot4k=ok start_low=0 a_low=0 a_foreign=0 modules=20/20 replace=3/3 b_low=0 b_foreign=0 c_low=3 c_in_holes=9 verdict=pass
LOWRES_STUB_REEXEC_IMAGE=0x80072000 high
LOWRES_STUB_REEXEC_LOADER=0x180001000 high
LOWRES_STUB_REEXEC_ENTRY=16 regions in 0x10000-0x80000000, 0 foreign, own 0x7fff0000 bytes, free 0x0 bytes in 0 gaps (reserved at once: 0x0 bytes, 0 failed)
LOWRES_STUB_REEXEC_PHASE_C_LOW=mmap64k@0x10000 mmap64k_hint_0x20000000@0x40000000 lib_code@0x23410 
LOWRES_STUB_REEXEC_RUNS=pass=20/20 distinct_results=1
LOWRES_STUB_REEXEC_DISTINCT_ADDRESSES=image=1 loader=1 thread1=1 lib=1 mmap64k=1 
LOWRES_RECIPE=pass (pass=20/20 distinct_results=1)
LOWRES_RECIPE_STUB=clang -arch x86_64 -O1 -Wl,-no_pie -Wl,-pagezero_size,0x10000 -Wl,-image_base,0x200000000 -Wl,-segaddr,LR_LOW,0x10000 -Wl,-segprot,LR_LOW,rw-,--- -o stub lrstub.c
LOWRES_RECIPE_PROGRAM=clang -arch x86_64 -O1 -dynamiclib -o lowres-prog.dylib <the program's objects> (entry: lr_main)
LOWRES_FALLBACK=pass (pass=20/20 distinct_results=1)
STEP_SECONDS=17
```

| candidate | links | entry | needed | sweep | in range after A / B | foreign after A / B | modules | 20 runs | image | loader moves |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| pie-v1 | yes | taken | 9/10 | 127/127 | 0 / 0 | 33 / 33 | 20/20 | pass=0/20, results 4 | 0x2db000 | 20 of 20 |
| nopie-noseg | yes | taken | 9/10 | 127/127 | 0 / 0 | 25 / 25 | 20/20 | pass=0/20, results 1 | 0x200000000 | 20 of 20 |
| nopie-seg-rw | yes | owned | 10/10 | 127/127 | 0 / 0 | 0 / 0 | 20/20 | pass=20/20, results 1 | 0x200000000 | 19 of 20 |
| nopie-seg | yes | owned | 10/10 | 127/127 | 0 / 0 | 0 / 0 | 20/20 | pass=20/20, results 1 | 0x200000000 | 20 of 20 |
| pie-seg-reexec | yes | owned | 10/10 | 127/127 | 0 / 0 | 0 / 0 | 20/20 | pass=20/20, results 1 | 0x1000 | 1 of 20 |
| pie-seg-reexec-1mb | no (ld: custom segments overlap: __TEXT(0x1000-0x107000) LR_LOW() |  |  |  |  /  |  /  |  |  |  |  |
| stub-nopie | yes | owned | 10/10 | 127/127 | 0 / 0 | 0 / 0 | 20/20 | pass=20/20, results 1 | 0x80076000 | 20 of 20 |
| stub-reexec | yes | owned | 10/10 | 127/127 | 0 / 0 | 0 / 0 | 20/20 | pass=20/20, results 1 | 0x80072000 | 1 of 20 |

## S2 floating point (fp.c)

Bit patterns of long double and x87 results (precision control, rounding control, status flags, transcendentals) compared with real x86-64 hardware; 0 differences means the x87 arithmetic is exact.

```text
FP_arm64_BUILD=ok
FP_arm64_RUN=0
FP_arm64_LINES=50
FP_arm64_SIZEOF_LONG_DOUBLE=8
FP_x86_64_BUILD=ok
FP_x86_64_RUN=0
FP_x86_64_LINES=212
FP_x86_64_SIZEOF_LONG_DOUBLE=16
FP_COMPARED=yes, x86_64 under Rosetta 2 against the Linux x86-64 reference
FP_LINES=212
FP_DIFF=3
FP_BASIC_DIFF=0
FP_PC_DIFF=0
FP_RC_DIFF=0
FP_SW_DIFF=0
FP_TRANS_DIFF=3
STEP_SECONDS=1
```

```text
FP differing transcendental lines (last bits may differ between CPUs; up to 40):
  DIFF x87.trans.fptan.1 ref=c52d1df7e52259c7ff3f got=c62d1df7e52259c7ff3f
  DIFF x87.trans.fyl2xp1.1_1em5 ref=8c9b0f5b6af80af2ee3f got=3e4e105b6af80af2ee3f
  DIFF x87.trans.fyl2xp1.1_0_4 ref=74de2e9876dd89f8fd3f got=73de2e9876dd89f8fd3f
```

## S3 SSE (sse.c, avx2.c)

SSE1-4.2 results and MXCSR behaviour compared with real x86-64 hardware (cpuid lines left out; rcp/rsqrt approximations counted apart).

```text
SSE_BUILD=ok
SSE_RUN=0
SSE_CPU_VENDOR=GenuineIntel
SSE_CPU_BRAND=VirtualApple @ 2.50GHz
CPUID_SSE3=1
CPUID_SSSE3=1
CPUID_SSE41=1
CPUID_SSE42=1
CPUID_POPCNT=1
CPUID_AVX=0
CPUID_AVX2=0
CPUID_FMA=0
CPUID_F16C=0
CPUID_BMI2=0
SSE_LINES=69
SSE_DIFF=0
SSE_MXCSR_DIFF=0
SSE_APPROX_DIFF=3
AVX2_RUN=not-run (cpuid reports no AVX2)
IMMINTRIN_ARM64=fail (expected): error: "This header is only meant to be used on x86 and x64 architecture"
STEP_SECONDS=1
```

```text
SSE differing lines (up to 40):
  DIFF sse.approx.rcpps ref=00f07f3f00c0ccbe0098993e00f87944 got=00f87f3f00c8ccbe0098993e00007a44
  DIFF sse.approx.rsqrtps ref=0080c13e00604a4000380c3f00c02737 got=0080c13e00604a4000380c3f00c82737
  DIFF sse.approx.rcpss ref=0040123ecdcccc3d000088c0f9021550 got=0048123ecdcccc3d000088c0f9021550
```

## S4 speed (bench.c)

Nanoseconds per loop iteration or per instruction (best of 3, lower is better; bench.c version 2). The ratio is how much slower the same work is as x86_64 under Rosetta than as native arm64.
Instruction table: x87_* runs one instruction 8 times per iteration (ld_st = one load and one store; ild_ist = fild and fistp; add/mul/div = a dependent chain on the register stack; sqrt/sin = fld, the instruction, fstp). SSE2 double is the same work as a mode that computes x87 in double would do it; arm64 the same natively. _pc53/_pc24: the x87 precision control set to double or single first.

```text
BENCH_arm64_RUN=0
BENCH_arm64_RESULT=RESULT bench done loops=19
BENCH_arm64_int=1.901
BENCH_arm64_double=1.245
BENCH_arm64_longdouble=1.245
BENCH_arm64_sqrt=0.934
BENCH_arm64_mem32=1.778
BENCH_arm64_call=0.931
BENCH_arm64_atomic=6.824
BENCH_arm64_trans_double=5.519
BENCH_arm64_c_sin=1.876
BENCH_arm64_neon=2.206
BENCH_arm64_a64_ld_st_f32=0.185
BENCH_arm64_a64_ld_st_f64=0.163
BENCH_arm64_a64_ild_ist_i32=0.312
BENCH_arm64_a64_add=0.931
BENCH_arm64_a64_mul=1.241
BENCH_arm64_a64_div=3.103
BENCH_arm64_a64_xch=0.931
BENCH_arm64_a64_comi=0.310
BENCH_arm64_a64_sqrt=0.620
BENCH_x86_64_RUN=0
BENCH_x86_64_RESULT=RESULT bench done loops=38
BENCH_x86_64_int=2.345
BENCH_x86_64_double=2.238
BENCH_x86_64_longdouble=80.692
BENCH_x86_64_sqrt=0.931
BENCH_x86_64_mem32=2.216
BENCH_x86_64_call=1.574
BENCH_x86_64_atomic=6.827
BENCH_x86_64_trans_double=12.735
BENCH_x86_64_c_sin=3.417
BENCH_x86_64_sse=2.171
BENCH_x86_64_x87trans=635.012
BENCH_x86_64_x87_ld_st_f32=37.340
BENCH_x86_64_x87_ld_st_f64=36.916
BENCH_x86_64_x87_ild_ist_i32=37.810
BENCH_x86_64_x87_add=20.273
BENCH_x86_64_x87_mul=21.647
BENCH_x86_64_x87_div=97.987
BENCH_x86_64_x87_xch=7.485
BENCH_x86_64_x87_comi=9.966
BENCH_x86_64_x87_sqrt=223.791
BENCH_x86_64_x87_sin=129.225
BENCH_x86_64_x87_add_pc53=20.885
BENCH_x86_64_x87_add_pc24=20.262
BENCH_x86_64_x87_mul_pc53=19.734
BENCH_x86_64_x87_mul_pc24=19.582
BENCH_x86_64_x87_div_pc53=99.899
BENCH_x86_64_x87_div_pc24=94.159
BENCH_x86_64_x87_ld_st_f32_pc24=38.195
BENCH_x86_64_x87_ld_st_f64_pc53=36.921
BENCH_x86_64_sse_ld_st_f32=1.241
BENCH_x86_64_sse_ld_st_f64=0.162
BENCH_x86_64_sse_ild_ist_i32=0.701
BENCH_x86_64_sse_add=0.931
BENCH_x86_64_sse_mul=1.240
BENCH_x86_64_sse_div=3.100
BENCH_x86_64_sse_xch=0.659
BENCH_x86_64_sse_comi=0.310
BENCH_x86_64_sse_sqrt=0.620
BENCH_X87_OVER_SSE2_ld_st_f32=30.09
BENCH_X87_OVER_SSE2_ld_st_f64=227.88
BENCH_X87_OVER_SSE2_ild_ist_i32=53.94
BENCH_X87_OVER_SSE2_add=21.78
BENCH_X87_OVER_SSE2_mul=17.46
BENCH_X87_OVER_SSE2_div=31.61
BENCH_X87_OVER_SSE2_xch=11.36
BENCH_X87_OVER_SSE2_comi=32.15
BENCH_X87_OVER_SSE2_sqrt=360.95
BENCH_X87_OVER_SSE2_sin=37.82
BENCH_X87_OVER_SSE2_add_pc53=22.43
BENCH_X87_OVER_SSE2_add_pc24=21.76
BENCH_X87_OVER_SSE2_mul_pc53=15.91
BENCH_X87_OVER_SSE2_mul_pc24=15.79
BENCH_X87_OVER_SSE2_div_pc53=32.23
BENCH_X87_OVER_SSE2_div_pc24=30.37
BENCH_X87_OVER_SSE2_ld_st_f32_pc24=30.78
BENCH_X87_OVER_SSE2_ld_st_f64_pc53=227.91
BENCH_RATIO_int=1.23
BENCH_RATIO_double=1.80
BENCH_RATIO_longdouble=64.81
BENCH_RATIO_mem32=1.25
BENCH_RATIO_call=1.69
BENCH_RATIO_atomic=1.00
BENCH_RATIO_trans_double=2.31
BENCH_RATIO_c_sin=1.82
BENCH_RATIO_sse_neon=0.98
STEP_SECONDS=47
```

| loop | arm64 native ns | x86_64 under Rosetta 2 ns | ratio x86_64/arm64 | Linux x86-64 reference ns |
| --- | --- | --- | --- | --- |
| int | 1.901 | 2.345 | 1.23 | 1.481 |
| double | 1.245 | 2.238 | 1.80 | 1.404 |
| longdouble | 1.245 | 80.692 | 64.81 | 1.639 |
| sqrt | 0.934 | 0.931 | 1.00 | 1.409 |
| mem32 | 1.778 | 2.216 | 1.25 | 1.237 |
| call | 0.931 | 1.574 | 1.69 | 0.939 |
| atomic | 6.824 | 6.827 | 1.00 | 4.206 |
| trans_double | 5.519 | 12.735 | 2.31 | - |
| c_sin | 1.876 | 3.417 | 1.82 | - |
| sse (arm64: neon) | 2.206 | 2.171 | 0.98 | 1.404 |
| x87trans | - | 635.012 | - | 46.317 |

| op (ns per op) | x87, x86_64 under Rosetta 2 | SSE2 double, x86_64 under Rosetta 2 | x87 / SSE2 | arm64 double, native | Linux x87 | Linux SSE2 |
| --- | --- | --- | --- | --- | --- | --- |
| ld_st_f32 | 37.340 | 1.241 | 30.09 | 0.185 | - | - |
| ld_st_f64 | 36.916 | 0.162 | 227.88 | 0.163 | - | - |
| ild_ist_i32 | 37.810 | 0.701 | 53.94 | 0.312 | - | - |
| add | 20.273 | 0.931 | 21.78 | 0.931 | - | - |
| mul | 21.647 | 1.240 | 17.46 | 1.241 | - | - |
| div | 97.987 | 3.100 | 31.61 | 3.103 | - | - |
| xch | 7.485 | 0.659 | 11.36 | 0.931 | - | - |
| comi | 9.966 | 0.310 | 32.15 | 0.310 | - | - |
| sqrt | 223.791 | 0.620 | 360.95 | 0.620 | - | - |
| sin | 129.225 | 3.417 | 37.82 | 1.876 | - | - |
| add_pc53 | 20.885 | 0.931 | 22.43 | 0.931 | - | - |
| add_pc24 | 20.262 | 0.931 | 21.76 | 0.931 | - | - |
| mul_pc53 | 19.734 | 1.240 | 15.91 | 1.241 | - | - |
| mul_pc24 | 19.582 | 1.240 | 15.79 | 1.241 | - | - |
| div_pc53 | 99.899 | 3.100 | 32.23 | 3.103 | - | - |
| div_pc24 | 94.159 | 3.100 | 30.37 | 3.103 | - | - |
| ld_st_f32_pc24 | 38.195 | 1.241 | 30.78 | 0.185 | - | - |
| ld_st_f64_pc53 | 36.921 | 0.162 | 227.91 | 0.163 | - | - |

## S8 first launch (gencode.awk, firstlaunch.c, launch.c)

First launch of x86-64 programs of 5-200 MB of code in the style of translated code (gencode.awk: 8 distinct units of about 1 MB compiled at -O1, then copied at assembly level with renamed symbols and one changed constant per copy). Times from launch.c (spawn to exit, wall clock); time in the code is measured inside the program.
The recipe rows are the stub that owns the low range plus the program as a dylib. 'all' runs every function once, 'one' a single function. A short time in the code on launch 2 means Rosetta used its cached translation; a time that stays the same means it translates at run time on every launch.
Rosetta keeps its translations in a system cache (/var/db/oah, not readable without admin rights); this step adds about twice the code size there for every program it starts the first time.

```text
LAUNCH_SIZES_MB=5 20 80 200
LAUNCH_UNITS_SECONDS=6
LAUNCH_COPIES_SECONDS=13
LAUNCH_COPIES=200 of 200
LAUNCH_HELLO_FIRST=0.312
LAUNCH_HELLO_SECOND=0.007
LAUNCH_RECIPE_5_ALL_TEXT=5166298
LAUNCH_RECIPE_5_ALL_FIRST=0.804
LAUNCH_RECIPE_5_ALL_SECOND=0.014
LAUNCH_RECIPE_5_ALL_THIRD=0.014
LAUNCH_RECIPE_5_ALL_RAN=0.004977 0.003066 0.003067 
LAUNCH_RECIPE_5_ALL_LOW=1
LAUNCH_RECIPE_5_ALL_AOT_FILE=9221304
LAUNCH_RECIPE_20_ALL_TEXT=20694058
LAUNCH_RECIPE_20_ALL_FIRST=1.669
LAUNCH_RECIPE_20_ALL_SECOND=0.029
LAUNCH_RECIPE_20_ALL_THIRD=0.029
LAUNCH_RECIPE_20_ALL_RAN=0.020149 0.014463 0.014508 
LAUNCH_RECIPE_20_ALL_LOW=1
LAUNCH_RECIPE_20_ALL_AOT_FILE=37115104
LAUNCH_RECIPE_80_ALL_TEXT=82774154
LAUNCH_RECIPE_80_ALL_FIRST=5.219
LAUNCH_RECIPE_80_ALL_SECOND=0.082
LAUNCH_RECIPE_80_ALL_THIRD=0.082
LAUNCH_RECIPE_80_ALL_RAN=0.080376 0.058258 0.058197 
LAUNCH_RECIPE_80_ALL_LOW=1
LAUNCH_RECIPE_80_ALL_AOT_FILE=149365880
LAUNCH_RECIPE_200_ALL_TEXT=206934314
LAUNCH_RECIPE_200_ALL_FIRST=12.413
LAUNCH_RECIPE_200_ALL_SECOND=0.195
LAUNCH_RECIPE_200_ALL_THIRD=0.193
LAUNCH_RECIPE_200_ALL_RAN=0.208523 0.148363 0.147793 
LAUNCH_RECIPE_200_ALL_LOW=1
LAUNCH_RECIPE_200_ALL_AOT_FILE=374271696
LAUNCH_RECIPE_80_ONE_TEXT=82773370
LAUNCH_RECIPE_80_ONE_FIRST=5.111
LAUNCH_RECIPE_80_ONE_SECOND=0.020
LAUNCH_RECIPE_80_ONE_THIRD=0.020
LAUNCH_RECIPE_80_ONE_RAN=0.000009 0.000010 0.000009 
LAUNCH_RECIPE_80_ONE_LOW=1
LAUNCH_RECIPE_80_ONE_AOT_FILE=149361592
LAUNCH_PLAIN_PIE_20_ALL_TEXT=20693994
LAUNCH_PLAIN_PIE_20_ALL_FIRST=1.529
LAUNCH_PLAIN_PIE_20_ALL_SECOND=0.026
LAUNCH_PLAIN_PIE_20_ALL_THIRD=0.026
LAUNCH_PLAIN_PIE_20_ALL_RAN=0.020210 0.014482 0.014453 
LAUNCH_PLAIN_PIE_20_ALL_LOW=-1
LAUNCH_PLAIN_PIE_20_ALL_AOT_FILE=37114888
LAUNCH_NOPIE_SEG_20_ALL_TEXT=20694058
LAUNCH_NOPIE_SEG_20_ALL_FIRST=1.572
LAUNCH_NOPIE_SEG_20_ALL_SECOND=0.950
LAUNCH_NOPIE_SEG_20_ALL_THIRD=0.947
LAUNCH_NOPIE_SEG_20_ALL_RAN=0.917000 0.924302 0.920975 
LAUNCH_NOPIE_SEG_20_ALL_LOW=1
LAUNCH_NOPIE_SEG_20_ALL_AOT_FILE=1540283
LAUNCH_NOPIE_SEG_80000000_20_ALL_TEXT=20694058
LAUNCH_NOPIE_SEG_80000000_20_ALL_FIRST=2.432
LAUNCH_NOPIE_SEG_80000000_20_ALL_SECOND=0.942
LAUNCH_NOPIE_SEG_80000000_20_ALL_THIRD=0.958
LAUNCH_NOPIE_SEG_80000000_20_ALL_RAN=0.920342 0.916008 0.932301 
LAUNCH_NOPIE_SEG_80000000_20_ALL_LOW=1
LAUNCH_NOPIE_SEG_80000000_20_ALL_AOT_FILE=37115160
LAUNCH_STUB_REEXEC_20_ALL_TEXT=20694058
LAUNCH_STUB_REEXEC_20_ALL_FIRST=1.702
LAUNCH_STUB_REEXEC_20_ALL_SECOND=0.035
LAUNCH_STUB_REEXEC_20_ALL_THIRD=0.035
LAUNCH_STUB_REEXEC_20_ALL_RAN=0.020182 0.014489 0.014476 
LAUNCH_STUB_REEXEC_20_ALL_LOW=1
LAUNCH_STUB_REEXEC_20_ALL_AOT_FILE=37115104
STEP_SECONDS=59
```

| program | code MB | first launch s | second s | third s | time in the code s (launch 1, 2, 3) | low range | .aot file MB |
| --- | --- | --- | --- | --- | --- | --- | --- |
| hello (no code) | 0 | 0.312 | 0.007 | - | - | - | - |
| recipe-5-all | 4.9 | 0.804 | 0.014 | 0.014 | 0.004977 0.003066 0.003067  | 1 | 8.8 |
| recipe-20-all | 19.7 | 1.669 | 0.029 | 0.029 | 0.020149 0.014463 0.014508  | 1 | 35.4 |
| recipe-80-all | 78.9 | 5.219 | 0.082 | 0.082 | 0.080376 0.058258 0.058197  | 1 | 142.4 |
| recipe-200-all | 197.3 | 12.413 | 0.195 | 0.193 | 0.208523 0.148363 0.147793  | 1 | 356.9 |
| recipe-80-one | 78.9 | 5.111 | 0.020 | 0.020 | 0.000009 0.000010 0.000009  | 1 | 142.4 |
| plain-pie-20-all | 19.7 | 1.529 | 0.026 | 0.026 | 0.020210 0.014482 0.014453  | -1 | 35.4 |
| nopie-seg-20-all | 19.7 | 1.572 | 0.950 | 0.947 | 0.917000 0.924302 0.920975  | 1 | 1.5 |
| nopie-seg-80000000-20-all | 19.7 | 2.432 | 0.942 | 0.958 | 0.920342 0.916008 0.932301  | 1 | 35.4 |
| stub-reexec-20-all | 19.7 | 1.702 | 0.035 | 0.035 | 0.020182 0.014489 0.014476  | 1 | 35.4 |

## S5 toolkit portability (syntax only)

Each runtime-core C file of the toolkit compiled with -fsyntax-only for each architecture (nothing linked or run): what a port to this host would have to change.

```text
TOOLKIT_SOURCE=https://github.com/AntAir267/AntiStatic-Recomp-Toolkit
TOOLKIT_FETCH=0
TOOLKIT_COMMIT=d25ba47b3aed5440857643c29218168aae4fb567
TOOLKIT_SDL3_FLAGS=-I/opt/homebrew/include
TOOLKIT_SYNTAX_arm64=ok=1 failed=38 skipped=0
TOOLKIT_SYNTAX_x86_64=ok=13 failed=26 skipped=0
TOOLKIT_PORT_MACRO=API_NAMES_SECTION "api_names" -> "__DATA,api_names" in a copy (build/mac-test/s5-port)
TOOLKIT_PORT_x86_64=ok=30 failed=9 errors=16
STEP_SECONDS=16
```

```text
Most frequent errors, arm64 (count, message):
  591 error: invalid conversion between vector type '__v2di' (vector of 2 'long long' values) and integer type 'int' of different size
  74 error: "This header is only meant to be used on x86 and x64 architecture"
  37 fatal error: too many errors emitted, stopping now [-ferror-limit=]
  37 error: invalid input constraint 'a' in asm
  1 fatal error: 'sys/prctl.h' file not found
  1 error: The deprecated ucontext routines require _XOPEN_SOURCE to be defined
Most frequent errors, x86_64 (count, message):
  299 error: argument to 'section' attribute is not valid for this target: mach-o section specifier requires a segment and section separated by a comma
  12 fatal error: too many errors emitted, stopping now [-ferror-limit=]
  3 error: use of undeclared identifier 'MAP_FIXED_NOREPLACE'
  2 error: use of undeclared identifier 'TIMER_ABSTIME'
  2 error: call to undeclared function 'gettid'; ISO C99 and later do not support implicit function declarations [-Wimplicit-function-declaration]
  2 error: call to undeclared function 'clock_nanosleep'; ISO C99 and later do not support implicit function declarations [-Wimplicit-function-declaration]
  1 fatal error: 'sys/prctl.h' file not found
  1 error: use of undeclared identifier 'SYS_tgkill'
  1 error: use of undeclared identifier 'REG_RIP'
  1 error: no member named 'gregs' in 'struct __darwin_mcontext64'
  1 error: member reference type 'struct __darwin_mcontext64 *' is a pointer; did you mean to use '->'?
  1 error: call to undeclared function 'process_vm_readv'; ISO C99 and later do not support implicit function declarations [-Wimplicit-function-declaration]
  1 error: The deprecated ucontext routines require _XOPEN_SOURCE to be defined
What is left for x86_64 with the section macro in Mach-O form, no error limit (count, message, [files]; up to 40):
  3  error: use of undeclared identifier 'MAP_FIXED_NOREPLACE'  [win32/kernel32.c win32/main.c win32/mem.c]
  2  error: use of undeclared identifier 'TIMER_ABSTIME'  [win32/pacing.c win32/winmm.c]
  2  error: call to undeclared function 'gettid'; ISO C99 and later do not support implicit function declarations [-Wimplicit-function-declaration]  [rewrite/fncheck.c]
  2  error: call to undeclared function 'clock_nanosleep'; ISO C99 and later do not support implicit function declarations [-Wimplicit-function-declaration]  [win32/pacing.c win32/winmm.c]
  1  fatal error: 'sys/prctl.h' file not found  [rewrite/audit.c]
  1  error: use of undeclared identifier 'SYS_tgkill'  [win32/sync.c]
  1  error: use of undeclared identifier 'REG_RIP'  [win32/prof.c]
  1  error: no member named 'gregs' in 'struct __darwin_mcontext64'  [win32/prof.c]
  1  error: member reference type 'struct __darwin_mcontext64 *' is a pointer; did you mean to use '->'?  [win32/prof.c]
  1  error: call to undeclared function 'process_vm_readv'; ISO C99 and later do not support implicit function declarations [-Wimplicit-function-declaration]  [rewrite/fncheck.c]
  1  error: The deprecated ucontext routines require _XOPEN_SOURCE to be defined  [/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk/usr/include/ucontext.h]
```

Raw outputs: raw/ (log.txt is the console log, commands.txt every command with its exit code).

Privacy scrub: done and checked (repository path, home path, login and host name replaced by ".", "~", USER, HOST).
