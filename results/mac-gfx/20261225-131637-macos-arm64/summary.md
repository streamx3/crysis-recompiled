# Mac graphics probe: results

Run 20261225-131637 on macos arm64. Probe sources: scripts/mac/gfx (README.md explains every line).
Everything here was measured by the scripts; nothing is interpreted.

```text
MACOS_VERSION=27.3
MACOS_BUILD=26C62
CPU=Apple M1 Pro
SHELL_TRANSLATED=0
ROSETTA_INSTALLED=yes
GPU=Chipset Model: Apple M1 Pro;Metal Support: Metal 4;
DISPLAYS=Resolution: 5120 x 2880 (5K/UHD+ - Ultra High Definition Plus);
CLANG=Apple clang version 21.0.0 (clang-2100.5.3.3)
LIB_1=kk-x86_64:libvulkan_kosmickrisp.dylib: archs=x86_64 size=9490736 sha256=61e2627abba0cf84acc0c7a41ef90b7a2402b10cc51692ca832d18dede6c965d exports=vk_icdGetInstanceProcAddr vk_icdNegotiateLoaderICDInterfaceVersion  deps=/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation /System/Library/Frameworks/Foundation.framework/Versions/C/Foundation /System/Library/Frameworks/Metal.framework/Versions/A/Metal /System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore /usr/lib/libSystem.B.dylib /usr/lib/libc++.1.dylib /usr/lib/libobjc.A.dylib /usr/lib/libz.1.dylib @rpath/libvulkan_kosmickrisp.dylib 
LIB_2=kk-arm64:libvulkan_kosmickrisp.dylib: archs=arm64 size=8780216 sha256=ec53980bc5b75afac4a3756470b0b6d87d79741faf31111449b0dc1dec58852a exports=vk_icdGetInstanceProcAddr vk_icdNegotiateLoaderICDInterfaceVersion  deps=/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation /System/Library/Frameworks/Foundation.framework/Versions/C/Foundation /System/Library/Frameworks/Metal.framework/Versions/A/Metal /System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore /usr/lib/libSystem.B.dylib /usr/lib/libc++.1.dylib /usr/lib/libobjc.A.dylib /usr/lib/libz.1.dylib @rpath/libvulkan_kosmickrisp.dylib 
LIB_3=moltenvk-release: archs=x86_64 arm64 size=10925552 sha256=aef00b13bcc808adf15b85bef9ae67393d92be7ed5dfe41cad16fa809e4a4c5f exports=vkGetInstanceProcAddr vk_icdGetInstanceProcAddr vk_icdNegotiateLoaderICDInterfaceVersion  deps=/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation /System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics /System/Library/Frameworks/Foundation.framework/Versions/C/Foundation /System/Library/Frameworks/IOKit.framework/Versions/A/IOKit /System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface /System/Library/Frameworks/Metal.framework/Versions/A/Metal /System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore /usr/lib/libSystem.B.dylib /usr/lib/libc++.1.dylib /usr/lib/libobjc.A.dylib @rpath/libMoltenVK.dylib 
LOOK_1=homebrew-moltenvk (look only, not loaded): archs=arm64 size=5344880 sha256=e21bceade8d0638bb2bc041f3166fbd54da19fa0958d8bbaff584afd7958d542 exports=vkGetInstanceProcAddr vk_icdGetInstanceProcAddr vk_icdNegotiateLoaderICDInterfaceVersion  deps=/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit /System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation /System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics /System/Library/Frameworks/Foundation.framework/Versions/C/Foundation /System/Library/Frameworks/IOKit.framework/Versions/A/IOKit /System/Library/Frameworks/IOSurface.framework/Versions/A/IOSurface /System/Library/Frameworks/Metal.framework/Versions/A/Metal /System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore /opt/homebrew/opt/molten-vk/lib/libMoltenVK.dylib /usr/lib/libSystem.B.dylib /usr/lib/libc++.1.dylib /usr/lib/libobjc.A.dylib 
LOOK_2=homebrew-vulkan-loader (look only, not loaded): archs=arm64 size=602000 sha256=e9e29f8aaf81e935fb8a989eba7ae93d62d58044a8aee13b453458558a520e46 exports=vkGetInstanceProcAddr  deps=/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation /opt/homebrew/opt/vulkan-loader/lib/libvulkan.1.dylib /usr/lib/libSystem.B.dylib 
HOMEBREW_SDL3=arm64 (look only; the probe uses its own SDL3 build)
VKCAPS_1_arm64=kk-x86_64:libvulkan_kosmickrisp.dylib has no arm64 code: fail: dlopen(./build/gfx/drivers/kk-x86_64/libvulkan_kosmickrisp.dylib, 0x000A): tried: './build/gfx/drivers/kk-x86_64/libvulkan_kos
VKCAPS_1_x86_64=kk-x86_64:libvulkan_kosmickrisp.dylib: exit 0; rosetta yes (this process is translated); entry vk_icdGetInstanceProcAddr; instance VK_SUCCESS (portability enumeration off); devices 1 (as DXVK makes the instance: 1 (VK_SUCCESS)); device Apple M1 Pro Vulkan 1.4.368
NEEDS_1_x86_64=accepted by DXVK 3.1.1 as is: no; failed: feat:core.fillModeNonSolid; of them used by D3D9: none
DEVICE_1_x86_64=DXVK set device: VK_SUCCESS (with the missing ones left out); triangle: PASS (want: inside 255,128,0 orange; outside 32,64,128 blue); pipeline ms: 3.164
VKCAPS_2_arm64=kk-arm64:libvulkan_kosmickrisp.dylib: exit 0; rosetta no; entry vk_icdGetInstanceProcAddr; instance VK_SUCCESS (portability enumeration off); devices 1 (as DXVK makes the instance: 1 (VK_SUCCESS)); device Apple M1 Pro Vulkan 1.4.368
NEEDS_2_arm64=accepted by DXVK 3.1.1 as is: no; failed: feat:core.fillModeNonSolid; of them used by D3D9: none
DEVICE_2_arm64=DXVK set device: VK_SUCCESS (with the missing ones left out); triangle: PASS (want: inside 255,128,0 orange; outside 32,64,128 blue); pipeline ms: 29.645
VKCAPS_2_x86_64=kk-arm64:libvulkan_kosmickrisp.dylib has no x86_64 code: fail: dlopen(./build/gfx/drivers/kk-arm64/libvulkan_kosmickrisp.dylib, 0x000A): tried: './build/gfx/drivers/kk-arm64/libvulkan_kosmi
VKCAPS_3_arm64=moltenvk-release: exit 0; rosetta no; entry vkGetInstanceProcAddr; instance VK_SUCCESS (portability enumeration off); devices 1 (as DXVK makes the instance: 1 (VK_SUCCESS)); device Apple M1 Pro Vulkan 1.3.357
NEEDS_3_arm64=accepted by DXVK 3.1.1 as is: no; failed: feat:core.geometryShader,feat:core.shaderCullDistance,ext:VK_EXT_depth_clip_enable,feat:VK_EXT_depth_clip_enable.depthClipEnable,feat:VK_EXT_robustness2.robustBufferAccess2,feat:VK_EXT_robustness2.nullDescriptor; of them used by D3D9: ext:VK_EXT_depth_clip_enable(common),feat:VK_EXT_depth_clip_enable.depthClipEnable(common),feat:VK_EXT_robustness2.robustBufferAccess2(core),feat:VK_EXT_robustness2.nullDescriptor(core)
DEVICE_3_arm64=DXVK set device: VK_SUCCESS (with the missing ones left out); triangle: PASS (want: inside 255,128,0 orange; outside 32,64,128 blue); pipeline ms: 23.470
VKCAPS_3_x86_64=moltenvk-release: exit 0; rosetta yes (this process is translated); entry vkGetInstanceProcAddr; instance VK_SUCCESS (portability enumeration off); devices 1 (as DXVK makes the instance: 1 (VK_SUCCESS)); device Apple M1 Pro Vulkan 1.3.357
NEEDS_3_x86_64=accepted by DXVK 3.1.1 as is: no; failed: feat:core.geometryShader,feat:core.shaderCullDistance,ext:VK_EXT_depth_clip_enable,feat:VK_EXT_depth_clip_enable.depthClipEnable,feat:VK_EXT_robustness2.robustBufferAccess2,feat:VK_EXT_robustness2.nullDescriptor; of them used by D3D9: ext:VK_EXT_depth_clip_enable(common),feat:VK_EXT_depth_clip_enable.depthClipEnable(common),feat:VK_EXT_robustness2.robustBufferAccess2(core),feat:VK_EXT_robustness2.nullDescriptor(core)
DEVICE_3_x86_64=DXVK set device: VK_SUCCESS (with the missing ones left out); triangle: PASS (want: inside 255,128,0 orange; outside 32,64,128 blue); pipeline ms: 25.935
VKCAPS_LR_1=kk-x86_64:libvulkan_kosmickrisp.dylib in the game's process shape: exit 0; instance VK_SUCCESS (portability enumeration off); device Apple M1 Pro; DXVK set device: VK_SUCCESS (with the missing ones left out); triangle: PASS (want: inside 255,128,0 orange; outside 32,64,128 blue)
LR_VKCAPS_1=reserve 0x000010000-0x080000000; load ok vkcaps-lr-x86_64.dylib in 1.1 ms; entry: low_foreign=0 below4g=33 signals=2:ignore 3:ignore; after_device: low_foreign=0 below4g=108 signals=2:ignore 3:ignore; end: low_foreign=0 below4g=108 signals=2:ignore 3:ignore
VKCAPS_LR_3=moltenvk-release in the game's process shape: exit 0; instance VK_SUCCESS (portability enumeration off); device Apple M1 Pro; DXVK set device: VK_SUCCESS (with the missing ones left out); triangle: PASS (want: inside 255,128,0 orange; outside 32,64,128 blue)
LR_VKCAPS_3=reserve 0x000010000-0x080000000; load ok vkcaps-lr-x86_64.dylib in 0.9 ms; entry: low_foreign=0 below4g=33 signals=2:ignore 3:ignore; after_device: low_foreign=0 below4g=107 signals=2:ignore 3:ignore; end: low_foreign=0 below4g=107 signals=2:ignore 3:ignore
SURFACE_1_x86_64_main=kk-x86_64:libvulkan_kosmickrisp.dylib: exit 0; SURF.sdl_vulkan_load=fail (./build/gfx/drivers/kk-x86_64/libvulkan_kosmickrisp.dylib): Failed to find vkGetInstanceProcAddr in either executable or ./build/gfx/drivers/kk-x86_64/libvulkan_kosmickrisp.dylib: (null);
SURFACE_1_x86_64_main_SHIM=kk-x86_64:libvulkan_kosmickrisp.dylib with the shim: exit 0; SURF.sdl_vulkan_load=ok ((none: look in the process));SURF.create=ok;SURF.DEV0.present_modes=IMMEDIATE,FIFO;
SURFACE_1_x86_64_thread=kk-x86_64:libvulkan_kosmickrisp.dylib: exit 0; SURF.sdl_init=fail: No available video device;
SURFACE_1_x86_64_thread_SHIM=kk-x86_64:libvulkan_kosmickrisp.dylib with the shim: exit 0; SURF.sdl_init=fail: No available video device;
SURFACE_2_arm64_main=kk-arm64:libvulkan_kosmickrisp.dylib: exit 0; SURF.sdl_vulkan_load=fail (./build/gfx/drivers/kk-arm64/libvulkan_kosmickrisp.dylib): Failed to find vkGetInstanceProcAddr in either executable or ./build/gfx/drivers/kk-arm64/libvulkan_kosmickrisp.dylib: (null);
SURFACE_2_arm64_main_SHIM=kk-arm64:libvulkan_kosmickrisp.dylib with the shim: exit 0; SURF.sdl_vulkan_load=ok ((none: look in the process));SURF.create=ok;SURF.DEV0.present_modes=IMMEDIATE,FIFO;
SURFACE_2_arm64_thread=kk-arm64:libvulkan_kosmickrisp.dylib: exit 0; SURF.sdl_init=fail: No available video device;
SURFACE_2_arm64_thread_SHIM=kk-arm64:libvulkan_kosmickrisp.dylib with the shim: exit 0; SURF.sdl_init=fail: No available video device;
SURFACE_3_x86_64_main=moltenvk-release: exit 0; SURF.sdl_vulkan_load=ok (./build/gfx/drivers/moltenvk/MoltenVK/MoltenVK/dynamic/dylib/macOS/libMoltenVK.dylib);SURF.create=ok;SURF.DEV0.present_modes=FIFO,IMMEDIATE;
SURFACE_3_x86_64_thread=moltenvk-release: exit 0; SURF.sdl_init=fail: No available video device;
SURFACE_3_arm64_main=moltenvk-release: exit 0; SURF.sdl_vulkan_load=ok (./build/gfx/drivers/moltenvk/MoltenVK/MoltenVK/dynamic/dylib/macOS/libMoltenVK.dylib);SURF.create=ok;SURF.DEV0.present_modes=FIFO,IMMEDIATE;
SURFACE_3_arm64_thread=moltenvk-release: exit 0; SURF.sdl_init=fail: No available video device;
D3D9_dxvk_1=kk-x86_64:libvulkan_kosmickrisp.dylib: exit 0; RESULT PASS pass 23 fail 0 info 3 skip 1
    STEP 25 present_vsync SKIP the window is hidden: under FIFO a hidden window gets no frames from the compositor, so Present would wait for ever (measured on Linux, weston)
    TIMING immediate frames=120 total_ms=1186.3 median_ms=8.408 p99_ms=15.353 max_ms=199.136
    TIMING after_reset frames=60 total_ms=494.2 median_ms=8.534 p99_ms=12.023 max_ms=12.023
    first draw with a new shader pair: 221.826 ms to complete; the same draw again: 0.614 ms (0.619 ms wall)
    first draw with a new shader pair: 39.666 ms to complete
D3D9_dxvk_1_ANSWERS=434 answers, 34 differ from Linux (q-diff.txt)
D3D9_LR_dxvk_1=kk-x86_64:libvulkan_kosmickrisp.dylib in the game's process shape (hidden): exit 0; RESULT PASS pass 23 fail 0 info 3 skip 1
LR_D3D9_dxvk_1=reserve 0x000010000-0x080000000; load ok d3d9probe-lr-dxvk.dylib in 21.4 ms; entry: low_foreign=0 below4g=54 signals=2:ignore 3:ignore; after_device: low_foreign=0 below4g=201 signals=2:ignore 3:ignore 15:handler; after_frames: low_foreign=0 below4g=547 signals=2:ignore 3:ignore 15:handler; end: low_foreign=0 below4g=176 signals=2:ignore 3:ignore
D3D9_dxvk_3=moltenvk-release: exit signal 6 (ABRT); 
D3D9_dxvk_3_ANSWERS=none: the probe stopped before the adapter questions
D3D9_LR_dxvk_3=moltenvk-release in the game's process shape (hidden): exit signal 6 (ABRT); 
LR_D3D9_dxvk_3=reserve 0x000010000-0x080000000; load ok d3d9probe-lr-dxvk.dylib in 18.0 ms; entry: low_foreign=0 below4g=54 signals=2:ignore 3:ignore
```

Raw outputs: raw/ (log.txt is the console log, commands.txt every command with its exit code).

Privacy scrub: done and checked (clone path, home path, login and host names replaced by ".", "~", USER, HOST; device UUIDs removed).
