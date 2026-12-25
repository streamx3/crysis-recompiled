/* vkcaps.c: prints, as KEY=VALUE lines, what one Vulkan implementation offers, and makes one device with
 * the feature set DXVK 3.1.1 requires and draws one triangle with it.
 *
 * Part of the Mac graphics probe (scripts/mac/gfx, see README.md there). No game code, no DXVK code.
 * Written and tested on Linux x86-64; everything about macOS in it is UNTESTED.
 *
 *   vkcaps [--lib PATH] [--needs dxvk-needs.txt] [--ppm FILE] [--no-device] [--no-portability]
 *          [--surface] [--surface-thread] [--shim]
 *
 *   --lib PATH        the Vulkan library to dlopen: a Vulkan loader (libvulkan.so.1, libvulkan.1.dylib), or a
 *                     driver (ICD) directly (libvulkan_kosmickrisp.dylib, libMoltenVK.dylib, libvulkan_intel.so).
 *                     Default: the platform's loader name. A driver that exports only the vk_icd* entry points
 *                     (as Mesa drivers do) is used through vk_icdGetInstanceProcAddr after
 *                     vk_icdNegotiateLoaderICDInterfaceVersion.
 *   --needs FILE      dxvk-needs.txt: makes a device with exactly the features and extensions marked "req"
 *                     there (minus any that are absent, which are listed), then draws a triangle with it.
 *   --ppm FILE        where the triangle picture goes (P6 PPM, 64x64).
 *   --no-device       only the listing, no device.
 *   --no-portability  never enable VK_KHR_portability_enumeration (DXVK 3.1.1 does not enable it).
 *   --surface         (built with -DVKCAPS_SDL3) make a hidden SDL3 window, a Vulkan surface on it through
 *                     SDL3, and print the surface's formats, present modes and capabilities.
 *   --surface-thread  the same, but the window and surface are made on a second thread (macOS wants window
 *                     work on the main thread; this tells what happens when it is not).
 *   --shim            (macOS builds) the program exports vkGetInstanceProcAddr itself, forwarding to the library
 *                     of --lib, and SDL3 is given no library path: SDL3 on Cocoa first looks for
 *                     vkGetInstanceProcAddr already in the process. This is how a driver without its own
 *                     vkGetInstanceProcAddr could serve both DXVK and SDL3.
 *
 * Built with -DLR_DYLIB it is a library with lr_main() instead of main(), run by lrhost.c in the game's process
 * shape (the low 2 GB owned by the stub); it then also prints lrhost's LR.* lines at entry, after the device
 * and at the end.
 *
 * Output: one KEY=VALUE per line on stdout; nothing is written anywhere else except the --ppm file.
 * Every failure is printed as a value and the program goes on. Exit status 0 unless it could not even start.
 */
#define VK_NO_PROTOTYPES
#define VK_ENABLE_BETA_EXTENSIONS
#include <vulkan/vulkan.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dlfcn.h>
#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif
#ifdef VKCAPS_SDL3
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <pthread.h>
#endif

enum { VKC_BOOL, VKC_U32, VKC_I32, VKC_U64, VKC_SIZE, VKC_F32, VKC_U8, VKC_STR, VKC_UUID, VKC_CONF, VKC_EXT2D,
       VKC_FLAGS32, VKC_FLAGS64, VKC_ENUM, VKC_SUB };
typedef struct vkc_member {
    const char *name;
    int kind;
    size_t off;
    int dim;
    const struct vkc_member *sub;
    size_t nsub;
} vkc_member;
typedef struct {
    const char *group;      /* core, vk11.., or the extension name */
    int features;           /* 1 features, 0 properties */
    const char *ctype;
    VkStructureType stype;  /* 0 for the core 1.0 structures */
    size_t size;
    const char *ext;        /* the extension that must be listed, or NULL */
    uint32_t minver;        /* 12 = Vulkan 1.2 and so on; 0 = none */
    const vkc_member *m;
    int n;
} vkc_struct;
#include "vkcaps_gen.h"

#define VKCAPS_VERSION 2

#ifdef LR_DYLIB
/* set by lrhost.c before it calls lr_main: prints what is mapped in the low range (see lrhost.c) */
__attribute__((visibility("default"))) void (*lr_scan_hook)(const char *where);
#define LR_SCAN(w) do { if (lr_scan_hook) lr_scan_hook(w); } while (0)
#else
#define LR_SCAN(w) do { } while (0)
#endif

static PFN_vkGetInstanceProcAddr gipa;
static const char *lib_path;
static int g_portability = 1;

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static const char *vkr(VkResult r) {
    static char buf[32];
    switch (r) {
#define R(x) case x: return #x;
    R(VK_SUCCESS) R(VK_NOT_READY) R(VK_TIMEOUT) R(VK_INCOMPLETE) R(VK_ERROR_OUT_OF_HOST_MEMORY)
    R(VK_ERROR_OUT_OF_DEVICE_MEMORY) R(VK_ERROR_INITIALIZATION_FAILED) R(VK_ERROR_DEVICE_LOST)
    R(VK_ERROR_MEMORY_MAP_FAILED) R(VK_ERROR_LAYER_NOT_PRESENT) R(VK_ERROR_EXTENSION_NOT_PRESENT)
    R(VK_ERROR_FEATURE_NOT_PRESENT) R(VK_ERROR_INCOMPATIBLE_DRIVER) R(VK_ERROR_TOO_MANY_OBJECTS)
    R(VK_ERROR_FORMAT_NOT_SUPPORTED) R(VK_ERROR_SURFACE_LOST_KHR) R(VK_ERROR_NATIVE_WINDOW_IN_USE_KHR)
    R(VK_ERROR_UNKNOWN)
#undef R
    default: snprintf(buf, sizeof buf, "VkResult(%d)", (int)r); return buf;
    }
}

static void kv(const char *k, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void kv(const char *k, const char *fmt, ...) {
    va_list ap;
    printf("%s=", k);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

static void ver_str(uint32_t v, char *b, size_t n) {
    snprintf(b, n, "%u.%u.%u", VK_API_VERSION_MAJOR(v), VK_API_VERSION_MINOR(v), VK_API_VERSION_PATCH(v));
}

/* ---- the generic structure printer */
static void dump_members(const char *prefix, const void *base, const vkc_member *m, int n) {
    char key[512];
    for (int i = 0; i < n; i++) {
        const char *p = (const char *)base + m[i].off;
        if (!m[i].name) continue;
        snprintf(key, sizeof key, "%s.%s", prefix, m[i].name);
        switch (m[i].kind) {
        case VKC_SUB: dump_members(key, p, m[i].sub, (int)m[i].nsub); break;
        case VKC_STR: kv(key, "%.*s", m[i].dim, p); break;
        case VKC_UUID: {
            printf("%s=", key);
            for (int j = 0; j < m[i].dim; j++) printf("%02x", ((const uint8_t *)p)[j]);
            putchar('\n');
            break;
        }
        case VKC_CONF: {
            const VkConformanceVersion *c = (const VkConformanceVersion *)p;
            kv(key, "%u.%u.%u.%u", c->major, c->minor, c->subminor, c->patch);
            break;
        }
        case VKC_EXT2D: {
            const VkExtent2D *e = (const VkExtent2D *)p;
            kv(key, "%ux%u", e->width, e->height);
            break;
        }
        default:
            printf("%s=", key);
            for (int j = 0; j < m[i].dim; j++) {
                if (j) putchar(',');
                switch (m[i].kind) {
                case VKC_BOOL: printf("%u", ((const VkBool32 *)p)[j] ? 1u : 0u); break;
                case VKC_U32: printf("%u", ((const uint32_t *)p)[j]); break;
                case VKC_I32: printf("%d", ((const int32_t *)p)[j]); break;
                case VKC_U64: printf("%llu", (unsigned long long)((const uint64_t *)p)[j]); break;
                case VKC_SIZE: printf("%llu", (unsigned long long)((const size_t *)p)[j]); break;
                case VKC_F32: printf("%.9g", (double)((const float *)p)[j]); break;
                case VKC_U8: printf("%u", ((const uint8_t *)p)[j]); break;
                case VKC_FLAGS32: printf("0x%x", ((const uint32_t *)p)[j]); break;
                case VKC_FLAGS64: printf("0x%llx", (unsigned long long)((const uint64_t *)p)[j]); break;
                case VKC_ENUM: printf("%d", ((const int32_t *)p)[j]); break;
                }
            }
            putchar('\n');
        }
    }
}

static const vkc_member *find_member(const vkc_struct *s, const char *name) {
    for (int i = 0; i < s->n; i++)
        if (s->m[i].name && !strcmp(s->m[i].name, name)) return &s->m[i];
    return NULL;
}

static const vkc_struct *find_struct(const char *group, int features) {
    for (int i = 0; i < VKC_NSTRUCTS; i++)
        if (vkc_structs[i].features == features && !strcmp(vkc_structs[i].group, group)) return &vkc_structs[i];
    return NULL;
}

/* ---- loading the library */
static PFN_vkGetInstanceProcAddr icd_gipa;  /* for --shim */

#if defined(__APPLE__) && defined(VKCAPS_SHIM)
/* Exported from the program: SDL3 on Cocoa (and DXVK with the probe's macOS patch) look this name up in the
 * whole process first. It forwards to the library named with --lib. */
__attribute__((visibility("default"))) PFN_vkVoidFunction vkGetInstanceProcAddr(VkInstance i, const char *n) {
    return icd_gipa ? icd_gipa(i, n) : NULL;
}
#endif

static int load_library(void) {
    const char *names[] = {
#if defined(__APPLE__)
        "libvulkan.1.dylib", "libvulkan.dylib",
#else
        "libvulkan.so.1", "libvulkan.so",
#endif
    };
    void *h = NULL;
    if (lib_path) {
        h = dlopen(lib_path, RTLD_NOW | RTLD_GLOBAL);
        if (!h) { const char *e = dlerror(); kv("LIB.dlopen", "fail: %s", e ? e : "?"); return 0; }
    } else {
        for (size_t i = 0; i < sizeof names / sizeof names[0] && !h; i++) {
            h = dlopen(names[i], RTLD_NOW | RTLD_GLOBAL);
            if (h) lib_path = names[i];
            else { const char *e = dlerror(); kv("LIB.dlopen_try", "%s: %s", names[i], e ? e : "?"); }
        }
        if (!h) { kv("LIB.dlopen", "fail: no Vulkan loader found by name"); return 0; }
    }
    kv("LIB.path", "%s", lib_path);
    kv("LIB.dlopen", "ok");
    void *a = dlsym(h, "vkGetInstanceProcAddr");
    void *b = dlsym(h, "vk_icdGetInstanceProcAddr");
    void *c = dlsym(h, "vk_icdNegotiateLoaderICDInterfaceVersion");
    void *d = dlsym(h, "vkEnumerateInstanceVersion");
    kv("LIB.sym.vkGetInstanceProcAddr", "%s", a ? "yes" : "no");
    kv("LIB.sym.vk_icdGetInstanceProcAddr", "%s", b ? "yes" : "no");
    kv("LIB.sym.vk_icdNegotiateLoaderICDInterfaceVersion", "%s", c ? "yes" : "no");
    kv("LIB.sym.vkEnumerateInstanceVersion", "%s", d ? "yes" : "no");
    if (c) {
        /* as a loader would: offer the newest interface version we know (7), the driver answers its own */
        uint32_t v = 7;
        VkResult r = ((VkResult (*)(uint32_t *))c)(&v);
        kv("LIB.negotiate", "%s version %u", vkr(r), v);
    }
    if (a) { gipa = (PFN_vkGetInstanceProcAddr)a; kv("LIB.entry", "vkGetInstanceProcAddr"); }
    else if (b) { gipa = (PFN_vkGetInstanceProcAddr)b; kv("LIB.entry", "vk_icdGetInstanceProcAddr"); }
    else { kv("LIB.entry", "none: neither vkGetInstanceProcAddr nor vk_icdGetInstanceProcAddr"); return 0; }
    /* DXVK 3.1.1 and SDL3 look up only "vkGetInstanceProcAddr" (vulkan_loader.cpp, SDL_cocoavulkan.m) */
    kv("LIB.usable_by_dxvk_and_sdl3_as_is", "%s", a ? "yes" : "no (no vkGetInstanceProcAddr export)");
    icd_gipa = gipa;
    return 1;
}

/* ---- instance */
static VkInstance make_instance(uint32_t api, int portability, const char **extra, uint32_t nextra,
                                VkResult *res, int *used_portability) {
    PFN_vkEnumerateInstanceExtensionProperties eie =
        (PFN_vkEnumerateInstanceExtensionProperties)gipa(NULL, "vkEnumerateInstanceExtensionProperties");
    PFN_vkCreateInstance ci = (PFN_vkCreateInstance)gipa(NULL, "vkCreateInstance");
    const char *exts[64];
    uint32_t n = 0;
    int have_port = 0, have_gpdp2 = 0;
    *used_portability = 0;
    if (eie) {
        uint32_t cnt = 0;
        eie(NULL, &cnt, NULL);
        VkExtensionProperties *e = calloc(cnt ? cnt : 1, sizeof *e);
        eie(NULL, &cnt, e);
        for (uint32_t i = 0; i < cnt; i++) {
            if (!strcmp(e[i].extensionName, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)) have_port = 1;
            if (!strcmp(e[i].extensionName, VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME)) have_gpdp2 = 1;
        }
        free(e);
    }
    for (uint32_t i = 0; i < nextra && n < 60; i++) exts[n++] = extra[i];
    if (have_gpdp2 && api < VK_API_VERSION_1_1) exts[n++] = VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME;
    if (portability && have_port) { exts[n++] = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME; *used_portability = 1; }
    VkApplicationInfo ai = { VK_STRUCTURE_TYPE_APPLICATION_INFO, NULL, "vkcaps", 1, "none", 0, api };
    VkInstanceCreateInfo ici = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ici.pApplicationInfo = &ai;
    ici.enabledExtensionCount = n;
    ici.ppEnabledExtensionNames = exts;
    if (*used_portability) ici.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    VkInstance inst = VK_NULL_HANDLE;
    *res = ci ? ci(&ici, NULL, &inst) : VK_ERROR_INITIALIZATION_FAILED;
    return *res == VK_SUCCESS ? inst : VK_NULL_HANDLE;
}

#define IFN(inst, name) PFN_##name name = (PFN_##name)gipa(inst, #name)

/* ---- formats */
typedef struct { VkFormat f; const char *name; int depth; } fmt_t;
static const fmt_t formats[] = {
#define F(x, d) { VK_FORMAT_##x, #x, d },
    F(B8G8R8A8_UNORM, 0) F(B8G8R8A8_SRGB, 0) F(R8G8B8A8_UNORM, 0) F(R8G8B8A8_SRGB, 0) F(B8G8R8_UNORM, 0)
    F(R5G6B5_UNORM_PACK16, 0) F(B5G6R5_UNORM_PACK16, 0) F(A1R5G5B5_UNORM_PACK16, 0) F(A4R4G4B4_UNORM_PACK16, 0)
    F(B4G4R4A4_UNORM_PACK16, 0) F(A2R10G10B10_UNORM_PACK32, 0) F(A2B10G10R10_UNORM_PACK32, 0) F(R8_UNORM, 0)
    F(R8G8_UNORM, 0) F(R16_UNORM, 0) F(R8G8_SNORM, 0) F(R8G8B8A8_SNORM, 0) F(R16G16_SNORM, 0) F(R16G16_UNORM, 0)
    F(R16G16B16A16_UNORM, 0) F(BC1_RGBA_UNORM_BLOCK, 0) F(BC1_RGBA_SRGB_BLOCK, 0) F(BC2_UNORM_BLOCK, 0)
    F(BC2_SRGB_BLOCK, 0) F(BC3_UNORM_BLOCK, 0) F(BC3_SRGB_BLOCK, 0) F(BC4_UNORM_BLOCK, 0) F(BC5_UNORM_BLOCK, 0)
    F(R16_SFLOAT, 0) F(R16G16_SFLOAT, 0) F(R16G16B16A16_SFLOAT, 0) F(R32_SFLOAT, 0) F(R32G32_SFLOAT, 0)
    F(R32G32B32_SFLOAT, 0) F(R32G32B32A32_SFLOAT, 0) F(R8G8B8A8_UINT, 0) F(R16G16_SINT, 0) F(R16G16B16A16_SINT, 0)
    F(R8G8B8A8_USCALED, 0) F(R16G16_SSCALED, 0) F(R16G16B16A16_SSCALED, 0) F(A2B10G10R10_UNORM_PACK32, 0)
    F(D16_UNORM, 1) F(D16_UNORM_S8_UINT, 1) F(D24_UNORM_S8_UINT, 1) F(X8_D24_UNORM_PACK32, 1) F(D32_SFLOAT, 1)
    F(D32_SFLOAT_S8_UINT, 1) F(S8_UINT, 1)
#undef F
};

static void feat_letters(VkFormatFeatureFlags f, char *b, size_t n) {
    static const struct { VkFormatFeatureFlags bit; const char *l; } t[] = {
        { VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT, "SAMPLED" },
        { VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT, "FILTER_LINEAR" },
        { VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT, "COLOR_ATT" },
        { VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT, "COLOR_BLEND" },
        { VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT, "DEPTH_STENCIL_ATT" },
        { VK_FORMAT_FEATURE_BLIT_SRC_BIT, "BLIT_SRC" }, { VK_FORMAT_FEATURE_BLIT_DST_BIT, "BLIT_DST" },
        { VK_FORMAT_FEATURE_TRANSFER_SRC_BIT, "TRANSFER_SRC" }, { VK_FORMAT_FEATURE_TRANSFER_DST_BIT, "TRANSFER_DST" },
        { VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT, "STORAGE" },
        { VK_FORMAT_FEATURE_VERTEX_BUFFER_BIT, "VERTEX_BUFFER" },
        { VK_FORMAT_FEATURE_UNIFORM_TEXEL_BUFFER_BIT, "UNIFORM_TEXEL" },
        { VK_FORMAT_FEATURE_STORAGE_TEXEL_BUFFER_BIT, "STORAGE_TEXEL" },
    };
    b[0] = 0;
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (f & t[i].bit) { if (b[0]) strncat(b, "|", n - strlen(b) - 1); strncat(b, t[i].l, n - strlen(b) - 1); }
    if (!b[0]) snprintf(b, n, "none");
}

/* ---- the triangle: SPIR-V made with glslangValidator -V from the GLSL beside each array */
/* #version 450
 * void main() {
 *     vec2 p[3] = vec2[](vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(0.0, 0.5));
 *     gl_Position = vec4(p[gl_VertexIndex], 0.0, 1.0);
 * } */
#include "vkcaps_spv.h"

static int mem_type(const VkPhysicalDeviceMemoryProperties *mp, uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < mp->memoryTypeCount; i++)
        if ((bits & (1u << i)) && (mp->memoryTypes[i].propertyFlags & want) == want) return (int)i;
    return -1;
}

static void triangle(const char *P, VkInstance inst, VkPhysicalDevice pd, VkDevice dev, uint32_t qf,
                     const char *ppm) {
    char k[256];
#define K(s) (snprintf(k, sizeof k, "%s.TRI.%s", P, s), k)
    IFN(inst, vkGetDeviceProcAddr);
    IFN(inst, vkGetPhysicalDeviceMemoryProperties);
#define DFN(name) PFN_##name name = (PFN_##name)vkGetDeviceProcAddr(dev, #name)
    DFN(vkGetDeviceQueue); DFN(vkCreateImage); DFN(vkGetImageMemoryRequirements); DFN(vkAllocateMemory);
    DFN(vkBindImageMemory); DFN(vkCreateImageView); DFN(vkCreateRenderPass); DFN(vkCreateFramebuffer);
    DFN(vkCreateShaderModule); DFN(vkCreatePipelineLayout); DFN(vkCreateGraphicsPipelines);
    DFN(vkCreateBuffer); DFN(vkGetBufferMemoryRequirements); DFN(vkBindBufferMemory); DFN(vkMapMemory);
    DFN(vkCreateCommandPool); DFN(vkAllocateCommandBuffers); DFN(vkBeginCommandBuffer); DFN(vkCmdBeginRenderPass);
    DFN(vkCmdBindPipeline); DFN(vkCmdDraw); DFN(vkCmdEndRenderPass); DFN(vkCmdCopyImageToBuffer);
    DFN(vkEndCommandBuffer); DFN(vkQueueSubmit); DFN(vkQueueWaitIdle); DFN(vkCmdPipelineBarrier);
    DFN(vkDestroyPipeline); DFN(vkDestroyPipelineLayout); DFN(vkDestroyShaderModule); DFN(vkDestroyRenderPass);
    DFN(vkDestroyFramebuffer); DFN(vkDestroyImageView); DFN(vkDestroyImage); DFN(vkDestroyBuffer);
    DFN(vkFreeMemory); DFN(vkDestroyCommandPool);
#undef DFN
    const uint32_t W = 64, H = 64;
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    VkResult r;
    VkImageCreateInfo ii = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ii.imageType = VK_IMAGE_TYPE_2D; ii.format = VK_FORMAT_R8G8B8A8_UNORM; ii.extent = (VkExtent3D){ W, H, 1 };
    ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    VkImage img; VkDeviceMemory imem, bmem; VkImageView view; VkRenderPass rp; VkFramebuffer fb;
    VkShaderModule vsm, fsm; VkPipelineLayout pl; VkPipeline pipe; VkBuffer buf; VkCommandPool pool;
    if ((r = vkCreateImage(dev, &ii, NULL, &img))) { kv(K("result"), "FAIL vkCreateImage %s", vkr(r)); return; }
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(dev, img, &mr);
    VkMemoryAllocateInfo mai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size,
                                 (uint32_t)mem_type(&mp, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) };
    if ((int)mai.memoryTypeIndex < 0) mai.memoryTypeIndex = (uint32_t)mem_type(&mp, mr.memoryTypeBits, 0);
    if ((r = vkAllocateMemory(dev, &mai, NULL, &imem))) { kv(K("result"), "FAIL vkAllocateMemory %s", vkr(r)); return; }
    vkBindImageMemory(dev, img, imem, 0);
    VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = ii.format;
    vi.subresourceRange = (VkImageSubresourceRange){ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    if ((r = vkCreateImageView(dev, &vi, NULL, &view))) { kv(K("result"), "FAIL vkCreateImageView %s", vkr(r)); return; }
    VkAttachmentDescription ad = { 0, ii.format, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR,
                                   VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                   VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED,
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL };
    VkAttachmentReference ar = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sd = { 0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, NULL, 1, &ar, NULL, NULL, 0, NULL };
    VkSubpassDependency dep = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                                VK_ACCESS_TRANSFER_READ_BIT, 0 };
    VkRenderPassCreateInfo rpi = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, NULL, 0, 1, &ad, 1, &sd, 1, &dep };
    if ((r = vkCreateRenderPass(dev, &rpi, NULL, &rp))) { kv(K("result"), "FAIL vkCreateRenderPass %s", vkr(r)); return; }
    VkFramebufferCreateInfo fbi = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, NULL, 0, rp, 1, &view, W, H, 1 };
    if ((r = vkCreateFramebuffer(dev, &fbi, NULL, &fb))) { kv(K("result"), "FAIL vkCreateFramebuffer %s", vkr(r)); return; }
    VkShaderModuleCreateInfo smi = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, sizeof spv_vert, spv_vert };
    double t0 = now_ms();
    if ((r = vkCreateShaderModule(dev, &smi, NULL, &vsm))) { kv(K("result"), "FAIL vkCreateShaderModule %s", vkr(r)); return; }
    smi.codeSize = sizeof spv_frag; smi.pCode = spv_frag;
    if ((r = vkCreateShaderModule(dev, &smi, NULL, &fsm))) { kv(K("result"), "FAIL vkCreateShaderModule %s", vkr(r)); return; }
    double t1 = now_ms();
    VkPipelineLayoutCreateInfo pli = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    vkCreatePipelineLayout(dev, &pli, NULL, &pl);
    VkPipelineShaderStageCreateInfo st[2] = {
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_VERTEX_BIT, vsm, "main", NULL },
        { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fsm, "main", NULL },
    };
    VkPipelineVertexInputStateCreateInfo vis = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    VkPipelineInputAssemblyStateCreateInfo ias = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, NULL, 0,
                                                   VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_FALSE };
    VkViewport vp = { 0, 0, (float)W, (float)H, 0, 1 };
    VkRect2D sc = { { 0, 0 }, { W, H } };
    VkPipelineViewportStateCreateInfo vps = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, NULL, 0, 1, &vp, 1, &sc };
    VkPipelineRasterizationStateCreateInfo rs = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1.f;
    VkPipelineMultisampleStateCreateInfo ms = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState cba = { 0 };
    cba.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cbs = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    cbs.attachmentCount = 1; cbs.pAttachments = &cba;
    VkGraphicsPipelineCreateInfo gpi = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    gpi.stageCount = 2; gpi.pStages = st; gpi.pVertexInputState = &vis; gpi.pInputAssemblyState = &ias;
    gpi.pViewportState = &vps; gpi.pRasterizationState = &rs; gpi.pMultisampleState = &ms;
    gpi.pColorBlendState = &cbs; gpi.layout = pl; gpi.renderPass = rp;
    double t2 = now_ms();
    r = vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &gpi, NULL, &pipe);
    double t3 = now_ms();
    kv(K("shader_modules_ms"), "%.3f", t1 - t0);
    kv(K("pipeline"), "%s", vkr(r));
    kv(K("pipeline_ms"), "%.3f", t3 - t2);
    if (r) { kv(K("result"), "FAIL vkCreateGraphicsPipelines"); return; }
    VkBufferCreateInfo bi = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, NULL, 0, W * H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT };
    vkCreateBuffer(dev, &bi, NULL, &buf);
    vkGetBufferMemoryRequirements(dev, buf, &mr);
    mai.allocationSize = mr.size;
    int mt = mem_type(&mp, mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (mt < 0) { kv(K("result"), "FAIL no host-visible coherent memory for the read-back buffer"); return; }
    mai.memoryTypeIndex = (uint32_t)mt;
    if ((r = vkAllocateMemory(dev, &mai, NULL, &bmem))) { kv(K("result"), "FAIL vkAllocateMemory %s", vkr(r)); return; }
    vkBindBufferMemory(dev, buf, bmem, 0);
    VkCommandPoolCreateInfo cpi = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, 0, qf };
    vkCreateCommandPool(dev, &cpi, NULL, &pool);
    VkCommandBufferAllocateInfo cai = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1 };
    VkCommandBuffer cb;
    vkAllocateCommandBuffers(dev, &cai, &cb);
    VkCommandBufferBeginInfo cbi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    vkBeginCommandBuffer(cb, &cbi);
    VkClearValue cv = { .color = { .float32 = { 0.125f, 0.25f, 0.5f, 1.f } } };
    VkRenderPassBeginInfo rbi = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, NULL, rp, fb, { { 0, 0 }, { W, H } }, 1, &cv };
    vkCmdBeginRenderPass(cb, &rbi, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    vkCmdDraw(cb, 3, 1, 0, 0);
    vkCmdEndRenderPass(cb);
    VkBufferImageCopy bic = { 0, 0, 0, { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }, { 0, 0, 0 }, { W, H, 1 } };
    vkCmdCopyImageToBuffer(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &bic);
    VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT };
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    vkEndCommandBuffer(cb);
    VkQueue q;
    vkGetDeviceQueue(dev, qf, 0, &q);
    VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = 1; si.pCommandBuffers = &cb;
    double t4 = now_ms();
    r = vkQueueSubmit(q, 1, &si, VK_NULL_HANDLE);
    if (!r) r = vkQueueWaitIdle(q);
    kv(K("submit_wait_ms"), "%.3f", now_ms() - t4);
    if (r) { kv(K("result"), "FAIL submit %s", vkr(r)); return; }
    uint8_t *px;
    vkMapMemory(dev, bmem, 0, W * H * 4, 0, (void **)&px);
    uint32_t sum = 2166136261u;  /* FNV-1a of the RGB bytes */
    int inside = 0;
    for (uint32_t i = 0; i < W * H; i++) {
        for (int c = 0; c < 3; c++) sum = (sum ^ px[i * 4 + c]) * 16777619u;
        if (px[i * 4] > 200) inside++;
    }
    const uint8_t *cin = px + (40 * W + 32) * 4, *cout = px + (2 * W + 2) * 4;
    kv(K("pixel_inside_32_40"), "%u,%u,%u,%u", cin[0], cin[1], cin[2], cin[3]);
    kv(K("pixel_outside_2_2"), "%u,%u,%u,%u", cout[0], cout[1], cout[2], cout[3]);
    kv(K("pixels_red"), "%d", inside);
    kv(K("checksum_fnv1a"), "%08x", sum);
    int ok = cin[0] == 255 && cin[1] >= 126 && cin[1] <= 129 && cin[2] == 0 &&
             cout[0] >= 31 && cout[0] <= 33 && cout[1] >= 63 && cout[1] <= 65 && cout[2] >= 127 && cout[2] <= 129;
    if (ppm) {
        FILE *f = fopen(ppm, "wb");
        if (f) {
            fprintf(f, "P6\n%u %u\n255\n", W, H);
            for (uint32_t i = 0; i < W * H; i++) fwrite(px + i * 4, 1, 3, f);
            fclose(f);
            kv(K("picture"), "%s", ppm);
        } else kv(K("picture"), "could not write %s", ppm);
    }
    kv(K("result"), "%s (want: inside 255,128,0 orange; outside 32,64,128 blue)", ok ? "PASS" : "FAIL");
    vkDestroyCommandPool(dev, pool, NULL); vkDestroyBuffer(dev, buf, NULL); vkFreeMemory(dev, bmem, NULL);
    vkDestroyPipeline(dev, pipe, NULL); vkDestroyPipelineLayout(dev, pl, NULL);
    vkDestroyShaderModule(dev, vsm, NULL); vkDestroyShaderModule(dev, fsm, NULL);
    vkDestroyFramebuffer(dev, fb, NULL); vkDestroyRenderPass(dev, rp, NULL); vkDestroyImageView(dev, view, NULL);
    vkDestroyImage(dev, img, NULL); vkFreeMemory(dev, imem, NULL);
#undef K
}

/* ---- the DXVK device: features and extensions from dxvk-needs.txt ("req" lines) */
typedef struct { const vkc_struct *s; void *buf; } chain_t;

static void dxvk_device(const char *P, VkInstance inst, VkPhysicalDevice pd, uint32_t api, const char *needs,
                        char **dev_exts, uint32_t ndev, uint32_t qf, const char *ppm) {
    char k[256], line[1024];
#define K(s) (snprintf(k, sizeof k, "%s.DXVKSET.%s", P, s), k)
    FILE *f = fopen(needs, "r");
    if (!f) { kv(K("create"), "not-run (cannot read %s)", needs); return; }
    IFN(inst, vkGetPhysicalDeviceFeatures2);
    IFN(inst, vkCreateDevice);
    IFN(inst, vkGetDeviceProcAddr);
    chain_t ch[64];
    int nch = 0;
    const char *exts[64];
    uint32_t next = 0;
    char missing[4096] = "", *mp = missing;
    int nreq = 0, nmiss = 0;
    VkPhysicalDeviceFeatures2 f2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    while (fgets(line, sizeof line, f)) {
        char kind[32], key[256];
        if (line[0] == '#' || sscanf(line, "%31s %255s", kind, key) != 2 || strcmp(kind, "req")) continue;
        nreq++;
        if (!strncmp(key, "ext:", 4)) {
            const char *e = key + 4;
            int have = 0;
            for (uint32_t i = 0; i < ndev; i++) if (!strcmp(dev_exts[i], e)) have = 1;
            if (have) { if (next < 64) exts[next++] = strdup(e); }
            else { nmiss++; mp += snprintf(mp, (size_t)(missing + sizeof missing - mp), "%s%s", missing[0] ? "," : "", key); }
            continue;
        }
        if (strncmp(key, "feat:", 5)) continue;   /* api, queue and limit lines are checked by check-needs.awk */
        char grp[200], mem[200];
        const char *dot = strrchr(key + 5, '.');
        if (!dot) continue;
        snprintf(grp, sizeof grp, "%.*s", (int)(dot - key - 5), key + 5);
        snprintf(mem, sizeof mem, "%s", dot + 1);
        const vkc_struct *s = find_struct(grp, 1);
        const vkc_member *m = s ? find_member(s, mem) : NULL;
        if (!m) { nmiss++; mp += snprintf(mp, (size_t)(missing + sizeof missing - mp), "%s%s(unknown to these headers)", missing[0] ? "," : "", key); continue; }
        int idx = -1;
        for (int i = 0; i < nch; i++) if (ch[i].s == s) idx = i;
        if (idx < 0 && nch < 64) {
            idx = nch++;
            ch[idx].s = s;
            ch[idx].buf = s->stype ? calloc(1, s->size) : (void *)&f2.features;
            if (s->stype) ((VkBaseOutStructure *)ch[idx].buf)->sType = s->stype;
        }
        /* supported? ask the driver for this one structure */
        int ok = 0;
        if (s->stype == 0) {
            VkPhysicalDeviceFeatures2 q = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
            vkGetPhysicalDeviceFeatures2(pd, &q);
            ok = *(VkBool32 *)((char *)&q.features + m->off) != 0;
        } else if ((s->minver == 0 || (VK_API_VERSION_MAJOR(api) * 10 + VK_API_VERSION_MINOR(api)) >= s->minver)) {
            int ext_ok = 1;
            if (s->ext) { ext_ok = 0; for (uint32_t i = 0; i < ndev; i++) if (!strcmp(dev_exts[i], s->ext)) ext_ok = 1; }
            if (ext_ok) {
                void *tmp = calloc(1, s->size);
                ((VkBaseOutStructure *)tmp)->sType = s->stype;
                VkPhysicalDeviceFeatures2 q = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, tmp };
                vkGetPhysicalDeviceFeatures2(pd, &q);
                ok = *(VkBool32 *)((char *)tmp + m->off) != 0;
                free(tmp);
            }
        }
        if (ok) *(VkBool32 *)((char *)ch[idx].buf + m->off) = VK_TRUE;
        else { nmiss++; mp += snprintf(mp, (size_t)(missing + sizeof missing - mp), "%s%s", missing[0] ? "," : "", key); }
    }
    fclose(f);
    kv(K("requirements_read"), "%d", nreq);
    kv(K("missing_count"), "%d", nmiss);
    kv(K("missing"), "%s", missing[0] ? missing : "none");
    /* chain: features2 -> each structure with a structure type */
    void **tail = &f2.pNext;
    for (int i = 0; i < nch; i++) {
        if (!ch[i].s->stype) continue;
        *tail = ch[i].buf;
        tail = (void **)&((VkBaseOutStructure *)ch[i].buf)->pNext;
    }
    float prio = 1.f;
    VkDeviceQueueCreateInfo qi = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0, qf, 1, &prio };
    VkDeviceCreateInfo di = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f2 };
    di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi;
    /* VK_KHR_portability_subset must be enabled when the device lists it (Vulkan spec, VUID-VkDeviceCreateInfo-pProperties-04451) */
    for (uint32_t i = 0; i < ndev; i++)
        if (!strcmp(dev_exts[i], "VK_KHR_portability_subset") && next < 64) { exts[next++] = "VK_KHR_portability_subset"; kv(K("portability_subset_enabled"), "yes (the device lists it; DXVK 3.1.1 would not enable it)"); }
    di.enabledExtensionCount = next; di.ppEnabledExtensionNames = exts;
    VkDevice dev = VK_NULL_HANDLE;
    double t0 = now_ms();
    VkResult r = vkCreateDevice(pd, &di, NULL, &dev);
    kv(K("create_ms"), "%.3f", now_ms() - t0);
    kv(K("create"), "%s%s", vkr(r), nmiss ? " (with the missing ones left out)" : " (exactly DXVK 3.1.1's required set)");
    if (r == VK_SUCCESS) {
        triangle(P, inst, pd, dev, qf, ppm);
        LR_SCAN("after_device");
        PFN_vkDestroyDevice dd = (PFN_vkDestroyDevice)vkGetDeviceProcAddr(dev, "vkDestroyDevice");
        if (dd) dd(dev, NULL);
    }
    for (int i = 0; i < nch; i++) if (ch[i].s->stype) free(ch[i].buf);
#undef K
}

/* ---- one physical device */
static void dump_device(int idx, VkInstance inst, VkPhysicalDevice pd, const char *needs, const char *ppm, int make_dev) {
    char P[32], k[512], b[512];
    snprintf(P, sizeof P, "DEV%d", idx);
    IFN(inst, vkGetPhysicalDeviceProperties);
    IFN(inst, vkGetPhysicalDeviceProperties2);
    IFN(inst, vkGetPhysicalDeviceFeatures);
    IFN(inst, vkGetPhysicalDeviceFeatures2);
    IFN(inst, vkEnumerateDeviceExtensionProperties);
    IFN(inst, vkGetPhysicalDeviceMemoryProperties);
    IFN(inst, vkGetPhysicalDeviceQueueFamilyProperties);
    IFN(inst, vkGetPhysicalDeviceFormatProperties);
    IFN(inst, vkGetPhysicalDeviceImageFormatProperties);
    VkPhysicalDeviceProperties pr;
    vkGetPhysicalDeviceProperties(pd, &pr);
    ver_str(pr.apiVersion, b, sizeof b);
    snprintf(k, sizeof k, "%s.apiVersion", P); kv(k, "%s", b);
    snprintf(k, sizeof k, "%s.name", P); kv(k, "%s", pr.deviceName);
    uint32_t api = pr.apiVersion, apin = VK_API_VERSION_MAJOR(api) * 10 + VK_API_VERSION_MINOR(api);
    /* extensions */
    uint32_t n = 0;
    vkEnumerateDeviceExtensionProperties(pd, NULL, &n, NULL);
    VkExtensionProperties *e = calloc(n ? n : 1, sizeof *e);
    vkEnumerateDeviceExtensionProperties(pd, NULL, &n, e);
    char **names = calloc(n ? n : 1, sizeof *names);
    snprintf(k, sizeof k, "%s.EXT_COUNT", P); kv(k, "%u", n);
    for (uint32_t i = 0; i < n; i++) {
        names[i] = e[i].extensionName;
        snprintf(k, sizeof k, "%s.EXT.%s", P, e[i].extensionName); kv(k, "%u", e[i].specVersion);
    }
    /* every structure the headers know */
    for (int s = 0; s < VKC_NSTRUCTS; s++) {
        const vkc_struct *st = &vkc_structs[s];
        snprintf(k, sizeof k, "%s.%s.%s", P, st->features ? "FEAT" : "PROP", st->group);
        int ext_ok = 1;
        if (st->ext) { ext_ok = 0; for (uint32_t i = 0; i < n; i++) if (!strcmp(names[i], st->ext)) ext_ok = 1; }
        if (!ext_ok) continue;   /* the extension is not listed: its structure is not asked */
        if (st->minver && apin < st->minver) { char kk[600]; snprintf(kk, sizeof kk, "%s.(not asked)", k); kv(kk, "device is Vulkan %u.%u", api >> 22, (api >> 12) & 0x3ff); continue; }
        if (st->stype == 0) {
            if (st->features) { VkPhysicalDeviceFeatures fe; vkGetPhysicalDeviceFeatures(pd, &fe); dump_members(k, &fe, st->m, st->n); }
            else dump_members(k, &pr, st->m, st->n);
            continue;
        }
        if (!(st->features ? (void *)vkGetPhysicalDeviceFeatures2 : (void *)vkGetPhysicalDeviceProperties2)) continue;
        void *buf = calloc(1, st->size);
        ((VkBaseOutStructure *)buf)->sType = st->stype;
        if (st->features) {
            VkPhysicalDeviceFeatures2 q = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, buf };
            vkGetPhysicalDeviceFeatures2(pd, &q);
        } else {
            VkPhysicalDeviceProperties2 q = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, buf };
            vkGetPhysicalDeviceProperties2(pd, &q);
        }
        dump_members(k, buf, st->m, st->n);
        free(buf);
    }
    /* memory */
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    int hvcc = 0;
    for (uint32_t i = 0; i < mp.memoryHeapCount; i++) {
        snprintf(k, sizeof k, "%s.MEM.heap%u", P, i);
        kv(k, "size %llu MiB flags 0x%x", (unsigned long long)(mp.memoryHeaps[i].size >> 20), mp.memoryHeaps[i].flags);
    }
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) {
        VkMemoryPropertyFlags fl = mp.memoryTypes[i].propertyFlags;
        snprintf(k, sizeof k, "%s.MEM.type%u", P, i);
        kv(k, "heap %u flags 0x%x%s%s%s%s", mp.memoryTypes[i].heapIndex, fl, fl & 1 ? " DEVICE_LOCAL" : "",
           fl & 2 ? " HOST_VISIBLE" : "", fl & 4 ? " HOST_COHERENT" : "", fl & 8 ? " HOST_CACHED" : "");
        if ((fl & 14) == 14) hvcc = 1;
    }
    snprintf(k, sizeof k, "%s.MEM.host_visible_coherent_cached", P); kv(k, "%s", hvcc ? "yes" : "no");
    /* queues */
    uint32_t nq = 0, gq = UINT32_MAX;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, NULL);
    VkQueueFamilyProperties *qp = calloc(nq ? nq : 1, sizeof *qp);
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, qp);
    for (uint32_t i = 0; i < nq; i++) {
        snprintf(k, sizeof k, "%s.QUEUE%u", P, i);
        kv(k, "flags 0x%x count %u timestampValidBits %u", qp[i].queueFlags, qp[i].queueCount, qp[i].timestampValidBits);
        if ((qp[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && qp[i].queueCount && gq == UINT32_MAX) gq = i;
    }
    snprintf(k, sizeof k, "%s.QUEUE.graphics_family", P);
    if (gq == UINT32_MAX) kv(k, "none"); else kv(k, "%u", gq);
    /* formats */
    for (size_t i = 0; i < sizeof formats / sizeof formats[0]; i++) {
        VkFormatProperties fp;
        vkGetPhysicalDeviceFormatProperties(pd, formats[i].f, &fp);
        feat_letters(fp.optimalTilingFeatures, b, sizeof b);
        snprintf(k, sizeof k, "%s.FMT.%s.optimal", P, formats[i].name); kv(k, "%s", b);
        feat_letters(fp.linearTilingFeatures, b, sizeof b);
        snprintf(k, sizeof k, "%s.FMT.%s.linear", P, formats[i].name); kv(k, "%s", b);
        feat_letters(fp.bufferFeatures, b, sizeof b);
        snprintf(k, sizeof k, "%s.FMT.%s.buffer", P, formats[i].name); kv(k, "%s", b);
    }
    /* image format limits, the four formats and three shapes of PROBE-INPUT A.5 */
    static const struct { VkFormat f; const char *n; int depth; } imf[] = {
        { VK_FORMAT_B8G8R8A8_UNORM, "B8G8R8A8_UNORM", 0 }, { VK_FORMAT_R16G16B16A16_SFLOAT, "R16G16B16A16_SFLOAT", 0 },
        { VK_FORMAT_D32_SFLOAT_S8_UINT, "D32_SFLOAT_S8_UINT", 1 }, { VK_FORMAT_D24_UNORM_S8_UINT, "D24_UNORM_S8_UINT", 1 },
    };
    for (size_t i = 0; i < 4; i++)
        for (int shape = 0; shape < 3; shape++) {
            VkImageFormatProperties ip;
            VkImageUsageFlags us = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                (imf[i].depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
            VkImageType it = shape == 2 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
            VkImageCreateFlags cf = shape == 1 ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
            if (shape == 2) us &= ~(VkImageUsageFlags)(VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
            VkResult r = vkGetPhysicalDeviceImageFormatProperties(pd, imf[i].f, it, VK_IMAGE_TILING_OPTIMAL, us, cf, &ip);
            snprintf(k, sizeof k, "%s.IMG.%s.%s", P, imf[i].n, shape == 0 ? "2D" : shape == 1 ? "CUBE" : "3D");
            if (r) kv(k, "%s", vkr(r));
            else kv(k, "maxExtent %ux%ux%u mips %u layers %u samples 0x%x", ip.maxExtent.width, ip.maxExtent.height,
                    ip.maxExtent.depth, ip.maxMipLevels, ip.maxArrayLayers, ip.sampleCounts);
        }
    if (make_dev && needs) {
        if (gq == UINT32_MAX) { snprintf(k, sizeof k, "%s.DXVKSET.create", P); kv(k, "not-run (no graphics queue)"); }
        else if (!vkGetPhysicalDeviceFeatures2) { snprintf(k, sizeof k, "%s.DXVKSET.create", P); kv(k, "not-run (no vkGetPhysicalDeviceFeatures2)"); }
        else dxvk_device(P, inst, pd, api, needs, names, n, gq, ppm);
    }
    free(qp); free(names); free(e);
}

/* ---- surface through SDL3 */
#ifdef VKCAPS_SDL3
static int g_shim;
static void *surface_job(void *arg) {
    (void)arg;
    char b[256];
    if (!SDL_Init(SDL_INIT_VIDEO)) { kv("SURF.sdl_init", "fail: %s", SDL_GetError()); return NULL; }
    kv("SURF.sdl_video_driver", "%s", SDL_GetCurrentVideoDriver());
    const char *path = g_shim ? NULL : lib_path;
    if (!SDL_Vulkan_LoadLibrary(path)) { kv("SURF.sdl_vulkan_load", "fail (%s): %s", path ? path : "(none: look in the process)", SDL_GetError()); return NULL; }
    kv("SURF.sdl_vulkan_load", "ok (%s)", path ? path : "(none: look in the process)");
    PFN_vkGetInstanceProcAddr sg = (PFN_vkGetInstanceProcAddr)SDL_Vulkan_GetVkGetInstanceProcAddr();
    kv("SURF.same_entry_as_dlopen", "%s", sg == gipa ? "yes" : "no");
    Uint32 ne = 0;
    const char *const *se = SDL_Vulkan_GetInstanceExtensions(&ne);
    b[0] = 0;
    for (Uint32 i = 0; i < ne; i++) { if (i) strncat(b, ",", sizeof b - strlen(b) - 1); strncat(b, se[i], sizeof b - strlen(b) - 1); }
    kv("SURF.instance_extensions", "%s", b);
    SDL_Window *w = SDL_CreateWindow("vkcaps", 320, 240, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
    if (!w) { kv("SURF.window", "fail: %s", SDL_GetError()); return NULL; }
    kv("SURF.window", "ok (hidden)");
    PFN_vkGetInstanceProcAddr keep = gipa;
    gipa = sg ? sg : gipa;
    VkResult r;
    int up;
    VkInstance inst = make_instance(VK_API_VERSION_1_3, g_portability, (const char **)se, ne, &r, &up);
    kv("SURF.instance", "%s", vkr(r));
    if (!inst) { gipa = keep; return NULL; }
    VkSurfaceKHR surf = VK_NULL_HANDLE;
    if (!SDL_Vulkan_CreateSurface(w, inst, NULL, &surf)) { kv("SURF.create", "fail: %s", SDL_GetError()); gipa = keep; return NULL; }
    kv("SURF.create", "ok");
    IFN(inst, vkEnumeratePhysicalDevices);
    IFN(inst, vkGetPhysicalDeviceSurfaceSupportKHR);
    IFN(inst, vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
    IFN(inst, vkGetPhysicalDeviceSurfaceFormatsKHR);
    IFN(inst, vkGetPhysicalDeviceSurfacePresentModesKHR);
    IFN(inst, vkGetPhysicalDeviceQueueFamilyProperties);
    uint32_t nd = 0;
    vkEnumeratePhysicalDevices(inst, &nd, NULL);
    VkPhysicalDevice pds[8];
    if (nd > 8) nd = 8;
    vkEnumeratePhysicalDevices(inst, &nd, pds);
    for (uint32_t d = 0; d < nd; d++) {
        char k[128];
        uint32_t nq = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pds[d], &nq, NULL);
        b[0] = 0;
        for (uint32_t q = 0; q < nq && q < 16; q++) {
            VkBool32 sup = 0;
            vkGetPhysicalDeviceSurfaceSupportKHR(pds[d], q, surf, &sup);
            char t[16]; snprintf(t, sizeof t, "%s%u:%u", q ? "," : "", q, sup); strncat(b, t, sizeof b - strlen(b) - 1);
        }
        snprintf(k, sizeof k, "SURF.DEV%u.present_support_by_family", d); kv(k, "%s", b);
        VkSurfaceCapabilitiesKHR c;
        r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pds[d], surf, &c);
        snprintf(k, sizeof k, "SURF.DEV%u.caps", d);
        if (r) kv(k, "%s", vkr(r));
        else kv(k, "images %u..%u current %ux%u min %ux%u max %ux%u usage 0x%x compositeAlpha 0x%x transforms 0x%x",
                c.minImageCount, c.maxImageCount, c.currentExtent.width, c.currentExtent.height, c.minImageExtent.width,
                c.minImageExtent.height, c.maxImageExtent.width, c.maxImageExtent.height, c.supportedUsageFlags,
                c.supportedCompositeAlpha, c.supportedTransforms);
        uint32_t nf = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(pds[d], surf, &nf, NULL);
        VkSurfaceFormatKHR fm[64];
        if (nf > 64) nf = 64;
        vkGetPhysicalDeviceSurfaceFormatsKHR(pds[d], surf, &nf, fm);
        b[0] = 0;
        for (uint32_t i = 0; i < nf; i++) { char t[32]; snprintf(t, sizeof t, "%s%d/%d", i ? "," : "", fm[i].format, fm[i].colorSpace); strncat(b, t, sizeof b - strlen(b) - 1); }
        snprintf(k, sizeof k, "SURF.DEV%u.formats(format/colorspace)", d); kv(k, "%s", b);
        uint32_t npm = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(pds[d], surf, &npm, NULL);
        VkPresentModeKHR pm[16];
        if (npm > 16) npm = 16;
        vkGetPhysicalDeviceSurfacePresentModesKHR(pds[d], surf, &npm, pm);
        b[0] = 0;
        for (uint32_t i = 0; i < npm; i++) {
            const char *nm = pm[i] == 0 ? "IMMEDIATE" : pm[i] == 1 ? "MAILBOX" : pm[i] == 2 ? "FIFO" : pm[i] == 3 ? "FIFO_RELAXED" : "other";
            char t[40]; snprintf(t, sizeof t, "%s%s", i ? "," : "", nm); strncat(b, t, sizeof b - strlen(b) - 1);
        }
        snprintf(k, sizeof k, "SURF.DEV%u.present_modes", d); kv(k, "%s", b);
    }
    PFN_vkDestroySurfaceKHR ds = (PFN_vkDestroySurfaceKHR)gipa(inst, "vkDestroySurfaceKHR");
    PFN_vkDestroyInstance di = (PFN_vkDestroyInstance)gipa(inst, "vkDestroyInstance");
    if (ds) ds(inst, surf, NULL);
    if (di) di(inst, NULL);
    SDL_DestroyWindow(w);
    gipa = keep;
    return NULL;
}
#endif

#ifdef LR_DYLIB
#define main lr_main
__attribute__((visibility("default"))) int lr_main(int argc, char **argv);
#endif
int main(int argc, char **argv) {
    const char *needs = NULL, *ppm = NULL;
    int make_dev = 1, surface = 0, surface_thread = 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--lib") && i + 1 < argc) lib_path = argv[++i];
        else if (!strcmp(argv[i], "--needs") && i + 1 < argc) needs = argv[++i];
        else if (!strcmp(argv[i], "--ppm") && i + 1 < argc) ppm = argv[++i];
        else if (!strcmp(argv[i], "--no-device")) make_dev = 0;
        else if (!strcmp(argv[i], "--no-portability")) g_portability = 0;
        else if (!strcmp(argv[i], "--surface")) surface = 1;
        else if (!strcmp(argv[i], "--surface-thread")) surface = surface_thread = 1;
        else if (!strcmp(argv[i], "--shim")) {
#ifdef VKCAPS_SDL3
            g_shim = 1;
#endif
        }
        else { fprintf(stderr, "vkcaps: unknown argument %s (see the comment at the top of vkcaps.c)\n", argv[i]); return 2; }
    }
    kv("VKCAPS_VERSION", "%d", VKCAPS_VERSION);
#if defined(__x86_64__)
    kv("HOST.arch", "x86_64");
#elif defined(__aarch64__) || defined(__arm64__)
    kv("HOST.arch", "arm64");
#else
    kv("HOST.arch", "other");
#endif
#if defined(__APPLE__)
    {
        int t = 0; size_t sz = sizeof t;
        if (sysctlbyname("sysctl.proc_translated", &t, &sz, NULL, 0) != 0) t = 0;
        kv("HOST.os", "macos");
        kv("HOST.rosetta", "%s", t == 1 ? "yes (this process is translated)" : "no");
    }
#elif defined(__linux__)
    kv("HOST.os", "linux");
#endif
    kv("HEADERS.VK_HEADER_VERSION", "%d", VK_HEADER_VERSION);
    kv("HEADERS.structures", "%d", VKC_NSTRUCTS);
    LR_SCAN("entry");
    if (!load_library()) { kv("RESULT", "no usable Vulkan library"); return 0; }

    PFN_vkEnumerateInstanceVersion eiv = (PFN_vkEnumerateInstanceVersion)gipa(NULL, "vkEnumerateInstanceVersion");
    uint32_t iver = VK_API_VERSION_1_0;
    if (eiv) eiv(&iver);
    char b[64];
    ver_str(iver, b, sizeof b);
    kv("INST.version", "%s", b);
    PFN_vkEnumerateInstanceExtensionProperties eie =
        (PFN_vkEnumerateInstanceExtensionProperties)gipa(NULL, "vkEnumerateInstanceExtensionProperties");
    if (eie) {
        uint32_t n = 0;
        eie(NULL, &n, NULL);
        VkExtensionProperties *e = calloc(n ? n : 1, sizeof *e);
        eie(NULL, &n, e);
        for (uint32_t i = 0; i < n; i++) { char k[300]; snprintf(k, sizeof k, "INST.EXT.%s", e[i].extensionName); kv(k, "%u", e[i].specVersion); }
        free(e);
    }
    uint32_t api = iver >= VK_API_VERSION_1_3 ? VK_API_VERSION_1_3 : iver;   /* DXVK 3.1.1 asks for 1.3 */
    VkResult r;
    int up;
    /* as DXVK 3.1.1 makes it: no portability enumeration */
    VkInstance inst0 = make_instance(api, 0, NULL, 0, &r, &up);
    kv("INST.create_as_dxvk", "%s", vkr(r));
    uint32_t nd0 = 0;
    if (inst0) {
        IFN(inst0, vkEnumeratePhysicalDevices);
        r = vkEnumeratePhysicalDevices(inst0, &nd0, NULL);
        kv("INST.devices_as_dxvk", "%u (%s)", nd0, vkr(r));
        IFN(inst0, vkDestroyInstance);
        vkDestroyInstance(inst0, NULL);
    }
    VkInstance inst = make_instance(api, g_portability, NULL, 0, &r, &up);
    kv("INST.create", "%s (portability enumeration %s)", vkr(r), up ? "on" : "off");
    if (!inst) { kv("RESULT", "no instance"); return 0; }
    IFN(inst, vkEnumeratePhysicalDevices);
    uint32_t nd = 0;
    vkEnumeratePhysicalDevices(inst, &nd, NULL);
    VkPhysicalDevice *pds = calloc(nd ? nd : 1, sizeof *pds);
    vkEnumeratePhysicalDevices(inst, &nd, pds);
    kv("INST.devices", "%u", nd);
    for (uint32_t i = 0; i < nd; i++) dump_device((int)i, inst, pds[i], needs, i == 0 ? ppm : NULL, make_dev);
    IFN(inst, vkDestroyInstance);
    vkDestroyInstance(inst, NULL);
    free(pds);
#ifdef VKCAPS_SDL3
    if (surface) {
        kv("SURF.thread", "%s", surface_thread ? "second thread" : "main thread");
        if (surface_thread) {
            pthread_t t;
            if (pthread_create(&t, NULL, surface_job, NULL) == 0) pthread_join(t, NULL);
            else kv("SURF.thread_create", "fail");
        } else surface_job(NULL);
        SDL_Quit();
    }
#else
    if (surface) kv("SURF.create", "not-built (vkcaps was built without -DVKCAPS_SDL3)");
#endif
    LR_SCAN("end");
    kv("RESULT", "done");
    return 0;
}
