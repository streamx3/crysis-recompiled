# Portability audit: from the Linux x86-64 program to macOS x86-64 under Rosetta 2

Written 2026-12-25 on the Linux workbench. UNTESTED ON macOS: a plan, not a result. Nothing here was compiled or run for macOS. Another round's
quiet period was on for the whole audit , so nothing was compiled or run on Linux either: every
finding comes from reading files, single-threaded `grep`, the two Mac test runs of 2026-12-20, and official
pages and open-source headers read on the network on 2026-12-25.

Labels: **MEASURED** (a result on this machine or in `results/mac-test`), **SOURCE** (a file and line, or a page),
**INFERRED** (deduced or remembered, not checked), **UNKNOWN** (nobody knows yet: a question for the Mac session).

## Trees and short names

| Short name | What |
|---|---|
| `rt/` | the toolkit runtime (win32, d3d9) at the pinned commit with `port/toolkit-patches` and the client's runtime diffs applied (the state the owner plays) |
| `cpu/` | the toolkit runtime's cpu folder with the completed x87 stack rule |
| `src/` | the client's host code (`port/src` plus the client's `winapi_client` and `port` files) |
| `srv/` | `port/src` in this repository (server host code) |
| `build.py` (client), `build.py` (server) | the client's build script; `port/scripts/build.py` |
| `gen/` | the client's generated C (not public; read for shape only) |
| `R1/`, `R2/` | `results/mac-test/20261220-133326-macos-arm64`, `results/mac-test/20261220-145643-macos-arm64` |
| SDL | SDL3 3.4.22 source |

Line numbers are those of these trees today. The server's toolkit copy is older than `rt/` in 18 files; this audit reads `rt/`, which is where the server will be rebuilt from.

What the two builds compile (SOURCE: both `build.py`): `cpu/fpu.c`; every `rt/win32/*.c` (the server leaves out
`win.c`); `src/winapi`, `src/net`, `src/port` (server: `srv/...`, with `headless_win.c` and `port_server.c`); the
client also `src/winapi_client`, `rt/d3d9/{d3d9,d3d9_msaa,d3d9_inv}.c` and `d3d9gen/d3d9_gen.c`. Not compiled:
`rt/rewrite/*.c`, `rt/music/*.c`, `rt/d3d7`, `rt/d3d8`, `rt/vk9`. So three of the nine files that failed the
Mac syntax check (`rewrite/audit.c`, `rewrite/fncheck.c`; and `prctl` in it) do not matter for us.

**Important limit of the Mac syntax check (S5).** It compiled the toolkit at its pinned commit, not our applied
tree with our diffs, and none of our host code (`src/`, `srv/`), and no window, sound or bridge file. Several
Linux-only calls found below (`SIGRTMIN`, `RLIMIT_NICE`, the two-argument `pthread_setname_np`, `epoll`, `eventfd`,
`accept4`, `sysinfo`, `membarrier`, `process_vm_readv` in our code, `getrandom`) were never in front of Apple's
compiler. Some compile and do the wrong thing (A.9, A.10, A.12).

---

## A. Inventory of Linux-only and GNU-only dependencies

Found by `grep` over the trees above for about 200 Linux and glibc names, every `#include <...>` (51 distinct
headers), every `/proc`, `/sys` and `/dev` path, every `__attribute__`, every inline `asm`. "Who": S server, C
client. "Size": small (a line or a macro), medium (a function), large (a design). "Linux test": can the
portable form be built and tested on Linux first.

### A.1 Memory mapping

| # | What, where | For | Who | macOS x86-64 | Size | Linux test |
|---|---|---|---|---|---|---|
| 1 | `MAP_FIXED_NOREPLACE`: `rt/win32/mem.c:74,79` (the arena, the high arena), `rt/win32/kernel32.c:147` (stand-in DLL header pages), `rt/win32/main.c:783` (module images outside the arena) | placing game memory at fixed addresses without clobbering | S C | Not defined (SOURCE: xnu `bsd/sys/mman.h`, read 2026-12-25; MEASURED: S5, 3 errors). Inside the stub's own segment `MAP_FIXED` is the right form (MEASURED: R2 doc 1.6 rule 6) | medium (one helper, 4 call sites) | yes: section B "reserved-range mode" |
| 2 | `MAP_NORESERVE`: `mem.c:74,79` | 1.75 GB (and 2 GB high) mapped read-write without swap accounting | S C | Defined, `0x0040 /* Sun: don't reserve needed swap area */` (SOURCE: xnu `mman.h`). Effect on macOS: INFERRED none (no overcommit limit). | small | yes |
| 3 | `madvise(MADV_DONTNEED)` relied on for ZERO FILL: `mem.c:131` (region released), `mem.c:286` (decommit), `mem.c:818` (`vm_zero`: a dead thread's stack before reuse). Comment at `mem.c:128`: "they read as zero when it is handed out again" | Windows' guarantee that new VirtualAlloc memory is zero | S C | **Does not zero** under Rosetta: 65536 of 65536 bytes kept their value after `MADV_DONTNEED`, `MADV_FREE`, `MADV_FREE_REUSABLE` (MEASURED: R2 doc 1.6 rule 4). `mmap(MAP_FIXED)` over the piece gave zeros. `MADV_ZERO` (11, "zero pages without faulting in additional pages") exists in xnu's header (SOURCE) but was not tested: UNKNOWN | small (3 sites, one helper) | yes |
| 4 | `mprotect(PROT_NONE)` guard page: `mem.c:267` (`vm_alloc_table`) | a moved table ends at an inaccessible page | S C | Exact at 4 KiB in the range (MEASURED: R2 doc 1.6 rule 5) | none | - |
| 5 | `munmap`, `mremap`: **none** in our layers (`grep` over all trees) | - | - | The rule "never munmap in the range" is already kept | none | - |
| 6 | high arena 0x80000000-0xFFFF0000 (`mem.c:77-92`, on for the client: `src/port/port_client_runtime.h:14`) | large-address-aware memory above 2 GB | C | The recipe's segment ends at 0x80000000; the program dylib lands at 0x80076000 and Rosetta's runtime mapping at 0x80087000 (MEASURED: R2 doc 1.3). So `mem_init` cannot get the high range and logs "cannot be reserved" and goes on (`mem.c:80,90`). The client then runs as `arena_high=off`, which completed a timedemo on Linux (MEASURED: the client round report on arena_high, run b02); a level needs 672-688 MB of the low range (same report). A segment up to 0xFFFF0000 is UNKNOWN | small (off) or Mac test (on) | off: yes |

### A.2 Clocks, sleeping, timers

| # | What, where | For | Who | macOS x86-64 | Size | Linux test |
|---|---|---|---|---|---|---|
| 7 | `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)`: `rt/win32/pacing.c:49` (`sleep_until_ns`, frame pacer, clock-spin guard), `rt/win32/winmm.c:46` (multimedia timers), `src/port/port_gfx.c:73` (stats thread, measurement only) | sleeping to an absolute time | S C | Absent (MEASURED: S5, 4 errors). Replace with one helper: loop of `nanosleep` on the remaining time, re-reading `CLOCK_MONOTONIC` (exists on macOS 10.12+: INFERRED). Wake-up precision on macOS: UNKNOWN | small | yes (one helper used on both) |
| 8 | `prctl(PR_SET_TIMERSLACK, 1)`: `pacing.c:44` | wake-ups on time | S C | Already inside `#ifdef __linux__` (`pacing.c:22,41`). macOS timer coalescing: UNKNOWN effect | none | - |
| 9 | `pthread_condattr_setclock(CLOCK_MONOTONIC)`: `src/net/net_iocp.c:98`; the deadline is built from `CLOCK_MONOTONIC` (`net_iocp.c:751,773`) and waited on at `net_iocp.c:778` (GetQueuedCompletionStatus) | completion-port waits with a timeout | S C | `pthread_condattr_setclock` is not declared (SOURCE: libpthread `include/pthread/pthread.h`, read 2026-12-25). If only the call is removed, the monotonic deadline (seconds since boot) is read as wall-clock time (since 1970): every timed wait returns at once. **A silent wrong-behaviour risk.** Use `pthread_cond_timedwait_relative_np` (declared, macOS 10.4, same header) or a realtime deadline like every other wait (`rt/win32/sync.c:444`) | small | yes (realtime form) |
| 10 | `CLOCK_THREAD_CPUTIME_ID`: `rt/win32/main.c:1611` | per-thread CPU time (diagnostic) | S C | INFERRED present since 10.12 | none | - |
| 11 | `setitimer(ITIMER_PROF)` + `SIGPROF` sampler: `rt/win32/prof.c:47,93,95` | development profiler (`<PORT>_PROFILE`) | S C | Signal context differs (A.5 #24). Under Rosetta: does `ITIMER_PROF` fire per CPU time of the emulated threads? UNKNOWN | small (guard) | - |

### A.3 Threads and synchronisation

| # | What, where | For | Who | macOS x86-64 | Size | Linux test |
|---|---|---|---|---|---|---|
| 12 | `syscall(SYS_gettid)`: `rt/win32/sync.c:285` (stuck-turn watchdog), `sync.c:1018` (thread id for priorities), `main.c:962,995` (crash report, inside `__linux__`); `gettid()` `sync.c:1561` (inside `__GLIBC__`) | the kernel thread id | S C | **Compiles on macOS but means something else**: syscall 286 is `int gettid(uid_t *uidp, gid_t *gidp)` (SOURCE: xnu `bsd/kern/syscalls.master`), the thread's credentials. S5 flagged only `SYS_tgkill` in `sync.c`, which fits (MEASURED, indirect). With `sync.c:1004` `setpriority(PRIO_PROCESS, tid, ...)` a wrong tid of 0 would renice the WHOLE process. Use `pthread_threadid_np` (declared, same libpthread header) | small | yes (one `host_tid()` helper) |
| 13 | `syscall(SYS_tgkill)` + `opendir("/proc/self/task")`: `sync.c:305-309` | `--test` watchdog prints every thread's stack | S C | Neither exists (MEASURED: S5; no `/proc` on macOS). Walk the runtime's own thread list and `pthread_kill` | small | yes |
| 14 | Process stop signal `SIGRTMIN + 7`: `sync.c:1419` (`STOP_SIGNAL`), sent by `pthread_kill` `sync.c:1472`, handler `sync.c:1544-1549` | ExitProcess stops every other program thread | S C | No real-time signals: `SIGRTMIN` not defined, `NSIG` 32 (SOURCE: xnu `bsd/sys/signal.h`). Needs a plain signal no library uses: `SIGUSR1` is free in our code (`SIGUSR2` is the watchdog's). Whether SDL, MoltenVK or Rosetta use `SIGUSR1`: UNKNOWN | small | yes (choose the same signal on Linux) |
| 15 | Thread priority by per-thread nice: `getpriority`/`setpriority(PRIO_PROCESS, tid)` `sync.c:966,1004,1017`; `RLIMIT_NICE` `sync.c:969`, `src/port/port_client_runtime.h:12` (comment) | SetThreadPriority | S C | macOS has no per-thread nice and no `RLIMIT_NICE` (SOURCE: xnu `getrlimit.2` lists CORE CPU DATA FSIZE MEMLOCK NOFILE NPROC RSS STACK). Use mode "keep" on macOS (already a mode: `sync.c:930`) | small | yes (mode keep) |
| 16 | `pthread_setname_np(pthread_self(), nm)`: `sync.c:739` | host thread names | S C | macOS form is `int pthread_setname_np(const char*)`, the calling thread only (SOURCE: libpthread header). Two-argument call is a compile error | small | - |
| 17 | `sched_getcpu()`: `src/winapi/k32_extra.c:319` | GetCurrentProcessorNumber | S C | glibc only (INFERRED absent on macOS). Return 0 | small | yes |
| 18 | `syscall(SYS_membarrier, ...)`: `k32_extra.c:16,328-329` | FlushProcessWriteBuffers | S C | No membarrier syscall (SOURCE: syscalls.master has none). The code already falls back to a full fence (`k32_extra.c:330`); only the include and call must be guarded | small | yes |
| 19 | glibc mutex internals `m.__data.__owner`: `sync.c:1564` | owner fix-up in a forked child (audit tools) | - | Inside `#if defined(__linux__) && defined(__GLIBC__)` already | none | - |
| 20 | Default thread stack size: `pthread_create(..., NULL, ...)` for host threads that RUN PROGRAM CODE: `sync.c:807` (`rt_thread_start`, used by `winmm.c:103` timer callbacks). Program threads ask for 8 MB (`sync.c:783`) | the C stack of translated code | S C | Linux default comes from `ulimit -s` (usually 8 MB: INFERRED). macOS secondary threads default to 512 KB (INFERRED from Apple's threading guide; not re-read). A deep guest call chain in a timer callback could overflow on the Mac only. Give `rt_thread_start` the same 8 MB attribute | small | yes |
| 21 | Not used anywhere (checked by grep): unnamed POSIX semaphores, barriers, spin locks, `pthread_timedjoin_np`, `pthread_mutex_timedlock`, affinity calls, `pthread_getattr_np`, futex, `eventfd` outside `net_iocp.c`, `timerfd`, `signalfd`, `memfd`. Windows semaphores, events and waits are built on one mutex and condition variable (`sync.c:1-21`) | - | - | Nothing to do. (Barriers, spin locks, timedjoin, affinity and `condattr_setclock` are all absent on macOS: SOURCE libpthread header) | none | - |

### A.4 Sockets and the I/O completion port (server first)

| # | What, where | For | Who | macOS x86-64 | Size | Linux test |
|---|---|---|---|---|---|---|
| 22 | `epoll_create1/epoll_ctl/epoll_wait` + `eventfd` wake-up: `src/net/net_iocp.c:37-38,340-383` (one reactor thread, level-triggered) | overlapped socket I/O, completion ports | S C | No epoll, no eventfd (INFERRED: Linux APIs; xnu has kqueue). Two portable designs: (a) `poll()` on the sockets with queued requests plus a self-pipe (the game has few sockets: INFERRED), works on both, testable on Linux; (b) kqueue on macOS, epoll on Linux behind one small interface. Recommend (a) first, (b) only if measured slow | medium (one function family) | yes (a) |
| 23 | `accept4(..., SOCK_NONBLOCK | SOCK_CLOEXEC)`: `net_iocp.c:265`, `net_sock.c:424`; `socket(type | SOCK_NONBLOCK | SOCK_CLOEXEC)`: `net_sock.c:329` | non-blocking host sockets | S C | `accept4`, `SOCK_NONBLOCK`, `SOCK_CLOEXEC` absent (SOURCE: xnu `bsd/sys/socket.h`). `accept` / `socket` then `fcntl(F_SETFL, O_NONBLOCK)` and `FD_CLOEXEC` | small | yes |
| 24 | `MSG_NOSIGNAL` on every send: `net_iocp.c:241`, `net_sock.c:23,522` | no SIGPIPE | S C | Defined, `0x80000`, under `__DARWIN_C_LEVEL >= 200809L` (SOURCE: xnu `socket.h`). Whether this macOS honours it on `sendmsg`: UNKNOWN; `SO_NOSIGPIPE` (0x1022) per socket is the documented Apple form (same header). Set both | small | - |
| 25 | `IP_MTU_DISCOVER` / `IP_PMTUDISC_DO` / `IP_PMTUDISC_DONT`: `net_sock.c:700,741` (the game's IP_DONTFRAGMENT; it closes its socket if that fails: `net_sock.c:695`) | don't-fragment on UDP | S C | Absent; macOS has `IP_DONTFRAG` 28 (SOURCE: xnu `bsd/netinet/in.h`) | small | - |
| 26 | Socket address conversion `net_sock.c:204-272`: `AF_INET6` translated by name (Windows 23, Linux 10) | Windows <-> host addresses | S C | `AF_INET6` is 30 on macOS (INFERRED); code uses the name, fine. BSD `sin_len`/`sin6_len` fields: whether the kernel needs them set from our zero-filled structs: UNKNOWN (INFERRED: the kernel takes the length from the call) | small | - |
| 27 | `ioctl(FIONBIO/FIONREAD)`, `poll()`, `getaddrinfo`, `gethostbyname`, `inet_pton`, multicast options | - | S C | Present on macOS (INFERRED, POSIX/BSD) | none | - |

### A.5 Signals and faults

What our layer catches and why (SOURCE: `rt/win32/main.c:870-1062`): `SIGSEGV`, `SIGBUS`, `SIGFPE`, `SIGILL`, `SIGABRT`
for a crash report only. There is no guard-page growth, no exception emulation by signals (C++/SEH exceptions
use `__builtin_setjmp`, `rt/win32/eh.c:31,81`), no watchdog by fault. Other signals: the process stop
(A.3 #14), `SIGUSR2` for the `--test` watchdog (`sync.c:304`), `SIGPROF` for the profiler, `SIGINT`/`SIGTERM`
turned into console events by a self-pipe (`src/port/port_client.c:21-60`, `srv/port/port_server.c:19-58`),
`SIGALRM` to end a hanging report (`main.c:1003`). No alternate signal stack is used (grep: no `sigaltstack`).

| # | What, where | For | Who | macOS x86-64 | Size | Linux test |
|---|---|---|---|---|---|---|
| 28 | `uc->uc_mcontext.gregs[REG_RIP/REG_RSP]`: `main.c:963,970` (inside `#if __linux__ && __x86_64__`, with a portable `#else` at `main.c:1032-1062`), `prof.c:32` (unguarded) | crash report pc/sp; profiler pc | S C | macOS: `mcontext` is a pointer, fields `__ss.__rip`, `ucontext.h` needs `_XOPEN_SOURCE` (MEASURED: S5, 4 errors in `prof.c`). The crash path falls back by itself; `prof.c` needs a macro | small | - |
| 29 | `/proc/self/maps` at a crash: `main.c:909-921`; `prctl(PR_GET_NAME)` `main.c:961` | module+offset in the crash report | S C | Inside `__linux__`. Mac form: `dladdr` works for addresses outside the stub's segment; inside it `dladdr` names the stub (MEASURED: R2 doc 1.6 last part) | medium (optional) | - |
| 30 | SIGSEGV against SIGBUS | - | S C | Both are caught, same path. Which one macOS raises for a `PROT_NONE` page under Rosetta: UNKNOWN (INFERRED SIGBUS) | none | - |
| 31 | `backtrace`, `backtrace_symbols_fd`: `main.c:224-235,976-987`, `sync.c:283-287`, `win.c:893` | stacks in reports | S C | `execinfo.h` exists on macOS (INFERRED). What Rosetta's unwinder gives: UNKNOWN | none | - |
| 32 | `signal()` handlers in a dylib's constructor (`port_client.c:47`, `port_server.c:45`) | Ctrl+C before main | S C | Constructors run inside `dlopen`, still before `lr_main` (INFERRED). Also Cmd+Q arrives as `SDL_EVENT_QUIT` -> `WM_CLOSE` (`win.c:1048`), not as a signal (INFERRED) | none | - |

### A.6 Files, paths and process facts

| # | What, where | For | Who | macOS x86-64 | Size | Linux test |
|---|---|---|---|---|---|---|
| 33 | Case-insensitive path lookup: `rt/win32/files.c:86-176` (`resolve_ci`: `stat` each part, on a miss `readdir` + `strcasecmp`; listings of the read-only game folder cached) | Windows paths on a case-sensitive disk | S C | Works unchanged. On the default case-insensitive APFS volume the first `stat` already succeeds, so the directory scan is skipped (faster). Created files keep the case asked for. On a case-sensitive APFS volume it behaves as on Linux. APFS is normalisation-insensitive; game paths are ASCII (INFERRED) | none | yes (today) |
| 34 | Open-file limit raise: `main.c:1939-1950` sets `rlim_cur = rlim_max` | the game keeps about 2,025 files open after loading (comment `main.c:1940-1942`) | S C | **Fails on macOS**: setrlimit "no longer accepts rlim_cur = RLIM_INFINITY for RLIM_NOFILE"; use `rlim_cur = min(OPEN_MAX, rlim_max)` (SOURCE: xnu `bsd/man/man2/getrlimit.2`, COMPATIBILITY). If the hard limit is infinite the call fails and the soft limit stays at its default, which is 256 on macOS (INFERRED; check with `ulimit -n` on the Mac). Then the game would fail to open files partway through loading. Also `kern.maxfilesperproc` caps it (INFERRED) | small | yes (min with a cap) |
| 35 | Own path `readlink("/proc/self/exe")`: `rt/d3d9/d3d9.c:562` (finds `lib/libdxvk_d3d9.so.0`) | loading DXVK beside the program | C | No `/proc`. `_NSGetExecutablePath` (`mach-o/dyld.h`; MEASURED compiled and used by `scripts/mac/probes/lrstub.c:25`), or `dladdr` on a function of the program dylib (gives the dylib's own path; INFERRED) | small | yes (dladdr form) |
| 36 | DXVK file name `lib/libdxvk_d3d9.so.0`: `d3d9.c:566`; `dlopen(RTLD_NOW|RTLD_LOCAL)` `d3d9.c:591` | - | C | A `.dylib` name; whether DXVK builds natively for macOS at all is the graphics team's question (UNKNOWN) | small | - |
| 37 | `/proc/meminfo` + `sysinfo()`: `src/winapi/k32_extra.c:122-145` | GlobalMemoryStatus(Ex) | S C | No `sysinfo` (INFERRED). Total: `sysctl hw.memsize` (MEASURED: the name is read by `mac-test.sh:296`); available: `host_statistics64` (INFERRED) | medium | yes (behind a helper) |
| 38 | `/proc/self/status` (VmRSS, VmHWM): `src/winapi/psapi_dbghelp.c:15`, `src/port/port_gfx.c:34` | GetProcessMemoryInfo; stats line | S C | `task_info(MACH_TASK_BASIC_INFO)` (INFERRED). `fopen` fails gracefully today (returns 0) | small | - |
| 39 | `getrusage` fields: `psapi_dbghelp.c`, `port_gfx.c:84` | page faults, CPU time | S C | Exists. Note `ru_maxrss` is bytes on macOS, kilobytes on Linux (INFERRED); grep found no use of `ru_maxrss` today | none | - |
| 40 | `/proc/cpuinfo` "cpu MHz": `rt/win32/kernel32x.c:107-118` | the registry's ~MHz | S C | No file; keeps the default 2000 (`kernel32x.c:80`). cpuid under Rosetta: GenuineIntel, brand "VirtualApple" (MEASURED: R1 doc) | none | - |
| 41 | `sysconf(_SC_NPROCESSORS_ONLN)`: `kernel32x.c:214` | processor count | S C | Present (INFERRED, POSIX). This Mac: 8 logical (MEASURED: R1 doc, 6P+2E) | none | - |
| 42 | `/sys/class/drm`: `rt/win32/win.c:163-185` (inside `__linux__`), `src/winapi_client/display.c:191-213` (not guarded, fails gracefully: zero ids) | screen names, adapter PCI ids | C | Nothing there; SDL's display names instead. `display.c` then reports vendor 0 while DXVK reports AMD (`src/port/port_gfx.c:15`): an inconsistency to decide (INFERRED harmless) | small | - |
| 43 | `getrandom()`: `src/winapi/security.c:225-230` | RtlGenRandom | S C | Not declared; `getentropy` is (macOS 10.12) (SOURCE: xnu `bsd/sys/random.h`). `getentropy` takes at most 256 bytes a call (INFERRED) | small | yes (arc4random_buf or chunked getentropy) |
| 44 | `process_vm_readv(getpid(), ...)`: `src/winapi/shim_win.c:247-254` | IsBadStringPtr: probe memory without faulting | S C | Linux only (MEASURED: S5 flagged it in the toolkit's `fncheck.c`; ours was not compiled). The general fix: answer from the runtime's own region table, as IsBadReadPtr already does (`rt/win32/kernel32.c:594-604`) | small | yes |
| 45 | `statvfs`, `pread`, `pwrite`, `ftruncate`, `O_CLOEXEC`, `fnmatch`, `isatty`, `opendir/readdir` | free disk space, files | S C | Present (INFERRED, POSIX). No file locking or preallocation in our code (grep: no `flock`, `F_SETLK`, `fallocate`) | none | - |
| 46 | User folder `$HOME/.local/share/<slug>`: `main.c:1834` | options, saves, logs | S C | Works. The macOS convention is `~/Library/Application Support/<name>` (INFERRED); the owner's choice | small | - |
| 47 | `extern char **environ` + `posix_spawn` of `weston-screenshooter`: `src/port/port_input.c:58,340-345` | scripted-input test aid (pictures) | C | `environ` is not available to a dylib directly (INFERRED); `_NSGetEnviron()` is (SOURCE: Libc `include/crt_externs.h`). The whole picture path is a Linux test aid; guard it | small | - |
| 48 | `pthread_mutexattr_settype(PTHREAD_MUTEX_RECURSIVE)` for every critical section: `sync.c:1261` | EnterCriticalSection | S C | Present. Speed of macOS mutexes against glibc's under Rosetta: UNKNOWN | none | - |

### A.7 Linker features

| # | What, where | For | Who | macOS x86-64 | Size | Linux test |
|---|---|---|---|---|---|---|
| 49 | `-Wl,--wrap=` 9 symbols (server, `build.py` server lines 95-97) and 16 (client, `build.py` client lines 82-87); `__real_`/`__wrap_` in `src/winapi/k32_extra.c`, `static_cs.c`, `src/net/*.c`, `src/winapi_client/*.c` | host code extends toolkit functions without editing the toolkit | S C | Apple's ld has no wrap option (SOURCE: ld64 `doc/man/man1/ld-classic.1`, read 2026-12-25; it has `-alias`, which adds a name and does not redirect). The man page of the current linker (ld-27200) is not in the open repo: UNKNOWN, but plan without it. Portable replacement: see C.3 | medium | yes |
| 50 | Undefined WEAK references: 682 `#pragma weak w_DLL_Name` in `gen/funcs_weak.h` (imports), used by `gen/table.c` as `{..., w_X, missing_w_X}`; by a rough text count about 110 of the 682 have no definition in our sources (a text count, INFERRED). Runtime weak references used as "is it linked?" switches: about 24, e.g. `rt/win32/options.c:221,226` (`win_options`, `d3d9_options`), `sync.c:1138-1139` (`host_pump_thread`, `host_pump`: absent in the server), `user32x.c:369-370,526`, `main.c:248,971,1111,1115,1289,1444,1699,1906,1983`, `cpu/fpu.c:69-70`, `kernel32.c:442` | a missing import becomes NULL, then the generated `missing_` stub; optional parts | S C | ld64's default for undefined symbols is `error`; `-U symbol_name` ("ok for symbol_name to have no definition") and `-undefined dynamic_lookup` exist; weak imports are described for dylib symbols ("allowed to be unresolved (NULL) at runtime") (SOURCE: `ld-classic.1`). Whether an undefined weak reference between our own objects links: UNKNOWN (INFERRED: it fails without `-U`). Portable fix: weak DEFAULT DEFINITIONS (Mach-O supports weak definitions that a strong one overrides: SOURCE same page, `-no_weak_exports` text) generated by the build for each missing import (calling `missing_w_X`), and a defaults file for the runtime's optional hooks. This is what the translator already does for Windows with `/alternatename` (`gen/funcs_weak.h` header comment) | medium | yes |
| 51 | `__start_api_names` / `__stop_api_names` and `section("api_names")`: `rt/win32/runtime.h:126-143`, `kernel32.c:430-452` | GetProcAddress by name without exports | S C | Mach-O section form `"__DATA,api_names"` (MEASURED: S5 with that change, 30/39 pass) and symbols `section$start$__DATA$api_names` / `section$end$...` (R2 doc section 3; INFERRED from Apple's convention, not linked). `retain` attribute (`runtime.h:135`): INFERRED unneeded on Mach-O without `-dead_strip` | small | partly (macro) |
| 52 | `-rdynamic` and `dlsym(RTLD_DEFAULT, "w_...")`: `kernel32.c:477-478`; `dladdr` in `prof.c:56` | GetProcAddress for port functions not made with the API macros; names in backtraces | S C | A dylib exports its global symbols by default and `dlsym(RTLD_DEFAULT)` searches loaded images (INFERRED). `-export_dynamic` exists but is about LTO in executables (SOURCE: `ld-classic.1`). Nothing to pass; maybe an `-exported_symbols_list` to cut 80,459 exported `F_` functions (count: `gen/funcs.h`) | small | - |
| 53 | `-Wl,-Map,logs/link.map` (client) | the link map | C | `-map path` (SOURCE: `ld-classic.1`) | small | - |
| 54 | `-Wl,-rpath,$ORIGIN/lib` (client) | find SDL3 and DXVK beside the program | C | `@loader_path/lib` or `@executable_path/lib` with `-rpath` (SOURCE: `ld-classic.1` on `-rpath`/`@rpath`; the `@loader_path` spelling INFERRED). `install_name_tool` to fix up copied libraries (INFERRED) | small | - |
| 55 | `-ldl -lz -lm -pthread` | - | S C | `libz` and the rest are in the SDK (INFERRED). `-ldl` may be needed or rejected: UNKNOWN (one-line check) | small | - |
| 56 | Constructors: `rt/win32/capture.c:92`, `crt_onexit.c:209`, `rt/d3d9/d3d9_inv.c:676`, `src/port/port_gfx.c:92,156`, `port_client.c:47`, `port_vpad.c:128`, `port_input.c:470`, `port_stall.c:53`, `srv/port/port_server.c:45` | start helper threads, signal pipe | S C | Run at `dlopen` of the program dylib, before `lr_main` (INFERRED). Two start threads in the constructor (`port_gfx.c:92` stats thread always), i.e. before the runtime is set up; same as on Linux | none | - |
| 57 | Thread-local storage `__thread` (32 uses: e.g. `sync.c:98-101`, `main.c` `tls_cpu`) | per-thread runtime state | S C | Works in the program dylib under Rosetta (MEASURED: R2 doc 1.3, "thread-local storage (main, threads, dylib)"). Its cost (a call per access in a dylib: INFERRED) on hot paths (`rt_enter`/`rt_leave` on every API call): UNKNOWN | none | - |

### A.8 Compiler: GNU C and Apple clang

| # | What, where | For | Who | Apple clang | Size | Linux test |
|---|---|---|---|---|---|---|
| 58 | `-std=gnu11 -O1 -fno-strict-aliasing -frounding-math -w -DCPU_FAST_MEM` (both `build.py`) | generated code | S C | All accepted by clang (INFERRED). `-frounding-math` in clang may slow compile and code: UNKNOWN; clang-18 is installed on this machine , so a Linux clang build answers most of it | small | **yes, clang-18** |
| 59 | `#pragma GCC optimize ("no-dse")` for GCC only: `cpu/cpu.h:26-28` (gcc dead-store bug with constant addresses; "clang is not affected", measured by the toolkit's self-test case) | correctness of generated code | S C | Skipped under clang by its guard | none | yes |
| 60 | x87 inline asm with `"t"`/`"u"` constraints: `cpu/fpu.c` (about 30 sites, e.g. 196-322, 374-472), `cpu/cpu.h:182-250`, `cpu/x87soft.h:56` | x87 operations the C type cannot express | S C | `fpu.c` passed the macOS x86-64 syntax check (MEASURED: S5). `long double` is 80-bit there (MEASURED: R1 doc). x87 results bit-exact except 3 transcendental lines (MEASURED: R1 doc) | none | yes (clang-18) |
| 61 | `__builtin_setjmp`/`__builtin_longjmp` with `void *jb[5]`: `cpu/cpu.h:80`, `eh.c:31,81` | exception resume points | S C | INFERRED supported by clang on x86-64 with the same 5-word buffer; to check by the toolkit's exception self-tests built with clang | none | **yes, clang-18** |
| 62 | `__builtin_cpu_supports("sse4.1")` + `__attribute__((target("sse4.1")))`: `rt/d3d9/d3d9.c:1452-1474` | fast reads of write-combined memory | C | INFERRED supported (needs compiler-rt's cpu model); Rosetta reports SSE4.2 (MEASURED: R1 doc) | none | - |
| 63 | `immintrin.h` with SSE intrinsics in `cpu/cpu.h:11` and generated code | SSE | S C | Fine for x86-64 (MEASURED: S5 and R1 SSE 0 differences) | none | - |
| 64 | Other `__builtin_*` (`clz`, `parity`, `bswap`, `expect`, `isnan`, `signbit`, `sqrt`, `unreachable`), `__atomic_*`, `__sync_bool_compare_and_swap`, `_Static_assert`, `may_alias`, `aligned`, `used`, `weak`, `noreturn`, `target` | - | S C | All in clang (INFERRED). No nested functions, no `__int128`, no `ifunc`, no symbol versions, no `alias` attribute (grep) | none | yes (clang-18) |
| 65 | `long double` outside generated code: `cpu/cpu.h:30` (`f80`), `cpu/fpu.c:148` | x87 | S C | 80-bit on macOS x86-64 (MEASURED: R1) | none | - |

---

## B. The memory layer against the Mac recipe

### B.1 What the runtime does today (SOURCE: `rt/win32/mem.c`, `kernel32.c`, `main.c`)

- **Reserve, once:** `mem_init` (`mem.c:71-94`) maps the whole low arena 0x01000000-0x74000000 (`runtime.h:177-178`)
  read-write with `MAP_NORESERVE | MAP_FIXED_NOREPLACE`, and with `arena_high` 0x80000000-0xFFFF0000 the same way.
  Everything later is bookkeeping in `regions[]`; no `mmap` per allocation.
- **Commit:** nothing happens on the host. `vm_alloc` (`mem.c:175-218`) only records a region; `reserve_only` is
  ignored (`mem.c:216`); all program memory is read-write all the time. VirtualProtect changes nothing
  (`kernel32x.c:443-449`, "SIMPLIFIED").
- **Decommit:** `vm_free(..., release=0)` -> `madvise(MADV_DONTNEED)` (`mem.c:286`).
- **Release:** `region_remove` -> `madvise(MADV_DONTNEED)` (`mem.c:131`), relying on zero fill.
- **Zero a dead thread's stack:** `vm_zero` -> `madvise(MADV_DONTNEED)` (`mem.c:818`).
- **Guard page:** `vm_alloc_table` -> `mprotect(PROT_NONE)` on the page after a moved table (`mem.c:267`).
- **Module images:** `load_module` (`main.c:753-819`) reads the PE file with `read()` into `malloc`, then:
  inside the arena it takes a region (`vm_alloc(me->base)`) and `memset`s it; outside the arena (below
  0x01000000, e.g. 0x00400000) it `mmap`s with `MAP_FIXED_NOREPLACE` (`main.c:782-785`). Sections are copied in;
  no file mapping.
- **Stand-in DLL headers:** 15 single pages at 0x75000000-0x7E410000 (`kernel32.c:100-106`) mapped with
  `MAP_FIXED_NOREPLACE` (`kernel32.c:146-147`).
- **Thunk addresses** 0x7F000000-0x7F010000 (`runtime.h:204-205`) and heap handles 0x7E000000+ (`mem.c:334`) are
  numbers, not mapped memory.
- **Thread stacks:** the program's stacks are regions from the low arena (`vm_alloc_low`, `mem.c:220`); the host
  pthread stacks are the C library's, outside the range (MEASURED: R2 doc 1.3, thread stacks at 0x404390000+).
- **Heaps:** segments are ordinary regions (`mem.c:304-330`); no host mapping per heap.
- **No `munmap`, no `mremap`** anywhere in our layers.
- **IsBadReadPtr / VirtualQuery** answer from the region table, not from host faults (`kernel32.c:594-604`,
  `kernel32x.c:451-473`).

### B.2 What must change for the Mac

1. **Zero fill** (A.1 #3): the three `madvise` sites must become `mmap(addr, len, PROT_READ|PROT_WRITE,
   MAP_PRIVATE|MAP_ANON|MAP_FIXED, -1, 0)` over the piece. Measured cost on the Mac: 2.4 µs per 64 KiB for a release by
   `MAP_FIXED` (R2 doc 1.6 rule 3). This is the only change that is a CORRECTNESS bug if missed: freed heap
   segments and reused thread stacks would hand stale bytes to code that Windows guarantees zeros.
2. **Reserve** (A.1 #1): inside the stub's segment, `MAP_FIXED` instead of `MAP_FIXED_NOREPLACE`, after a check
   that the range really is the segment (address range of the `LR_LOW` segment, from the stub, or from
   `getsegbyname`/`proc_pidinfo(PROC_PIDREGIONPATHINFO)`: INFERRED; R2 doc 1.6 warns that `proc_regionfilename`
   misreports anonymous memory).
3. **Module images and stand-in headers** (`main.c:782`, `kernel32.c:146`): the same helper: `MAP_FIXED` only
   inside the own range and only on pages no one else placed (a small table of host-placed pieces).
4. **High arena:** off on the Mac until the Mac test of a larger segment (A.1 #6).
5. Nothing else: no munmap exists, protection is not used beyond one guard page.

### B.3 Sketch: a "reserved-range mode", switched on under Linux too

Goal: one code path that obeys the Mac's rules, proven on Linux before any Mac build, and that leaves the
program's view unchanged (state after a free equals a fresh start: the general-fix rule).

- **One option**, e.g. `mem_mode = classic | reserved` (runtime option plus a port default); default `classic`
  until the Linux comparison passes, then `reserved` everywhere. On macOS only `reserved` exists.
- **Who reserves.** On macOS the stub's zero-fill segment (`-segprot LR_LOW rw- ---`: inaccessible at start). On
  Linux the stub (C.2) does it as its first action, before loading the program:
  `mmap(0x00010000, 0x7FFF0000, PROT_NONE, MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE|MAP_FIXED_NOREPLACE)`, and
  passes the range to the program (an exported variable or an argument of `lr_main`). Without the stub (today's
  one-file Linux build) `mem_init` reserves it itself the same way.
- **Primitives** (one small file, e.g. `rt/win32/hostmem.c`, used by `mem.c`, `main.c`, `kernel32.c`):
  - `hm_reserved(lo, hi)`: record the owned range; refuse any later request outside it.
  - `hm_commit(a, n)`: `mmap(a, n, PROT_READ|PROT_WRITE, ..., MAP_FIXED)`; fresh, zero pages.
  - `hm_zero(a, n)`: the same call (fresh pages are zero; never `madvise`).
  - `hm_release(a, n)`: `mmap(a, n, PROT_NONE, ..., MAP_FIXED)`; never `munmap`.
  - `hm_protect(a, n, prot)`: `mprotect` (exact at 4 KiB on the Mac).
  - each checks `[a, a+n)` lies in the owned range (the probe's lesson: R2 doc section 4).
- **Two levels of strictness.**
  - Level 1, *equivalent* (first): `mem_init` commits the whole arena read-write with `hm_commit`, exactly as
    today's single RW mapping; the three `madvise` calls become `hm_zero`. The program sees what it sees today.
  - Level 2, *Windows-like* (later, optional): free arena space stays `PROT_NONE`; `vm_alloc` commits a region,
    release returns it to `PROT_NONE`. A wild access to free memory then faults as on Windows instead of reading
    zeros. This can surface latent game behaviour that today's all-RW arena hides, so it is a separate change
    with its own runs.
- **Linux tests** (all small, no game): a unit test of the primitives (commit, write, zero, read zeros, release,
  touch faults at level 2); then the server's existing runs and the client's timedemo with `mem_mode=reserved`
  level 1, compared with `classic` (same memory hash where the runs are deterministic: the runtime has a memory
  hash, `mem.c:795-805`). Cost check: count of `hm_zero` calls and bytes per run.

---

## C. Program shape

### C.1 Today (SOURCE: `rt/win32/main.c:1823-1991`, both `build.py`)

One executable linked by gcc with `-rdynamic`, `--wrap`, `-pthread -lm -ldl -lz` (+ `-lSDL3` and `$ORIGIN/lib`
for the client). `main(argc, argv)` in `rt/win32/main.c` parses arguments, sets the user folder from `$HOME`,
loads modules, calls `runtime_setup` (which calls `win_init`, SDL's start, `main.c:1271`), makes the main CPU
and calls the game's entry point on the process's main thread (`main.c:1987`). Constructors in 10 files run before
`main` (A.7 #56). `port_getenv` reads `<PORT_ENV>_*` variables. `dlsym(RTLD_DEFAULT)` is used once
(`kernel32.c:478`), `dlopen` once (DXVK, `d3d9.c:591`).

### C.2 Smallest structure that builds on both

- **`stub.c`** (new, ours, about 40 lines like `scripts/mac/probes/lrstub.c`): on macOS carries the `LR_LOW`
  segment; on Linux reserves the range with `mmap` (B.3). Finds its own folder (`_NSGetExecutablePath` on macOS,
  `/proc/self/exe` on Linux), `dlopen`s `crysis-client.dylib` / `crysis-client.so` beside it with `RTLD_NOW`,
  looks up `lr_main` and calls it on the main thread. Prints a clear message if the library is missing.
- **The program** = today's objects linked as a shared library, entry `lr_main`. In `rt/win32/main.c` one
  toolkit diff: `#ifndef RT_MAIN_NAME` / `#define RT_MAIN_NAME main` and `int RT_MAIN_NAME(int argc, char **argv)`;
  the build passes `-DRT_MAIN_NAME=lr_main` to `main.c` only (no other compile key changes).
- **Linux needs `-fPIC`** for a shared object (INFERRED: the toolchain default is PIE, whose code cannot go into a
  shared library when it refers to preemptible globals). That recompiles every generated file and may cost
  speed through the GOT; `-fvisibility=hidden` with explicit exports, or `-Wl,-Bsymbolic`, limits it
  (INFERRED). Measure the timedemo with and without. On macOS x86-64 all code is position-independent and
  binding is two-level, so no such cost is expected (INFERRED).
- **Keep the one-file Linux build** as the default for play until the stub form has passed the same runs.
- `argv[0]` is the stub's path, so everything that finds "beside the program" (A.6 #35) must use the stub's
  folder or the library's own folder consistently. Recommend the library's own folder via `dladdr`.
- Constructors run inside `dlopen`; nothing in them depends on `main` having started (read: A.7 #56).

### C.3 Replacing `--wrap` (A.7 #49), portable and Linux-testable

The wrapped functions are toolkit API functions (`w_KERNEL32_CloseHandle` and 15 more) and two plain ones
(`tls_thread_init`, `tls_thread_end`). Options, in order of preference:

1. **A hook in the toolkit** (one numbered diff): each of these functions starts with
   `if (port_hook_X && port_hook_X(c)) return;` via a weak-defaulted function pointer, the host code sets the
   pointer instead of wrapping. The wrapping intent is "the host code sees the call first, then the runtime's
   own"; a hook keeps that, has no link tricks, and is the same on every linker. Medium: 18 functions, one
   pattern.
2. **Compile-time rename** of the definitions (`-Dw_KERNEL32_CloseHandle=__real_w_KERNEL32_CloseHandle` when
   compiling only the defining toolkit file). Works with any linker, but the `API_NAME` table entry is built
   from the expanded name (`runtime.h:140-149`), so GetProcAddress would see `__real_...`: needs care. Note in
   passing: with `--wrap` today, the `api_names` entry in the defining object points at the UNWRAPPED function
   (the reference is inside the defining object: INFERRED from how `--wrap` treats defined symbols), so
   GetProcAddress("CloseHandle") already bypasses the host code. The hook form fixes that too.

Test on Linux: build with the hook form and without `--wrap`, compare the link map's symbol list and the
server's and client's runs.

### C.4 To check on the Mac

- Link of a dylib with about 107 MB of code (client `.text` 0x667bda5 bytes, MEASURED: the client's link map) and 84 MB for the server (MEASURED: the server binary, 84,276,184 bytes): link time
  with ld-27200, memory used, any size limit (UNKNOWN; R2 only built 197 MB of synthetic code by assembly copies).
- 80,459 generated functions declared in `gen/funcs.h` (client): symbol count, export trie, dyld load time.
- First launch: about 0.3 s + 0.061 s per MB of code (MEASURED rate, R2 doc 2.4) gives about 7 s for the
  client's 107 MB once per build (extrapolated, INFERRED).
- `-no_pie` deprecation warning (MEASURED: R2 doc 1.2); fallback stub with re-exec exists (R2 doc 1.4).
- Undefined weak references and `-U` (A.7 #50).

---

## D. The host library on macOS (SDL3 3.4.22)

### D.1 Which thread drives the window system

- **macOS rule in SDL's source:** `Cocoa_CreateDevice` returns NULL unless `[NSThread isMainThread]`
  (SOURCE: SDL `src/video/cocoa/SDL_cocoavideo.m:63`), so video starts only on the main thread. SDL's headers mark
  the window functions "should only be called on the main thread" (SOURCE: SDL `include/SDL3/SDL_video.h:557` and
  about 50 more). `SDL_cocoawindow.m` has no dispatch to the main thread for size or position changes (grep: the
  only `dispatch_sync` uses are in `SDL_cocoamessagebox.m:137` and `SDL_cocoaopengl.m`).
- **Our code today:** `SDL_Init` runs in `win_init` (`rt/win32/win.c:319-337`) called from `runtime_setup`
  (`main.c:1271`) from `main`, i.e. the process's main thread; `sdl_thread = pthread_self()` (`win.c:337`). Events
  are read only on that thread (`host_pump`, `win.c:999-1001`, and the comment at `win.c:891-893`: two threads
  reading the Wayland display crashed). The game's own main thread runs on the host's main thread (`main.c:1987`).
  Full screen, pointer clip and cursor changes from other threads wait for `host_pump` (`win.c:449`, `992`, `803`).
  Under the stub, `lr_main` is called on the main thread too (C.2). **So the macOS rule is already met for SDL
  start and event reading.**
- **Gaps:**
  - `host_window_create` (`win.c:359-372`) has no thread check; it is called from the game's CreateWindow
    (`user32.c:465`). INFERRED main thread (input works on Linux only through `host_pump` on the main thread).
  - `host_window_resize` calls `SDL_SetWindowSize`/`SDL_RestoreWindow` from ANY thread (`win.c:409-415`; only
    `SDL_SyncWindow` is limited to the SDL thread). On macOS this must be deferred to `host_pump` like full screen.
  - The Vulkan surface: DXVK's SDL3 path calls `SDL_Vulkan_CreateSurface` (INFERRED), which on Cocoa makes a
    Metal view and `addSubview`s it with no main-thread dispatch (SOURCE: SDL `SDL_cocoametalview.m:137-157`,
    `SDL_cocoavulkan.m:233-252`). The game creates its Direct3D device on guest thread 0, the main thread
    (MEASURED: a timedemo console log of the client, lines 443 and 746,
    "[0] CreateDevice"). Whether DXVK ever recreates the surface on its presenter thread: UNKNOWN.
  - SDL's message box (`win.c:841`) dispatches itself (SOURCE: `SDL_cocoamessagebox.m:134-137`).

### D.2 Relative mouse mode and the pointer rectangle

- We switch `SDL_SetWindowRelativeMouseMode` every pump (`win.c:1019-1037`) and confine with
  `SDL_SetWindowMouseRect` (`win.c:944-992`).
- Cocoa: relative mode is `CGAssociateMouseAndMouseCursorPosition(NO)` plus a warp to the centre (SOURCE: SDL
  `SDL_cocoamouse.m:361-388`); the mouse rectangle is honoured (SOURCE: `SDL_cocoawindow.m:623-642`). Relative
  motion is unscaled by default (`SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE` "0", SOURCE: `SDL_hints.h:2918-2934`), as
  on Linux. macOS may ask for accessibility or input-monitoring permission for pointer capture: UNKNOWN.

### D.3 Pixel density

- Our window has `SDL_WINDOW_HIGH_PIXEL_DENSITY` (`win.c:368-369`) and every size goes through `points()` /
  `SDL_GetWindowPixelDensity` (`win.c:383-386`, `906`). On macOS window sizes are points and pixel density is 2.0
  on a Retina screen (SOURCE: SDL `docs/README-highdpi.md`, the numeric table). Wayland uses the same model
  (same file), which our code already handles (INFERRED: the code was written for Wayland, comment `win.c:405`).
- Consequence: full screen on the M1 Pro's panel means a back buffer at the panel's pixel size or the bridge's
  letterbox scaling of a smaller game resolution (`PORT_D3D9_KEEP_ASPECT`, client `build.py` line 28). Speed at
  native resolution under Rosetta: UNKNOWN.

### D.4 Full screen

- Ours is borderless at the desktop's size (`win.c:428-447`). On macOS `SDL_SetWindowFullscreen` on a resizable
  window uses a Space by default (`SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES` default "1", SOURCE: `SDL_hints.h:3830-3845`),
  with the Space animation; "0" disables Spaces. The menu bar in a full-screen Space is hidden when full screen
  was set by the program ("auto", SOURCE: `SDL_hints.h:3848-3866`). Which feels right, and the camera notch area:
  UNKNOWN, the owner's call.

### D.5 Keyboard

- Keys go by scancode (`win.c:852-885`, `input_dik_from_hid`); Alt+Enter toggles full screen (`win.c:855`): on a
  Mac keyboard that is Option+Return (INFERRED: Option is SDL's Alt).
- SDL's macOS table (SOURCE: SDL `src/events/scancodes_darwin.h`): the Help key sends `SDL_SCANCODE_INSERT`
  (line 144); Fn is a hardware modifier with no events (line 93); Command is `LGUI`/`RGUI` (lines 84-85), which we
  map to DIK_LWIN (`rt/win32/dinput.c:377`); right Control exists in the table (line 92) but the MacBook Pro's
  built-in keyboard has no right Control key (INFERRED). F1-F12 on a Mac laptop are media keys unless Fn is held or
  the system setting says otherwise (INFERRED).
- **Press and hold:** SDL's default on macOS is that holding a key opens the accents menu instead of repeating
  (`SDL_HINT_MAC_PRESS_AND_HOLD` default "1", "needs to be set before SDL_Init()", SOURCE: `SDL_hints.h:2719-2731`).
  Set it to "0" in `win_init` before `SDL_Init` (`win.c:324-333` is where our hints are set). Whether it affects
  a game that never starts text input: UNKNOWN; setting it costs nothing.
- The game's default keys against the Mac (INFERRED, not read from the game's data): quick save F5 and quick
  load F9 need Fn; Mission Control and Spaces take Control+arrow keys and F3 by default; Command+Tab, Command+Q,
  Command+H, Command+Space are the system's. Check every bound key on the Mac (questions F.3).

### D.6 Sound

- Ours: an SDL audio stream with a callback that runs the mixer (`win.c:36-68`), 512-frame hint (`win.c:325`).
  On macOS SDL3 uses Core Audio (INFERRED); device rate and the 512-frame request: UNKNOWN. Silence or volume
  must be chosen for the Mac session's runs (the owner's machine: no audible sound in tests).

### D.7 The Vulkan surface and libraries

- SDL looks for `@executable_path/../Frameworks/libMoltenVK.dylib`, `libvulkan.1.dylib`, `libvulkan.dylib`,
  `MoltenVK.framework/MoltenVK`, `libMoltenVK.dylib` (SOURCE: SDL `SDL_cocoavulkan.m:41-46`), and makes the surface
  with `vkCreateMetalSurfaceEXT` or `vkCreateMacOSSurfaceMVK` (same file, 233-303).
- **Architecture blocker:** the program is an x86-64 process, and "the system prevents you from mixing arm64 code
  and x86_64 code in the same process" (SOURCE: Apple, "About the Rosetta translation environment",
  developer.apple.com, read 2026-12-25). The Mac's Homebrew SDL3 and MoltenVK are arm64 packages (task context),
  so they cannot be loaded by our program. Needed: x86-64 (or universal) builds of SDL3, MoltenVK and, if used, the
  Vulkan loader; their headers from Homebrew may be used for compiling only if the versions match. This is the
  graphics team's area; listed here because the build and stage scripts depend on it.

---

## E. Build tooling

| Tool today | Where | macOS counterpart | Notes |
|---|---|---|---|
| `gcc` (compile, `-MD` deps) | both `build.py` | `clang -arch x86_64` (Apple clang 21.0.0, MEASURED R2 doc header) | `-MD -MF` same; flags A.8 #58 |
| `gcc -rdynamic` link of an executable | both `build.py` | `clang -arch x86_64 -dynamiclib` for the program, plus the stub link of R2 doc 1.4 | C.2 |
| `-Wl,--wrap=` | both | none (SOURCE: `ld-classic.1`) | C.3 |
| `-Wl,-Map,` | client | `-Wl,-map,` | |
| `-Wl,-rpath,$ORIGIN/lib` | client | `-Wl,-rpath,@loader_path/lib` (INFERRED spelling) | |
| `-pthread -lm -ldl -lz -lSDL3` | both / client | same names; `-ldl` UNKNOWN | |
| Python 3 `build.py`, `ThreadPoolExecutor` | both | Homebrew python3 (task context) | `JOBS` default 6/8; M1 Pro has 8 logical (MEASURED R1) |
| `cp`, `mkdir`, `sha256sum` in `stage_libs.sh` | client | `shasum -a 256` (INFERRED; `sha256sum` presence on macOS 27: UNKNOWN) | `stage_libs.sh` has fixed Linux paths and `.so.0` names: rewrite |
| `timeout --preserve-status -k` | `port/scripts/inner_run.sh:21` | none in macOS base (INFERRED); a small Python or `perl -e alarm` wrapper | server test runs |
| the workbench's sandbox script | Linux runs | none; Mac scripts write only inside the clone's `build/` and `results/` | |
| translator (`recomp.py`, capstone) | `port/scripts/translate.sh` | NOT on the Mac: generate C on Linux, carry it over (private repository) | keeps the Mac free of game modules' translation |
| `nm`, `objdump`, `readelf` (diagnostics) | various | `nm`, `otool -l`, `otool -tV`, `dyld_info` (INFERRED) | |

Unknown about compiling and linking this much generated C with Apple's tools (questions for the Mac, F.3):
- compile time and peak memory per generated file at `-O1` (the largest is 3.7 MB of C, `gen/code_090.c`;
  633 generated files, 695 MB of C for the client: MEASURED `du`, `ls`), and with `-frounding-math`;
- whether Apple clang miscompiles anything gcc does not (the toolkit's self-tests built with Apple clang: the
  x87, SSE, exception and constant-address cases);
- link time and memory with ld-27200 for 84 MB and 107 MB of code; `-no_pie` still accepted;
- undefined weak references, `-U`, `section$start$` symbols;
- first-launch translation time and the size added to Rosetta's cache (R2 doc owner question 1: about 1.8 times
  the code size).

A Linux clang-18 build of server and client (`CC=clang-18`, everything else unchanged) answers the compiler part
of these on this machine, once the quiet period ends.

---

## F. Work list

### F.1 Server first (headless; no SDL, no DXVK)

| # | Item | Where | Size | Test | Depends on |
|---|---|---|---|---|---|
| S1 | Build the server with clang-18 on Linux; run its existing runs | both `build.py` (`CC` variable) | small | Linux | quiet period over |
| S2 | Host helpers with Linux and macOS bodies: `host_tid` (A#12), `host_sleep_until` (A#7), `host_exe_dir` (A#35), `host_mem_figures` (A#37,38), `host_random` (A#43) | new `rt/win32/hostos.c` (toolkit diff) and `src/winapi` | medium | Linux | - |
| S3 | Fix the wrong-on-macOS spots through S2: `SYS_gettid` (`sync.c:285,1018`), priority mode keep where no per-thread nice (`sync.c:960-975`), `pthread_setname_np` form (`sync.c:739`), stop signal not `SIGRTMIN` (`sync.c:1419`), watchdog without `/proc/self/task` (`sync.c:305`), `sched_getcpu` (`k32_extra.c:319`), `membarrier` guard (`k32_extra.c:323-331`), `process_vm_readv` -> region table (`shim_win.c:247`), `getrandom` (`security.c:225`), open-file limit `min(OPEN_MAX, hard)` (`main.c:1944-1950`), `rt_thread_start` stack 8 MB (`sync.c:807`), `prof.c` context macro | `rt/win32`, `src/winapi` | small each, about 12 | Linux (same code path) | S2 |
| S4 | Completion-port wait without `pthread_condattr_setclock` (`net_iocp.c:98,751-778`) | `src/net` | small | Linux | - |
| S5 | Reactor on `poll()` + self-pipe instead of epoll + eventfd; `accept4`/`SOCK_*` -> `fcntl`; `IP_DONTFRAG`; `SO_NOSIGPIPE` | `src/net/net_iocp.c`, `net_sock.c` | medium | Linux (server runs with clients) | - |
| S6 | `--wrap` -> hooks (9 server functions) | toolkit diff + `src/winapi`, `src/net` | medium | Linux | - |
| S7 | Weak references -> weak default definitions (missing imports generated by the build; runtime optional hooks in a defaults file) | `build.py`, new `src/port/defaults.c`, maybe a translator option | medium | Linux (link with `-z defs`-like check: INFERRED) | - |
| S8 | `api_names` section macro and start/stop symbols for Mach-O | `rt/win32/runtime.h:130-134`, `kernel32.c:440-444` | small | Linux (macro unchanged there) | - |
| S9 | Memory: `hostmem.c` primitives, `mem_mode=reserved` level 1, the three `madvise` sites, `MAP_FIXED_NOREPLACE` sites through the helper | `rt/win32/mem.c`, `main.c:782`, `kernel32.c:146` | medium | Linux (unit test + server runs, memory hash) | - |
| S10 | Stub + program as shared object, `RT_MAIN_NAME` | new `src/stub/stub.c`, `main.c:1823`, `build.py` | medium | Linux (`-fPIC` speed check) | S9 |
| S11 | Mac: syntax check of OUR tree (toolkit with diffs + `srv/`), then build, link, run the server headless with the existing harness | Mac script | - | Mac only | S1-S10 |

### F.2 Then the client

| # | Item | Where | Size | Test | Depends on |
|---|---|---|---|---|---|
| C1 | Client with clang-18 on Linux; timedemo compare | client `build.py` | small | Linux | S1 |
| C2 | The 7 more `--wrap` functions -> hooks | `src/winapi_client` + toolkit diff | small | Linux | S6 |
| C3 | Window calls from other threads deferred to `host_pump` (`host_window_resize`, `win.c:396-424`); a thread check in `host_window_create` that logs if not on the SDL thread | `rt/win32/win.c` | small | Linux (Wayland already tolerant) | - |
| C4 | macOS SDL hints before `SDL_Init`: `SDL_HINT_MAC_PRESS_AND_HOLD`=0; decide `SDL_HINT_VIDEO_MAC_FULLSCREEN_SPACES` | `win.c:324-333` | small | Mac only (no effect on Linux) | - |
| C5 | DXVK path and name from the program's folder (`d3d9.c:560-566`), `stage_libs.sh` for macOS names and `install_name_tool` | `rt/d3d9/d3d9.c`, `scripts/` | small | Linux (dladdr form) | graphics team's DXVK result |
| C6 | `display.c` adapter ids on macOS (or the same AMD identity as DXVK); `port_gfx.c` `/proc` and `clock_nanosleep` through S2 | `src/winapi_client/display.c`, `src/port/port_gfx.c` | small | Linux | S2 |
| C7 | Test aids (`port_input.c` pictures, `environ`) guarded off on macOS | `src/port/port_input.c` | small | - | - |
| C8 | Mac: x86-64 SDL3 and MoltenVK (not Homebrew arm64), build, link, first window, then the menu | Mac script | - | Mac only | C1-C7, graphics |

### F.3 Questions only the Mac can answer

1. Does `ld` (ld-27200) link a dylib with undefined weak references between our objects, with and without
   `-U`? Does it have any wrap option (`man ld`)? Is `-ldl` accepted?
2. Do `section$start$__DATA$api_names` / `section$end$__DATA$api_names` resolve in a dylib built from many objects?
3. Link time and memory for 84 MB and 107 MB of code in one dylib; dyld load time with 80,000+ exported symbols;
   first-launch translation time; size added to Rosetta's cache.
4. Compile time per generated file with Apple clang `-O1`, with and without `-frounding-math`; do the toolkit's
   self-tests pass with Apple clang?
5. Does a stub segment up to 0xFFFF0000 (for `arena_high`) work under Rosetta, and where do the program dylib and
   Rosetta's runtime land then?
6. Does `madvise(MADV_ZERO)` zero a piece in the range under Rosetta, and at what cost against `MAP_FIXED`?
7. Which signal does a touch of a `PROT_NONE` page in the range raise (SIGBUS or SIGSEGV), and does the handler
   get an x86 context with `__ss.__rip` set? Does `ITIMER_PROF` fire for translated threads?
8. Is `SIGUSR1` free (not used by SDL, MoltenVK, Rosetta, the Objective-C runtime)?
9. `ulimit -n` (soft and hard) in the owner's Terminal and from Finder; `sysctl kern.maxfilesperproc`.
10. Does `MSG_NOSIGNAL` on `sendmsg` suppress SIGPIPE, or is `SO_NOSIGPIPE` needed?
11. Wake-up precision of `nanosleep` to an absolute target for 1 ms and 16.7 ms waits under Rosetta.
12. Cost of `__thread` access from the dylib under Rosetta, and of an uncontended recursive pthread mutex
    (critical sections), against Linux.
13. SDL3 on the Mac: video start from the stub's main thread; `SDL_SetWindowSize` from another thread (crash or
    warning); relative mouse mode and the mouse rectangle (any permission prompt); pixel density and the full-screen
    Space; key repeat with `SDL_HINT_MAC_PRESS_AND_HOLD`; Core Audio device rate and chunk size.
14. Which of the game's bound keys reach the game on the MacBook keyboard (F5, F9 with and without Fn; Help as
    Insert; Control+arrows; Command keys) and which the system takes.
15. Does DXVK create or recreate the Vulkan surface on any thread other than the one that called CreateDevice?

---

## What was not looked at

- `rt/win32/dsound.c`, `dinput.c`, `user32*.c`, `gdi32.c`, `storage.c`, `advapi32.c` in full: only searched by
  name. They had no hit beyond those listed (dsound: `pwrite` only).
- The generated C beyond `gen/funcs.h`, `funcs_weak.h`, `stubs.c`, `table.c` heads; `gen/x87_special.c`.
- `d3d9gen/d3d9_gen.c` and DXVK's own sources and build (graphics team).
- The translator (`toolkit/translator/*.py`) for macOS-specific output (for example symbol names: Mach-O adds a
  leading underscore, which matters only to asm labels; grep found no asm label in our code).
- The server's older toolkit copy, the x87 stack rule's effect on generated code, rounds still in progress.
- The exact count of undefined weak imports: the figure 110 is from a text match of API macro names, not from
  `nm` (not run during the quiet period).
- Nothing was compiled; every "small" size is a reading estimate.
