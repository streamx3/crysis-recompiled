# Task for a session on the Mac: the graphics probe (stage M1)

You are working on the owner's Apple Silicon Mac, in a clone of this repository. Another session works on a Linux
machine and reads what you push. You have no other context: everything you need is in this file and in the files it
names. This brief was written on Linux and has not been tried on a Mac; the scripts it uses have never run on macOS.

Read these first:

- `docs/plans/2026-12-mac-plan.md`: the plan this session is the first step of (stage M1).
- `docs/experiments/2026-12-mac-test.md` and `docs/experiments/2026-12-mac-test-2.md`: what the two earlier runs on this
  Mac found (low memory, Rosetta, x87 cost, first launch).
- `scripts/mac/gfx/README.md`: the probe you will run, what each part answers and how to read its results.

## Background in a few lines

The project recompiles the 32-bit Windows game Crysis (2007) into C and runs it natively. On Linux x86-64 a headless
server and a playable client work today. The client draws through the game's own Direct3D 9 renderer, our bridge,
DXVK 3.1.1 built natively, and Vulkan. On this Mac the program must stay x86-64 and run under Rosetta 2 (the earlier
runs ruled out native arm64), so every library in the process must be x86-64 too. The plan's graphics route is DXVK
3.1.1 with seven small macOS changes on KosmicKrisp, Mesa's Vulkan driver on Metal. Nobody knows yet whether a Vulkan
driver works inside an x86-64 process under Rosetta at all. That is the biggest unknown of the whole plan, and this
session answers it. No game files and no generated code are involved.

## Rules

- **This is the owner's main machine.** No `sudo`, nothing installed (no `brew install`, no `pip install`, no
  installer packages), no system setting changed, nothing written outside this clone by you or the scripts. Build
  products go in `build/` (git ignores it), results in `results/`. If a step would need any of that, stop that step
  and write it under "Questions" in the write-up. macOS itself writes outside the clone when the programs run:
  Rosetta's translations of every x86-64 program (in a system folder; the earlier runs saw about 0.8 GB per run of the
  test script), probably Metal's shader cache, and a crash report if a program crashes. These are expected.
  Do not try to avoid or clean them; list what you noticed in the write-up.
- **Libraries that are run.** The scripts load and run only the libraries in `build/gfx/drivers/` (the agreed
  downloads, or a file the owner names with `--vk-lib`). Homebrew's and a Vulkan SDK's libraries are only looked at
  (`lipo`, `nm`, `otool`, `shasum`), never loaded.
- **Downloads only from the list below, and only after the owner has agreed to that list.** Show the owner the table
  in "Downloads" before the first build, and use only the options for the items they said yes to. Nothing else is
  fetched. If an address fails, record the error; do not look for another source without asking.
- **Windows and sound.** `d3d9probe` shows a small window for a few seconds per driver. Ask the owner first whether
  that is all right now; if not, use `run-mac.sh --hidden` (the vsync step is then skipped by design).
- **Screen state for goal 2.** The frame times, the vsync step and the first-draw times mean nothing if the display
  sleeps, the screen is locked or the window is covered (inferred: a hidden Metal layer may get frames at another
  pace or none; on Linux a hidden window under vsync got none). Run goal 2 when the owner is at the Mac, the display
  is awake and unlocked and nothing covers the probe's window. If the owner agrees, start the run as
  `caffeinate -d -i bash scripts/mac/gfx/run-mac.sh` (`caffeinate` is part of macOS: inferred; it only keeps the
  display awake while the command runs). Write the screen state in the write-up. Nothing in this
  session makes a sound; do not add anything that does. Take no screen pictures (that needs the screen-recording
  permission); the probes write their own read-back pictures.
- **Nothing personal in the repository.** The repository is public. No name, login, computer name, home path, e-mail,
  device serial or UUID in anything you commit. `run-mac.sh` scrubs its results; check again with grep before every
  commit (see "Deliver").
- **Commit to `master` only** files under `scripts/mac/`, `results/mac-gfx/`, `results/mac-q/` and `docs/experiments/`.
  **Ask the owner before each push.**
- **Report only what you ran and saw.** Mark what you deduce as inferred. Say what was not checked. No estimate
  presented as a measurement. Plain English, short sentences, numbers with the file they come from.
- Fixing the probe is allowed and expected: its macOS parts were only checked on Linux with stand-in tools. Keep every
  fix small, list each one in the write-up, and never weaken a check to make it pass. Do not change what a step
  measures.

## Before you start

1. Check that the clone has the plan (`docs/plans/2026-12-mac-plan.md`) and the probe, exactly these 38 files under
   `scripts/mac/gfx/`, and that they are unchanged: in that folder, `shasum -a 256 -c SHA256SUMS` must print `OK`
   for each of the other 37 files (or the owner gives you the commit hash the Linux session published, and
   `git log -1 --format=%H` matches it):
   - `README.md`, `SHA256SUMS`, `build-linux.sh`, `build-mac.sh`, `run-mac.sh`, `common.sh`, `check-needs.awk`,
     `dxvk-needs.txt`, `genvk.py`, `vkcaps.c`, `vkcaps_spv.h`, `d3d9probe.cpp`, `lrhost.c`
   - `dxvk-patches/0001-util_win32_compat.h-the-dlopen-shims-on.diff`,
     `dxvk-patches/0002-util_math.h-include-cstddef-for-size_t-l.diff`,
     `dxvk-patches/0003-d3d9-meson.build-no-GNU-version-script-o.diff`,
     `dxvk-patches/0004-dxvk_bind_mask.h-uint64_t-not-uintptr_t.diff`,
     `dxvk-patches/0005-util_env.cpp-getExePath-and-setThreadNam.diff`,
     `dxvk-patches/0006-vulkan_loader.cpp-on-macOS-a-named-libra.diff`,
     `dxvk-patches/0007-fillModeNonSolid-optional-D3D9-falls-bac.diff`
   - `reference/linux-d3d9probe-wayland-hidden.txt`, `reference/linux-d3d9probe-wayland-shown.txt`,
     `reference/linux-d3d9probe-wayland-lr-hidden.txt`, `reference/linux-d3d9probe-x11-hidden.txt`,
     `reference/linux-d3d9probe-x11-shown.txt`, `reference/linux-d3d9probe-x11-lr-hidden.txt`,
     `reference/linux-needs-icd-intel.txt`, `reference/linux-needs-icd-lvp.txt`,
     `reference/linux-needs-loader-intel.txt`, `reference/linux-needs-lr-icd-intel.txt`,
     `reference/linux-vkcaps-icd-intel.txt`, `reference/linux-vkcaps-icd-lvp.txt`,
     `reference/linux-vkcaps-loader-intel.txt`, `reference/linux-vkcaps-lr-icd-intel.txt`,
     `reference/linux-vkcaps-surface-wayland-main.txt`, `reference/linux-vkcaps-surface-wayland-thread.txt`,
     `reference/linux-vkcaps-surface-x11-main.txt`, `reference/linux-vkcaps-surface-x11-thread.txt`

   If the plan or the folder is missing, a file is missing or extra, or a checksum fails, stop and tell the owner:
   the Linux session has not published it yet, or not this version.
2. Note the free space on the clone's volume (`df -h .`, the "Avail" figure only). The full build needs roughly 1 to
   2 GB in `build/` (inferred: DXVK clone, SDL3, glslang and meson builds).
3. Show the owner the download table and ask which items they agree to. Ask about the window (see Rules).

## Downloads (each only with its option, and only if the owner agreed)

Addresses and sizes as recorded in `scripts/mac/gfx/README.md`. The release-asset addresses follow GitHub's usual form
and were not fetched by anyone yet.

| What | Option of `build-mac.sh` | Address | Size |
|---|---|---|---|
| KosmicKrisp, x86-64 and arm64 builds by the Sikarugir project, release 20261128_1 (a third party's build of Mesa, not Mesa's own release; needs macOS 26 or later) | `--download-kosmickrisp` | `https://github.com/Sikarugir-App/mesa-kosmickrisp/releases/download/20261128_1/kosmickrisp-x86_64.zip` and `.../kosmickrisp-arm64.zip` | x86-64 2,330,212 bytes; arm64 2,158,148 bytes (GitHub's releases API, read 2026-12-25) |
| MoltenVK 1.4.2 release (Khronos) | `--download-moltenvk` | `https://github.com/KhronosGroup/MoltenVK/releases/download/v1.4.2/MoltenVK-macos.tar` | 59.6 MB |
| Vulkan-Headers at DXVK 3.1.1's commit | `--download-vk-headers` | `https://github.com/KhronosGroup/Vulkan-Headers/archive/8864cdc896bbc2a9b6eb36b3218fc9ef57908d77.tar.gz` | not known |
| SDL3 3.4.22 source | `--download-sdl3` | `https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz` | 15,668,511 bytes, SHA-256 `60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427` (checked by the script) |
| DXVK 3.1.1 with submodules (git clone; a full clone of the same repositories if the shallow one fails) | `--download-dxvk` | `https://github.com/doitsujin/dxvk`, tag `v3.1.1`, commit `b1a1c99ab52b687cf950d62c88bc2fa316b41663`, and through its submodules five more: `https://github.com/Joshua-Ashton/mingw-directx-headers`, `https://github.com/KhronosGroup/Vulkan-Headers`, `https://github.com/KhronosGroup/SPIRV-Headers` (used twice), `https://github.com/doitsujin/libdisplay-info`, `https://github.com/doitsujin/dxbc-spirv` | about 72 MB for a full recursive clone; shallow is smaller |
| meson 1.3.2 (run from `build/`, never installed) | `--download-meson` | `https://github.com/mesonbuild/meson/releases/download/1.3.2/meson-1.3.2.tar.gz` | not known |
| glslang 15.1.0 source (built in `build/`) | `--download-glslang` | `https://github.com/KhronosGroup/glslang/archive/refs/tags/15.1.0.tar.gz` | not known |

Goal 1 needs the first three. Goal 2 needs all seven. The scripts record the size and SHA-256 of everything they
fetch (and the submodule commits of the DXVK clone); copy those figures into the write-up.

One more, only for item 6 of goal 3 and only if the owner agrees: the AntiStatic Recomp Toolkit,
`https://github.com/AntAir267/AntiStatic-Recomp-Toolkit`, at commit `d25ba47b3aed5440857643c29218168aae4fb567`
(`port/README.md` names it), fetched with `git` into `build/toolkit` (size not known; record it).

## Goal 1 (the main one): does a Vulkan driver work inside an x86-64 process under Rosetta?

    bash scripts/mac/gfx/build-mac.sh --download-kosmickrisp --download-moltenvk --download-vk-headers
    bash scripts/mac/gfx/run-mac.sh --no-d3d9

This builds `vkcaps` for arm64 and x86-64 and runs it on every Vulkan library in `build/gfx/drivers/` (Homebrew's
and any Vulkan SDK's are only looked at: `LOOK_n`). It also runs the x86-64 `vkcaps` in the game's process shape:
`lrhost.c`, a stub that owns 0x00010000-0x7FFFFFFF with a zero-fill segment, loads it as a dylib. Expected time:
well under an hour, most of it reading.

Answer each of these as yes, no or "could not tell", with the `summary.md` line it comes from:

1. Architectures of each library (`LIB_n ... archs=`, `LOOK_n ... archs=`), including Homebrew's
   `libMoltenVK.dylib` and, if present, `libSDL3` (`HOMEBREW_SDL3`). Also run `lipo -archs` on Homebrew's SDL3 and MoltenVK libraries yourself and record the output.
2. **Does the x86-64 KosmicKrisp load and make an instance and a device in the x86-64 `vkcaps` under Rosetta**
   (`VKCAPS_n_x86_64`)? Does the arm64 KosmicKrisp do so natively (`VKCAPS_n_arm64`)?
3. Which of DXVK 3.1.1's requirements does the device miss (`NEEDS_n_*`)? Expected from reading two nearby source
   states of the driver (not the release binary's own source): `fillModeNonSolid` only. Is BC texture compression
   reported?
4. Does `DEVICE_n_*` show a device made with DXVK's set (missing items left out), a pipeline time and
   `triangle: PASS`?
5. Does the KosmicKrisp zip contain a Vulkan loader (`KK_*_FILES` in `raw/build-status.txt`), and does the driver
   export `vkGetInstanceProcAddr` or only `vk_icd*` names (`exports=`)?
6. The same questions for MoltenVK's x86-64 slice, if it has one. Expected from MoltenVK's main branch (the v1.4.2
   release was not read): `geometryShader`, `shaderCullDistance`, `robustBufferAccess2` and `nullDescriptor`
   missing; depthClipEnable may be missing too in v1.4.2.
7. In the game's process shape (`VKCAPS_LR_n`, `LR_VKCAPS_n`): does the x86-64 driver still make the device and
   draw the triangle, is `low_foreign` 0 at entry, after the device and at the end (any `foreign` line names what
   landed in the game's range), how many regions are between 2 and 4 GB (`below4g`), and which signals have a
   handler after the driver loaded (`signals`; `2:ignore 3:ignore` come from the script; SIGUSR1 is 30, SIGSEGV 11,
   SIGBUS 10)? `LR.load_ms` includes Rosetta translating the dylib on its first launch.

If question 2 is "no" for x86-64: record the exact error text (`dlopen` message, Vulkan result code), whether arm64
worked, and whether MoltenVK's x86-64 slice worked. Do not go on to goal 2 with that driver. Do not try other drivers
or builds from other sources without asking the owner.

**Done means:** a results folder `results/mac-gfx/<stamp>-macos-arm64/` from this run with `summary.md` and `raw/`,
and the seven answers above in the write-up.

## Goal 2: the Direct3D 9 probe through DXVK on the x86-64 driver

Only if goal 1 gave at least one x86-64 driver with a device, and the owner agreed to the remaining downloads. If the
only such driver is MoltenVK, run goal 2 all the same: DXVK is then expected to refuse the device (four features
missing in MoltenVK's source), and how far it gets is still a result. Run it under the screen state of the Rules.

    bash scripts/mac/gfx/build-mac.sh --download-kosmickrisp --download-moltenvk --download-sdl3 --download-dxvk \
        --download-meson --download-glslang --sdl3 --dxvk
    bash scripts/mac/gfx/run-mac.sh            # or with --hidden if the owner does not want the window now

This builds SDL3 3.4.22 as a universal library, glslang and meson in `build/`, and DXVK 3.1.1 for x86-64 with the seven
diffs in `scripts/mac/gfx/dxvk-patches/`. Expected time: an hour or more (inferred; nothing has been timed on this
Mac). Record the build time of each part from the logs.

Answer, with the line each comes from:

1. Did each of the seven diffs apply, and did DXVK and its `dxbc-spirv` subproject configure and build for x86-64
   (`dxvk_CONFIGURE`, `dxvk_BUILD` in `raw/build-status.txt`)? For any failure: the first error, and the smallest fix
   you made to the diff or the script.
2. Can SDL3 make a Vulkan surface with the driver on the main thread, on a second thread, and through the shim when
   the driver has no `vkGetInstanceProcAddr` of its own (`SURFACE_*`, `SURFACE_*_thread`, `_SHIM`)? A failure on the
   second thread is expected and harmless (the client does its window work on the main thread).
3. Does `d3d9probe` report `RESULT PASS` through each x86-64 driver (`D3D9_dxvk_n`)? List every step that did not
   pass with its message.
4. How many of the 434 adapter answers differ from Linux (`D3D9_dxvk_n_ANSWERS`, `q-diff.txt`)? List the differing
   questions.
5. Frame times (median and worst) with and without vsync, and the time of the first draw with a new shader pair
   (first and repeat): the size of first-use stutter. The window's pixel density and display scale (`STEP 08`).
   Which display the window was on, and whether the screen was awake, unlocked and the window uncovered. The probe
   is a bare program, not an `.app`: ask the owner whether its window came to the front, took keyboard focus and
   showed a Dock icon.
6. In the game's process shape (`D3D9_LR_dxvk_n`, `LR_D3D9_dxvk_n`, hidden window): `RESULT PASS`? `low_foreign` 0
   after the device and after the frames? Which signals have a handler?

**Done means:** a second results folder from the full run, and the six answers in the write-up. A failure is a
result too: write down how far it got and what stopped it.

## Goal 3 (optional, only if time is left): cheap questions only this Mac can answer

Each needs at most a small C probe or a shell line, no game files, no private data and no download. Put new probes
in `scripts/mac/probes/` (one file per subject, for example `probes/macq-link.c`) and a script
`scripts/mac/mac-q.sh` that builds and runs them all for x86-64 under Rosetta (and arm64 where it says so), writes
`results/mac-q/<UTC stamp>-macos-arm64/summary.md` plus `raw/`, records every failure as data and goes on, and
scrubs with the same approach as `scripts/mac/gfx/common.sh`. Bash 3.2 and BSD tools. Do them in this order and
stop when time runs out:

1. **Tools:** `bash --version`, `ld -v`, whether `man ld` mentions any wrap option; presence of `sha256sum`, `shasum`,
   `timeout`, `gtimeout`, `meson`, `glslangValidator`, `patch` (and `patch --version`), GNU `time`; whether
   `python3 -c 'import capstone'` and `python3 -c 'import unicorn'` work (do not install them); `ulimit -n` soft and hard in Terminal;
   `sysctl kern.maxfilesperproc kern.maxfiles`; whether the clone's volume is case-sensitive (from `diskutil info`,
   record only the file system personality line).
2. **Linker** (`-arch x86_64`, a dylib built from three objects): an undefined weak reference from one object to a
   function no object defines, linked with and without `-Wl,-U,_name` (does it link; is the pointer NULL at run
   time); a weak default definition overridden by a strong one in another object (which one runs); a table in
   section `__DATA,api_names` filled from three objects and found through `section$start$__DATA$api_names` and
   `section$end$__DATA$api_names`; whether `-ldl`, `-Wl,-map,<file>` and `-Wl,-rpath,@loader_path/lib` are accepted.
3. **Memory** (start from `scripts/mac/probes/lrstub.c`, the stub recipe of the second run): in the stub's segment,
   does `madvise(MADV_ZERO)` (value 11 in xnu's header) zero a 64 KiB piece, and its cost against
   `mmap(MAP_FIXED)` over the piece; a stub whose segment reaches 0xFFFF0000 instead of 0x80000000: does it link and
   start, and where do the program dylib, the loader and Rosetta's runtime mapping land then; touching a `PROT_NONE`
   page in the range: SIGBUS or SIGSEGV, `si_addr`, and whether the handler's context has `__ss.__rip` set.
4. **Time and threads:** `nanosleep` towards an absolute `CLOCK_MONOTONIC` target of 1 ms and 16.7 ms (100 samples
   each: median and worst overshoot); `pthread_cond_timedwait_relative_np` with a 10 ms timeout returns after about
   10 ms; cost of a `__thread` variable read and write from inside a dylib; cost of an uncontended recursive
   `pthread_mutex` lock and unlock; `sendmsg` with `MSG_NOSIGNAL` to a closed peer of a `socketpair`: SIGPIPE or
   `EPIPE`; does `SO_NOSIGPIPE` change it.
5. **x87 design:** cost per operation of a loop of the form
   `r = ((fcw & 0x0e00) | (mxcsr & 0x6000)) == 0x0200 ? a + b : slow(a, b)` (the planned fast-path test, with `fcw`
   and `mxcsr` in memory) against the plain `a + b` loop in SSE2 double; cost of `ldmxcsr` and `stmxcsr`. Reuse the
   style of `scripts/mac/probes/bench.c` (volatile sinks, calls through a volatile pointer, a child process per loop).
6. **Syntax check of our own tree** (only with the toolkit download the owner agreed to): in `build/toolkit-check/`,
   a copy of the toolkit at the commit above with the series of `port/toolkit-patches` applied (`git apply`, in the
   order of `port/toolkit-patches/series-client`; record each that fails) plus `port/src`; then
   `clang -arch x86_64 -fsyntax-only` on every runtime and host C file with the include paths of
   `port/scripts/build.py`. Record the errors per file as data (file, line, first message); fix nothing.

Not in this session: a key logger window or anything else on screen beyond `d3d9probe`, anything with sound.

**Done means:** `results/mac-q/<stamp>/` from one final run of `scripts/mac/mac-q.sh`, and a table per subject in the
write-up.

## What to deliver

- The results folders: `results/mac-gfx/<stamp>-macos-arm64/` (goal 1, and goal 2 if run) and, if goal 3 was done,
  `results/mac-q/<stamp>-macos-arm64/`. Only the final runs; delete trial folders, and say in the write-up that you
  did.
- Fixes to the probe under `scripts/mac/gfx/`, and the new files of goal 3 under `scripts/mac/`.
- `docs/experiments/2026-12-mac-gfx.md`: what was run (the exact commands), the downloads with sizes and SHA-256 as
  recorded, the screen state during goal 2, what macOS wrote outside the clone that you noticed, the answers to the questions of each goal with their source lines, the probe's faults you fixed, what
  failed, what was not checked, and two lists: "Questions for the Linux session" and "Questions for the owner".
  Start it with a summary of at most eight lines whose first line says yes, no or "could not tell" to: does a Vulkan
  driver make a device inside an x86-64 process under Rosetta on this Mac.
- Before each commit, check for private details. Skip empty values (an empty pattern matches every line):

      for v in "$(id -un)" "$HOME" "$(id -F 2>/dev/null)" "$(scutil --get ComputerName 2>/dev/null)" \
               "$(scutil --get LocalHostName 2>/dev/null)" "$(scutil --get HostName 2>/dev/null)"; do
          [ -n "$v" ] && grep -rIn -F -e "$v" results/mac-gfx results/mac-q docs/experiments scripts/mac
      done

  and look for UUIDs and serial numbers in the results. Fix anything found, then commit. DXVK's logs are renamed
  from `.log` to `.log.txt` by `run-mac.sh` after its scrub, because the repository's `.gitignore` leaves out `*.log`.
- Ask the owner before you push.

## How to reach the Linux session

The Linux session reads the repository. After the owner has approved the push, tell the owner the commit hash and the
write-up's file name in one line, so that they can pass it on. If your tools let you send a message to the Linux
session directly, send only that one line (commit hash and file name); everything else belongs in the write-up.
Do not send results, logs or anything personal in a message.
