# crysis-recompiled

Tooling to run and improve the original Crysis (2007) for people who own the game. The
first goal is to run the original game better on Linux today, through Proton, with
repeatable measurements. The longer-term goal is native builds produced by static
recompilation of the game's own binaries. Correct resolution and display-mode handling
(windowed sizes, native panel modes, the DX10 renderer's settings) is a goal on both paths.

## You must own the game

This repository contains no game files, no builds and nothing that makes the game playable
without your own copy. The checking scripts (`scripts/manifest`, `scripts/provenance`) and
the examples of the lift scripts read your own installation (`CRYSIS_GAME`); the Proton
runs and the native server and client read the game from `$CRYSIS_WORK/game`, a copy of
your installation that you make yourself (another folder can be named with `GAME_DIR`,
`SERVER_GAME` or `CLIENT_GAME`). Output goes to the work folder you choose
(`CRYSIS_WORK`). Output lifted from the game binaries (generated C and anything derived
from it) is not distributed here. The only game-related data in this repository are file
names, sizes, hashes and header values of the GOG build 6156 executables and DLLs
(`config/`), used to check that you have the same build.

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
  replaced. It boots, loads `multiplayer/ia/armada` (about 1.1 s with one server on the
  machine, measured with the round-2 binary) and shuts down through the Windows
  console-control path. The published state is the fourth round of the server work: in its
  last series 30 of 30 boots loaded the map with 0 crashes, and its independent check booted
  it 172 times: all ended with host status 0, and every stop after the level was loaded
  detached all 16 DLLs, but 2 of the 121 stopped during start-up or level load were ended by
  the 10 s watchdog (attributed to the game's own spin lock) and 15 by the abandoned-critical-section rule.
  The earlier 52-of-52 independent check was of the round-2 binary. Known faults that remain
  are listed in the port README. No client has connected yet. How to build it from your own copy:
  [port/README.md](port/README.md). Write-up:
  [docs/experiments/2026-12-native-server.md](docs/experiments/2026-12-native-server.md).
- Native client (32-bit modules, DX9): 27 modules (the launcher, the game's DLLs, Wine's C
  runtime and Microsoft's d3dx9_34.dll) translated, 80,458 functions, linked with the
  toolkit's runtime, the Direct3D 9 bridge into natively built DXVK 3.1.1, and sound on
  SDL3. The published state is the second merged build ("merged2") with a translator fix for
  its one crash (program `0ad97c3b...`). In scripted test runs (headless compositor, sound
  captured to a file) merged2 went in one run from the main menu through NEW GAME, the intro
  video with its 5.1 sound folded to stereo, the level `island` and its intro, player control,
  looking, moving, quick save and load, back to the main menu and QUIT, ending with status 0;
  firing was shown in separate play runs. An independent check of merged2 rebuilt its sources
  from the recorded diffs, relinked the program to the same SHA-256, found no game code changed
  beyond the launcher's patches, and repeated the main runs: START GAME 3 of 3, 10 of 10 level
  runs and 3 of 3 timedemos ending with status 0, a play run with fire, F5, F9 and QUIT, a
  15-minute session. A clean-room build of merged2 from the published instructions gave a
  program bit-identical to the work build's.
  Fixed after merged2: the game stopped with a FATAL error when it reloaded the last save after
  the player died in the water. The cause was a translator defect in the x87 stack model; the
  fixed program came through 11 of 11 deaths (8 of them of the kinds that crashed merged2) and
  the same scripted path to status 0. An independent check of the fixed program confirmed the
  fix (every death it caused, 16 in all, was followed by the reload and more play, status 0;
  merged2's program crashed 2 of 2 times on the same script) and found the translator rule of
  the fix right but not complete: four of five small test programs of its own fail with the
  fixed toolkit by the same mechanism, though a scan found no such case in the 27 modules of
  this build. A second clean-room build from the published instructions gave a program
  bit-identical to the fixed work build. On the idle machine, at 1280x800, the fixed program's
  mean was 2.0 % lower than merged2's (the mean lower in every pass; at 1920x1200 passes 2-3
  equal), inside the run-to-run spread; with two runs per side a difference of this size is
  neither shown nor excluded.
  The desktop path (X11, real X input events, full screen, a sound server with a null sink)
  was rehearsed inside the sandbox with another runner; the published desktop runner has only
  been dry-run. On 2026-12-24 the owner of the test machine played the fixed program on its real
  desktop for the first time (an X11 session with Cinnamon at 1920x1200, PipeWire), started with
  the rehearsal's sandboxed runner, which is not published: the level `island` past three
  enemy soldiers (the owner's report), 0 FATAL lines; "everything looks nice" is the
  owner's judgement; nothing was reported about the sound. Two faults showed there, both open in
  the published state (a fix is being worked on): after a change of resolution in full screen
  the pointer stays held to the old size, so the lower menu items cannot be reached; and
  switching with Alt+Tab felt very unresponsive to the owner (a likely reason, INFERRED: while
  its window is not focused the game draws very rarely, and the runtime reads the host's events
  only once per frame).
  Open: the two faults of the desktop session above; the logo videos and the 5.1 setting cannot
  be reached; quick loads pause for seconds (seen on the shared test machine only, not timed on
  an idle one); the mouse wheel scrolls no list, which the original under Proton does not do
  either (one check by the owner, not repeated).
  Frame rate on the idle machine (island GPU timedemo, 1280x800, passes 1-3 of 2,000 frames):
  on 2026-12-21 the first merged build gave 54.6 / 54.1 / 53.8 fps against 43.9 / 45.8 / 46.7
  under Proton (one run per cell). On 2026-12-22, with the GPU held by its power limit for
  most of every run, the first merged build and merged2 both gave about 46-49 fps in their
  steady runs (two runs each, alternately; no Proton run that day), and later that day merged2
  and the fixed program gave 46.3-48.9 and 45.3-48.4 fps (two runs each, alternately, the
  same conditions). The native figures thus
  changed by 10-17 % from one day to the next, about as much as the gap to Proton, and the two
  set-ups also differ in ways listed, with all conditions, in the client document.
  How to build it: [port/CLIENT.md](port/CLIENT.md). Write-up, with pictures:
  [docs/experiments/2026-12-native-client.md](docs/experiments/2026-12-native-client.md).
- Not done: a warm-cache re-run of the 64-bit DX9 benchmark at the baseline resolution, a
  client connecting to the native server, the 64-bit and DX10 paths natively, the in-game
  resolution list under Proton; in the native client: inland play, AI fights, vehicles, later
  levels, the published desktop runner itself, a Wayland desktop session, other graphics cards,
  play on the real desktop beyond the point the owner reached, and a judgement of the sound by
  ear.

Details and all numbers: [docs/experiments/2026-12-baseline-and-lift.md](docs/experiments/2026-12-baseline-and-lift.md).
Runtime bake-off (AntiStatic against pcrecomp on ijl15.dll and a lifted Wine msvcr80.dll):
[docs/experiments/2026-12-runtime-bakeoff.md](docs/experiments/2026-12-runtime-bakeoff.md). Play-test notes under
Proton: [docs/experiments/2026-12-proton-notes.md](docs/experiments/2026-12-proton-notes.md). Host test on an
Apple Silicon Mac (memory layout, x87 and SSE under Rosetta 2, speed):
[docs/experiments/2026-12-mac-test.md](docs/experiments/2026-12-mac-test.md).
Plan for the build on an Apple Silicon Mac (x86-64 under Rosetta 2; nothing of it has run on a Mac yet), with
its background documents, a graphics probe proven on Linux and the brief for the first session on the Mac:
[docs/plans/2026-12-mac-plan.md](docs/plans/2026-12-mac-plan.md).

## Repository layout

    config/                 modules.sha256 and pe-summary.tsv for Bin32/ and Bin64/ of GOG build 6156
    docs/experiments/       experiment reports
    docs/img/client/        pictures of the native client used in its write-up (game frames scaled down to at most
                            960 pixels wide)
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
    scripts/mac/gfx/        graphics probe for the Mac (Vulkan capability dump, Direct3D 9 probe through DXVK)
    results/mac-test/       results of that test, one folder per run
    port/                   native Linux build of the 32-bit headless server: build config, toolkit diffs,
                            host code, scripts, test suites (see port/README.md); the native client in
                            port/client/ (see port/CLIENT.md)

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
