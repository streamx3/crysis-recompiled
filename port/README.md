# Native Linux build of the Crysis 32-bit headless server (GOG build 6156)

This folder holds everything we wrote to turn the original 32-bit dedicated server of Crysis (2007) into a
native Linux x86-64 program by static recompilation: the build configuration, our changes to the
AntiStatic Recomp Toolkit as diffs, the host-side code (sockets, Windows functions, start-up glue), the tool
that applies the launcher's 27 byte patches, the build, run and check scripts, and three test suites.

It does not hold the game, any part of a game file, the C code generated from the game's modules, a built
program, or Wine's DLLs. You need your own copy of the game, and the build translates your copy on your
machine. The write-up with all numbers and the bugs found on the way is
[docs/experiments/2026-12-native-server.md](../docs/experiments/2026-12-native-server.md).

Licences: our own files here are under the repository's MIT licence ([LICENSE](../LICENSE)); the diffs in
`toolkit-patches/` are changes to the AntiStatic Recomp Toolkit, which is under the Unlicense, and they are
offered under the Unlicense as well.

## State (2026-12-21): round 4 of the server work

This folder holds the state of the fourth round of the server work (toolkit diffs up to 0025; the final binary
of that round had SHA-256 `6d94a518...ef3461`). Round 4 fixed the faults in the shutdown code that the
independent check of round 3 found, apart from the game's own spin lock and three Windows behaviours that could
not be verified here; its own independent check (port/verify/round4; the port/verify reports named in this file are kept in the
private repository, because they quote game logs) says **holds**: every fix it claims
was confirmed by a test that fails on the round-3 runtime, and no new fault that changes behaviour was found.
What stays open is listed under "Known faults and open points of this state" below.

- 17 modules (the headless launcher `CrysisHeadlessServer.exe`, 14 engine DLLs from `Bin32`, Wine's
  `msvcr80.dll` and `msvcp80.dll`) are translated to C (57,268 functions), compiled together with the
  toolkit's runtime and our host code (482 C files), and linked into one 64-bit Linux program,
  `bin/crysis-server`. The game's x86 code runs as compiled C; there is no emulator and no Wine.
- The server boots, binds UDP 127.0.0.1:64087, loads `multiplayer/ia/armada` (1.08 to 1.10 s with one server
  on the machine, measured in round 2; with 4 servers at a time and other jobs loading the machine 1.22 to
  4.75 s in round 3's last series, 1.79 to 13.61 s (median 3.06 s) in round 4's, and 1.62 to 5.29 s in round
  4's independent check), and stops on SIGINT or SIGTERM the way Windows stops a console program on Ctrl+C or
  close: the C runtime's console handler runs, then the default handler calls `ExitProcess`, the other threads
  stop, and every one of the 16 DLLs gets `DLL_PROCESS_DETACH`. Since diffs 0019 and 0020 `ExitProcess` waits
  until the other threads are stopped outside any host lock, and a thread that ends normally gets
  `DLL_THREAD_DETACH`; round 4 (diffs 0021 to 0025) fixed what the check of round 3 found in that code (section
  "Shutdown" below).
- Round 2 (the binary before the shutdown fixes; server report and final check): 30 of 30 and 40 of 40 map
  boots loaded the level with 0 crashes; a second boot with an existing profile reaches all 52 boot
  checkpoints of a Server.log written under Proton, in order.
- Round 3 (binary `30c77ddf...cf2bc`, with the first shutdown fixes, relinked on the same translation): 30 of
  30 map boots loaded the level; 120 boots by the engineer and 154 by the independent check all ended with host
  status 0; of the check's 110 stops during start-up or level load, 4 were ended by the 10 s watchdog and 17 by
  the abandoned-critical-section rule.
- Round 4 (this state; binary `6d94a518...ef3461`, runtime recompiled and relinked on the same translation):
  the engineer's 264 boots and the independent check's 172 boots all ended by themselves with host status 0,
  with 0 fatal or signal lines. Every stop made after the level was loaded detached all 16 DLLs (78 of 78 and
  51 of 51). Stops made during start-up or level load still end, in about 2 of 100, by the 10 s watchdog (the
  game's own spin lock: 2 of 186 and 2 of 121) and, in about 1 in 7 to 1 in 8, by the abandoned-critical-section
  rule (27 of 186 and 15 of 121).
- **No client has connected yet.** Gameplay, TCP paths (other than in the test suite), and anything beyond
  loading a map and idling are untested. The longest measured run of the round-3 and round-4 binaries is 45 s;
  the 10-minute run below was of the round-1 binary.

## Differences from the original game modules

The build translates the game's modules as shipped, with exactly these changes, and no others:

1. **The launcher's 27 byte patches** in 5 DLLs (CrySystem 8, CryNetwork 9, CryRenderNULL 5, CryAction 3,
   CryGame 2). `CrysisHeadlessServer.exe` (C1-Launcher Headless Server v7, shipped in the GOG `Bin32`)
   writes these into the DLLs in memory every time it starts the server on Windows. We apply the same bytes
   to copies of the files before translation, so the translated code is what runs on Windows. The list was
   recovered by reading and emulating the launcher's patch functions and was confirmed against the memory
   of two running servers under Proton, byte for byte. It is in
   [launcher/patches-6156-x86.tsv](launcher/patches-6156-x86.tsv): module, RVA, address, length, SHA-256
   of the bytes the site must hold, the new bytes, the launcher function that writes them, the builds it
   applies to, and a note. The original bytes are not published; `apply_patches.py` checks every site by
   its hash and refuses to write anything if one does not match.
2. **26 neutralised relocation entries** (CryNetwork 2, CryRenderNULL 18, CrySystem 6). These HIGHLOW
   base-relocation entries point into bytes the launcher patches (NOPs, or an exe address). The type of
   each is set to ABSOLUTE (a no-op) and the offset is kept. Code bytes are not touched. Without this, the
   translator would treat NOP bytes and exe addresses as addresses of the DLL.
3. **The rebased C runtime.** Wine's `msvcr80.dll` and `msvcp80.dll` are both linked at 0x10000000, as is
   the game's `IntelLaptopGaming.dll`. The build config places them at 0x11000000 and 0x11200000 (`base=`
   in `config/server17.py`). The translator and the loader apply the DLLs' own relocation tables for that.
   The files themselves are not changed.

**No game function is replaced, stubbed, skipped or hooked.** The build config has no HOOKS, no REWRITES,
no JUMP_TABLES and no NOT_ENTRIES (the generated `table.c` reports `hooked_count = 0`), and no host source
refers to a game code address. The 5 EXTRA_ENTRIES in the config are the 5 exe functions the launcher
patches jump to. They tell function discovery to treat those addresses as function starts, because the exe
has no relocations to show it. All other differences in behaviour are in the runtime, which plays the role
of Windows. Examples: the loader lock, `ExitProcess`, the CPU answer, the version resource. Each is a diff in
`toolkit-patches/` with a one-line reason, and the simplifications are marked `SIMPLIFIED` in the code.

| module | address | len | launcher writes | note |
|---|---|---|---|---|
| CryGame | 0x390247a0 | 10 | jump to exe 0x4043b0 | CryGame's warning helper goes to the launcher's logger |
| CryGame | 0x39033be0 | 10 | jump to exe 0x404410 | CryGame's always-log helper goes to the launcher's logger |
| CryAction | 0x3070605d | 7 | NOPs | one call in the player-statistics code; effect not determined |
| CryAction | 0x30503240 | 10 | jump to exe 0x4043b0 | warning helper, CryAction's copy |
| CryAction | 0x3050d9c0 | 10 | jump to exe 0x404410 | always-log helper, CryAction's copy |
| CryNetwork | 0x39543188 | 7 | changed immediate | a constructor sets one byte member to 1 instead of 0; meaning not determined |
| CryNetwork | 0x395606a5 | 4 | NOPs | a list search looks only at the first element |
| CryNetwork | 0x3953fb7c | 13 | NOPs | no GameSpy-login check before connecting |
| CryNetwork | 0x3954a34f, 0x3954a39e, 0x39549f68, 0x39530e7b | 12, 12, 12, 20 | NOPs / code | one reference-count fix in four parts (file-check messages) |
| CryNetwork | 0x3959be2e | 5 | NOPs | one call in a periodic network update; effect not determined |
| CryNetwork | 0x3950cba2 | 8 | jump to exe 0x4043b0 | warning helper, CryNetwork's copy |
| CrySystem | 0x36517d67, 0x36517d72 | 5, 12 | NOPs | CrySystem does not install its own crash filter |
| CrySystem | 0x36559df8 | 19 | NOPs | the same, second place |
| CrySystem | 0x3654b4a0 | 9 | NOPs | the "n-th enabled CPU" lookup returns 0 |
| CrySystem | 0x36559b77 | 35 | call exe 0x401040 | the exe fills the CPU-info object and logs the banner and folders |
| CrySystem | 0x36563290 | 21 | call exe 0x4078f0 | fatal errors go to the launcher |
| CrySystem | 0x36561b00 | 18 | call exe 0x4045d0 | the user folder comes from the launcher's logic |
| CrySystem | 0x36503980 | 10 | jump to exe 0x4043b0 | warning helper, CrySystem's copy |
| CryRenderNULL | 0x3801cee6 | 257 | NOPs | no debug-renderer window |
| CryRenderNULL | 0x3801cff9 | 14 | NOPs | no debug-renderer window clean-up |
| CryRenderNULL | 0x38001895, 0x380018a9 | 6, 6 | return | two forwarders to the debug renderer return at once |
| CryRenderNULL | 0x380a778c | 108 | data | debug-renderer vtable: every slot except slot 1 points to slot 0's empty function |

## What you need

### What you need to supply yourself

- the game: your own copy of Crysis, GOG build 6156;
- Wine's 32-bit `msvcr80.dll` and `msvcp80.dll`, taken from your own Wine or Proton installation;
- a checkout of the AntiStatic Recomp Toolkit that contains commit `d25ba47`.

None of these is in this repository. Details:

- **Your own copy of Crysis, GOG build 6156.** Check it with the repository's
  `config/modules.sha256` (see the main README). Copy it to `$CRYSIS_WORK/game`, as for the Proton baseline.
  The server only reads it.
- **Wine's 32-bit `msvcr80.dll` and `msvcp80.dll`**, which you take from your own Wine or Proton
  installation. Put them in one folder and point `CRYSIS_CRT` at it. The build used the ones from Proton
  Experimental `experimental-11.0-20261209`
  (`$CRYSIS_PROTON_BASE/proton/ProtonExperimental/files/lib/wine/i386-windows/`):
  - `msvcr80.dll`: 1,097,649 bytes, SHA-256 `8b75ad4c746de8d41bae4dc2ee52e44a341fd0f8905dbb1d5e3028f7c6b03adb`
  - `msvcp80.dll`: 1,788,214 bytes, SHA-256 `bfcf8826f3b00f67612b0e98c5fd1b9dbe069ac89eb9815549f45fe30f7405eb`

  Other Wine builds will have other hashes; `config/server17.py` then needs their hashes, and they are
  untested. Wine is LGPL-2.1-or-later. Microsoft's own DLLs are not used.
- **A checkout of the AntiStatic Recomp Toolkit** (https://github.com/AntAir267/AntiStatic-Recomp-Toolkit,
  Unlicense) that contains commit `d25ba47b3aed5440857643c29218168aae4fb567` (v0.2.65), in `TOOLKIT`. It
  is only read; the build works on an exported copy.
- **Linux x86-64** with gcc (the build used 13.3.0), zlib headers, python3 (3.12 was used) with capstone
  (translator), unicorn (the toolkit's self-test) and pefile (`tools/disasm.py` and the winapi harness
  config), git, tar, patch, coreutils `timeout`, iproute2 `ss`, and bubblewrap (`bwrap`) for the sandbox.
  No SDL, no Vulkan, no Wine. capstone, unicorn and pefile must be importable **inside the sandbox**: the
  sandbox replaces PYTHONPATH with `$SBX_PYTHONPATH` (default `$CRYSIS_WORK/pylib`) and hides /home, so a
  `pip install --user` is not seen there. Install them system-wide, or into `$CRYSIS_WORK/pylib`
  (`pip install --target "$CRYSIS_WORK/pylib" capstone unicorn pefile`), or set `SBX_PYTHONPATH` to a folder
  inside `$CRYSIS_WORK` that holds them. Check: `bash scripts/bakeoff/sbx.sh -- python3 -c 'import capstone,
  unicorn, pefile'`. For the exit tests only: the MinGW-w64 cross compiler `i686-w64-mingw32-gcc`
  (it builds their small 32-bit Windows guest; no game file is involved).
- **Memory and time:** the translation needs about 8.1 GB of memory and 8 to 10 minutes; the compile of
  482 files takes about 4 minutes with 6 jobs.

Environment, in addition to `scripts/env.example.sh` (put it in your `scripts/env.sh`):

    export CRYSIS_WORK=/path/to/crysis-work              # game copy in $CRYSIS_WORK/game
    export CRYSIS_BAKE=$CRYSIS_WORK/bakeoff              # optional (default); the sandbox may write only here
    export CRYSIS_SERVER=$CRYSIS_BAKE/server             # optional (default): the staged port folder
    export TOOLKIT=$CRYSIS_WORK/tools/AntiStatic-Recomp-Toolkit   # checkout containing d25ba47
    export CRYSIS_CRT=$CRYSIS_WORK/crt-wine              # folder with Wine's msvcr80.dll and msvcp80.dll

Keep the game copy, the toolkit checkout and the CRT folder inside `$CRYSIS_WORK`: the sandbox hides /home and
other drives. `$CRYSIS_SERVER` must lie inside `$CRYSIS_BAKE`, because `sbx.sh` lets only a folder there be
writable.

## From a clean machine to a running server

Everything that runs toolkit code, generated code, the server or a test program runs inside the sandbox
`scripts/bakeoff/sbx.sh` (bubblewrap: own network namespace with loopback only, read-only file system,
/home and other drives hidden, cleared environment, only one folder writable). The sandbox clears the
environment, so variables are passed in with `env`.

    . scripts/env.sh                                     # from the repository root
    REPO=$PWD; (cd "$CRYSIS_WORK/game" && sha256sum -c --quiet "$REPO/config/modules.sha256")   # same build?

    # 1. copy this folder (and sbx.sh) to the work folder; everything below runs there
    bash port/stage.sh                                   # -> $CRYSIS_SERVER
    cd "$CRYSIS_SERVER"
    SBX="bash $PWD/sbx.sh --rw $PWD --"

    # 2. toolkit/ = d25ba47 + the 33 diffs in toolkit-patches/series (git, tar and patch only)
    bash scripts/setup_toolkit.sh "$TOOLKIT"

    # 3. build/modules: 10 modules as shipped, 5 patched DLLs, Wine's 2 DLLs; all 17 checked by SHA-256
    $SBX env CRYSIS_WORK="$CRYSIS_WORK" bash scripts/prepare_modules.sh "$CRYSIS_WORK/game/Bin32" "$CRYSIS_CRT"

    # 4. translate (8.1 GB, 8-10 min), compile and link, toolkit self-test; or all three plus checks in one:
    $SBX env CRYSIS_WORK="$CRYSIS_WORK" TOOLKIT="$TOOLKIT" bash scripts/rebuild_all.sh

    # 5. the three test suites (net 16 tests, winapi 75 checks, exit 18 tests; EXIT_RUNS=N: N runs of T2)
    $SBX env CRYSIS_WORK="$CRYSIS_WORK" bash tests/run_suites.sh

    # 6. one boot with the map, 45 s, then SIGINT (run from the host: run_server.sh starts the sandbox)
    bash scripts/run_server.sh 45 map
    SEED=evidence/<stamp of that boot> bash scripts/run_server.sh 45 map    # a second boot (existing profile)
    bash scripts/batch.sh 30 40 mytag                    # 30 boots, 4 at a time; table in evidence/batch-mytag.txt
    bash scripts/batch_stops.sh stoptag 40 10            # 40 SIGINT + 10 SIGTERM at random times in 1..40 s;
                                                         # table in evidence/stops-stoptag.md (stops_table.py)

`rebuild_all.sh` does steps of its own in this order: compares `toolkit/` with a fresh export plus the
series (`verify_toolkit.sh`), checks the 17 module hashes (`check_modules.py`), removes `build/gen*`,
`build/obj` and `bin/crysis-server`, translates (`translate.sh`), compiles and links (`build.py`), and runs
the toolkit's self-test (`selftest.sh`; expected 70/70 + 419/419). After a change to the runtime or to
`src/` only, `python3 scripts/build.py` inside the sandbox recompiles what changed and relinks (no new
translation); `run_server.sh` does that itself unless `NOBUILD=1`.

`run_server.sh [SECONDS] [map|nomap] [runtime options]` writes `evidence/<stamp>-<mode>/`: `runtime.log`,
`console.log`, `Server.log` (from the user folder), the user folder, `ss.txt` (UDP sockets every 10 s),
`progress.txt` (the 52 checkpoints, `scripts/check_progress.py`), `cmd.txt`, `exit.txt`. Options:
`NOBUILD=1`, `TAG=x`, `BIN=path`, `SIG=TERM`, `SEED=<evidence folder>`, `SBX=none` (no sandbox; the UDP socket
is then on the host's loopback). Runtime options go after the mode, for example `--option cpu=p3` (the
toolkit's fixed Pentium III answer instead of the host CPU), `--log api,thread`, `--trace-calls FILE`.
The server arguments are LAN only, bound to 127.0.0.1:64087, no GameSpy reporting and no patch check
(`scripts/inner_run.sh`).

Expected result of a first boot: the engine's own line `*LOADING: Level multiplayer/ia/armada loading
time: ...` in `Server.log`, `checkpoints: 50 of 52 in order` (a first boot creates the profile, so the two
"Found 1 profiles" lines are missing), `exit code 0`, and in `runtime.log` the 16 `detached` lines after the
signal. A second boot gives 52 of 52.

## What works and what does not

Works, measured (numbers from the reports named in the write-up):

- boot, map load, idle, SIGINT/SIGTERM shutdown through the console-control path with DLL_PROCESS_DETACH
  for all 16 DLLs, exit status 0;
- the same Server.log as under Proton apart from OS and hardware lines (user folder in the XP layout,
  Windows XP SP3 version, memory figures, user and host name, uptime);
- the CPU line equals Wine's (runtime option `cpu = host`: the host's vendor, brand string and processor
  count, features MMX SSE SSE2);
- with the round-1 binary (server check), not repeated with the round-3 or round-4 binary: two servers at
  once on different ports; a 10-minute run with constant memory (0 kB/min growth). The longest measured run
  of the round-3 and round-4 binaries is 45 s.

Does not work yet, or untested:

- **No client has connected.** TCP and ConnectEx are covered only by the test suite (T10, T14 to T16).
- **Shutdown is through the console-control path only.** `IGameStartup::Run` never returns and the engine
  writes no shutdown lines; this is also what this launcher does on Windows on Ctrl+C or close, and what the
  engine's own `quit` does with the default `ExitOnQuit 1` (it calls `_exit`). There is no channel by which
  this headless launcher receives a `quit` command.
- The exit status 0 is the toolkit's convention for a regular `ExitProcess`; the program passes
  0xC000013A (STATUS_CONTROL_C_EXIT), as on Windows.

Open risks (from the reports):

1. The thread-name race is in the game itself (below). The loader lock restores Windows' timing; the
   residual risk is the one the original has on Windows.
2. `ExitProcess` can still wait for ever on something only a stopped thread would do (an engine spin lock,
   an event, an InitOnce); the 10 s watchdog then ends the process with two lines. Seen in stops made before
   the level was loaded: 4 of 110 (check of round 3), 2 of 186 (round 4) and 2 of 121 (check of round 4). See
   "Known faults and open points of this state" below.
3. `DLL_THREAD_DETACH` now reaches every DllMain, but no server thread ends during a map boot, so only the
   exit tests (T1, T14, T15) exercise it; a client session may be the first time the game's DllMains see it.
4. The engine now takes its SSE2 code paths, as on Windows; deeper gameplay on them is untested. SSE3 is
   not advertised because the translator does not translate all of it.
5. The processor count is the host's; the engine started no extra threads in a map boot, but this is
   untested under play.
6. The game-folder listing cache assumes the game folder does not change while the server runs.

## Shutdown: the thread stop in ExitProcess and DLL_THREAD_DETACH (diffs 0019, 0020; round 4: 0021 to 0025)

Diff 0015 only signalled the other threads and went on at once, so a thread could be stopped inside a host
lock (the runtime's heap or handle lock, `malloc`, `stdio`) and the detach calls then waited for that lock
until the 10 s watchdog. New tests (`tests/exit`) against that runtime showed it: of 60 runs of ExitProcess
under load, 8 ended by the watchdog and 1 never ended; of 12 SIGINT runs, 3 by the watchdog and 1 SIGSEGV.
Diff 0019, with matching changes in `src/net`, `src/winapi` and `src/port`: ExitProcess takes the loader lock
first, as Windows does; every thread counts itself into and out of the runtime and is parked only in
translated code or at a marked wait that holds no lock; the exiting thread waits until every other thread is
parked (at most 2 s, then one log line); stopped threads then look terminated (handles signalled with the
exit code, mutexes abandoned, pending overlapped requests cancelled). A critical section owned by a stopped
thread stays owned; if the exiting thread needs it, the process ends at once with the ExitProcess code and one
log line (Vista's rule; XP and Wine let the exiting thread in instead). The 10 s watchdog stays as the last
backstop. Diff 0020: a thread that ends normally gets, under the loader lock and per DLL last started first,
its TLS callbacks and then `DllMain(DLL_THREAD_DETACH)`; DLL_THREAD_ATTACH follows the start order (diff
0020 first said "in Windows' order"; that claim is withdrawn: Windows documents no order, see below);
DisableThreadLibraryCalls fails for a DLL with static TLS. Server report: self-test 70/70 + 419/419, net 16/16,
winapi 75/75, exit 6/6; 120 boots of the new binary (relinked on the same translation, 48 of 482 objects
recompiled) all ended by themselves with host status 0, 0 watchdog lines, 0 unconfirmed stops in those 120
boots; 4 of 16 stops at 1.12 to 1.52 s ended by the abandoned-section rule in msvcr80's own detach. (That the
watchdog never fires and that these endings stay before 1.6 s was true of those boots only: see the check.)

The independent check of round 3 (port/verify/exit) said **holds with reservations**. Confirmed: toolkit tree
and binary reproduce bit for bit; 5,314 judged runs of the six exit tests with 0 bad; the lock check found 0
threads holding a host lock in 450 stops; 154 boots ended by themselves with host status 0, and all 44 stopped
after the level was loaded detached 16 of 16 DLLs in 8 to 60 ms. **Did not hold:** (1) the watchdog does fire
in the server: of 110 boots stopped before the level was loaded, 4 ended by the 10 s watchdog (the exiting
thread spins on the engine's own spin lock in CrySystem, held by the stopped main thread; no runtime lock
involved), and 17 by the abandoned-section rule, the latest at 5.54 s, not only before 1.6 s as the server
report said; (2) `src/net/net_iocp.c` woke one completion-port waiter with `pthread_cond_signal`, and a stopped
thread still counted as waiting could take the exiting thread's wake-up: 100 of 100 runs of a test for it
waited the full 3,000 ms time-out, 12 of 12 without a time-out ended by the watchdog; (3) the runtime's
fatal-error report ran without counting into the runtime while it held the log lock, and the watchdog took
that lock too: 29 of 1,080 runs of a fatal error at the moment of ExitProcess never ended. Smaller points: the
watchdog's sleep could be cut short by a signal, a SIGINT in the first ~10 ms ended the process by the host's
default action, ExitThread on the main thread ended the process at once without any DLL call, and one log line
of the exception-resume path ran outside the runtime count.

**Round 4 (this state).** Diffs 0021 to 0025 and two changes in `src/` fix these:
- `src/net/net_iocp.c`: a completion-port post wakes every waiter (`pthread_cond_broadcast`); a stopped waiter
  parks, a live one re-checks the queue.
- 0021: the fatal-error report and the crash handler count themselves into the runtime with their first
  statement, so a process stop can no longer park a thread there holding the log lock, stdio or `malloc`.
- 0022: the watchdog takes no lock (two lines formatted on its stack, `write()`, `_exit`), blocks all signals
  on its thread and sleeps its full 10 s. Consequence (a simplification): a watchdog ending runs none of the
  runtime's exit work, so the user folder's `registry.txt` is not saved then.
- 0023: `icall`'s memory query and `eh_resume`'s log line count themselves into the runtime.
- 0024: ExitThread on the first thread ends that thread only (DLL_THREAD_DETACH, handle signalled), and the
  process lives on while other threads run; the last thread's end ends the process as ExitProcess(its code).
  That the process ends is DOCUMENTED (ExitThread, quoted from memory); that it goes through ExitProcess is
  REMEMBERED from the ReactOS and Wine sources, not verified.
- `src/port/port_server.c` and 0025: the SIGINT/SIGTERM handlers are installed by a constructor before
  `main()`; a signal during start-up waits and becomes the console control event; start-up holds the loader
  lock until the start-up DLLs are started, so a thread made meanwhile begins after DLL initialisation
  (DOCUMENTED for CreateThread, quoted from memory).

The exit suite grew to 18 tests (the check's T8b, T9, T9i, T10 to T13, and T8e, T14, T15, T16), each run
against the unchanged round-3 runtime first to show it sees its fault. Server report, round 4: self-test
70/70 + 419/419; net 16/16, winapi 75/75, exit 18/18; 11,500 judged exit-test runs (4 at a time, on one CPU,
and with the lock-check binary), 0 bad, 0 hangs; 264 boots of the final binary, all ended by themselves with
host status 0, 0 fatal or signal lines.

The independent check of round 4 (port/verify/round4) says **holds**: each fix confirmed by a test that fails
on the round-3 runtime (its own runs, 624 of them on that runtime); 10,525 judged exit-test runs on the round-4
runtime with 0 bad, including four tests of its own (T17 to T20); both patch checks IDENTICAL; the 50
hand-written sources recompiled and relinked with the generated-code objects give the final binary bit for bit;
172 server boots all ended by themselves; 51 of 51 stops after the level was loaded detached 16 of 16 DLLs; the
thread-name map was broken in 0 of 80 probe boots (8 of 8 in the forced control). It found no new fault that
changes behaviour, and three nits (a stale comment in `DuplicateHandle`; if the program never reached
`port_runtime_ready`, SIGINT and SIGTERM would go into a pipe nobody reads, so only SIGKILL would stop it, not
seen; the signal pipe is blocking and read once, so after about 65,000 further signals a handler would block).

## Known faults and open points of this state

Sources: the engineer's round-4 report and the independent check of round 4 (port/verify/round4), MEASURED
there unless said otherwise. Nothing was run on Windows or under Wine.

1. **The engine's own spin lock at exit.** A stop during start-up or level load can leave the exiting thread
   spinning on a CrySystem spin lock held by the stopped main thread; the 10 s watchdog then ends the process
   with some DLLs not detached (2 of 16 and 0 of 9 in round 4's two cases, 0 of 9 in the check's two). Rate in
   stops before the level was loaded: 2 of 186 (round 4), 2 of 121 (check of round 4), 4 of 110 (check of round
   3). None in stops after the level was loaded. It is the game's lock; on Windows that exit would spin for
   ever (not verified on Windows). Game code is not changed, so this stays. No stack of
   a hung exit was taken in round 4; that it is this lock rests on the round-3 check's three gdb stacks and
   the same place in the detach order.
2. **Abandoned-critical-section endings** in msvcr80's own detach: 27 of 186 stops before the level was loaded
   (round 4, up to 5.49 s) and 15 of 121 in the check of round 4 (one as late as 16.99 s, under a machine load
   of 44, while the level was still loading). msvcr80 is then not detached. The exit code there is the
   ExitProcess code; Windows since Vista may give 0xC000004B (REMEMBERED, not verified).
3. **A watchdog ending skips the runtime's exit work** (diff 0022): `registry.txt` in the user folder is not
   saved, exit functions are not called. The host status is 0 as for a normal quit, so the caller cannot tell a
   watchdog ending apart (except by the log's watchdog line).
4. **When the last two threads end at the same moment** (diff 0024), each sees the other alive and the process
   ends with no DLL_PROCESS_DETACH: 563 of 1,000 runs of the check's T19. REMEMBERED to be what Windows' kernel
   does too, but common here, not rare. The server never ends a thread before the exit.
5. **Behaviour changes for any program built with this toolkit copy:** since 0025 a start-up DllMain that makes
   a thread and waits for it deadlocks (as on Windows, per the CreateThread documentation as remembered); since
   0024 ExitThread on the first thread no longer ends the process; since the completion-port change every post
   wakes every waiter of that port.
6. **Signals:** a SIGINT or SIGTERM before the program's first instruction (exec and dynamic loader; below 10 ms
   for this binary on the test machine) still has the host's default action. The port's signal thread handles
   one signal only: enough for the server, whose handlers never handle an event.
7. **Not implemented:** cancelling a thread's pending overlapped I/O when it ends by itself (ExitThread
   documentation, quoted from memory); pending requests are cancelled only for threads stopped by ExitProcess.
   No server thread ends before the exit. The program's entry point returning still ends the process at once
   (toolkit behaviour).
8. **The lock check's "0 threads holding a lock"** means no thread is *parked* holding a host lock. A waiter in
   the act of waking holds its wait's own mutex for a few instructions; seen once in 450 stops in round 4, and
   the test-only checker now looks again for up to 10 ms at such a lock.
9. **Not verified on Windows:** the exit code under the abandoned-section rule, the DLL_THREAD_ATTACH order
   (here the order the DLLs were started in; the claim "Windows' order" is withdrawn), and whether FLS
   callbacks of the exiting thread run at ExitProcess (here only at a thread's own end).
10. **Round 3's limits stand:** a thread inside a long host call (a name lookup) is not confirmed stopped within
    2 s; `timeSetEvent` threads are not covered by the stop.
11. **See also the client's O1** ([CLIENT.md](CLIENT.md)): its translator fix 0091 corrects an x87 model that this build's toolkit has too; not examined for this build.

## How it was verified

- **Independent rebuild** (port/verify/server): a separate checker applied the diffs of that time to a fresh
  export of d25ba47 (no difference to the engineer's tree), regenerated the 17 modules with the launcher
  tool (identical SHA-256), translated (57,268 functions) and built: the generated C, all 482 objects and
  the binary were byte-identical to the engineer's. It compared every byte of every module with the
  originals (only the 27 patch rows and the 26 relocation words differ), compared the launcher's run-time
  patching in memory with the static patches (0 bytes differ), checked that the program is native (no Wine,
  no emulator, all guest memory read-write and never executed), and set breakpoints in 5 generated functions
  that were hit during a map boot. This rebuild was of the first round (diffs up to 0010). The round-3 and
  round-4 binaries were each reproduced bit for bit by that round's independent check: it recompiled the 50
  hand-written sources and relinked them with the round-2 objects of the generated code. The round-2
  translation itself was not re-translated by a second person (only round 1's was); no translator file changed
  after it.
- **Boots of the round-4 binary (this state):** 264 by the engineer (30 full 45 s boots, all loaded, 16 of 16
  DLLs detached in each; 234 stopped at other times, mostly random, 186 of them before the level was loaded: 2 watchdog and
  27 abandoned-section endings) and 172 by the check of round 4 (20 full boots, all loaded and clean; 51 stops
  after the load (the 20 full boots included), all 16 of 16 detached; 121 before it: 2 watchdog and 15 abandoned-section endings). All ended
  by themselves with host status 0, 0 fatal or signal lines, 0 unconfirmed stops.
- **Boots of the round-3 binary:** 120 by the engineer (30 of 45 s, all loaded, 16 of 16 DLLs
  detached in each; 90 stopped at random times; all ended with host status 0, 4 by the abandoned-section
  rule) and 154 by the exit check (44 stopped after the level was loaded, all clean; 110 before it, with 4
  watchdog and 17 abandoned-section endings; host status 0 in all). **Round 2:** 30 by the engineer (30/30
  loaded, 0 crashes, 30/30 detached 16 DLLs) and 52 by the final checker (40 first boots, 5 second boots
  52/52, 2 SIGTERM, 1 traced, 4 extra; 0 crashes). Before round 2, 100 boots with the crash mitigation gave 0
  crashes and 100 loaded levels. The
  first checker's 61 server processes found the map load too slow under load (8 of 35 boots of 60 s still
  loading), which led to the listing cache below.
- **Test suites:** round 4: net 16/16, winapi 75/75, exit 18/18 (routine plan, 684 runs), toolkit self-test
  70/70 + 419/419 (server report); the check of round 4 judged 10,525 exit-test runs (0 bad) and ran the
  self-test (70/70 + 419/419), not the net and winapi suites. Round 3: net 16/16, winapi 75/75, exit 6/6. This
  folder's own scripts were run once as described above (stage.sh, setup_toolkit.sh, prepare_modules.sh,
  then `tests/run_suites.sh` with `EXIT_RUNS=100` inside the sandbox) on 2026-12-21: net 16/16, winapi 75/75, exit 18/18 (484 runs, 0 bad).
- **The intermittent crash** (1 in 17 early map boots; 3 in 160 in the investigation): CrySystem's
  `SetThreadName` (0x365645b0) inserts the thread's id and name into an STLport map with no lock on any
  path. CryNetwork starts its NetAddressResolver and NetworkWatchdog threads back to back, and each names
  itself as the first instruction of its `Run`. When the two inserts overlap, the red-black tree breaks; in
  one kind of breakage its "rightmost" pointer is NULL, and the next insert ("Network", 1 to 3 s later) reads
  through it and faults at address 0x10. A Python model of the machine code that interleaves the two inserts
  one memory access at a time gives exactly the two crash signatures seen, and a probe that makes the two
  inserts start together broke the map in 20 of 20 boots.

  The defect is the game's, but our runtime made it far more likely. Windows runs every DllMain call
  under the loader lock, so the DLL_THREAD_ATTACH calls of two new threads run one after the other, and the
  two namings come at least one attach phase apart (tens of microseconds). The toolkit's runtime had no
  loader lock: the two namings came a median 7.8 microseconds apart, and less than 1 microsecond apart in
  20 of 120 boots. Diff 0012 adds one recursive process-wide lock around every DllMain and TLS-callback call
  the loader makes, as Windows does. With it the map was broken in 0 of 80 boots on all CPUs, against 28 of
  120 without it (Fisher one-sided p = 1.5e-7). No game code was changed and no lock was added around the
  game's function.

The full account, with every number and the report each comes from, is in the write-up.

## Layout

    README.md                 this file
    stage.sh                  copies this folder and scripts/bakeoff/sbx.sh to $CRYSIS_SERVER
    config/server17.py        AntiStatic build config: 17 modules, SHA-256, bases, discovery hints
    config/boot-checkpoints.txt  52 lines of a Server.log under Proton, matched by prefix by check_progress.py
    launcher/apply_patches.py the static patch tool (hash check per site, relocation neutralisation)
    launcher/patches-6156-x86.tsv  the 27 launcher patches, public form (no original bytes)
    toolkit-patches/          33 diffs against d25ba47, 'series' (order), apply_series.sh, pristine.sha256
    src/net/                  sockets: wsock32/ws2_32/mswsock/iphlpapi and completion ports on Linux sockets
    src/winapi/               Windows functions the server path needs that the toolkit runtime lacks
    src/port/                 port.h (the port's settings) and port_server.c (start-up glue, signals)
    scripts/                  setup_toolkit.sh, verify_toolkit.sh, prepare_modules.sh, check_modules.py,
                              translate.sh, build.py, selftest.sh, rebuild_all.sh, run_server.sh, inner_run.sh,
                              batch.sh, batch_stops.sh (boots stopped at random times), stops_table.py
                              (their table), summarize.sh, check_progress.py, logdiff.py, common.sh
    tests/run_suites.sh       builds and runs the three suites against this folder's toolkit/ and src/
    tests/net/                network harness (T1..T16) and its build/run scripts
    tests/winapi/             Windows-function harness (75 checks) and its build/run scripts
    tests/exit/               exit tests (18 tests, T1..T16: ExitProcess under load, abandoned locks,
                              DLL_THREAD_DETACH, console control events, completion-port waiters, fatal errors
                              at ExitProcess, ExitThread on the main thread, the watchdog): a 32-bit guest of our
                              own (src/guest; T8b, T9..T13 written by the independent checker), build.sh, run.sh,
                              run.py (driver and pass rules), expected_t1/t14/t15.txt, and the test-only lock
                              check (src/lockcheck, run_lockcheck.sh, link_server_lockcheck.sh)
    tools/disasm.py           capstone disassembly from an address of a PE file you own (host tool)

The scripts find the port folder from their own location; every other path comes from `CRYSIS_WORK`,
`SERVER_GAME` (another game folder), `TOOLKIT`, `CRYSIS_CRT`, `CRYSIS_SERVER` or an argument.
`port/src/winapi/headless_win.c` and the test harness's `headless_win.c` stand in for the toolkit's
`runtime/win32/win.c` (the only runtime file that needs SDL3), so the build needs no SDL.
