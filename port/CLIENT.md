# Native Linux build of the Crysis client (GOG build 6156, 32-bit modules)

This file describes how we turn the original 32-bit client of Crysis (2007) into a native Linux x86-64 program by
static recompilation, and what that program does. The program is a single player client: the game's launcher
`Crysis.exe`, its engine and game DLLs, the Direct3D 9 renderer, FMOD and the CRI video player. The repository holds
our part of it:

- the build configuration of the 27 modules;
- our changes to the AntiStatic Recomp Toolkit, as diffs;
- the host-side code (Windows functions, sockets, start-up glue, scripted input);
- the table and the tool for the launcher's byte patches;
- the scripts that prepare the modules, build the dependencies, translate, build and run;
- our guest tests;
- the scripted-input files of the test runs.

The game's x86 code is translated to C and compiled. It runs as native code linked with the toolkit's runtime,
which stands in for Windows. Guest pointers are 32-bit; the host process is 64-bit. Graphics: the game's own
Direct3D 9 renderer, through the toolkit's bridge, into DXVK 3.1.1 built natively. Sound: the game's FMOD and the CRI
video player, through the runtime's DirectSound, on SDL3.

The repository does not hold the game, any part of a game file, the C code generated from the game's modules, a built
program or library, Wine's DLLs or Microsoft's DLL. You need your own copy of the game, Wine's C runtime from your own
Wine or Proton, and Microsoft's DirectX End-User Runtimes package from Microsoft. The build translates your copy on
your machine. The server build is described in [README.md](README.md). The client is built on top of it and uses the
same toolkit pin, the same sandbox and the same conventions.

Names of work folders, tracks, reports and runs in this file and in the diffs (for example `port/client/gameplay`,
"the integrator's report", runs `c02`, `g09-2`, `k4d-3`) refer to our unpublished work notes. They are kept as
history; they point at nothing in this repository.

Licences: our own files here are under the repository's MIT licence ([LICENSE](../LICENSE)). The diffs in
`toolkit-patches/` are changes to the AntiStatic Recomp Toolkit, which is under the Unlicense, and they are offered
under the Unlicense as well.

## State (2026-12-22 and 2026-12-24): merged2 with the fix for the crash after the player's death ("deathfix")

Program `bin/crysis-client` of the work build: 124,251,200 bytes, SHA-256
`0ad97c3b1bf6cfe70dd3a237a2e6ac049199218fdb5a47fa6347df95a7faff26`. It is the second merged client "merged2" (program
`f8b7a62d1634600dbac87307cddf4feb950aa6e773dd9ce8363f87db5af7b8b8`: the first merged client plus four round-2
tracks, exit, sound, text and devices, gameplay) with two more toolkit diffs:
- `client/0091`, the fix: a translator change in the model of the x87 stack (see O1 below);
- `client/0092`, a diagnostic that watches the x87 stack, off by default.

The modules were translated again with 0091: 628 of the 633 generated files are byte-identical to merged2's, and 5
changed (the code of 4 functions, all in CryAISystem). The host sources, the build configuration (`client27.py`), the
27 modules and the byte check are merged2's.

An independent check of this program (2026-12-22) confirmed the fix and found it fit to replace merged2, with one
risk recorded: the translator rule of 0091 is right but not complete (O1). A second clean-room build from this
repository (2026-12-22) reproduced the program bit for bit (`0ad97c3b...`, 124,251,200 bytes).

The write-up with pictures is [../docs/experiments/2026-12-native-client.md](../docs/experiments/2026-12-native-client.md).

**Size of the translation.** 27 modules are translated to C:
- the launcher `Crysis.exe` (C1-Launcher Game v7, shipped in the GOG `Bin32`);
- the 22 game DLLs of the DX9 load list, and `CryRenderNULL`;
- Wine's `msvcr80.dll` and `msvcp80.dll`, our stand-in for Microsoft's C runtime;
- Microsoft's `d3dx9_34.dll`.

That is 80,458 functions and 6,685,119 instructions, with 0 discovery errors. The program is compiled from 694 C
files in all: 623 generated from the modules, and 71 of the toolkit's runtime, the bridge (with its wrappers made by
`scripts/d3d9gen.sh`) and our host code. It is one 64-bit program, with no emulator and no Wine.

**Measured on this program** (2026-12-22) by the death-crash work, by the independent check of this program and by
the second clean-room build. Where the death-crash work and the check differ, the check's result is given; what the
check did not repeat is marked as the death-crash work's own result. Apart from the frame-rate measurement, all of
it ran on a machine shared with other engineers' runs, so no time here is a performance figure.
- **The player's death no longer stops the game.**
  - Independent check: every death it caused with this program was followed by the countdown "Loading last save
    game in N seconds", the game's reload ("SAVE GAME LOADED SUCCESSFULLY") and more play, and every run ended with
    status 0 and 0 FATAL lines: 7 drownings, 3 console `kill`s in the sea, 2 `kill`s under water at a rock, 2
    `kill`s on land (the beach), and 2 drownings inside a 33-minute session. Move, look, W and F9 worked after every
    reload. merged2's program on the same drowning script stopped with the O1 FATAL in 2 of 2 runs, right after the
    countdown.
  - The death-crash work: 11 of 11 runs (5 drownings, 3 `kill`s in the sea, 3 `kill`s in the free fall), each ended
    by the console's `quit` with status 0; in 9 of them, by that report's count, the script had player control
    again. merged2's program stopped with the FATAL in 5 of 5 drownings and 1 of 1 `kill` in the sea. The `kill` in
    the free fall was not repeated by the check: that part is the death-crash work's own result, not independently
    confirmed.
  - The second clean-room build ran the drowning scripts d01 and d02 with the program it built: countdown, reload,
    the replayed level intro, status 0 (2 of 2). This is a rebuild with smoke runs, not a check of the fix.
- **The scripted c02 path** (described below) ended with status 0 and 0 FATAL lines in all three runs of it with this
  program: the death-crash work's at 614.6 s (QUIT), the check's with the x87 watch on and sound captured at 669.0 s,
  and the second clean-room build's (fresh user folder, no seed) by itself at 573.7 s.
- **Identity** (check): diffs 0091 and 0092 applied to fresh copies of merged2's toolkit and host sources give the
  work copies exactly; exactly the 4 named generated functions changed; a relink from the work objects gives the same
  SHA-256. The second clean-room build gave the same toolkit, modules, generated C (633 files), 694 objects,
  libraries and program.
- Self-test 92 of 92 and 419 of 419; byte check 948 = 913 + 35 + 0; hooks: 1 in msvcr80, 0 in the game's modules
  (death-crash work, check and second clean-room build).
- Guest tests built with this toolkit (check): client-runtime 10 of 10, code pages 248 of 248, `_CIpow` with 7
  argument sets each 33 of 33, `__dllonexit` with the same verdicts as merged2, DirectSound 10 of 10 run alone, and
  the new x87 test `tests/x87delta` 5 of 5 PASS (5 of 5 FATAL with merged2's toolkit). In the second clean-room build
  every guest test of `tests/run_tests.sh` gave the result written in its header, x87delta 5 of 5.
- Other runs of the check, all status 0 and 0 FATAL lines: START GAME from the menu, the console's `quit` after a level
  3 of 3, a second level by `map village`, a timedemo to its end, and a 33-minute session (9 F5 and 8 F9 presses;
  it took another path than merged2's g09-2: the player stayed at sea and drowned twice). With the x87 watch of 0092
  on, 4 runs reported 0 drifts of the x87 stack.
- **Frame rate on the idle machine** (third measurement, merged2 and this program run alternately within the same
  45 minutes): at 1280x800 this program's mean was 2.0 % lower (the mean lower in every pass; at 1920x1200 passes
  2-3 equal), inside the run-to-run spread. With two runs per side a difference of this size is neither shown nor
  excluded. Figures and conditions under "What works and what does not".

**On the real desktop** (2026-12-24, this program with its libraries and modules). The owner of the test machine
played it for the first time on that machine's real desktop: an X11 session with Cinnamon at 1920x1200, with
PipeWire as the sound server, with real input devices (no scripted input). It was started with the rehearsal's
sandboxed runner, which is not in this repository, not with `run_desktop.sh`. The owner played the level `island`
past three enemy soldiers (the owner's report); "everything looks nice" is the owner's judgement; nothing was
reported about the sound. The runtime's log has 0 FATAL lines. Two faults showed, both open in this state (a fix
is being worked on and is not in this repository): after a change of resolution in full screen the pointer stays
held to the old size, so the lower menu items cannot be reached (this ended the session); and switching with Alt+Tab
felt very unresponsive to the owner. Details under "What works and what does not" and in the open points.

**Measured on merged2** (`f8b7a62d...`), which differs from this program only in those 5 generated files and the
diagnostic. These results were not repeated with this program unless the list above says so. Sources: the integrator's
notes and final report of merged2 (2026-12-21 and 2026-12-22), an independent check of merged2 (2026-12-22) and a
clean-room build of merged2 from this repository's instructions (2026-12-22).
- **One scripted run went the player's whole path** in one process (run c02), by scripted input only, with sound
  captured. It ended by itself with status 0 at 591 s. The path:
  - main menu, then SINGLE PLAYER, NEW GAME, NORMAL, START GAME;
  - the intro video, with its 5.1 sound folded down to stereo;
  - the level `island` loads (28.0 s by the game's own count; not a performance figure);
  - PRESS ANY KEY, then the level intro with the caption "Seven days later…";
  - player control, with prompts that name keys;
  - looking around and moving;
  - quick save F5 and quick load F9 (position and view came back exactly);
  - the pause menu, BACK TO MENU, the main menu, QUIT.

  Firing was shown in other runs: the gameplay track's control list (g07) and the independent check's play run, which
  started from the level on the command line.
- **Exits after a played level ended with status 0** in the integrator's re-checks, with 0 FATAL lines: console `quit`
  2 of 2, the timedemo's own `demo_quit` 5 of 5, BACK TO MENU then QUIT 3 of 3, and SIGINT in the level 7 of 7.
- **A second level loaded in the same process** (`village`, by the console's `map` command).
- **A 33-minute session in one level** (run g09-2, alone on the machine): 24 minutes of scripted play after player
  control (48 bursts of fire, 9 quick saves, 8 quick loads, swimming, sprinting, jumping, reloading), then 7.8 minutes
  idle. It ended by the runner's SIGINT at 1,980 s with status 0, 0 FATAL lines and 0 DXVK error lines. After control
  there was one pause above 1 s without a frame: 1.87 s, at the first quick load. Guest memory was flat for the last
  17 minutes; host memory still rose by about 1.7 MB a minute while the player stood idle (see the open points).
- **Guest tests run alone** (2026-12-22): the client-runtime tests 10 of 10 PASS; the DirectSound test 20 of 20 PASS.
- **Frame rate: merged2 was not slower than the first merged build**, when the two programs were run alternately
  within the same hour on the idle machine (figures and conditions under "What works and what does not").
- **The independent check of merged2** found no shortcut, rebuilt the toolkit and host sources from the recorded
  diffs (identical), relinked the program to the same SHA-256 and repeated the main runs with its own scripts. It
  refuted no claim of the integrator and reproduced the crash after a death in the water. What it could not check is
  listed under "How it was verified".
- **A clean-room build of merged2** from this repository's instructions (a fresh work folder) gave a program
  bit-identical to `f8b7a62d...`, and that program ran the main menu, a level and the scripted c02 path to status 0.

## Differences from the original game modules

The build translates the game's modules as shipped. It makes exactly these changes and no others:

1. **The launcher's byte patches.** `Crysis.exe` (C1-Launcher v7) writes byte patches into the engine DLLs in memory
   every time it starts the game on Windows. A DX9 start without `-splash` gets 31 of the 34 rows in
   [launcher/patches-6156-x86-client.tsv](launcher/patches-6156-x86-client.tsv):

   | module | rows |
   |---|---|
   | CryGame | 7 (2 of them, DisableIntros, only without `-splash`) |
   | CryAction | 4 |
   | CryNetwork | 8 |
   | CrySystem | 11 |
   | CryRenderD3D9 | 1 |

   The other 3 rows are for CryRenderD3D10, which the client does not load. 13 rows redirect engine code into 9
   functions of `Crysis.exe`. We apply the same bytes to copies of the files before translation, so the translated
   code is what runs on Windows. Two methods recovered the table, and they agree for all 13 builds the launcher
   accepts:
   - the launcher's public source, parsed by a script (read, not copied);
   - the exe's own patch dispatcher, recovered from its machine code and run in an emulator.

   Unlike the server's table, this one was **not** confirmed against the memory of a running game under Proton. The
   table holds, for each row: module, RVA, length, SHA-256 of the bytes the site must hold, the new bytes, which
   method found it, its purpose (in our own words), its exe target, the launcher function by name only
   (`C1-Launcher v7, MemoryPatch::<module>::<function>`), and when it applies. The original bytes are not published.
   `launcher/apply_patches_client.py` checks every site by its hash. If a module's sites do not match, the tool does
   not write that module and exits with status 1.
2. **35 neutralised relocation entries**: CrySystem 14, CryGame 1, CryAction 2, CryNetwork 2, CryRenderD3D9 16. These
   HIGHLOW base-relocation entries point into bytes the launcher patches. The type of each is set to ABSOLUTE (a
   no-op) and the offset is kept. The byte check of the 27 modules against the originals finds 948 differing bytes:
   913 in launcher rows, 35 in `.reloc`, 0 unexplained.
3. **Load addresses**, set by `base=` in [client/src/client27.py](client/src/client27.py):

   | module | load address | why |
   |---|---|---|
   | `msvcr80.dll` | 0x11000000 | clashes with the others at its link address |
   | `msvcp80.dll` | 0x11200000 | " |
   | `fmodex.dll` | 0x11400000 | " |
   | `fmod_event.dll` | 0x11600000 | " |
   | `fmod_event_net.dll` | 0x11700000 | " |
   | `CompressATI2.dll` | 0x11800000 | " |
   | `atimgpud.dll` | 0x11900000 | " |
   | `d3dx9_34.dll` | 0x12000000 | " |
   | `CryRenderNULL.dll` | 0x3a000000 | its link address 0x38000000 is CryRenderD3D9's |

   The translator and the loader apply the DLLs' own relocation tables. The files are not changed. CryRenderNULL is
   loaded only for `r_Driver NULL` or `-dedicated`, and the launcher patches none of it in a client start.
4. **Microsoft's `d3dx9_34.dll`** (x86, June 2007, 3,497,832 bytes, SHA-256
   `b6f77f06518d35345fb61172b6a13159125ed60c469d28b1a2e07970e9ddf81d`) is translated as the 27th module.
   - Its 87 `msvcrt.dll` imports are bound to the translated Wine `msvcr80.dll`: `IMPORT_ALIASES`, for this module
     only.
   - It is started with the program (`load='start'`). The runtime's LoadLibrary starts only the module it names, not
     its static imports. On Windows the DLL is started when CryRenderD3D9 is loaded, so this is a difference of order.
   - Its discovery hints: `JUMP_TABLES` (4), `CODE_SECTION_POINTERS`, `CXX_FRAME_HANDLERS`, `NONLOCAL_JUMPS`. They are
     all in the config, for this module only.
5. **One hook, in Wine's msvcr80 (the stand-in C runtime), none in the game's modules.** `HOOKS = {0x1100fd30:
   'crt_dllonexit'}` gives msvcr80's `__dllonexit` Microsoft's growth rule (diff 0078, `runtime/win32/crt_onexit.c`).
   The reason: a DLL built with Visual C++ 2005 reads its atexit table's bounds once, before its detach walk. Wine
   grows that table by one entry on every call, so a registration made during the walk moved CrySystem's table under
   the walk, and every exit after a played level ended in a FATAL error. Microsoft's runtime grows the table in large
   steps, so the table does not move. The generated `table.c` has `hooked_count = 1`.

**No game function is replaced, stubbed, skipped or hooked.**
- The build config has no REWRITES and no NOT_ENTRIES.
- Its 9 EXTRA_ENTRIES are the 9 exe functions the launcher's patches jump or call into. The exe has no relocations, so
  they mark those addresses as function starts.
- All other differences in behaviour are in the translator, the runtime and our Windows-function layers, which play
  the role of Windows. Each change is a diff in `toolkit-patches/client/` with a one-line reason, or a file in `client/src/`.
- Functions that answer success without doing all of Windows' work are marked `SIMPLIFIED` in the code. The list of
  those the game met is under "What works and what does not".

The game itself is run with settings it offers. They are listed with each run below: console variables on the command
line, `game.cfg` in the private user folder, and the game's own save games.

## What you need

### What you need to supply yourself

- the game: your own copy of Crysis, GOG build 6156;
- Wine's 32-bit `msvcr80.dll` and `msvcp80.dll`, taken from your own Wine or Proton installation;
- Microsoft's DirectX End-User Runtimes (June 2010) package, `directx_Jun2010_redist.exe`, downloaded from Microsoft;
- a checkout of the AntiStatic Recomp Toolkit that contains commit `d25ba47`;
- the sources of SDL3 3.4.22 and DXVK 3.1.1 (downloaded by you; built by our scripts).

None of these is in this repository. Details:

- **Your own copy of Crysis, GOG build 6156**, checked with the repository's `config/modules.sha256` and copied to
  `$CRYSIS_WORK/game`, as for the server. The client only reads it. Files the game writes into its folder go to the
  private user folder.
- **Wine's 32-bit `msvcr80.dll` and `msvcp80.dll`**: the same two files as for the server, with the same hashes (see
  [README.md](README.md)), in the folder `CRYSIS_CRT`.
- **Microsoft's `directx_Jun2010_redist.exe`**, which you download yourself from Microsoft: 100,275,120 bytes, SHA-256
  `053f76dcbb28802e23341b6a787e3b0791c0fa5c8d4d011b1044172dbf89c73b`. `scripts/prepare_modules.sh` takes
  `d3dx9_34.dll` out of its cabinet `JUN2007_d3dx9_34_x86.cab` with `cabextract`. The DLL's hash is checked against
  the config. This is Microsoft's file: neither it nor anything derived from it may be redistributed.
- **The AntiStatic Recomp Toolkit** at commit `d25ba47b3aed5440857643c29218168aae4fb567` (v0.2.65), in `TOOLKIT`, as
  for the server.
- **SDL3 3.4.22**: the release archive `SDL3-3.4.22.tar.gz`, SHA-256
  `60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427`.
- **DXVK 3.1.1**: a recursive git clone at tag `v3.1.1`. The work build's checkout was commit `b1a1c99`. It is built
  natively, with none of the toolkit's optional DXVK patches.
- **Linux x86-64 with a Vulkan driver.** The work build used an Intel Meteor Lake integrated GPU with Mesa's driver.
- **Tools.** Everything the server needs (see [README.md](README.md)), plus:

  | tool | version used | for |
  |---|---|---|
  | gcc | 13.3.0 | everything |
  | python3 with capstone, unicorn, pefile | 3.12.3 | translator, self-test, configs |
  | cmake, ninja | 3.28.3, 1.11.1 | SDL3 |
  | meson | 1.3.2 | DXVK |
  | glslang | 15.1.0 | DXVK |
  | development headers of SDL's backends | | X11, Wayland, libxkbcommon, PipeWire, PulseAudio, ALSA, libdrm/gbm, EGL/GL, Vulkan |
  | cabextract | 1.11 | `d3dx9_34.dll` |
  | weston and weston-screenshooter | 13.0.0 | the headless test runner only |
  | i686-w64-mingw32-gcc | | the guest tests only |
  | bubblewrap | 0.9.0 | the sandbox |

  `sbx.sh` now has a `--gpu` option, which exposes `/dev/dri` inside the sandbox.

  capstone, unicorn and pefile must be importable **inside the sandbox**: the translation, the self-test and the byte
  check run there, and the sandbox hides /home, so a user site folder is not seen. Install them system-wide, or into
  `$CRYSIS_WORK/pylib` (for example `pip install --target "$CRYSIS_WORK/pylib" capstone unicorn pefile`), which
  `sbx.sh` puts on the Python path by default, or point `SBX_PYTHONPATH` at another folder inside `$CRYSIS_WORK`, as
  described in [README.md](README.md). The clean-room build used capstone 5.0.9, pefile 2024.8.26 and unicorn.
- **Memory, time and disk.** All times below were measured on a machine shared with other jobs. They are for
  orientation only.
  - The translation needs about 12.6 GB of memory and took 35 min 5 s, and 36 min 35 s in the second clean-room
    build; another translation on a quieter machine took 22 min 40 s.
  - The generated C is 653 MB (633 files) and the objects 149 MB; `bin/` is 132 MB.
  - Allow about 1 GB for SDL3 and DXVK.

Environment, in addition to the server's variables (these lines and `SBX_PYTHONPATH` are in `scripts/env.example.sh`,
commented out):

    export CRYSIS_WORK=/path/to/crysis-work              # game copy in $CRYSIS_WORK/game
    export CRYSIS_BAKE=$CRYSIS_WORK/bakeoff              # optional (default); the sandbox may write only here
    export CRYSIS_CLIENT=$CRYSIS_BAKE/client             # optional (default): the staged client folder
    export CRYSIS_DEPS=$CRYSIS_BAKE/deps                 # optional (default): SDL3 and DXVK sources and installs
    export TOOLKIT=$CRYSIS_WORK/tools/AntiStatic-Recomp-Toolkit   # checkout containing d25ba47
    export CRYSIS_CRT=$CRYSIS_WORK/crt-wine              # folder with Wine's msvcr80.dll and msvcp80.dll
    export CRYSIS_DXREDIST=$CRYSIS_WORK/downloads/directx_Jun2010_redist.exe   # Microsoft's package

Keep everything inside `$CRYSIS_WORK`: the sandbox hides /home and other drives. `$CRYSIS_CLIENT` and `$CRYSIS_DEPS`
must lie inside `$CRYSIS_BAKE`, because `sbx.sh` lets only a folder there be writable.

## From a clean machine to the main menu and into a level

Everything that runs toolkit code, generated code, DXVK, the program or a test program runs inside the sandbox
`sbx.sh` (bubblewrap). The sandbox has its own network namespace with loopback only and a read-only file system. It
hides /home and other drives, clears the environment, and makes only one folder writable. Runs add `--gpu`. The one
exception is the desktop runner at the end, which needs your desktop session and sound server: it runs the translated
game outside the sandbox, with your network.

In the comments: [ran] means this step was run as written in the second clean-room build of 2026-12-22, from this
tree (a fresh work folder; the results are under "How it was verified"): the 100 diffs, `deps_sdl3.sh` with
`set -e` and `deps_dxvk.sh` with its commit check (both status 0), the guest tests with `x87delta` (5 of 5), and
every step 0-8 as written, with no fix needed. [dry] means a step was run without doing its work (the commands
printed); [not run] means it was not run from this tree. The downloads were not exercised: that build had no
network, and copies already on the machine, with the named hash or commit checked, stood in for them.

    . scripts/env.sh                                     # from the repository root
    cp -r "$CRYSIS_GAME" "$CRYSIS_WORK/game"             # a copy of your installation, as for the server
    REPO=$PWD; (cd "$CRYSIS_WORK/game" && sha256sum -c --quiet "$REPO/config/modules.sha256")   # same build? [ran]

    # 1. copy the client's files (and sbx.sh, the toolkit diffs, the launcher tool, port/src) to the work folder [ran]
    bash port/client/stage.sh                            # -> $CRYSIS_CLIENT
    cd "$CRYSIS_CLIENT"
    SBX="bash $PWD/sbx.sh --rw $PWD --"
    DEPS=$CRYSIS_DEPS; mkdir -p "$DEPS"

    # 2. toolkit/ = d25ba47 + the 100 diffs of toolkit-patches/series-client (git, tar and patch only) [ran]
    bash scripts/setup_toolkit.sh "$TOOLKIT"
    bash scripts/verify_toolkit.sh "$TOOLKIT"            # IDENTICAL [ran]

    # 3. the dependencies; downloads need the network (outside the sandbox) [not run], builds run inside it [ran];
    #    deps_dxvk.sh stops unless the clone is commit b1a1c99 with the submodule commits named in its header
    mkdir -p "$DEPS/sdl3/download"
    curl -fL --proto '=https' -o "$DEPS/sdl3/download/SDL3-3.4.22.tar.gz" \
         https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
    git clone --recursive --branch v3.1.1 https://github.com/doitsujin/dxvk "$DEPS/dxvk/src"
    bash sbx.sh --rw "$DEPS" -- env CRYSIS_WORK="$CRYSIS_WORK" CRYSIS_DEPS="$DEPS" bash scripts/deps_sdl3.sh
    bash sbx.sh --rw "$DEPS" -- env CRYSIS_WORK="$CRYSIS_WORK" CRYSIS_DEPS="$DEPS" bash scripts/deps_dxvk.sh

    # 4. build/modules: 25 from the launcher tool (5 of them patched), CryRenderNULL, d3dx9_34 from Microsoft's
    #    package; all 27 checked by SHA-256 [ran]
    $SBX env CRYSIS_WORK="$CRYSIS_WORK" bash scripts/prepare_modules.sh "$CRYSIS_WORK/game/Bin32" "$CRYSIS_CRT" "$CRYSIS_DXREDIST"

    # 5. translate: about 12.6 GB and 22 to 37 min; alone, in the background [ran]
    nohup $SBX bash scripts/translate.sh > logs/translate.nohup 2>&1 &

    # 6. the bridge's wrappers from DXVK's d3d9.h, compile and link, DXVK's and SDL's libraries beside the
    #    program [ran]
    $SBX env CRYSIS_DEPS="$DEPS" bash scripts/d3d9gen.sh
    $SBX env CRYSIS_DEPS="$DEPS" JOBS=8 python3 scripts/build.py
    $SBX env CRYSIS_DEPS="$DEPS" bash scripts/stage_libs.sh

    # 7. checks [ran]: the toolkit's self-test (expected 92/92 and 419/419); the byte check against your originals
    #    (it needs build/gen/table.c, the translation's, for the hook count, and its own copy of d3dx9_34.dll from
    #    Microsoft's package, because prepare_modules.sh deletes its extraction); the guest tests (expected results
    #    in the header of tests/run_tests.sh)
    $SBX bash scripts/selftest.sh
    X=$PWD/build/d3dx-check; mkdir -p "$X"
    $SBX bash -c "cabextract -q -d '$X' -F JUN2007_d3dx9_34_x86.cab '$CRYSIS_DXREDIST' && cabextract -q -d '$X' -F d3dx9_34.dll '$X/JUN2007_d3dx9_34_x86.cab'"
    D3DX=$X/d3dx9_34.dll
    $SBX env CRYSIS_CRT="$CRYSIS_CRT" python3 scripts/bytecheck.py "$CRYSIS_WORK/game/Bin32" "$D3DX"
    $SBX env CRYSIS_WORK="$CRYSIS_WORK" CRYSIS_CRT="$CRYSIS_CRT" CRYSIS_DEPS="$DEPS" bash tests/run_tests.sh

    # 8. headless runs (sandbox, --gpu, a headless weston inside the sandbox, sound to SDL's dummy or disk driver,
    #    a fresh user folder, the game folder read-only) [ran]
    #    the main menu, 60 s, no sound:
    bash scripts/run_game.sh menu 60 +s_SoundEnable 0 +r_Fullscreen 0 +r_Width 1280 +r_Height 800
    #    into the level: the level from the command line, 300 s, sound captured to evidence/<stamp>-level/sdl-disk.raw:
    AUDIO=disk bash scripts/run_game.sh level 300 +r_Fullscreen 0 +r_Width 1280 +r_Height 800 \
         +r_TexturesStreamPoolSize 512 +map island +hud_startPaused 0
    #    the whole path from the main menu by scripted input, about 600 s. This is not exactly the integrator's run
    #    c02: that run had the seeded game.cfg (SEED, not in this repository) and logging options
    #    (RTOPTS="--window --log sound,input,text --option usage=30 --trace-calls /dev/null", CRYCLI_CALLCOUNT=1).
    #    This command has neither, so the game starts with its first-time defaults; run so, it ended by itself with
    #    status 0 at 595.9 s in the first clean-room build (merged2) and at 573.7 s in the second clean-room build
    #    (the fixed program).
    AUDIO=disk CRYCLI_INPUT=$PWD/inputs/c02-combined.txt SHOT_EVERY=5 bash scripts/run_game.sh c02 700 \
         +r_Fullscreen 0 +r_Width 1280 +r_Height 800 +r_TexturesStreamPoolSize 512 -DEVMODE

    # 9. play on your own desktop: a window, sound to your sound server (no sandbox, network not cut off) [dry]
    #    This script has only been dry-run (both lines below, in the second clean-room build). The rehearsal of the
    #    desktop path (SDL's x11 driver, real X input events, full screen, SDL's pipewire and pulseaudio drivers to
    #    a null sink) ran the same program with another runner, inside the sandbox; see "The desktop path,
    #    rehearsed" under "What works and what does not". The owner of the test machine has played the program on
    #    its real desktop once (2026-12-24), started with the rehearsal's sandboxed runner, not with this script.
    bash scripts/run_desktop.sh --size 1280x800
    bash scripts/run_desktop.sh --fullscreen --audio pipewire -- +map island

Notes on these steps:

- **`series-client`.** The client's toolkit diff list starts with the 33 lines of the server's `series`, unchanged and
  in the same order, followed by the client's 67 diffs (`client/0026` to `client/0092`). The server's `series`, its
  diffs and `pristine.sha256` are not changed, so `scripts/setup_toolkit.sh` of the server builds exactly what it
  built before. `apply_series.sh` takes `--series NAME`, which selects the list and its pristine list
  (`pristine-client.sha256`, 37 files). Without it, it applies `series` as before.
- **Numbering of the diffs.** The four-digit numbers are one line across `winapi/`, `server/` and `client/` (winapi
  0003-0004, server 0005-0025, client 0026-0092); the `translator/` diffs 01-10 keep their own two-digit numbers. A new
  diff takes the next free number, whichever folder it goes to: the next one is 0093. The client diffs' `---` and
  `+++` lines carry no file dates, like the server's.
- **Kinds of client diffs.** Lines in `series-client` carry tags:
  - `[test aid]`: inert unless its option or variable is set;
  - `[measurement]` and `[log text]`: counters, logs or files, defaults unchanged;
  - `[diagnostic]`: off by default, or output files only;
  - `[test]`: the toolkit's self-test;
  - `[doc]`: documentation only.

  They stay in the list because the work build was made with all of them. `client/origins.tsv` names the work file
  each diff was copied from.
- **Messages that are not failures.** On a file system without symbolic links (exFAT), `deps_dxvk.sh` prints
  `build_dxvk.sh exit 1` and then copies the library files itself; its own exit status is what counts. cabextract
  prints "possible 5960 extra bytes at end of file" for Microsoft's package; that is expected.
- **The translation's commands.** `translate.sh` writes `build/gen.new` and copies changed files into `build/gen`.
  `build.py` compiles what changed: a source is recompiled when it, a header it used or its flags changed.
- **The runner.** `run_game.sh TAG SECS [game arguments]` writes `evidence/<stamp>-TAG/`: `runtime.log`,
  `console.log`, `Game.log`, `game.cfg`, `shots/` (weston pictures every `SHOT_EVERY` s, and the back-buffer pictures
  a script asks for), `proc.txt`, `exit.txt`, and with `AUDIO=disk` the file `sdl-disk.raw`. Its options are in its
  header: `SEED`, `GAMECFG`, `USERDIR`, `RTOPTS`, `WSIZE`, `WSCALE`, `ROUTE=offscreen`, `CRYCLI_INPUT`,
  `CRYCLI_SHOT`, `CRYCLI_CALLCOUNT`. Scripted-input files are in `inputs/`; the commands are at the top of each file
  and in `src/port/port_input.c`.
- **The scripts of the death runs** (O1; all start the level from the command line and skip its intro with the game's
  own key):
  - `inputs/d01-drown-reload.txt`: no input after the skip, so the player drowns; the game counts down and reloads the
    last save. With merged2's program this ends in the O1 FATAL (5 of 5).
  - `inputs/d02-drown-reload-quit.txt`: as d01, then the replayed intro skipped, a look, W held 3 s and the console's
    `quit`.
  - `inputs/d02-v1-drown-reload-quit.txt`: the first version of d02, which pressed W during the replayed intro (used
    by 2 of the 11 death runs).
  - `inputs/d03-kill-reload-quit.txt`: the console's `kill` 20 s after the skip, in the free fall, then as d02.
  - `inputs/d04-kill-in-water.txt`: the console's `kill` 60 s after the skip, in the sea, then as d02.

  They were run with the seeded `game.cfg`, `RTOPTS="--window --option usage=30"`, weston pictures every 5 s and
  `+r_Fullscreen 0 +r_Width 1280 +r_Height 800 +r_TexturesStreamPoolSize 512 -DEVMODE +map island +hud_startPaused 0`,
  with time limits of 420 or 480 s. The second clean-room build ran d01 and d02 with the program it built, a fresh
  user folder and no seed, in the form of section 10 of the write-up: both showed the countdown, "SAVE GAME LOADED
  SUCCESSFULLY" and the replayed intro, and ended with status 0 (d01 by the time limit, d02 by the console's `quit`
  at 310.8 s), 0 FATAL lines. That is 2 of 2 and not an independent check; the independent check used drowning and
  `kill` scripts of its own (v01 with the d02 timing).
- **The work runs' user folder.** The work runs that went into a level used a seeded user folder (`SEED=`). It held
  `game.cfg` as the game wrote it under Proton: windowed 1280x800, `sys_spec` 3 everywhere except
  `sys_spec_MotionBlur` 4, `r_VSync 1`, `s_MusicVolume 0.6`, `g_startFirstTime 0`. That file is not in the repository.
  Give the same values with `GAMECFG='r_Fullscreen = 0\nr_Width = 1280\n...'`, or let the game write its defaults.
  Without a seed the game starts with its first-time defaults and its own hardware detection: MedSpec (`sys_spec_*`
  2 except `sys_spec_MotionBlur` 4) or HighSpec. The game's CPU rating at first start was "Machine class 2" (MedSpec)
  in 6 and class 3 (HighSpec) in 3 of the fresh user folders of the second clean-room build, on a shared machine;
  INFERRED: the game's own start-up test answers differently on a busy machine. The seed is not required: the three
  runs of step 8, as written and without a seed, all ended with status 0 in both clean-room builds.
- **Exit status.** Expected at the end of a headless run: `exit code 0` in `exit.txt`. In `runtime.log`, a quit from
  the menu or the console shows `program exited with code 0`; a run ended by the time limit shows `signal 2` and `a
  normal quit`.

## What works and what does not

Works. With this program (`0ad97c3b...`, MEASURED): the player's death in the water (death-crash work and the
independent check of this program) and on land (the check only), followed by the reload of the last save, and the
scripted c02 path (status 0). Every other item below that does not name its own program was MEASURED on the merged2
program by its integrator; the runs of the first sitting were on a shared machine. The independent check of merged2
repeated most of them with its own runs; what it could not check is listed under "How it was verified". This program
differs from merged2 in 4 functions of CryAISystem and in the diagnostic, which is off by default; that these items
hold for it too is INFERRED from that. With this program the following were run again: by the check, START GAME, the
c02 path, the console's `quit` after a level, a second level by `map village`, a timedemo, a 33-minute session, the
self-test, the byte check and the guest tests; by the second clean-room build, the main menu and QUIT, a level and the
console's `quit`, the c02 path, two drownings and two timedemos.

- The player's death: the countdown, then the game's own reload of its last save, then play again. Independent check
  of this program: drowning 7 of 7, the console's `kill` in the sea 3 of 3, under water at a rock 2, on land 2 of 2,
  and 2 drownings inside a session, all status 0. The death-crash work's 3 `kill`s in the free fall were not repeated
  by the check (O1 below).
- The path from the main menu into the level and back to QUIT, in one process, by scripted input (run c02: merged2
  591 s; this program 614.6 s in the death-crash work, 669.0 s in the check and 573.7 s in the second clean-room
  build; all status 0; stages under "State"). Firing was not part of it.
- The intro video `Intro.sfd`, with its 6-channel sound folded down to stereo. The game's 6-channel EXTENSIBLE
  buffer is accepted and folded (ITU-R BS.775 coefficients). Against the folded reference: correlation 0.995, peak
  -1.46 dBFS, RMS -17.7 dBFS. Video speed against its sound clock: 1.0003.
- Sound in the level intro (RMS -19.2 dBFS, no silent block) and during play (-18 to -29 dBFS). 0 underrun blocks of
  448,923 in c02. FMOD runs its DirectSound output in DirectX 9 mode. Its float output format plays as well.
- The caption "Seven days later…" with a correct ellipsis. Code pages 1252, 437, 850, 20127 and UTF-8 are answered
  as Windows answers them. In a back-buffer picture (frame 2060) the caption box differs from the Proton picture of
  the same moment (taken by time, not by frame) in 0 of 7,548 pixels.
- Without a controller: no phantom pad, and the first prompts name keys ("[ W ], [ A ], [ S ] and [ D ] to move").
  A virtual pad's state and rumble reach the game.
- Looking: every count sent was delivered, and relative mouse mode is used in the level (both also seen by the
  independent check); the game's own reads sum to exactly the counts sent, on both axes (integrator's run g13 only;
  the independent check did not re-check these sums).
- Controls: keys, sprint, fire, jump (also confirmed by the independent check); crouch, prone, reload, weapon change,
  fire mode, zoom, night vision, binoculars, the suit menu, the map (the integrator's and the gameplay track's runs
  only); the pause menu.
- Saving and loading:
  - quick save F5: the file is written 0.5 s after the key;
  - quick load F9: position and view are back exactly;
  - the pause menu's SAVE GAME and LOAD GAME work.
- A second level in the same process (`map village`, then `map island`).
- Exits: menu QUIT, console `quit`, the timedemo's `demo_quit`, BACK TO MENU then QUIT, and SIGINT in the level all
  ended with status 0, with 0 FATAL lines. After BACK TO MENU the main menu lacked its world-map background (open
  points below).
- A 33-minute session in one level (g09-2, see "State") ended with status 0 and 0 FATAL lines. The check's session
  of this program with the same settings (1,980 s, 9 F5 and 8 F9 presses) also ended with status 0, on another
  path: the player stayed at sea and drowned twice.
- The resolution list comes from the host (22 modes on a 2560x1440 output at scale 2). The game's full-screen mode is
  shown as a borderless window at the desktop's size. HiDPI scale 2 works. On X11 the list can go beyond the desktop
  (desktop rehearsal below, and open points).
- 0 DXVK error lines in the runs whose DXVK log the integrator reports (c02, the level-switch run g08).

**Frame rate on the idle machine.** Three measurements, all with the island GPU timedemo (`+exec benchmark_gpu`, 4
passes of 2,000 frames), one game at a time, on Intel Meteor Lake integrated graphics on AC power: the first merged
build against the original under Proton, the first merged build against merged2, and merged2 against this program.
Pass 0 is the first pass after the level loads. Under Proton it was far below the later passes (with a minimum of 0.00
fps at frame 136), and on the second day one run of each native program was slow in it, so compare passes 1-3.

*First measurement (`IDLE-BENCH`, 2026-12-21): the first merged build (binary `19cd10d5...`) against the original
under Proton.* Conditions:
- the same user `game.cfg` on both sides (sys_spec 3, MotionBlur 4), sound on;
- Microsoft's d3dx9_34 on both sides;
- 1-minute load average below 0.5 before each run;
- the desktop session stayed open during the runs (also on the second day);
- one run per cell, so there is no spread.

| size | pass | original under Proton | native (first merged build) |
|---|---|---|---|
| 1280x800 | 0 | 14.61 fps | 50.01 fps |
| 1280x800 | 1 | 43.93 | 54.55 |
| 1280x800 | 2 | 45.75 | 54.13 |
| 1280x800 | 3 | 46.70 | 53.83 |
| 1920x1200 | 0 | 14.34 | 38.62 |
| 1920x1200 | 1 | 30.61 | 37.10 |
| 1920x1200 | 2 | 30.45 | 37.63 |
| 1920x1200 | 3 | 30.36 | 37.50 |

*Second measurement (`IDLE-BENCH-2`, 2026-12-22): the first merged build ("old") against merged2 ("new"), run
alternately within the same hour.* There is no Proton run of that day. Conditions:
- the same settings as the first measurement: the seeded `game.cfg`, sound on to SDL's dummy driver,
  `+r_TexturesStreamPoolSize 512`, no pictures;
- before each run: at least 240 s since the previous run, 1-minute load average below 0.5, CPU package at most 60 C;
- GPU frequency, throttle reasons and temperatures sampled every 2 s. In every run the GPU's package power limit
  (i915 `pl1`) was active in 59-82 % of the samples and held the GPU at 1000-1350 of 1850 MHz, after a first minute
  at 101-104 C. The platform power profile was "balanced";
- two runs per cell, except old at 1920x1200: one run.

| size | pass | old, run 1 | old, run 2 | new, run 1 | new, run 2 |
|---|---|---|---|---|---|
| 1280x800 | 0 | 29.12 fps | 46.71 fps | 45.65 fps | 29.40 fps |
| 1280x800 | 1 | 34.52 | 46.80 | 47.75 | 45.11 |
| 1280x800 | 2 | 43.52 | 47.45 | 48.27 | 48.38 |
| 1280x800 | 3 | 41.07 | 48.66 | 48.45 | 43.56 |
| 1920x1200 | 0 | 31.37 | | 31.37 | 32.31 |
| 1920x1200 | 1 | 30.85 | | 30.99 | 30.76 |
| 1920x1200 | 2 | 30.39 | | 30.64 | 30.80 |
| 1920x1200 | 3 | 31.00 | | 30.78 | 30.91 |

Result of the second measurement: merged2 is not slower than the first merged build.
- At 1280x800 each program had one run with a slow start (old run 1: passes 0-1 at 29-35 fps; new run 2: pass 0 at
  29.4 fps, with a drop to 6 fps at frame 1338). The cause is not known. The other run of each was steady: old
  46.7-48.7 fps, new 45.7-48.5 fps. Means over passes 1-3: old 43.7, new 46.9 fps. The difference is inside the
  spread.
- At 1920x1200: new 30.6-32.3 fps, old 30.4-31.4 fps.

*Third measurement (`IDLE-BENCH-3`, 2026-12-22, 10:05-10:48, by the independent check of this program): merged2
("old", `f8b7a62d...`) against this program ("new", `0ad97c3b...`), run alternately within the same 45 minutes.*
There is no Proton run. Conditions:
- the settings and gates of the second measurement, unchanged: the same seeded `game.cfg` (compared file by file),
  sound on to SDL's dummy driver, `+r_TexturesStreamPoolSize 512`, windowed, a headless weston at the run's size, no
  pictures; the two programs used the same library files and the same 27 modules;
- before each run: at least 240 s since the previous run, 1-minute load average below 0.5, no other game process, CPU
  package at most 60 C; no gate had to wait past 15 minutes. The checker was the only one running anything heavy; the
  desktop session stayed open;
- GPU frequency, throttle reasons and temperatures sampled every 2 s: the package power limit (i915 `pl1`) was active
  in 65-81 % of the samples of every run, the GPU's median frequency was 1250-1300 of 1850 MHz, and the CPU package
  reached 101-104 C;
- during the runs the 1-minute load came from the game itself (median 1.4-1.7), except in the new run at 1920x1200,
  which had a higher background load (median 2.21, maximum 3.23);
- two runs per cell at 1280x800, one per side at 1920x1200. All six ran the four passes to the end, with status 0,
  0 FATAL lines and 0 DXVK error lines; level load by the game's count 20.74-21.43 s on both sides.

| size | pass | old, run 1 | old, run 2 | new, run 1 | new, run 2 |
|---|---|---|---|---|---|
| 1280x800 | 0 | 45.20 fps | 47.00 fps | 45.44 fps | 44.52 fps |
| 1280x800 | 1 | 48.13 | 46.29 | 45.30 | 46.66 |
| 1280x800 | 2 | 47.47 | 48.59 | 47.62 | 47.45 |
| 1280x800 | 3 | 48.85 | 48.80 | 47.32 | 48.40 |
| 1920x1200 | 0 | 32.45 | | 30.11 | |
| 1920x1200 | 1 | 30.88 | | 29.33 | |
| 1920x1200 | 2 | 30.85 | | 30.84 | |
| 1920x1200 | 3 | 30.85 | | 30.88 | |

Result of the third measurement: at 1280x800 the new side's mean was 2.0 % lower, inside the run-to-run spread; with
two runs per side a difference of this size is neither shown nor excluded.
- At 1280x800, over all 8 passes of each side: old 47.54 fps (standard deviation 1.31), new 46.59 fps (1.36), 2.0 %
  lower; over passes 1-3: old 48.02, new 47.12 fps. The ranges overlap in passes 0-2. In pass 3 both merged2 runs
  (48.80 and 48.85 fps) are above both runs of the fixed program (47.32 and 48.40). The fixed program's mean is lower
  in all four passes, by 0.5-1.2 fps. Two runs per side cannot resolve a difference of that size: the cost is neither
  shown nor shown to be zero.
- At 1920x1200 passes 2-3 are equal (30.85 / 30.85 against 30.84 / 30.88); passes 0-1 are lower on the new side, in
  the run with the higher background load. Not resolved either.
- merged2 gave the same figures in its steady passes as in the second measurement that morning.
- INFERRED: the 4 changed CryAISystem functions do not run in the timedemo; what could differ is 0092's test on every
  call through a pointer and the code layout of the relinked program.
- The only differences between the two sides are the programs themselves (5 generated files and the diagnostic) and
  the higher background load of the new run at 1920x1200.

Reading the first two measurements together:
- The native figures were 10-17 % lower on the second day than on the first: at 1280x800 about 47-48 fps in the
  steady passes against 54, at 1920x1200 about 31 against 37.5. The GPU's state on the first day was not recorded.
  INFERRED: the difference between the days comes from the machine's power and thermal state.
- On the first day the native build was 7-11 fps ahead of Proton at 1280x800 and 6.5-7 fps at 1920x1200, in passes
  1-3. That gap is of the same size as the native build's change from one day to the next. Only columns of the same
  day are like for like, and there is only one Proton run per cell.

Differences that remain between the native and the Proton side, so that comparison is not like for like:
- Proton drew into a window on the real X11 desktop. The native builds drew into a headless weston inside the sandbox.
- Proton's window at 1920x1200 was 1920x1180, because of the desktop panel.
- Proton's sound went to the real mixer, muted there. The native builds' sound went to SDL's dummy driver.
- The native runs had `+r_TexturesStreamPoolSize 512`.
- DXVK differs: Proton's own build inside Wine, against DXVK 3.1.1 built natively.
- The first merged build still ended with the exit FATAL after the log was written (exit status 2 in every run of
  both days). merged2 fixes that FATAL: it ended with status 0 in all four of its runs.

Level load by the game's own count: Proton 571.68 s and 577.41 s; native on the first day 20.72 s and 21.15 s; native
on the second day 20.72-22.58 s (old) and 20.77-21.76 s (new).

An earlier timedemo of merged2 ran on a throttled GPU (1017 of 1850 MHz, 85 C) with other settings (sound off, the
usage counter, a back-buffer picture at frame 2500 and weston pictures every 10 s); its frame rate is not a
performance figure. Timedemos of this program on the shared machine (one in the death-crash work, one in the check,
two in the second clean-room build) ran to their end with status 0; their frame rates are not performance figures
either.

**SIMPLIFIED answers the game received** in the integrator's combined run (call counter on, 20,432 frames), with the
number of calls:
- `system32\d3d9.dll` as an empty stand-in entry: fmodex opens it, logged once per run;
- DirectDrawCreate: 2, and IDirectDraw methods: 8 (video memory fixed at 4095 MB);
- LoadIconA: 1;
- SetDeviceGammaRamp: 3 (kept, not applied);
- VirtualProtect: 66 (protection not changed);
- SetFileAttributesA: 16;
- SignalObjectAndWait: 13,916 (done in two steps);
- FlsAlloc: 2;
- GetFileAttributesExW: 131, and GetFinalPathNameByHandleA: 2;
- SetThreadExecutionState: 1;
- SetThreadPriority: 26 (value kept, no host effect);
- GetProcessMemoryInfo: 640 (host RSS);
- AccessCheck: 1;
- CreateIoCompletionPort: 1;
- getaddrinfo: 1 (no DNS).

Marked SIMPLIFIED but not reached in that run, or not visible in the counts:
- ClipCursor outside the window;
- PulseEvent's poller case;
- SuspendThread of a running thread;
- the code-page best-fit and composite cases;
- cursor pixels that invert the screen.

Not marked and not as Windows does it:
- CoInitialize without apartments;
- every controller merged into XInput user 0;
- WM_SETCURSOR always HTCLIENT;
- WM_MOUSEHWHEEL not posted;
- MSG.pt 0;
- GetLocaleInfo lacking the types msvcr80's `setlocale(LC_ALL)` needs;
- GetSpeakerConfig answering stereo (true of the output).

The bridge changes what the game asked in three places: a full-screen device becomes a borderless window at the
desktop's size; the mode list and the adapter mode are the host screen's (diff 0071); and a present interval of ONE
becomes IMMEDIATE unless the runtime's `vsync` option is set.

**The desktop path, rehearsed** (2026-12-22, this program `0ad97c3b...` with its libraries and modules, and in one
run, f2, a variant of it with a mode-list cap; an engineer of ours). What was exercised: SDL's x11 video driver on an
X server, real X input events, full screen on X11 and on Wayland, and SDL's pipewire and pulseaudio audio drivers
playing to a null sink of a sound server. Everything ran inside the sandbox, on X servers, window managers and a sound
server started there; nothing in the rehearsal used a real desktop, a real audio device or a person at the controls
(the owner's later session on the real desktop is described at the end of this section). The runner was not
`run_desktop.sh`. The owner's runner, which holds machine-specific paths and is not in this repository (x11, pipewire
else pulseaudio, `+r_TexturesStreamPoolSize 512`; of the desktop session, only the X server's socket and authority
file, the sound server's sockets and the graphics card passed in; no network; the system's files and the work folder
read-only; one folder writable), was rehearsed in four runs; the other game runs used the engineer's own sandboxed
test runners (on X11 with SDL's x11 driver; on Wayland the headless runner). `run_desktop.sh` is different: it starts
the program outside the sandbox and lets SDL choose its video and audio driver (unless `--audio` names one); it has
only been dry-run. Other engineers ran the game at the same time, so no time here is a performance figure.
- **X11.** Xvfb cannot present the Intel card's Vulkan output (it has no DRI3: Mesa's message "No DRI3 support
  detected - required for presentation"); llvmpipe presents there (shown only with vkcube). A rootful Xwayland on a
  headless weston has DRI3, and the Intel card presents on it. All X11 game runs of the rehearsal and the four
  rehearsals of the runner used it at 1920x1200 with the metacity window manager (Cinnamon's muffin stops rootful
  Xwayland, so it could not stand in). With SDL's x11 driver in a decorated 1280x800 window: main menu, NEW GAME,
  NORMAL, START GAME, the intro video, the island, the skip of its intro, the free fall with the HUD, a look, the
  pause menu, BACK TO MENU, QUIT, YES, status 0 at 339 s.
- **Real pointer and keyboard events** through the X server (XTest, by xdotool; no scripted input of ours): menu
  hover and clicks; in play the pointer is grabbed and hidden ("relative mouse mode on"); looking, including a long
  turn that went on after the X pointer reached the window's edge (judged from pictures; the points delivered were
  not counted); W, S, A, D; firing (ammunition 40 -> 23); Escape to the pause menu with the pointer free and shown,
  and back with it grabbed again; a loss of focus in play opens the game's own pause menu and frees the pointer;
  QUIT, status 0. A press and release inside one game frame was lost in the menu; a press of 150-200 ms works
  (INFERRED: the game samples the button once per frame; it matters for synthetic clicks).
- **Full screen** at 1920x1200, on X11 and on Wayland (weston): a fresh profile asks for full screen 1024x768; the
  window becomes borderless at 0,0 1920x1200 (`_NET_WM_STATE_FULLSCREEN` on X11), the picture is letterboxed with
  160-pixel bars, and the screen's mode is never changed. With this program on X11 (f1): the menu's list held every
  mode the X server offered, up to 5120x2880 (open points); choosing 5120x2880 was applied and kept. Focus away and
  back: no hang and no lost device; the game runs at about 1 frame per second while inactive. Minimized for about 3
  minutes at about 1 frame per second: no hang (the restore was not done; the test driver lost the window). On
  Wayland (w1): the list ended at 1920x1200, and 1920x1200 was chosen in the menu, applied and kept; focus changes
  there were injected through SDL only. On X11, choosing 1920x1200 and minimize then restore were shown only with a
  work program that adds the mode cap (this program plus one runtime diff, not published; f2).
- **A sound server.** A private PipeWire 1.0.5 with WirePlumber 0.4.17 and PipeWire-Pulse, with a null sink, ran
  inside the sandbox (no sound device there). With SDL's pipewire driver and with its pulseaudio driver, the menu
  music (about -28 to -35 dBFS RMS), the intro video (-15 to -25), the level (-17 to -24) and the menus reached the
  sink, and both runs ended with status 0; the mixer reported 0 stale reads; the level's peak reached 0 dBFS once in
  each run. Judged by capture only; nothing was listened to. Without a session manager the game's start hangs: 0 frames
  in 120 s (INFERRED: inside SDL's PipeWire open; open points).
- **The runner itself**, rehearsed four times against a stand-in desktop inside a nested sandbox (an X server that
  refuses a client without its authority cookie, metacity, a sound server in a stand-in runtime folder): full screen
  at 1920x1200 to the menu and QUIT, status 0; a windowed start stopped by the runner's stop option, a normal quit;
  Ctrl+C to the runner twice (the first showed a wrong exit status of the runner, fixed in it; the second gave 0).
- **The real desktop's X server** (read from its own log before the owner's session; nothing was started there
  then): the modesetting driver with glamor on the Intel card and the extensions Present and DRI3, which Mesa's
  Vulkan presentation on X11 needs.

**The first session on the real desktop** (2026-12-24, this program `0ad97c3b...` with its libraries and modules;
the owner of the test machine at the controls). MEASURED from the session's log files (the runtime's log, Game.log,
`game.cfg`, the runner's records of the command, the desktop and the exit), except where marked.
- **How it was started.** By the owner, with the rehearsal's sandboxed runner (not in this repository), not with
  `run_desktop.sh`: the X server's socket and authority file, the sound server's sockets and the graphics card passed
  into the sandbox; `SDL_VIDEODRIVER=x11`, `SDL_AUDIODRIVER=pipewire`; the only game argument
  `+r_TexturesStreamPoolSize 512`; a new user folder.
- **The desktop.** One screen, 1920x1200 at 60 Hz; an X11 session with Cinnamon (the lead's note; not in the session's
  files); the sound server PipeWire 1.0.5 (as its PulseAudio interface reports; the game was given SDL's pipewire
  driver), whose default output is the machine's own sound device. Input: the owner's, through the X server (no
  scripted input was set).
- **Display.** The runtime offered the game 38 display modes (39 from SDL), up to the desktop's 1920x1200; the menu's
  own list was not recorded. The new profile started full screen at the game's default 1024x768: a borderless window
  at the desktop's size, the picture letterboxed, the screen's mode not changed. The owner chose 1920x1200 in the
  menu; the device was reset to a 1920x1200 back buffer, and `game.cfg` at the end held `r_Width = 1920`,
  `r_Height = 1200`, `r_Fullscreen = 1`.
- **Play.** The owner played the level `island` past three enemy soldiers (the owner's report) and wrote that
  "everything looks nice". That is the owner's judgement, not a measurement. FMOD started its DirectSound
  output (Game.log); nothing was said about the sound in this session (not asked, not reported).
- **End.** 0 FATAL lines in the runtime's log. The session ended after about 20 minutes: the owner could not reach
  the lower items of the pause menu (fault A in the open points) and asked for the game to be closed; it was stopped
  with the runner's own stop option (SIGINT to the game). The runtime logged a normal quit, and the runner's exit
  status was 0.
- **Faults seen.** A: after the change of resolution the pointer stays held to the old size. B: switching with
  Alt+Tab felt very unresponsive (the owner's report). Both are open in this state; see the open points.
- Other work ran on the machine during the session, so no time or frame count from it is a performance figure.

Does not work yet, or untested:
- The logo videos at start-up do not play, and the 5.1 speaker setting cannot be reached (O5).
- Not exercised:
  - inland play, AI fights (the owner's session went past three enemy soldiers; how they were met is not recorded),
    vehicles;
  - multiplayer, and a client connecting to a server;
  - on the real desktop: play beyond the point the owner reached, a judgement of the sound by ear, and a start with a
    resolution already saved; every run was in the sandbox (the owner's session of 2026-12-24 too), and every run
    before that session had sound to SDL's dummy or disk driver or to a private sound server's null sink, on a
    headless weston or an X server started there, with scripted input or input injected by a test tool;
  - a Wayland desktop session (only a headless weston inside the sandbox was used);
  - other graphics cards than the test machine's Intel Meteor Lake integrated graphics;
  - the DX10 renderer and the 64-bit modules;
  - the desktop runner `run_desktop.sh` itself, which was only dry-run (the rehearsal and the owner's session used
    another runner).

## Known faults and open points of this state

These come from the integrator's notes and reports of merged2, from the death-crash work, from the independent check
of this program, from the rehearsal of the desktop path and from the owner's first session on the real desktop. Each
says what was MEASURED there and what is INFERRED.

- **A. After a change of resolution in full screen the pointer stays held to the old size** (the owner's first
  session on the real desktop, 2026-12-24, this program). Open in this state; a fix is being worked on and is not in
  this repository.
  - What the owner saw: after changing the resolution from the default 1024x768 to 1920x1200 in full screen, the
    pointer could not go below the save and load items of the pause menu, so OPTIONS, BACK TO MENU and QUIT could
    not be reached; the game could not be closed from its menu.
  - MEASURED in the runtime's log: each time the game takes the pointer it calls `ClipCursor` with the same rectangle,
    1024x768 at 448,197 to 1472,965 (centred across the 1920x1200 desktop, 19 points above its centre), before and
    after the change. Before it, the runtime confined the pointer to the letterboxed picture (160,0, 1600x1200 of the
    1920x1200 window), as intended. After the device's reset to a 1920x1200 back buffer it confined it to 0,0,
    1024x768 of the window, the first time 13 s after the reset and every time after that.
  - INFERRED, being checked: the game still takes its window to be 1024x768, because the runtime's emulated window
    keeps the size the game gave it at start; on Windows a full-screen Direct3D 9 device resizes its window to the
    new mode at the reset.
  - The rehearsal's logs already show it: after the change through the menu the runtime confined the pointer to 0,0
    1024x768 of the window in f2 (X11, the cap variant) and w1 (Wayland, this program), and to 0,60 384x288 after
    5120x2880 in f1. It was not noticed then. The test driver's QUIT clicks in f2 and w1 landed on the OPTIONS screen
    and were put down to a driver mistake (INFERRED now: probably this fault). A start with 1920x1200 already saved
    in `game.cfg` has not been tried on the real desktop.
- **B. Switching with Alt+Tab felt very unresponsive** (the owner's report, first session, this program). Open in
  this state; a fix is being worked on and is not in this repository.
  - What the owner saw: switching with Alt+Tab felt very unresponsive.
  - MEASURED in the runtime's log: 8 "host focus lost" and 7 "host focus gained" lines. While the window was not
    focused, the runtime logged a stall line (a second or more without a frame) after every single frame, as in the
    rehearsal.
  - The runtime reads the host's events once per frame, so an event that arrives while the window is not focused (the
    focus coming back, a key) can wait until the next frame before it is handled (INFERRED from the two; the log
    stamps an event only when it is read). The focus losses themselves came while the game ran at its normal pace,
    and at each of them the pointer was freed within 3 ms of the logged loss (at 7 of the 8 in the same millisecond).
  - Whether this slow pace is the game's own behaviour while it is not the active application is not established.

- **O1. FATAL after the player dies in the water: fixed in this program by diff 0091** (MEASURED in the death-crash
  work and confirmed by the independent check of this program; the rule of the fix is not complete, see "What stays
  open there").
  - **The fault, in merged2 and earlier.** After the player drowned, the game printed "Loading last save game in 0
    seconds", then stopped with `FATAL: call at 3953d4dc returned to 00000000 instead of 3953d4e1` (esp 400dba11,
    ebp 0) and exit status 2. It was seen 3 times by the integrator and the gameplay track (which had taken it for
    the old exit FATAL), reproduced by the independent check of merged2 on its first try, and then 5 of 5 times by
    drowning (`inputs/d01-drown-reload.txt`) and once by the console's `kill` in the sea (`inputs/d04-kill-in-water.txt`)
    with merged2's program. A `kill` in the free fall did not reach it (one run).
  - **Cause: a translator defect in its model of the x87 stack.** The translator keeps the x87 stack in C locals in
    some functions and in the CPU record in the others, and it assumes that a call through a pointer leaves the
    stack as it was. CryAISystem's function 0x31014df0 calls a physics method through a pointer that returns a float
    in ST0, then compares it with zero and pops it. Under the assumption that is a net pop, so the function was
    given an x87 effect of -1, where the CPU's is 0. That function keeps its stack in the record, so nothing checked
    the assumption there, but its caller 0x3114ae40 keeps its stack in locals and, at its return, set the emulated
    top one below empty. The emulated x87 has no tag word: `fxam` reports "empty" only when the top is 0. So the next
    call of Wine msvcr80's `_CIpow` (from CryNetwork, during the reload) spilled 7 phantom values into its 0x44-byte
    frame, and the 7th overwrote the saved frame pointer; the CryNetwork function that called it then restored its
    stack from that pointer and returned to address 0. The cause
    was found with the diagnostic of diff 0092 (`CRYCLI_X87_WATCH=1`) and an instrumented build of CryAISystem.
  - **The rule of the fix (diff 0091, `translator/codegen.py`).** Once the stack effects of all functions have
    settled, a function that makes a call through a pointer with an assumed effect and then reads below its entry
    depth gets an unknown effect. The unknown effect reaches its callers, and they keep their x87 stack in the CPU
    record, which always follows the CPU. No game code, data or Windows function changes.
  - **How much it touched.** In the 27 modules, 112 functions read below their entry depth after a call through a
    pointer and now have an unknown effect. The generated code changed in 4 functions, all in CryAISystem (0x3114ae40,
    0x31186430, 0x31186740, 0x31189c20): each had kept its stack in locals and had taken a wrong -1 from such a
    callee. 5 of 633 generated files changed; the byte check is unchanged (948 = 913 + 35 + 0).
  - **Evidence for the fix.**
    - The death-crash work: 11 of 11 death runs with this program (5 drownings, 3 `kill`s in the sea, 3 in the free
      fall) showed the countdown, the reload of the last save and the level start again, and ended by the console's
      `quit` with status 0 and 0 FATAL lines; a drowning run with the x87 watch on reported no drift.
    - The independent check of this program: every death it caused was followed by the countdown, the reload and
      more play, with status 0 and 0 FATAL lines (drowning 7 of 7, `kill` in the sea 3 of 3, `kill` under water at a
      rock 2, `kill` on land 2 of 2, 2 drownings inside a 33-minute session); merged2's program on the same drowning
      script stopped with this FATAL 2 of 2 times, right after the countdown. The `kill` in the free fall was not
      repeated: that part is the death-crash work's own result, not independently confirmed.
    - The check confirmed the cause as far as it could: in merged2's generated C, exactly these 4 functions, and no
      other function that keeps its stack in locals in the 27 modules, set the top below their entry depth at their
      returns; in this program none does. 0x31014df0 does 1 push and 2 pops after its call through a pointer. The
      count of 112 functions is the translator's log, not recounted by the check. That 0x3114ae40 is what runs at
      the countdown in merged2 was not checked by the check (it needs the diagnostic build); it is the death-crash
      work's result.
    - The second clean-room build ran the drowning scripts d01 and d02 with the program it built: countdown, reload,
      replayed intro, status 0, 2 of 2. That is a rebuild with smoke runs, not a check of the fix.
    - The guest test `tests/x87delta` (a small program of ours with the same construct and no game code) stops with
      the same kind of FATAL 5 of 5 times with merged2's toolkit, and passes 5 of 5 times (15 checks each) with 0091;
      the check and the second clean-room build repeated this.
  - **What stays open there: the rule of 0091 is right for this fault and NOT complete** (MEASURED by the
    independent check).
    - 0091 gives an unknown effect only to a function that makes the call through a pointer itself and then reads
      below its entry depth. The same construct one call further away is missed. The check wrote five guest programs
      of its own (no game code) around that construct. Four of them fail with the fixed toolkit by the same mechanism
      (the emulated top moves 0 -> 1, then the same kind of FATAL), 5 of 5 times each, while the same assembly keeps
      the x87 top on the real CPU 5 of 5 times: a float returned through a pass-on wrapper (`call eax; ret`) and read
      by a direct caller; a wrapper with a `jmp` between the call through the pointer and its `ret`; a thunk
      `jmp eax` to the float function; two pass-on wrappers in a row. The fifth case (the call through a pointer in
      a loop inside the reader) passes.
    - The x87 effects that are still assumed, counted by the check in the 27 modules (from the translator's log or a
      scan of the generated C):
      - calls through a pointer in functions that keep their stack in locals: 12,950 sites, checked at run time (a
        wrong effect stops the program with a FATAL that says so);
      - calls through a pointer, not in tail position, whose float could reach a `ret` unread, in functions that keep
        their stack in the record: 66,053 sites of that shape (most return nothing on the x87); not checked;
      - calls through a pointer in tail position (pass-on functions): 21,498 functions, 14,703 tail sites; checked
        only in direct callers that keep their stack in locals;
      - exits by an indirect jump (`jmp` through a register or memory): 1,973 sites, of them 1,582 unresolved
        register jumps; not checked;
      - calls and tail jumps through the import table into the runtime: 2,097 imports, 684 names, counted as effect
        0; INFERRED from the names that none returns a float in ST0;
      - host code calling guest code (window procedures, threads, DLL entry points, timers, sound and input callbacks,
        exception handlers; about 40 places): the x87 top is neither set nor checked;
      - resumption after a `catch` or `setjmp` (18 `setjmp` calls): the resumed functions keep their stack in the
        record (INFERRED equal to the CPU).
    - The reading shape exists in this build: 13 functions that keep their stack in the record (in Cry3DEngine,
      CryAISystem and d3dx9_34) read ST0 right after a direct call of a function whose float can only come from a
      call through a pointer or an indirect jump. Their effects are probably wrong (INFERRED). A scan of the generated
      C found no live instance: none of them reaches a caller that keeps its stack in locals, and no such function in
      the 27 modules sets the top below its entry depth. So this build is not affected; a translator change, another
      build configuration or another game can make one live.
    - The death-crash work had written that the other assumed effects were not seen to cause harm. The check refuted
      that as stated: they cause the same failure in guest programs, though no live instance was found in the 27
      modules.
    - The next translator change is to complete the rule (carry an "assumed" mark with each effect and treat a reader
      below its entry after such a call as unknown, with the check's five cases as its test). It is not done. A
      run-time stop when the top is not 0 at a frame's Present was proposed as a cheap net; also not done.
    - The emulated x87 still has no tag word (`fxam` reports "empty" exactly at top 0), so any drift of the top would
      again reach the 16 spill loops of the same kind in Wine msvcr80's `_CI*` functions and lose a frame; modelling
      the tag word costs a test on every x87 push and pop and a full recompile, a design decision, and would be a
      mitigation, not a fix.
    - The diagnostic 0092 is in the published program, off by default; it costs one test of a global on every call
      through a pointer.
    - The 4 functions now keep their stack in the slower record. On the idle machine, at 1280x800, the mean was 2.0 %
      lower, inside the run-to-run spread (third frame-rate measurement); with two runs per side a difference of this
      size is neither shown nor excluded.
    - INFERRED, not established: the AI code at 0x3114c5a0 runs a check that only applies to a body in the water.
      What the original does after a death was not compared with a Proton run. Pictures seen around the death are
      listed as their own open points below (the black picture at the sea impact; F5 in the water).
  - **The published server build has the same x87 model.** The assumption is in the pinned toolkit itself; after the
    server's 33 diffs it is in `translator/codegen.py` lines 772-775 (a call through a pointer counted as effect 0)
    and 842 (the function's effect taken from that count), and described in `translator/fpustack.py` lines
    19-20. The server build ([README.md](README.md)) predates this fix and has not been examined for it.
- **O2. The mouse wheel: classed as not a defect.** The wheel reaches the game: as WM_MOUSEWHEEL, as DirectInput's
  lZ, and with the MK_ state. No list in the options scrolls by it, and neither does the console. The owner checked
  the original under Proton on 2026-12-22: neither the VIDEO MODE list nor the console's scroll-back scrolls by the
  wheel there either. The integrator reports this check but did not repeat it. So it is taken as the game's own
  behaviour; wheel scrolling stays a low-priority wish.
- **O3. The objectives key: answered, not a defect.** The gameplay track pressed O and the pictures showed nothing.
  The game's own prompt says "[ Tab ] - View objectives and map", and the independent check held Tab: the OBJECTIVES
  panel and the STRATEGIC MAP appear.
- **O4. A sound repeat in the intro video.** The video's sound repeated once for 0.5 s in runs that also saved
  back-buffer pictures during the video. Such a picture holds the game's thread for 0.46-0.74 s, and the CRI player
  then repeats 0.5 s of its sound; the sound track found that after the repeat the sound stays 0.5 s behind the
  picture. This was not seen in runs without such pictures.
- **O5. The logo videos and the 5.1 setting.**
  - The logo videos at start-up are not played. The launcher's own DisableIntros rows are in the translated CryGame.
    The launcher's `-splash` variant would need another set of modules and a full translation.
  - The 5.1 speaker setting cannot be reached. The game takes the speaker layout from the system's answer, which is
    stereo. This needs a design decision.
- **O6. Frame rate of merged2: answered.** One timedemo on the shared machine had looked slow; the GPU was throttled
  then (1017 of 1850 MHz, 85 C) and the run had other settings. Run alternately with the first merged build on the
  idle machine, merged2 gave the same frame rate within the spread (second measurement above). Both programs were
  10-17 % below the first day's figures, with the GPU held by its power limit. INFERRED: O6 came from the machine's
  power and thermal state and those settings, not from the build. The first day's GPU state is not known.
- **The exactly-full atexit table.** If the table is full when a registration comes during the walk, Microsoft's rule
  grows it too, and the block may move: 50 of 50 runs of that case end in a FATAL in the guest test. The game was not
  seen to reach this case.
- **Wine's `_msize` and `_cexit` differ from Microsoft's runtime** (exit track). `crt_onexit.c` does not use `_msize`.
- **The DirectSound guest test** is sensitive to a game run on the same machine. A first series, run beside game runs,
  passed runs 1-5, then failed runs 6 and 7 on the capture analysis (117 and 170 failures; in run 6 two pieces ran
  together across the 300 ms gap after piece 42), and was stopped. INFERRED cause: the pace of the disk driver under
  load. Run alone on the quiet machine, the 20-run series passed 20 of 20. Run it alone.
- **The main menu after BACK TO MENU has no world map** in its background (a plain green grid); the first menu of
  every run shows it (integrator's c02, confirmed by the independent check of merged2). Not investigated, and not
  compared with the original.
- **Pauses at quick load** (merged2, shared machine): in the independent check's play run 5.66 s without a frame at
  F9; in its 15-minute session 16 pauses of 1.08-2.69 s, each starting at an F9, and 1.28 s at the return to the
  menu; in the integrator's g09-2 one pause above 1 s after control, 1.87 s at the first F9. How much of this comes
  from the shared machine is not known.
- **Host memory still rises while the guest's is flat** (merged2, g09-2): the host's resident memory rose from 1,276
  to 1,424 MB, still about 1.7 MB a minute while the player stood idle, while the guest's memory was flat for the
  last 17 minutes. Cause not investigated.
- **Full-scale samples in the captured sound:** 0 in the video and the level intro, 63 in the later play of c02 (the
  game's own mix; the first merged build found clipping in FMOD's own output too).
- **F5 in the water wrote no save** (independent check of this program): in its 8 runs that drowned or were killed
  in the sea, F5 pressed in the water left only the level-start save, so F9 reloaded the level start; F5 under water
  at a rock (2 runs) and in the 33-minute session did write a save, and F5 on land wrote one every time. Not compared
  with the original (INFERRED: a rule of the game's own, for example right after a load; not a fault shown).
- **One fully black picture at the sea impact, with both programs.** In three of the check's drowning runs the picture
  at the splash was fully black, the HUD too, at the first splash (before any death) and at the replayed one. Pictured
  every second, merged2's program and this one each show one fully black picture at the first splash and a normal one
  1-3 s later, so it is not from the fix. The Proton reference picture at the splash (pictures 6.6 s apart) is very
  dark but not black. Not compared with the original at the same instant. Related: blue frames with vertical streaks
  at the splash in two runs, and soft coloured streaks or blotches over the dark countdown pictures once their
  contrast is stretched, with both programs and in Proton's countdown picture (the second clean-room build saw faint
  coloured diagonal bands there in one picture); INFERRED to be the game's own blurred under-water light, not proven
  identical.
- **On X11 the resolution list holds the modes SDL reports, also those above the desktop's size** (desktop rehearsal):
  on a rootful Xwayland with a 1920x1200 screen the menu's list ended at 5120x2880; choosing it gave a 5120x2880 back
  buffer, scaled down into the screen, which worked but draws 14.7 million pixels a frame. On Wayland the list ended
  at the desktop's size. A cap at the desktop's size exists in our work folder as a diff and was measured there (the
  list then ends at 1920x1200); it is not in this repository's state. On the real desktop's Xorg at 1920x1200 (the
  owner's first session) the runtime offered the game 38 modes (39 from SDL, where xrandr lists 18 for the panel: the
  other modes come from SDL, not from the X server's list), the largest 1920x1200; the menu's own list was not
  recorded. Not compared with the original.
- **Without a sound session manager the start hangs** (desktop rehearsal): with PipeWire running but no WirePlumber,
  the game made 0 frames in 120 s; its main thread waited on a futex while SDL's PipeWire threads existed (INFERRED:
  inside SDL's PipeWire open); there is no timeout. A normal desktop runs a session manager. `run_desktop.sh --audio
  dummy` is the script's way to start without sound (not run).
- **A resolution given on the command line is not saved by the game** (desktop rehearsal): after a start with
  `+r_Width 1920 +r_Height 1200`, `game.cfg` still said 1024x768. A size chosen in the game's menu is saved: with
  this program, `game.cfg` after the run held 5120x2880 on X11 (f1) and 1920x1200 on Wayland (w1), and 1920x1200 in
  the owner's session on the real desktop. Not compared with the original.
- **A press and release inside one game frame is lost by the menu** (desktop rehearsal, synthetic input only): an
  `xdotool click` did nothing, a press held 150-200 ms works. INFERRED: the game samples the button once per frame; a
  finger's click lasts longer. Not compared with the original.
- **Scripted LOAD GAME picks the first entry in the save list.** Which save that is depends on the files' dates.
- **Not a defect:** a pure white screen about 53 to 67 s after the level starts. It is the game's own transition: the
  original under Proton shows it too. The mouse wheel not scrolling lists (O2) is also classed as the game's own
  behaviour.
- **Not verified on Windows:** every claim about Windows here comes from the documentation or from Proton runs.
  Nothing was run on Windows.

## How it was verified

Sources: the death-crash work (this program), the independent check of this program, a second clean-room build of this
program from this repository's instructions, the rehearsal of the desktop path and the owner's first session on the
real desktop (both under "What works and what does not"), the integrator's final report of merged2, the independent
check of merged2, the independent check of the first merged build, the release engineer's staging proof and a
clean-room build of merged2 from this repository's instructions.

**This program (`0ad97c3b...`), by the death-crash work** (2026-12-22, on a machine shared with other engineers'
runs, so no time from it is a performance figure):
- The two diffs were checked by a script that applies them to fresh copies of merged2's toolkit and host sources and
  compares the result with the work copy: identical. The host sources did not change.
- The re-translation with 0091: 628 of 633 generated files byte-identical to merged2's, 5 changed (the 4 CryAISystem
  functions of O1, and 6 functions that only moved by a blank line because the file split moved). 5 objects
  recompiled, link status 0.
- Self-test 92 of 92 and 419 of 419; byte check 948 = 913 + 35 + 0, hooks 1 and 0; the 27 modules byte-identical to
  merged2's.
- Guest tests and game runs: as listed under "State" and in O1.

**This program, by an independent checker** (2026-12-22; it did none of the work on the fix). The frame-rate series ran
first, on the quiet machine (10:03-11:10, the checker the only one running anything heavy); everything after 11:10 ran
on a machine shared with other engineers' runs, so no time from that part is a performance figure. Verdict: fit to
replace merged2 as the current client and as the published state, with one risk recorded (the rule of 0091 is not
complete, O1).
- Identity: 0091 and 0092 applied to fresh copies of merged2's toolkit and host sources give the work copies with 0
  differing lines; they change `translator/codegen.py`, `runtime/win32/main.c` and `runtime/cpu/fpu.c`. Of the 633
  generated files 5 differ; they hold 539 functions on each side, 535 with identical text and exactly 4 changed (the
  4 of O1). Those 5 objects and the 2 runtime objects, compiled again, are byte-identical to the work build's; the
  relink gives SHA-256 `0ad97c3b...`. Byte check 948 = 913 + 35 + 0, hooks 1 and 0; self-test 92 of 92 and 419 of 419.
- The x87 model: the stated cause confirmed for the 4 functions by a scan of its own and by reading the generated
  code; the rule found right but not complete (five guest cases of its own, four failing; the counted list of assumed
  effects; no live instance in the 27 modules); all under O1.
- Deaths, regression runs, the drift watch and the frame-rate measurement: as under "State", in O1 and in the third
  frame-rate table.
- Not checked: that 0x3114ae40 runs at the countdown in merged2 (needs the diagnostic build); the translator's own
  effects for the 13 reading functions (needs a translation with its explanation option); whether the original shows
  a black picture at the splash or refuses F5 in the water (no Proton runs); the `kill` in the free fall (not
  repeated).

**A second clean-room build, of this program, from this tree (2026-12-22).** An engineer followed this file's
steps 0-9 from a fresh work folder, with the repository's committed files (465) and this tree's files over them (341);
a hash list of all 801 files was made before the build and still matched after it. Local copies stood in for the
downloads and the supplied files, each with the hash or commit named here checked: the game, the toolkit checkout
(`d25ba47`, clean), Wine's two DLLs, Microsoft's package, the SDL3 archive, the DXVK clone with its 5 submodules, and
the three Python packages. `scripts/env.sh` was `env.example.sh` with its placeholders filled and the client lines
un-commented. All times are from a shared machine, for orientation only.
- Every step 0-8 ran as written, with no fix and no change to any file of the tree. Step 9 ran only with `--dry-run`.
- Step 2: all 100 diffs applied; the toolkit check printed IDENTICAL. Step 3: `deps_sdl3.sh` status 0 (84 s) and
  `deps_dxvk.sh` status 0 (200 s; its commit check printed the DXVK commit and its 5 submodules as named; the build on
  exFAT took the documented copy fallback). Their new stops were tried on scratch copies: `deps_dxvk.sh` stopped with
  status 1 on a changed DXVK commit, on a changed submodule commit and on a copy without `.git`; `deps_sdl3.sh`
  stopped at the failing configure step through its error trap.
- The translation: 36 min 35 s, peak memory 12.58 GB; 80,458 functions, 6,685,119 instructions, 0 discovery errors,
  633 files; the log line "112 functions read below their entry depth after a call through a pointer". The
  compile: 694 files, 0 failures, link status 0 (819 s).
- Identical to the work build: toolkit/ (283 files), the 27 modules, the generated C (633 files), the bridge's
  wrappers, all 694 objects, the SDL3 and DXVK libraries rebuilt from source, and the program (124,251,200 bytes,
  SHA-256 `0ad97c3b...`, bit for bit). src/ differs exactly by the two changes made at staging (below), so these
  are MEASURED to leave the program unchanged.
- Self-test 92 of 92 and 419 of 419. Byte check 948 = 913 + 35 + 0; hooks: 1 in msvcr80, 0 in the game's modules.
- Guest tests (`tests/run_tests.sh`), each with the result written in its header: code pages 248 of 248;
  client-runtime 10 pass, 0 fail; `_CIpow` 8 cases, 33 of 33 each; `__dllonexit` 50 of 50 PASS (walk cases) and 5 of
  5 (lifo cases), and the exactly-full case 50 of 50 FATAL, as documented; DirectSound 3 of 3 (run beside other
  engineers' games);
  `x87delta` 5 of 5.
- Nine game runs, each with a fresh user folder and no seed, all with status 0, 0 FATAL lines and 0 DXVK error lines:
  the 60 s menu run and the 300 s level run of step 8 (ended by the time limit); the c02 command of step 8 (ended by
  itself at 573.7 s); the main menu then QUIT and the level then the console's `quit`, with scripted input from
  `inputs/`; d01 and d02 in the form of section 10 of the write-up (the countdown, "SAVE GAME LOADED SUCCESSFULLY",
  the replayed intro; d02 ended by the console's `quit` at 310.8 s); the timedemo command of the write-up, to its end,
  and once more with three back-buffer pictures. The pictures were looked at: the main menu and its QUIT dialog, the
  console with `quit`, the c02 path (with the main menu after BACK TO MENU without its world map, the known open
  point), the drowning, countdown and reload, the timedemo's daylight frames.
- The game's own first-start rating was class 2 (MedSpec) in 6 and class 3 (HighSpec) in 3 of these fresh folders.
- Not run: the downloads (no network) and the desktop runner of step 9 (dry run only). This was a rebuild with smoke
  runs, not an independent check of the fix.

**This program on the real desktop, by its owner** (2026-12-24, on the machine shared with other work, so no time
or frame count from it is a performance figure). The owner played; the lead read the session's log files (the
runtime's log, Game.log, `game.cfg`, the runner's records of the command, the desktop and the exit) and the owner's
messages, and a release engineer checked the statements used here against those files. Checked in them: the
program's SHA-256 (`0ad97c3b...`), the runner and its settings, the desktop's screen and sound server, the display
lines before and after the change of resolution, the `ClipCursor` lines of fault A, the focus and stall lines of
fault B, 0 FATAL lines, the runtime's last line and the runner's exit status. The owner's report ("everything looks
nice") is a judgement, not a measurement; the sound was not judged by ear. INFERRED parts are marked in A and B.

**The tree in this repository, at staging (2026-12-22, third pass).** A script started from the public repository's
committed files plus the new files, and from a fresh export of `d25ba47`. It checked:
- `apply_series.sh --series series-client` (100 diffs) gives a toolkit tree file-by-file identical to this program's
  work build (283 files). The work tree's `toolkit/build`, the self-test's output, was not compared. The file dates
  were taken out of the diffs' `---` and `+++` lines; each diff equals its work file apart from those dates (and, for
  diffs cut from the folder above the toolkit, the `toolkit/` part of their paths).
- `client/src/` is identical to the work build's host sources, apart from two changes made here: the unused older
  config `client26.py` is not published, and the module count in `client27.py`'s docstring is corrected (22 game
  DLLs, not 23). That these two changes leave the program bit-identical was MEASURED by the second clean-room build
  (above).
- The launcher tool and `prepare_modules.sh`, inside the sandbox, gave 27 modules byte-identical to the work build's.
  The tool's log of applied rows and neutralised relocation entries is identical too. The table's columns are the
  launcher work's, with the original bytes replaced by their SHA-256, the `source` column cut to the launcher
  function's name and some `purpose` texts shortened.
- `d3d9gen.sh` gave the work build's wrapper files.
- `build.py`'s 694 compile commands and its link command, recorded without compiling, are identical to those of the
  work build's script once the folder names are mapped.
- With the default list, the server's toolkit comes out exactly as before.
- After the second clean-room build only documents and one comment in `scripts/env.example.sh` changed in this tree
  (the fourth and fifth staging passes, 2026-12-24); the staging proof was run again and passed.

**A clean-room build of merged2 from this tree as it was then (2026-12-22).** An engineer followed this file's
steps from a fresh work folder, using only the repository's committed files with the new files over them. Local copies
stood in for the downloads and the supplied files (the game, Wine's two DLLs, Microsoft's package, the SDL3 archive,
the DXVK clone), each with the hash or commit named here checked. All times are from a shared machine, for orientation
only.
- Every step 1-8 ran as written, except the byte check of step 7, which then used an undefined `$D3DX`. It passed
  once the file was extracted by the two `cabextract` lines that step 7 now has.
- The translation: 27 min 11 s, peak memory 12.58 GB; 80,458 functions, 6,685,119 instructions, 0 discovery errors,
  633 files. The compile: 694 files, 0 failures, link status 0.
- Identical to the work build: toolkit/, src/, the 27 modules, the generated C (633 files), the bridge's wrappers,
  all 694 objects, the SDL3 and DXVK libraries rebuilt from source, and the program (124,250,880 bytes, SHA-256
  `f8b7a62d...`, bit for bit). No folder path is compiled into the program.
- Self-test 92 of 92 and 419 of 419. Byte check 948 = 913 + 35 + 0; hooks: 1 in msvcr80, 0 in the game's modules.
- Guest tests (`tests/run_tests.sh`): code pages 248 of 248; client-runtime 10 pass, 0 fail; `_CIpow` 8 cases, 33 of
  33 each; `__dllonexit` 50 of 50 PASS (walk cases) and 5 of 5 (lifo cases), and the exactly-full case 50 of 50
  FATAL, as documented; DirectSound 3 of 3.
- Game runs, each with a fresh user folder and no seed: the 60 s menu run and the 300 s level run of step 8 ended by
  the time limit with status 0; the c02 command of step 8 ended by itself with status 0 at 595.9 s. Two more runs with
  scripted input from `inputs/`: the main menu then QUIT (status 0 at 28.1 s), and the level from the command line
  then the console's `quit` (status 0 at 105.0 s). Every run had 0 FATAL lines and 0 DXVK error lines. The pictures
  were looked at: the main menu and its QUIT dialog, the level intro with its captions ("Seven days later…" with a
  correct ellipsis), free fall with the HUD, the beach, quick load back to the quick save's position and view, the
  pause menu.
- Not run: the downloads (no network) and the desktop runner of step 9 (dry run only).

**merged2, by its integrator.**
- `verify_series.sh` rebuilt the tree from the first merged build plus 17 diffs and printed ALL IDENTICAL; it was
  re-run on 2026-12-22.
- The generated C is the exit track's translation, done with the same translator files, config and modules.
- 676 of 694 objects were reused from that track, because their inputs and flags were identical; the other 18 were
  compiled. Six random generated files were recompiled for comparison, plus `code_003.c`, `table.c` and `stubs.c`:
  all identical.
- Self-test: 92 of 92 and 419 of 419.
- Guest tests: code pages 248 of 248; `__dllonexit` with the hook 50 of 50 per case, as the exit track found;
  client-runtime tests 10 of 10 and the DirectSound test 20 of 20, both run alone on 2026-12-22.
- Byte check: 948 = 913 + 35 + 0.
- Hooks: 1 in msvcr80, 0 in the game's modules.
- The game runs listed under "State" and "What works", the 33-minute session g09-2, and the second frame-rate
  measurement.

**merged2, by an independent checker** (2026-12-22, on a machine busy with another engineer's
translation, so no time from it is a performance figure):
- No shortcut: every round-2 diff read in full; byte check 948 = 913 + 35 + 0; one hook in all of the generated C, in
  Wine's msvcr80; the game modules' generated C byte-identical to the first merged build's. 17 functions marked
  SIMPLIFIED were called in its play run (call counts). That is not the integrator's list above: the check counted
  calls of marked functions, the integrator the simplified answers given. The check's 17 include
  GetQueuedCompletionStatus, PulseEvent, SuspendThread and ResumeThread, ClipCursor and IDirectSound8::GetCaps; they
  lack SetFileAttributesA, SetThreadPriority, getaddrinfo and DirectDrawCreate.
- Rebuilt toolkit/ and src/ from the recorded base plus each diff taken from its origin folder: identical. Recompiled
  71 objects not generated from the modules (the runtime, the bridge with its d3d9gen wrappers, our host code) and
  19 generated objects: identical. Relinked: SHA-256 `f8b7a62d...`, 124,250,880 bytes.
- Self-test 92/92 and 419/419; client-runtime tests 10 pass, 0 fail; `_CIpow` 8 cases of 33 of 33; `__dllonexit`
  20 runs per case, with the exactly-full case 20 of 20 FATAL as documented.
- Its own tests of the fixes: code pages 83 of 83 strict vectors (the best-fit table a known SIMPLIFIED difference);
  6-channel fold-down levels exact per channel within 0.0001, LFE silent, saturation at 1.0, 3 runs; no pad 21 of 21.
- Its own game runs, each with a fresh user folder: START GAME 3 of 3 reached the level, the intro sound aligned with
  the video's own soundtrack with no inserted repeat; 10 of 10 level runs ending by the console's `quit` and 3 of 3
  timedemos with status 0; a play run with look, move, fire, F5 and F9 (position and view back), the pause menu and
  QUIT, ending by itself with status 0; a 15-minute session with status 0, guest memory 690.9 -> 741.9 MB, pauses
  above 1 s only at F9 and at the return to the menu; the caption identical to the Proton picture in rows 100-799;
  llvmpipe giving the same pictures as the Intel card; Tab showing the objectives; the crash after a death in the
  water reproduced.
- The second frame-rate measurement's table matches its evidence folders.
- Refuted: nothing. Could not check: the 20-run DirectSound series, the virtual pad, a click whose press and release
  fall in one frame, wheel scrolling (its list needed no scrolling), the pause-menu save and load, the level switches,
  the integrator's 2560x1440-pixel scale-2 case, the menu music's correlation and the float format, the
  capture-device enumeration, O4, any performance figure, whether the original also loses the main menu's world
  map after BACK TO MENU, the exact sums of the game's GetDeviceState reads when looking (run g13), and the controls
  beyond move, sprint, jump and fire (crouch, prone, binoculars and the rest).

**The first merged build, by an independent checker** (2026-12-21). Verdict: mostly confirmed; one picture
description refuted (a picture said to show a frozen menu after START GAME was entirely black):
- rebuilt toolkit/ and src/ from the recorded base plus each track's diffs, taken from the track folders: identical;
- relinked: 66 of 66 objects not generated from the modules and 16 random generated objects identical, and the binary
  `19cd10d5...` bit for bit;
- byte check: 0 unexplained bytes; `d3dx9_34.dll` identical to Microsoft's file;
- self-test 92/92 and 419/419; client-runtime tests 10 pass, 0 fail;
- 18 game runs with 0 DXVK error lines;
- 3 timedemos ran to their end.

That check confirmed a known open item, the FATAL at every exit after a played level (11 of 11), and found two new
defects; the round-2 tracks then fixed all three:
- the caption's ellipsis was shown as three wrong glyphs;
- a phantom gamepad made the prompts name pad buttons.

**Pictures and sound.** Pictures were judged by looking at them. Sound was judged only from software captures
(SDL's disk driver or a null sink), never by listening. The only run set up for a real sound output, the owner's
session on the real desktop, was given SDL's pipewire driver and the desktop's PipeWire server; the runtime's log
records no sound-device line, so whether the sound reached the device is not recorded, and nothing was reported about
the sound there.

## Layout

    CLIENT.md                   this file
    client/stage.sh             copies the client's files, toolkit-patches/, the launcher tool, port/src and
                                scripts/bakeoff/sbx.sh to $CRYSIS_CLIENT
    client/src/client27.py      AntiStatic build config: 27 modules, SHA-256, bases, load modes, HOOKS (1, msvcr80),
                                IMPORT_ALIASES and discovery hints for d3dx9_34, the 9 EXTRA_ENTRIES
    client/src/winapi/          Windows functions shared with the server (the client's copy: memory status above 2 GB,
                                exit trace, display modes from the host)
    client/src/winapi_client/   Windows functions only the client needs (display, keyboard and clipboard, named
                                kernel objects, DirectDraw probe, msacm, PROPVARIANT, shell, WSAAsync, GDI escape)
    client/src/net/             sockets (identical to the server's port/src/net)
    client/src/port/            port.h, start-up glue (port_client.c), the bridge's settings (port_gfx.c), window and
                                input glue (port_window.c), test aids: scripted input (port_input.c, inert unless
                                CRYCLI_INPUT is set), virtual pad (port_vpad.c, CRYCLI_VPAD), stall log (port_stall.c)
    client/scripts/             common.sh, setup_toolkit.sh, verify_toolkit.sh, deps_sdl3.sh, deps_dxvk.sh,
                                prepare_modules.sh, check_modules.py, translate.sh, d3d9gen.sh, build.py,
                                stage_libs.sh, selftest.sh, bytecheck.py, run_game.sh + inner_game.sh (headless runner),
                                run_desktop.sh (your desktop)
    client/inputs/              scripted-input files of the work runs (menu tours, the combined run c02, level runs,
                                the death runs d01-d04, the tracks' runs in exitfix/, sound2/, textpad/, gameplay/)
    client/tests/run_tests.sh   builds and runs the guest tests; make_host_src.sh and host-src-patches/ (the server's
                                port/src plus two diffs) give the host code they link with
    client/tests/rt/            client-runtime tests T1..T10 and the code-page test (guest crt.exe + crt_d.dll)
    client/tests/cipow/         Wine msvcr80's _CIpow called as CryNetwork calls it
    client/tests/onexit/        __dllonexit with Microsoft's growth rule
    client/tests/ds/            DirectSound formats and fold-down through SDL's disk driver
    client/tests/x87delta/      the construct behind O1: a float from a call through a pointer, then _CIpow (diff 0091)
    client/tools/gen_cp_tables.py  writes runtime/win32/codepage_tables.h from Python's codecs
    launcher/apply_patches_client.py  the client's static patch tool (hash check per site, relocation neutralisation)
    launcher/patches-6156-x86-client.tsv  the 34 launcher rows of Crysis.exe v7 for build 6156 (no original bytes)
    toolkit-patches/series-client  the client's list: the 33 server diffs, then client/0026..0092
    toolkit-patches/pristine-client.sha256  pinned hashes of the 37 toolkit files the client list changes
    toolkit-patches/client/     the 67 client diffs and origins.tsv

The scripts find the staged folder from their own location. Every other path comes from `CRYSIS_WORK`,
`CLIENT_GAME` (another game folder), `CRYSIS_BAKE`, `CRYSIS_DEPS`, `TOOLKIT`, `CRYSIS_CRT`, `CRYSIS_DXREDIST` or an
argument. The client build links the toolkit's `runtime/win32/win.c`, the SDL3 window, input and sound layer, and
has no `headless_win.c`.
