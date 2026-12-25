# Input for the Mac graphics probe (written 2026-12-25, untested; see graphics-route.md for sources)

Two parts. Part A decides the gap table with no DXVK at all. Part B exercises what this game does through DXVK.
Both run as x86-64 under Rosetta (the real case). Part A also as arm64 native, so a failure can be put on Rosetta
or on the driver.

## A. Vulkan capability dump

### A.0 Setup to record

- `sw_vers`, `uname -m`, `sysctl -n sysctl.proc_translated` (inside the probe), the GPU name.
- For every library loaded: path, `lipo -archs`, size, SHA-256. Candidates: the Sikarugir
  `kosmickrisp-x86_64.zip` / `kosmickrisp-arm64.zip` (`libvulkan_kosmickrisp.dylib`, `kosmickrisp_mesa_icd.json`),
  the MoltenVK release `MoltenVK-macos.tar` (`libMoltenVK.dylib`), any Vulkan SDK on the machine (read-only look),
  Homebrew's `libMoltenVK.dylib` (look only, expected arm64).
- Load each driver **directly** with `dlopen(path)` and `dlsym("vkGetInstanceProcAddr")` (no loader). Record dlopen
  errors as data. Set `MESA_SHADER_CACHE_DIR` into `build/`; do not let anything write outside the clone.
- Instance: apiVersion 1.3, extensions `VK_KHR_surface`, `VK_EXT_metal_surface`, `VK_KHR_get_surface_capabilities2`,
  `VK_EXT_surface_maintenance1` if present; for MoltenVK also try with `VK_KHR_portability_enumeration` and the flag.
  Print all instance extensions.

### A.1 Properties

`apiVersion`, `driverVersion`, `vendorID`, `deviceID`, `deviceType`, `deviceName`, `driverID`, `driverName`,
`driverInfo`, `conformanceVersion`.

### A.2 Features (print each as 0/1; R = DXVK 3.1.1 requires it)

Vulkan 1.0: robustBufferAccess R, fullDrawIndexUint32 R, imageCubeArray R, independentBlend R, geometryShader R,
tessellationShader, sampleRateShading R, dualSrcBlend R, logicOp, multiDrawIndirect R, drawIndirectFirstInstance,
depthClamp R, depthBiasClamp R, fillModeNonSolid R, depthBounds, wideLines, largePoints, multiViewport R,
samplerAnisotropy R, textureCompressionBC R, occlusionQueryPrecise R, pipelineStatisticsQuery,
vertexPipelineStoresAndAtomics, fragmentStoresAndAtomics R, shaderImageGatherExtended R,
shaderSampledImageArrayDynamicIndexing R, shaderClipDistance R, shaderCullDistance R, shaderFloat64, shaderInt64 R,
shaderInt16 R, sparseBinding, variableMultisampleRate.

Vulkan 1.1: storageBuffer16BitAccess R, storagePushConstant16, multiview, shaderDrawParameters R.

Vulkan 1.2: samplerMirrorClampToEdge R, drawIndirectCount, storageBuffer8BitAccess R, storagePushConstant8,
shaderFloat16, shaderInt8 R, descriptorIndexing R, shaderSampledImageArrayNonUniformIndexing,
descriptorBindingSampledImageUpdateAfterBind R, descriptorBindingUpdateUnusedWhilePending R,
descriptorBindingPartiallyBound R, runtimeDescriptorArray R, samplerFilterMinmax, scalarBlockLayout R,
imagelessFramebuffer, uniformBufferStandardLayout R, separateDepthStencilLayouts, hostQueryReset R,
timelineSemaphore R, bufferDeviceAddress R, vulkanMemoryModel R, vulkanMemoryModelDeviceScope,
shaderOutputViewportIndex, shaderOutputLayer.

Vulkan 1.3: robustImageAccess, inlineUniformBlock R, pipelineCreationCacheControl, shaderDemoteToHelperInvocation R,
shaderTerminateInvocation, subgroupSizeControl R, computeFullSubgroups R, synchronization2 R,
shaderZeroInitializeWorkgroupMemory R, dynamicRendering R, shaderIntegerDotProduct, maintenance4 R.

Extension features: robustness2 (robustBufferAccess2 R, robustImageAccess2, nullDescriptor R), depth_clip_enable
(depthClipEnable R), maintenance5 R, maintenance6 R, maintenance7..11, custom_border_color (customBorderColors,
customBorderColorWithoutFormat), border_color_swizzle, depth_bias_control (all four), non_seamless_cube_map,
vertex_attribute_divisor (both), extended_dynamic_state3 (the six DXVK lists), line_rasterization (rectangularLines,
smoothLines), attachment_feedback_loop_layout, graphics_pipeline_library, memory_priority, multi_draw,
swapchain_maintenance1, present_id/present_wait (1 and 2), shader_float_controls2, descriptor_heap,
descriptor_buffer, dynamic_rendering_unused_attachments, shader_module_identifier, shader_stencil_export,
portability_subset (all its feature bits, if present).

### A.3 Device extensions

Print the whole list, and mark these: R: VK_KHR_swapchain, VK_KHR_load_store_op_none, VK_KHR_maintenance5,
VK_KHR_maintenance6, VK_EXT_depth_clip_enable, VK_EXT_robustness2 (or VK_KHR_robustness2). Optional: everything in
DXVK's optional list (`VP_DXVK_requirements.json`, "dxvk_common_optional", "d3d9_optional"), VK_KHR_portability_subset.

### A.4 Limits

maxPushConstantsSize (DXVK needs 256), maxImageDimension2D, maxImageDimensionCube, maxImageDimension3D,
maxBoundDescriptorSets, maxPerStageDescriptorSamplers, maxPerStageDescriptorSampledImages,
maxPerStageResources, maxColorAttachments (game: 1 seen, Direct3D 9 allows 4), maxVertexInputAttributes,
maxVertexInputBindings, maxClipDistances, maxCullDistances, maxSamplerAnisotropy (game: 16), pointSizeRange
(the bridge reports MaxPointSize from it), pointSizeGranularity, lineWidthRange, framebufferColorSampleCounts,
framebufferDepthSampleCounts, framebufferNoAttachmentsSampleCounts, sampledImageDepthSampleCounts,
timestampPeriod, timestampComputeAndGraphics, minUniformBufferOffsetAlignment, minStorageBufferOffsetAlignment,
minTexelBufferOffsetAlignment, nonCoherentAtomSize, maxMemoryAllocationCount, maxSamplerAllocationCount,
maxBufferSize (1.3), maxInlineUniformBlockSize, subgroupSize, min/maxSubgroupSize.
Memory: every heap (size, flags) and type (flags); whether any type is HOST_VISIBLE | HOST_COHERENT | HOST_CACHED
(the bridge reads DXVK's mapped memory at locks).
Queues: families, flags, counts, timestampValidBits.

### A.5 Formats (vkGetPhysicalDeviceFormatProperties: optimal-tiling flags, buffer flags)

The Vulkan formats DXVK 3.1.1 maps the game's Direct3D 9 formats to (`src/d3d9/d3d9_format.cpp`):

| Game format (as asked or created) | Vulkan format |
|---|---|
| A8R8G8B8, X8R8G8B8 | B8G8R8A8_UNORM, B8G8R8A8_SRGB |
| A8B8G8R8, X8B8G8R8 | R8G8B8A8_UNORM, R8G8B8A8_SRGB |
| R5G6B5 | R5G6B5_UNORM_PACK16 |
| X1R5G5B5, A1R5G5B5 | A1R5G5B5_UNORM_PACK16 |
| A4R4G4B4 | A4R4G4B4_UNORM_PACK16 |
| A2R10G10B10 / A2B10G10R10 | A2R10G10B10_UNORM_PACK32 / A2B10G10R10_UNORM_PACK32 |
| A8, L8 | R8_UNORM (with swizzle) |
| A8L8 | R8G8_UNORM |
| L16 | R16_UNORM |
| V8U8, Q8W8V8U8, V16U16 | R8G8_SNORM, R8G8B8A8_SNORM, R16G16_SNORM |
| G16R16, A16B16G16R16 | R16G16_UNORM, R16G16B16A16_UNORM |
| DXT1, DXT3, DXT5 | BC1_RGBA_UNORM_BLOCK, BC2_UNORM_BLOCK, BC3_UNORM_BLOCK (+ SRGB) |
| ATI2 | BC5_UNORM_BLOCK |
| R16F, G16R16F, A16B16G16R16F | R16_SFLOAT, R16G16_SFLOAT, R16G16B16A16_SFLOAT |
| R32F, G32R32F, A32B32G32R32F | R32_SFLOAT, R32G32_SFLOAT, R32G32B32A32_SFLOAT |
| D16, DF16 | D16_UNORM |
| D24S8, D24X8, DF24, INTZ | D24_UNORM_S8_UINT, fallback D32_SFLOAT_S8_UINT, D32_SFLOAT |
| (internal) | D16_UNORM_S8_UINT |

Print for each: SAMPLED_IMAGE, SAMPLED_IMAGE_FILTER_LINEAR, COLOR_ATTACHMENT, COLOR_ATTACHMENT_BLEND,
DEPTH_STENCIL_ATTACHMENT, BLIT_SRC/DST, TRANSFER_SRC/DST, STORAGE_IMAGE, and vertex-buffer support for
R32G32B32A32_SFLOAT, R32G32B32_SFLOAT, R32G32_SFLOAT, R16G16B16A16_SFLOAT, R16G16_SFLOAT, R8G8B8A8_UNORM,
B8G8R8A8_UNORM, R8G8B8A8_UINT, R16G16_SINT, R16G16B16A16_SINT (INFERRED: the usual Direct3D 9 vertex declaration
types). vkGetPhysicalDeviceImageFormatProperties2 for 2D/cube/3D with the sample counts 1/2/4/8 for
B8G8R8A8_UNORM, R16G16B16A16_SFLOAT, D32_SFLOAT_S8_UINT, D24_UNORM_S8_UINT.

### A.6 Surface (needs a window; can be a second, optional step)

With an SDL3 x86-64 window and `SDL_Vulkan_CreateSurface` (or `vkCreateMetalSurfaceEXT` on a CAMetalLayer):
surface formats and colour spaces, present modes (IMMEDIATE, MAILBOX, FIFO: the game asks for IMMEDIATE),
min/max image count, current extent, supported usage, composite alpha; whether creating it off the main thread fails.

### A.7 One device creation

`vkCreateDevice` with exactly DXVK's required set (A.2 R, A.3 R): result code. Then one `vkCreateGraphicsPipelines`
of a trivial pipeline and its time, to see the shader path work in this process.

## B. Direct3D 9 operations through the patched DXVK (representative of this game)

What the game does (SOURCE: level inventory frames 3000-3300 and call counts; see graphics-route.md section 8):

### B.1 Adapter questions (answers to be printed and compared with the Linux log)

- GetAdapterCount, GetAdapterIdentifier, GetAdapterDisplayMode, GetAdapterModeCount/EnumAdapterModes for
  X8R8G8B8, GetDeviceCaps (HAL and REF), GetAdapterMonitor.
- CheckDeviceType: adapter formats X8R8G8B8 and A2R10G10B10, back buffers A1R5G5B5, A2R10G10B10, A8R8G8B8, R5G6B5,
  X1R5G5B5, X8R8G8B8, windowed 0 and 1.
- CheckDeviceFormat, all of these (usage hex as the game passes it): usage 2 (DEPTHSTENCIL) SURFACE: D15S1, D16,
  D24S8, D24X4S4, D24X8, D32; usage 2 TEXTURE: D16, D24S8, DF16, DF24; usage 1 (RENDERTARGET) TEXTURE: G16R16F, NULL,
  R16F; usage 20001: A16B16G16R16F, G16R16, G16R16F; usage 80001 SURFACE: A16B16G16R16F; usage 100000 TEXTURE:
  A32B32G32R32F; usage 400 TEXTURE: A16B16G16R16, A16B16G16R16F, A32B32G32R32F, A4R4G4B4, A8, A8L8, A8R8G8B8, ATI2,
  D16, D24S8, DXT1, DXT3, DXT5, G16R16, G16R16F, L8, R16F, R32F, R5G6B5, R8G8B8, X8R8G8B8; usage 80000 TEXTURE:
  A1R5G5B5, A2R10G10B10, A8R8G8B8, R5G6B5, X1R5G5B5, X8R8G8B8; usage 0 CUBETEXTURE: the list of 36 formats in the
  inventory (A16B16G16R16 ... YUY2 and FOURCCs ATOC/NVDB as SURFACE); usage 0 VOLUMETEXTURE: A1R5G5B5, A4R4G4B4, A8,
  A8R8G8B8, R5G6B5, R8G8B8, X1R5G5B5, X8R8G8B8.
- CheckDeviceMultiSampleType: A16B16G16R16F, A1R5G5B5, A8R8G8B8, X8R8G8B8, D24S8 with 0, 1, 2, 4, 8, 16 samples,
  windowed; CheckDepthStencilMatch for the targets above with D16, D24S8, D24X8.

### B.2 Device

- Two devices as the game makes them: first REF type, flags 0x40 (hardware VP), 1x1 X8R8G8B8 windowed, no auto
  depth; then HAL, flags 0x52 (hardware VP, pure device, FPU preserve), A8R8G8B8 back buffer with auto depth D24S8,
  then Reset to 1280x800 windowed, interval IMMEDIATE (game) and ONE (vsync option).
- TestCooperativeLevel every frame; GetBackBuffer, GetRenderTarget, GetDepthStencilSurface.

### B.3 Resources

- Textures MANAGED: DXT1, DXT3, DXT5, ATI2, A8R8G8B8, X8R8G8B8, L8, A8, G16R16F, with mips; LockRect of each level.
- Cube MANAGED DXT1 (edge 128) and L8, X8R8G8B8 cubes; volume MANAGED A8 (LockBox).
- Render-target textures (usage 1, DEFAULT): A8R8G8B8, A16B16G16R16F, R32F, G16R16F, NULL (the FOURCC "no colour"
  target), at 1280x800, 640x400, 320x200, 160x100, 64x64, 16x16, 4x4, 1x1, 1024x1024.
- Depth textures (usage 2): D24S8 at 1024x1024, 1536x1024, 768x512, 640x400, 1280x800, sampled afterwards with
  a comparison (shadow map); CreateDepthStencilSurface D24S8.
- Dynamic textures (usage 0x200): A8 (DISCARD locks: a glyph cache), A16B16G16R16F.
- Vertex buffers: DEFAULT dynamic (usage 0x208) locked NOOVERWRITE (0x1000) and DISCARD (0x2000) about 58 times a
  frame; MANAGED static. Index buffers the same, 16-bit (INFERRED) and 32-bit.
- One CreateOffscreenPlainSurface; GetRenderTargetData for readback (the probe's own check).

### B.4 Drawing state

- Shaders: vs_2_0, vs_3_0, ps_2_0, ps_2_x (shown as ps_2_1 in the inventory), ps_3_0, made by the probe itself
  (assembled on Linux with the toolkit's `tools/d3d9/d3dasm.py`; never the game's bytecode). Plus one fixed-function
  draw of XYZRHW (pre-transformed) vertices, as the game's 2D.
- SetVertexDeclaration with several streams; instancing: SetStreamSourceFreq(0, INDEXEDDATA | n) with
  SetStreamSourceFreq(1, INSTANCEDATA | 1) (the game uses divisor 1 only).
- Render states the game sets: ZENABLE, FILLMODE (solid only), ZWRITEENABLE, ALPHATESTENABLE, SRCBLEND, DESTBLEND,
  CULLMODE, ZFUNC, ALPHAREF, ALPHAFUNC, DITHERENABLE, ALPHABLENDENABLE, the stencil states (52-59) and two-sided
  stencil (185-189), CLIPPLANEENABLE, POINTSPRITEENABLE (on and off), COLORWRITEENABLE (0, 1, 2, 4, 7, 8, 15),
  BLENDOP, SCISSORTESTENABLE, SLOPESCALEDEPTHBIAS (0 to 10.8), DEPTHBIAS (0).
- Samplers 0-15: ADDRESSU/V/W 1, 3, 4 (wrap, clamp, border); MIN/MAG 1-3 (point, linear, anisotropic); MIP 0-2;
  MAXANISOTROPY 2, 4, 8 (DXVK option 16).
- SetRenderTarget (index 0 only seen) with SetDepthStencilSurface of a different size; Clear with flags 1, 3, 4, 5, 7;
  ColorFill on A16B16G16R16F, A8R8G8B8, R32F targets; StretchRect between render targets (about 1.5 a frame);
  SetViewport, SetScissorRect.
- Queries: type 8 (EVENT), polled with GetData in a busy loop (about 3,600 polls a frame in the menu), Issue flag 1;
  type 9 (OCCLUSION) Issue flags 1 and 2.
- Present about 300 frames; frame time per frame; time of the first draw of every new pipeline (the stutter number).

### B.5 What to measure and keep

- DXVK's log (`DXVK_LOG_PATH` into `results/`), the driver's choice, "Skipping:" lines, enabled features.
- Every answer of B.1 (to compare with the Linux answers of the same calls).
- Readback of each render-target format after a clear and a draw: right or wrong, as data.
- Frame times; pipeline compile times; process CPU; whether the window shows the picture (a screenshot of the
  probe's own window is fine).
