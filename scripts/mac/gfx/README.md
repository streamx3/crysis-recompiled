# Mac graphics probe

A small, self-contained set of programs and scripts that settles, on the owner's Mac, whether the client's graphics
route can work there: the game's Direct3D 9 calls, through DXVK 3.1.1 built natively, on a Vulkan driver that runs
on Metal, inside an **x86-64 process under Rosetta 2** (the only route the earlier Mac tests left open; see
`docs/experiments/2026-12-mac-test.md` and `2026-12-mac-test-2.md`).

It uses no game code, no game data and no toolkit code. Every shader is written by hand in the source, every
texture is made by the program.

**First run on a Mac: 2026-12-25** (M1 Pro, macOS 27.3): `docs/experiments/2026-12-mac-gfx.md`. Everything built,
and the KosmicKrisp route passed with a hidden window after one more DXVK patch (0008). The programs were first built
and run on Linux x86-64 (an Intel Meteor Lake GPU with Mesa, DXVK 3.1.1 native, SDL3 3.4.22); their outputs there are
in `reference/`. Every step of the Mac scripts records its failure and the next step still runs.

## The parts

| Part | Files | What it answers |
|---|---|---|
| P1 vkcaps | `vkcaps.c`, `genvk.py`, `vkcaps_spv.h` | Does a Vulkan library load in this process (arm64 native, x86-64 under Rosetta)? What does its device offer: every feature flag the headers know (core 1.0 to 1.4 and the extension structures DXVK asks for), properties and limits, extensions, memory, queues, format support for the formats the game uses. Can it make a device with exactly DXVK 3.1.1's required set, compile a pipeline (with the time) and draw a triangle that reads back right? With `--surface`: can SDL3 make a Vulkan surface on a window, on the main thread and on a second thread, and which present modes does it offer? |
| P2 dxvk-needs | `dxvk-needs.txt`, `check-needs.awk` | DXVK 3.1.1's requirement list in machine-readable form (each with its file and line in DXVK), and a verdict per requirement for one vkcaps output: would unpatched DXVK accept the device, and which missing items does the Direct3D 9 path really use. |
| P3 d3d9probe | `d3d9probe.cpp`, `dxvk-patches/*.diff` | The game's kind of Direct3D 9 work through DXVK on an SDL3 window, in numbered steps that each print PASS, FAIL, INFO or SKIP: the 434 adapter questions the game asks (CheckDeviceFormat and the rest; the same lines as the client bridge's inventory), the devices the game makes, clear, a fixed-function triangle, shader model 2 and 3 shader pairs, instancing, floating-point render targets, a D24S8 depth texture sampled with a comparison, DXT1/3/5 and ATI2 textures, StretchRect and ColorFill, occlusion and event queries, a dynamic vertex buffer, Reset to another size, presenting frames with and without vsync. Each drawing step reads the picture back, prints pixel values and a checksum, and writes a picture. |
| P1b the game's process shape | `lrhost.c` | The same vkcaps and d3d9probe, built as a library with `lr_main` and run by a small stub that owns 0x00010000-0x7FFFFFFF before any other code runs (the recipe of the second Mac test: a zero-fill segment on macOS; a `PROT_NONE` reservation on Linux). Does the driver, Metal, AppKit and the rest still work with the low 2 GB taken, and does anything land in that range? It prints the regions it finds there, the regions between 2 and 4 GB, and the signals that have a handler, at entry, after the device, after the frames and at the end. |
| P4 scripts | `build-linux.sh`, `build-mac.sh`, `run-mac.sh`, `common.sh` | Build and run everything; on the Mac, write `results/mac-gfx/<stamp>-macos-arm64/` with `summary.md` first and every raw output in `raw/`, scrubbed of private details the same way as `scripts/mac/mac-test.sh`. |

`dxvk-patches/` holds 8 small changes to DXVK 3.1.1 that a macOS build needs (they apply cleanly to v3.1.1 and
compile for x86-64 with Apple clang 21): the `__unix__` gate of the dlopen shims, `<cstddef>`, no GNU
`--version-script` on macOS, no layer query when a driver has no such function,
`uint64_t` in the binding mask, `getExePath` and the thread name on macOS, a macOS way to find the Vulkan library
(a library named by `DXVK_NATIVE_VULKAN_LIBRARY`, then a `vkGetInstanceProcAddr` already in the process, then the
dylib names), and `fillModeNonSolid` made optional with a solid fallback (KosmicKrisp lacks it in the two source states read,
Mesa main and the Sikarugir build's Mesa copy, not in the release binary itself, which the probe checks; the game
used solid fill only in every run inventoried). Public DXVK pull requests 5962, 6000 and 5824 contain fixes of the same kind; these
were written from our own reading of the v3.1.1 source.

## Running it on the Mac

Needs the Xcode Command Line Tools, cmake, ninja, python3, pkg-config (all in the owner's Homebrew list) and
Rosetta 2. Meson and glslang are fetched and run from `build/` when asked. Nothing is installed, no setting is
changed, no `sudo`; everything is written under `build/gfx/` and `results/mac-gfx/` of the clone.

The ten-minute question first (does a Vulkan driver work under Rosetta at all; no DXVK):

    bash scripts/mac/gfx/build-mac.sh --download-kosmickrisp --download-moltenvk --download-vk-headers
    bash scripts/mac/gfx/run-mac.sh --no-d3d9

Then everything (SDL3 and DXVK are built for x86-64; this takes a while):

    bash scripts/mac/gfx/build-mac.sh --download-kosmickrisp --download-moltenvk --download-sdl3 --download-dxvk \
        --download-meson --download-glslang --sdl3 --dxvk
    bash scripts/mac/gfx/run-mac.sh

Other options: `--vk-lib PATH` / `--vk-lib-arm64 PATH` (a Vulkan library or driver you already have, for example
from a Vulkan SDK), `--sdl3-src DIR`, `--dxvk-src DIR` (no download), `--dxvk2-ref REF` (a second DXVK at another
git tag or commit, for comparison), `run-mac.sh --hidden` (no window shown; the vsync step is then skipped).
`--help` on each script lists everything.

d3d9probe shows a small window for a few seconds per driver. No screen picture is taken on the Mac (that would need
the screen-recording permission); the pictures are the program's own read-backs. The frame times and the vsync step
only mean something with the display awake and unlocked and the window not covered (INFERRED: a hidden or covered
Metal layer may hand out frames at another pace or not at all).

What macOS itself writes outside the clone, not the scripts: Rosetta's translations of every x86-64 program and
library that runs (a system folder), probably Metal's shader cache (a per-user cache folder: INFERRED), and a crash
report if a program crashes (INFERRED).

`SHA256SUMS` lists the SHA-256 of every other file here; `shasum -a 256 -c SHA256SUMS` in this folder checks them.

### Downloads (only with the option that names them)

| What | Option | Address | Size |
|---|---|---|---|
| SDL3 3.4.22 source | `--download-sdl3` | https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz | 15,668,511 bytes, SHA-256 `60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427` (the same archive the Linux client uses; the script checks the hash) |
| DXVK 3.1.1 with submodules | `--download-dxvk` | `git clone --depth 1 --branch v3.1.1 --recurse-submodules --shallow-submodules https://github.com/doitsujin/dxvk` (a full clone with `--dxvk2-ref`, or when the shallow one fails). The submodules fetch five more repositories: https://github.com/Joshua-Ashton/mingw-directx-headers, https://github.com/KhronosGroup/Vulkan-Headers, https://github.com/KhronosGroup/SPIRV-Headers (twice: DXVK's and dxbc-spirv's own), https://github.com/doitsujin/libdisplay-info, https://github.com/doitsujin/dxbc-spirv (DXVK's `.gitmodules` and dxbc-spirv's) | a full recursive clone is about 72 MB on disk (our Linux copy); a shallow one is smaller |
| meson 1.3.2 | `--download-meson` | https://github.com/mesonbuild/meson/releases/download/1.3.2/meson-1.3.2.tar.gz | not known here (the script records size and SHA-256) |
| glslang 15.1.0 source | `--download-glslang` | https://github.com/KhronosGroup/glslang/archive/refs/tags/15.1.0.tar.gz | not known here (recorded) |
| Vulkan-Headers at DXVK 3.1.1's submodule commit | `--download-vk-headers` | https://github.com/KhronosGroup/Vulkan-Headers/archive/8864cdc896bbc2a9b6eb36b3218fc9ef57908d77.tar.gz | not known here (recorded) |
| KosmicKrisp (Mesa's Vulkan on Metal), x86-64 and arm64 builds by the Sikarugir project, release 20261128_1 | `--download-kosmickrisp` | https://github.com/Sikarugir-App/mesa-kosmickrisp/releases/download/20261128_1/kosmickrisp-x86_64.zip and `.../kosmickrisp-arm64.zip` | x86_64: 2,330,212 bytes; arm64: 2,158,148 bytes (GitHub's releases API, read 2026-12-25) |
| MoltenVK 1.4.2 release | `--download-moltenvk` | https://github.com/KhronosGroup/MoltenVK/releases/download/v1.4.2/MoltenVK-macos.tar | 59.6 MB |

The release-asset addresses follow GitHub's usual form from the release and file names read on the project pages
on 2026-12-25; they were not fetched from here. If one fails, the error is recorded and an address can be given
with the environment variables `GFX_URL_SDL3`, `GFX_URL_DXVK`, `GFX_URL_MESON`, `GFX_URL_GLSLANG`, `GFX_URL_VKH`,
`GFX_URL_KK_X86`, `GFX_URL_KK_ARM`, `GFX_URL_MVK`. The KosmicKrisp zips are a third party's builds of Mesa, not
Mesa's own release; the MoltenVK tar is Khronos' own release.

## Reading the results

`results/mac-gfx/<stamp>/summary.md` holds one line per finding; `raw/` has the full outputs.

| Line | What a good answer looks like | What it means |
|---|---|---|
| `LIB_n`, `LOOK_n` | `archs=x86_64` (or both) for the library used under Rosetta | `LIB_n`: the libraries in `build/gfx/drivers/` (the listed downloads and `--vk-lib`), which the later steps load and run. `LOOK_n`: Homebrew's and a Vulkan SDK's, only looked at with `lipo`, `nm`, `otool` and `shasum`, never loaded; Homebrew's arm64 bottles are expected to show `arm64` only. An x86-64 process can only load x86-64 code. `deps=` lists what the library links against. `exports=` tells whether the library has its own `vkGetInstanceProcAddr` (a loader, MoltenVK) or only `vk_icd*` (a Mesa driver: then DXVK and SDL3 need the patch 0006 and the shim, see below). |
| `VKCAPS_n_x86_64` | `instance VK_SUCCESS`, `devices 1`, `rosetta yes`, a device name | **The central question**: the driver works inside a Rosetta process. Compare with `VKCAPS_n_arm64` of the arm64 build of the same driver: if arm64 works and x86-64 does not, the fault is Rosetta's or the x86-64 build's. `as DXVK makes the instance` counts the devices without portability enumeration (DXVK 3.1.1 does not enable it; MoltenVK through a loader would show 0 there). |
| `VKCAPS_LR_n`, `LR_VKCAPS_n` | the same device and `triangle: PASS` as `VKCAPS_n_x86_64`; `low_foreign=0` at every point | The driver works with the low 2 GB taken, as in the game's process, and nothing it, Metal or the system mapped landed there. Any `foreign` line under it names a region in the game's range (address, protection, tag, file). `below4g` counts regions between 2 and 4 GB (host memory that the runtime must not take for a game address). `signals` lists signals with a handler; `2:ignore 3:ignore` come from the script starting the probe in the background. |
| `NEEDS_n_*` | `failed: feat:core.fillModeNonSolid` only, `used by D3D9: none` | Unpatched DXVK 3.1.1 refuses any device that fails one requirement (`accepted ... as is: no`). Items tagged `wire`, `swvp` or `notd3d9` in `dxvk-needs.txt` are not used by the game's Direct3D 9 path and a patch can make them optional (0007 does it for `fillModeNonSolid`). Anything listed under `used by D3D9` (robustness2, null descriptors, ...) is a real blocker. |
| `DEVICE_n_*` | `VK_SUCCESS`, `triangle: PASS`, a pipeline time | The driver makes a device with DXVK's feature set (missing ones left out) and renders correctly in this process. The pipeline time is one trivial pipeline; the game compiles about 700 shaders. |
| `SURFACE_n_*` | `sdl_vulkan_load=ok`, `create=ok`, present modes with `IMMEDIATE` and `FIFO` | SDL3 can put a Vulkan surface on a window with this driver. `_thread`: the same on a second thread (macOS wants window work on the main thread; a failure there is expected and harmless, the client does its window work on the main thread). `_SHIM`: the same through the program's own `vkGetInstanceProcAddr`, needed when the driver has none. |
| `GPU`, `DISPLAYS` | the chipset, Metal and the resolution lines | Only these lines of `system_profiler SPDisplaysDataType` are kept (the full report names the displays). The `window` step of d3d9probe adds the window's pixel density and display scale (2 on a Retina screen). |
| `D3D9_dxvk_n` | `RESULT PASS` | Every step with a right answer passed. The lines under it list every step that did not pass, the frame times and the time of the first draw with a new shader pair (the stutter number). |
| `D3D9_LR_dxvk_n`, `LR_D3D9_dxvk_n` | `RESULT PASS` (hidden window, so one step is skipped), `low_foreign=0` | d3d9probe in the game's process shape, with SDL3, AppKit, DXVK and the driver in the process. `after_frames` is after the 120 frames of the present step. |
| `D3D9_dxvk_n_ANSWERS` | `0 differ` | The 434 adapter answers are the same as on Linux. Differences are not failures, but each one can change what the game does (formats, sample counts): read `q-diff.txt`. |

A pass means: this probe's operations work, with this driver, in an x86-64 process under Rosetta, through the
patched DXVK. It does not mean the game runs: the game needs the runtime's macOS port, the Rosetta low-memory
recipe and much more. A failure in an early step usually explains every later one.

On Linux (the reference): every vkcaps run accepted all 60 requirements and drew the triangle right (Intel driver
through the loader, Intel and llvmpipe drivers loaded directly); d3d9probe passed every step on a headless weston
(window shown and hidden), and its adapter answers equal the 336 answers recorded in a real game run on the same
machine. On Xvfb the vsync step hangs (Xvfb has no display refresh) and the watchdog reports it as `FAIL HUNG`;
that is the X server, not the probe.

## Files in reference/

- `linux-vkcaps-loader-intel.txt`, `linux-vkcaps-icd-intel.txt`, `linux-vkcaps-icd-lvp.txt`: vkcaps through the
  Vulkan loader, and with the Intel and llvmpipe drivers loaded directly (the way a Mesa driver such as KosmicKrisp
  would be loaded on the Mac); `linux-needs-*.txt`: check-needs.awk on each.
- `linux-vkcaps-surface-{wayland,x11}-{main,thread}.txt`: the surface checks.
- `linux-d3d9probe-{wayland,x11}-{shown,hidden}.txt`: d3d9probe; `run-mac.sh` compares the Mac's adapter answers
  with `linux-d3d9probe-wayland-shown.txt`.
- `linux-vkcaps-lr-icd-intel.txt`, `linux-needs-lr-icd-intel.txt`, `linux-d3d9probe-{wayland,x11}-lr-hidden.txt`:
  the same in the game's process shape (`lrhost.c`); every `low_foreign` and `below4g` is 0 on Linux.

Device identifiers (UUIDs) are removed from these files and from the Mac results.

## Where the DXVK diffs come from

The first seven diffs in `dxvk-patches/` were written on Linux for this probe against DXVK 3.1.1. The eighth was
written on the Mac: with a driver loaded directly, DXVK called `vkEnumerateInstanceLayerProperties`, for which
KosmicKrisp returns NULL, and crashed. The faults the first seven address were reported, and fixes for them proposed,
in DXVK's own pull requests 5962 (build
fixes), 6000 (executable path and Vulkan library names; merged after 3.1.1) and 5824 (thread name form, optional
`fillModeNonSolid` with a solid fallback). `docs/mac/graphics-route.md`, section 1.5, lists each fault with its
file and line.

## Building on Linux

    DXVK_PREFIX=<DXVK native install> SDL3_PREFIX=<shared SDL3 install> DXVK_SRC=<DXVK source> \
        BUILD=<output folder> bash scripts/mac/gfx/build-linux.sh

It also builds `vkcaps-lr` and `d3d9probe-lr` (the stub) with `vkcaps-lr.so` and `d3d9probe-lr.so` beside them.
Then run `vkcaps --needs dxvk-needs.txt`, `vkcaps-sdl --surface`, and `d3d9probe` on a display (a headless weston
works; on Xvfb the Intel driver needs `MESA_VK_WSI_DEBUG=sw`).
