# Task for a session on the Mac

You are working on an Apple Silicon Mac, in a clone of this repository. Another session works on a Linux
machine and reads what you push. You have no other context: everything you need is in this file and in the
files it names. Read these first:

- `docs/experiments/2026-12-mac-test.md`: what the first run on this Mac found, and the faults of that test.
- `scripts/mac/README.md` and `scripts/mac/mac-test.sh`: the test that produced it (probes in `probes/`).
- `results/mac-test/20261220-133326-macos-arm64/`: the raw results of the first run.
- `docs/experiments/2026-12-runtime-bakeoff.md`, section 11: why this matters.

## Background in five lines

The project recompiles the 32-bit Windows game Crysis (2007) into C and runs it natively. The runtime keeps
the game's memory at its original 32-bit addresses (program at 0x00400000, DLLs at 0x10000000 and
0x30000000 to 0x3A000000, Windows' shared page at 0x7FFE0000), so a game address is a host pointer. On this
Mac a native arm64 program cannot have those addresses at all. An x86-64 program under Rosetta 2 can, from
48 MB up, but the first test's own link got in the way of the rest. The route to this Mac is therefore the
x86-64 build under Rosetta, and two things need to be known before anyone builds on that.

## Rules

- This is the owner's main machine. No sudo, nothing installed, no system settings changed, nothing written
  outside this clone (build products in `build/`, which git ignores). If a step would need any of that,
  stop and write it under "Questions" in the report.
- No game files are on this Mac and none are needed. Do not download anything except, if you need it, the
  toolkit that `mac-test.sh` already fetches (pinned commit, compile only, never run).
- The repository is public. Nothing you commit may contain the user's name, login, computer name or home
  path. Use the scrub in `mac-test.sh` for result files and check with grep before committing.
- Commit to `master` only files under `scripts/mac/`, `results/mac-test/` and `docs/experiments/`. Ask the
  user before each push.
- Report only what you ran and saw. State what was not checked. No estimates presented as measurements.

## Goal 1 (the main one): a link recipe that gives the whole low 2 GB under Rosetta

Find a way to build an x86-64 program so that, run under Rosetta 2, the range 0x00010000 to 0x7FFFFFFF is
the program's own to use from the first line of `main`, and nothing else ever lands in it.

What the first run showed (do not repeat it, build on it):

- With a position-independent executable and `-Wl,-pagezero_size,0x1000`, the image is placed right after
  `__PAGEZERO` and slid by the loader; `ld` says "Linking with PIE, -image_base will be ignored"; everything
  below the slid image answers `KERN_INVALID_ADDRESS` to `vm_allocate`, as if page zero had grown.
- A zero-fill segment of the program's own over the range (`.zerofill` plus `-Wl,-segaddr`, see
  `probes/lowmap.c`, `LOWRES_STATIC`) works as a mechanism but slid by 75 MB with the image.
- Protection of single 4 KiB pieces is exact under Rosetta.

Candidates to try, in this order, each as its own probe build:

1. A non-PIE link: `-Wl,-no_pie`, `-Wl,-pagezero_size,0x1000`, `-Wl,-image_base,<above 4 GB, for example
   0x200000000>`, with and without the reserved zero-fill segment. Record every linker warning. If `ld`
   refuses `-no_pie` for the default deployment target, try an older `-mmacosx-version-min`, and say which
   one was needed.
2. A PIE that re-executes itself once with address randomisation off (`posix_spawn` with
   `POSIX_SPAWN_SETEXEC` and `_POSIX_SPAWN_DISABLE_ASLR`), with the reserved segment.
3. A small stub executable that owns the low range (by 1 or 2) and loads the real program as a dynamic
   library.

For each candidate that runs, measure and tabulate:

- the 8 needed addresses and the 16 MiB sweep, as `lowmap.c` does;
- where these land: the image, the loader, the heap (`malloc(64)`, `malloc(1 << 30)`), `mmap` without a
  hint (64 KiB and 1 GiB), the main stack, the stack of a new thread, a dynamic library loaded with
  `dlopen` (build a small one), thread-local storage;
- the same after the program has reserved the range and then released and re-mapped pieces of it, as a
  loader would for 20 modules;
- 20 consecutive runs: identical or not.

Done means: one recipe, written as the exact compiler and linker command line, under which all of
0x00010000 to 0x7FFFFFFF is usable and stays free of everything else in 20 of 20 runs; or a clear statement
of what could not be made to work and what the closest result was.

## Goal 2: the missing speed numbers

- Fix `probes/bench.c`: its `sse` loop never finished under Rosetta in the first run. Suspected cause: the
  calibration call's result is unused, the loop has no side effects, and Apple clang removes it, so the
  iteration count runs away. Confirm or refute, fix, and make each loop safe on its own (one hang must not
  lose the other loops).
- Then measure under Rosetta and natively: the `sse` and `x87trans` loops, and the cost of single x87
  instructions in a tight loop (`fld`/`fstp` of a double, `fadd`, `fmul`, `fdiv`, `fild`/`fistp`, `fcomi`,
  `fsqrt`, `fsin`), each next to the same work done in double with SSE2. The question behind it: how much
  faster would a mode that computes x87 in double be under Rosetta.
- First-launch cost: Rosetta translates a program when it first runs. Build x86-64 programs with about
  5, 20 and 80 MB of machine code (generate C in the style of `loop_mem32` in `bench.c`, many functions;
  compile at `-O1`) and time the first launch and the second launch of each. The real game build will
  have a few hundred MB of code.

## Goal 3 (only if time is left): the next layer of porting errors

The first run compiled the toolkit's runtime files with `-fsyntax-only`: 26 of 39 fail for x86-64 on macOS,
12 of them at the compiler's error limit because one macro (`section("api_names")` in
`runtime/win32/runtime.h`) floods the output. In a copy under `build/`, give that macro a Mach-O form
(`"__DATA,api_names"`), raise `-ferror-limit`, compile again syntax-only, and list what is left per file,
grouped by cause. Nothing from the toolkit is linked or run.

## What to deliver

- Probes and script changes under `scripts/mac/`, so that `bash scripts/mac/mac-test.sh` repeats your final
  measurements in one run (raise `MACTEST_VERSION` to 2). Keep it working on Linux: the Linux session will
  run it there for the reference numbers.
- The results folder of your final run under `results/mac-test/`, scrubbed.
- `docs/experiments/2026-12-mac-test-2.md`: what you ran, the tables, the recipe, what failed, what was
  not checked, and a "Questions" section for anything the Linux session or the user must decide. Plain
  English, short sentences, numbers with their source file.
- Then commit, and push when the user says so.
