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
BENCH_RATIO_int=1.26
BENCH_RATIO_double=1.75
BENCH_RATIO_longdouble=65.03
BENCH_RATIO_mem32=1.23
BENCH_RATIO_call=2.33
BENCH_RATIO_atomic=1.00
TOOLKIT_SYNTAX_arm64=ok=1 failed=38 skipped=0
TOOLKIT_SYNTAX_x86_64=ok=13 failed=26 skipped=0
OS=macos
HW_ARCH=arm64
STAMP=20261220-133326
MACTEST_VERSION=1
RUN_SECONDS=89
```

## S0 system

The host, its compiler and the tools a later port could use.

```text
MACTEST_VERSION=1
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
STEP_SECONDS=5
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
LOWMAP_ARM64_DEFAULT_IMAGE=code_near: 0x10033c548 (main), stack_near: 0x16fac2ea0, heap_near: 0x1009e12a0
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
LOWMAP_X86_64_DEFAULT_IMAGE=code_near: 0x1007b9560 (main), stack_near: 0x305229f50, heap_near: 0x600002200100
LOWMAP_X86_64_DEFAULT_NEED=0/8
LOWMAP_X86_64_PZ1000_FLAGS=-arch x86_64 -Wl,-pagezero_size,0x1000
LOWMAP_X86_64_PZ1000_LINK=0
LOWMAP_X86_64_PZ1000_PAGEZERO=0x0000000000001000
LOWMAP_X86_64_PZ1000_TEXT_VMADDR=0x0000000000001000
LOWMAP_X86_64_PZ1000_RUN=0
LOWMAP_X86_64_PZ1000_RESULT=RESULT lowmap page=4096 hits=10/12 sweep=253/255 reserve2g=fail:kr=1 prot4k=ok
LOWMAP_X86_64_PZ1000_RESERVE_GAME=fail:kr=1
LOWMAP_X86_64_PZ1000_IMAGE=code_near: 0x223d560 (main), stack_near: 0x2085c3f50, heap_near: 0x600003f28100
LOWMAP_X86_64_PZ1000_NEED=7/8
LOWMAP_X86_64_PZ1000_HIGH_FLAGS=-arch x86_64 -Wl,-pagezero_size,0x1000 -Wl,-image_base,0x100000000
LOWMAP_X86_64_PZ1000_HIGH_LINK=0
LOWMAP_X86_64_PZ1000_HIGH_PAGEZERO=0x0000000000001000
LOWMAP_X86_64_PZ1000_HIGH_TEXT_VMADDR=0x0000000000001000
LOWMAP_X86_64_PZ1000_HIGH_RUN=0
LOWMAP_X86_64_PZ1000_HIGH_RESULT=RESULT lowmap page=4096 hits=10/12 sweep=253/255 reserve2g=fail:kr=1 prot4k=ok
LOWMAP_X86_64_PZ1000_HIGH_RESERVE_GAME=fail:kr=1
LOWMAP_X86_64_PZ1000_HIGH_IMAGE=code_near: 0x2489560 (main), stack_near: 0x208c34f40, heap_near: 0x600000bb8100
LOWMAP_X86_64_PZ1000_HIGH_NEED=7/8
LOWMAP_X86_64_PZ1000_RESERVE_FLAGS=-arch x86_64 -DLOWRES_STATIC -Wl,-pagezero_size,0x1000 -Wl,-image_base,0x100000000 -Wl,-segaddr,MACTEST_LOW,0x10000
LOWMAP_X86_64_PZ1000_RESERVE_LINK=0
LOWMAP_X86_64_PZ1000_RESERVE_PAGEZERO=0x0000000000001000
LOWMAP_X86_64_PZ1000_RESERVE_TEXT_VMADDR=0x0000000000001000
LOWMAP_X86_64_PZ1000_RESERVE_RUN=0
LOWMAP_X86_64_PZ1000_RESERVE_RESULT=RESULT lowmap page=4096 hits=9/12 sweep=123/127 reserve2g=fail:static prot4k=ok
LOWMAP_X86_64_PZ1000_RESERVE_RESERVE_GAME=fail
LOWMAP_X86_64_PZ1000_RESERVE_IMAGE=code_near: 0x4b5f5f0 (main), stack_near: 0x28d8ceff0, heap_near: 0x600002f64100
LOWMAP_X86_64_PZ1000_RESERVE_NEED=7/8
LOWMEM_ARM64_NATIVE=no
LOWMEM_ARM64_RESERVED=no
LOWMEM_X86_64_ROSETTA=partial
LOWMEM_X86_64_ROSETTA_RESERVED=partial
PROT4K_ARM64=skipped
PROT4K_X86_64_ROSETTA=ok
STEP_SECONDS=4
```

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

Nanoseconds per loop iteration (best of 3, lower is better); the ratio is how much slower the same loop is as x86_64 under Rosetta than as native arm64.

```text
BENCH_arm64_RUN=0
BENCH_arm64_int=1.895
BENCH_arm64_double=1.240
BENCH_arm64_longdouble=1.240
BENCH_arm64_sqrt=0.930
BENCH_arm64_mem32=1.781
BENCH_arm64_call=0.930
BENCH_arm64_atomic=6.821
BENCH_x86_64_RUN=signal 14 (ALRM: the probe hung for 60 s)
BENCH_x86_64_int=2.387
BENCH_x86_64_double=2.171
BENCH_x86_64_longdouble=80.637
BENCH_x86_64_sqrt=0.930
BENCH_x86_64_mem32=2.196
BENCH_x86_64_call=2.171
BENCH_x86_64_atomic=6.824
BENCH_RATIO_int=1.26
BENCH_RATIO_double=1.75
BENCH_RATIO_longdouble=65.03
BENCH_RATIO_mem32=1.23
BENCH_RATIO_call=2.33
BENCH_RATIO_atomic=1.00
STEP_SECONDS=66
```

| loop | arm64 native ns | x86_64 under Rosetta 2 ns | ratio x86_64/arm64 | Linux x86-64 reference ns |
| --- | --- | --- | --- | --- |
| int | 1.895 | 2.387 | 1.26 | 1.481 |
| double | 1.240 | 2.171 | 1.75 | 1.404 |
| longdouble | 1.240 | 80.637 | 65.03 | 1.639 |
| sqrt | 0.930 | 0.930 | 1.00 | 1.409 |
| mem32 | 1.781 | 2.196 | 1.23 | 1.237 |
| call | 0.930 | 2.171 | 2.33 | 0.939 |
| atomic | 6.821 | 6.824 | 1.00 | 4.206 |
| sse | - | - | - | 1.404 |
| x87trans | - | - | - | 46.317 |

## S5 toolkit portability (syntax only)

Each runtime-core C file of the toolkit compiled with -fsyntax-only for each architecture (nothing linked or run): what a port to this host would have to change.

```text
TOOLKIT_SOURCE=https://github.com/AntAir267/AntiStatic-Recomp-Toolkit
TOOLKIT_FETCH=0
TOOLKIT_COMMIT=d25ba47b3aed5440857643c29218168aae4fb567
TOOLKIT_SDL3_FLAGS=-I/opt/homebrew/include
TOOLKIT_SYNTAX_arm64=ok=1 failed=38 skipped=0
TOOLKIT_SYNTAX_x86_64=ok=13 failed=26 skipped=0
STEP_SECONDS=12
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
```

Raw outputs: raw/ (log.txt is the console log, commands.txt every command with its exit code).

Privacy scrub: done and checked (repository path, home path, login and host name replaced by ".", "~", USER, HOST).
