# crysis-recompiled

Tooling to run and improve the original Crysis (2007) for people who own the game. The
first goal is to run the original game better on Linux today, through Proton, with
repeatable measurements. The longer-term goal is native builds produced by static
recompilation of the game's own binaries. Correct resolution and display-mode handling
(windowed sizes, native panel modes, the DX10 renderer's settings) is a goal on both paths.

## You must own the game

This repository contains no game files, no builds and nothing that makes the game
playable without your own copy. Every script reads your own installation (`CRYSIS_GAME`)
and writes to a work folder you choose (`CRYSIS_WORK`). Output lifted from the game
binaries (generated C and anything derived from it) is not distributed here. The only
game-related data in this repository are file names, sizes, hashes and header values of
the GOG build 6156 executables and DLLs (`config/`), used to check that you have the
same build.

## Status (December 2026)

- Proton baseline (GOG build 6156, Proton Experimental, DXVK v3.2.1, Intel Meteor Lake
  integrated graphics, 1280x800 windowed, island GPU timedemo):
  - 64-bit DX9 ran: timedemo average FPS 23.76 / 41.79 / 46.38 / 36.40 (first run on cold
    shader caches), level load 30.27 s.
  - 32-bit DX9 ran: 42.34 / 55.82 / 50.45 / 54.32, level load 15.79 s (warm caches, so not
    directly comparable with the 64-bit run).
  - 64-bit DX10 did not render in the baseline runs (8 attempts, made while the screen was
    locked: a DirectInput hang while the game window has no focus). It runs from an unlocked
    session. At 1920x1200 windowed with Microsoft's D3DX DLLs in the prefix: DX10 38.2 FPS
    average (lowest 31.2), DX9 34.0 (lowest 24.0).
  - Under DX9 with Wine's own D3DX DLL, water and fog rendered wrong in a play test;
    `scripts/baseline/install-ms-d3dx.sh` installs Microsoft's. Not yet confirmed in play.
  - The engine hangs on quit after a timedemo.
- Lift experiment with pcrecomp (commit 5c61db4) on CryInput.dll and CrySystem.dll, both
  bitnesses, without patching the tool:
  - All four lifts finished with 0 lifter errors. CryInput 32-bit: 922 functions, 1
    untranslated instruction. CrySystem 32-bit: 11,945 functions, 12 untranslated.
    CryInput 64-bit: 180 functions, 0 untranslated. CrySystem 64-bit: 6,169 functions,
    127 untranslated sites at 56 addresses.
  - The generated C passes `gcc -fsyntax-only`, except for one MSVC-only file per 32-bit
    lift. The 32-bit output was compiled only as x86-64 ("based" mode).
  - Nothing has been linked or run. The 64-bit output references runtime symbols that
    pcrecomp does not define.
- Runtime sizing: the 32-bit game imports 907 unique functions, 499 of them from Windows
  system DLLs; four existing recompilation runtimes each declare 311-351 of those 499
  (source read, not run). A headless server start with one map load calls 229 unique API
  functions from 15 game modules, with no renderer, sound or input module loaded.
- Runtime bake-off: pcrecomp and the AntiStatic Recomp Toolkit each ran the game's lifted
  `ijl15.dll` (JPEG decode, byte-identical output between the two) and a lifted Wine
  `msvcr80.dll` (19 of 20 C-runtime tests pass on both, 1 not run) natively on Linux.
  AntiStatic was about 11-12 times faster at default flags and stops on an untranslated
  instruction where pcrecomp continues with a wrong result. AntiStatic also translated 16
  game modules in one run (53,154 functions; all 401 files compile; not linked or run).
  Decision: build on AntiStatic, Linux first; first target the 32-bit headless server.
- Native server: the 32-bit headless server (17 modules, 57,268 functions translated,
  Wine's C runtime included) runs as a native Linux x86-64 program, with no game function
  replaced. It boots, loads `multiplayer/ia/armada` (about 1.1 s alone, measured with the round-2 binary; 1.6 to 13.6 s with
  4 servers at a time on a machine loaded by other jobs) and shuts down through the Windows
  console-control path. The published state is the fourth round of the server work: in its
  last series 30 of 30 boots loaded the map with 0 crashes, and its independent check booted
  it 172 times: all ended with host status 0, and every stop after the level was loaded
  detached all 16 DLLs, but 2 of the 121 stopped during start-up or level load were ended by
  the 10 s watchdog (attributed to the game's own spin lock) and 15 by the abandoned-critical-section rule.
  The earlier 52-of-52 independent check was of the round-2 binary. Known faults that remain
  are listed in the port README. No client has connected yet. How to build it from your own copy:
  [port/README.md](port/README.md). Write-up:
  [docs/experiments/2026-12-native-server.md](docs/experiments/2026-12-native-server.md).
- Not done: a native build of the game client (renderer, sound, input), a warm-cache
  re-run of the 64-bit DX9 benchmark at the baseline resolution, the in-game resolution list.

Details and all numbers: [docs/experiments/2026-12-baseline-and-lift.md](docs/experiments/2026-12-baseline-and-lift.md).
Runtime bake-off (AntiStatic against pcrecomp on ijl15.dll and a lifted Wine msvcr80.dll):
[docs/experiments/2026-12-runtime-bakeoff.md](docs/experiments/2026-12-runtime-bakeoff.md). Play-test notes under
Proton: [docs/experiments/2026-12-proton-notes.md](docs/experiments/2026-12-proton-notes.md). Host test on an
Apple Silicon Mac (memory layout, x87 and SSE under Rosetta 2, speed):
[docs/experiments/2026-12-mac-test.md](docs/experiments/2026-12-mac-test.md).

## Repository layout

    config/                 modules.sha256 and pe-summary.tsv for Bin32/ and Bin64/ of GOG build 6156
    docs/experiments/       experiment reports
    scripts/env.example.sh  environment variables used by all scripts (copy, edit, source)
    scripts/baseline/       Proton launcher, benchmark harness, window capture helpers
    scripts/manifest/       writes the files in config/ from your installation
    scripts/provenance/     read-only PE fingerprint check (checksum, signer, sha256)
    scripts/lift/pcrecomp32 driver and measurement scripts for pcrecomp's 32-bit path
    scripts/lift/pcrecomp64 measurement scripts for pcrecomp's 64-bit path
    scripts/verify/         independent recount of lifted output (census, .pdata)
    scripts/bakeoff/        sandbox (bubblewrap) and test-JPEG generator for the runtime bake-off
    scripts/compare/        function-discovery comparison of two lifters
    scripts/analysis/       API-coverage matchers and module/CRT header facts
    experiments/runtime-bakeoff/  host-side harnesses, shims and toolkit diffs of the runtime bake-off
    scripts/mac/            one-command host test for an Apple Silicon Mac (also runs on Linux)
    results/mac-test/       results of that test, one folder per run
    port/                   native Linux build of the 32-bit headless server: build config, toolkit diffs,
                            host code, scripts, test suites (see port/README.md)

## Reproducing the Proton baseline

Set up Proton Experimental and the Steam Linux Runtime 4.0 under one folder (layout in
`scripts/env.example.sh`), and copy your game to `$CRYSIS_WORK/game` (the engine writes
`Game.log` into the game folder). Then, from an unlocked desktop session:

    cp scripts/env.example.sh scripts/env.sh    # edit the paths
    . scripts/env.sh
    REPO=$PWD; (cd "$CRYSIS_GAME" && sha256sum -c --quiet "$REPO/config/modules.sha256")   # same build?

    # Run A: 64-bit DX9, Run B: 32-bit DX9 (island GPU timedemo, 1280x800 windowed, 700 s limit)
    bash scripts/baseline/run-bench.sh A_bin64_dx9 64 dx9 700 -DEVMODE +map island +exec benchmark_gpu
    bash scripts/baseline/run-bench.sh B_bin32_dx9 32 dx9 700 -DEVMODE +map island +exec benchmark_gpu

    # play: 64-bit DX9 windowed (see the script header for options)
    bash scripts/baseline/run-crysis-proton.sh 64 dx9 --windowed --size 1280x800

Results go to `$CRYSIS_WORK/baseline/runs/<label>/`; the per-run FPS values are in
`benchmark_gpu.log` there. The harness stops the game 20 s after the timedemo result is
written, because the engine hangs on quit.

## Requirements

- Linux x86-64 with a Vulkan driver
- Proton Experimental and Steam Linux Runtime 4.0 (for the baseline scripts)
- X11 tools `xwininfo`, `xprop`, `xwd`, `xrandr`; `pactl`; python-xlib (for `activate_window.py`)
- Python 3 with pefile and capstone (unicorn and lief for parts of pcrecomp)
- gcc (compile checks of lifted output)
- binutils `objdump` (for `scripts/verify/census.py`)
- your own copy of Crysis (the experiment used the GOG release, build 6156)
