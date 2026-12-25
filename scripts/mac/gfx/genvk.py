#!/usr/bin/env python3
# genvk.py: makes vkcaps_gen.h, the member tables vkcaps.c uses to print and set Vulkan feature and
# property structures by name. It reads the Vulkan headers the probe is compiled with, so "every feature
# flag" always means every member the headers know (core 1.0 up to the newest VkPhysicalDeviceVulkan1xFeatures
# in them, plus the extension structures listed below).
#
#   python3 -I genvk.py <vulkan include dir (the folder holding vulkan/vulkan_core.h)> <output .h>
#
# Part of the Mac graphics probe (scripts/mac/gfx). No game code. Written on Linux; on macOS untested.
import re
import sys

if len(sys.argv) != 3:
    sys.exit("usage: genvk.py <include dir> <out.h>")
inc, out = sys.argv[1], sys.argv[2]
text = ""
for name in ("vulkan_core.h", "vulkan_beta.h"):
    try:
        with open(f"{inc}/vulkan/{name}", encoding="utf-8") as f:
            text += f.read() + "\n"
    except OSError:
        if name == "vulkan_core.h":
            raise

# ---- what the headers define
structs = {}   # name -> [(type, member, is_array)]
for m in re.finditer(r"typedef struct (Vk\w+) \{(.*?)\} \1;", text, re.S):
    members = []
    for line in m.group(2).split("\n"):
        line = line.split("//")[0].strip()
        if not line.endswith(";"):
            continue
        mm = re.match(r"(?:const\s+)?(\w+)\s*(\*?)\s*(?:const\b\s*\*?\s*)?(\w+)\s*(\[[^\]]+\])?\s*;", line)
        if not mm:
            continue
        typ, ptr, name, arr = mm.groups()
        if ptr or "*" in line:
            typ = "POINTER"
        members.append((typ, name, bool(arr)))
    structs[m.group(1)] = members
aliases = dict((b, a) for a, b in re.findall(r"typedef (Vk\w+) (Vk\w+);", text))
flags32 = set(re.findall(r"typedef VkFlags (Vk\w+);", text))
flags64 = set(re.findall(r"typedef VkFlags64 (Vk\w+);", text))
enums = set(re.findall(r"typedef enum (Vk\w+) \{", text))
stypes = set(re.findall(r"\b(VK_STRUCTURE_TYPE_\w+)\s*=", text))


def resolve(name):
    seen = 0
    while name in aliases and name not in structs and seen < 8:
        name = aliases[name]
        seen += 1
    return name


def stype_of(ctype):
    # VkPhysicalDeviceRobustness2FeaturesEXT -> VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT
    key = ctype[2:].upper()
    for s in stypes:
        if s[len("VK_STRUCTURE_TYPE_"):].replace("_", "") == key:
            return s
    return None


# ---- what the probe prints: (group, kind, C type candidates, extension or None, minimum core version)
# Features: core 1.0 lives in VkPhysicalDeviceFeatures2.features; vk11.. are the core version blocks.
WANT = [
    ("core", "F", ["VkPhysicalDeviceFeatures"], None, 0),
    ("vk11", "F", ["VkPhysicalDeviceVulkan11Features"], None, 12),
    ("vk12", "F", ["VkPhysicalDeviceVulkan12Features"], None, 12),
    ("vk13", "F", ["VkPhysicalDeviceVulkan13Features"], None, 13),
    ("vk14", "F", ["VkPhysicalDeviceVulkan14Features"], None, 14),
    ("vk15", "F", ["VkPhysicalDeviceVulkan15Features"], None, 15),
    ("core", "P", ["VkPhysicalDeviceProperties"], None, 0),
    ("vk11", "P", ["VkPhysicalDeviceVulkan11Properties"], None, 12),
    ("vk12", "P", ["VkPhysicalDeviceVulkan12Properties"], None, 12),
    ("vk13", "P", ["VkPhysicalDeviceVulkan13Properties"], None, 13),
    ("vk14", "P", ["VkPhysicalDeviceVulkan14Properties"], None, 14),
    ("vk15", "P", ["VkPhysicalDeviceVulkan15Properties"], None, 15),
]
EXT_F = [
    # required by DXVK 3.1.1
    ("VK_EXT_robustness2", ["VkPhysicalDeviceRobustness2FeaturesEXT"]),
    ("VK_KHR_robustness2", ["VkPhysicalDeviceRobustness2FeaturesKHR"]),
    ("VK_EXT_depth_clip_enable", ["VkPhysicalDeviceDepthClipEnableFeaturesEXT"]),
    ("VK_KHR_maintenance5", ["VkPhysicalDeviceMaintenance5FeaturesKHR"]),
    ("VK_KHR_maintenance6", ["VkPhysicalDeviceMaintenance6FeaturesKHR"]),
    # optional in DXVK 3.1.1 (dxvk_device_info.cpp getFeatureList)
    ("VK_KHR_maintenance7", ["VkPhysicalDeviceMaintenance7FeaturesKHR"]),
    ("VK_KHR_maintenance8", ["VkPhysicalDeviceMaintenance8FeaturesKHR"]),
    ("VK_KHR_maintenance9", ["VkPhysicalDeviceMaintenance9FeaturesKHR"]),
    ("VK_KHR_maintenance10", ["VkPhysicalDeviceMaintenance10FeaturesKHR"]),
    ("VK_KHR_maintenance11", ["VkPhysicalDeviceMaintenance11FeaturesKHR"]),
    ("VK_EXT_attachment_feedback_loop_layout", ["VkPhysicalDeviceAttachmentFeedbackLoopLayoutFeaturesEXT"]),
    ("VK_EXT_border_color_swizzle", ["VkPhysicalDeviceBorderColorSwizzleFeaturesEXT"]),
    ("VK_EXT_custom_border_color", ["VkPhysicalDeviceCustomBorderColorFeaturesEXT"]),
    ("VK_EXT_depth_bias_control", ["VkPhysicalDeviceDepthBiasControlFeaturesEXT"]),
    ("VK_EXT_descriptor_buffer", ["VkPhysicalDeviceDescriptorBufferFeaturesEXT"]),
    ("VK_EXT_descriptor_heap", ["VkPhysicalDeviceDescriptorHeapFeaturesEXT"]),
    ("VK_EXT_dynamic_rendering_unused_attachments", ["VkPhysicalDeviceDynamicRenderingUnusedAttachmentsFeaturesEXT"]),
    ("VK_EXT_extended_dynamic_state3", ["VkPhysicalDeviceExtendedDynamicState3FeaturesEXT"]),
    ("VK_EXT_fragment_shader_interlock", ["VkPhysicalDeviceFragmentShaderInterlockFeaturesEXT"]),
    ("VK_EXT_graphics_pipeline_library", ["VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT"]),
    ("VK_EXT_line_rasterization", ["VkPhysicalDeviceLineRasterizationFeaturesEXT"]),
    ("VK_EXT_memory_priority", ["VkPhysicalDeviceMemoryPriorityFeaturesEXT"]),
    ("VK_EXT_multi_draw", ["VkPhysicalDeviceMultiDrawFeaturesEXT"]),
    ("VK_EXT_non_seamless_cube_map", ["VkPhysicalDeviceNonSeamlessCubeMapFeaturesEXT"]),
    ("VK_EXT_pageable_device_local_memory", ["VkPhysicalDevicePageableDeviceLocalMemoryFeaturesEXT"]),
    ("VK_EXT_shader_module_identifier", ["VkPhysicalDeviceShaderModuleIdentifierFeaturesEXT"]),
    ("VK_EXT_swapchain_maintenance1", ["VkPhysicalDeviceSwapchainMaintenance1FeaturesEXT"]),
    ("VK_EXT_transform_feedback", ["VkPhysicalDeviceTransformFeedbackFeaturesEXT"]),
    ("VK_EXT_vertex_attribute_divisor", ["VkPhysicalDeviceVertexAttributeDivisorFeaturesEXT"]),
    ("VK_KHR_device_fault", ["VkPhysicalDeviceFaultFeaturesKHR"]),
    ("VK_KHR_dynamic_rendering_local_read", ["VkPhysicalDeviceDynamicRenderingLocalReadFeaturesKHR"]),
    ("VK_KHR_present_id", ["VkPhysicalDevicePresentIdFeaturesKHR"]),
    ("VK_KHR_present_id2", ["VkPhysicalDevicePresentId2FeaturesKHR"]),
    ("VK_KHR_present_wait", ["VkPhysicalDevicePresentWaitFeaturesKHR"]),
    ("VK_KHR_present_wait2", ["VkPhysicalDevicePresentWait2FeaturesKHR"]),
    ("VK_KHR_shader_float_controls2", ["VkPhysicalDeviceShaderFloatControls2FeaturesKHR"]),
    ("VK_KHR_shader_subgroup_uniform_control_flow", ["VkPhysicalDeviceShaderSubgroupUniformControlFlowFeaturesKHR"]),
    ("VK_KHR_shader_untyped_pointers", ["VkPhysicalDeviceShaderUntypedPointersFeaturesKHR"]),
    ("VK_KHR_swapchain_maintenance1", ["VkPhysicalDeviceSwapchainMaintenance1FeaturesKHR"]),
    ("VK_KHR_unified_image_layouts", ["VkPhysicalDeviceUnifiedImageLayoutsFeaturesKHR"]),
    # not used by DXVK, but tells what a Metal driver lacks
    ("VK_KHR_portability_subset", ["VkPhysicalDevicePortabilitySubsetFeaturesKHR"]),
    ("VK_EXT_extended_dynamic_state", ["VkPhysicalDeviceExtendedDynamicStateFeaturesEXT"]),
    ("VK_EXT_extended_dynamic_state2", ["VkPhysicalDeviceExtendedDynamicState2FeaturesEXT"]),
]
EXT_P = [
    ("VK_EXT_robustness2", ["VkPhysicalDeviceRobustness2PropertiesEXT"]),
    ("VK_KHR_robustness2", ["VkPhysicalDeviceRobustness2PropertiesKHR"]),
    ("VK_KHR_maintenance5", ["VkPhysicalDeviceMaintenance5PropertiesKHR"]),
    ("VK_KHR_maintenance6", ["VkPhysicalDeviceMaintenance6PropertiesKHR"]),
    ("VK_EXT_custom_border_color", ["VkPhysicalDeviceCustomBorderColorPropertiesEXT"]),
    ("VK_EXT_extended_dynamic_state3", ["VkPhysicalDeviceExtendedDynamicState3PropertiesEXT"]),
    ("VK_EXT_graphics_pipeline_library", ["VkPhysicalDeviceGraphicsPipelineLibraryPropertiesEXT"]),
    ("VK_EXT_line_rasterization", ["VkPhysicalDeviceLineRasterizationPropertiesEXT"]),
    ("VK_EXT_multi_draw", ["VkPhysicalDeviceMultiDrawPropertiesEXT"]),
    ("VK_EXT_transform_feedback", ["VkPhysicalDeviceTransformFeedbackPropertiesEXT"]),
    ("VK_EXT_vertex_attribute_divisor", ["VkPhysicalDeviceVertexAttributeDivisorPropertiesEXT"]),
    ("VK_KHR_portability_subset", ["VkPhysicalDevicePortabilitySubsetPropertiesKHR"]),
]
for ext, cands in EXT_F:
    WANT.append((ext, "F", cands, ext, 0))
for ext, cands in EXT_P:
    WANT.append((ext, "P", cands, ext, 0))

SIMPLE = {
    "VkBool32": "VKC_BOOL", "uint32_t": "VKC_U32", "int32_t": "VKC_I32", "uint64_t": "VKC_U64",
    "VkDeviceSize": "VKC_U64", "size_t": "VKC_SIZE", "float": "VKC_F32", "uint8_t": "VKC_U8",
    "char": "VKC_STR", "VkConformanceVersion": "VKC_CONF", "VkExtent2D": "VKC_EXT2D",
}
SUBSTRUCT = {"VkPhysicalDeviceLimits", "VkPhysicalDeviceSparseProperties"}

lines = []
emit = lines.append
emit("/* vkcaps_gen.h: made by genvk.py from the Vulkan headers; do not edit. */")
emit("#ifndef VKCAPS_GEN_H")
emit("#define VKCAPS_GEN_H")
skipped = []


def member_rows(ctype, members):
    rows = []
    for typ, name, arr in members:
        if name in ("sType", "pNext"):
            continue
        if typ in SUBSTRUCT:
            rows.append(f'  {{ "{name}", VKC_SUB, offsetof({ctype}, {name}), 1, vkc_m_{typ}, '
                        f'sizeof(vkc_m_{typ}) / sizeof(vkc_m_{typ}[0]) }},')
            continue
        if typ in SIMPLE:
            kind = SIMPLE[typ]
        elif typ in flags32:
            kind = "VKC_FLAGS32"
        elif typ in flags64:
            kind = "VKC_FLAGS64"
        elif typ in enums:
            kind = "VKC_ENUM"
        else:
            skipped.append(f"{ctype}.{name} ({typ})")
            continue
        if kind == "VKC_U8" and arr:
            kind = "VKC_UUID"
        dim = f"(int)(sizeof((({ctype} *)0)->{name}) / sizeof((({ctype} *)0)->{name}[0]))" if arr else "1"
        rows.append(f'  {{ "{name}", {kind}, offsetof({ctype}, {name}), {dim}, 0, 0 }},')
    return rows


for sub in sorted(SUBSTRUCT):
    emit(f"static const vkc_member vkc_m_{sub}[] = {{")
    lines.extend(member_rows(sub, structs[sub]))
    emit("};")

table = []
done_stype = {}
for group, kind, cands, ext, minver in WANT:
    ctype = next((c for c in cands if resolve(c) in structs), None)
    if not ctype:
        emit(f"/* not in these headers: {group} {kind} {' '.join(cands)} */")
        continue
    real = resolve(ctype)
    if kind == "F" and group == "core":
        st = "0"
    elif kind == "P" and group == "core":
        st = "0"
    else:
        st = stype_of(real) or stype_of(ctype)
        if not st:
            emit(f"/* no structure type found for {ctype} */")
            continue
    rows = member_rows(real, structs[real])
    ident = f"vkc_m_{group}_{kind}".replace("-", "_")
    emit(f"static const vkc_member {ident}[] = {{")
    lines.extend(rows if rows else ['  { 0, 0, 0, 0, 0, 0 },'])
    emit("};")
    # the portability subset structures are in vulkan_beta.h: vkcaps.c defines VK_ENABLE_BETA_EXTENSIONS
    cext = '"' + ext + '"' if ext else "0"
    isf = "1" if kind == "F" else "0"
    table.append(("", f'  {{ "{group}", {isf}, "{ctype}", (VkStructureType){st}, '
                      f'sizeof({real}), {cext}, {minver}, {ident}, {len(rows)} }},'))

emit("static const vkc_struct vkc_structs[] = {")
for cond, row in table:
    if cond:
        emit(f"#ifdef {cond}")
    emit(row)
    if cond:
        emit("#endif")
emit("};")
emit("#define VKC_NSTRUCTS ((int)(sizeof(vkc_structs) / sizeof(vkc_structs[0])))")
for s in skipped:
    emit(f"/* member not printed (type has no printer): {s} */")
emit("#endif")
with open(out, "w", encoding="utf-8") as f:
    f.write("\n".join(lines) + "\n")
print(f"genvk: {len(table)} structures, {len(skipped)} members without a printer -> {out}")
