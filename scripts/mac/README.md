# Mac host test

One command that checks how well an Apple Silicon Mac can run the recompiled Crysis, either as the
same x86-64 program under Rosetta 2 or as a native arm64 build. It runs once, records everything as
data and does not stop when a step fails.

## Run it

```sh
git clone <this repository>
cd crysis-recompiled
bash scripts/mac/mac-test.sh            # about 2-3 minutes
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
| S4 | Speed (`probes/bench.c`): small loops in the style of translated code, native arm64 against x86_64 under Rosetta |
| S5 | Toolkit portability: downloads the AntiStatic Recomp Toolkit at a pinned commit into `build/mac-test/antistatic` and compiles its runtime core with `-fsyntax-only` for each architecture. Nothing from it is linked or run |
| S6 | Writes the summary and removes private data from the results |

Every probe stops itself after 60 seconds, and the script kills any command that hangs.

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
- `probes/`: the C probes, each a separate program.
- `reference/`: outputs from a Linux x86-64 machine that the Mac's are compared with.
- `toolkit-port/`: the minimal port headers step S5 compiles the toolkit runtime with.
