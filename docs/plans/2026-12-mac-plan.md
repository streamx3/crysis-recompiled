# Plan 2026-12: the native build on an Apple Silicon Mac

Written 2026-12-25. Status: a plan. Nothing in it has been run on a Mac or compiled for macOS. It rests on the two
Mac test runs ([first](../experiments/2026-12-mac-test.md), [second](../experiments/2026-12-mac-test-2.md)) and on
reading our own source, the source of DXVK, SDL3, MoltenVK and KosmicKrisp, and their documentation. Labels:
**measured** (a result in `results/mac-test/`), **read** (in source or documentation), **inferred**, **unknown**.

The goal: the owner plays the native build on their Mac (Apple M1 Pro, macOS 27.3). Linux x86-64 stays the
workbench. Every build is made by the owner from their own copy of the game; no build is distributed.

Background documents: [portability audit](../mac/portability-audit.md) (every Linux-only dependency of our layers and
its macOS counterpart), [graphics route](../mac/graphics-route.md) (what DXVK needs, what the Mac offers, the ranked
options) and [input for the graphics probe](../mac/graphics-probe-input.md). The probe itself is in
[`scripts/mac/gfx/`](../../scripts/mac/gfx/README.md); the brief for the first Mac session is
[`scripts/mac/SESSION-TASK-3.md`](../../scripts/mac/SESSION-TASK-3.md).

## The route

1. **The same x86-64 program, under Rosetta 2.** A native arm64 program cannot have the game's 32-bit addresses: the
   kernel kills it with a small page zero (measured). A native arm64 build would need an address-offset mode, x87
   without an 80-bit type and a replacement for the SSE intrinsics. It is not planned now.
2. **The low 2 GB:** a small non-PIE x86-64 stub with a zero-fill segment over 0x00010000-0x7FFFFFFF loads the real
   program as a dylib. 20 of 20 runs clean. The segment must not be in the image that holds the code, or Rosetta
   translates it again at every launch (measured).
3. **Graphics:** the game's Direct3D 9 -> our bridge -> DXVK 3.1.1 with small macOS changes -> KosmicKrisp (Mesa's
   Vulkan driver on Metal), all x86-64 in one process. MoltenVK's main branch lacks four features DXVK 3.1.1 requires,
   two of them structural (read; the v1.4.2 release itself was not read). KosmicKrisp lacks one, `fillModeNonSolid`,
   in two nearby source states (read); the source of the release binary to be loaded was not read, so the probe
   measures it. The game used solid fill only in every run recorded so far. Whether KosmicKrisp works inside a
   Rosetta process, with the low 2 GB taken, is unknown: the first Mac session answers it.
4. **Portability in our layers:** every Linux-only call gets a portable form, built and tested on Linux first. The
   memory layer must map pieces again instead of relying on `madvise` to zero them (measured: it does not zero under
   Rosetta).
5. **Speed:** x87 under Rosetta costs 7.5 to 224 ns per instruction against 0.16 to 3.4 ns in SSE2 double (measured).
   A mode that computes x87 in double is the fix. How much it buys depends on how often the game's x87 code runs,
   which is measured first.

## Stages

| Id | Stage | Where | Needs | Exit test (yes or no) | Size, working days |
|---|---|---|---|---|---|
| L1 | The unified Linux state published (window and resolution round, x87 stack rule, server on the same patch series) | Linux | - | in progress | - |
| L2a | Portable host layer, reserved-range memory mode, stub + shared-library shape: server and shared code | Linux | L1 | the server in its new shape, built with gcc and clang, passes its existing runs with the same log events | 5 to 13 |
| L2b | Client-only portable items (every SDL window call made off the main thread deferred to it, macOS SDL hints, remaining link wraps) | Linux | L2a | the client in its new shape completes the timedemo with the same events, not more than 5 % slower | 1.5 to 3 |
| L3a | Dynamic count of x87 instructions per module and thread; control-word log | Linux | - (can run now) | the share is known; it decides L3b | 0.5 to 1.5 |
| L3b | The x87-in-double mode, tested against the 80-bit mode | Linux | L3a | same game events, pictures indistinguishable, all levels reach the end of a scripted walk | 7 to 14 |
| L4 | Graphics glue as numbered diffs (DXVK macOS changes, bridge, loader shim) | Linux | M1 | Linux gives the same adapter answers and pictures as before | 1 to 3 |
| M0 | The owner provides a clone, agrees the downloads, later puts the game copy and the generated C on the Mac | owner | - | all in place | hours |
| M1 | Graphics probe (no game files), also in the game's process shape (the low 2 GB taken by the stub) | Mac | M0 | an x86-64 Vulkan driver makes a device under Rosetta, the Direct3D 9 probe passes through DXVK, and nothing lands in the low 2 GB | 1 to 2.5 |
| M2a | Compile and trial-link timing of the generated C with Apple's tools; the toolkit's self-tests | Mac | M0 | every file compiles; time and memory known; the self-tests pass | 0.5 to 1.5 |
| M2b | The runtime for macOS x86-64; the headless server loads a map under Rosetta, timed against Linux | Mac | L2a | three runs load the map with the Linux log events and exit 0 | 2 to 5 |
| M3 | The client: first frame, menu, level, timedemo | Mac | M2b, L2b, L4, M1 | the timedemo completes; pictures match Linux | 3 to 8 |
| M4 | Speed and feel: double-mode build, first launch, frame rate, input, sound, display | Mac | M3, L3b | numbers measured, and the owner finds it playable | 3 to 7 |
| M5 | The owner plays from their own folder with a start script | Mac | M4 | the owner starts, saves, loads and quits without help | 1 to 2 |

A working day is one focused session of 6 to 8 hours. The ranges assume Linux build times as measured so far and
at most one or two faults per stage of the kind seen before. They are estimates.

**Gate after M1:** if no Vulkan driver works inside an x86-64 process under Rosetta, Mac-only work pauses and the
fallbacks are studied: a Vulkan loader instead of loading the driver directly, KosmicKrisp built from source, DXVK
with more feature relaxations, a Direct3D 9 on Metal implementation behind our bridge, or a renderer in a separate
native process.

## Critical path and parallel work

- Critical path after L1: **L2a -> M2b -> M3 -> M4 -> M5**, about 14 to 35 working days, with L2b and L4 done on Linux
  while M2b runs on the Mac.
- **The Mac can start now:** M1 and its optional cheap questions (linker, memory, signals, timers, tools, a macOS
  syntax check of our own public tree) need neither game files nor generated C. M2a needs only the generated C on
  the Mac.
- L3a can run on Linux now; L2a follows L1. L3b joins only at M4.

## Risks, most costly first

| Risk | Retired by |
|---|---|
| No Vulkan on Metal inside an x86-64 process under Rosetta, or not with the low 2 GB taken | M1, step 1 |
| Speed: x87 emulation and first-use shader compiling make it unplayable | L3a on Linux, M4 on the Mac |
| DXVK on KosmicKrisp draws this game wrongly beyond what the probe covers | M1 step 2, then M3's pictures |
| Rosetta stops being general-purpose after macOS 27 ([Apple](https://developer.apple.com/documentation/apple-silicon/about-the-rosetta-translation-environment): general-purpose "through macOS 27", then a subset aimed at older unmaintained games, which a newly built program probably is not: inferred); KosmicKrisp needs macOS 26 or later, so the route fits macOS 26 and 27 | none technical; keep the portable layer ready for a later arm64 build |
| Apple's linker: no wrap option, undefined weak references, a 107 MB dylib with 80,000 symbols | L2a on Linux, the M1 linker questions, M2a/M2b |
| Linux calls that compile on macOS and then misbehave (zero fill, thread ids, monotonic deadlines, file limit) | L2a with Linux tests, M2b's log comparison |
| The double mode changes game behaviour | L3b's tests |
| No memory above 2 GB with today's stub | all levels on Linux without it; a larger segment tested on the Mac |
| SDL3's macOS backend called from other threads (resize, show, hide, title) | L2b, M1's surface check on a second thread |

## Not covered

How the owner moves files to the Mac, the exact content of L1, and anything that only a run on the Mac can show.
