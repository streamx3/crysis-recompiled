# Experiment 2026-12: host test on an Apple Silicon Mac

One run of `scripts/mac/mac-test.sh` (version 1) on 2026-12-20. Raw results:
`results/mac-test/20261220-133326-macos-arm64/`. Linux baseline of the same script:
`results/mac-test/20261220-123423-linux-x86_64/`. What the script does: `scripts/mac/README.md`.

Machine: Apple M1 Pro (6 performance + 2 efficiency cores), 32 GB, macOS 27.3, Apple clang 21.0.0,
Rosetta 2 installed. Run time 89 s.

## Question

The runtime chosen for the Linux build (section 11 of the
[runtime bake-off](2026-12-runtime-bakeoff.md)) assumes an x86-64 host: game memory at its original 32-bit
addresses, x87 arithmetic in the host's 80-bit `long double`, SSE intrinsics used directly. Which route to
Apple Silicon does that leave open: the same x86-64 program under Rosetta 2, or a native arm64 build?

## Results

| Measured | Native arm64 | x86-64 under Rosetta 2 |
|---|---|---|
| Page size | 16 KiB | 4 KiB |
| Low 4 GB with the default link (4 GB `__PAGEZERO`) | nothing mappable (0 of 255 steps) | nothing mappable (0 of 255) |
| Program linked with a small `__PAGEZERO` | killed by the kernel at start (signal 9), all 5 variants | runs |
| Game addresses mappable, small `__PAGEZERO` | - | 7 of the 8 needed; everything from 0x03000000 to 4 GB (253 of 255 steps); the lowest 48 MB not |
| Protection of a single 4 KiB piece | not tested (no low page) | exact |
| `long double` | 64-bit (same as double) | 80-bit |
| x87 basic arithmetic, precision control, rounding control, status flags (185 lines) | - | 0 differences from Intel hardware |
| x87 transcendentals (27 lines) | - | 3 differ: `fptan(1)` by 1 unit in the last place, `fyl2xp1` twice (one by about 46,000 units in the last place) |
| SSE to SSE4.2 results and MXCSR behaviour (65 lines) | `immintrin.h` does not compile | 0 differences |
| `rcpps`/`rsqrtps`/`rcpss`/`rsqrtss` approximations (4 lines) | - | 3 differ (they also differ between Intel and AMD) |
| cpuid | - | GenuineIntel, "VirtualApple", SSE4.2 and POPCNT yes; AVX, AVX2, FMA, F16C, BMI2 no |
| Toolkit runtime files passing a syntax-only compile (39) | 1 | 13 |

Speed, nanoseconds per loop iteration, best of 3 (the Linux column is the Intel Core Ultra 5 125U of the
baseline):

| Loop | Native arm64 | x86-64 under Rosetta | Rosetta / native | Linux x86-64 |
|---|---|---|---|---|
| int | 1.895 | 2.387 | 1.26 | 1.481 |
| double | 1.240 | 2.171 | 1.75 | 1.404 |
| long double (x87 under Rosetta) | 1.240 | 80.637 | 65.03 | 1.639 |
| sqrt | 0.930 | 0.930 | 1.00 | 1.409 |
| mem32 (the style of translated code) | 1.781 | 2.196 | 1.23 | 1.237 |
| indirect call | 0.930 | 2.171 | 2.33 | 0.939 |
| atomic add | 6.821 | 6.824 | 1.00 | 4.206 |
| sse, x87 transcendental | - | not measured (see faults) | - | 1.404, 46.3 |

Why the toolkit files fail the syntax check (most frequent messages):

- arm64 (38 of 39 fail): the x86 intrinsics header (74), vector-type conversions that follow from it (591),
  x86 inline assembly constraints (37), plus the Linux-only items below.
- x86-64 on macOS (26 of 39 fail): one macro that names an ELF section (`section("api_names")`, 299 errors,
  Mach-O wants `segment,section`), and about a dozen Linux-only calls: `MAP_FIXED_NOREPLACE` (3),
  `clock_nanosleep`/`TIMER_ABSTIME` (4), `gettid` (2), `sys/prctl.h`, `SYS_tgkill`, the signal-context
  register names, `process_vm_readv`. Twelve files hit the compiler's error limit, so more may hide behind
  the section macro.

How much of the game's code is x87 at all (static count over the 16 translated modules, 4,262,369
instructions, by capstone mnemonic): 177,167 x87 instructions (4.2%, more than half of them `fld`/`fstp`)
against 629,832 SSE floating-point instructions (14.8%). CryPhysics has the highest x87 share (16.8%).
1,488 are transcendental or remainder instructions. This says nothing about how often they run.

## Reading

- **Native arm64 cannot use the game's addresses as host pointers.** The kernel refuses to start an arm64
  program with a `__PAGEZERO` smaller than 4 GB, and nothing below 4 GB can be mapped with the default.
  A native build therefore needs an address-offset mode in the translator and runtime, an answer for x87
  without an 80-bit type, a replacement for the SSE intrinsics, and has 16 KiB pages where Windows code
  expects 4 KiB. That is a rework of three layers, not a port.
- **Under Rosetta 2 the runtime's assumptions hold.** Low memory is mappable, 4 KiB protection is exact,
  x87 with the game's control word and all SSE results are bit-identical to Intel hardware. The three x87
  transcendental differences and the three approximation differences are in instructions the toolkit can
  already compute portably (`PORT_X87_PORTABLE`, `PORT_SSE_PORTABLE`).
- **The lowest 48 MB was not available in this run because of the probe's own link.** With a
  position-independent executable the linker ignores `-image_base` ("Linking with PIE, -image_base will be
  ignored"), puts the image right after `__PAGEZERO` and the loader slides it; the kernel then treats
  everything below the slid image as page zero (`KERN_INVALID_ADDRESS` for 0x00010000 to 0x02000000). The
  variant with a zero-fill segment of its own over the low 2 GB worked as a mechanism (release and remap,
  protection changes and 4 KiB protection inside it all passed) but slid by 75 MB with the image, for the
  same reason. Wine's loader for macOS solved the same problem with a non-PIE link. Not yet tested here.
- **Cost under Rosetta:** ordinary integer and memory code about 1.25 times native arm64, double arithmetic
  1.75 times, indirect calls 2.3 times, and x87 arithmetic about 65 times (software emulation: about 80 ns
  per multiply-add). Double arithmetic under Rosetta is 37 times faster than x87 under Rosetta, so a mode
  that computes x87 in double would remove most of that cost; the same mode is the first thing a native
  arm64 build needs.
- **Porting the runtime to macOS x86-64** is a contained job by this evidence: one section macro and about
  a dozen Linux-only calls in 26 files (window, sound and renderer files were not part of the check).

## Faults in the test itself

- The "high" variants meant to keep the image at 4 GB did not: `-image_base` is ignored for PIE.
- The speed probe's x86-64 run was killed by its own 60 s alarm in the `sse` loop, so `sse` and
  `x87trans` have no Rosetta numbers. Suspected cause, not proven: the calibration call's result is unused
  and the loop has no side effects, so the compiler may remove it and the iteration count runs away.
- AVX2 was not tested: Rosetta's cpuid did not report it.

## Open

- Does a non-PIE x86-64 link (`-no_pie`, small `__PAGEZERO`, image above 4 GB, the low 2 GB reserved by a
  segment or at start) give all of 0x00010000 to 0x7FFFFFFF under Rosetta on this macOS?
- Where do the loader, heap, thread stacks and a large library land in such a program?
- How much of the game's run time is x87 (a dynamic count on Linux would tell)?
- Speed of x87 transcendentals and of packed SSE under Rosetta.
