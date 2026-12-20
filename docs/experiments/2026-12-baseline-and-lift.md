# Experiment 2026-12: Proton baseline and first pcrecomp lifts

Two questions: how well does the unmodified game run on Linux through Proton today, and
how far does an existing static recompiler (pcrecomp) get on two of the game's DLLs
without changes to the tool. Results were recounted by an independent verification pass;
where it corrected a number, the corrected number is used here and marked.

The scripts used are in `scripts/` (paths replaced by environment variables; see
`scripts/env.example.sh`). Lifted output, logs and screenshots are not published.

## 1. Setup

| Item | Value |
|---|---|
| Game | Crysis, GOG release, build 6156 (`config/modules.sha256`: 69 .exe/.dll files in Bin32 and Bin64) |
| Proton | Proton Experimental `experimental-11.0-20261209-x86_64` (build 1796831738, Steam app 1493710) |
| Container | Steam Linux Runtime 4.0, platform `steamrt4_platform_4.0.20261110.268882` |
| DXVK | v3.2.1-1-g4e89ac3885be236 (bundled with Proton) |
| GPU | Intel Core Ultra (Meteor Lake) integrated graphics, Mesa 25.2.8 |
| Display mode | 1280x800 windowed (game audio muted) |
| Lifter | pcrecomp commit 5c61db4c98cded9c79acb5ff98dea9b907527f4b, no patches |
| Python packages | capstone 5.0.9 (its `__version__` prints 5.0.7), pefile 2024.8.26, unicorn 2.1.4, lief 1.0.0 |
| Compiler | gcc 13.3.0 (x86-64; no 32-bit glibc headers installed) |

Proton 11.0 stable (app 4628710) and Proton 10/9 could not be downloaded with an anonymous
steamcmd login; Proton Experimental could. The runtime came from repo.steampowered.com
with its SHA-256 checked against the published SHA256SUMS. The game ran from a copy of the
install; the original install was not written to.

## 2. Proton baseline

Island GPU timedemo, 4 runs of 2000 frames each, harness `scripts/baseline/run-bench.sh`.

| Run | Binary, renderer | Shader caches | Level load | Average FPS per timedemo run | Min / max FPS |
|---|---|---|---|---|---|
| A | Bin64, `-dx9` | cold | 30.27 s | 23.76, 41.79, 46.38, 36.40 | 5.69 / 61.93 |
| B | Bin32, `-dx9` | warm (after A) | 15.79 s | 42.34, 55.82, 50.45, 54.32 | 25.15 / 82.83 |
| C | Bin64, `-dx10` | - | not reached | no frame rendered in 8 attempts | - |

A ran on cold DXVK/Mesa shader caches (its first timedemo run especially) and B on warm
ones, so A and B are not directly comparable. A warm re-run of A has not been done.

Run C variants: game.cfg forced to windowed; DXVK `dxgi.maxDeviceMemory=4096` (twice);
`PROTON_USE_XALIA=0`; `PROTON_NO_FSYNC=1`; `PROTON_USE_WINED3D=1`; a window activation
request. In 7 of 8 attempts start-up stopped at input initialisation with a black window;
one got further but rendered no frame before its 150 s diagnostic timeout.

Known issues:

- Hang on quit after the timedemo: 0% CPU, frozen frame. The harness stops its own
  processes 20 s after the timedemo result is written.
- DirectInput Acquire blocks while the game window has no focus. A winedbg backtrace shows
  the CryInput main thread blocked in dinput8 `dinput_device_Acquire` ->
  `dinput_hooks_acquire_device` -> `SendMessageTimeoutW(..., INFINITE)`. It happens with
  wined3d as well as DXVK, with fsync off and with xalia off, and it hit later DX9 runs
  too. Every affected run took place while the desktop session was locked, so the game
  window could not get focus; the window manager also ignored a `_NET_ACTIVE_WINDOW`
  request. A run inside a Wine virtual desktop avoided the hang but Proton made that
  virtual desktop fullscreen, so it was not used further.
- The DX10 renderer takes `r_Fullscreen`, `r_Width` and `r_Height` from the user game.cfg
  in the prefix, not from the command line; its first run therefore started fullscreen at
  1024x768. The DX9 path honours the command line. Both scripts now rewrite game.cfg.
- DX10 is not measured yet, for the reasons above.

Resolution observations: display mode changes requested by the game are emulated by Proton
and did not change the host mode (1920x1200). A 1920x1200 windowed DX9 window is clamped by
the window manager to the work area (outer 1920x1180, client 1917x1162); rendering at that
size was not confirmed. The in-game resolution list was not checked.

## 3. Lift experiment

pcrecomp's 32-bit path (disasm32, rtti, vtable_scan, drive32) and 64-bit path (disasm64,
generate64) on CryInput.dll and CrySystem.dll. All four runs finished; no tool patch was
needed (pcrecomp working tree clean at 5c61db4).

| | CryInput 32-bit | CrySystem 32-bit | CryInput 64-bit | CrySystem 64-bit |
|---|---|---|---|---|
| Functions | 922 (853 bodies + 69 alias stubs) | 11,945 (7,457 bodies + 4,488 alias stubs) | 180 (179 catalog + 1 added by closure) | 6,169 (5,768 catalog + 401 added by closure) |
| Lifter errors | 0 | 0 | 0 | 0 |
| Instructions lifted: lines / unique addresses (corrected) | 43,836 / 43,700, plus 40 indirect jmps emitted without address comment | 537,345 / 505,419, plus 1,173 indirect jmps without address comment | 11,834 / 11,743 | 605,910 / 585,089 (includes data decoded as code) |
| Untranslated instructions by mnemonic | pause 1 | pause 11, smsw 1 | none (1 `div` 128-bit numerator runtime guard) | 127 sites at 56 addresses: int 20, insd 16, in 12, rdtsc 11, fisttp 11, out 10, rcr 8, iretd 7, insb 7, hlt 6, outsb 4, mov to segment register 3, fimul 3, shr (riz) 3, paddsw (MMX) 2, sti 2, cmp (riz) 2; plus 15 `div`/`idiv` 128-bit runtime guards |
| Compile check (gcc 13) | as x86-64 "based" mode: 4 of 5 units pass `-fsyntax-only`; `recomp_part.c` fails (MSVC `__declspec`, 2 errors); `recomp_0001.c` at `-O1 -c`: 8.27 s, 398 MB | as x86-64: 30/30 units pass with 0 warnings without `-w`; `recomp_part.c` fails; 7 sampled units compile at `-O1` (1.81-12.17 s, 164-546 MB) | 10/10 units pass with 0 warnings; single unit at `-O1`: 3.59 s, 168 MB; runtime `eh64.c` fails (25 errors, MSVC-only) | 18/18 units pass with 0 diagnostics; 5 sampled units at `-O1`: 4.3-28.0 s, 162-542 MB (run concurrently) |
| Differential test | 200/200 sampled functions pass against Unicorn (shallow, see below; not re-run by the verifier) | 199/200 pass; 1 fail (CRT `_alldiv`: divide-by-zero fault not modelled); not re-run by the verifier | not run (difftest64 needs MSVC x64) | not run (difftest64 needs MSVC x64) |
| Output size | 4,296,675 bytes (.c files 4,273,559) | 56,276,776 bytes, 30 units | 1,389,385 bytes | 75,348,797 bytes |
| Wall time | 170 s | 660 s | 0.45 s | 24 s |
| Peak memory | 398 MB | 1,304 MB | 38 MB | 134 MB |

Notes on the table:

- Corrected instruction counts: the original counters used a regex that skipped operands
  containing `*` (scaled-index addressing). The verifier's recount replaced the reported
  43,654, 498,275 (CrySystem 32-bit unique) and 11,657 unique addresses; for CrySystem
  64-bit the line count was corrected from 603,197. The census scripts in
  `scripts/lift/` carry the fix. In 32-bit output, indirect jmps (jump tables, `jmp [IAT]`,
  `jmp reg`) carry no address comment, so no comment-based count includes them.
- Wall time and peak memory are as reported by the first pass and were not re-measured. Their
  scope differs per target: for CrySystem 32-bit, 1,304 MB is the disasm32 peak (2 min 11 s)
  and the lift itself took 37.7 s; for CryInput 32-bit, 398 MB equals the gcc `-O1` peak of
  `recomp_0001.c`; for CrySystem 64-bit, 24 s is disasm64 (6.4 s) plus generate64 (17.2 s).
- Differential tests are shallow. Callees and imports are stubbed and each case stops at
  the first call. For CryInput 32-bit, of 20,000 cases 69.7% stopped at the first call out
  of the body and 21.7% faulted in Unicorn; faulting cases are skipped and count as matches;
  9 of the 200 functions had every case skipped. For CrySystem 32-bit the median sampled body
  was 34 instructions, with a median of 9 instructions before the first call.
- Silent-skip checks: comment-only lines are lazy-flag setters (`cmp`, `test`) or real
  no-ops (`nop`, `int3`, `wait`, `prefetch`, `cld`). A fall-through check against objdump
  found no silently dropped instruction in any output.
- The CrySystem 32-bit output as produced had no `recomp_dispatch.c` (its driver wrote only
  `recomp_funcs.h`). The merged driver in `scripts/lift/pcrecomp32/` writes both.

### Function-discovery defects

- Data lifted as code: in CryInput 32-bit, a 4,096-byte table at 0x3351F4A0 (256 records of
  16 bytes, probably the DirectInput keyboard data format) was catalogued as a 4,105-byte
  function and lifted as 1,029 instructions, 256 of them `fadd` (corrected from 240). In
  CrySystem 64-bit, jump tables and data inside .text, mostly in 0x36598000-0x365A4000, were
  decoded as code; they produce most of its untranslated sites, all 49 of its fall-through
  holes, and inflate its instruction count.
- Unreached code: in CryInput 32-bit, 1,603 .text bytes lie outside every catalogued
  function, 1,371 of them not padding. The largest gaps (0x3350716A, 0x335087AB, 0x3350744C,
  0x33507911, 0x335086C6) disassemble as real code (for example `idiv` at 0x335071C0 and
  `rdtsc` at 0x33507569), and the relocated code pointer 0x335075D2 was not lifted. In
  CrySystem 32-bit, whole functions such as 0x36530580 (17 KB) and 0x36528DE0 (16 KB) are
  not referenced by any pointer or call and were not reached; they are inferred to be dead
  code, not proven. Its reported 84.3% .text coverage was derived from the undercounted
  instruction total and is low by roughly 1.5 points; it has not been recomputed. In
  CrySystem 64-bit, 27,565 non-padding .text bytes were not reached (277 runs); in CryInput
  64-bit, 48,767 of 50,131 .text bytes are covered and 4 small stubs (36 bytes) are not
  catalogued.
- No ground truth for 32-bit: there is no PDB or map, and 32-bit PE has no .pdata.
  Relocation-derived references are lower bounds only. CryInput: 347 distinct relocated code
  pointers (125 from data, 222 from code), 332 of them catalog entries and 344 inside
  catalogued bodies. CrySystem: 5,648 distinct relocation targets in .text; the union of
  data-relocation targets and call targets is 6,532, of which 6,529 are catalog entries.
- .pdata coverage for 64-bit: CryInput has 210 entries (127 primary, 83 chained), all 127
  primaries in the catalog, plus 53 lifted functions that are not primaries (leaves, thunks,
  6 EH funclets, 2 exports, 1 closure split). CrySystem has 10,912 entries (4,764 primary,
  6,148 chained), 0 primaries missing, 1,405 lifted functions that are not primaries.

### What is missing to link and run

32-bit:

- Nothing has been linked. The output was compiled only in x86-64 "based" mode; whether that
  pointer model links and runs with pcrecomp's `runtime/recomp32` (loader, main) and
  `win32hle` on Linux is untested.
- A true 32-bit (`-m32`) build needs 32-bit glibc headers, which were not installed. gcc's
  i386 back end works (an empty file compiles to an ELF 32-bit object); a build with
  `-ffreestanding` and stub headers was not tried.
- `recomp_part.c` is MSVC-only and is excluded from one-image builds by pcrecomp's cmake.
- `smsw` (1 site in CrySystem) is left untranslated; divide-by-zero faults are not modelled.

64-bit:

- The output references `dispatch`, `dispatch_jmp` and `g_image_delta`, which pcrecomp does
  not define (CryInput link test: 687, 25 and 826 references). `cpu64.h` says the first two
  are provided by the generated dispatch table, but the generated `recomp_dispatch.c` defines
  only `recomp_dispatch_table` and `recomp_dispatch_count`.
- There is no 64-bit PE loader, relocator, IAT filler or import layer. The design forwards
  imports to the real Win64 functions, so it assumes a Windows x64 host (CryInput: 114
  `call/jmp [IAT]` sites; CrySystem: 359 imports from 11 DLLs).
- `gs:` TEB reads (2 in CryInput) use x86 inline assembly off MSVC; on Linux the gs base is
  0.
- `runtime/recomp64_cpu/eh64.c` is MSVC-only. Neither 64-bit module needed C++ EH landing
  pads, but 7 CrySystem functions use SEH (`__C_specific_handler`), which is not modelled.
- The 64-bit lifter has no handler for x87, `rdtsc`, `rcr`/`rcl` or `fisttp`. `rdtsc` occurs
  in real CrySystem code: 11 sites at 10 addresses (corrected from 9).
- difftest64 needs MSVC x64 (ml64 and cl).

## 4. Other toolkits read (not run)

Shallow clones, read only; nothing was built or executed. Statements below are what the
README, LICENSE or source files say at the listed commit.

| Project | Commit | Licence (LICENSE file) | Runtime hosts | x87 | Threads / memory ordering | D3D path | Run-time HLSL compile |
|---|---|---|---|---|---|---|---|
| NightSightProductions/Recomp-Framework | 71aa9fae79a0b9bcdca6d847e604cc7819c933ec | MIT text plus an appended note (generated game code must not be redistributed) | README: macOS on Apple Silicon supported; Windows, Linux, iOS experimental; build files link Cocoa/Metal | win32 translator: double precision | one host thread per guest thread; locked ops as atomics; aligned loads acquire, stores release by default | 32-bit D3D9 through a COM bridge to DXVK native (macOS) or a Metal backend; no D3D10 in win32 | D3DXCompileShader not implemented |
| AntAir267/AntiStatic-Recomp-Toolkit | d25ba47b3aed5440857643c29218168aae4fb567 (v0.2.65) | Unlicense | README: Linux x86-64; also a 64-bit Windows build | host 80-bit long double | host pthreads; locked ops as SEQ_CST atomics; plain loads/stores as plain C | D3D9 through DXVK 3.1.1 native for Linux; DXVK built without D3D10 | none in the runtime; can translate a d3dx9 DLL as a module |
| Plastiquewind/android-win32-d3d9-host (with x86-recomp-lifter 137f8351666e3e5102abc996877080a3ecb100ad) | 2821808ca421108f3d29f37f2b250344c1050ed6 | GPL-3.0 | Android arm64 | doubles (pcrecomp-based) | real threads; locked ops SEQ_CST; no acquire/release on plain loads/stores | D3D9 through DXVK or OpenGL ES (MojoShader); D3D10/11 entry points are stubs | yes, D3DXCompileShader on vkd3d-shader |
| ps4star/XRC | ef19e66f01acd371fd270dd4e93805bf750ec902 | Unlicense | none (lifter only; output is C99) | doubles | cooperative global lock in the runtime that uses it | n/a | n/a |
| Zertrox123/x64-mac-recomp | 0d864e1f49b8615279013a5600d0e50d724b28aa | MIT | macOS on Apple Silicon | dynamic stack; long double is double on arm64 macOS | locked ops SEQ_CST, fences mapped; plain loads/stores unordered | 64-bit D3D9 through DXVK and MoltenVK; 32-bit D3D9 on a custom Metal backend; no D3D10 | 32-bit D3DXCompileShader returns E_FAIL |
| daftblazer/x86-recomp | ab9485315d419973be9e0ac9571f72f136820121 | MIT | README: x86-64 or aarch64 Linux | doubles with precision and rounding control | not examined | not examined | not examined |

Also read: Plastiquewind/BatmanArkhamCityRecomp at 98af9df16515946760d722d03bd1b003320f0beb
(GPL-3.0, uses the two Plastiquewind repositories above) and ps4star/WhiteRecomp at
e211a7be513a653628392c71549945ad31b96a58 (uses XRC; no LICENSE file for its own code; its
runtime source is not in the repository). Of the toolkits whose D3D path was examined, none
has D3D10 for a 32-bit guest.

## 5. Runtime sizing: imports and a headless trace

Added after the lift experiment, to size what a native runtime has to provide. Source trees
of the runtimes were read, not built or run; the counts were recounted independently and
the corrected numbers are used.

### Static imports of the 32-bit build

Crysis.exe, CrysisDedicatedServer.exe and the 17 Cry*.dll in Bin32: 2,994 import rows, 907
unique (DLL, function) pairs, no delay-load imports, 51 rows by ordinal (wsock32 35, ijl15
11, xinput1_3 3, oleaut32 2). No Cry module imports another one statically.

| Class | Unique pairs | Split |
|---|---|---|
| Windows system DLLs | 499 | kernel32 216, user32 107, gdi32 35, wsock32 35, advapi32 20, opengl32 19, dbghelp 16, others 51 |
| MSVC runtime | 255 | msvcr80 245, msvcp80 10 |
| Third-party DLLs shipped with the game | 126 | fmodex 88, fmod_event 23, fmod_event_net 3, IntelLaptopGaming 8, ijl15 4 |
| DirectX flat functions | 27 | d3dx9_34 16, d3dx10_34 4, d3d10 3, xinput1_3 3, dinput8 1 |

d3d9, dxgi and dsound do not appear in any import table; the modules' strings suggest they
are loaded at run time (not confirmed by disassembly). The 64-bit build has 829 unique
pairs.

### How much of that the existing runtimes declare

Of the 499 system pairs, counting a function as present when the runtime's source defines
it under the DLL name or ordinal the game imports it by (stubs included; presence says
nothing about behaviour):

| Runtime (32-bit guest) | Present | Missing |
|---|---|---|
| pcrecomp host layer for Linux/macOS (win32hle) | 311 | 188 |
| AntiStatic-Recomp-Toolkit | 351 | 148 |
| Recomp-Framework win32 | 350 | 149 |
| android-win32-d3d9-host (32-bit host) | 326 | 173 |

- Direct3D: none of the four has Direct3D 10. pcrecomp's Linux/macOS host layer has no
  Direct3D 9; the other three have it.
- d3dx9_34: none of them defines its 16 imported functions under that DLL name.
- MSVC runtime: Recomp-Framework win32 has its own shims (182 of the 255 pairs, 26 of them
  stubs). The others expect the real runtime DLL to be lifted or translated as a module, or
  have nothing.

### Headless server trace

CrysisDedicatedServer.exe did not get past console setup under Proton in 5 attempts (one
thread, blocked after `SetConsoleScreenBufferSize` or `GetConsoleScreenBufferInfo`); the
cause was not isolated. CrysisHeadlessServer.exe (32-bit, same engine DLLs) booted and
loaded the map multiplayer/ia/armada with InstantAction rules, bound to 127.0.0.1 only,
under `WINEDEBUG=+relay`. One boot, one map load and 15 s idle were traced; no client
connected. An untraced run was not timed (the engine reported 23.15 s for the level load;
under tracing the whole start took 450 s).

| Measurement | Value |
|---|---|
| Game modules loaded | 15: the exe, CrySystem, CryGame, CryAction, CryNetwork, CryRenderNULL, CryPhysics, CryFont, CryAISystem, CryAnimation, Cry3DEngine, CryScriptSystem, CryEntitySystem, IntelLaptopGaming, ijl15 |
| Not loaded | CryInput, CrySoundSystem, the FMOD DLLs, CryMovie, both Direct3D renderers, d3dx9/d3dx10 |
| Threads | 5 (main, streaming, three network threads) |
| API calls made by game modules | 21,883,372 (msvcr80 18,085,133; kernel32 3,788,529) |
| Unique API functions called | 229: msvcr80 86, kernel32 74, ws2_32 16, user32 15, msvcp80 12, advapi32 9, ntdll 6, others 11 |
| Not visible to the trace | 6 more imports that Wine excludes from relay (critical sections, TLS get/set, SetLastError) |
| Exceptions | no C++ throw, no RtlUnwind; RaiseException 5 times, all thread naming |
| COM | no CoCreateInstance |
| Sockets | 1 UDP socket; networking uses I/O completion ports |

Share of the 229 traced functions present in each runtime: pcrecomp 99 (43%), AntiStatic
103 (45%), Recomp-Framework win32 177 (77%), android-win32-d3d9-host 109 (48%). 98 of the
229 are MSVC runtime functions, which only Recomp-Framework win32 shims; of the other 131,
the four runtimes have 99, 103, 108 and 109. None of the four has working I/O completion
ports (missing in three, stubbed to fail in Recomp-Framework win32).

## 6. Open questions

- Does DX10 render once the game window has focus, and what are its FPS? Does the 1920x1200
  windowed DX9 case render?
- What are the FPS of a warm-cache re-run of Run A?
- Which resolutions does the in-game list offer under Proton?
- Does Proton 11.0 stable (which needs a Steam login to download) behave differently?
- Does the 32-bit "based" x86-64 output link and run with pcrecomp's `runtime/recomp32` and
  `win32hle` on Linux? Does it build with `-m32`?
- How much of each module is reached once discovery stops lifting data tables as code and
  finds the unreached code? Is the unreferenced CrySystem 32-bit code dead?
- Can any lifter handle all modules of the game (on the order of 53,000 functions) without
  traps, and how long do the Python lifters take at that scale?
- Is run-time HLSL compilation avoidable with the shipped shader caches? If not, does
  vkd3d-shader compile CryEngine 2's HLSL?
- Is double-precision x87 good enough for the 32-bit build, or is 80-bit precision needed?
- Do the existing runtimes' implementations of the APIs the game calls behave correctly for
  it? Section 5 counts presence only.
- Why does CrysisDedicatedServer.exe block in console setup under Proton?
- Would a 64-bit build need a new Linux runtime (loader, dispatcher, import layer, TEB)?
