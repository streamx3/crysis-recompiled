# The graphics route on the Mac: our bridge, DXVK, Vulkan on Metal, inside an x86-64 process under Rosetta 2

Written 2026-12-25 on the Linux workbench. Nothing here was run on a Mac. Nothing was compiled.
Every web page and source file named below was read on 2026-12-25 (UTC) unless a date says otherwise.
Labels: **MEASURED** (a run on the Mac, under `results/mac-test`), **SOURCE** (read in a file, with line),
**DOC** (an official page or project page, with its address), **INFERRED** (my deduction or memory),
**UNKNOWN** (nobody here knows; it becomes a question for the Mac session).

Driver sources read: Mesa's `src/kosmickrisp/vulkan/kk_physical_device.c` on main (last commit on that file
c960fe898aa0, 2026-11-23) and in the Mesa tree that the Sikarugir KosmicKrisp build uses (1c853169); MoltenVK's
`MoltenVK/MoltenVK/GPUObjects/MVKDevice.mm` on main (last commit on that file a81425051d17, 2026-10-03).
Our own files are named by their path in the toolkit (`runtime/d3d9/...`) or in DXVK 3.1.1 (`src/...`).

## 0. Answer in short

1. **Our DXVK (3.1.1) will not start on MoltenVK.** MoltenVK reports four features as missing that DXVK 3.1.1
   requires: `geometryShader`, `shaderCullDistance`, `robustBufferAccess2` and `nullDescriptor` (SOURCE, section 2.1).
   The last two are used all through DXVK's core; making them optional is a large change. The DXVK maintainers
   also said they will not support the portability subset that MoltenVK needs (DOC, PR 5963, section 3).
2. **Our DXVK (3.1.1) on KosmicKrisp (Mesa's Vulkan on Metal) misses one required feature:**
   `fillModeNonSolid` (SOURCE: absent from `kk_physical_device.c`, main and the Sikarugir build). The game never
   uses it: every inventory of game runs shows `FILLMODE = 3` (solid) only (SOURCE, section 8). A Mesa change that
   adds it is open as a draft (Mesa MR 47642, 2026-12-19). Everything else DXVK 3.1.1 requires is present in
   KosmicKrisp main by source reading, including `geometryShader` (emulated), `depthClipEnable`, robustness2 with
   null descriptors, and 256 bytes of push data.
3. **DXVK 3.1.1 does not build or run on macOS without about 10 small changes** (SOURCE plus DOC: DXVK PRs 5962,
   6000, 5824; section 1.5). They are build fixes and two run-time fixes; none touches Direct3D 9 behaviour.
4. **The Mac-specific blocker for us is the architecture, not the API:** our program is x86-64 under Rosetta, so
   every library in the process must be x86-64. The owner's Homebrew is arm64; its SDL3 and MoltenVK cannot be
   loaded (INFERRED from Homebrew's bottle list, section 2.4). KosmicKrisp needs macOS 26 or later; x86-64 builds of
   it exist (Sikarugir-App/mesa-kosmickrisp, automated, `kosmickrisp-x86_64.zip`, 2.3 MB, release 20261128_1,
   DOC). Whether KosmicKrisp works inside a Rosetta process is not proven; that the Sikarugir project builds an
   x86-64 copy for Wine (which runs x86-64 under Rosetta) is a strong hint, not proof (INFERRED).
5. **What I would try first:** DXVK 3.1.1 (our pin) plus the macOS patches plus a one-feature relaxation
   (`fillModeNonSolid` optional, solid fill when absent), on an x86-64 KosmicKrisp, with an x86-64 SDL3 built from
   the same SDL3 3.4.22 source we use on Linux. The cheapest experiment that settles it is in two steps
   (section 7): (1) a capability dump, a small C program built for x86-64 and for arm64, loading each driver
   directly; it needs no DXVK and about 10 minutes; (2) a native x86-64 Direct3D 9 probe through the patched
   DXVK, with the game's formats and shader models.

## 1. What our DXVK needs

### 1.1 Version, source, build

- DXVK **v3.1.1**, commit `b1a1c99ab52b687cf950d62c88bc2fa316b41663`, "[meta] Release 3.1.1", 2026-09-15 (SOURCE:
  `git log` in the DXVK source folder; `RELEASE` = 3.1.1). Submodule `subprojects/dxbc-spirv` at `bf14419e5fa7`,
  2026-09-09. The release date is after my training data: everything about this version here is read from the source.
- Built with the toolkit's `tools/d3d9/build_dxvk.sh` through the DXVK source folder with **no
  patches** ("patches: none", end of `build-3.log`). Options: `-Denable_d3d9=true`, d3d8/d3d10/d3d11/dxgi off,
  `-Dnative_sdl3=enabled`, sdl2 and glfw disabled (SOURCE: `build_dxvk.sh` lines 102-105).
- Window system back end: **SDL3** (`DXVK_WSI_DRIVER=SDL3`, set by the bridge, `d3d9.c:567`). Our SDL3 is 3.4.22
  (SOURCE: the DXVK source folder).
- The only change of ours on this machine is outside DXVK: the wrapper copies the library to the names the
  links would have had (exFAT has no symlinks; `build-dxvk-plain.sh` lines 11-16).
- The toolkit holds five optional DXVK patches (`third_party/dxvk/`: soft-shadows, depth-texture, live-options,
  texbem, windowed-gamma). The client uses none of them.

### 1.2 What the bridge depends on

The bridge (the toolkit's `runtime/d3d9`, README.md) depends on DXVK only through:

- `dlopen("<program folder>/lib/libdxvk_d3d9.so.0")` and `dlsym("Direct3DCreate9")` (`d3d9.c:560-596`); the
  optional `DXVK_D3D9SetSamplerAnisotropy` / `DXVK_D3D9SetShadowFilter` come from the live-options patch and are
  absent in our build (the bridge copes, `d3d9.c:597-598, 535`).
- DXVK's headers `<prefix>/include/dxvk` (d3d9.h and the native windows.h), read by `tools/d3d9/d3d9gen.py` to make
  the 32/64-bit wrappers. They are the same on macOS x86-64 (both LP64; INFERRED).
- DXVK settings by environment: `DXVK_CONFIG` with `d3d9.samplerAnisotropy`, `d3d9.shadowFilter`,
  `d3d9.presentInterval`, `d3d9.customVendorId/DeviceId/DeviceDesc` (`d3d9.c:567-590`); `DXVK_LOG_PATH`.
- A window handle that is an `SDL_Window *` (`d3d9_bridge.h:42`), the same SDL3 library that the runtime's
  `win.c` uses. DXVK opens SDL3 by name: `libSDL3.so.0` on Linux, `libSDL3.0.dylib` on Apple
  (SOURCE: `src/wsi/sdl3/wsi_platform_sdl3.cpp:13-19`, already has an `__APPLE__` branch).

Linux-only items in the bridge: **2**. `readlink("/proc/self/exe")` (`d3d9.c:562`) and the file name
`libdxvk_d3d9.so.0` (`d3d9.c:566`). Its SSE4.1 streaming read (`d3d9.c:1451-1470`) is fine under Rosetta
(MEASURED: Rosetta's cpuid reports SSE4.2, `docs/experiments/2026-12-mac-test.md` table).

Two bridge findings that matter on Linux as well:

- The bridge sets `DXVK_STATE_CACHE_PATH` (`d3d9.c:571`), which DXVK 3.1.1 no longer reads (no use of it in the
  source tree). It does not set **`DXVK_SHADER_CACHE_PATH`**, so DXVK's shader cache goes to `$XDG_CACHE_HOME/dxvk` or
  `$HOME/.cache/dxvk` (SOURCE: `src/dxvk/dxvk_shader_cache.cpp:612-630`), not the user folder. On the Mac that is
  a write outside the clone. Fix in the bridge: set `DXVK_SHADER_CACHE_PATH` beside `DXVK_LOG_PATH`.
- DXVK 3.1.1 creates no `VkPipelineCache` at all (no `vkCreatePipelineCache` in `src/`). Its own on-disk cache
  holds its intermediate shader code, not driver pipelines (`dxvk_shader_cache.h`, class comment).

### 1.3 Vulkan version

DXVK 3.1.1 asks for **Vulkan 1.3**: `DxvkVulkanApiVersion = VK_API_VERSION_1_3` (`src/dxvk/dxvk_instance.h:12`),
used as the instance's `apiVersion` (`dxvk_instance.cpp:249`) and as the device minimum
(`dxvk_device_info.cpp:110, 747`).

### 1.4 Required device features and extensions

The list DXVK enforces is in `src/dxvk/dxvk_device_info.cpp`, `getFeatureList()`, lines 816-1090; an entry with
`true` is required, and `checkDeviceCompatibility()` (lines 746-772) skips any device that lacks one
(`dxvk_device_filter.cpp:54-56`: "Skipping: ..."). There is one list for all front ends: building only Direct3D 9
does not lower it. The file `VP_DXVK_requirements.json` describes the same as Vulkan profiles ("d3d9_baseline").

Required (all 53 entries with `true`; line numbers in `dxvk_device_info.cpp`):

| Group | Required | Does the Direct3D 9 path use it? (grep of `src/d3d9`) |
|---|---|---|
| 1.0 core | depthBiasClamp 826, depthClamp 828, dualSrcBlend 830, **fillModeNonSolid 831**, fragmentStoresAndAtomics 832, fullDrawIndexUint32 833, **geometryShader 834**, imageCubeArray 835, independentBlend 836, multiDrawIndirect 839, multiViewport 840, occlusionQueryPrecise 841, robustBufferAccess 843, sampleRateShading 844, samplerAnisotropy 845, shaderClipDistance 846, **shaderCullDistance 847**, shaderImageGatherExtended 849, shaderInt16 850, shaderInt64 851, shaderSampledImageArrayDynamicIndexing 853, textureCompressionBC 868 | geometryShader: only for software vertex processing (`d3d9_swvp_emu.cpp:60-64`, `d3d9_device.cpp:3334-3375`); the game creates its device with hardware vertex processing (section 8). fillModeNonSolid: only for D3DFILL_WIREFRAME/POINT (`d3d9_util.cpp:242`); the game uses solid only. Clip distances: user clip planes. Cull distance, dual-source blend, multi-viewport, multi-draw-indirect, int64: not referenced by the D3D9 front end; required by the common device creation (INFERRED: for Direct3D 11). |
| 1.1 | shaderDrawParameters 873, storageBuffer16BitAccess 874 | common |
| 1.2 | bufferDeviceAddress 877, descriptorIndexing 878, storageBuffer8BitAccess 879, descriptorBindingSampledImageUpdateAfterBind 889, descriptorBindingUpdateUnusedWhilePending 890, descriptorBindingPartiallyBound 891, hostQueryReset 893, runtimeDescriptorArray 894, samplerMirrorClampToEdge 896, scalarBlockLayout 897, shaderInt8 899, timelineSemaphore 902, uniformBufferStandardLayout 903, vulkanMemoryModel 904 | common |
| 1.3 | inlineUniformBlock 906, computeFullSubgroups 907, dynamicRendering 908, maintenance4 909, shaderDemoteToHelperInvocation 912, shaderZeroInitializeWorkgroupMemory 913, subgroupSizeControl 914, synchronization2 915 | common |
| Extensions | VK_EXT_depth_clip_enable / depthClipEnable 932, VK_EXT_robustness2 / **robustBufferAccess2 988, nullDescriptor 990**, VK_KHR_load_store_op_none 1032, VK_KHR_maintenance5 1035, VK_KHR_maintenance6 1036, VK_KHR_swapchain 1062 | null descriptors are used by the core for every unbound resource (`nullDescriptor` appears in 3 core files) |
| Limit | 256 bytes of push data unless descriptor heaps are on (`dxvk_device_info.cpp:768-769`, `dxvk_limits.h:22`) | common |
| Queue | a graphics queue (line 752) | |

Instance: DXVK enables what the WSI asks for (SDL3 on Cocoa: `VK_KHR_surface`, `VK_EXT_metal_surface`, SOURCE:
SDL3 `src/video/cocoa/SDL_cocoavulkan.m`, `Cocoa_Vulkan_GetInstanceExtensions`). DXVK 3.1.1 does **not** enable
`VK_KHR_portability_enumeration` (no "portability" in `src/`), so a Vulkan loader hides portability drivers such
as MoltenVK (DOC: MoltenVK Runtime User Guide, "portability enumeration").

Optional features that change behaviour (selected; all `false` in the same list):

- `VK_EXT_graphics_pipeline_library`: with it, pipelines are compiled when the game creates its shaders; without
  it, at first draw, so first-use stutter (DOC: DXVK `README.md`, "Graphics Pipeline Library").
- `VK_EXT_depth_bias_control`: depth bias semantics when D24 is emulated by a float depth format.
- `VK_EXT_non_seamless_cube_map`: Direct3D 9 cube maps are not seamless.
- `VK_EXT_custom_border_color`, `VK_EXT_extended_dynamic_state3`, `VK_EXT_vertex_attribute_divisor`,
  `depthBounds`, `pipelineStatisticsQuery`, `largePoints`, `wideLines`, `VK_KHR_swapchain_mutable_format`
  (sRGB views of the swapchain), `VK_EXT_memory_budget`, present wait / present id (frame pacing).
- Format support: D24S8 falls back to `D32_SFLOAT_S8_UINT` when `D24_UNORM_S8_UINT` is missing
  (`src/d3d9/d3d9_format.cpp:499-521, 550-554`). INFERRED: Apple GPUs have no 24-bit depth format, so this path is
  what the Mac will use.

### 1.5 Platforms in DXVK's build system and code; the Linux-only code

- `meson.build` knows two cases: `platform == 'windows'` and everything else (the "native" build). There is no
  macOS case. The code has `__linux__` (3 places), `__FreeBSD__` (1 place) and `__APPLE__` only in the three WSI
  files for the SDL/GLFW library name.
- What stops a macOS build or run, counted in our tree (SOURCE) and confirmed by people who built it on macOS
  27 (DOC: DXVK PRs 5962 and 6000, 2026-10):
  1. `util/util_win32_compat.h:3`: `#if defined(__unix__)`; Apple clang does not define `__unix__`, so the
     `LoadLibraryA`/`GetProcAddress` shims are missing.
  2. `util/util_math.h:3`: no `<cstddef>` (libc++ does not bring `size_t` in transitively).
  3. `d3d9/meson.build:59`: `-Wl,--version-script`; Apple's linker does not accept it.
  4. `dxvk/dxvk_bind_mask.h:23`: `uintptr_t` is `unsigned long` on macOS, so `bit::tzcnt` is ambiguous.
  5. `util/util_env.cpp:85-112`: `getExePath()` has no Apple branch and falls off the end; with clang it traps at
     the first `Direct3DCreate9` (PR 6000). Fix: `_NSGetExecutablePath`.
  6. `util/util_env.cpp:139`: `pthread_setname_np(pthread_self(), name)`; macOS has the one-argument form
     (fix in PR 5824).
  7. `vulkan/vulkan_loader.cpp:17-20`: tries only `libvulkan.so` and `libvulkan.so.1` (PR 6000 adds
     `libvulkan.1.dylib`, `libvulkan.dylib`). For a driver loaded without the Vulkan loader, the name of the driver
     library itself would be added (INFERRED; section 2.5).
  8. `util/util_env.cpp:6, 99`, `util/thread.h:369`: the other `__linux__` cases already fall back correctly.
- Not Linux-only but Mac-relevant: `meson.build` adds `-msse -msse2 -msse3 -mfpmath=sse` (fine for x86-64 under
  Rosetta); no AVX or F16C code (only `util/util_bit.h:15`, Windows-only).
- Status upstream (DOC, GitHub API, read 2026-12-25): PR 6000 (exe path, loader names) was **merged 2026-10-24**,
  after 3.1.1; PR 5962 (build fixes) and PR 5824 (build fixes plus making `fillModeNonSolid`, `geometryShader`,
  `shaderClipDistance`, `shaderCullDistance`, `depthClipEnable` optional on Metal drivers) are **open**. In our
  repository's model these become numbered toolkit diffs, not a change of pin.

## 2. What the Mac offers

### 2.1 MoltenVK

- Current release **v1.4.2**, 2026-07-24 (DOC: GitHub releases API). Minimum macOS 12.0 for that release.
  The guide claims "Vulkan 1.4 graphics and compute" (DOC: `Docs/MoltenVK_Runtime_UserGuide.md` on main).
- Khronos has **deprecated MoltenVK**; it is maintained by the community "on a best-effort basis"; KosmicKrisp is
  recommended on Apple silicon with macOS 26 or later (DOC: Khronos blog "From Portability to Conformance",
  2026-11-25, https://khronos.org/blog/from-portability-to-conformance-a-new-chapter-for-layered-vulkan-on-apple).
- Documented limitations: no pipeline statistics queries, application allocation callbacks ignored, no layers of
  its own, `VK_POLYGON_MODE_POINT` unsupported, primitive restart always on; through the Vulkan loader the device
  is listed only with `VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR` (DOC: Runtime User Guide).
- Features against DXVK's required list, from `MVKDevice.mm` on main (SOURCE, local copy):
  `robustBufferAccess2 = false` (line 636), `nullDescriptor = false` (line 638), `maxCullDistances = 0 //
  unsupported` (line 2947), no assignment of `geometryShader` (so false) and `maxGeometryShaderInvocations = 0`
  (line 3148). Present: fillModeNonSolid (2804), multiViewport (2850), dualSrcBlend (2827), shaderInt64 (2842),
  depthClipEnable (687; implemented in the last commit, 2026-10-03, so after v1.4.2: INFERRED that v1.4.2 lacks it),
  maintenance5/6 (265-266), textureCompressionBC from the GPU's capability (2823), the 1.2/1.3 set.
- Architecture of the released library: the release assets are `MoltenVK-macos.tar` (59.6 MB) and others (DOC:
  releases API). Whether the macOS dylib in it contains x86-64 code: **UNKNOWN** (the docs say MoltenVK runs on
  "all Apple architectures"; MoltenVK still supports Intel Macs, so an x86-64 slice is likely: INFERRED).
  Nothing about Rosetta is said in the README or the guide.

### 2.2 KosmicKrisp (Mesa)

- A conformant Vulkan driver on Metal 4 by LunarG, sponsored by Google; **Vulkan 1.4 conformant on Apple silicon**
  (CTS 1.3 passed October 2025, 1.4 September 2026); **macOS 26 or later**; Apple silicon only, no Intel Macs; part of
  the Vulkan SDK since September 2026 and in Mesa since 26.0 (DOC: the Khronos blog above).
- Mesa's page: "macOS 26 and up"; tested against CTS 1.4.6.2 on macOS 26 and 27; M1/M2 given highest priority, but
  "M1/M2 on macOS 26 are known to run into a considerably higher amount of issues" when new extensions are exposed;
  debug variables `MESA_KK_DEBUG=msl`, `MESA_KK_DISABLE_WORKAROUNDS`, `MESA_KK_EXPERIMENTAL` (DOC:
  https://docs.mesa3d.org/drivers/kosmickrisp.html). Nothing about x86-64.
- Features against DXVK's list, from `kk_physical_device.c` on Mesa main (SOURCE, local copy): API version 1.4
  (line 40); geometryShader 238, tessellationShader 263, shaderCullDistance 250, shaderClipDistance 249,
  multiViewport 244, dualSrcBlend 235, shaderInt64 253, depthClipEnable 462, robustBufferAccess2 393,
  nullDescriptor 395, maintenance5/6 353-354 and 128-129, load_store_op_none 127, robustness2 157/199,
  textureCompressionBC from the GPU (265), all required 1.1/1.2/1.3 features; push constants `KK_MAX_PUSH_SIZE` =
  256 (`kk_private.h:19`, exactly DXVK's need). **fillModeNonSolid: absent** (no assignment anywhere in the file).
  Absent optional ones: graphics pipeline library, depth bias control, non-seamless cube maps, pipeline statistics;
  custom border colours only with `MESA_KK_EXPERIMENTAL=custom_border` (line 177).
- The Sikarugir build's copy (`shadexternals/mesa` at 1c853169, 2026-11-02) has the same: geometryShader,
  cullDistance, robustness2 present, fillModeNonSolid absent.
- Open Mesa work (DOC, GitLab API): MR 47642 (draft, opened 2026-12-19) "kk: implement polygon line and point modes
  and expose fillModeNonSolid"; its text says this is "an important step towards enabling DXVK on KosmicKrisp, since
  DXVK requires fillModeNonSolid ... even for applications that only render filled triangles". DXVK PR 6000's text
  (2026-10-24) says a released KosmicKrisp (26.2.4) also lacked `geometryShader` and `depthClipEnable`; main has
  both now. So **which KosmicKrisp build is used matters**.
- x86-64 builds: Sikarugir-App/mesa-kosmickrisp builds KosmicKrisp and the Vulkan loader "for either ARM64 or
  x86_64, on an ARM64 host" (README, crossfile `crossfiles/mesa-x86_64.ini`, CI on `macos-26`), and publishes
  `kosmickrisp-x86_64.zip` (2.3 MB) and `kosmickrisp-arm64.zip` per release; newest 20261128_1 (2026-12-04),
  "Based on commit 674c54fd70e3", deployment target macOS 26.0 (DOC: GitHub releases API).
- The Vulkan SDK: LunarG SDK 1.4.357.0 (2026-07-28) moved KosmicKrisp to Metal 4 command encoding and "full Vulkan 1.4"
  (DOC: https://lunarg.com/lunarg-releases-vulkan-sdk-1-4-357-0/). Whether the SDK's KosmicKrisp has an x86-64 slice,
  and whether the SDK can be used without its installer: **UNKNOWN** (the SDK's own pages render only with
  JavaScript and gave no text).

### 2.3 Other Vulkan-on-Metal layers

None other found that is usable on macOS today. Honeykrisp (Asahi) is Linux-only (INFERRED). Dozen is Vulkan on
Direct3D 12 (Windows). The Khronos blog names only MoltenVK and KosmicKrisp for Apple.

### 2.4 Homebrew on Apple silicon

- `molten-vk` 1.4.2: bottles `arm64_golden_gate`, `arm64_tahoe`, `arm64_sequoia`, `arm64_sonoma` and `sonoma`
  (an Intel bottle for macOS 14) (DOC: https://formulae.brew.sh/api/formula/molten-vk.json). The owner's arm64
  Homebrew installs the arm64 bottle. INFERRED: an arm64 bottle holds arm64 code only, so it cannot be loaded into
  our x86-64 process. The Mac session should check with `lipo -archs`.
- `vulkan-loader` 1.4.370.0: arm64 bottles only for macOS (DOC: formulae.brew.sh `vulkan-loader.json`).
- The same applies to Homebrew's SDL3 (INFERRED; the second Mac run used only its headers, never linked it:
  `docs/experiments/2026-12-mac-test-2.md` section 3).

### 2.5 How DXVK, SDL3 and the driver find each other on the Mac (SOURCE)

- DXVK first opens a Vulkan library itself (`dxvk_instance.cpp:39-41`, `vulkan_loader.cpp:12-41`), then SDL3's WSI
  calls `SDL_Vulkan_LoadLibrary(NULL)` (`wsi_platform_sdl3.cpp:44`). SDL3 on Cocoa first looks for
  `vkGetInstanceProcAddr` already in the process (`dlsym(RTLD_DEFAULT, ...)`), then tries
  `@executable_path/../Frameworks/libMoltenVK.dylib`, `vulkan.framework/vulkan`, `libvulkan.1.dylib`,
  `libvulkan.dylib`, `MoltenVK.framework/MoltenVK`, `libMoltenVK.dylib`, or the hint `SDL_HINT_VULKAN_LIBRARY`
  (SDL3 3.4.22 `src/video/cocoa/SDL_cocoavulkan.m:39-46, 113-160`). Both must end up with the same
  `vkGetInstanceProcAddr`, or the surface is made on another instance's library (INFERRED).
- Simplest arrangement (INFERRED, to be checked): load the KosmicKrisp driver library directly, without the Vulkan
  loader. It is a complete ICD with `vkGetInstanceProcAddr`; DXVK opens it by a name we give (one extra name in
  `vulkan_loader.cpp`, or an environment variable we add), the bridge sets `SDL_HINT_VULKAN_LIBRARY` to the same
  path. With the loader instead, portability enumeration is not needed for KosmicKrisp (a conformant driver), but
  the loader must be x86-64 too.
- Window thread: SDL3's `Cocoa_Metal_CreateView` adds an `NSView` without moving to the main thread
  (`SDL_cocoametalview.m`). AppKit wants that on the main thread (INFERRED). Our runtime runs the program's main
  thread on the process's main thread (`runtime/win32/main.c:3`), and the game's CreateDevice comes from thread 0
  in our logs (the runtime log of a Linux client run). So it should hold,
  but it is worth a check in the probe.

## 3. Prior art (DOC, read 2026-12-25)

| Who | What | DXVK base | Direct3D 9 | Vulkan |
|---|---|---|---|---|
| DXVK PRs 5962 / 6000 (2026-10) | DXVK Native built on macOS 27, M1 Max, Apple clang 21, SDL3 WSI; "We build DXVK Native this way for a D3D9 game client on KosmicKrisp"; "Device creation, drawing and Present were verified with our fork's feature relaxation applied" | master after 3.1.1 | yes | KosmicKrisp 26.2.4, **arm64 native** (not Rosetta) |
| DXVK PR 5824 (open, 2026-08) | build fixes plus feature relaxation for MoltenVK/Honeykrisp/KosmicKrisp driver IDs (code read: fillMode falls back to solid, SWVP off without geometry shaders, clip planes off without clip distances, depth clip optional) | master 2026-08 | yes | Metal drivers |
| DXVK PR 6027 (closed 2026-11-08, moved to a fork) | "Work around unsupported KosmicKrisp pipeline features": solid fill fallback, "static vertex strides and a dummy buffer for unbound streams", "primitive restart for strip and fan topologies"; not tested across drivers | master | yes | KosmicKrisp |
| DXVK PR 5963 (closed) | maintainers: "just use KosmicKrisp"; "DXVK will not work with the portability subset" | | | MoltenVK rejected |
| DXVK PR 5577 (closed, 2026-04) | a game runtime using DXVK-native 2.6 with SDL3 on macOS (a C&C Generals port) | 2.6.x | yes | not stated |
| Sikarugir-App/dxvk | releases v2.6 to v3.2.1 for Wine on macOS, "Requires KosmicKrisp"; its v3.1.1 tag is **identical to upstream b1a1c99** (our commit; GitHub compare: identical); "KosmicKrisp doesn't implement VK_EXT_graphics_pipeline_library so expect shader compilation stutter" | 3.1.1 = ours | yes (D3D8/9/10/11) | KosmicKrisp, x86-64 under Rosetta inside Wine (INFERRED) |
| A DXVK-macOS fork | deprecated; Direct3D 10/11 only, 1.10.x branch, "targeting upstream MoltenVK"; points to Sikarugir for D3D8/9 | 1.10.x | **no** | MoltenVK |
| mtld3d (a community project) | Direct3D 9 (and 8) for Wine on macOS straight on Metal, own SM1-3 translator, zlib licence, active (pushed 2026-12-25) | none | yes | none (Metal) |

Unresolved contradiction: Sikarugir ships unpatched DXVK 3.1.1 "for KosmicKrisp", yet neither upstream KosmicKrisp
nor Sikarugir's KosmicKrisp source exposes `fillModeNonSolid`, which DXVK 3.1.1 requires. How their stack passes
DXVK's check (perhaps in their Wine) is **UNKNOWN**. The capability dump on the Mac settles what matters for us.

A native DXVK 1.9.2b build is reported to exist on a Mac in another project: details **UNKNOWN** here. Questions to ask about it
(also in the structured result):

1. Which tree is 1.9.2b: the separate dxvk-native fork of that time (DXVK 1.x had no native build upstream; INFERRED)
   or a backport? Where are its macOS patches, and under what licence?
2. arm64 native or x86-64 under Rosetta? Which window system (SDL2, SDL3, GLFW)?
3. Which Vulkan: MoltenVK (version; through the Vulkan loader or linked directly; any `MVK_CONFIG_*` settings) or
   KosmicKrisp?
4. Direct3D 9 or 11? Which DXVK features or MoltenVK gaps did it have to patch (geometry shaders, robustness2/null
   descriptors, cull distance, D24S8, BC formats)?
5. Shader compile stutter and how it was handled; frame times on the M1 Pro; known wrong rendering.
6. Did surface creation need the main thread?

## 4. The toolkit's runtime/vk9

- What it is: the toolkit's own Direct3D 9 renderer written in C on Vulkan 1.3 (dynamic rendering, bindless
  textures), the base of the toolkit's Direct3D 8 renderer; answers and pictures follow DXVK 3.1.1's (SOURCE:
  `runtime/vk9/README.md` lines 1-8).
- Our client does **not** use it: the client's build script compiles `runtime/d3d9/*.c`, `d3d9gen/d3d9_gen.c`,
  `runtime/cpu/fpu.c`, `runtime/win32/*.c` and our `src/` (lines 28-36); no `vk9` file, and no port defines the
  `port_d3d9_renderer` hook (grep of our host code).
- For the Mac it does not help now: its shader compiler takes shader model 1.x only ("shader model 1.x bytecode,
  as Direct3D 8 gives it"), and "only the Direct3D 8 front end drives it so far" (README lines 18, 77-78). The game
  uses vs_2_0/vs_3_0/ps_2_0/ps_2_x/ps_3_0 (section 8). It would also need the same Vulkan 1.3 driver.

## 5. Gap table (requirements of section 1.4 against the Mac)

Legend: P present, A absent, U unknown, "src" = read in the driver's source on main (not a measured device).

| Requirement | MoltenVK main (src) | KosmicKrisp main (src) | If absent: |
|---|---|---|---|
| Vulkan 1.3 | P (1.4) | P (1.4, line 40) | |
| fillModeNonSolid | P (2804) | **A** | irrelevant for this game (solid only); DXVK patch of 1 line (required to optional) plus 3 lines (solid fallback), as in PR 5824 |
| geometryShader | **A** | P (238) | irrelevant for this game (hardware vertex processing); DXVK patch: optional, SWVP off (PR 5824, ~5 lines) |
| shaderCullDistance | **A** (2947) | P (250) | not used by D3D9; DXVK patch: optional (PR 5824) |
| shaderClipDistance | P (2815) | P (249) | |
| robustBufferAccess2 | **A** (636) | P (393) | **blocking**: DXVK's correctness model; patch is large (INFERRED) |
| nullDescriptor | **A** (638) | P (395) | **blocking**: used for every unbound resource in the core (3 files); replacing it with dummy resources is a large patch (INFERRED) |
| depthClipEnable | P (687, main only) | P (462) | optional per PR 5824 |
| maintenance5 / 6 | P | P | |
| load_store_op_none | P | P (127) | |
| textureCompressionBC | P if GPU has it (2823) | P if GPU has it (265) | U on the M1 Pro under Rosetta: dump |
| all other 1.0/1.1/1.2/1.3 required features | P (by name, see local copy) | P | |
| 256 B push data | U (not looked up) | P (256) | |
| Portability subset | MoltenVK is a portability driver; DXVK does not enable `VK_KHR_portability_subset` and maintainers will not support it | not a portability driver (conformant) | **blocking** for MoltenVK |
| x86-64 library | U (release tar); A (Homebrew arm64 bottle, INFERRED) | P (Sikarugir x86_64 build); U (Vulkan SDK) | build from source for x86-64 |
| Works inside a Rosetta process | U | U (Sikarugir for Wine: hint) | the dump answers it |
| Graphics pipeline library (optional) | A (INFERRED) | A (Sikarugir note) | stutter at first use |

## 6. The shader path on the Mac

Direct3D 9 bytecode -> DXVK (in DXVK 3.x through dxbc-spirv's `sm3` parser and converter, `src/d3d9/d3d9_shader.cpp:7-9`)
-> SPIR-V -> driver -> Metal shading language -> Metal compiler -> pipeline.

- MoltenVK: converts SPIR-V to MSL with SPIRV-Cross in `vkCreateShaderModule`; "the slowest loading step"; MSL can
  be kept through `vkGetPipelineCacheData` / `vkCreatePipelineCache` (DOC: Runtime User Guide). DXVK 3.1.1 makes
  no pipeline cache (section 1.2), so that saving would not happen.
- KosmicKrisp: SPIR-V -> NIR -> MSL (DOC: Khronos blog, "uses the NIR shader compiler"; Mesa page, `MESA_KK_DEBUG=msl`).
  No graphics pipeline library, so DXVK compiles whole pipelines at first draw: "expect shader compilation stutter
  the first time a shader is loaded" (DOC: Sikarugir dxvk v3.1.1 release text). Disk caching by Mesa's shader cache:
  **UNKNOWN** for KosmicKrisp (INFERRED that Mesa's common disk cache applies; its default folder is outside the
  clone, so a probe must point `MESA_SHADER_CACHE_DIR` into `build/`). Metal's own compiled-shader cache: UNKNOWN.
- Known problem classes (DOC): Metal has no geometry stage (emulated in KosmicKrisp: "poly" geometry shader
  emulation, MR 47642 text) and no point fill mode; Metal's wireframe omits clip-created edges (MR 47642); primitive
  restart is always on in MoltenVK (guide) and an issue for strip/fan draws on KosmicKrisp (PR 6027 text);
  "static vertex strides and a dummy buffer for unbound streams" were needed on KosmicKrisp (PR 6027 text, not
  verified); MSAA plus Bresenham lines bug fixed in KosmicKrisp (MR 46987 text); Apple has no D24S8, DXVK uses
  D32F_S8 and depth bias then differs slightly without depth bias control (INFERRED).
- Cost under Rosetta: the driver's shader translation runs as translated x86-64 code (INFERRED: integer-heavy code
  ran at about 1.25 times native, MEASURED for our loops in `docs/experiments/2026-12-mac-test.md`). Whether Metal's
  compiler runs in a separate native process: UNKNOWN (INFERRED: yes).
- Game numbers (SOURCE, level inventory frames 3000-3300): 705 distinct shaders created in the level run (325 ps_2_0,
  68 ps_2_x, 23 ps_3_0, 278 vs_2_0, 11 vs_3_0), about 112 distinct pipeline keys a frame (max 120). So first-use
  stutter is a real cost on the Mac, and a measured compile time per pipeline is a key number for the probe.

## 7. Options, ranked

### 1 (try first). Our DXVK 3.1.1 with macOS diffs, on an x86-64 KosmicKrisp

- Evidence: KosmicKrisp main and the Sikarugir build have every required feature but `fillModeNonSolid` (SOURCE);
  DXVK native ran Direct3D 9 on KosmicKrisp on an M1 Max (DOC: PR 6000 text, arm64, with relaxations); Sikarugir
  ships our exact DXVK commit for KosmicKrisp under Wine (DOC).
- Work: toolkit DXVK diffs (each small): the 4 build fixes of PR 5962, the 2 run-time fixes of PR 6000, the
  `pthread_setname_np` form, a way to name the driver library, and `fillModeNonSolid` optional with solid fallback
  (from PR 5824; include `geometryShader`/`depthClipEnable` optional too if the chosen KosmicKrisp build lacks them).
  Bridge: `_NSGetExecutablePath` for `/proc/self/exe`, the library file name, `DXVK_SHADER_CACHE_PATH`, and
  `SDL_HINT_VULKAN_LIBRARY` (INFERRED, section 2.5). An x86-64 SDL3 3.4.22 built from source. DXVK's build on the Mac
  needs meson and glslang (not in the owner's Homebrew list).
- Risks: KosmicKrisp in a Rosetta process (UNKNOWN); M1-specific issues (Mesa page); first-use stutter; rendering
  differences of Metal (section 6); device answers (CheckDeviceFormat etc.) may differ from Linux, which can change
  the game's choices (bridge README: "device answers can change game memory"); KosmicKrisp needs macOS 26+, fine
  on 27.3 but ties the Mac build to recent macOS.
- Cheapest experiment: step 1, the capability dump (`graphics-probe-input.md` part A) built as x86-64 and arm64, loading
  `libvulkan_kosmickrisp.dylib` from the Sikarugir x86_64 and arm64 zips directly (no loader, no DXVK). It answers:
  does the x86-64 driver load and make a device under Rosetta, and is every required feature there but
  fillModeNonSolid. Step 2: the Direct3D 9 probe (part B) through patched DXVK.

### 2. Our DXVK 3.1.1 on MoltenVK

- Evidence: four required features absent, two of them (robustness2's `robustBufferAccess2`, `nullDescriptor`)
  structural; maintainers decline portability-subset support (SOURCE, DOC). MoltenVK is deprecated.
- Work: large DXVK changes in the descriptor and robustness code (INFERRED), plus portability enumeration.
- Cheapest experiment: the same dump on MoltenVK (x86-64 slice of the release tar, if there is one) to confirm the
  four gaps on the real device. I would not go further.

### 3. An older DXVK known on MoltenVK (for example the 1.9.2b build mentioned in section 3)

- Evidence: DXVK 1.x ran on MoltenVK for Direct3D 10/11 (A DXVK-macOS fork 1.10.x), but that fork dropped
  Direct3D 9; for Direct3D 9 on DXVK 1.x only that 1.9.2b build is claimed (UNKNOWN details).
- What our bridge would need: wrappers generated from that version's `d3d9.h` (`d3d9gen.py`); the same COM
  surface, so mostly regeneration (INFERRED); a window back end matching our SDL3 windows (INFERRED: the 1.x native
  fork had SDL2 only, which would put two SDL major versions in one process: a likely blocker); different device
  answers and bugs than 3.1.1 (the Linux client's checks were made against 3.1.1's answers); `DXVK_CONFIG` names
  checked again; the toolkit's five DXVK patches would not apply; older shader compiler (dxso instead of
  dxbc-spirv). Plus MoltenVK's x86-64 library question.
- Cheapest experiment: get the questions of section 3 answered first; no Mac run before that.

### 4. Direct3D 9 straight on Metal (mtld3d)

- Evidence: an active zlib-licensed Direct3D 9 on Metal for Wine with its own shader translator (DOC: its README).
- Work: it is split into a Windows-side DLL and a Unix-side library for Wine; using it under our bridge would mean
  adapting its interface (UNKNOWN size). Its answers and pictures would differ from DXVK's.
- Cheapest experiment: a reading study of its Unix side, no Mac run. Keep as the fallback if option 1 fails on
  Rosetta or on correctness.

### Not options

- The toolkit's vk9: shader model 1 only (section 4).
- Apple's D3DMetal and DXMT: Direct3D 10/11/12 only (mtld3d README: "D3D10 and later are already served on macOS by
  Apple's D3DMetal and by DXMT").
- A native arm64 build: excluded by the earlier Mac runs (game addresses), not a graphics question.

**What I would try first:** option 1, because it keeps the exact DXVK commit the Linux client is verified with, the
only feature gap is one the game never uses, the needed DXVK changes are already written and reviewed in public
pull requests, and an x86-64 KosmicKrisp already exists to test with. The one real unknown, Vulkan on Metal inside
a Rosetta process, is answered by a ten-minute capability dump before any DXVK build.

## 8. Input for the probe writer

The capability list and the Direct3D 9 operations to exercise are in the probe input note. They come from the
Linux client's own logs: DXVK's log and the runtime log of a timedemo run, the call counts of a 12,416-frame run,
and the bridge's Direct3D inventory of frames 3000-3300 in a level (only call names, formats and numbers).

## 9. Not looked at

- No Mac was reached; nothing in sections 2 and 5 is measured on a device.
- MoltenVK's limits (push constants, format table) and its per-extension notes; MoltenVK's release tar contents.
- The Vulkan SDK's contents and architecture (its pages need JavaScript).
- KosmicKrisp's format support table (Metal pixel formats per GPU family) and its pipeline cache.
- Apple's Rosetta documentation page (its text did not load); what Rosetta says about Metal is INFERRED.
- DXVK's own source beyond the device feature list, loader, WSI, util and format files; dxbc-spirv was not read.
- The `desktop3` and `x87full` rounds (not mine to read conclusions from).
- How Sikarugir's stack passes DXVK's `fillModeNonSolid` check.
