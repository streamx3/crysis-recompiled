// d3d9probe.cpp: a host program that drives DXVK's native Direct3D 9 (libdxvk_d3d9) on an SDL3 window the way
// the game's renderer does, in numbered steps. Each step prints one line
//     STEP <nn> <name> PASS|FAIL|INFO|SKIP <detail>
// and the program goes on to the next step whatever happened. A step that draws reads the picture back
// (GetRenderTargetData), prints pixel values and an FNV-1a checksum, and writes a PPM picture <nn>-<name>.ppm.
// The adapter questions are printed in the same form as the client bridge's inventory ("CHECKFORMAT adapterfmt
// ... -> ok|no"), so the answers can be compared line by line between machines.
//
// Part of the Mac graphics probe (scripts/mac/gfx, see README.md there). No game code, no game data: every shader
// is written by hand below, token by token, and every texture is made here. Tested on Linux x86-64 with DXVK
// 3.1.1 on Mesa; everything about macOS in it is UNTESTED.
//
//   d3d9probe [--out DIR] [--frames N] [--hidden] [--hold SECONDS] [--vk-lib PATH] [--size WxH]
//
//   --out DIR      where the pictures go (default: the current folder)
//   --frames N     frames presented in the present step (default 120)
//   --hidden       make the window hidden (SDL_WINDOW_HIDDEN); the step "window" says whether DXVK can present
//   --hold S       keep the window up S seconds after the last frame (events pumped), for a screen picture
//   --vk-lib PATH  (macOS) the Vulkan library or driver to use. The program dlopens it, negotiates the driver
//                  interface if the library offers vk_icdNegotiateLoaderICDInterfaceVersion, and exports
//                  vkGetInstanceProcAddr itself, forwarding to it: SDL3 on Cocoa looks that name up in the process
//                  first when no library path is set, and so does DXVK with the probe's macOS patch
//                  (dxvk-patches/0006). On Linux the option only records what the library exports.
//   --size WxH     the first back buffer (default 320x240; the Reset step goes to 480x272)
//   --step-timeout S  a step that has not returned after S seconds (default 60) is reported as FAIL HUNG and the
//                  program exits with status 3 (a watchdog thread; a Present that never returns cannot hang the run)
//
// Built with -DLR_DYLIB it is a library with lr_main() instead of main(), run by lrhost.c in the game's process
// shape (the low 2 GB owned by the stub); it then also prints lrhost's LR.* lines at entry, after the HAL device,
// after the frames of the present step and at the end.
//
// Exit status: 0 when every step that has a right answer passed, 1 otherwise, 2 when nothing could start,
// 3 when a step hung (see --step-timeout).
// Everything runs on the main thread (macOS requires window work there).
#include <windows.h>
#include <d3d9.h>
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <atomic>
#include <thread>
#include <unistd.h>
#include <chrono>
#include <string>
#include <vector>

#define PROBE_VERSION 2

#ifdef LR_DYLIB
// set by lrhost.c before it calls lr_main: prints what is mapped in the low range (see lrhost.c)
extern "C" {
__attribute__((visibility("default"))) void (*lr_scan_hook)(const char *where);
__attribute__((visibility("default"))) int lr_main(int argc, char **argv);
}
#define LR_SCAN(w) do { if (lr_scan_hook) lr_scan_hook(w); } while (0)
#else
#define LR_SCAN(w) do { } while (0)
#endif
#ifndef HIWORD
#define HIWORD(l) ((unsigned)(((uint32_t)(l) >> 16) & 0xFFFF))
#define LOWORD(l) ((unsigned)((uint32_t)(l) & 0xFFFF))
#endif

// ------------------------------------------------------------------ the optional Vulkan entry shim (macOS)
typedef void (*vk_void_fn)(void);
typedef vk_void_fn (*vk_gipa_fn)(void *instance, const char *name);
static vk_gipa_fn g_icd_gipa;
#if defined(__APPLE__)
extern "C" __attribute__((visibility("default"))) vk_void_fn vkGetInstanceProcAddr(void *instance, const char *name) {
    return g_icd_gipa ? g_icd_gipa(instance, name) : nullptr;
}
#endif

// ------------------------------------------------------------------ output
static int g_pass, g_fail, g_info, g_skip;
static std::string g_out = ".";
static int g_step;
static const char *g_step_name = "start";
// the watchdog: a step that does not return within --step-timeout seconds (a Present that never comes back,
// a driver that hangs) is reported as FAIL HUNG and the program ends with status 3, so a run never hangs forever
static std::atomic<double> g_deadline{0};
static int g_step_timeout = 60;

static void line(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void line(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    putchar('\n');
}

static void verdict(const char *name, const char *v, const char *fmt = "", ...) __attribute__((format(printf, 3, 4)));
static void verdict(const char *name, const char *v, const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    printf("STEP %02d %s %s %s\n", g_step, name, v, buf);
    if (!strcmp(v, "PASS")) g_pass++;
    else if (!strcmp(v, "FAIL")) g_fail++;
    else if (!strcmp(v, "INFO")) g_info++;
    else g_skip++;
    fflush(stdout);
}

static double now_ms() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static void arm(int step, const char *name) {
    g_step = step;
    g_step_name = name;
    g_deadline = now_ms() + g_step_timeout * 1000.0;
}
static void watchdog() {
    for (;;) {
        usleep(200 * 1000);
        double d = g_deadline;
        if (d > 0 && now_ms() > d) {
            printf("STEP %02d %s FAIL HUNG: no return within %d s (the watchdog ended the program)\n", g_step, g_step_name, g_step_timeout);
            printf("RESULT FAIL pass %d fail %d info %d skip %d (hung in step %02d)\n", g_pass, g_fail + 1, g_info, g_skip, g_step);
            fflush(stdout);
            _exit(3);
        }
    }
}

// ------------------------------------------------------------------ format names (as the bridge's inventory prints them)
static const struct { D3DFORMAT f; const char *n; } g_fmt_names[] = {
#define N(x) { D3DFMT_##x, #x },
    N(A16B16G16R16) N(A1R5G5B5) N(A2B10G10R10) N(A2R10G10B10) N(A4R4G4B4) N(A8) N(A8B8G8R8) N(A8L8) N(A8R8G8B8)
    N(DXT1) N(DXT3) N(DXT5) N(G16R16) N(L16) N(L8) N(Q8W8V8U8) N(R5G6B5) N(R8G8B8) N(UYVY) N(V16U16) N(V8U8)
    N(X1R5G5B5) N(X8B8G8R8) N(X8R8G8B8) N(YUY2) N(G16R16F) N(R16F) N(A32B32G32R32F) N(D15S1) N(D16) N(D24S8)
    N(D24X4S4) N(D24X8) N(D32) N(A16B16G16R16F) N(R32F) N(G32R32F) N(G8R8_G8B8) N(R8G8_B8G8)
#undef N
};
#define FOURCC(a, b, c, d) ((D3DFORMAT)MAKEFOURCC(a, b, c, d))
static const D3DFORMAT FMT_NULL = FOURCC('N', 'U', 'L', 'L'), FMT_ATI2 = FOURCC('A', 'T', 'I', '2'),
                       FMT_DF16 = FOURCC('D', 'F', '1', '6'), FMT_DF24 = FOURCC('D', 'F', '2', '4'),
                       FMT_INTZ = FOURCC('I', 'N', 'T', 'Z'), FMT_ATOC = FOURCC('A', 'T', 'O', 'C'),
                       FMT_NVDB = FOURCC('N', 'V', 'D', 'B');

static std::string fname(D3DFORMAT f) {
    if (f == D3DFMT_G8R8_G8B8) return "GRGB";
    if (f == D3DFMT_R8G8_B8G8) return "RGBG";
    for (auto &e : g_fmt_names) if (e.f == f) return e.n;
    if (f == FMT_NULL) return "NULL";
    if (f == FMT_ATI2) return "ATI2";
    if (f == FMT_DF16) return "DF16";
    if (f == FMT_DF24) return "DF24";
    if (f == FMT_INTZ) return "INTZ";
    if (f == FMT_ATOC) return "ATOC";
    if (f == FMT_NVDB) return "NVDB";
    return "fmt" + std::to_string((unsigned)f);
}
static const char *rtname(D3DRESOURCETYPE t) {
    switch (t) {
    case D3DRTYPE_SURFACE: return "SURFACE";
    case D3DRTYPE_TEXTURE: return "TEXTURE";
    case D3DRTYPE_CUBETEXTURE: return "CUBETEXTURE";
    case D3DRTYPE_VOLUMETEXTURE: return "VOLUMETEXTURE";
    default: return "OTHER";
    }
}

// ------------------------------------------------------------------ globals of the device steps
static IDirect3D9 *d3d;
static IDirect3DDevice9 *dev;
static SDL_Window *win;
static int W = 320, H = 240;
static std::vector<uint32_t> img;   // last read-back, X8R8G8B8 words
static int imgW, imgH;
static const uint32_t CLEAR = 0x204080;

#define CK(call) do { HRESULT hr_ = (call); if (FAILED(hr_)) { \
    line("    call failed: %s -> 0x%08x", #call, (unsigned)hr_); return false; } } while (0)

static void pump() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {}
}

// read an X8R8G8B8/A8R8G8B8 render target back into img
static bool readback(IDirect3DSurface9 *rt) {
    D3DSURFACE_DESC d;
    CK(rt->GetDesc(&d));
    IDirect3DSurface9 *sys = nullptr;
    CK(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr));
    HRESULT hr = dev->GetRenderTargetData(rt, sys);
    if (FAILED(hr)) { line("    GetRenderTargetData -> 0x%08x", (unsigned)hr); sys->Release(); return false; }
    D3DLOCKED_RECT lr;
    hr = sys->LockRect(&lr, nullptr, D3DLOCK_READONLY);
    if (FAILED(hr)) { line("    LockRect -> 0x%08x", (unsigned)hr); sys->Release(); return false; }
    imgW = (int)d.Width; imgH = (int)d.Height;
    img.resize((size_t)imgW * imgH);
    for (int y = 0; y < imgH; y++) memcpy(&img[(size_t)y * imgW], (const uint8_t *)lr.pBits + (size_t)y * lr.Pitch, (size_t)imgW * 4);
    sys->UnlockRect();
    sys->Release();
    return true;
}
static bool readback_bb() {
    IDirect3DSurface9 *bb = nullptr;
    CK(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb));
    bool ok = readback(bb);
    bb->Release();
    return ok;
}
static uint32_t px(int x, int y) { return img[(size_t)y * imgW + x] & 0xFFFFFF; }
static uint32_t checksum() {
    uint32_t h = 2166136261u;
    for (uint32_t v : img) for (int s = 16; s >= 0; s -= 8) h = (h ^ ((v >> s) & 255)) * 16777619u;
    return h;
}
static void picture(const char *name) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%02d-%s.ppm", g_out.c_str(), g_step, name);
    FILE *f = fopen(path, "wb");
    if (!f) { line("    picture: cannot write %s", path); return; }
    fprintf(f, "P6\n%d %d\n255\n", imgW, imgH);
    for (uint32_t v : img) { uint8_t c[3] = { (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v }; fwrite(c, 1, 3, f); }
    fclose(f);
    line("    picture %02d-%s.ppm %dx%d checksum %08x", g_step, name, imgW, imgH, checksum());
}
static bool near(uint32_t a, uint32_t b, int tol) {
    for (int s = 0; s < 24; s += 8) {
        int d = (int)((a >> s) & 255) - (int)((b >> s) & 255);
        if (d < -tol || d > tol) return false;
    }
    return true;
}
struct Probe { int x, y; uint32_t want; const char *what; int tol; };
static bool probes(const Probe *p, int n) {
    bool ok = true;
    for (int i = 0; i < n; i++) {
        uint32_t got = px(p[i].x, p[i].y);
        bool good = near(got, p[i].want, p[i].tol ? p[i].tol : 2);
        line("    (%3d,%3d) %-14s read 0x%06x want 0x%06x %s", p[i].x, p[i].y, p[i].what, got, p[i].want, good ? "ok" : "WRONG");
        ok = ok && good;
    }
    return ok;
}

struct VC { float x, y, z, rhw; DWORD c; };
struct VT { float x, y, z, rhw, u, v; };
struct VP { float x, y, z, w; };
struct VPT { float x, y, z, w, u, v, s, t; };
struct VPC { float x, y, z, w; DWORD c; };

static void base_states() {
    dev->SetRenderState(D3DRS_ZENABLE, FALSE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    dev->SetTexture(0, nullptr);
    dev->SetVertexShader(nullptr);
    dev->SetPixelShader(nullptr);
    dev->SetStreamSourceFreq(0, 1);
    dev->SetStreamSourceFreq(1, 1);
}

// waits until the GPU has done everything so far (an EVENT query, polled as the game does); returns ms
static double gpu_wait() {
    double t0 = now_ms();
    IDirect3DQuery9 *q = nullptr;
    if (FAILED(dev->CreateQuery(D3DQUERYTYPE_EVENT, &q))) return -1;
    q->Issue(D3DISSUE_END);
    BOOL done = FALSE;
    long spins = 0;
    while (q->GetData(&done, sizeof done, D3DGETDATA_FLUSH) == S_FALSE && spins < 100000000L) spins++;
    q->Release();
    return now_ms() - t0;
}

// ------------------------------------------------------------------ hand-assembled shaders
// Direct3D 9 shader tokens (d3d9types.h, "Shader Instruction Opcodes" and "Parameter Token"):
//   version token: 0xFFFE0000 | major << 8 | minor (vertex), 0xFFFF0000 | ... (pixel)
//   instruction token: opcode in bits 0-15, number of following tokens in bits 24-27 (shader model 2 and up)
//     opcodes: MOV 1, ADD 2, MUL 5, DCL 31 (0x1F), TEXLD 66 (0x42), DEF 81 (0x51), END 0xFFFF
//   register token: bit 31 set; register number bits 0-10; register type: bits 0-2 of the type in bits 28-30
//     and bits 3-4 in bits 11-12; destination: write mask in bits 16-19; source: swizzle in bits 16-23
//     (xyzw = 0xE4). Types: r 0, v 1, c 2, t 3 (pixel), oPos 4 (rastout), o/oT 6, oC 8, s 10.
//     So r0 = 0x80000000, v = 0x9.., c = 0xA.., t = 0xB.., oPos = 0xC.., o/oT = 0xE.., oC = 0x80000800, s = 0xA0000800.
//   DCL: the token after the instruction is the usage token: bit 31 set, usage in bits 0-4 (POSITION 0, TEXCOORD 5,
//     COLOR 10), usage index in bits 16-19; for a sampler the texture type in bits 27-30 (2D = 2: 0x90000000).
static const DWORD vs20_pos_tex[] = {
    0xFFFE0200,                          // vs_2_0
    0x0200001F, 0x80000000, 0x900F0000,  // dcl_position v0
    0x0200001F, 0x80000005, 0x900F0001,  // dcl_texcoord0 v1
    0x02000001, 0xC00F0000, 0x90E40000,  // mov oPos, v0
    0x02000001, 0xE00F0000, 0x90E40001,  // mov oT0, v1
    0x0000FFFF,                          // end
};
static const DWORD ps20_tex[] = {
    0xFFFF0200,                                      // ps_2_0
    0x0200001F, 0x80000000, 0xB00F0000,              // dcl t0 (xyzw: for a depth texture, z is the compare value)
    0x0200001F, 0x90000000, 0xA00F0800,              // dcl_2d s0
    0x03000042, 0x800F0000, 0xB0E40000, 0xA0E40800,  // texld r0, t0, s0
    0x02000001, 0x800F0800, 0x80E40000,              // mov oC0, r0
    0x0000FFFF,                                      // end
};
static const DWORD vs30_pos_col[] = {
    0xFFFE0300,                          // vs_3_0
    0x0200001F, 0x80000000, 0x900F0000,  // dcl_position v0
    0x0200001F, 0x8000000A, 0x900F0001,  // dcl_color0 v1
    0x0200001F, 0x80000000, 0xE00F0000,  // dcl_position o0
    0x0200001F, 0x8000000A, 0xE00F0001,  // dcl_color0 o1
    0x02000001, 0xE00F0000, 0x90E40000,  // mov o0, v0
    0x02000001, 0xE00F0001, 0x90E40001,  // mov o1, v1
    0x0000FFFF,                          // end
};
static const DWORD ps30_col_mul_c0[] = {
    0xFFFF0300,                                      // ps_3_0
    0x0200001F, 0x8000000A, 0x900F0000,              // dcl_color0 v0
    0x03000005, 0x800F0800, 0x90E40000, 0xA0E40000,  // mul oC0, v0, c0
    0x0000FFFF,                                      // end
};
// instancing: stream 0 = quad corner (position), stream 1 = per instance offset (texcoord0) and colour (color0)
static const DWORD vs30_instanced[] = {
    0xFFFE0300,                                      // vs_3_0
    0x0200001F, 0x80000000, 0x900F0000,              // dcl_position v0
    0x0200001F, 0x80000005, 0x900F0001,              // dcl_texcoord0 v1
    0x0200001F, 0x8000000A, 0x900F0002,              // dcl_color0 v2
    0x0200001F, 0x80000000, 0xE00F0000,              // dcl_position o0
    0x0200001F, 0x8000000A, 0xE00F0001,              // dcl_color0 o1
    0x03000002, 0xE00F0000, 0x90E40000, 0x90E40001,  // add o0, v0, v1
    0x02000001, 0xE00F0001, 0x90E40002,              // mov o1, v2
    0x0000FFFF,                                      // end
};
static const DWORD vs30_pos[] = {
    0xFFFE0300,                          // vs_3_0
    0x0200001F, 0x80000000, 0x900F0000,  // dcl_position v0
    0x0200001F, 0x80000000, 0xE00F0000,  // dcl_position o0
    0x02000001, 0xE00F0000, 0x90E40000,  // mov o0, v0
    0x0000FFFF,                          // end
};
static const DWORD ps30_hdr_const[] = {
    0xFFFF0300,                                                              // ps_3_0
    0x05000051, 0xA00F0000, 0x40200000, 0xBF800000, 0x3E800000, 0x3F800000,  // def c0, 2.5, -1.0, 0.25, 1.0
    0x02000001, 0x800F0800, 0xA0E40000,                                      // mov oC0, c0
    0x0000FFFF,                                                              // end
};

// ------------------------------------------------------------------ steps without a device
static void step_adapter() {
    g_step = 2;
    UINT n = d3d->GetAdapterCount();
    D3DADAPTER_IDENTIFIER9 id;
    memset(&id, 0, sizeof id);
    HRESULT hr = d3d->GetAdapterIdentifier(0, 0, &id);
    line("INFO adapter_count=%u", n);
    line("INFO adapter0.description=%s", id.Description);
    line("INFO adapter0.driver=%s", id.Driver);
    line("INFO adapter0.vendor=0x%04x device=0x%04x subsys=0x%08x revision=%u", (unsigned)id.VendorId, (unsigned)id.DeviceId,
         (unsigned)id.SubSysId, (unsigned)id.Revision);
    line("INFO adapter0.driver_version=%u.%u.%u.%u", (unsigned)HIWORD(id.DriverVersion.HighPart), (unsigned)LOWORD(id.DriverVersion.HighPart),
         (unsigned)HIWORD(id.DriverVersion.LowPart), (unsigned)LOWORD(id.DriverVersion.LowPart));
    HMONITOR mon = d3d->GetAdapterMonitor(0);
    line("INFO adapter0.monitor=%s", mon ? "non-null" : "null");
    verdict("adapter", n >= 1 && SUCCEEDED(hr) ? "PASS" : "FAIL", "adapters %u, GetAdapterIdentifier hr=0x%08x", n, (unsigned)hr);
}

static void dump_caps(const char *pfx, const D3DCAPS9 &c) {
#define U(f) line("CAPS %s.%s=0x%08x", pfx, #f, (unsigned)c.f);
#define D(f) line("CAPS %s.%s=%u", pfx, #f, (unsigned)c.f);
#define F(f) line("CAPS %s.%s=%.6g", pfx, #f, (double)c.f);
    D(DeviceType) U(Caps) U(Caps2) U(Caps3) U(PresentationIntervals) U(CursorCaps) U(DevCaps) U(PrimitiveMiscCaps)
    U(RasterCaps) U(ZCmpCaps) U(SrcBlendCaps) U(DestBlendCaps) U(AlphaCmpCaps) U(ShadeCaps) U(TextureCaps)
    U(TextureFilterCaps) U(CubeTextureFilterCaps) U(VolumeTextureFilterCaps) U(TextureAddressCaps)
    U(VolumeTextureAddressCaps) U(LineCaps) D(MaxTextureWidth) D(MaxTextureHeight) D(MaxVolumeExtent)
    D(MaxTextureRepeat) D(MaxTextureAspectRatio) D(MaxAnisotropy) F(MaxVertexW) F(GuardBandLeft) F(GuardBandTop)
    F(GuardBandRight) F(GuardBandBottom) F(ExtentsAdjust) U(StencilCaps) U(FVFCaps) U(TextureOpCaps)
    D(MaxTextureBlendStages) D(MaxSimultaneousTextures) U(VertexProcessingCaps) D(MaxActiveLights) D(MaxUserClipPlanes)
    D(MaxVertexBlendMatrices) D(MaxVertexBlendMatrixIndex) F(MaxPointSize) D(MaxPrimitiveCount) D(MaxVertexIndex)
    D(MaxStreams) D(MaxStreamStride) U(VertexShaderVersion) D(MaxVertexShaderConst) U(PixelShaderVersion)
    F(PixelShader1xMaxValue) U(DevCaps2) F(MaxNpatchTessellationLevel) D(MasterAdapterOrdinal) D(AdapterOrdinalInGroup)
    D(NumberOfAdaptersInGroup) U(DeclTypes) D(NumSimultaneousRTs) U(StretchRectFilterCaps) U(VS20Caps.Caps)
    D(VS20Caps.DynamicFlowControlDepth) D(VS20Caps.NumTemps) D(VS20Caps.StaticFlowControlDepth) U(PS20Caps.Caps)
    D(PS20Caps.DynamicFlowControlDepth) D(PS20Caps.NumTemps) D(PS20Caps.StaticFlowControlDepth)
    D(PS20Caps.NumInstructionSlots) U(VertexTextureFilterCaps) D(MaxVShaderInstructionsExecuted)
    D(MaxPShaderInstructionsExecuted) D(MaxVertexShader30InstructionSlots) D(MaxPixelShader30InstructionSlots)
#undef U
#undef D
#undef F
}

static void step_caps() {
    g_step = 3;
    D3DCAPS9 c;
    memset(&c, 0, sizeof c);
    HRESULT hr = d3d->GetDeviceCaps(0, D3DDEVTYPE_HAL, &c);
    if (SUCCEEDED(hr)) dump_caps("HAL", c);
    bool ok = SUCCEEDED(hr) && D3DSHADER_VERSION_MAJOR(c.VertexShaderVersion) >= 3 && D3DSHADER_VERSION_MAJOR(c.PixelShaderVersion) >= 3;
    verdict("caps_hal", ok ? "PASS" : "FAIL", "hr=0x%08x vs %u.%u ps %u.%u (the game needs 3.0)", (unsigned)hr,
            (unsigned)D3DSHADER_VERSION_MAJOR(c.VertexShaderVersion), (unsigned)D3DSHADER_VERSION_MINOR(c.VertexShaderVersion),
            (unsigned)D3DSHADER_VERSION_MAJOR(c.PixelShaderVersion), (unsigned)D3DSHADER_VERSION_MINOR(c.PixelShaderVersion));
    g_step = 4;
    memset(&c, 0, sizeof c);
    hr = d3d->GetDeviceCaps(0, D3DDEVTYPE_REF, &c);
    verdict("caps_ref", "INFO", "GetDeviceCaps(REF) hr=0x%08x (the game asks it; no right answer)", (unsigned)hr);
}

static void step_modes() {
    g_step = 5;
    D3DDISPLAYMODE dm;
    HRESULT hr = d3d->GetAdapterDisplayMode(0, &dm);
    if (SUCCEEDED(hr)) line("INFO display_mode=%ux%u %u Hz %s", dm.Width, dm.Height, dm.RefreshRate, fname(dm.Format).c_str());
    const D3DFORMAT fs[] = { D3DFMT_X8R8G8B8, D3DFMT_A8R8G8B8, D3DFMT_R5G6B5, D3DFMT_A2R10G10B10, D3DFMT_X1R5G5B5 };
    UINT nx = 0;
    for (D3DFORMAT f : fs) {
        UINT n = d3d->GetAdapterModeCount(0, f);
        if (f == D3DFMT_X8R8G8B8) nx = n;
        line("INFO mode_count.%s=%u", fname(f).c_str(), n);
    }
    for (UINT i = 0; i < nx; i++) {
        D3DDISPLAYMODE m;
        HRESULT h = d3d->EnumAdapterModes(0, D3DFMT_X8R8G8B8, i, &m);
        line("INFO mode.X8R8G8B8.%u=%ux%u %u Hz hr=0x%08x", i, m.Width, m.Height, m.RefreshRate, (unsigned)h);
    }
    verdict("display_modes", SUCCEEDED(hr) && nx > 0 ? "PASS" : "FAIL", "GetAdapterDisplayMode hr=0x%08x, %u X8R8G8B8 modes", (unsigned)hr, nx);
}

// the adapter questions of the game (the client bridge's inventory of a level run, frames 3000-3300)
static void step_questions() {
    const D3DFORMAT A = D3DFMT_X8R8G8B8, A10 = D3DFMT_A2R10G10B10;
    std::vector<std::string> out;
    char b[256];
    auto cf = [&](D3DFORMAT ad, DWORD usage, D3DRESOURCETYPE rt, D3DFORMAT f) {
        HRESULT hr = d3d->CheckDeviceFormat(0, D3DDEVTYPE_HAL, ad, usage, rt, f);
        snprintf(b, sizeof b, "CHECKFORMAT adapterfmt %s usage %x rtype %s fmt %s -> %s", fname(ad).c_str(), (unsigned)usage,
                 rtname(rt), fname(f).c_str(), hr == D3D_OK ? "ok" : "no");
        out.push_back(b);
        return hr;
    };
    const D3DFORMAT depth_s[] = { D3DFMT_D15S1, D3DFMT_D16, D3DFMT_D24S8, D3DFMT_D24X4S4, D3DFMT_D24X8, D3DFMT_D32 };
    for (D3DFORMAT ad : { A, A10 }) for (D3DFORMAT f : depth_s) cf(ad, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_SURFACE, f);
    const D3DFORMAT q80000[] = { D3DFMT_A1R5G5B5, D3DFMT_A2R10G10B10, D3DFMT_A8R8G8B8, D3DFMT_R5G6B5, D3DFMT_X1R5G5B5, D3DFMT_X8R8G8B8 };
    for (D3DFORMAT f : q80000) cf(A10, 0x80000, D3DRTYPE_TEXTURE, f);
    for (D3DFORMAT f : q80000) if (f != D3DFMT_A2R10G10B10) cf(A, 0x80000, D3DRTYPE_TEXTURE, f);
    const D3DFORMAT cube[] = { D3DFMT_A16B16G16R16, D3DFMT_A1R5G5B5, D3DFMT_A2B10G10R10, D3DFMT_A2R10G10B10, D3DFMT_A4R4G4B4,
        D3DFMT_A8, D3DFMT_A8B8G8R8, D3DFMT_A8L8, D3DFMT_A8R8G8B8, D3DFMT_DXT1, D3DFMT_G16R16, D3DFMT_G8R8_G8B8, D3DFMT_L16,
        D3DFMT_L8, D3DFMT_Q8W8V8U8, D3DFMT_R5G6B5, D3DFMT_R8G8B8, D3DFMT_R8G8_B8G8, D3DFMT_UYVY, D3DFMT_V16U16, D3DFMT_V8U8,
        D3DFMT_X1R5G5B5, D3DFMT_X8B8G8R8, D3DFMT_X8R8G8B8, D3DFMT_YUY2, (D3DFORMAT)110, (D3DFORMAT)117, (D3DFORMAT)27,
        (D3DFORMAT)29, (D3DFORMAT)30, (D3DFORMAT)40, (D3DFORMAT)41, (D3DFORMAT)52, (D3DFORMAT)61, (D3DFORMAT)62, (D3DFORMAT)67 };
    for (D3DFORMAT f : cube) cf(A, 0, D3DRTYPE_CUBETEXTURE, f);
    cf(A, 0, D3DRTYPE_SURFACE, FMT_ATOC);
    cf(A, 0, D3DRTYPE_SURFACE, FMT_NVDB);
    const D3DFORMAT vol[] = { D3DFMT_A1R5G5B5, D3DFMT_A4R4G4B4, D3DFMT_A8, D3DFMT_A8R8G8B8, D3DFMT_R5G6B5, D3DFMT_R8G8B8,
        D3DFMT_X1R5G5B5, D3DFMT_X8R8G8B8, (D3DFORMAT)27, (D3DFORMAT)40, (D3DFORMAT)41 };
    for (D3DFORMAT f : vol) cf(A, 0, D3DRTYPE_VOLUMETEXTURE, f);
    for (D3DFORMAT f : { D3DFMT_G16R16F, FMT_NULL, D3DFMT_R16F }) cf(A, D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, f);
    cf(A, 0x100000, D3DRTYPE_TEXTURE, D3DFMT_A32B32G32R32F);
    for (D3DFORMAT f : { D3DFMT_D16, D3DFMT_D24S8, FMT_DF16, FMT_DF24 }) cf(A, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, f);
    for (D3DFORMAT f : { D3DFMT_A16B16G16R16F, D3DFMT_G16R16, D3DFMT_G16R16F }) cf(A, 0x20001, D3DRTYPE_TEXTURE, f);
    const D3DFORMAT q400[] = { D3DFMT_A16B16G16R16, D3DFMT_A16B16G16R16F, D3DFMT_A32B32G32R32F, D3DFMT_A4R4G4B4, D3DFMT_A8,
        D3DFMT_A8L8, D3DFMT_A8R8G8B8, FMT_ATI2, D3DFMT_D16, D3DFMT_D24S8, D3DFMT_DXT1, D3DFMT_DXT3, D3DFMT_DXT5, D3DFMT_G16R16,
        D3DFMT_G16R16F, D3DFMT_L8, D3DFMT_R16F, D3DFMT_R32F, D3DFMT_R5G6B5, D3DFMT_R8G8B8, D3DFMT_X8R8G8B8 };
    for (D3DFORMAT f : q400) cf(A, D3DUSAGE_AUTOGENMIPMAP, D3DRTYPE_TEXTURE, f);
    cf(A, 0x80001, D3DRTYPE_SURFACE, D3DFMT_A16B16G16R16F);
    size_t n_cf = out.size();
    // formats the game creates and renders to; a "no" here would change what the game does (see README)
    int must_fail = 0;
    struct { DWORD u; D3DRESOURCETYPE t; D3DFORMAT f; } must[] = {
        { D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, D3DFMT_A8R8G8B8 }, { D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, D3DFMT_A16B16G16R16F },
        { D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, D3DFMT_R32F }, { D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, D3DFMT_G16R16F },
        { D3DUSAGE_RENDERTARGET, D3DRTYPE_TEXTURE, FMT_NULL }, { D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, D3DFMT_D24S8 },
        { D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_SURFACE, D3DFMT_D24S8 }, { 0, D3DRTYPE_TEXTURE, D3DFMT_DXT1 }, { 0, D3DRTYPE_TEXTURE, D3DFMT_DXT3 },
        { 0, D3DRTYPE_TEXTURE, D3DFMT_DXT5 }, { 0, D3DRTYPE_TEXTURE, FMT_ATI2 }, { 0, D3DRTYPE_CUBETEXTURE, D3DFMT_DXT1 },
        { 0, D3DRTYPE_VOLUMETEXTURE, D3DFMT_A8 }, { D3DUSAGE_DYNAMIC, D3DRTYPE_TEXTURE, D3DFMT_A8 },
    };
    for (auto &m : must) {
        HRESULT hr = d3d->CheckDeviceFormat(0, D3DDEVTYPE_HAL, A, m.u, m.t, m.f);
        line("NEED CheckDeviceFormat usage %x %s %s -> %s", (unsigned)m.u, rtname(m.t), fname(m.f).c_str(), hr == D3D_OK ? "ok" : "no");
        if (hr != D3D_OK) must_fail++;
    }
    // CheckDeviceType
    const D3DFORMAT bbs[] = { D3DFMT_A1R5G5B5, D3DFMT_A2R10G10B10, D3DFMT_A8R8G8B8, D3DFMT_R5G6B5, D3DFMT_X1R5G5B5, D3DFMT_X8R8G8B8 };
    for (D3DFORMAT ad : { A10, A }) for (D3DFORMAT bb : bbs) for (int w = 0; w < 2; w++) {
        HRESULT hr = d3d->CheckDeviceType(0, D3DDEVTYPE_HAL, ad, bb, w);
        snprintf(b, sizeof b, "CHECKTYPE adapterfmt %s backbuffer %s windowed %d -> %s", fname(ad).c_str(), fname(bb).c_str(), w, hr == D3D_OK ? "ok" : "no");
        out.push_back(b);
    }
    // CheckDeviceMultiSampleType: the (format, windowed) pairs the game asks, every sample count 0-16
    struct { D3DFORMAT f; int w; } ms[] = { { D3DFMT_A16B16G16R16F, 1 }, { D3DFMT_A1R5G5B5, 1 }, { D3DFMT_A2R10G10B10, 0 },
        { D3DFMT_A8R8G8B8, 0 }, { D3DFMT_A8R8G8B8, 1 }, { D3DFMT_D16, 0 }, { D3DFMT_D16, 1 }, { D3DFMT_D24S8, 0 }, { D3DFMT_D24S8, 1 },
        { D3DFMT_D24X8, 0 }, { D3DFMT_D24X8, 1 }, { D3DFMT_G16R16F, 1 }, { D3DFMT_R5G6B5, 1 }, { D3DFMT_X1R5G5B5, 1 },
        { D3DFMT_X8R8G8B8, 0 }, { D3DFMT_X8R8G8B8, 1 } };
    for (auto &m : ms) for (int s = 0; s <= 16; s++) {
        DWORD q = 0;
        HRESULT hr = d3d->CheckDeviceMultiSampleType(0, D3DDEVTYPE_HAL, m.f, m.w, (D3DMULTISAMPLE_TYPE)s, &q);
        snprintf(b, sizeof b, "CHECKMS fmt %s windowed %d ms %d -> %s", fname(m.f).c_str(), m.w, s, hr == D3D_OK ? "ok" : "no");
        out.push_back(b);
        if (hr == D3D_OK) line("INFO CHECKMS %s windowed %d ms %d quality_levels=%u", fname(m.f).c_str(), m.w, s, (unsigned)q);
    }
    // CheckDepthStencilMatch
    for (D3DFORMAT ad : { A10, A }) for (D3DFORMAT t : bbs) {
        if (ad == A && t == D3DFMT_A2R10G10B10) continue;
        for (D3DFORMAT ds : { D3DFMT_D16, D3DFMT_D24S8, D3DFMT_D24X8 }) {
            HRESULT hr = d3d->CheckDepthStencilMatch(0, D3DDEVTYPE_HAL, ad, t, ds);
            snprintf(b, sizeof b, "CHECKDSMATCH adapterfmt %s target %s depth %s -> %s", fname(ad).c_str(), fname(t).c_str(), fname(ds).c_str(), hr == D3D_OK ? "ok" : "no");
            out.push_back(b);
        }
    }
    std::sort(out.begin(), out.end());
    for (auto &s : out) line("Q %s", s.c_str());
    g_step = 6;
    verdict("adapter_questions", "INFO", "%zu questions printed as Q lines (%zu CheckDeviceFormat); compare them with the reference", out.size(), n_cf);
    g_step = 7;
    verdict("formats_the_game_needs", must_fail ? "FAIL" : "PASS", "%d of %zu not offered (NEED lines)", must_fail, sizeof must / sizeof must[0]);
}

// ------------------------------------------------------------------ device steps
static bool make_device(D3DDEVTYPE type, DWORD flags, int w, int h, D3DFORMAT bbf, bool autodepth, UINT interval,
                        IDirect3DDevice9 **out, HRESULT *hr_out, double *ms) {
    D3DPRESENT_PARAMETERS pp;
    memset(&pp, 0, sizeof pp);
    pp.BackBufferWidth = w; pp.BackBufferHeight = h; pp.BackBufferFormat = bbf; pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = (HWND)win; pp.Windowed = TRUE;
    pp.EnableAutoDepthStencil = autodepth; pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.PresentationInterval = interval;
    double t0 = now_ms();
    *hr_out = d3d->CreateDevice(0, type, (HWND)win, flags, &pp, out);
    *ms = now_ms() - t0;
    return SUCCEEDED(*hr_out);
}

static bool st_clear() {
    CK(dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0));
    if (!readback_bb()) return false;
    picture("clear");
    Probe p[] = { { 0, 0, CLEAR, "corner" }, { W - 1, H - 1, CLEAR, "corner" }, { W / 2, H / 2, CLEAR, "centre" } };
    return probes(p, 3);
}

static bool st_ff_triangle() {
    base_states();
    float x0 = W * 0.15f, x1 = W * 0.85f, xm = W * 0.5f, y0 = H * 0.2f, y1 = H * 0.85f;
    VC t[3] = { { x0 - .5f, y0 - .5f, .5f, 1.f, 0xFFFF0000 }, { x1 - .5f, y0 - .5f, .5f, 1.f, 0xFFFF0000 },
                { xm - .5f, y1 - .5f, .5f, 1.f, 0xFFFF0000 } };
    CK(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0));
    CK(dev->BeginScene());
    CK(dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE));
    CK(dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, t, sizeof(VC)));
    CK(dev->EndScene());
    if (!readback_bb()) return false;
    picture("ff_triangle");
    Probe p[] = { { W / 2, H / 2, 0xFF0000, "inside" }, { 4, H - 4, CLEAR, "outside" } };
    return probes(p, 2);
}

// a textured quad through vs_2_0 / ps_2_0: a managed A8R8G8B8 texture with 4 coloured quadrants and mips
static bool st_sm2() {
    base_states();
    IDirect3DVertexShader9 *vs = nullptr;
    IDirect3DPixelShader9 *ps = nullptr;
    IDirect3DVertexDeclaration9 *decl = nullptr;
    IDirect3DTexture9 *tex = nullptr;
    CK(dev->CreateVertexShader(vs20_pos_tex, &vs));
    CK(dev->CreatePixelShader(ps20_tex, &ps));
    D3DVERTEXELEMENT9 el[] = { { 0, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_POSITION, 0 },
                               { 0, 16, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
    CK(dev->CreateVertexDeclaration(el, &decl));
    CK(dev->CreateTexture(64, 64, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr));
    DWORD levels = tex->GetLevelCount();
    for (DWORD l = 0; l < levels; l++) {
        D3DLOCKED_RECT lr;
        CK(tex->LockRect(l, &lr, nullptr, 0));
        int s = 64 >> l;
        for (int y = 0; y < s; y++) for (int x = 0; x < s; x++) {
            uint32_t c = y < s / 2 ? (x < s / 2 ? 0xFFFF0000 : 0xFF00FF00) : (x < s / 2 ? 0xFF0000FF : 0xFFFFFFFF);
            if (s == 1) c = 0xFF808080;
            ((uint32_t *)((uint8_t *)lr.pBits + (size_t)y * lr.Pitch))[x] = c;
        }
        CK(tex->UnlockRect(l));
    }
    VPT q[4] = { { -.8f, .8f, .5f, 1, 0, 0, 0, 1 }, { .8f, .8f, .5f, 1, 1, 0, 0, 1 }, { -.8f, -.8f, .5f, 1, 0, 1, 0, 1 }, { .8f, -.8f, .5f, 1, 1, 1, 0, 1 } };
    CK(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0));
    CK(dev->BeginScene());
    CK(dev->SetVertexDeclaration(decl));
    CK(dev->SetVertexShader(vs));
    CK(dev->SetPixelShader(ps));
    CK(dev->SetTexture(0, tex));
    double t0 = now_ms();
    CK(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(VPT)));
    CK(dev->EndScene());
    double first = gpu_wait() + (now_ms() - t0) * 0;  // the first draw with this shader pair, to the GPU and back
    double t1 = now_ms();
    CK(dev->BeginScene());
    CK(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(VPT)));
    CK(dev->EndScene());
    double second = gpu_wait();
    line("    first draw with a new shader pair: %.3f ms to complete; the same draw again: %.3f ms (%.3f ms wall)", first, second, now_ms() - t1);
    dev->SetTexture(0, nullptr); dev->SetVertexShader(nullptr); dev->SetPixelShader(nullptr);
    vs->Release(); ps->Release(); decl->Release(); tex->Release();
    if (!readback_bb()) return false;
    picture("sm2_textured_quad");
    // clip -0.8..0.8 -> pixels 0.1W..0.9W, 0.1H..0.9H
    Probe p[] = { { W * 3 / 10, H * 3 / 10, 0xFF0000, "TL red" }, { W * 7 / 10, H * 3 / 10, 0x00FF00, "TR green" },
                  { W * 3 / 10, H * 7 / 10, 0x0000FF, "BL blue" }, { W * 7 / 10, H * 7 / 10, 0xFFFFFF, "BR white" },
                  { 3, 3, CLEAR, "outside" } };
    return probes(p, 5);
}

// vs_3_0 / ps_3_0 with interpolated colours and a pixel shader constant
static bool st_sm3() {
    base_states();
    IDirect3DVertexShader9 *vs = nullptr;
    IDirect3DPixelShader9 *ps = nullptr;
    IDirect3DVertexDeclaration9 *decl = nullptr;
    CK(dev->CreateVertexShader(vs30_pos_col, &vs));
    CK(dev->CreatePixelShader(ps30_col_mul_c0, &ps));
    D3DVERTEXELEMENT9 el[] = { { 0, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_POSITION, 0 },
                               { 0, 16, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 0 }, D3DDECL_END() };
    CK(dev->CreateVertexDeclaration(el, &decl));
    // full-screen quad: left half green, right half white per vertex; c0 = (1, 0.5, 1, 1) halves green
    VPC q[4] = { { -1, 1, .5f, 1, 0xFF00FF00 }, { 1, 1, .5f, 1, 0xFFFFFFFF }, { -1, -1, .5f, 1, 0xFF00FF00 }, { 1, -1, .5f, 1, 0xFFFFFFFF } };
    float c0[4] = { 1.f, .5f, 1.f, 1.f };
    CK(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0));
    CK(dev->BeginScene());
    CK(dev->SetVertexDeclaration(decl));
    CK(dev->SetVertexShader(vs));
    CK(dev->SetPixelShader(ps));
    CK(dev->SetPixelShaderConstantF(0, c0, 1));
    CK(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(VPC)));
    CK(dev->EndScene());
    double first = gpu_wait();
    line("    first draw with a new shader pair: %.3f ms to complete", first);
    dev->SetVertexShader(nullptr); dev->SetPixelShader(nullptr);
    vs->Release(); ps->Release(); decl->Release();
    if (!readback_bb()) return false;
    picture("sm3_gradient");
    // left edge (0, 255*0.5, 0) = 0x008000; right edge (255, 128, 255); middle about (128, 128, 128)
    Probe p[] = { { 0, H / 2, 0x008000, "left edge", 3 }, { W - 1, H / 2, 0xFF80FF, "right edge", 3 },
                  { W / 2, H / 2, 0x808080, "middle", 4 } };
    return probes(p, 3);
}

// instancing as the game does it: SetStreamSourceFreq(0, INDEXEDDATA | n), (1, INSTANCEDATA | 1)
static bool st_instancing() {
    base_states();
    IDirect3DVertexShader9 *vs = nullptr;
    IDirect3DPixelShader9 *ps = nullptr;
    IDirect3DVertexDeclaration9 *decl = nullptr;
    IDirect3DVertexBuffer9 *vb0 = nullptr, *vb1 = nullptr;
    IDirect3DIndexBuffer9 *ib = nullptr;
    CK(dev->CreateVertexShader(vs30_instanced, &vs));
    CK(dev->CreatePixelShader(ps30_col_mul_c0, &ps));
    D3DVERTEXELEMENT9 el[] = { { 0, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_POSITION, 0 },
                               { 1, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 0 },
                               { 1, 16, D3DDECLTYPE_D3DCOLOR, 0, D3DDECLUSAGE_COLOR, 0 }, D3DDECL_END() };
    CK(dev->CreateVertexDeclaration(el, &decl));
    struct Inst { float ox, oy, oz, ow; DWORD c; };
    // a quad of 0.6 x 0.6 at the top-left; instances move it to the four quadrants
    VP corners[4] = { { -.8f, .8f, .5f, 1 }, { -.2f, .8f, .5f, 1 }, { -.8f, .2f, .5f, 1 }, { -.2f, .2f, .5f, 1 } };
    Inst inst[4] = { { 0, 0, 0, 0, 0xFFFF0000 }, { 1, 0, 0, 0, 0xFF00FF00 }, { 0, -1, 0, 0, 0xFF0000FF }, { 1, -1, 0, 0, 0xFFFFFF00 } };
    uint16_t idx[6] = { 0, 1, 2, 2, 1, 3 };
    CK(dev->CreateVertexBuffer(sizeof corners, D3DUSAGE_WRITEONLY, 0, D3DPOOL_MANAGED, &vb0, nullptr));
    CK(dev->CreateVertexBuffer(sizeof inst, D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &vb1, nullptr));
    CK(dev->CreateIndexBuffer(sizeof idx, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_MANAGED, &ib, nullptr));
    void *p;
    CK(vb0->Lock(0, 0, &p, 0)); memcpy(p, corners, sizeof corners); vb0->Unlock();
    CK(vb1->Lock(0, 0, &p, D3DLOCK_DISCARD)); memcpy(p, inst, sizeof inst); vb1->Unlock();
    CK(ib->Lock(0, 0, &p, 0)); memcpy(p, idx, sizeof idx); ib->Unlock();
    float c0[4] = { 1, 1, 1, 1 };
    CK(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0));
    CK(dev->BeginScene());
    CK(dev->SetVertexDeclaration(decl));
    CK(dev->SetVertexShader(vs));
    CK(dev->SetPixelShader(ps));
    CK(dev->SetPixelShaderConstantF(0, c0, 1));
    CK(dev->SetStreamSource(0, vb0, 0, sizeof(VP)));
    CK(dev->SetStreamSource(1, vb1, 0, sizeof(Inst)));
    CK(dev->SetStreamSourceFreq(0, D3DSTREAMSOURCE_INDEXEDDATA | 4));
    CK(dev->SetStreamSourceFreq(1, D3DSTREAMSOURCE_INSTANCEDATA | 1));
    CK(dev->SetIndices(ib));
    CK(dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, 4, 0, 2));
    CK(dev->EndScene());
    dev->SetStreamSourceFreq(0, 1); dev->SetStreamSourceFreq(1, 1);
    dev->SetStreamSource(0, nullptr, 0, 0); dev->SetStreamSource(1, nullptr, 0, 0); dev->SetIndices(nullptr);
    dev->SetVertexShader(nullptr); dev->SetPixelShader(nullptr);
    vs->Release(); ps->Release(); decl->Release(); vb0->Release(); vb1->Release(); ib->Release();
    if (!readback_bb()) return false;
    picture("instancing");
    // instance quads cover clip x -0.8..-0.2 (+1), y 0.8..0.2 (-1): pixel centres at x 0.25W / 0.75W, y 0.25H / 0.75H
    Probe pr[] = { { W / 4, H / 4, 0xFF0000, "instance 0" }, { W * 3 / 4, H / 4, 0x00FF00, "instance 1" },
                   { W / 4, H * 3 / 4, 0x0000FF, "instance 2" }, { W * 3 / 4, H * 3 / 4, 0xFFFF00, "instance 3" },
                   { W / 2, H / 2, CLEAR, "between" } };
    return probes(pr, 5);
}

static float half_to_float(uint16_t h) {
    uint32_t s = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 1023;
    float v;
    if (e == 0) v = ldexpf((float)m, -24);
    else if (e == 31) v = m ? NAN : INFINITY;
    else v = ldexpf((float)(m | 1024), (int)e - 25);
    return s ? -v : v;
}

// render into the floating-point targets the game uses, read the values back
static bool st_float_targets() {
    base_states();
    IDirect3DVertexShader9 *vs = nullptr;
    IDirect3DPixelShader9 *ps = nullptr;
    IDirect3DVertexDeclaration9 *decl = nullptr;
    CK(dev->CreateVertexShader(vs30_pos, &vs));
    CK(dev->CreatePixelShader(ps30_hdr_const, &ps));
    D3DVERTEXELEMENT9 el[] = { { 0, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_POSITION, 0 }, D3DDECL_END() };
    CK(dev->CreateVertexDeclaration(el, &decl));
    IDirect3DSurface9 *bb = nullptr;
    CK(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb));
    bool all = true;
    const struct { D3DFORMAT f; int ch; int bytes; } fs[] = { { D3DFMT_A16B16G16R16F, 4, 8 }, { D3DFMT_G16R16F, 2, 4 }, { D3DFMT_R32F, 1, 4 } };
    const float want[4] = { 2.5f, -1.f, .25f, 1.f };
    for (auto &f : fs) {
        IDirect3DTexture9 *t = nullptr;
        HRESULT hr = dev->CreateTexture(64, 64, 1, D3DUSAGE_RENDERTARGET, f.f, D3DPOOL_DEFAULT, &t, nullptr);
        if (FAILED(hr)) { line("    %s: CreateTexture(RENDERTARGET) -> 0x%08x", fname(f.f).c_str(), (unsigned)hr); all = false; continue; }
        IDirect3DSurface9 *s = nullptr, *sys = nullptr;
        t->GetSurfaceLevel(0, &s);
        // ColorFill first (the game does it on these formats), then the draw over the right half only
        RECT left = { 0, 0, 32, 64 };
        dev->ColorFill(s, nullptr, D3DCOLOR_ARGB(0, 0, 0, 0));
        HRESULT hcf = dev->ColorFill(s, &left, D3DCOLOR_ARGB(255, 255, 0, 128));
        dev->SetRenderTarget(0, s);
        VP q[4] = { { 0, 1, .5f, 1 }, { 1, 1, .5f, 1 }, { 0, -1, .5f, 1 }, { 1, -1, .5f, 1 } };
        dev->BeginScene();
        dev->SetVertexDeclaration(decl); dev->SetVertexShader(vs); dev->SetPixelShader(ps);
        HRESULT hd = dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(VP));
        dev->EndScene();
        dev->SetRenderTarget(0, bb);
        HRESULT hs = dev->CreateOffscreenPlainSurface(64, 64, f.f, D3DPOOL_SYSTEMMEM, &sys, nullptr);
        HRESULT hg = SUCCEEDED(hs) ? dev->GetRenderTargetData(s, sys) : hs;
        bool ok = SUCCEEDED(hcf) && SUCCEEDED(hd) && SUCCEEDED(hg);
        float rv[4] = { 0, 0, 0, 0 }, lv[4] = { 0, 0, 0, 0 };
        if (SUCCEEDED(hg)) {
            D3DLOCKED_RECT lr;
            sys->LockRect(&lr, nullptr, D3DLOCK_READONLY);
            const uint8_t *row = (const uint8_t *)lr.pBits + 32 * lr.Pitch;
            for (int c = 0; c < f.ch; c++) {
                if (f.bytes / f.ch == 2) {
                    rv[c] = half_to_float(((const uint16_t *)(row + 48 * f.bytes))[c]);
                    lv[c] = half_to_float(((const uint16_t *)(row + 8 * f.bytes))[c]);
                } else {
                    rv[c] = ((const float *)(row + 48 * f.bytes))[c];
                    lv[c] = ((const float *)(row + 8 * f.bytes))[c];
                }
            }
            sys->UnlockRect();
            // D3D9 float formats: A16B16G16R16F holds R,G,B,A in that memory order; G16R16F holds R,G
            for (int c = 0; c < f.ch; c++) if (fabsf(rv[c] - want[c]) > 0.002f) ok = false;
            // ColorFill of (r 1.0, g 0, b 0.502) on the left half
            if (fabsf(lv[0] - 1.f) > 0.002f) ok = false;
        }
        line("    %s: ColorFill hr=0x%08x draw hr=0x%08x readback hr=0x%08x right half (drawn) = %.4g %.4g %.4g %.4g; left half (ColorFill) = %.4g %.4g %.4g %.4g -> %s",
             fname(f.f).c_str(), (unsigned)hcf, (unsigned)hd, (unsigned)hg, rv[0], rv[1], rv[2], rv[3], lv[0], lv[1], lv[2], lv[3], ok ? "ok" : "WRONG");
        all = all && ok;
        if (sys) sys->Release();
        s->Release(); t->Release();
    }
    dev->SetVertexShader(nullptr); dev->SetPixelShader(nullptr);
    vs->Release(); ps->Release(); decl->Release(); bb->Release();
    line("    (want: drawn 2.5 -1 0.25 1 for the channels the format has; ColorFill red channel 1.0)");
    return all;
}

// a D24S8 depth texture written as a depth target (with a NULL colour target, as the game's shadow maps), then
// sampled with a depth comparison: z = 0.25 on the left, 0.75 on the right, compare value 0.5
static bool st_depth_texture() {
    base_states();
    IDirect3DTexture9 *dt = nullptr, *nt = nullptr;
    IDirect3DSurface9 *ds = nullptr, *ns = nullptr, *bb = nullptr, *autods = nullptr;
    HRESULT hr = dev->CreateTexture(256, 256, 1, D3DUSAGE_DEPTHSTENCIL, D3DFMT_D24S8, D3DPOOL_DEFAULT, &dt, nullptr);
    line("    CreateTexture(256x256, DEPTHSTENCIL, D24S8) -> 0x%08x", (unsigned)hr);
    if (FAILED(hr)) return false;
    hr = dev->CreateTexture(256, 256, 1, D3DUSAGE_RENDERTARGET, FMT_NULL, D3DPOOL_DEFAULT, &nt, nullptr);
    line("    CreateTexture(256x256, RENDERTARGET, NULL) -> 0x%08x%s", (unsigned)hr, FAILED(hr) ? " (an A8R8G8B8 target is used instead)" : "");
    if (FAILED(hr)) CK(dev->CreateTexture(256, 256, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &nt, nullptr));
    dt->GetSurfaceLevel(0, &ds);
    nt->GetSurfaceLevel(0, &ns);
    CK(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb));
    CK(dev->GetDepthStencilSurface(&autods));
    CK(dev->SetRenderTarget(0, ns));
    CK(dev->SetDepthStencilSurface(ds));
    CK(dev->Clear(0, nullptr, D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.f, 0));
    dev->SetRenderState(D3DRS_ZENABLE, TRUE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    dev->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS, 0);
    dev->SetRenderState(D3DRS_DEPTHBIAS, 0);
    VC l[4] = { { -.5f, -.5f, .25f, 1, 0 }, { 127.5f, -.5f, .25f, 1, 0 }, { -.5f, 255.5f, .25f, 1, 0 }, { 127.5f, 255.5f, .25f, 1, 0 } };
    VC r[4] = { { 127.5f, -.5f, .75f, 1, 0 }, { 255.5f, -.5f, .75f, 1, 0 }, { 127.5f, 255.5f, .75f, 1, 0 }, { 255.5f, 255.5f, .75f, 1, 0 } };
    CK(dev->BeginScene());
    CK(dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE));
    CK(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, l, sizeof(VC)));
    CK(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, r, sizeof(VC)));
    CK(dev->EndScene());
    base_states();
    CK(dev->SetRenderTarget(0, bb));
    CK(dev->SetDepthStencilSurface(autods));
    IDirect3DVertexShader9 *vs = nullptr;
    IDirect3DPixelShader9 *ps = nullptr;
    IDirect3DVertexDeclaration9 *decl = nullptr;
    CK(dev->CreateVertexShader(vs20_pos_tex, &vs));
    CK(dev->CreatePixelShader(ps20_tex, &ps));
    D3DVERTEXELEMENT9 el[] = { { 0, 0, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_POSITION, 0 },
                               { 0, 16, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_TEXCOORD, 0 }, D3DDECL_END() };
    CK(dev->CreateVertexDeclaration(el, &decl));
    VPT q[4] = { { -1, 1, .5f, 1, 0, 0, .5f, 1 }, { 1, 1, .5f, 1, 1, 0, .5f, 1 }, { -1, -1, .5f, 1, 0, 1, .5f, 1 }, { 1, -1, .5f, 1, 1, 1, .5f, 1 } };
    CK(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0));
    CK(dev->BeginScene());
    CK(dev->SetVertexDeclaration(decl));
    CK(dev->SetVertexShader(vs));
    CK(dev->SetPixelShader(ps));
    CK(dev->SetTexture(0, dt));
    CK(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(VPT)));
    CK(dev->EndScene());
    dev->SetTexture(0, nullptr); dev->SetVertexShader(nullptr); dev->SetPixelShader(nullptr);
    vs->Release(); ps->Release(); decl->Release();
    ds->Release(); ns->Release(); dt->Release(); nt->Release(); bb->Release(); autods->Release();
    if (!readback_bb()) return false;
    picture("depth_compare");
    uint32_t a = px(W / 4, H / 2), b = px(W * 3 / 4, H / 2);
    line("    left (stored 0.25, compare 0.5) read 0x%06x; right (stored 0.75) read 0x%06x", a, b);
    bool a0 = near(a, 0, 2), a1 = near(a, 0xFFFFFF, 2), b0 = near(b, 0, 2), b1 = near(b, 0xFFFFFF, 2);
    bool ok = (a0 && b1) || (a1 && b0);
    line("    (want: one side black, the other white: a comparison result, not a depth value)");
    return ok;
}

// block-compressed textures: one 8x8 texture each, every block the same; drawn as quads, colour row and alpha row
static bool st_block_textures() {
    base_states();
    struct T { D3DFORMAT f; const char *n; uint8_t blk[16]; int bsz; uint32_t want_rgb; uint32_t want_a; };
    T ts[4] = {
        // DXT1: color0 0xF800 (red), color1 0, indices 0 -> red, alpha 255
        { D3DFMT_DXT1, "DXT1", { 0x00, 0xF8, 0, 0, 0, 0, 0, 0 }, 8, 0xFF0000, 0xFF },
        // DXT3: 64 bits of 4-bit alpha, all 8 (0x88 = 136), then a colour block: 0x07E0 green
        { D3DFMT_DXT3, "DXT3", { 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0xE0, 0x07, 0, 0, 0, 0, 0, 0 }, 16, 0x00FF00, 0x88 },
        // DXT5: alpha0 0x40, alpha1 0, indices 0 -> 64; colour 0x001F blue
        { D3DFMT_DXT5, "DXT5", { 0x40, 0x00, 0, 0, 0, 0, 0, 0, 0x1F, 0x00, 0, 0, 0, 0, 0, 0 }, 16, 0x0000FF, 0x40 },
        // ATI2 (BC5): first block 0xC0, second block 0x40, indices 0; DXVK maps ATI2 to BC5 with swizzle (G, R, 1, 1)
        // (src/d3d9/d3d9_format.cpp:361-366), so the sampled colour is (0x40, 0xC0, 0xFF), alpha 0xFF
        { FMT_ATI2, "ATI2", { 0xC0, 0x00, 0, 0, 0, 0, 0, 0, 0x40, 0x00, 0, 0, 0, 0, 0, 0 }, 16, 0x40C0FF, 0xFF },
    };
    IDirect3DTexture9 *tex[4] = {};
    bool ok = true;
    for (int i = 0; i < 4; i++) {
        HRESULT hr = dev->CreateTexture(8, 8, 1, 0, ts[i].f, D3DPOOL_MANAGED, &tex[i], nullptr);
        if (FAILED(hr)) { line("    %s: CreateTexture -> 0x%08x", ts[i].n, (unsigned)hr); ok = false; continue; }
        D3DLOCKED_RECT lr;
        hr = tex[i]->LockRect(0, &lr, nullptr, 0);
        if (FAILED(hr)) { line("    %s: LockRect -> 0x%08x", ts[i].n, (unsigned)hr); ok = false; continue; }
        // ATI2: Direct3D 9 reports the pitch as if it were one byte per pixel (DXVK does the same on purpose,
        // src/d3d9/d3d9_device.cpp:5140-5147), so applications lay out the block rows themselves: 2 blocks of 16 bytes
        int stride = ts[i].f == FMT_ATI2 ? 2 * ts[i].bsz : (int)lr.Pitch;
        for (int by = 0; by < 2; by++) for (int bx = 0; bx < 2; bx++)
            memcpy((uint8_t *)lr.pBits + by * stride + bx * ts[i].bsz, ts[i].blk, ts[i].bsz);
        tex[i]->UnlockRect(0);
        // read the level back through a second lock: what DXVK keeps for the texture
        uint8_t first[16] = {};
        if (SUCCEEDED(tex[i]->LockRect(0, &lr, nullptr, D3DLOCK_READONLY))) { memcpy(first, lr.pBits, ts[i].bsz); tex[i]->UnlockRect(0); }
        line("    %s: 8x8, LockRect pitch %d, first block read back %02x %02x %02x %02x %02x %02x %02x %02x | %02x %02x", ts[i].n, (int)lr.Pitch,
             first[0], first[1], first[2], first[3], first[4], first[5], first[6], first[7], first[8], first[9]);
    }
    CK(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0));
    CK(dev->BeginScene());
    CK(dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1));
    float cw = W / 4.f, rh = H / 2.f;
    for (int row = 0; row < 2; row++) {
        dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, row ? (D3DTA_TEXTURE | D3DTA_ALPHAREPLICATE) : D3DTA_TEXTURE);
        for (int i = 0; i < 4; i++) {
            if (!tex[i]) continue;
            float x0 = i * cw, y0 = row * rh;
            VT q[4] = { { x0 - .5f, y0 - .5f, .5f, 1, 0, 0 }, { x0 + cw - .5f, y0 - .5f, .5f, 1, 1, 0 },
                        { x0 - .5f, y0 + rh - .5f, .5f, 1, 0, 1 }, { x0 + cw - .5f, y0 + rh - .5f, .5f, 1, 1, 1 } };
            dev->SetTexture(0, tex[i]);
            dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(VT));
        }
    }
    CK(dev->EndScene());
    dev->SetTexture(0, nullptr);
    for (auto t : tex) if (t) t->Release();
    if (!readback_bb()) return false;
    picture("block_textures");
    for (int i = 0; i < 4; i++) {
        uint32_t a = ts[i].want_a;
        Probe p[2] = { { (int)(i * cw + cw / 2), (int)(rh / 2), ts[i].want_rgb, ts[i].n, 3 },
                       { (int)(i * cw + cw / 2), (int)(rh + rh / 2), (a << 16) | (a << 8) | a, "alpha", 3 } };
        ok = probes(p, 2) && ok;
    }
    return ok;
}

// StretchRect between render targets (scaled, linear and point) and ColorFill, then a read-back
static bool st_stretchrect() {
    base_states();
    IDirect3DSurface9 *src = nullptr, *bb = nullptr;
    IDirect3DTexture9 *tt = nullptr;
    CK(dev->CreateRenderTarget(64, 64, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, 0, FALSE, &src, nullptr));
    RECT r1 = { 0, 0, 32, 32 }, r2 = { 32, 0, 64, 32 }, r3 = { 0, 32, 32, 64 }, r4 = { 32, 32, 64, 64 };
    CK(dev->ColorFill(src, &r1, D3DCOLOR_XRGB(255, 0, 0)));
    CK(dev->ColorFill(src, &r2, D3DCOLOR_XRGB(0, 255, 0)));
    CK(dev->ColorFill(src, &r3, D3DCOLOR_XRGB(0, 0, 255)));
    CK(dev->ColorFill(src, &r4, D3DCOLOR_XRGB(255, 255, 255)));
    CK(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb));
    CK(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0));
    RECT dl = { 0, 0, W / 2, H / 2 }, dr = { W / 2, H / 2, W, H };
    CK(dev->StretchRect(src, nullptr, bb, &dl, D3DTEXF_POINT));
    CK(dev->StretchRect(src, nullptr, bb, &dr, D3DTEXF_LINEAR));
    // and from the back buffer into a render-target texture and back, as the game copies its scene
    CK(dev->CreateTexture(W / 2, H / 2, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &tt, nullptr));
    IDirect3DSurface9 *ts = nullptr;
    tt->GetSurfaceLevel(0, &ts);
    CK(dev->StretchRect(bb, &dl, ts, nullptr, D3DTEXF_NONE));
    RECT tr = { W / 2, 0, W, H / 2 };
    CK(dev->StretchRect(ts, nullptr, bb, &tr, D3DTEXF_NONE));
    ts->Release(); tt->Release(); src->Release(); bb->Release();
    if (!readback_bb()) return false;
    picture("stretchrect");
    Probe p[] = { { W / 8, H / 8, 0xFF0000, "point TL" }, { W * 3 / 8, H * 3 / 8, 0xFFFFFF, "point BR" },
                  { W * 5 / 8, H * 5 / 8, 0xFF0000, "linear TL" }, { W * 7 / 8, H * 7 / 8, 0xFFFFFF, "linear BR" },
                  { W * 5 / 8, H / 8, 0xFF0000, "copy TL" }, { W * 7 / 8, H * 3 / 8, 0xFFFFFF, "copy BR" },
                  { W / 8, H * 7 / 8, CLEAR, "untouched" } };
    return probes(p, 7);
}

static bool st_queries() {
    base_states();
    IDirect3DQuery9 *q = nullptr;
    CK(dev->CreateQuery(D3DQUERYTYPE_OCCLUSION, &q));
    float x0 = W * 0.25f, x1 = W * 0.75f, y0 = H * 0.25f, y1 = H * 0.75f;
    VC r[4] = { { x0 - .5f, y0 - .5f, .5f, 1, 0xFFFF00FF }, { x1 - .5f, y0 - .5f, .5f, 1, 0xFFFF00FF },
                { x0 - .5f, y1 - .5f, .5f, 1, 0xFFFF00FF }, { x1 - .5f, y1 - .5f, .5f, 1, 0xFFFF00FF } };
    CK(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0));
    CK(dev->BeginScene());
    CK(q->Issue(D3DISSUE_BEGIN));
    CK(dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE));
    CK(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, r, sizeof(VC)));
    CK(q->Issue(D3DISSUE_END));
    CK(dev->EndScene());
    DWORD count = 0;
    long polls = 0;
    HRESULT hr;
    double t0 = now_ms();
    while ((hr = q->GetData(&count, sizeof count, D3DGETDATA_FLUSH)) == S_FALSE && polls < 100000000L) polls++;
    double ms = now_ms() - t0;
    q->Release();
    DWORD want = (DWORD)((x1 - x0) * (y1 - y0));
    line("    occlusion: GetData hr=0x%08x after %ld polls (%.3f ms), %u samples, rectangle has %u pixels", (unsigned)hr, polls, ms, (unsigned)count, (unsigned)want);
    double ev = gpu_wait();
    line("    event query: %.3f ms", ev);
    return hr == S_OK && count == want;
}

// a dynamic vertex buffer filled with NOOVERWRITE locks and a DISCARD lock, many draws in one frame
static bool st_dynamic_vb() {
    base_states();
    const int N = 64;
    IDirect3DVertexBuffer9 *vb = nullptr;
    CK(dev->CreateVertexBuffer(N * 4 * sizeof(VC), D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, D3DFVF_XYZRHW | D3DFVF_DIFFUSE, D3DPOOL_DEFAULT, &vb, nullptr));
    CK(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0));
    CK(dev->BeginScene());
    CK(dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE));
    CK(dev->SetStreamSource(0, vb, 0, sizeof(VC)));
    float sw = (float)W / N;
    for (int i = 0; i < N; i++) {
        VC *v;
        DWORD fl = i == 0 ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE;
        CK(vb->Lock(i * 4 * sizeof(VC), 4 * sizeof(VC), (void **)&v, fl));
        DWORD c = (i & 1) ? 0xFFFFFFFF : 0xFF000000;
        float x0 = i * sw - .5f, x1 = (i + 1) * sw - .5f;
        v[0] = { x0, -.5f, .5f, 1, c }; v[1] = { x1, -.5f, .5f, 1, c }; v[2] = { x0, H - .5f, .5f, 1, c }; v[3] = { x1, H - .5f, .5f, 1, c };
        CK(vb->Unlock());
        CK(dev->DrawPrimitive(D3DPT_TRIANGLESTRIP, i * 4, 2));
    }
    CK(dev->EndScene());
    dev->SetStreamSource(0, nullptr, 0, 0);
    vb->Release();
    if (!readback_bb()) return false;
    picture("dynamic_vb");
    bool ok = true;
    int wrong = 0;
    for (int i = 0; i < N; i++) {
        uint32_t want = (i & 1) ? 0xFFFFFF : 0x000000;
        if (!near(px((int)(i * sw + sw / 2), H / 2), want, 2)) { ok = false; wrong++; }
    }
    line("    %d stripes, %d wrong", N, wrong);
    return ok;
}

static bool st_reset(int nw, int nh, UINT interval) {
    D3DPRESENT_PARAMETERS pp;
    memset(&pp, 0, sizeof pp);
    pp.BackBufferWidth = nw; pp.BackBufferHeight = nh; pp.BackBufferFormat = D3DFMT_A8R8G8B8; pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = (HWND)win; pp.Windowed = TRUE;
    pp.EnableAutoDepthStencil = TRUE; pp.AutoDepthStencilFormat = D3DFMT_D24S8; pp.PresentationInterval = interval;
    SDL_SetWindowSize(win, nw, nh);
    pump();
    double t0 = now_ms();
    HRESULT hr = dev->Reset(&pp);
    line("    Reset to %dx%d interval %s -> 0x%08x (%.3f ms)", nw, nh, interval == D3DPRESENT_INTERVAL_IMMEDIATE ? "IMMEDIATE" : "ONE", (unsigned)hr, now_ms() - t0);
    if (FAILED(hr)) return false;
    W = nw; H = nh;
    IDirect3DSurface9 *bb = nullptr;
    CK(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb));
    D3DSURFACE_DESC d;
    bb->GetDesc(&d);
    bb->Release();
    line("    back buffer after Reset: %ux%u %s", d.Width, d.Height, fname(d.Format).c_str());
    if ((int)d.Width != nw || (int)d.Height != nh) return false;
    return st_clear();
}

static bool st_present(int frames, const char *what) {
    base_states();
    std::vector<double> ft;
    double t0 = now_ms(), last = t0;
    int bad = 0;
    for (int f = 0; f < frames; f++) {
        pump();
        HRESULT tc = dev->TestCooperativeLevel();
        if (tc != D3D_OK) bad++;
        float a = f * 0.05f, cx = W / 2.f, cy = H / 2.f, rr = H * 0.4f;
        VC t[3];
        for (int k = 0; k < 3; k++)
            t[k] = { cx + rr * cosf(a + k * 2.0944f) - .5f, cy + rr * sinf(a + k * 2.0944f) - .5f, .5f, 1, k == 0 ? 0xFFFF0000u : k == 1 ? 0xFF00FF00u : 0xFF0000FFu };
        dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0x20, 0x40, 0x80), 1.f, 0);
        dev->BeginScene();
        dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
        dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 1, t, sizeof(VC));
        dev->EndScene();
        HRESULT hr = dev->Present(nullptr, nullptr, nullptr, nullptr);
        if (FAILED(hr)) { line("    frame %d: Present -> 0x%08x", f, (unsigned)hr); bad++; }
        double n = now_ms();
        ft.push_back(n - last);
        last = n;
    }
    double total = now_ms() - t0;
    std::vector<double> s = ft;
    std::sort(s.begin(), s.end());
    double med = s.empty() ? 0 : s[s.size() / 2], p99 = s.empty() ? 0 : s[(s.size() * 99) / 100 >= s.size() ? s.size() - 1 : (s.size() * 99) / 100];
    line("    %s: %d frames in %.1f ms; frame ms min %.3f median %.3f p99 %.3f max %.3f; failures %d",
         what, frames, total, s.empty() ? 0 : s.front(), med, p99, s.empty() ? 0 : s.back(), bad);
    line("TIMING %s frames=%d total_ms=%.1f median_ms=%.3f p99_ms=%.3f max_ms=%.3f", what, frames, total, med, p99, s.empty() ? 0 : s.back());
    return bad == 0;
}

// ------------------------------------------------------------------ main
#ifdef LR_DYLIB
#define main lr_main
#endif
int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    int frames = 120, hold = 0;
    bool hidden = false;
    const char *vklib = nullptr;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--out") && i + 1 < argc) g_out = argv[++i];
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--hold") && i + 1 < argc) hold = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--hidden")) hidden = true;
        else if (!strcmp(argv[i], "--step-timeout") && i + 1 < argc) g_step_timeout = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--vk-lib") && i + 1 < argc) vklib = argv[++i];
        else if (!strcmp(argv[i], "--size") && i + 1 < argc) { if (sscanf(argv[++i], "%dx%d", &W, &H) != 2) { W = 320; H = 240; } }
        else { fprintf(stderr, "d3d9probe: unknown argument %s (see the comment at the top of d3d9probe.cpp)\n", argv[i]); return 2; }
    }
    line("D3D9PROBE_VERSION=%d", PROBE_VERSION);
    LR_SCAN("entry");
    std::thread(watchdog).detach();
    arm(0, "vulkan_library");
#if defined(__x86_64__)
    line("INFO arch=x86_64");
#elif defined(__aarch64__) || defined(__arm64__)
    line("INFO arch=arm64");
#endif
    if (!getenv("DXVK_WSI_DRIVER")) setenv("DXVK_WSI_DRIVER", "SDL3", 1);
    line("INFO DXVK_WSI_DRIVER=%s", getenv("DXVK_WSI_DRIVER"));
    // step 0: the Vulkan library, when named
    g_step = 0;
    if (vklib) {
        void *h = dlopen(vklib, RTLD_NOW | RTLD_GLOBAL);
        if (!h) { const char *e = dlerror(); verdict("vulkan_library", "FAIL", "dlopen: %s", e ? e : "?"); }
        else {
            void *a = dlsym(h, "vkGetInstanceProcAddr"), *b = dlsym(h, "vk_icdGetInstanceProcAddr");
            void *c = dlsym(h, "vk_icdNegotiateLoaderICDInterfaceVersion");
            uint32_t v = 0;
            int nr = 0;
            if (c) { v = 7; nr = ((int (*)(uint32_t *))c)(&v); }
            g_icd_gipa = (vk_gipa_fn)(a ? a : b);
            verdict("vulkan_library", g_icd_gipa ? "PASS" : "FAIL",
                    "%s: vkGetInstanceProcAddr %s, vk_icdGetInstanceProcAddr %s, negotiate %s (rc %d, version %u)%s", vklib,
                    a ? "yes" : "no", b ? "yes" : "no", c ? "yes" : "no", nr, v,
#if defined(__APPLE__)
                    "; the program exports vkGetInstanceProcAddr forwarding to it"
#else
                    "; Linux: DXVK and SDL3 still use their own loader names"
#endif
            );
        }
    } else verdict("vulkan_library", "INFO", "none named: DXVK and SDL3 find Vulkan by their own names");

    arm(1, "direct3dcreate9");
    double t0 = now_ms();
    d3d = Direct3DCreate9(D3D_SDK_VERSION);
    verdict("direct3dcreate9", d3d ? "PASS" : "FAIL", "%s (%.1f ms)", d3d ? "object made" : "returned NULL", now_ms() - t0);
    if (!d3d) { line("RESULT FAIL (no Direct3D 9 object; see DXVK's log)"); return 2; }
    arm(2, "adapter"); step_adapter();
    arm(3, "caps"); step_caps();
    arm(5, "display_modes"); step_modes();
    arm(6, "adapter_questions"); step_questions();

    arm(8, "window");
    if (!SDL_Init(SDL_INIT_VIDEO)) { verdict("window", "FAIL", "SDL_Init: %s", SDL_GetError()); line("RESULT FAIL"); return 1; }
    win = SDL_CreateWindow("d3d9probe", W, H, SDL_WINDOW_VULKAN | (hidden ? SDL_WINDOW_HIDDEN : 0));
    if (!win) { verdict("window", "FAIL", "SDL_CreateWindow: %s", SDL_GetError()); line("RESULT FAIL"); return 1; }
    pump();
    // pixel density 2 on a Retina screen: a back buffer of W x H pixels then covers W/2 x H/2 points
    verdict("window", "PASS", "SDL video driver %s, %dx%d, %s, pixel density %.2f, display scale %.2f", SDL_GetCurrentVideoDriver(), W, H,
            hidden ? "hidden" : "shown", SDL_GetWindowPixelDensity(win), SDL_GetWindowDisplayScale(win));

    // the game first makes a REF device, 1x1, then its real HAL device
    arm(9, "device_ref_1x1");
    {
        IDirect3DDevice9 *ref = nullptr;
        HRESULT hr;
        double ms;
        make_device(D3DDEVTYPE_REF, D3DCREATE_HARDWARE_VERTEXPROCESSING, 1, 1, D3DFMT_X8R8G8B8, false, D3DPRESENT_INTERVAL_IMMEDIATE, &ref, &hr, &ms);
        verdict("device_ref_1x1", "INFO", "CreateDevice(REF, 0x40, 1x1 X8R8G8B8) -> 0x%08x (%.1f ms; the game makes it first)", (unsigned)hr, ms);
        if (ref) ref->Release();
    }
    arm(10, "device_hal");
    HRESULT hr;
    double ms;
    bool have = make_device(D3DDEVTYPE_HAL, D3DCREATE_HARDWARE_VERTEXPROCESSING | D3DCREATE_PUREDEVICE | D3DCREATE_FPU_PRESERVE,
                            W, H, D3DFMT_A8R8G8B8, true, D3DPRESENT_INTERVAL_IMMEDIATE, &dev, &hr, &ms);
    verdict("device_hal", have ? "PASS" : "FAIL", "CreateDevice(HAL, 0x52, %dx%d A8R8G8B8, auto depth D24S8, windowed, IMMEDIATE) -> 0x%08x (%.1f ms)", W, H, (unsigned)hr, ms);
    LR_SCAN("after_device");
    struct { const char *name; bool (*fn)(); } steps[] = {
        { "clear", st_clear }, { "ff_triangle", st_ff_triangle }, { "sm2_textured_quad", st_sm2 }, { "sm3_gradient", st_sm3 },
        { "instancing", st_instancing }, { "float_targets", st_float_targets }, { "depth_texture_compare", st_depth_texture },
        { "block_textures", st_block_textures }, { "stretchrect_colorfill", st_stretchrect }, { "queries", st_queries },
        { "dynamic_vb", st_dynamic_vb },
    };
    int s = 11;
    for (auto &st : steps) {
        arm(s++, st.name);
        if (!have) { verdict(st.name, "SKIP", "no device"); continue; }
        pump();
        line("--- step %02d %s", g_step, st.name);
        double a = now_ms();
        bool ok = st.fn();
        verdict(st.name, ok ? "PASS" : "FAIL", "(%.1f ms)", now_ms() - a);
    }
    arm(s++, "present_immediate");
    if (have) { line("--- step %02d present_immediate", g_step); verdict("present_immediate", st_present(frames, "immediate") ? "PASS" : "FAIL", "%d frames", frames); }
    else verdict("present_immediate", "SKIP", "no device");
    LR_SCAN("after_frames");
    arm(s++, "reset_480x272");
    if (have) { line("--- step %02d reset", g_step); verdict("reset_480x272", st_reset(480, 272, D3DPRESENT_INTERVAL_IMMEDIATE) ? "PASS" : "FAIL", "Reset to another size"); }
    else verdict("reset_480x272", "SKIP", "no device");
    arm(s++, "present_after_reset");
    if (have) { line("--- step %02d present after reset", g_step); verdict("present_after_reset", st_present(frames / 2, "after_reset") ? "PASS" : "FAIL", "%d frames", frames / 2); }
    else verdict("present_after_reset", "SKIP", "no device");
    if (have && hold > 0) {
        // the last picture stays up: clear 0x204080 with a rotating triangle (red, green, blue corners)
        g_deadline = now_ms() + (hold + g_step_timeout) * 1000.0;
        line("HOLDING window for %d s", hold);
        fflush(stdout);
        for (int i = 0; i < hold * 20; i++) { pump(); SDL_Delay(50); }
    }
    arm(s++, "present_vsync");
    if (have && hidden) verdict("present_vsync", "SKIP", "the window is hidden: under FIFO a hidden window gets no frames from the compositor, so Present would wait for ever (measured on Linux, weston)");
    else if (have) {
        line("--- step %02d vsync", g_step);
        bool ok = st_reset(480, 272, D3DPRESENT_INTERVAL_ONE) && st_present(30, "vsync_interval_one");
        verdict("present_vsync", ok ? "PASS" : "FAIL", "Reset to interval ONE, 30 frames (a median near the display's refresh period means vsync works)");
    } else verdict("present_vsync", "SKIP", "no device");
    arm(s++, "release");
    if (have) {
        ULONG left = dev->Release();
        verdict("release", left == 0 ? "PASS" : "FAIL", "device references left %u", (unsigned)left);
    } else verdict("release", "SKIP", "no device");
    d3d->Release();
    SDL_DestroyWindow(win);
    SDL_Quit();
    g_deadline = 0;
    LR_SCAN("end");
    line("RESULT %s pass %d fail %d info %d skip %d", g_fail ? "FAIL" : "PASS", g_pass, g_fail, g_info, g_skip);
    return g_fail ? 1 : 0;
}
