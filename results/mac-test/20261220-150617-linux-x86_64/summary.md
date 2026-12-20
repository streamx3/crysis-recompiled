# mac-test summary

Verdicts (KEY=VALUE, one per line):

```text
LOWMEM_ARM64_NATIVE=not-run
LOWMEM_X86_64_ROSETTA=not-run
LOWMEM_NATIVE=yes
PROT4K_NATIVE=ok
FP_BASIC_DIFF=0
FP_PC_DIFF=0
FP_RC_DIFF=0
FP_SW_DIFF=0
FP_TRANS_DIFF=0
FP_DIFF=0
FP_LINES=212
SSE_DIFF=0
SSE_MXCSR_DIFF=0
SSE_APPROX_DIFF=0
AVX2_DIFF=0
ROSETTA_INSTALLED=n/a
BENCH_X87_OVER_SSE2_ld_st_f32=0.09
BENCH_X87_OVER_SSE2_ld_st_f64=1.58
BENCH_X87_OVER_SSE2_add=1.84
BENCH_X87_OVER_SSE2_mul=1.42
BENCH_X87_OVER_SSE2_xch=0.95
BENCH_X87_OVER_SSE2_comi=0.97
BENCH_X87_OVER_SSE2_ild_ist_i32=0.47
LOWRES_NATIVE=pass=20/20 distinct_results=1
LAUNCH_HELLO_FIRST=0.001
TOOLKIT_SYNTAX_x86_64=ok=38 failed=0 skipped=1
OS=linux
HW_ARCH=x86_64
STAMP=20261220-150617
MACTEST_VERSION=2
RUN_SECONDS=90
```

## S0 system

The host, its compiler and the tools a later port could use.

```text
MACTEST_VERSION=2
OS=linux
HW_ARCH=x86_64
UNAME_M=x86_64
UNAME_SR=Linux 6.8.0-155-generic
NO_DOWNLOAD=0
OS_PRETTY=Linux Mint 22.3
CPU=Intel(R) Core(TM) Ultra 5 125U
MEM_GB=62
CORES_LOGICAL=14
PAGESIZE=4096
GETCONF_PAGESIZE=4096
HAVE_CC=1
CC=cc
ARCHES=x86_64
CC_VERSION=cc (Ubuntu 13.3.0-6ubuntu2~24.04.2) 13.3.0
ROSETTA_INSTALLED=n/a
TOOL_BREW=yes Homebrew 7.0.3
TOOL_CMAKE=yes cmake version 3.28.3
TOOL_NINJA=yes 1.11.1
TOOL_PKG_CONFIG=yes 3.0.7
TOOL_PYTHON3=yes Python 3.12.3
TOOL_GIT=yes git version 2.43.0
LIB_SDL3=no
LIB_SDL2=no
TOOL_VULKANINFO=yes Vulkan Instance Version: 1.3.275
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
LOWMAP_X86_64_NATIVE_FLAGS=native 
LOWMAP_X86_64_NATIVE_LINK=0
LOWMAP_X86_64_NATIVE_RUN=0
LOWMAP_X86_64_NATIVE_RESULT=RESULT lowmap page=4096 hits=12/12 sweep=255/255 reserve2g=ok prot4k=ok
LOWMAP_X86_64_NATIVE_RESERVE_GAME=ok
LOWMAP_X86_64_NATIVE_IMAGE=code_near: 0x58ea1ef0574f (main), stack_near: 0x7ffeb0082a1c, heap_near: 0x58ea29f882b0
LOWMAP_X86_64_NATIVE_NEED=8/8
LOWMEM_ARM64_NATIVE=not-run
LOWMEM_X86_64_ROSETTA=not-run
LOWMEM_NATIVE=yes
PROT4K_NATIVE=ok
STEP_SECONDS=0
```

## S7 low range recipe (lowres.c)

The same probe natively: the range reserved at the first line of main (lowres.c), once with --map --extra and 20 times.
Phase C (holes left open on purpose) is not part of the verdict: PHASE_C_LOW lists what landed in an open hole.

```text
LOWRES_NATIVE_FLAGS=native 
LOWRES_NATIVE_LINK=0
LOWRES_NATIVE_LINK_MSG=./scripts/mac/probes/lowres.c: In function 'measure': | ./scripts/mac/probes/lowres.c:462:5: warning: 'm64' may be used uninitialized [-Wmaybe-uninitialized]
LOWRES_NATIVE_RUN=0
LOWRES_NATIVE_RESULT=mode=program entry=free entry_foreign=0 needed=10/10 sweep=127/127 prot4k=ok start_low=0 a_low=0 a_foreign=0 modules=20/20 replace=3/3 b_low=0 b_foreign=0 c_low=0 c_in_holes=0 verdict=pass
LOWRES_NATIVE_IMAGE=0x60e6291f2000 high
LOWRES_NATIVE_LOADER=0x7fabe9344000 high
LOWRES_NATIVE_ENTRY=0 regions in 0x10000-0x80000000, 0 foreign, own 0x0 bytes, free 0x7fff0000 bytes in 1 gaps (reserved at once: 0x7fff0000 bytes, 0 failed)
LOWRES_NATIVE_PHASE_C_LOW=
LOWRES_NATIVE_RUNS=pass=20/20 distinct_results=1
LOWRES_NATIVE_DISTINCT_ADDRESSES=image=20 loader=20 thread1=20 lib=20 mmap64k=20 
LOWRES_NATIVE=pass=20/20 distinct_results=1
STEP_SECONDS=2
```

## S2 floating point (fp.c)

Bit patterns of long double and x87 results (precision control, rounding control, status flags, transcendentals) compared with real x86-64 hardware; 0 differences means the x87 arithmetic is exact.

```text
FP_x86_64_BUILD=ok
FP_x86_64_RUN=0
FP_x86_64_LINES=212
FP_x86_64_SIZEOF_LONG_DOUBLE=16
FP_COMPARED=yes, x86_64 native against the Linux x86-64 reference
FP_LINES=212
FP_DIFF=0
FP_BASIC_DIFF=0
FP_PC_DIFF=0
FP_RC_DIFF=0
FP_SW_DIFF=0
FP_TRANS_DIFF=0
STEP_SECONDS=0
```

## S3 SSE (sse.c, avx2.c)

SSE1-4.2 results and MXCSR behaviour compared with real x86-64 hardware (cpuid lines left out; rcp/rsqrt approximations counted apart).

```text
SSE_BUILD=ok
SSE_RUN=0
SSE_CPU_VENDOR=GenuineIntel
SSE_CPU_BRAND=Intel(R) Core(TM) Ultra 5 125U
CPUID_SSE3=1
CPUID_SSSE3=1
CPUID_SSE41=1
CPUID_SSE42=1
CPUID_POPCNT=1
CPUID_AVX=1
CPUID_AVX2=1
CPUID_FMA=1
CPUID_F16C=1
CPUID_BMI2=1
SSE_LINES=69
SSE_DIFF=0
SSE_MXCSR_DIFF=0
SSE_APPROX_DIFF=0
AVX2_RUN=0
AVX2_RESULT=RESULT avx2 done
AVX2_DIFF=0
STEP_SECONDS=1
```

## S4 speed (bench.c)

Nanoseconds per loop iteration or per instruction (best of 3, lower is better; bench.c version 2). The ratio is how much slower the same work is as x86_64 under Rosetta than as native arm64.
Instruction table: x87_* runs one instruction 8 times per iteration (ld_st = one load and one store; ild_ist = fild and fistp; add/mul/div = a dependent chain on the register stack; sqrt/sin = fld, the instruction, fstp). SSE2 double is the same work as a mode that computes x87 in double would do it; arm64 the same natively. _pc53/_pc24: the x87 precision control set to double or single first.

```text
BENCH_x86_64_RUN=0
BENCH_x86_64_RESULT=RESULT bench done loops=38
BENCH_x86_64_int=2.257
BENCH_x86_64_double=1.934
BENCH_x86_64_longdouble=2.139
BENCH_x86_64_sqrt=1.777
BENCH_x86_64_mem32=1.707
BENCH_x86_64_call=1.203
BENCH_x86_64_atomic=5.598
BENCH_x86_64_trans_double=12.234
BENCH_x86_64_c_sin=5.898
BENCH_x86_64_sse=1.998
BENCH_x86_64_x87trans=71.244
BENCH_x86_64_x87_ld_st_f32=0.209
BENCH_x86_64_x87_ld_st_f64=0.267
BENCH_x86_64_x87_ild_ist_i32=0.650
BENCH_x86_64_x87_add=1.124
BENCH_x86_64_x87_mul=1.309
BENCH_x86_64_x87_div=4.863
BENCH_x86_64_x87_xch=0.192
BENCH_x86_64_x87_comi=0.349
BENCH_x86_64_x87_sqrt=5.062
BENCH_x86_64_x87_sin=32.864
BENCH_x86_64_x87_add_pc53=0.856
BENCH_x86_64_x87_add_pc24=0.845
BENCH_x86_64_x87_mul_pc53=1.143
BENCH_x86_64_x87_mul_pc24=1.217
BENCH_x86_64_x87_div_pc53=4.668
BENCH_x86_64_x87_div_pc24=3.464
BENCH_x86_64_x87_ld_st_f32_pc24=0.192
BENCH_x86_64_x87_ld_st_f64_pc53=0.194
BENCH_x86_64_sse_ld_st_f32=2.260
BENCH_x86_64_sse_ld_st_f64=0.169
BENCH_x86_64_sse_ild_ist_i32=1.383
BENCH_x86_64_sse_add=0.611
BENCH_x86_64_sse_mul=0.919
BENCH_x86_64_sse_div=4.032
BENCH_x86_64_sse_xch=0.203
BENCH_x86_64_sse_comi=0.360
BENCH_x86_64_sse_sqrt=1.776
BENCH_X87_OVER_SSE2_ld_st_f32=0.09
BENCH_X87_OVER_SSE2_ld_st_f64=1.58
BENCH_X87_OVER_SSE2_ild_ist_i32=0.47
BENCH_X87_OVER_SSE2_add=1.84
BENCH_X87_OVER_SSE2_mul=1.42
BENCH_X87_OVER_SSE2_div=1.21
BENCH_X87_OVER_SSE2_xch=0.95
BENCH_X87_OVER_SSE2_comi=0.97
BENCH_X87_OVER_SSE2_sqrt=2.85
BENCH_X87_OVER_SSE2_sin=5.57
BENCH_X87_OVER_SSE2_add_pc53=1.40
BENCH_X87_OVER_SSE2_add_pc24=1.38
BENCH_X87_OVER_SSE2_mul_pc53=1.24
BENCH_X87_OVER_SSE2_mul_pc24=1.32
BENCH_X87_OVER_SSE2_div_pc53=1.16
BENCH_X87_OVER_SSE2_div_pc24=0.86
BENCH_X87_OVER_SSE2_ld_st_f32_pc24=0.08
BENCH_X87_OVER_SSE2_ld_st_f64_pc53=1.15
STEP_SECONDS=31
```

| loop | arm64 native ns | x86_64 native ns | ratio x86_64/arm64 | Linux x86-64 reference ns |
| --- | --- | --- | --- | --- |
| int | - | 2.257 | - | 1.481 |
| double | - | 1.934 | - | 1.404 |
| longdouble | - | 2.139 | - | 1.639 |
| sqrt | - | 1.777 | - | 1.409 |
| mem32 | - | 1.707 | - | 1.237 |
| call | - | 1.203 | - | 0.939 |
| atomic | - | 5.598 | - | 4.206 |
| trans_double | - | 12.234 | - | - |
| c_sin | - | 5.898 | - | - |
| sse (arm64: neon) | - | 1.998 | - | 1.404 |
| x87trans | - | 71.244 | - | 46.317 |

| op (ns per op) | x87, x86_64 native | SSE2 double, x86_64 native | x87 / SSE2 | arm64 double, native | Linux x87 | Linux SSE2 |
| --- | --- | --- | --- | --- | --- | --- |
| ld_st_f32 | 0.209 | 2.260 | 0.09 | - | - | - |
| ld_st_f64 | 0.267 | 0.169 | 1.58 | - | - | - |
| ild_ist_i32 | 0.650 | 1.383 | 0.47 | - | - | - |
| add | 1.124 | 0.611 | 1.84 | - | - | - |
| mul | 1.309 | 0.919 | 1.42 | - | - | - |
| div | 4.863 | 4.032 | 1.21 | - | - | - |
| xch | 0.192 | 0.203 | 0.95 | - | - | - |
| comi | 0.349 | 0.360 | 0.97 | - | - | - |
| sqrt | 5.062 | 1.776 | 2.85 | - | - | - |
| sin | 32.864 | 5.898 | 5.57 | - | - | - |
| add_pc53 | 0.856 | 0.611 | 1.40 | - | - | - |
| add_pc24 | 0.845 | 0.611 | 1.38 | - | - | - |
| mul_pc53 | 1.143 | 0.919 | 1.24 | - | - | - |
| mul_pc24 | 1.217 | 0.919 | 1.32 | - | - | - |
| div_pc53 | 4.668 | 4.032 | 1.16 | - | - | - |
| div_pc24 | 3.464 | 4.032 | 0.86 | - | - | - |
| ld_st_f32_pc24 | 0.192 | 2.260 | 0.08 | - | - | - |
| ld_st_f64_pc53 | 0.194 | 0.169 | 1.15 | - | - | - |

## S8 first launch (gencode.awk, firstlaunch.c, launch.c)

First launch of x86-64 programs of 5-200 MB of code in the style of translated code (gencode.awk: 8 distinct units of about 1 MB compiled at -O1, then copied at assembly level with renamed symbols and one changed constant per copy). Times from launch.c (spawn to exit, wall clock); time in the code is measured inside the program.
The recipe rows are the stub that owns the low range plus the program as a dylib. 'all' runs every function once, 'one' a single function. A short time in the code on launch 2 means Rosetta used its cached translation; a time that stays the same means it translates at run time on every launch.

```text
LAUNCH_SIZES_MB=5 20
LAUNCH_UNITS_SECONDS=41
LAUNCH_COPIES_SECONDS=2
LAUNCH_COPIES=20 of 20
LAUNCH_HELLO_FIRST=0.001
LAUNCH_HELLO_SECOND=0.001
LAUNCH_NATIVE_5_ALL_TEXT=6166488
LAUNCH_NATIVE_5_ALL_FIRST=0.003
LAUNCH_NATIVE_5_ALL_SECOND=0.004
LAUNCH_NATIVE_5_ALL_THIRD=0.005
LAUNCH_NATIVE_5_ALL_RAN=0.001914 0.002245 0.002391 
LAUNCH_NATIVE_5_ALL_LOW=-1
LAUNCH_NATIVE_20_ALL_TEXT=24664863
LAUNCH_NATIVE_20_ALL_FIRST=0.011
LAUNCH_NATIVE_20_ALL_SECOND=0.011
LAUNCH_NATIVE_20_ALL_THIRD=0.008
LAUNCH_NATIVE_20_ALL_RAN=0.007409 0.008808 0.005802 
LAUNCH_NATIVE_20_ALL_LOW=-1
STEP_EXIT=1
STEP_SECONDS=44
```

| program | code MB | first launch s | second s | third s | time in the code s (launch 1, 2, 3) | low range | .aot file MB |
| --- | --- | --- | --- | --- | --- | --- | --- |
| hello (no code) | 0 | 0.001 | 0.001 | - | - | - | - |
| native-5-all | 5.9 | 0.003 | 0.004 | 0.005 | 0.001914 0.002245 0.002391  | -1 | - |
| native-20-all | 23.5 | 0.011 | 0.011 | 0.008 | 0.007409 0.008808 0.005802  | -1 | - |

## S5 toolkit portability (syntax only)

Each runtime-core C file of the toolkit compiled with -fsyntax-only for each architecture (nothing linked or run): what a port to this host would have to change.

```text
TOOLKIT_SOURCE=a local repository (MACTEST_TOOLKIT_URL)
TOOLKIT_FETCH=0
TOOLKIT_COMMIT=d25ba47b3aed5440857643c29218168aae4fb567
TOOLKIT_SDL3_FLAGS=none (win.c skipped)
TOOLKIT_SYNTAX_x86_64=ok=38 failed=0 skipped=1
STEP_SECONDS=11
```

Raw outputs: raw/ (log.txt is the console log, commands.txt every command with its exit code).

Privacy scrub: done and checked (repository path, home path, login and host name replaced by ".", "~", USER, HOST).
