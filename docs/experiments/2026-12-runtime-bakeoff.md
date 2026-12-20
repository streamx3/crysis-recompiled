# Experiment 2026-12: runtime bake-off (AntiStatic against pcrecomp)

Two static-recompilation toolkits ran the same two small trials on this machine on 2026-12-20: the game's
own `ijl15.dll`, and Wine's C runtime `msvcr80.dll`. AntiStatic also translated 16 game modules in one run,
and the function discovery of the two lifters was compared on the same modules. An independent verifier
re-ran every trial from clean copies. Where the verifier's numbers differ from the first pass, the
verifier's are used here and marked.

The host-side code (harnesses, loaders, stubs, shims, build and test scripts, toolkit patches as diffs) is
in `experiments/runtime-bakeoff/` with a README that says how to reproduce each trial. The sandbox and the
test-JPEG generator are in `scripts/bakeoff/`, the discovery comparison in `scripts/compare/`, the API
matchers in `scripts/analysis/`. Generated C, outputs and logs are not published.

## 1. Question and method

Question: which existing runtime gets a lifted 32-bit Windows DLL of this game running natively on Linux
x86-64 with less work and fewer wrong results, and what does each still lack for the game?

| Item | AntiStatic | pcrecomp |
|---|---|---|
| Project | AntiStatic-Recomp-Toolkit | pcrecomp |
| Commit | `d25ba47b3aed5440857643c29218168aae4fb567` (v0.2.65) | `5c61db4c98cded9c79acb5ff98dea9b907527f4b` |
| Licence | Unlicense | MIT |
| Lifter | translator/recomp.py (Python, capstone) | tools/disasm/disasm32.py + tools/lift drive32 (Python, capstone, pefile) |
| Runtime used | runtime/win32 + runtime/cpu, headless (SDL3 file replaced by a stub) | runtime/win32hle, headless (4 SDL2 files replaced by stubs), "based" memory mode |
| Program | 64-bit Linux, gcc 13.3.0, `-O1` (toolkit's stub-game flags) | 64-bit Linux, gcc 13.3.0, generated C `-O0` (toolkit's cmake default), runtime `-O1` |

The two trials, the same for both runtimes:

1. **ijl15.dll** (Intel JPEG Library 1.5, 372,736 bytes, shipped with the game): lift it, load it with the
   runtime's own loader, run its DllMain, call ijlGetLibVersion, and decode 6 JPEGs with
   ijlInit / ijlRead(READPARAMS) / ijlRead(READWHOLEIMAGE) / ijlFree, 20 times each. Five JPEGs are
   synthetic (`scripts/bakeoff/make_test_jpegs.py`), one is the game's 128x128 dialog logo. Pass: return
   codes 0, right dimensions, and mean absolute difference <= 2.0 and maximum <= 24 against PIL's decode.
2. **Wine's msvcr80.dll** (1,097,649 bytes, mingw-built, from Proton Experimental): lift it, run its DllMain,
   and run 20 C-runtime tests T01..T20 whose expected values come from glibc at run time.

Rules for both runtimes:

- Every build, test run, toolkit Python run and compile of generated code ran inside `scripts/bakeoff/sbx.sh`
  (bubblewrap): no network, read-only file system, /home and other drives hidden, only the bake-off folder
  writable, cleared environment. This is as the engineers recorded it: several scripts do not call the
  sandbox themselves and rely on being started through it; the verifier found no trace of an unsandboxed
  run but could not prove how they were started (section 9), and it ran `ldd` outside the sandbox itself.
- The toolkit checkouts stayed unchanged (`git status` empty before and after, checked by the verifier).
  Changes to toolkit files were allowed only as patched copies, kept as diffs.
- No downloads. The original DLLs were not run under Wine or Windows for a byte comparison.
- Thresholds and the ijl call sequence were fixed in advance and not changed.
- Each trial had a 100-minute time box; the four trials took about 15 to 27 minutes each by `date`.

Not checked by anyone: whether the lifted ijl15 output equals the original DLL's output on Windows.

## 2. Security review of AntiStatic before running it

Before any AntiStatic code ran, two read-only audits of the checkout at `d25ba47` were made; nothing in it
was executed, imported or built for them.

| Scope | How it was read | Result |
|---|---|---|
| Python and shell (translator/, tools/, tests/, docs/, .git metadata) | small and medium files read in full; a read-only AST pass (file text parsed, not imported) listed every call and top-level statement of the big translator modules; greps for risky names | nothing harmful; no network use; no eval, pickle, ctypes or code decoded from blobs; no active git hooks, no workflows |
| C runtime (runtime/cpu, win32, rewrite, music, win; grep over d3d7/8/9, vk9, third_party) | 16 files read in full, large files grep-only with reads around hits | no malicious code; no host socket is ever opened; no system/popen/exec in the Linux build; guest paths cannot leave the user/game folders by string tricks |

Things a user may not expect, from the two audits:

- recomp.py runs the build-config file as Python, before any SHA-256 check. Only configs we wrote were used.
- `tests/selftest/run.py` writes into the toolkit tree (`build/selftest`) and builds and runs a native
  binary. The self-test was therefore run from a copy of the toolkit.
- `tests/selftest/import_pcrecomp.py` executes code from another checkout; not used.
- Without `--user`, the runtime writes to `$HOME/.local/share/<port slug>`; `GetUserNameA/W` passes the host
  user name to the program; the RLIMIT_NOFILE soft limit is raised; opens follow symlinks that already
  exist inside the user or game folder.
- Not read in full: dinput.c, dsound.c, user32.c, vk.c, d3d.c, ddraw.c, vk_d3d9.c, the vendored audio code
  and most shader headers (grep only; one SPIR-V header was checked).

Verdict: no harmful code found in the parts read; run only inside the sandbox. The verifier later found no
trace of the toolkits outside the bake-off folder (no `~/.cache/antistatic`, no port folders under
`~/.local/share`).

pcrecomp had been used before (lift experiment of the baseline report). No separate audit of it was part of
this bake-off; it ran in the same sandbox.

## 3. What each runtime needs for this game

From two read-only maps of each toolkit onto the 32-bit headless server (15 modules, 229 Windows API
functions seen in a relay trace of one boot and map load; see section 5 of the baseline report). Nothing
was run for these maps.

| Topic | AntiStatic (d25ba47) | pcrecomp win32hle (5c61db4) |
|---|---|---|
| C runtime (225 msvcr80 and 15 msvcp80 names imported by name; 98 of them called) | none; only `_setjmp`, `_setjmp3`, `longjmp`. Translating the real CRT DLL as one more module is the toolkit's documented practice | none. Its eh32.c expects the program's CRT DLL to be lifted with it |
| CRT data imports (`__argc`, `__argv`, `__initenv`, `_adjust_fdiv`, `_HUGE`) | with no translated provider the IAT slot gets an unmapped thunk address | the binder writes a shim address in an unmapped range |
| Loader | maps all modules as one program, resolves imports between translated modules, runs DllMains in order (`load='start'`); a LoadLibrary'd DLL gets no static TLS and its static dependencies are not attached | no loader for lifted DLLs on Linux: LoadLibraryA maps a copy whose code never runs, GetProcAddress gives no answer, DllMain is never called; the multi-module loader is Windows-only |
| Threads | host pthreads, guest threads run in parallel; kernel objects under one process lock; `lock add/inc/dec/or/and/sub` emitted as plain, non-atomic read-modify-writes | pthreads with one global machine lock: one guest thread runs at a time; XMM registers and MXCSR not saved when the lock changes hands; GetSystemInfo reports 1 processor |
| TEB | no PEB pointer at fs:[0x30] | no PEB at fs:[0x30], no ClientId, no LastErrorValue slot |
| Memory model | identity mapping; one arena from the port's start address up to 0x74000000 (about 1.8 GB) | "based": one 4 GB block on a 64-bit host; "anywhere" allocations below 0x7F000000 by default |
| Exceptions | RaiseException walks fs:[0] and calls the handlers; matching and unwinding are left to a translated CRT; hardware faults are fatal | no SEH: RaiseException ends the run (except thread naming), RtlUnwind does nothing; MSVC C++ EH through eh32.c, not registered by the default host; hardware faults not modelled |
| Sockets | Winsock stand-ins by ordinal only, fail on purpose, and do not bind to CryNetwork's by-name imports | Winsock 1.1 on BSD sockets (socket, bind, sendto, recvfrom, select, ...); recv/recvfrom always non-blocking |
| I/O completion ports (CryNetwork's receive path) | missing; DeviceIoControl always fails | missing (CreateIoCompletionPort, Get/PostQueuedCompletionStatus, overlapped WSARecvFrom) |
| Command line | fixed at compile time in port.h | set by the host (`hle_set_command_line`) |
| Window/sound dependency for a headless build | one file (win.c, SDL3) to replace | four files (SDL2) to replace |
| 229 traced functions | 88 defined under the exact name, 92 with ws2_32/wsock32 and ntdll/kernel32 aliases, 137 missing | 82 implemented, 13 constant-return stubs, 134 missing |
| Missing besides the 98 CRT functions | 39 (all 16 ws2_32, IOCP, FlsAlloc, Encode/DecodePointer, GlobalMemoryStatusEx, SignalObjectAndWait, SHGetFolderPathA, setsockopt, ...) | 36 (IOCP, WSARecvFrom, getaddrinfo, FlsAlloc, six ntdll Rtl* names, advapi32 security calls, ...) |

The 229-function counts come from `scripts/analysis/antistatic_match.py` and `pcrecomp_match.py`; their
rules are in the script headers. They differ from the counts in section 5 of the baseline report
(AntiStatic 103, pcrecomp 99), which used other matching rules. The two sets of rules were not reconciled.

Both maps put the missing C runtime first. Trial 2 tests the route both toolkits point to: lift a CRT DLL.

## 4. Trial 1: ijl15.dll

Both runtimes loaded the lifted DLL with their own loader. DllMain(PROCESS_ATTACH) returned 1 and the DLL's
own CRT start-up ran (GetVersion, HeapCreate, TlsAlloc, std handles, code pages). ijlGetLibVersion returned
1.5.4 ("ijl15l.lib", internal 1,5,4,36, Sep 15 2000) on both. All 6 files decoded with both ijlRead calls
returning 0 and the right dimensions. Every one of the 20 decodes of a file gave the same bytes.

Result on both runtimes: **5 pass, 3 fail** (verifier: confirmed with identical numbers).

| File | Size, sampling | Mean / max abs. difference vs PIL | Output SHA-256 (both runtimes) | Result |
|---|---|---|---|---|
| g1 (game dialog logo) | 128x128, 4:4:4 | 0.2344 / 3 | f7c342b9... | pass |
| t1 | 640x480, 4:2:0 | 4.2413 / 101 | a1a40ff6... | fail |
| t2 | 320x240, 4:4:4 | 0.4125 / 3 | 6f6ab5a1... | pass |
| t3 | 123x77, 4:2:2 | 4.1441 / 91 | b31b5eda... | fail |
| t4 | 256x256, gray | 0.0154 / 1 | 4a7a373d... | pass |
| t5 | 1024x768, 4:2:0 | 3.6938 / 102 | 00081712... | fail |

The total counts 8 checks: the 6 decodes in the table (3 pass, 3 fail) plus DllMain and ijlGetLibVersion,
which passed on both.

**Cross-check.** The two lifters and runtimes are independent, and their outputs are byte-identical on all 6
files (verifier's own comparison script). pcrecomp at `-O2` gives the same bytes as at `-O0`. Neither
program links a JPEG library (only libc, libm, libz); the decoding runs in lifted code (AntiStatic: 126
translated functions entered in a diagnostic build; pcrecomp: no per-function counter, API trace only).

**Why 3 files are over the tolerance.** They are the three chroma-subsampled files. PIL (libjpeg) upsamples
chroma with the "fancy" triangle filter; IJL 1.5 replicates chroma samples (a box filter). Evidence:

- Verifier, luma/chroma split: on t1, t3, t5 the luma error is small (mean 0.63-0.67) and the Cb error large
  (mean 3.9-4.7); the 4:4:4 and gray files match.
- AntiStatic engineer: an independent box-upsampling decoder written for the trial (`boxref.py`) differs
  from PIL by the same amount (mean 3.7-4.2, max 90-102); the lifted ijl15 against it: mean 0.60-0.63.
- pcrecomp engineer: libjpeg with fancy upsampling off; the lifted ijl15 against it: mean 0.41, max 3 on
  each of t1, t3, t5.
- The verifier did not re-run the boxref or libjpeg comparisons: "box filter" is plausible, not proven by
  the verifier.

**Speed** of the ijlRead(READWHOLEIMAGE) call, median ms. Verifier: median of 3 runs, taken while a Proton
game run and a 9-minute lift ran on the same machine, so biased upward. First pass: median of 20
repetitions in the engineers' last runs, also on a shared machine.

| Build | g1 | t1 | t2 | t3 | t4 | t5 | Source |
|---|---|---|---|---|---|---|---|
| AntiStatic, generated C and runtime `-O1` | 1.09 | 4.98 | 3.25 | 0.22 | 0.91 | 10.32 | verifier |
| AntiStatic, same | 2.28 | 9.88 | 6.52 | 0.44 | 1.80 | 10.04 | first pass |
| pcrecomp, generated C `-O0`, runtime `-O1` | 16.8 | 55.8 | 32.9 | 2.55 | 9.06 | 125.4 | verifier |
| pcrecomp, same | 20.2 | 61.9 | 37.9 | 4.0 | 13.6 | 137.6 | first pass |
| pcrecomp, both `-O2` | 4.33 | 16.94 | 10.76 | 0.79 | 3.50 | 37.45 | verifier |
| pcrecomp, both `-O2` | 3.9 | 15.7 | 10.1 | 0.68 | 3.1 | 33.6 | first pass |

Verifier's summary: AntiStatic decodes about 11-12 times faster at each toolkit's default flags and about
3.5 times faster than pcrecomp at `-O2`. The engineers saw run-to-run variation of up to 2x (AntiStatic) and
up to 30% (pcrecomp).

**Lifter numbers.** AntiStatic: 676 functions, 84,807 instructions (verifier; the first pass reported
82,511), 0 errors, 0 warnings, translate about 6 s, clean build about 11 s. pcrecomp: 3,120 dispatch entries
(655 bodies, 2,465 alias stubs), 0 lift errors; discovery 82 s and 581 MB in the earlier 15-module batch
(6 jobs in parallel); build about 60 s at `-O0`.

**Untranslated instructions and what happens when they are reached.**

| | AntiStatic | pcrecomp |
|---|---|---|
| Untranslated instructions in ijl15 | none | 485 sites: pmaddwd 128, paddsw 100, pmulhw 64, psubsw 60, pshufw 53, packssdw 32, pmullw 32, packuswb 16 (MMX and SSE2-integer forms) |
| Other gaps | 3 register-indirect jumps not translated as switches, without a warning; one is reached in every ijlRead and was fatal ("code the translator did not find as a function") until 18 extra entry points were added in the build config | none found |
| Reached in the default run | n/a | 0 sites |
| What a reached gap does | the run stops with a fatal message naming the address | nothing: an untranslated instruction is an empty statement, the program continues with wrong data |

The library picks its code path from the registry value `USECPU`; with the value absent (the default, also on
Windows) it takes its plain C path and never executes `cpuid`. Forcing the SIMD paths through the runtimes'
registry stores (verifier: confirmed):

| USECPU | AntiStatic | pcrecomp |
|---|---|---|
| 3, 4 (MMX) | correct, byte-identical to 5 and 6 | correct (g1 mean 0.27, max 3), 0 sites hit |
| 5 (the value the library's CPU detection picks for a Pentium III) | correct; mean 0.27-4.26 against PIL | 42 untranslated sites hit (1.35 million times); mean 42-84, max 255; ijlRead still returns IJL_OK |
| 6 (SSE2) | correct, byte-identical to 5 | 118 untranslated sites hit; output garbage; ijlRead still returns IJL_OK |

Timing of the forced MMX path on AntiStatic: the first pass reported t5 4.56 ms; the verifier measured
8.51 ms (refuted; plain C t5 was 10.3 ms in the same set, so MMX was about 20% faster there).

Windows functions written for this trial: none on either runtime. The DLL imports 59 KERNEL32 functions;
both runtimes have all 59. Called: 31 distinct (AntiStatic count) and 35 distinct (pcrecomp count,
attach + decodes + detach), some through GetProcAddress. pcrecomp's harness has 3 argument-logging
wrappers that pass every call on to win32hle.

## 5. Trial 2: lifted Wine msvcr80.dll

Both lifted CRTs ran their own DllMain (Wine's CRT start-up: heap, TLS, locks, locale, std handles,
command line) to a return value of 1 and passed the same tests. Verifier: confirmed, from clean lifts and
builds.

| Test | What it checks | AntiStatic | pcrecomp |
|---|---|---|---|
| T01 | strlen | pass | pass |
| T02 | atoi | pass | pass |
| T03 | _stricmp, strcmp signs | pass | pass |
| T04 | memcpy + memcmp, 4 KB | pass | pass |
| T05 | memset, overlapping memmove | pass | pass |
| T06 | malloc, realloc, _msize, free | pass | pass |
| T07 | 10,000 malloc/free of 1..65,536 bytes | pass | pass |
| T08 | sprintf integers and strings | pass | pass |
| T09 | sprintf floats | pass (after normalising the 3-digit exponent) | pass (same normalisation) |
| T10 | atof, strtod, bitwise | pass | pass |
| T11 | qsort with a guest comparator | pass (hand-written x86 comparator in the placeholder program) | pass (the DLL's own wcscmp on values below 65,536) |
| T12 | fopen/fwrite/fread 64 KB | pass | pass |
| T13 | fprintf float + string, text mode | pass | pass |
| T14 | _findfirst64/_findnext64/_findclose | pass | pass |
| T15 | _time64, _ftime64, clock | pass | pass |
| T16 | sin/cos/sqrt/pow/floor/fmod, 48 values | pass with the patched lifter (0 values beyond 1 ulp) | pass with the patched lifter (all bit-identical to glibc) |
| T16, toolkit as shipped | | stops: fatal "instruction ... not translated: fisttp" in pow | fails silently: 7 pow values wrong, pow(2,10) = 1 |
| T17 | setlocale("C"), ctype over 0..255 | pass | pass |
| T18 | _beginthread | pass | pass |
| T19 | strtok, strstr, strncpy, _snprintf, _vsnprintf, _itoa | pass | pass |
| T20 | C++ throw and catch | not run (needs guest C++ code with EH tables) | not run (same) |
| **Total** | | **19 pass, 0 fail, 1 not run** | **19 pass, 0 fail, 1 not run** |

**Lifter cost.**

| | AntiStatic | pcrecomp |
|---|---|---|
| Function discovery + translation | 20.9 s, 467 MB (one run) | discovery (disasm32) 9 min 05 s, 6.92 GB peak; verifier's fresh run 8 min 43 s; lift 13.2 s, 96 MB (patched re-lift 23.8 s) |
| Functions | 2,114 | 9,976 entries: 3,014 bodies + 6,962 alias stubs |
| Instructions | 359,254 translated, 119,051 distinct addresses (about 3x duplication from overlapping entries) | 160,867 instruction lines, 130,901 distinct addresses |
| Errors | 4 discovery errors, 4 warnings (ud2) | 0 errors, 9 "no terminator" |
| Generated C | 1,066,312 lines in 35 files, 39 MB; all compile at `-O1` | 25 units + dispatch + recomp_part.c, 18.6 MB; 26 of 27 compile (recomp_part.c is MSVC-only, as for every module) |
| Clean build | 39 s (translate + compile + link, 6 jobs) | about 60 s |
| Untranslated as shipped | 9 sites: fisttp 2, movddup 3, ud2 4 | 11 sites: fisttp 2, movddup 3, ud2 4, fnstenv 1, fldenv 1 |

The lifted CRT is GCC-built. The function table in the Wine build allowed a ground-truth check for pcrecomp:
of 1,785 function symbols in .text, 1,719 were lifted as bodies, 18 as alias stubs, 48 were never found (none
exported); every export was lifted.

**Patches needed.** Both toolkits needed the same two additions, as patched copies (diffs in
`experiments/runtime-bakeoff/*/crt/patches/`; verifier: the diffs are complete and exact):

| | AntiStatic | pcrecomp |
|---|---|---|
| fisttp m16/m32/m64 (SSE3 x87 store, used by Wine's pow) | translator/codegen.py | tools/lift/lift32.py |
| movddup (SSE3, 3 sites, not reached by the tests) | translator/simd.py | tools/lift/lift32_sse.py |
| Other changes | 1,483 `CODE_PATCHES` in the build config turn GCC padding into same-length NOPs (a documented toolkit option, not a file change; without them 115 pointer-found candidates were rejected; tests reportedly also pass without them, not checked by the verifier); 2 link-time `--wrap` fixes (PEB/TEB fields; statically initialised critical sections) | the lift driver loads the patched copies first (`LIFT_OVERRIDE`); CreateThread and ExitThread replaced so new threads get the TEB fields |

**Windows functions each side had to add** (verifier: counted from the shim sources; "reached" from call
traces over T01..T19):

| | AntiStatic | pcrecomp |
|---|---|---|
| Written | 23 | 50 |
| Reached | 10: 9 during DllMain (`__wine_dbg_header`, `__wine_dbg_strdup`, InitializeCriticalSectionEx, GetUserDefaultLocaleName, LocaleNameToLCID, IsBadStringPtrA/W, NtQuerySystemTime, GetEnvironmentStringsA) + RtlTimeToSecondsSince1970 for T15 | 20: 13 for DllMain (InitializeCriticalSectionEx, IsBadStringPtrA/W, `__wine_dbg_header/strdup`, NtQuerySystemTime, GetCommandLineW, GetModuleFileNameW, GetVersionExW, LocaleNameToLCID, GetUserDefaultLocaleName, GetStringTypeW, LCMapStringW) + 7 for the tests (CreateFileW, FindFirstFileW, FindNextFileW, RtlTimeToSecondsSince1970, SetEnvironmentVariableW, CreateThread, ExitThread) |
| Runtime fixes outside the import table | PEB/TEB fields (29 lines), static critical sections (42 lines) | PEB/TEB fill (12 lines) |
| Imports the DLL needs from the runtime | 143 (kernel32 131, ntdll 12); 12 still missing and fatal if reached | 143; 19 still missing (bound to an abort stub), none called |

Both runtimes' harnesses needed workarounds for their call interface: AntiStatic's guest callbacks must be
translated code (an unknown address is fatal), so two small guest functions were hand-written into the
placeholder program; pcrecomp's `hle_call_guest` returns only eax and resets the x87 stack, so the harness
has its own variant for double and 64-bit results.

**Host code** (verifier, `wc -l`):

| | Harness | Shims / runtime fixes | Loader glue | Headless stubs | Other | Total |
|---|---|---|---|---|---|---|
| AntiStatic ijl | 217 | 0 | 93 | 50 | port.h 11 | 371 |
| AntiStatic crt | 587 | 254 + 71 | 93 | 50 | port.h 11 | 1,066 (first pass: about 1,100) |
| pcrecomp ijl | 249 | 0 | 134 | 32 | instrument_unimpl.py 34 | 449 |
| pcrecomp crt | 584 | 674 | 134 | 32 | instrument_unimpl.py 34 | 1,458 |

**Call overhead** (ns per call or per malloc+free pair; host glibc for comparison: strlen 1.5-2.0 ns,
malloc+free 7.7-9.5 ns):

| | strlen, 64 bytes | malloc+free, 16..271 bytes | trivial guest call | Source |
|---|---|---|---|---|
| AntiStatic `-O1` | 47.9 | 99.1 | 14.7 | verifier, median of 3, loaded machine |
| AntiStatic `-O1` | 36.3 | 83.4 | 12.2 | first pass, median of 5 |
| pcrecomp generated C `-O0` | 238.7 | 226.8 | 67.2 | verifier, median of 3 (its first run: 183.0 / 175.0 / 51.5) |
| pcrecomp generated C `-O0` | 183-234 | 174-226 | 51-61 | first pass, 3 runs |
| pcrecomp `-O2` | 116-127 | 145-168 | 47-52 | first pass only (not re-run by the verifier) |

Verifier: pcrecomp's per-call cost is about 4-5 times AntiStatic's. In pcrecomp most of a host-to-guest call
is the runtime entry, a binary search in the dispatch table and the register save/restore; in AntiStatic
about 12 ns of each call is `guest_call` itself.

**Data exports.** Both lifted CRTs export real variables, so a game module's data imports (`__argc`,
`__argv`, `_HUGE`, `_adjust_fdiv`, ...) bind to guest memory that the CRT's own DllMain filled (pcrecomp:
checked at run time; AntiStatic: by reading the code path). All 309 distinct msvcr80 names imported by the
game's Bin32 modules are exported by Wine's msvcr80. Wine's msvcr80 has image base 0x10000000, the same as
IntelLaptopGaming.dll, so one of them needs another base.

**Exceptions** (code reading plus one diagnostic, no test). AntiStatic: a C++ throw through the lifted
`_CxxThrowException` reached the runtime's dispatcher (expected "nothing catches" fatal); the catch
continuation and `__except` entry in Wine's code are frame-switching jumps the translator did not mark, so
they would need `NONLOCAL_JUMPS` entries. pcrecomp: win32hle has no dispatcher, so the lifted CRT's EH code
never runs; a throw ends the process; throws would have to be routed to win32hle's own eh32 interpreter.
Lifted longjmp does not work on either runtime as built.

## 6. Bulk translation of 16 modules with AntiStatic

One AntiStatic run translated the 15 headless-server modules plus CryInput.dll, with no config changes
(no extra entries, no jump tables). Next to it, the earlier pcrecomp lift of the 15 server modules (no
CryInput), run as 15 separate jobs, 6 at a time.

| | AntiStatic, 16 modules, one run | pcrecomp, 15 modules, 15 jobs |
|---|---|---|
| Wall time | 6 min 06.8 s (discovery 118.0 s, code generation 357.2 s), single-threaded | discovery 1,867.7 s and lift 508.5 s summed over the jobs (longest single discovery: CryPhysics 455.9 s), measured under 6-way contention |
| Peak memory | 7,471,352 KB (7.1 GiB) | largest discovery 2,313.7 MB (CryPhysics); largest lift 234.8 MB |
| Functions | 53,154 (52,768 without CryInput) | 84,306 dispatch entries: 56,966 bodies + 27,340 alias stubs |
| Instructions | 4,265,378, counted per function | 4,544,181 instruction lines |
| Errors | 26 discovery errors (real 16-bit flag and segment-register code), 0 crashes | 0 lift errors, 0 crashes |
| Generated C | 401 files, 394.5 MB; code files 392.4 MB, 12.37 million lines | 249 units, 465.9 MB |
| Compile | `-fsyntax-only` 401/401 (49 s); real `-O1` compile 401/401, 0 errors, 239 s on 6 jobs, max 503 MB per gcc | `-fsyntax-only` 234 pass, 15 fail (recomp_part.c in each module, MSVC-only) |
| Untranslated instructions | 244: pause 223, `mov m16, ss/cs/fs/gs` 20 (5 functions), smsw 1; each is a run-time stop if reached | 779 markers: ijl15 485 (MMX/SSE2 integer), pause 182 in CryPhysics plus 41 elsewhere, CryRenderNULL 3DNow! 59 and fnstenv/fldenv 4, IntelLaptopGaming fnstenv/fldenv 4, smsw 1, insb 2, cli 1; each is a silent no-op if reached |
| Linked or run | no | no |

AntiStatic's self-test (from a copy of the toolkit): 55 of 55 own cases matched on 200 random inputs each,
and 419 of 419 imported pcrecomp cases; 21.4 s (verifier: log checked, not re-run).

Per module (functions; untranslated instructions):

| Module | AntiStatic | pcrecomp entries (bodies) | AntiStatic untranslated | pcrecomp untranslated |
|---|---|---|---|---|
| CrysisHeadlessServer.exe | 331 | 492 (343) | 4 | 0 |
| CrySystem.dll | 6,916 | 11,944 (7,457) | 16 | 12 |
| CryGame.dll | 8,413 | 11,628 (8,759) | 3 | 3 |
| CryAction.dll | 9,875 | 13,144 (10,319) | 3 | 4 |
| CryNetwork.dll | 5,823 | 7,588 (6,020) | 3 | 3 |
| CryRenderNULL.dll | 3,132 | 5,947 (4,370) | 13 | 65 |
| CryPhysics.dll | 1,387 | 3,833 (1,540) | 181 | 182 |
| CryFont.dll | 1,053 | 2,023 (1,588) | 1 | 1 |
| CryAISystem.dll | 4,301 | 8,108 (4,332) | 3 | 3 |
| CryAnimation.dll | 3,168 | 4,405 (3,340) | 5 | 6 |
| Cry3DEngine.dll | 3,498 | 5,623 (3,683) | 5 | 5 |
| CryScriptSystem.dll | 1,687 | 2,705 (1,833) | 3 | 3 |
| CryEntitySystem.dll | 1,980 | 2,843 (2,174) | 3 | 3 |
| IntelLaptopGaming.dll | 561 | 903 (553) | 0 | 4 |
| ijl15.dll | 643 | 3,120 (655) | 0 | 485 |
| CryInput.dll | 386 | not in this batch | 1 | - |

Other AntiStatic observations: 725 `lock add` and 222 `lock cmpxchg` among the translated instructions
(658 and 181 in CryPhysics); by the map, `lock add` is emitted non-atomically (not checked in the generated
C). 11 DLLs' gs-failure/context-capture routines were rejected as candidates and not translated. The one
CPU-detection function in CrySystem would stop at `smsw` if it runs; whether it runs at start-up was not
checked. The verifier recounted the function, instruction, file, byte, line and untranslated-instruction
counts in the AntiStatic column of the first table and found them equal, checked the compile logs, and
compiled 10 random files itself (10/10); it did not re-run the translation, so wall time, peak memory and
compile times are the first pass's.

## 7. Function discovery compared

Script: `scripts/compare/` (project-written Python with capstone and pefile; no toolkit code ran). A is pcrecomp,
B is AntiStatic; the 15 server modules; CryInput separately. A "reachability closure" was built
independently of both lifters: roots are the entry point, the exports and every relocated pointer in a data
section; edges are direct calls and jumps and relocated immediates, including switch tables.

| Measure (15 server modules) | A (pcrecomp) | B (AntiStatic) |
|---|---|---|
| Distinct instruction addresses | 4,485,572 | 4,248,952 (29 not in A) |
| .text bytes covered (of 16,546,455) | 14,905,709 (90.1%) | 14,084,059 (85.1%) |
| Bytes covered only by this lifter | 821,750 | 100 (SEH handler blocks) |
| ... of these not reachable by the closure | 815,928 (99.3%) | 0 |
| Entries only in this lifter | 4,337 | 139 (76 of them are A alias stubs) |
| Entries judged junk (data or misaligned decode) | 59 | 0 |
| Bytes covered by neither (not padding) | 1,168,003 | |
| Clean-decoding code missed by both, no reference of any kind | 657,603 bytes (about 0.66 MB) | |

Classes of A's 4,337 extra entries (heuristic rules in the script): 2,774 called directly or otherwise
referenced, mostly only from other unreachable code; 478 switch arms and labels made into bodies; 59 junk;
1,026 coherent functions with no reference at all.

CryInput: A covers 98.8% of .text, B 25.8%; 94,736 of A's 99,128 extra bytes are unreachable. A lifted a
4,096-byte data table as a 1,024-instruction function; B rejected it. B has an SEH `__except` block that A
did not lift. Neither lifted an unreferenced two-instruction function.

What each misses that is reachable: B misses each DLL's `__report_gsfailure` (266 bytes, in 11 DLLs,
rejected because of its segment-register stores) and about 0.4 KB of CRT code in CryRenderNULL; A misses a
few SEH `__except` blocks.

Untranslated instructions found by this comparison: A's ijl15 markers (485) are real, reachable and
translated by B; `pause` is real and missing in both; A's 3DNow! code in CryRenderNULL is real but
unreachable; A's `insb` and `cli` markers come from misaligned decodes inside unreachable bodies.

Verdict of the comparison, in short: for reachable code the two are essentially equal (B slightly cleaner,
A slightly more complete on crash-path CRT routines); A found much more real code in total, nearly all of it
unreachable, and produced more junk; both miss the same unreferenced code. Confidence stated by the
comparison: high for the set, byte and untranslated counts (they match both lifters' own totals) and for
"B's coverage equals reachable code"; medium for the per-entry classes (heuristics, about 40 entries checked
by hand). Limits: the closure cannot see addresses computed at run time; the exe has no relocations, so its
"unreachable" numbers mean nothing; an SEH scope-table root makes a whole parent body count as reachable.

## 8. Problems found in each toolkit

AntiStatic (d25ba47):

- The translator needs an .exe in MODULES (undocumented; a DLL-only build stops with StopIteration).
- `jmp reg` through a table is not recognised as a switch; JUMP_TABLES applies only to `jmp [mem]`; no warning; the run dies at the first unknown target.
- discover.py rejects any instruction with a `cs:` memory operand, including GCC's alignment padding; 115 candidate functions were rejected in Wine's msvcr80.
- No fisttp memory forms and no movddup (SSE3).
- `pause` has no translation (223 sites in the game modules), nor `mov m16, sreg` (20) or `smsw` (1).
- The frame-switch detector misses the `lea ebp` form, and longjmp detection looks only inside a function named longjmp.
- `lock inc/dec` (and, by the map, `lock add/or/and/sub`) are translated as non-atomic read-modify-writes.
- `cpu_new` writes no PEB pointer (TEB+0x30) and no process id (TEB+0x20).
- The runtime refuses statically initialised critical sections, which Windows allows.
- Overlapping function entries duplicate code: 119,051 distinct instructions became 290,000-359,000 translated ones in msvcr80.
- Delay-load descriptors that are not in data directory 13 (Wine's) are not seen as imports.
- Every ijlInit logs two LoadLibrary lines at the always-on log level (noise).
- Translating 16 modules is single-threaded and needs about 7.1 GiB.
- Gaps from the map: no C runtime, ordinal-only Winsock stand-ins, no IOCP, unmapped CRT data-import thunks, fatal hardware faults, compile-time command line.

pcrecomp (5c61db4):

- Untranslated instructions are emitted as empty statements with no run-time trap: wrong results are silent (pow; ijl15 SIMD paths returning IJL_OK with garbage).
- No translation for SSE3 fisttp and movddup, for the MMX/SSE2-integer forms in ijl15 (485 sites), for `pause`, `smsw` and 3DNow!.
- CPUID is a no-op with gcc/clang (`CPUID_impl`): guest registers are left unchanged.
- win32hle has no loader for lifted DLLs: LoadLibraryA never runs their code, DllMain is never called.
- The core win32hle files need symbols from the SDL files, so a headless build needs stubs.
- `win32hle_trace` can only be set from code.
- `recomp_pe_bind` gives the resolver only the bare import name, not the DLL.
- drive32's `recomp_part.c` is MSVC-only and fails with gcc in every module.
- The simulated TIB has no PEB at fs:[0x30], no ClientId and no LastErrorValue; Wine-built code crashed on its inline GetProcessHeap.
- `hle_call_guest` returns only eax and resets the x87 stack, so a host cannot get double or 64-bit results.
- InitializeCriticalSectionEx is missing and DebugInfo is left 0.
- No SEH dispatcher: RaiseException exits, RtlUnwind does nothing.
- A lifted longjmp jumps to an address that is not a dispatch entry; the runtime logs "ICALL: unresolved VA", sets eax = 0 and continues.
- disasm32 took 9 minutes and 6.9 GB for the 1.1 MB GCC-built DLL and made 6,962 branch-target pseudo-functions.
- MultiByteToWideChar/WideCharToMultiByte handle cp1252 only.
- Function discovery lifts some data as code (the CryInput table; jump tables in the exe) and adds much unreachable code.
- Gaps from the map: no C runtime, no IOCP, one global machine lock, XMM/MXCSR not saved on thread hand-over.

Also found, outside the toolkits: our own `scripts/lift/pcrecomp32/coverage.py` crashed on a PE without a
relocation directory (CrysisHeadlessServer.exe); fixed. The sandbox's `--die-with-parent` kills background
jobs started with `nohup ... &`; the workaround is in the experiments README.

## 9. What the verifier confirmed, refuted and could not check

The verifier copied the four harness folders without their build products and re-ran everything in the
sandbox with its own comparison scripts. It found no hard-coded results, unchanged thresholds, lifted code
doing the work, output buffers filled before each decode, and T20 reported as not run by both.

Confirmed (claims.tsv: 42 of 48 rows confirmed, 2 refuted, 4 not checkable):

- ijl on both runtimes: DllMain, version, 5 pass / 3 fail with identical numbers, output hashes, lifted code
  really runs; outputs byte-identical across runtimes and at pcrecomp `-O2`.
- ijl SIMD paths: AntiStatic correct; pcrecomp 42 / 118 untranslated sites hit, garbage output, IJL_OK.
- ijl: 18 extra entries needed on AntiStatic; 485 untranslated sites in pcrecomp's lift, with the reported split.
- ijl speed: AntiStatic default-path medians (the verifier's were faster) and pcrecomp `-O0` / `-O2` medians.
- The chroma-upsampling explanation, as consistent with the evidence (box filter not independently proven).
- crt on both runtimes: 19 / 0 / 1; the shipped toolkits fail T16 (AntiStatic fatal, pcrecomp silent);
  pcrecomp's lift is reproducible (functions.json byte-identical after a fresh 8 min 43 s discovery).
- Windows functions written and reached: AntiStatic 23 / 10, pcrecomp 50 / 20; host code line counts.
- Patches: complete and exact on both sides; the toolkits unchanged before and after.
- Bulk translation: every count, 401 files compiled per the logs, 10/10 random files re-checked.
- Compliance: no network tools, no writes outside the allowed folders from the bake-off, no home traces.

Refuted:

- AntiStatic ijl, forced MMX path, t5 4.56 ms: measured 8.51 ms.
- AntiStatic ijl, "82,511 instructions": the translator reports 84,807 (minor).

Also corrected, though recorded as confirmed in claims.tsv: AntiStatic crt host code "1,100 lines" is 1,066
(about 3% below).

Could not check:

- AntiStatic's msvcr80 statistics with the plain config (1,997 functions, 256 errors) and the claim that the
  tests also pass without the padding CODE_PATCHES (needs the variant config; not re-run).
- pcrecomp CRT `-O2` timings.
- The AntiStatic toolkit copy used for the self-test (not re-diffed).
- The boxref and libjpeg reference decodes.
- How the scripts that rely on being started through the sandbox were actually started (no trace of an
  unsandboxed run found, but not provable).

The verifier recorded two mistakes of its own: an rsync exclude dropped build.sh and src/lift from its
copies (restored; the src trees were then identical), and it ran `ldd` outside the sandbox on the two ijl
binaries (ld.so trace mode; no program code ran). Its timing runs overlapped a Proton game run.

## 10. Open questions

- Does the lifted ijl15 give the same bytes as the original DLL on Windows or under Wine? Not compared.
- Does a C++ throw and catch (T20) work through each lifted CRT, with `NONLOCAL_JUMPS` (AntiStatic) or with
  throws routed to eh32 (pcrecomp)?
- Does Wine's msvcp80 lift as cleanly as msvcr80, and do its imports from msvcr80 bind between lifted modules?
- Do the 15 modules' own DllMains and the exe's CRT start-up run against the lifted CRT on either runtime?
  Neither runtime has linked or run any game module other than ijl15.
- How should `pause` be translated (both toolkits stop or skip it; 181 sites in CryPhysics spin loops)?
- Are the 725 `lock add` sites really non-atomic in AntiStatic's generated C, and does that matter with the
  game's 5 threads? Does pcrecomp's single machine lock cost too much for the game's threads?
- Does CrySystem's CPU-detection function (the `smsw` site) run at start-up?
- What does CryNetwork need from an IOCP implementation on either runtime?
- Can pcrecomp's discovery cost on GCC code (9 minutes, 6.9 GB) be reduced, and does it matter for the
  MSVC-built game modules (largest single discovery 456 s, 2.3 GB)?
- Which matching rules for the 229 traced functions are right (this report's 88-92 / 95 against the baseline
  report's 103 / 99)?
- Is Wine's LGPL msvcr80 acceptable as the CRT for a distributed build, or does the project need its own?

## 11. Decision

Decided on 2026-12-20, after the trials above.

**Base: AntiStatic's translator and runtime**, pinned at `d25ba47`, with the project's changes kept as
numbered diffs against that commit. pcrecomp stays in use as a second opinion on function discovery and as
a source for socket code (MIT).

Reasons, each from a section above:

- A gap that is reached stops the run and names the address. On pcrecomp the same gaps gave wrong results
  with a success code (`pow`, the ijl15 SIMD paths). For a program of 53,000 functions this weighs most.
- Speed: about 11-12 times faster on the JPEG decode at each toolkit's default flags, about 3.5 times at
  pcrecomp's `-O2`; a guest call costs a quarter to a fifth.
- It has what the game's structure needs: one program of many translated DLLs with imports bound between
  them, DllMains run in order, guest threads that run in parallel, and exception dispatch through `fs:[0]`.
  pcrecomp on Linux has no loader for lifted DLLs, one guest thread at a time, and no SEH dispatch.
- Less host code for the same result (23 against 50 added Windows functions for the C runtime trial), and
  discovery with no data lifted as code.

Costs accepted with this choice, all still to be done:

- Translator: atomic `lock` read-modify-writes, `pause`, segment-register stores, `smsw`, register-jump
  switches, SSE3 `fisttp` and `movddup`, Wine's non-local jumps.
- Runtime: real sockets and I/O completion ports, PEB/TEB fields, static critical sections, static TLS for
  DLLs loaded later, the Windows functions listed as missing in section 3, a run-time command line.
- The toolkit is young and has one author. The project keeps its own patched copy and does not depend on
  upstream accepting changes.
- The runtime assumes an x86-64 host: game memory at its original addresses below 2 GB, x87 arithmetic in
  the host's 80-bit `long double`, SSE intrinsics used directly. That is no cost on Linux x86-64. For Apple
  Silicon it means either running the x86-64 build under Rosetta 2 or reworking those three layers; which
  of the two is open, and is measured separately with a host test for the Mac (`scripts/mac/`).

Order of work: Linux first. The first native target is the 32-bit headless server booting and loading a
map; then the client. Apple Silicon comes after the Linux build runs.

What would reopen the decision: translated game modules that cannot be made to run in parallel threads on
this runtime, or a cost of the missing pieces that turns out larger than adding a loader, threads and
exception dispatch to pcrecomp.
