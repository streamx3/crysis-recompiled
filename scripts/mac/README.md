# Mac host test

One command that checks how well an Apple Silicon Mac can run the recompiled Crysis, either as the
same x86-64 program under Rosetta 2 or as a native arm64 build. It runs once, records everything as
data and does not stop when a step fails.

## Run it

```sh
git clone <this repository>
cd crysis-recompiled
bash scripts/mac/mac-test.sh            # about 8-10 minutes
bash scripts/mac/mac-test.sh --no-download   # the same, without step S5's toolkit download
```

Then send the results back:

```sh
git add results/mac-test ; git commit -m "Mac test results" ; git push
```

## What it needs

- The Xcode Command Line Tools (clang, otool, git). If they are missing, the script says so, writes
  a results folder anyway, and tells you to run `xcode-select --install`.
- Rosetta 2 for the x86_64 half. If it is missing, the script records that, skips only the x86_64
  runs and prints the command to install it (`softwareupdate --install-rosetta --agree-to-license`).
  It does not run it for you.
- Nothing else. No sudo, nothing installed, no system settings changed.
- About 1.5 GB of free disk for step S8's build products, which it removes again. Rosetta 2 keeps the
  translations of the x86-64 programs it starts in a system cache (`/var/db/oah`, managed by macOS);
  step S8's programs add about 0.8 GB there.
- The only download is step S5: one git repository,
  https://github.com/AntAir267/AntiStatic-Recomp-Toolkit, at the pinned commit
  d25ba47b3aed5440857643c29218168aae4fb567 (a few MB). Its C files are only compiled with
  `-fsyntax-only`; nothing from it is linked or run. `--no-download` skips it.

## What it does

| Step | What |
| --- | --- |
| S0 | System: macOS version, CPU, memory, cores, page size, compiler, Rosetta, display resolution lines, and whether Homebrew, CMake, SDL, Vulkan/MoltenVK, Wine, CrossOver and similar are present |
| S1 | Low memory (`probes/lowmap.c`): can the game's original 32-bit addresses (0x00400000 to 0x7FFE0000) be mapped, native arm64 and x86_64 under Rosetta. Four link variants each: the default, a small `__PAGEZERO`, the same with the program's own image kept at 4 GB, and one where the program carries its own zero-fill segment over the low 2 GB (reserved by the kernel at start). Also: can 4 KiB pieces be protected |
| S2 | Floating point (`probes/fp.c`): long double and x87 results (precision control, rounding control, status flags, transcendentals) as bit patterns, compared with `reference/fp-x86_64.txt` from real x86-64 hardware |
| S3 | SSE (`probes/sse.c`, `probes/avx2.c`): SSE through SSE4.2 and MXCSR behaviour under Rosetta, compared with `reference/sse-x86_64.txt` |
| S7 | Low range recipe (`probes/lowres.c`, `lrstub.c`, `lowres-lib.c`, `lowres-big.c`): can a program own 0x00010000 to 0x7FFFFFFF from the first line of `main` under Rosetta, and does anything else land there (image, loader, heap, `mmap`, thread stacks, TLS, a small and a 512 MiB library) before and after 20 modules are released and mapped again. Eight link variants, each run once in detail and 20 times. Also the memory layer (commit, decommit, zero fill) and absolute 32-bit addressing. On Linux: the same probe natively |
| S4 | Speed (`probes/bench.c`, version 2): small loops in the style of translated code, and single x87 instructions next to the same work in SSE2 double and in arm64 double; native arm64 against x86_64 under Rosetta. Each loop runs in a child process with its own time limit |
| S8 | First launch (`probes/gencode.awk`, `firstlaunch.c`, `launch.c`): x86-64 programs of 5, 20, 80 and 200 MB of code in the style of translated code, built as the S7 recipe and other ways; time of the first, second and third launch, and time spent in the code. `MACTEST_LAUNCH_SIZES` changes the sizes |
| S5 | Toolkit portability: downloads the AntiStatic Recomp Toolkit at a pinned commit into `build/mac-test/antistatic` and compiles its runtime core with `-fsyntax-only` for each architecture; on macOS a second pass for x86_64 in a copy (`build/mac-test/s5-port`) whose `api_names` section macro has the Mach-O form, without an error limit. Nothing from it is linked or run |
| S6 | Writes the summary and removes private data from the results |

Steps run in the order S0, S1, S7, S2, S3, S4, S8, S5. Every probe stops itself after a time limit, and
the script kills any command that hangs.

## What it writes

- `build/mac-test/`: build products and the toolkit download (ignored by git).
- `results/mac-test/<UTC date-time>-<os>-<arch>/summary.md`: verdicts first, then one section per
  step with `KEY=VALUE` lines and a sentence in plain English.
- `results/mac-test/<...>/raw/*.txt`: the full output of every build and probe, and every command
  with its exit code (`commands.txt`).

Before it finishes, the script replaces the repository path with `.`, the home folder with `~`, and
your login, full name and computer/host name with `USER` and `HOST` in every result file, then checks
that none are left (it prints a WARNING with the file names if any are). It does not record serial
numbers, hardware UUIDs, network addresses or directory listings. Have a look at `summary.md` before
you commit if you like.

## Files here

- `mac-test.sh`: the script (bash 3.2 and BSD tools, as on macOS; also runs on Linux).
- `probes/`: the C probes, each a separate program (and `gencode.awk`, the code generator of step S8).
- `SESSION-TASK.md`: the brief of the session that wrote version 2.
- `SESSION-TASK-3.md`: the brief for the first session of the port itself: the graphics probe (stage M1 of
  `docs/plans/2026-12-mac-plan.md`). Written on Linux, not yet carried out.
- `gfx/`: the graphics probe that brief uses (a Vulkan capability dump, a Direct3D 9 probe through DXVK, build and
  run scripts, Linux reference outputs). Its own `README.md` explains it. It has run on Linux only.
- `reference/`: outputs from a Linux x86-64 machine that the Mac's are compared with.
- `toolkit-port/`: the minimal port headers step S5 compiles the toolkit runtime with.
