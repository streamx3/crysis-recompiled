/* d3dperf_ddraw.c: the renderer's D3DPERF_* look-ups (d3d9.dll, by GetProcAddress next to
   Direct3DCreate9) and CrySystem's DirectDraw probes (ddraw.dll, by LoadLibrary + GetProcAddress).
   Host code only; written for this port.

   D3DPERF: the answers of d3d9.dll with no profiler (PIX) attached: BeginEvent returns the level it
   opens (0, 1, ...), EndEvent the level it closes (and -1, changing nothing, when none is open),
   GetStatus 0 (not profiled), QueryRepeatFrame FALSE; SetMarker, SetRegion and SetOptions have nothing
   to tell. They are API(D3D9, ...): GetProcAddress on the runtime's d3d9 stand-in finds them by name.

   DirectDraw (measured in CrySystem 6156, port/client/winapi REPORT): the system-information function at
   0x36504340 calls DirectDrawCreate(NULL), QueryInterface(IID_IDirectDraw7) and
   GetAvailableVidMem(DDSCAPS_LOCALVIDMEM) for the "--- Video memory: %d MB" line and the machine rating;
   the function at 0x3655c500 (no reference to it found) calls DirectDrawCreateEx(IID_IDirectDraw7) and
   GetDeviceIdentifier, and only checks that DirectDrawEnumerateExA exists. The toolkit's d3d7 is a whole
   DirectDraw/Direct3D 7 renderer on Vulkan whose answers are a fixed GeForce2 GTS; linking it beside the
   D3D9 bridge for a probe would be wrong. So ddraw.dll is supplied here, small, answering as DirectDraw
   on a machine without DirectDraw hardware acceleration (an emulation-only object):
   - DirectDrawEnumerateExA: the primary display driver (NULL GUID, "Primary Display Driver", "display")
   - DirectDrawCreate / DirectDrawCreateEx (IID_IDirectDraw7 only): an object; DDCREATE_HARDWAREONLY:
     DDERR_NODIRECTDRAWHW; another GUID: DDERR_INVALIDDIRECTDRAWGUID; aggregation: CLASS_E_NOAGGREGATION
   - GetAvailableVidMem: [port/client/gfx g0001] 4095 MB, total = free (see the function)
   - GetCaps: driver caps DDCAPS_NOHARDWARE, HEL caps zero
   - GetDeviceIdentifier: the host's display adapter (PCI ids from sysfs, as EnumDisplayDevices)
   - QueryInterface: IUnknown, IDirectDraw, IDirectDraw7 (IDirectDraw2/4: E_NOINTERFACE, see REPORT);
     every other method: DDERR_UNSUPPORTED and a log line.
   SIMPLIFIED: DirectDrawCreate / DirectDrawCreateEx return DD_OK for an object that can only answer the
   probes above: it cannot create surfaces, set modes or a cooperative level (Windows' emulation layer can).
   SIMPLIFIED: D3DPERF_SetMarker, SetRegion and SetOptions do nothing and D3DPERF_GetStatus /
   QueryRepeatFrame always answer "no profiler": no profiler can be attached to this process. */
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include "cw.h"

/* ------------------------------------------------------------------ D3DPERF */
static atomic_int perf_level;
static atomic_uint perf_options;
API(D3D9, D3DPERF_BeginEvent, 2) { return (uint32_t)atomic_fetch_add(&perf_level, 1); }
API(D3D9, D3DPERF_EndEvent, 0)
{
    int l = atomic_load(&perf_level);
    while (l > 0 && !atomic_compare_exchange_weak(&perf_level, &l, l - 1)) {}
    return l > 0 ? (uint32_t)(l - 1) : 0xffffffffu;
}
API(D3D9, D3DPERF_SetMarker, 2) { return 0; }
API(D3D9, D3DPERF_SetRegion, 2) { return 0; }
API(D3D9, D3DPERF_QueryRepeatFrame, 0) { return 0; }
API(D3D9, D3DPERF_SetOptions, 1) { atomic_store(&perf_options, ARG(0)); return 0; }
API(D3D9, D3DPERF_GetStatus, 0) { return 0; }

/* ------------------------------------------------------------------ DirectDraw */
#define DD_OK 0u
#define DDERR_UNSUPPORTED 0x80004001u
#define DDERR_INVALIDPARAMS 0x80070057u
#define DDERR_NODIRECTDRAWHW 0x88760233u               /* MAKE_DDHRESULT(563) */
#define DDERR_INVALIDDIRECTDRAWGUID 0x88760231u
#define E_NOINTERFACE 0x80004002u
#define CLASS_E_NOAGGREGATION 0x80040110u

static const uint8_t IID_IUnknown[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0xc0, 0, 0, 0, 0, 0, 0, 0x46};
static const uint8_t IID_IDirectDraw[16] = {0x80, 0xdb, 0x14, 0x6c, 0x33, 0xa7, 0xce, 0x11, 0xa5, 0x21, 0x00, 0x20, 0xaf, 0x0b, 0xe5, 0x60};
static const uint8_t IID_IDirectDraw7[16] = {0xc0, 0x5e, 0xe6, 0x15, 0x9c, 0x3b, 0xd2, 0x11, 0xb9, 0x2f, 0x00, 0x60, 0x97, 0x97, 0xea, 0x5b};
static int is_guid(uint32_t g, const uint8_t *v) { return g && !memcmp(gptr(g), v, 16); }

/* an object: guest memory {dd1 vtable, dd7 vtable, refcount}; the interfaces are obj+0 and obj+4 */
static uint32_t vt1, vt7;
static uint32_t obj_of(uint32_t this_) { return R32(this_) == vt7 ? this_ - 4 : this_; }

METHOD(dd_QueryInterface, 3)
{
    uint32_t o = obj_of(ARG(0)), iid = ARG(1), out = ARG(2);
    if (!out) return DDERR_INVALIDPARAMS;
    uint32_t r = 0;
    if (is_guid(iid, IID_IUnknown) || is_guid(iid, IID_IDirectDraw)) r = o;
    else if (is_guid(iid, IID_IDirectDraw7)) r = o + 4;
    W32(out, r);
    if (!r) return E_NOINTERFACE;
    W32(o + 8, R32(o + 8) + 1);
    return DD_OK;
}
METHOD(dd_AddRef, 1) { uint32_t o = obj_of(ARG(0)); W32(o + 8, R32(o + 8) + 1); return R32(o + 8); }
METHOD(dd_Release, 1)
{
    uint32_t o = obj_of(ARG(0)), n = R32(o + 8) - 1;
    W32(o + 8, n);
    if (!n) gfree(o);
    return n;
}
/* (this, DDSCAPS2 *, total *, free *) */
/* port/client/gfx (g0001): the video memory of the card the game's Direct3D 9 reports. On Windows and under Proton
   (Wine's ddraw, loaded in baseline/runs/B_bin32_dx9) this answers a figure; the renderer takes 75 % of it as its
   texture streaming pool when r_TexturesStreamPoolSize is not set (CryRenderD3D9 0x380982d3..0x380982fc), and
   CrySystem prints it ("Video memory"). 0 gave a pool of 0 MB. The figure is the one the bridge's DXVK reports for
   the device (IDirect3DDevice9::GetAvailableTextureMem: 4085 to 4096 MB, DXVK's d3d9.maxAvailableMemory 4096 for
   the AMD identity of port_gfx.c), cut to what fits the DWORDs: 4095 MB. Wine's own answer on this PC was not
   measured (no Proton run allowed). SIMPLIFIED: a fixed figure, the same for every DDSCAPS asked, total = free. */
#define DD_VIDMEM_BYTES (4095u << 20)
METHOD(dd_GetAvailableVidMem, 4)
{
    if (!ARG(1)) return DDERR_INVALIDPARAMS;
    if (ARG(2)) W32(ARG(2), DD_VIDMEM_BYTES);
    if (ARG(3)) W32(ARG(3), DD_VIDMEM_BYTES);
    LOG(LOG_API, "IDirectDraw7::GetAvailableVidMem(caps %x) -> %u MB (SIMPLIFIED: fixed)", R32(ARG(1)), DD_VIDMEM_BYTES >> 20);
    return DD_OK;
}
/* (this, DDCAPS *driver, DDCAPS *hel): each filled up to its dwSize */
METHOD(dd_GetCaps, 3)
{
    if (!ARG(1) && !ARG(2)) return DDERR_INVALIDPARAMS;
    for (int i = 1; i <= 2; i++) {
        uint32_t p = ARG(i);
        if (!p) continue;
        uint32_t sz = R32(p);
        if (sz < 8 || sz > 1024) return DDERR_INVALIDPARAMS;
        memset(gptr(p + 4), 0, sz - 4);
        if (i == 1) W32(p + 4, 0x02000000u);            /* dwCaps: DDCAPS_NOHARDWARE */
    }
    return DD_OK;
}
/* (this, DDDEVICEIDENTIFIER2 *, flags): 1072 bytes: szDriver[512], szDescription[512], liDriverVersion,
   dwVendorId, dwDeviceId, dwSubSysId, dwRevision, guidDeviceIdentifier, dwWHQLLevel */
void cw_adapter_ids(unsigned *ven, unsigned *dev, unsigned *subsys, unsigned *rev, char *desc, size_t n);
METHOD(dd_GetDeviceIdentifier, 3)
{
    uint32_t p = ARG(1);
    if (!p) return DDERR_INVALIDPARAMS;
    unsigned ven, dev, sub, rev;
    char desc[128];
    cw_adapter_ids(&ven, &dev, &sub, &rev, desc, sizeof desc);
    memset(gptr(p), 0, 1072);
    gstrncpy(p, "display", 512);
    gstrncpy(p + 512, desc, 512);
    W32(p + 1032, ven); W32(p + 1036, dev); W32(p + 1040, sub); W32(p + 1044, rev);
    return DD_OK;
}
/* the rest: DDERR_UNSUPPORTED (arguments popped by their counts) */
#define UNSUP(name, n) METHOD(dd_##name, n) { LOG(LOG_ALWAYS, "IDirectDraw::" #name ": not supported (probe-only ddraw)"); return DDERR_UNSUPPORTED; }
UNSUP(Compact, 1) UNSUP(CreateClipper, 4) UNSUP(CreatePalette, 5) UNSUP(CreateSurface, 4) UNSUP(DuplicateSurface, 3)
UNSUP(EnumDisplayModes, 5) UNSUP(EnumSurfaces, 5) UNSUP(FlipToGDISurface, 1) UNSUP(GetDisplayMode, 2)
UNSUP(GetFourCCCodes, 3) UNSUP(GetGDISurface, 2) UNSUP(GetMonitorFrequency, 2) UNSUP(GetScanLine, 2)
UNSUP(GetVerticalBlankStatus, 2) UNSUP(Initialize, 2) UNSUP(RestoreDisplayMode, 1) UNSUP(SetCooperativeLevel, 3)
UNSUP(SetDisplayMode1, 4) UNSUP(SetDisplayMode7, 6) UNSUP(WaitForVerticalBlank, 3) UNSUP(GetSurfaceFromDC, 3)
UNSUP(RestoreAllSurfaces, 1) UNSUP(TestCooperativeLevel, 1) UNSUP(StartModeTest, 4) UNSUP(EvaluateMode, 3)

static void make_vtables(void)
{
    if (vt7) return;
    void (*m1[23])(CPU *) = {dd_QueryInterface, dd_AddRef, dd_Release, dd_Compact, dd_CreateClipper, dd_CreatePalette,
        dd_CreateSurface, dd_DuplicateSurface, dd_EnumDisplayModes, dd_EnumSurfaces, dd_FlipToGDISurface, dd_GetCaps,
        dd_GetDisplayMode, dd_GetFourCCCodes, dd_GetGDISurface, dd_GetMonitorFrequency, dd_GetScanLine,
        dd_GetVerticalBlankStatus, dd_Initialize, dd_RestoreDisplayMode, dd_SetCooperativeLevel, dd_SetDisplayMode1,
        dd_WaitForVerticalBlank};
    void (*m7[30])(CPU *) = {dd_QueryInterface, dd_AddRef, dd_Release, dd_Compact, dd_CreateClipper, dd_CreatePalette,
        dd_CreateSurface, dd_DuplicateSurface, dd_EnumDisplayModes, dd_EnumSurfaces, dd_FlipToGDISurface, dd_GetCaps,
        dd_GetDisplayMode, dd_GetFourCCCodes, dd_GetGDISurface, dd_GetMonitorFrequency, dd_GetScanLine,
        dd_GetVerticalBlankStatus, dd_Initialize, dd_RestoreDisplayMode, dd_SetCooperativeLevel, dd_SetDisplayMode7,
        dd_WaitForVerticalBlank, dd_GetAvailableVidMem, dd_GetSurfaceFromDC, dd_RestoreAllSurfaces,
        dd_TestCooperativeLevel, dd_GetDeviceIdentifier, dd_StartModeTest, dd_EvaluateMode};
    uint32_t a = galloc(4 * 23), b = galloc(4 * 30);
    for (int i = 0; i < 23; i++) W32(a + 4 * i, thunk_addr(m1[i], "ddraw!IDirectDraw method"));
    for (int i = 0; i < 30; i++) W32(b + 4 * i, thunk_addr(m7[i], "ddraw!IDirectDraw7 method"));
    vt1 = a;
    vt7 = b;
}

static uint32_t create(uint32_t guid, uint32_t out, uint32_t outer, int ex)
{
    if (!out) return DDERR_INVALIDPARAMS;
    W32(out, 0);
    if (outer) return CLASS_E_NOAGGREGATION;
    if (guid == 1) return DDERR_NODIRECTDRAWHW;                 /* DDCREATE_HARDWAREONLY */
    if (guid && guid != 2) return DDERR_INVALIDDIRECTDRAWGUID;  /* (2: DDCREATE_EMULATIONONLY) */
    make_vtables();
    uint32_t o = galloc(12);
    W32(o, vt1); W32(o + 4, vt7); W32(o + 8, 1);
    W32(out, ex ? o + 4 : o);
    LOG(LOG_API, "%s: an emulation-only DirectDraw object (no DirectDraw hardware)", ex ? "DirectDrawCreateEx" : "DirectDrawCreate");
    return DD_OK;
}
/* DirectDrawCreate(GUID *, IDirectDraw **, IUnknown *outer) */
API(DDRAW, DirectDrawCreate, 3) { return create(ARG(0), ARG(1), ARG(2), 0); }
/* DirectDrawCreateEx(GUID *, void **, REFIID, IUnknown *outer) */
API(DDRAW, DirectDrawCreateEx, 4)
{
    if (!is_guid(ARG(2), IID_IDirectDraw7)) { if (ARG(1)) W32(ARG(1), 0); return DDERR_INVALIDPARAMS; }
    return create(ARG(0), ARG(1), ARG(3), 1);
}
/* DirectDrawEnumerateExA(callback(GUID *, char *desc, char *name, void *ctx, HMONITOR), ctx, flags) */
static uint32_t str_desc, str_name;
API(DDRAW, DirectDrawEnumerateExA, 3)
{
    if (!ARG(0)) return DDERR_INVALIDPARAMS;
    if (!str_desc) { str_desc = gstrdup("Primary Display Driver"); str_name = gstrdup("display"); }
    guest_call(c, ARG(0), 5, 0, str_desc, str_name, ARG(1), 0);
    return DD_OK;
}

void w_DDRAW_DirectDrawCreate(CPU *); void w_DDRAW_DirectDrawCreateEx(CPU *); void w_DDRAW_DirectDrawEnumerateExA(CPU *);
static const HostExport ddraw_exports[] = {
    {"DirectDrawCreate", w_DDRAW_DirectDrawCreate}, {"DirectDrawCreateEx", w_DDRAW_DirectDrawCreateEx},
    {"DirectDrawEnumerateExA", w_DDRAW_DirectDrawEnumerateExA},
};

void client_winapi_init(void)
{
    static int done;
    if (done++) return;
    loader_add_host_module("ddraw.dll", ddraw_exports, (int)(sizeof ddraw_exports / sizeof *ddraw_exports));
}
