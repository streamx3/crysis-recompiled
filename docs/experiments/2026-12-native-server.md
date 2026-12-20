# Experiment 2026-12: native Linux build of the 32-bit headless server

On 2026-12-20 the original 32-bit dedicated server of Crysis (GOG build 6156) was built as a native Linux
x86-64 program by static recompilation with the AntiStatic Recomp Toolkit, plus our diffs to it and our own
host code. It boots, loads a multiplayer map and shuts down the way Windows shuts down a console program.
Seven independent checks were made by separate agents that only read the engineer's folder: the translator
diffs, the socket and Windows-function layers, the first server build (round 1), the intermittent crash, the
round-2 build, the round-3 shutdown change, and round 4's fixes of what that check found. What is published
(`port/`) is the state of round 4 (section 4.10), whose independent check says it holds.

Every number below comes from one of these reports, named per table or paragraph:

- **server report**: the engineer's report of rounds 2, 3 and 4 (round 4 is the published state);
- **server check**: the independent check of the round-1 build (port/verify/server);
- **crash report**: the root-cause investigation of the intermittent crash (port/verify/crash);
- **final check**: the independent check of the round-2 build (port/verify/final);
- **translator check** and **runtime check**: the independent checks of the translator diffs and of the
  socket, Windows-function and launcher work (port/verify/translator, port/verify/runtime);
- **exit check**: the independent check of the round-3 build and its shutdown change (port/verify/exit);
- **round-4 check**: the independent check of round 4 (port/verify/round4).

The reports themselves stay private, because they quote paths of the machine and long log excerpts. The
host-side code, the diffs, the patch list in public form, the scripts and the test suites are in
[port/](../../port/README.md), with the steps to reproduce the build from your own copy of the game.
Generated C, built programs, logs and game files are not published.

## Summary

- **It runs.** 17 modules are translated (57,268 functions), compiled with the toolkit runtime and our host
  code (482 C files) and linked into one program. In the server report's last series (round 4, the published
  state), 30 of 30 map boots loaded `multiplayer/ia/armada` (1.79 to 13.61 s, median 3.06 s, 4 servers at a
  time on a machine loaded by other jobs), with 0 crashes, host status 0 and all 16 DLLs detached at SIGINT.
  All 264 boots of the round-4 binary in the server report and all 172 in the round-4 check ended by
  themselves with host status 0 and 0 fatal or signal lines; every stop after the level was loaded detached
  all 16 DLLs, while stops during start-up or level load still ended by the 10 s watchdog in 2 of 186 and 2 of
  121, and by the abandoned-section rule in 27 of 186 and 15 of 121. Round 3: 30 of 30 (1.22 to 4.75 s, median
  2.30 s), and the exit check's 154 boots all with host status 0. Round 2 (before the shutdown change): 30 of 30
  boots (1.01 to 3.02 s, median 1.40 s), and the final check's 40 first boots (1.02 to 1.98 s, median 1.30 s),
  5 second boots that reached 52 of 52 boot checkpoints, and SIGTERM runs: 52 boots, 0 crashes.
- **No game code is changed** beyond the launcher's 27 documented byte patches, 26 neutralised relocation
  words inside those patches, and the rebasing of Wine's C runtime in memory. The server check and the final
  check each compared every byte of every module with the originals and found 0 unexplained bytes.
- **The failures seen in boots came from the runtime and from our layers** (translator faults were found
  and fixed before the first boot), with one exception that is the game's own: a thread-naming race in CrySystem, which our runtime made far
  more likely because it had no loader lock. The fix is a loader lock in the runtime, as Windows has.
- **Shutdown fixes (rounds 3 and 4, sections 4.9 and 4.10):** `ExitProcess` stops the other threads only
  outside host locks and waits for each, and DLL_THREAD_DETACH reaches DllMain. The exit check confirmed the
  design of round 3 but refuted two statements of its report (the 10 s watchdog does fire in 4 of 110 stops
  during start-up) and found faults in it; round 4 fixed those, and the round-4 check says the fixes hold.
  What stays open: the game's own spin lock (the watchdog, about 2 in 100 stops before the level is loaded),
  the abandoned-section endings, and three Windows behaviours that could not be verified here.
- **Not done:** no client has connected; shutdown works only through the console-control path, as with
  this launcher on Windows.

## 1. Goal

Run the game's own 32-bit dedicated server natively on Linux, built from the shipped binaries, with no
emulator and no Wine at run time, and with no game function replaced. The headless server was chosen as the
first target because it loads no renderer, sound or input module (see the runtime bake-off,
[2026-12-runtime-bakeoff.md](2026-12-runtime-bakeoff.md), for how that choice was made).

## 2. Method

- **Toolkit:** AntiStatic Recomp Toolkit at commit `d25ba47b3aed5440857643c29218168aae4fb567` (v0.2.65,
  Unlicense). The checkout was never changed; the build used an export plus 33 diffs in a fixed order
  (`port/toolkit-patches/series`): 10 translator diffs, 2 runtime diffs from the Windows-function work, and
  21 diffs from the server work. Each diff starts with a one-line reason.
- **Input modules:** the launcher `CrysisHeadlessServer.exe`, 14 engine DLLs, Wine's `msvcr80.dll` and
  `msvcp80.dll` (the game's import of Microsoft's C runtime is served by Wine's build, translated like the
  game). 5 of the DLLs are written by `port/launcher/apply_patches.py`, which applies the bytes the
  launcher writes into them in memory on Windows (the port README lists all 27). The build
  config `port/config/server17.py` names the 17 files with their SHA-256.
- **Host code:** `port/src/net` (Winsock 1 and 2, mswsock, iphlpapi, completion ports, on Linux sockets),
  `port/src/winapi` (the Windows functions the server path needs that the runtime lacks), `port/src/port`
  (settings and start-up glue: signal handling and registration of the host DLLs). Two test suites drive
  these from host C on a live guest CPU (`port/tests`).
- **Rules:** game code is never stubbed, skipped, hooked or patched; differences in behaviour belong in the
  runtime, which plays Windows, and simplifications are marked `SIMPLIFIED` in the code. Everything that ran
  toolkit Python, generated code, the server or a test program ran inside a bubblewrap sandbox with its own
  network namespace (loopback only), a read-only file system and one writable folder. The server binds
  127.0.0.1 only. Comparisons with Proton use Server.logs and relay traces from earlier runs under Proton.
- **Checking:** a boot is judged by 52 checkpoint lines taken from a Server.log of the same build under
  Proton (`port/config/boot-checkpoints.txt`), matched by their stable prefix and counted in order
  (`port/scripts/check_progress.py`), plus the engine's own `*LOADING: Level ... loading time` line, the
  exit status, crash or "not implemented" lines in the runtime log, the UDP socket seen by `ss` every 10 s,
  and the `detached` lines at shutdown.

## 3. Numbers

### Build (server report; translation times also from the server check)

| item | value |
|---|---|
| modules | 17: exe, 14 engine DLLs, Wine's msvcr80 and msvcp80 |
| functions translated | 57,268 |
| translator warnings | 5, the same in every translation; one is an untranslated SSE3 `addsubpd` in msvcp80 (a stop if it is ever reached) |
| generated files | 441 |
| translation, clean rebuild | 8:16 wall, 8.1 GB; the server check's translation: 7:38 wall, 8.14 GB peak |
| C files compiled and linked | 482 (generated C, toolkit runtime, our host code) |
| binaries | round 2: SHA-256 `e73deabf4b7e437cb0f3dd3399fa26d0dbd31d94a8c3acc723d76b5f85ca6e40` (its size is not recorded in the reports). Round 3 (runtime recompiled, 48 of 482 objects, relinked on the round-2 translation): `30c77ddf0fc0131ad6a345326642ce0b3da6b5b06dcfa4fecb52312fcd0cf2bc`, reproduced bit for bit by the exit check. Final binary of the published state, round 4 (likewise 48 of 482 objects recompiled, relinked on the round-2 translation): `6d94a5187206ad3cda2cbbdb4de5e96f34867c571898f3c4a125a7b294ef3461`, reproduced bit for bit by the round-4 check |
| imported functions without an implementation | 64, linked as stubs that stop with the function's name if called; none was called in a traced map boot of 11.28 M API calls (server check) |
| toolkit self-test | 70/70 + 419/419 |
| test suites | net 16/16 (T1..T16), winapi 75/75; round 3: also exit 6/6 (`port/tests/exit`); round 4: exit 18/18 |
| toolkit tree check | pristine + 26 diffs = the build's toolkit tree: IDENTICAL (server report and final check); round 3: pristine + 28 diffs, IDENTICAL (server report and exit check); round 4: pristine + 33 diffs, IDENTICAL (server report and round-4 check) |

### Boots

| series | report | boots | loaded the level | crashes | load time (s) | notes |
|---|---|---|---|---|---|---|
| round 1, after the first fixes | server check | 61 server processes (55 map boots) | 44 | 0 | 6.33 alone; 33.9-73.47 under load | 8 of 35 boots of 60 s still loading when stopped; every boot given 90 s or more loaded |
| crash mitigation | server report | 100 | 100 | 0 | 1.30-4.02, median 2.16 (4 at a time) | binary with the loader lock, seeded user folder |
| round 2, first boots | server report | 30 | 30 | 0 | 1.01-3.02, median 1.40 | 50 of 52 checkpoints each, 16 DLLs detached each |
| round 2, second boot | server report | 1 | 1 | 0 | 1.14 | 52 of 52 checkpoints |
| round 2, first boots | final check | 40 | 40 | 0 | 1.02-1.98, median 1.30 | 50 of 52, 16 detached each |
| round 2, second boots, signals, extras | final check | 12 | 12 | 0 | 1.23-1.84 for 8 of them | 5 second boots 52 of 52; 2 SIGTERM boots; 1 SIGINT boot with API logging; 4 extra boots (cpu=p3 and host, traced) |
| round 3, full 45 s | server report | 30 | 30 | 0 | 1.22-4.75, median 2.30 | 50 of 52 each; 16 of 16 detached each; exit 7 to 38 ms |
| round 3, 50 stopped at random 1-40 s, 40 in start-up | server report | 90 | - | 0 | - | all 90 ended with host status 0, 0 watchdog lines; every started DLL detached except in 4 abandoned-section endings (stops at 1.12-1.52 s) |
| round 3, stopped at 0.21-45 s | exit check | 154 | 44 were stopped after the load | 0 | 1.4-5.8 (engine's own figure) | host status 0 in all; after the load: 44 of 44 detached 16 of 16 in 8-60 ms; before it (110): 4 watchdog, 17 abandoned-section endings |
| round 4 (published), full 45 s | server report | 30 | 30 | 0 | 1.79-13.61, median 3.06 (machine loaded by other jobs) | 50 of 52 each; 16 of 16 detached each; exit 11 to 69 ms; 0 watchdog, 0 abandoned-section endings |
| round 4, stopped at 0.02-40 s (random series and extras) | server report | 234 | 48 were stopped after the load | 0 | - | host status 0 in all; after the load: all 16 of 16 detached; before it (186): 2 watchdog, 27 abandoned-section endings |
| round 4, full 45 s and stopped at 0.02-40 s | round-4 check | 172 | 20 of 20 full boots; 51 stopped after the load (the 20 full boots included) | 0 | 1.62-5.29, median 2.75 (full boots) | host status 0 in all; after the load: 51 of 51 detached 16 of 16; before it (121): 2 watchdog, 15 abandoned-section endings |

A first boot misses exactly two checkpoints, `[PlayerProfiles] Found 1 profiles.` and `Profile 0 :
'default'`, because it creates the profile. With a single server on the machine the map loaded in 1.08 to
1.10 s after the listing-cache fix (server report).

Other measurements of the round-1 build (server check): two servers at once in one network namespace on two
ports both loaded and exited 0; in a 10-minute run the resident memory stayed at 244,152 kB from 60 s to
600 s (0 kB/min), idle CPU after the load was 3.1 % of one core, with 7 threads (Main, Streaming,
NetAddressResolver, NetworkWatchdog, Network, the socket reactor and the signal thread).

Comparison with Wine (server check, final check): the native Server.log equals the Proton one except for OS
and hardware lines: user folder in the XP layout, the Windows version, the Windows folder's case, uptime,
memory figures, user name and host name. The socket calls match call for call (setsockopt 5, WSAStartup 2,
socket 1, bind 1, ioctlsocket 1, gethostname 1). Of the 131 non-CRT Windows functions Wine's relay trace
shows from game modules, 128 are also called natively. After the CPU change (section 4.8) the CPU line is
identical to Wine's.

Shutdown (server report, final check): SIGINT becomes CTRL_C_EVENT and SIGTERM CTRL_CLOSE_EVENT on a new
guest thread; msvcr80's handler returns 0; the default handler calls `ExitProcess(0xC000013A)`; 5 other
threads are stopped; the 16 DLLs get DLL_PROCESS_DETACH in the reverse of their start order. This took 16 ms
in the server report and 7 to 10 ms in the final check (round 2). Round 3: 7 to 38 ms in the last series of the
server report; 8 to 60 ms in the exit check for the 44 stops after the level was loaded. Round 4: 11 to 69 ms in
the last series (machine loaded; side by side under the same load round 3's binary took 13 to 17 ms and round
4's 13 to 18 ms), 8 to 55 ms in the round-4 check's full boots.

## 4. Bugs found on the way, and their root causes

Round-1 bugs are described in the server report as diffs 0005-0010 and net-0001, with their root causes in
the engineer's work log; the later ones are in the report's tables.

### 4.1 fxam on an empty x87 stack (diff 0006, self-test case 0010)

The first boot stopped in a network thread whose return address had been overwritten with 0. A hardware
watchpoint showed the main thread writing it, inside Wine msvcr80's `_CIpow`. Wine's x87 helpers spill the
register stack with a loop of `fxam` until ST(0) reports "empty". The runtime's `fxam` examined the value in
its register record and never reported empty, because it had no tag model, so the loop ran on and wrote
through the main thread's stack into another thread's stack. The fix: `fxam` reports empty when the stack
top is 0, which is how compiled code uses the x87 registers. A self-test case fails without the fix and
passes with it. This is marked SIMPLIFIED: it is not a full tag model.

### 4.2 HeapValidate (diff 0009)

The runtime logged "not an allocated block" for frees throughout a map boot. Wine's msvcr80 `free()` asks
`HeapValidate(main heap, p)` to tell its small-block heap's blocks from main-heap blocks. The runtime's
`HeapValidate` always returned TRUE, so every small block was freed to the wrong heap, refused, and leaked.
The fix checks that the block starts an allocated block of that heap (NULL walks every segment). After it,
no mismatched frees.

### 4.3 The socket option number (net-0001)

The first map boot hung after the network lines with no UDP socket. CryNetwork imports wsock32 but passes
socket option numbers from `winsock2.h`: after binding it called `setsockopt(IPPROTO_IP, 14)`, which is
IP_DONTFRAGMENT in Winsock 2 numbering and nothing in Winsock 1. The layer mapped wsock32 options by the
Winsock 1 table only, failed the call, and the engine closed its socket. Windows' and Wine's wsock32
translate only Winsock 1 numbers and pass the rest on to ws2_32, so the fix lets unknown Winsock 1 numbers
fall through to the Winsock 2 table. Option 0x16 (IP_RECEIVE_BROADCAST) stays unsupported; the engine carries
on after that failure, and the rest of its socket set-up matches Wine call for call (server check).

### 4.4 Version information (diff 0007, diff 0016)

Server.log showed `Build(0)` and `FileVersion 0.0.0.0`: the runtime's `GetFileVersionInfo` knew only the
main program's file name, and CrySystem reads the exe's version block. Diff 0007 reads the version resource
of any translated module by file name. Later, the line `Windows build:` was missing: the launcher reads it
from kernel32's version resource (`FindResourceA(kernel32, 1, RT_VERSION)`), and the runtime's kernel32
stand-in had none. Diff 0016 gives the stand-in XP SP3's version 5.1.2600.5512, which is what the runtime's
`GetVersionEx` already claims, so the line now reads `Windows build: 5.1.2600 (real)`.

### 4.5 Folder handles (diff 0008)

The user folder in Server.log ended in `my games/crysis` with a forward slash where Wine prints a clean
Windows path. The launcher resolves its folders with `CreateFileA(folder, FILE_READ_ATTRIBUTES,
OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS)` and `GetFinalPathNameByHandleA`. The runtime refused every
folder in `CreateFile` without a log line, so the launcher kept its raw string. As on Windows, a folder now
opens when FILE_FLAG_BACKUP_SEMANTICS is given; without the flag the old error remains, now logged.

### 4.6 The case-insensitive path lookup on exFAT (diff 0011)

The server check measured 6.33 s for the map load on a quiet machine and 33.9 to 73.47 s with several
servers running; 8 of 35 boots of 60 s were still loading when stopped, though none was hung. An `strace -c`
of one boot showed 10,772 `getdents64` calls taking 13.4 s and 9,097 `read` calls taking 14.3 s. The cause:
the runtime resolves Windows paths case-insensitively, and for every path component whose exact-case `stat`
fails it listed the whole folder with `opendir`/`readdir`. The engine probes thousands of loose files that do
not exist, so each probe re-read a large folder, on an exFAT drive. Diff
0011 reads each game-folder listing once and keeps it: the runtime never writes to the game folder (writes go
to the user folder), and lookups in the user folder are unchanged. After the fix: 1.08 to 1.10 s alone and a
median of 2.16 s with 4 servers at once (server report). The cache assumes the game folder does not change
while the server runs.

### 4.7 The thread-name race, and why the loader lock belongs in the runtime (diff 0012)

The server report's round 1 had 1 crash in 17 map boots: SIGSEGV at address 0x10 in the "Network" thread,
inside a `std::map` insert called from CrySystem's `SetThreadName` (0x365645b0). The server check saw no
crash in its 61 processes. The crash report found the cause:

- `SetThreadName` inserts the thread id and name into an STLport map at `CThreadTaskManager+0x1c` with no
  lock on any path. The only lock-prefixed instructions on the way are in the node allocator, which protects
  only its free list.
- Every CryNetwork thread calls it as the first instruction of its `Run`. NetAddressResolver and
  NetworkWatchdog are started back to back with nothing between them that would order the two inserts, so
  they can overlap and break the red-black tree. One kind of broken tree has a NULL "rightmost" pointer, and
  the next insert ("Network", 1 to 3 s later) reads through it and faults at 0x10. A second crash signature,
  at 0x8 in the rebalance, came from the racing insert itself.
- Evidence: a Python model that follows the machine code one memory access at a time and interleaves the two
  inserts at random gave, over 10,000 schedules, 2.1 % "the later Network insert crashes at 0x10" and 0.8 %
  "the racing thread crashes at 0x8", the two signatures seen, and no other crash. A probe that made the two
  inserts start together broke the map in 20 of 20 boots and crashed 2 of them at 0x10.

Why it hit our build far more often than Windows: Windows calls every DllMain under the loader lock, so the
DLL_THREAD_ATTACH calls of two new threads run one after the other, and the two namings come at least one
attach phase apart (tens of microseconds). The toolkit's runtime called DllMain for PROCESS_ATTACH and
THREAD_ATTACH with no lock. Natively the two namings were a median 7.8 µs apart and less than 1 µs apart in
20 of 120 boots, and with one or two CPUs per process the map never broke (0 of 80).

The fix belongs in the runtime because the runtime is what plays Windows' loader, and the missing piece
was Windows' documented serialisation of DLL entry points, not anything in the game. Diff 0012 holds one
recursive process-wide lock around every DllMain and TLS-callback call the loader makes (start-up,
LoadLibrary, and each new thread's THREAD_ATTACH). It also closes a second gap: a new thread could run
THREAD_ATTACH of a DLL whose PROCESS_ATTACH was still running. A lock around the game's own function would
have been a change to game behaviour and was not made. Measured (crash report): map broken at the "Network"
naming in 28 of 120 boots without the lock and 0 of 80 with it on all CPUs (Fisher one-sided p = 1.5e-7);
crashes 3 of 160 without, 0 of 80 with (not significant alone, p = 0.29). After the fix: 0 crashes in 100
boots (server report), 30 boots (server report) and 52 boots (final check) of round 2, and 0 fatal or signal
lines in the 120 + 154 boots of round 3 (server report, exit check) and the 264 + 172 boots of round 4 (server
report, round-4 check); the round-4 check's probe found the map broken in 0 of 80 boots with the round-4
runtime (8 of 8 with forced overlap). The residual risk is the
original's on Windows: the race needs one thread to be preempted inside its insert for longer than the other
thread's whole attach phase.

### 4.8 Other changes of round 2 (server report)

- **CPU answer (diff 0014):** the runtime answered as a fixed Pentium III, so the engine printed `[Count: 4]
  [Features: MMX SSE]` and took its non-SSE2 paths. With the new default `cpu = host` it gets the host's
  vendor, signature, brand string and processor count, and the features MMX, SSE and SSE2 only (SSE3 is not
  advertised because the translator does not translate all of it). The CPU line is now identical to Wine's.
  In call traces of p3 against host, the only Windows function that appears is one `RegQueryValueExA` (the
  brand string from the CentralProcessor registry key, as under Wine).
- **Console control and ExitProcess (diffs 0011, 0015):** `SetConsoleCtrlHandler` was a canned success.
  It now keeps a handler list, and signals become control events on a new thread, as on Windows. msvcr80
  registers a handler at start-up. `ExitProcess` now stops the other guest threads and sends
  DLL_PROCESS_DETACH to every started DLL, last started first, under the loader lock, with a 10 s watchdog.
- **DisableThreadLibraryCalls (diff 0011)** was a canned success; a module that calls it no longer gets
  THREAD_ATTACH in DllMain. 7 modules call it (final check).
- **SetFileAttributes (diff 0011)** keeps the read-only bit; the other bits are accepted and not stored
  (SIMPLIFIED).
- **Memory line:** the 4 GB cap made the engine print "4097MB physical memory installed"; the cap is now
  1 MB lower.
- **ConnectEx (in src/net):** CryNetwork asks for it and the runtime check found it missing. It is now
  implemented as on Windows and tested by T16; a LAN boot never reaches it.
- **Translator fixes 11 to 14 (diff 0013)** from the translator check: TLS detach only for started modules,
  an unknown switch value jumps where the original jump would go instead of stopping, the jump-ladder slot
  step, and a switch index moved between its bound check and the table read. Re-translation changed 4
  generated files, all from fix 12 (10 switch defaults).
- **Socket fixes (in src/net, from the runtime check):** `closesocket` turned an abortive close into a
  graceful one, and the event of an overlapped request was not reset when the request was issued.
  `MoveFileEx(x, x, MOVEFILE_REPLACE_EXISTING)` deleted the file.

Two problems of the module set were solved in the build config, not in code (server report): Wine's two
C runtime DLLs and the game's `IntelLaptopGaming.dll` are all linked at 0x10000000, so the CRTs are placed at
0x11000000 and 0x11200000 with the translator's `base=` option; and the 5 exe functions the launcher
patches jump to are given as extra function starts, because the exe has no relocations.

### 4.9 The thread stop in ExitProcess, and DLL_THREAD_DETACH (diffs 0019, 0020; round 3)

Diff 0015 only signalled the other threads and went on at once, so a thread could be stopped inside a host
lock (the runtime's heap or handle lock, `malloc`, `stdio`), and a critical section of a stopped thread, or
the network reactor completing a stopped thread's requests, could disturb the detach calls. New exit tests
(`port/tests/exit`: a 32-bit Windows guest of our own, translated and linked as the server is) showed this
against the round-2 runtime: ExitProcess under load, 60 runs: 8 ended by the 10 s watchdog, 1 never ended;
a stopped thread owning a critical section: 4 of 4 by the watchdog; a stopped thread's pending receive: 2 of
2 with its buffer overwritten during the detach; SIGINT under load, 12 runs: 3 by the watchdog, 1 SIGSEGV.
The server had shown none of it in 52 + 130 boots, all stopped while idle (server report).

The fix (diff 0019 and matching changes in `port/src/net`, `port/src/winapi`, `port/src/port`): ExitProcess
takes the loader lock first, as Windows does; every thread counts itself into and out of the runtime and is
parked only in translated code or at a marked wait that holds no lock; the exiting thread waits until every
other thread is parked (at most 2 s, then one log line); stopped threads then look terminated (handles
signalled with the exit code, mutexes abandoned, pending overlapped requests cancelled); a console event
after the stop is dropped. A critical section owned by a stopped thread stays owned; if the exiting thread
needs it, the process ends at once with the ExitProcess code and one log line. That is Vista's rule; XP and
Wine let the exiting thread in instead, and the runtime otherwise claims XP SP3. Diff 0020: a thread that ends
normally gets, under the loader lock and per DLL last started first, its TLS callbacks and then
`DllMain(DLL_THREAD_DETACH)`; DLL_THREAD_ATTACH now follows the start order; DisableThreadLibraryCalls fails
for a DLL with static TLS. The server report's numbers: self-test 70/70 + 419/419; net 16/16, winapi 75/75,
exit 6/6 (T2 300 runs of ExitProcess under load: 300 with exit code 7, 25 of them by the abandoned-section
rule, 0 watchdog); a test-only lock-checking build, 140 test stops and 24 server stops, 0 threads holding a
host lock; 120 boots of the new binary (30 of 45 s, 50 stopped at random 1 to 40 s, 40 in start-up), all
ended by themselves with host status 0, 0 watchdog lines, 0 unconfirmed stops, exit in 6 to 74 ms; 4 of the 16
stops at 1.12 to 1.52 s ended by the abandoned-section rule in msvcr80's own detach.

The independent exit check's verdict is **holds with reservations**. It reproduced the toolkit tree and the
binary bit for bit, judged 5,314 runs of the exit tests with 0 bad, ran the lock check for 450 stops (0
threads holding a host lock), and booted the server 154 times: all ended by themselves with host status 0,
and all 44 boots stopped after the level was loaded detached 16 of 16 DLLs in 8 to 60 ms. What does not hold:

- **The watchdog does fire in the server**, against the report's "did not fire": of 110 boots stopped before
  the level was loaded (0.21 to 7.95 s), 4 ended by the 10 s watchdog. Stacks of 3 more under gdb show the
  exiting thread spinning on the engine's own spin lock in CrySystem during a DLL's detach, held by the
  stopped main thread; no runtime lock is involved. On Windows that exit would spin for ever.
- **Abandoned-section endings are not limited to the first 1.6 s**: 17 of those 110 boots, the latest at
  5.54 s, 15 of them on one msvcr80 critical section. They follow the start-up phase, not the clock.
- **Completion-port wake-up** (`port/src/net/net_iocp.c`, `pthread_cond_signal`): a stopped thread still
  counted as waiting takes the single wake-up meant for the exiting thread. A test for it: 100 of 100 runs
  waited the full 3,000 ms time-out; without a time-out 12 of 12 ended by the watchdog. Not seen in the server.
- **Fatal-error path**: the runtime's error report runs without counting into the runtime while it holds the
  log lock, and the watchdog takes the log lock before it ends the process: 29 of 1,080 runs of a fatal error
  at the moment of ExitProcess never ended.

The fixes for the last two are one line each and gave 0 bad in 1,912 runs in the checker's copy; they came
in round 4 (section 4.10). The check also names smaller points: the watchdog's 10 s sleep can be cut short
by a signal (found by reading the code), a SIGINT in about the first 10 ms ends the process by the host's
default action (4 of 300 test runs, 32 of 300 on one CPU), ExitThread on the main thread ends the process at
once without any DLL call, and one log line of the exception-resume path runs outside the runtime count. The
statement that DLL_THREAD_ATTACH follows "Windows' order" (in the first line of diff 0020) is not established
and is withdrawn. Nothing in this round was run on Windows or Wine.

### 4.10 Round 4: the exit check's findings fixed (diffs 0021 to 0025; the published state)

The fourth round (server report, round 4) changed only the runtime and our host code; no translator file, no
re-translation, no game code. It fixed:

- the completion-port wake-up: `port_post` in `port/src/net/net_iocp.c` wakes every waiter
  (`pthread_cond_broadcast`); a stopped waiter parks, a live one re-checks the queue;
- the fatal-error path: the error report and the crash handler count themselves into the runtime with their
  first statement (0021), and the 10 s watchdog takes no lock at all: it writes its two lines with `write()`
  and calls `_exit` (0022). The price, kept as a documented simplification: a watchdog ending runs none of the
  runtime's exit work, so the user folder's `registry.txt` is not saved then;
- the watchdog's sleep: it blocks all signals on its thread and sleeps its full 10 s (0022);
- `icall`'s memory query and `eh_resume`'s log line, which now count themselves into the runtime (0023);
- ExitThread on the main thread: that thread ends alone and the process lives on while other threads run; the
  last thread's end ends the process as ExitProcess with its code (0024). That the process ends with its last
  thread is documented by Microsoft (quoted from memory, not re-read); that this goes through ExitProcess is
  remembered from the ReactOS and Wine sources;
- the start-up signal window: the SIGINT/SIGTERM handlers are set up before `main()`, a signal during start-up
  waits and becomes the console control event, and start-up holds the loader lock until the start-up DLLs are
  started, so a thread made meanwhile begins after DLL initialisation, as the CreateThread documentation says
  (quoted from memory) (0025 and `port/src/port/port_server.c`).

The exit suite grew from 6 to 18 tests: the exit check's T8b, T9, T9i and T10 to T13, and new T8e, T14, T15 and
T16. Each new test was first run against the unchanged round-3 runtime and sees its fault there: the
completion-port test 20 of 20 bad (the packet after 3,000 ms), its variant without a time-out 4 of 4 ended by
the watchdog, the fatal-error test 12 of 400 never ended, two ExitThread tests 8 of 8 bad each, SIGINTs aimed at
the watchdog's own thread ended the process after 4.0 s in 8 of 8, and a SIGINT in the first 40 ms killed 11 of
79 runs by the host's default action. With the round-4 runtime the server report has 11,500 judged exit-test
runs (4 at a time, on one CPU, and with the lock-check binary), 0 bad, 0 hangs; self-test 70/70 + 419/419; net
16/16, winapi 75/75, exit 18/18. Server: 264 boots of the final binary (`6d94a518...`), all ended by themselves
with host status 0 and 0 fatal or signal lines; the 78 stops after the level was loaded detached 16 of 16 DLLs
in 8 to 69 ms; of the 186 stops before it, 2 were ended by the watchdog (the engine's spin lock, as in round 3)
and 27 by the abandoned-section rule, up to 5.49 s.

The **round-4 check** says **holds**. With its own runs only: both patch checks IDENTICAL; the 50 hand-written
sources recompiled and relinked with the generated-code objects give the final binary bit for bit; self-test
70/70 + 419/419; 10,525 judged exit-test runs on the round-4 runtime with 0 bad, 0 hangs, 0 wrong exit codes,
including its own tests T17 to T20 (many waiters on one port, SIGINT after the main thread's ExitThread, the
last two threads ending at once, a thread made in a start-up DllMain); 624 control runs on the round-3 runtime,
where every new test sees its fault; a mutant without 0021 showed that 0022 alone turns the hang into a watchdog
ending (18 of 600 at 10.02 s, 0 hangs). Server: 172 boots, all ended by themselves; 51 of 51 stops after the
level was loaded detached 16 of 16; of 121 stops before it, 2 ended by the watchdog and 15 by the
abandoned-section rule, one of them at 16.99 s under a machine load of 44 while the level was still loading.
The thread-name probe found the map broken in 0 of 80 boots (8 of 8 with forced overlap). Module bytes: 27 patch
rows, 26 relocation words, 0 unexplained.

What the round-4 check notes and leaves open: when the last two threads end at once, the process ends without
DLL_PROCESS_DETACH in 563 of 1,000 runs of its T19 (remembered to be what Windows' kernel does, but common here);
a stale comment in `DuplicateHandle`; SIGINT and SIGTERM would go into a pipe nobody reads if the program never
reached `port_runtime_ready` (not seen); the signal pipe is blocking and read once (predates round 4). It did not
rerun the engineer's lock check of the server binary or his `/proc` sampler series. Still not verified, as in
round 3: the exit code under the abandoned-section rule, the DLL_THREAD_ATTACH order, and where FLS callbacks
run at ExitProcess. No stack of a hung exit was taken in round 4; that the two watchdog endings are the engine's
spin lock rests on the exit check's three gdb stacks and the same place in the detach order. About round 3's lock
check, the server report adds: "0 threads holding a lock" means no thread is parked holding a host lock; a
waiter in the act of waking holds its wait's own mutex for a few instructions, seen once in 450 stops.

## 5. What the independent checkers confirmed and refuted

Confirmed:

- **Byte-identical rebuild of round 1 (server check):** from a fresh export plus the diffs, the 17 module
  hashes, the generated C (every file), all 482 objects and the binary were identical to the engineer's.
- **Bit-for-bit relinks of rounds 3 and 4 (exit check, round-4 check):** each checker recompiled the 50
  hand-written sources and relinked them with the round-2 objects of the generated code: the binaries are
  identical to the engineer's `30c77ddf...` (round 3) and `6d94a518...` (round 4). The final check had likewise re-derived the round-2 toolkit tree from the diffs (IDENTICAL).
  What was not redone by a second person is the round-2 translation: only round 1 was re-translated
  independently.
- **No shortcut (server check, final check):** every byte of every module compared with the originals:
  only the 27 patch rows and the 26 relocation words differ (CryAction 23 bytes, CryGame 16, CryNetwork 85,
  CryRenderNULL 350, CrySystem 133; the exe, 9 other DLLs and both CRT files unchanged). The launcher's own
  run-time patching, dumped from memory under the debugger, equals the static patches (0 bytes differ). No
  hooks (`hooked_count = 0`), no host code that runs instead of game code, no game address in the runtime.
- **Native code (server check):** the program needs only libc, libm and libz; one `execve`; module files are
  read into read-write memory and closed; all guest memory is `rw-p` and never executed; breakpoints in 5
  generated functions were hit in a map boot at the instructions the original x86 has.
- **Network (server check):** exactly one UDP socket, bound to 127.0.0.1:64087; no connect or send; the
  GameSpy name is refused inside the process.
- **Every round-2 claim (final check):** toolkit tree IDENTICAL, listing cache, console handlers, CPU line,
  shutdown order, ConnectEx and T16, the Windows build line, the 30-boot and checkpoint figures, and the
  statement that no game code is changed.
- **Translator diffs 01 to 10 (translator check):** every claimed number reproduces; the x86 semantics of
  01 to 05 hold under contention tests against Unicorn.

Refuted or corrected:

- **Load time** "2.5 to 8 s" held only on a quiet machine (server check, section 4.6). Fixed.
- **"The game registers no console control handler"** was wrong: Wine's msvcr80 registers one at start-up;
  the relay trace counted only calls from game modules (server check). Corrected and implemented.
- **"10 hook patches"** were 9 rows with 5 distinct exe targets (server check); the launcher list's total is
  660 bytes, not 667 (runtime check).
- **The crash** did not reproduce in the server check's 61 processes; the crash report then measured 3 in
  160 and found the cause.
- **"75/75 winapi checks"** overstates what is checked: about 12 of the 75 only confirm a fixed or stub
  answer, or compare a wrapper with the function it wraps (runtime check).
- **Four bugs** in translator diffs 06 and 10 (register-jump switches, TLS) were found by the translator
  check, none affecting the server at the time; the fixes are diff 0013.
- **Wording (final check):** "exit status 0" is the toolkit's convention for a regular `ExitProcess`; the
  program's own code is 0xC000013A, as on Windows. "Threads stopped" means signalled, not waited for. The
  crash statistics were quoted loosely: p = 1.5e-7 is for 28/120 against 0/80 on all CPUs, and 0 crashes in
  100 against 3 in 160 gives p = 0.23 (Fisher), not 0.15.

## 6. Open

1. Connect a client and exercise the TCP and ConnectEx paths in the game, not only in T10 and T14 to T16.
2. A stop during start-up or level load still ends, in about 2 of 100 cases, by the 10 s watchdog (the
   engine's own spin lock: 4 of 110 in the exit check, 2 of 186 in round 4, 2 of 121 in the round-4 check),
   with some DLLs not detached and, since round 4, without the runtime's exit work (`registry.txt` not saved);
   and in about 1 in 7 cases by the abandoned-section rule with msvcr80 not detached.
3. Not checked on Windows: the exit code under the abandoned-section rule, where FLS callbacks run at
   ExitProcess, and the DLL_THREAD_ATTACH order. The last thread's end as ExitProcess (round 4) rests on
   remembered sources.
4. SSE2 paths are now taken by the engine; deeper gameplay on them, and the host processor count under
   play, are untested.
5. An exact guarantee against the thread-name race would need a lock in game code, which is a deviation and
   is not proposed: the map broke in 0 of 80 boots with the loader lock.
6. The engine writes no shutdown lines: there is no channel by which this headless launcher receives a `quit`
   command, as on Windows.

## 7. Reproducing

[port/README.md](../../port/README.md) lists what you need (your own GOG build 6156, Wine's two DLLs from
your own Proton or Wine, the toolkit checkout) and the commands, from staging the port folder to a batch of
boots. The checks are in `port/scripts`: `verify_toolkit.sh` (toolkit tree = pristine + series),
`check_modules.py` (the 17 module hashes), `check_progress.py` (the 52 checkpoints), `summarize.sh` (a batch
table), and the three test suites in `port/tests`.
