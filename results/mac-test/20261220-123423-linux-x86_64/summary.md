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
TOOLKIT_SYNTAX_x86_64=ok=38 failed=0 skipped=1
OS=linux
HW_ARCH=x86_64
STAMP=20261220-123423
MACTEST_VERSION=1
RUN_SECONDS=15
```

## S0 system

The host, its compiler and the tools a later port could use.

```text
MACTEST_VERSION=1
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
STEP_SECONDS=0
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
LOWMAP_X86_64_NATIVE_IMAGE=code_near: 0x5f353a62a74f (main), stack_near: 0x7ffda3ff9c1c, heap_near: 0x5f354cefe2b0
LOWMAP_X86_64_NATIVE_NEED=8/8
LOWMEM_ARM64_NATIVE=not-run
LOWMEM_X86_64_ROSETTA=not-run
LOWMEM_NATIVE=yes
PROT4K_NATIVE=ok
STEP_SECONDS=0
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

Nanoseconds per loop iteration (best of 3, lower is better); the ratio is how much slower the same loop is as x86_64 under Rosetta than as native arm64.

```text
BENCH_x86_64_RUN=0
BENCH_x86_64_int=1.441
BENCH_x86_64_double=1.402
BENCH_x86_64_longdouble=1.635
BENCH_x86_64_sqrt=1.404
BENCH_x86_64_mem32=1.265
BENCH_x86_64_call=0.957
BENCH_x86_64_atomic=4.206
BENCH_x86_64_sse=1.403
BENCH_x86_64_x87trans=45.246
STEP_SECONDS=7
```

| loop | arm64 native ns | x86_64 native ns | ratio x86_64/arm64 | Linux x86-64 reference ns |
| --- | --- | --- | --- | --- |
| int | - | 1.441 | - | 1.481 |
| double | - | 1.402 | - | 1.404 |
| longdouble | - | 1.635 | - | 1.639 |
| sqrt | - | 1.404 | - | 1.409 |
| mem32 | - | 1.265 | - | 1.237 |
| call | - | 0.957 | - | 0.939 |
| atomic | - | 4.206 | - | 4.206 |
| sse | - | 1.403 | - | 1.404 |
| x87trans | - | 45.246 | - | 46.317 |

## S5 toolkit portability (syntax only)

Each runtime-core C file of the toolkit compiled with -fsyntax-only for each architecture (nothing linked or run): what a port to this host would have to change.

```text
TOOLKIT_SOURCE=a local repository (MACTEST_TOOLKIT_URL)
TOOLKIT_FETCH=0
TOOLKIT_COMMIT=d25ba47b3aed5440857643c29218168aae4fb567
TOOLKIT_SDL3_FLAGS=none (win.c skipped)
TOOLKIT_SYNTAX_x86_64=ok=38 failed=0 skipped=1
STEP_SECONDS=7
```

Raw outputs: raw/ (log.txt is the console log, commands.txt every command with its exit code).

Privacy scrub: done and checked (repository path, home path, login and host name replaced by ".", "~", USER, HOST).
