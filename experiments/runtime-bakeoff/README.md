# Runtime bake-off: host-side material

Harness code, loaders, stubs, Windows-function shims, build and test scripts for the runtime bake-off of
December 2026. Results and discussion: [docs/experiments/2026-12-runtime-bakeoff.md](../../docs/experiments/2026-12-runtime-bakeoff.md).

Two static-recompilation toolkits each ran the same two trials:

- **ijl**: the game's own `ijl15.dll` (Intel JPEG Library 1.5), lifted to C, built for Linux x86-64 and used
  to decode test JPEGs.
- **crt**: Wine's 32-bit `msvcr80.dll` (a C runtime), lifted the same way and run through 20 C-runtime tests
  (T01..T20).

| Folder | Toolkit | Commit the trial ran against |
|---|---|---|
| `antistatic/ijl`, `antistatic/crt` | AntiStatic-Recomp-Toolkit (github.com/AntAir267/AntiStatic-Recomp-Toolkit) | `d25ba47b3aed5440857643c29218168aae4fb567` (v0.2.65) |
| `pcrecomp/ijl`, `pcrecomp/crt` | pcrecomp (github.com/sp00nznet/pcrecomp) | `5c61db4c98cded9c79acb5ff98dea9b907527f4b` |

Not in this repository: generated C, build products, logs, outputs, the test JPEG taken from the game,
the game's DLLs, Wine's DLLs, full copies of toolkit files. Toolkit changes are kept as unified diffs.

## What you need

- Your own copy of Crysis (GOG build 6156; check it with `config/modules.sha256`), copied to
  `$CRYSIS_WORK/game` as for the Proton baseline.
- Wine's 32-bit `msvcr80.dll` from your own Proton install, for the crt trials. The bake-off used the
  one from Proton Experimental `experimental-11.0-20261209`:
  `$CRYSIS_PROTON_BASE/proton/ProtonExperimental/files/lib/wine/i386-windows/msvcr80.dll`
  (1,097,649 bytes, SHA-256 `8b75ad4c746de8d41bae4dc2ee52e44a341fd0f8905dbb1d5e3028f7c6b03adb`).
  Wine is LGPL-2.1-or-later; the DLL is not included here. Copy it to `$CRYSIS_BAKE/crt-wine/msvcr80.dll`
  or point `WINE_MSVCR80` at it.
- Checkouts of the two toolkits at the commits above, inside `$CRYSIS_WORK` (the sandbox hides /home and
  other drives): `ANTISTATIC` and `PCRECOMP`.
- Linux x86-64, gcc (the bake-off used 13.3.0), python3 with capstone, pefile and unicorn (AntiStatic's
  self-test only), Pillow (test JPEGs), zlib headers (AntiStatic runtime), bubblewrap (`bwrap`) for the
  sandbox, `patch`.
- No SDL, FFmpeg or Vulkan: both runtimes are built headless.

Environment (add to your `scripts/env.sh`, see `scripts/env.example.sh`):

    export CRYSIS_WORK=/path/to/crysis-work          # game copy in $CRYSIS_WORK/game
    export CRYSIS_BAKE=$CRYSIS_WORK/bakeoff          # optional, this is the default
    export ANTISTATIC=$CRYSIS_WORK/tools/AntiStatic-Recomp-Toolkit
    export PCRECOMP=$CRYSIS_WORK/tools/pcrecomp

## Common steps

    . scripts/env.sh
    bash experiments/runtime-bakeoff/stage.sh all     # copies the trials, sbx.sh and sbx-selftest.sh to $CRYSIS_BAKE
    bash "$CRYSIS_BAKE/sbx.sh" -- bash "$CRYSIS_BAKE/sbx-selftest.sh" "$CRYSIS_GAME"   # check the sandbox
    python3 scripts/bakeoff/make_test_jpegs.py "$CRYSIS_BAKE/shared/jpeg" "$CRYSIS_WORK/game/Bin32/dialoglogo128x128.jpg"

The scripts write `gen/`, `obj/`, `bin/`, `logs/`, `out/` and `runs/` next to themselves, so they run from
the staged copies under `$CRYSIS_BAKE`, not from the repository. Start every build, test run and toolkit
Python run through `scripts/bakeoff/sbx.sh`, as the bake-off did (some scripts, such as pcrecomp/crt's, do
not call it themselves and only say so in their header): no network, read-only file system, /home and
other drives hidden, only the bake-off folder writable. The sandbox clears the environment; it passes
`CRYSIS_WORK`, `CRYSIS_BAKE`, `ANTISTATIC` and `PCRECOMP` through. Pass anything else with `env`, for
example `sbx.sh -- env OPT=-O2 bash build.sh`.

`make_test_jpegs.py` writes five synthetic JPEGs and a PIL reference decode of each. With Pillow 10.2.0 it
reproduces the bake-off files byte for byte (checked):

| File | SHA-256 of the JPEG |
|---|---|
| t1_640x480_420_q85.jpg | `fca43b194481ee078323f421ade7569962376961650e37d072f6eabb7d3584df` |
| t2_320x240_444_q95.jpg | `4c3bb66f1a215e52ea1f413f0277e3fe845084d30ae6da237709d7a181ead145` |
| t3_123x77_422_q60.jpg | `034c93a5bc0827028a59278afd0d920c4f5b8c0dc7ae562854134303c54b624b` |
| t4_256x256_gray_q80.jpg | `db8de547d0a5a2fdbaeea335548a8dd3cad0b1bad5dd3205940642fb36c3599d` |
| t5_1024x768_420_q75.jpg | `d200507d50dbe13159c01f056ac6ad300908a695fc17aae22bd20803c5b116e1` |
| g1_dialoglogo128x128.jpg (your game file, copied unchanged) | `6c30b18704f937bb7257b44598bc66097de2bbc806e007d8f72c2d19765408a7` |

A different Pillow or libjpeg may write different bytes. The pass thresholds (mean absolute difference
<= 2.0, maximum <= 24 against the PIL reference) are in each `check.py`.

## Trial 1: ijl15.dll

AntiStatic (`$CRYSIS_BAKE/antistatic/ijl`):

    cd "$CRYSIS_BAKE/antistatic/ijl"
    bash "$CRYSIS_BAKE/sbx.sh" -- bash build.sh      # translate + compile + link bin/ijl_harness (about 11 s)
    bash run_tests.sh                                # runs each step through sbx.sh; prints PASS/FAIL and TOTAL
    bash "$CRYSIS_BAKE/sbx.sh" -- bash diag_build.sh # optional: build that lists the translated functions that ran

pcrecomp (`$CRYSIS_BAKE/pcrecomp/ijl`) needs a pcrecomp lift of ijl15.dll first. The bake-off reused the one
from the 15-module headless-server lift (same pipeline as `pcrecomp/crt/lift.sh`: pe_analyze,
analyze_sections, rtti, vtable_scan, merged seeds, disasm32, `scripts/lift/pcrecomp32/lift_driver.py`).
To make one with the staged scripts (not tried in this form):

    cd "$CRYSIS_BAKE/pcrecomp/crt"
    bash "$CRYSIS_BAKE/sbx.sh" -- env DLL="$CRYSIS_WORK/game/Bin32/ijl15.dll" OUT="$CRYSIS_BAKE/pcrecomp/ijl/lift" bash lift.sh
    cd "$CRYSIS_BAKE/pcrecomp/ijl"
    bash "$CRYSIS_BAKE/sbx.sh" -- env IJL_GEN="$CRYSIS_BAKE/pcrecomp/ijl/lift/gen" bash build.sh   # about 60 s at -O0
    bash run_tests.sh

`--usecpu N` on `build/ijl_host` (pcrecomp) and a `registry.txt` in the user folder (AntiStatic) force the
library's MMX/SSE paths through its `USECPU` registry value; see the report.

## Trial 2: Wine's msvcr80.dll

AntiStatic (`$CRYSIS_BAKE/antistatic/crt`):

    cd "$CRYSIS_BAKE/antistatic/crt"
    bash apply_patches.sh                            # stage.sh already did this if ANTISTATIC was set
    bash "$CRYSIS_BAKE/sbx.sh" -- bash build.sh      # about 40 s from clean
    bash run_tests.sh                                # one process per test, then a PERF run
    bash "$CRYSIS_BAKE/sbx.sh" -- env UNPATCHED=1 bash build.sh       # the translator as shipped (T16 stops)
    bash "$CRYSIS_BAKE/sbx.sh" -- env NO_PAD_PATCHES=1 bash build.sh  # without the padding CODE_PATCHES

pcrecomp (`$CRYSIS_BAKE/pcrecomp/crt`):

    cd "$CRYSIS_BAKE/pcrecomp/crt"
    bash apply_patches.sh                            # stage.sh already did this if PCRECOMP was set
    bash "$CRYSIS_BAKE/sbx.sh" -- bash lift.sh          # unpatched lifter: lift/ (about 9 to 10 minutes, 7 GB RAM)
    bash "$CRYSIS_BAKE/sbx.sh" -- bash lift_patched.sh  # re-lift with the patched copies: lift_p/gen
    bash "$CRYSIS_BAKE/sbx.sh" -- bash build.sh         # build/crt_host (about 60 s)
    bash "$CRYSIS_BAKE/sbx.sh" -- bash run_tests.sh
    bash "$CRYSIS_BAKE/sbx.sh" -- env CRT_GEN="$PWD/lift/gen" BUILD="$PWD/build-unpatched" bash build.sh  # unpatched

A sandboxed job started with `nohup ... &` dies when its parent shell exits (bwrap `--die-with-parent`);
wrap it as `nohup bash -c 'bash sbx.sh -- ...; echo' &`.

## Files

`scripts/bakeoff/`: `sbx.sh` (sandbox), `sbx-selftest.sh`, `make_test_jpegs.py`.

`antistatic/ijl/`

| File | What it is |
|---|---|
| build.sh | placeholder exe, translate, compile, link `bin/ijl_harness` |
| translate.sh | translation only |
| diag_build.sh | the same program with `-finstrument-functions`, to list translated functions that ran |
| run_tests.sh | 20 decodes per JPEG, then check.py |
| check.py | pass/fail against the PIL reference, writes results.tsv |
| src/mkexe.py | writes a minimal PE32 placeholder program (hand-written x86 stub: `xor eax,eax; ret`) |
| src/ijl_build.py | AntiStatic build config: hashes, 18 extra entry addresses in ijl15.dll, the entry hook |
| src/port/ijl_test.c | the harness: ijlInit, ijlRead (parameters, whole image), ijlFree, timings |
| src/port/dll_host.c, dll_host.h | runs a translated DLL's exports from host C after the runtime attached it |
| src/port/headless_win.c | stands in for the runtime's SDL3 window file in a headless build |
| src/port/port.h | port settings (arena start, names) |
| src/diag/funcenter.c | records which translated functions ran (diagnostic build) |
| src/regjump_targets.py | lists register-jump targets that must become entries (holds 4 addresses in ijl15.dll) |
| src/find_regjumps.py | lists `jmp reg` sites among translated instructions |
| src/insn_stats.py, src/path_report.py | mnemonic counts; MMX/SSE/x87 content of the functions that ran |
| src/boxref.py | small independent baseline JPEG decoder with box chroma upsampling (diagnostic) |
| src/bgrdiff.py, src/analyse_diff.py, src/peek_chroma.py | raw image comparisons, luma/chroma split |

`antistatic/crt/`

| File | What it is |
|---|---|
| apply_patches.sh, patches/ | toolkit changes as diffs (fisttp, movddup) and the script that applies them to copies |
| build.sh | placeholder exe, build config, translate (patched or `UNPATCHED=1`), compile, link with `--wrap` fixes |
| translate.sh | timed translation with the shipped translator |
| run_tests.sh, dev_run.sh | one process per test T01..T20 plus PERF; a single run |
| src/mkexe.py | placeholder program plus two hand-written x86 guest helpers (`cmp_int` for T11, `set_flag` for T18) |
| src/gen_config.py | writes the build config (src/crt_build.py, not kept here): padding CODE_PATCHES, entries, hook |
| src/recomp_patched.py | runs the toolkit's recomp.py with the patched codegen/simd loaded first |
| src/extra_entries.txt | the two helper addresses in the placeholder program |
| src/port/crt_test.c | the harness: T01..T20, PERF, EHDIAG; expected values from glibc at run time |
| src/port/shim_win.c | 23 kernel32/ntdll functions the runtime lacks |
| src/port/teb_peb.c, static_cs.c | link-time fixes: PEB/TEB fields, statically initialised critical sections |
| src/port/dll_host.*, headless_win.c, port.h | as in the ijl trial |
| src/import_status.py, game_crt_imports.py, exports.py, scan_dll.py, regjumps.py, teb_uses.py, disasm.py | read-only analysis helpers (imports.tsv, export checks, padding count, indirect jumps, TEB use, disassembly of a given address) |

`pcrecomp/ijl/`

| File | What it is |
|---|---|
| build.sh | lifted C (instrumented) + win32hle (headless, based memory) + host -> `build/ijl_host` |
| run_tests.sh | API-trace run, 20-rep timed run, check.py |
| check.py | pass/fail against the PIL reference, writes results.tsv |
| src/ijl_host.c | the harness (also `--trace`, `--usecpu N`, `--peek`) |
| src/dll_loader.c, dll_loader.h | loader for lifted DLLs: map, bind, exports, DllMain |
| src/headless_stubs.c | the 10 symbols the win32hle core takes from its SDL files |
| src/instrument_unimpl.py | turns each silent UNIMPLEMENTED marker into a run-time hit counter |

`pcrecomp/crt/`

| File | What it is |
|---|---|
| apply_patches.sh, patches/ | lifter changes as diffs (fisttp, movddup) and the script that applies them to copies |
| lift.sh | pcrecomp 32-bit pipeline on one DLL (msvcr80 by default) |
| lift_patched.sh | re-lift with the patched copies (`LIFT_OVERRIDE`) |
| build.sh, run_tests.sh | build `build/crt_host`; tests, PERF and an API-trace run |
| src/crt_host.c | the harness: T01..T20, PERF, data-export check |
| src/crt_shims.c | 50 kernel32/ntdll shims, the TEB/PEB fill, CreateThread/ExitThread replacements |
| src/dll_loader.*, headless_stubs.c, instrument_unimpl.py | from the ijl trial |
| src/make_imports_tsv.py, list_imports.py, list_exports.py | import/export tables |

`stage.sh` copies the trials into `$CRYSIS_BAKE` (and, for pcrecomp/crt, `scripts/lift/pcrecomp32/lift_driver.py`
and `census.py` into `src/lift/`).

## Licences and origin

- Everything in this folder was written for the bake-off, except the context lines inside `patches/*.diff`,
  which come from the toolkits.
- `antistatic/*/patches/*.diff` change AntiStatic-Recomp-Toolkit files. That toolkit is released into the
  public domain under the Unlicense. The AntiStatic harnesses build against its runtime headers and use the
  compile flags of its `tests/stubgame/run.sh`.
- `pcrecomp/*/patches/*.diff` change pcrecomp files. pcrecomp is MIT-licensed, "Copyright (c) 2026 sp00nz"
  (its LICENSE file). The pcrecomp harnesses build against its `runtime/win32hle` and `runtime/recomp32`
  headers and use the flags of its `cmake/pcrecomp_gen.cmake` and `win32hle/build_selftests.sh`.
- Wine's msvcr80.dll (LGPL-2.1-or-later) comes from your own Proton install and is not included. The shims
  answer the Windows and Wine-internal functions (`__wine_dbg_*`) that this DLL imports.
- The game's ijl15.dll comes from your own copy of the game and is not included.
