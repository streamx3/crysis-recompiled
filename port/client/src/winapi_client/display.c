/* display.c: the client's display queries: EnumDisplaySettingsA/W (replacing the server layer's fixed
   1920x1200 in user_shell.c, whose W form also wrote its fields 32 bytes too early), EnumDisplayDevicesA/W,
   MonitorFromRect, GetMonitorInfoA, Set/GetDeviceGammaRamp. Host code only; written for this port.

   The display is the one the runtime's window layer reports (win.c through user32x.c): the desktop mode
   is program_screen_size() (what GetSystemMetrics and GetMonitorInfoW answer: win.c's host_desktop_size,
   the window's screen in pixels) at host_refresh_hz(). The other modes are SDL3's full-screen modes of
   that screen, converted from points to pixels; the desktop mode is always in the list (SDL is asked on
   the program's main thread only, SDL's thread; another thread gets the list as last built, or the
   desktop mode alone). One adapter
   ("\\.\DISPLAY1") with one monitor, as user32x.c's MonitorFromWindow/GetMonitorInfoW. */
#include <dirent.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <SDL3/SDL.h>
#include "cw.h"
#include "win.h"

/* ------------------------------------------------------------------ the mode list */
typedef struct { int w, h, hz; } Mode;
static Mode modes[256];
static int nmodes;
static pthread_mutex_t mlock = PTHREAD_MUTEX_INITIALIZER;

static int mode_cmp(const void *a, const void *b)
{
    const Mode *x = a, *y = b;
    if (x->w != y->w) return x->w - y->w;
    if (x->h != y->h) return x->h - y->h;
    return x->hz - y->hz;
}

static void desktop(Mode *d)
{
    program_screen_size(&d->w, &d->h);
    d->hz = host_refresh_hz();
}

/* SDL's screen for the desktop: the window's, else the one whose desktop has that size, else the main one */
static SDL_DisplayID screen(int w, int h)
{
    SDL_Window *win = host_sdl_window();
    SDL_DisplayID id = win ? SDL_GetDisplayForWindow(win) : 0;
    if (id) return id;
    int n = 0;
    SDL_DisplayID *ids = SDL_GetDisplays(&n);
    for (int i = 0; ids && i < n && !id; i++) {
        const SDL_DisplayMode *m = SDL_GetDesktopDisplayMode(ids[i]);
        if (m && lroundf(m->w * m->pixel_density) == w && lroundf(m->h * m->pixel_density) == h) id = ids[i];
    }
    SDL_free(ids);
    return id ? id : SDL_GetPrimaryDisplay();
}

static void add(int w, int h, int hz)
{
    if (w < 320 || h < 200 || nmodes >= (int)(sizeof modes / sizeof *modes)) return;
    for (int i = 0; i < nmodes; i++)
        if (modes[i].w == w && modes[i].h == h && modes[i].hz == hz) return;
    modes[nmodes].w = w; modes[nmodes].h = h; modes[nmodes].hz = hz;
    nmodes++;
}

/* (mlock held) */
static void build_modes(void)
{
    Mode d;
    desktop(&d);
    nmodes = 0;
    int sdl = 0;
    if (SDL_WasInit(SDL_INIT_VIDEO) && current_cpu() == main_cpu) {   /* (SDL's video calls: its thread only) */
        int n = 0;
        SDL_DisplayMode **list = SDL_GetFullscreenDisplayModes(screen(d.w, d.h), &n);
        for (int i = 0; list && i < n; i++) {
            const SDL_DisplayMode *m = list[i];
            float pd = m->pixel_density > 0 ? m->pixel_density : 1.0f;
            int hz = m->refresh_rate >= 1.0f ? (int)lroundf(m->refresh_rate) : d.hz;
            if (nmodes < (int)(sizeof modes / sizeof *modes) - 1)   /* (one place is kept for the desktop mode) */
                add((int)lroundf(m->w * pd), (int)lroundf(m->h * pd), hz);
            sdl++;
        }
        SDL_free(list);
    }
    add(d.w, d.h, d.hz);                /* the desktop mode, always */
    qsort(modes, (size_t)nmodes, sizeof *modes, mode_cmp);
    LOG(LOG_WIN, "display modes: %d (%d from SDL), desktop %dx%d at %d Hz", nmodes, sdl, d.w, d.h, d.hz);
}

/* the mode for EnumDisplaySettings' iModeNum; 0 when past the end */
static int mode_at(uint32_t num, Mode *out)
{
    if (num == 0xffffffffu || num == 0xfffffffeu) { desktop(out); return 1; }   /* ENUM_CURRENT/REGISTRY_SETTINGS */
    pthread_mutex_lock(&mlock);
    if ((num == 0 && current_cpu() == main_cpu) || !nmodes) build_modes();   /* (Windows reads the list again at index 0) */
    int ok = num < (uint32_t)nmodes;
    if (ok) *out = modes[num];
    pthread_mutex_unlock(&mlock);
    return ok;
}

static int our_device(const char *d) { return !d || !d[0] || !strcasecmp(d, "\\\\.\\DISPLAY1"); }

/* DEVMODEA/W: the display part. wide: names are 64 bytes, so the fields after dmDeviceName move by 32
   and those after dmFormName by 64. Written only up to the caller's dmSize (at least up to
   dmDisplayFrequency, as older DEVMODE sizes are); dmDriverExtra's bytes are not touched. */
static void fill_devmode(uint32_t dm, int wide, const Mode *m)
{
    uint32_t a = wide ? 32 : 0, b = wide ? 64 : 0;
    uint32_t min = 124 + b, max = 156 + b;
    uint32_t size = R16(dm + 36 + a);
    if (size < min) size = min;
    if (size > max) size = max;
    memset(gptr(dm), 0, size);
    if (wide) cw_u2w(dm, "\\\\.\\DISPLAY1", 32);
    else strcpy(gptr(dm), "\\\\.\\DISPLAY1");
    W16(dm + 32 + a, 0x0401);           /* dmSpecVersion DM_SPECVERSION */
    W16(dm + 36 + a, (uint16_t)size);
    /* DM_POSITION | DM_DISPLAYORIENTATION | DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFLAGS | DM_DISPLAYFREQUENCY */
    W32(dm + 40 + a, 0x20u | 0x80u | 0x40000u | 0x80000u | 0x100000u | 0x200000u | 0x400000u);
    /* dmPosition (0,0) and dmDisplayOrientation DMDO_DEFAULT: zero */
    W32(dm + 104 + b, 32);              /* dmBitsPerPel */
    W32(dm + 108 + b, (uint32_t)m->w);
    W32(dm + 112 + b, (uint32_t)m->h);
    W32(dm + 116 + b, 0);               /* dmDisplayFlags */
    W32(dm + 120 + b, (uint32_t)m->hz);
}

/* EnumDisplaySettingsA(device, mode number, DEVMODEA *): device NULL or "\\.\DISPLAY1" (else FALSE,
   ERROR_INVALID_PARAMETER as the server layer had it); ENUM_CURRENT_SETTINGS (-1) and ENUM_REGISTRY_SETTINGS
   (-2): the desktop mode; 0..n-1: the list, sorted by width, height, refresh; n and up: FALSE. */
API(USER32, EnumDisplaySettingsA, 3)
{
    Mode m;
    if (!our_device(gstr(ARG(0)))) { set_last_error(87); return 0; }
    if (!ARG(2)) { set_last_error(87); return 0; }
    if (!mode_at(ARG(1), &m)) return 0;
    fill_devmode(ARG(2), 0, &m);
    return 1;
}
API(USER32, EnumDisplaySettingsW, 3)
{
    Mode m;
    char d[128];
    if (!our_device(ARG(0) ? cw_w2u(ARG(0), d, sizeof d) : NULL)) { set_last_error(87); return 0; }
    if (!ARG(2)) { set_last_error(87); return 0; }
    if (!mode_at(ARG(1), &m)) return 0;
    fill_devmode(ARG(2), 1, &m);
    return 1;
}
/* EnumDisplaySettingsExA/W(device, mode, DEVMODE *, flags): the same list (flags EDS_RAWMODE / ROTATEDMODE
   change nothing here: every mode is 32-bit, unrotated) */
API(USER32, EnumDisplaySettingsExA, 4)
{
    Mode m;
    if (!our_device(gstr(ARG(0))) || !ARG(2)) { set_last_error(87); return 0; }
    if (!mode_at(ARG(1), &m)) return 0;
    fill_devmode(ARG(2), 0, &m);
    return 1;
}
API(USER32, EnumDisplaySettingsExW, 4)
{
    Mode m;
    char d[128];
    if (!our_device(ARG(0) ? cw_w2u(ARG(0), d, sizeof d) : NULL) || !ARG(2)) { set_last_error(87); return 0; }
    if (!mode_at(ARG(1), &m)) return 0;
    fill_devmode(ARG(2), 1, &m);
    return 1;
}

/* ------------------------------------------------------------------ EnumDisplayDevices */
/* the host's display adapter from sysfs: the card with boot_vga = 1, else the first card */
typedef struct { unsigned ven, dev, subven, subdev, rev; char driver[64]; int ok; } Adapter;
static unsigned read_hex(const char *dir, const char *f)
{
    char p[512], b[32] = "";
    snprintf(p, sizeof p, "%s/%s", dir, f);
    FILE *fp = fopen(p, "r");
    if (!fp) return 0;
    if (!fgets(b, sizeof b, fp)) b[0] = 0;
    fclose(fp);
    return (unsigned)strtoul(b, NULL, 16);
}
static void adapter_probe(Adapter *a)
{
    memset(a, 0, sizeof *a);
    DIR *d = opendir("/sys/class/drm");
    if (!d) return;
    struct dirent *e;
    char best[512] = "";
    while ((e = readdir(d))) {
        if (strncmp(e->d_name, "card", 4) || strchr(e->d_name, '-')) continue;
        char dir[512];
        snprintf(dir, sizeof dir, "/sys/class/drm/%s/device", e->d_name);
        if (!read_hex(dir, "vendor")) continue;
        if (!best[0] || read_hex(dir, "boot_vga") == 1) snprintf(best, sizeof best, "%s", dir);
    }
    closedir(d);
    if (!best[0]) return;
    a->ven = read_hex(best, "vendor"); a->dev = read_hex(best, "device");
    a->subven = read_hex(best, "subsystem_vendor"); a->subdev = read_hex(best, "subsystem_device");
    a->rev = read_hex(best, "revision");
    char link[600], tgt[512];
    snprintf(link, sizeof link, "%s/driver", best);
    ssize_t k = readlink(link, tgt, sizeof tgt - 1);
    if (k > 0) {
        tgt[k] = 0;
        const char *s = strrchr(tgt, '/');
        snprintf(a->driver, sizeof a->driver, "%s", s ? s + 1 : tgt);
    }
    a->ok = 1;
}

/* the same adapter for DirectDraw's GetDeviceIdentifier (d3dperf_ddraw.c): ids and description */
void cw_adapter_ids(unsigned *ven, unsigned *dev, unsigned *subsys, unsigned *rev, char *desc, size_t n)
{
    Adapter a;
    adapter_probe(&a);
    *ven = a.ven; *dev = a.dev; *subsys = a.subdev << 16 | a.subven; *rev = a.rev;
    snprintf(desc, n, "Display adapter (%s)", a.driver[0] ? a.driver : "host");
}

/* EnumDisplayDevicesA/W(device, index, DISPLAY_DEVICE *, flags).
   device NULL: the adapters: index 0 = "\\.\DISPLAY1", StateFlags ATTACHED_TO_DESKTOP | PRIMARY_DEVICE,
   DeviceID "PCI\VEN_xxxx&DEV_xxxx&SUBSYS_xxxxxxxx&REV_xx" of the host's card (sysfs). device
   "\\.\DISPLAY1": its monitors: index 0 = "\\.\DISPLAY1\Monitor0", ACTIVE | ATTACHED, DeviceString SDL's
   name for the screen. Other indexes or devices: FALSE. cb must reach at least StateFlags.
   SIMPLIFIED: the adapter's DeviceString is "Display adapter (<host driver>)", not the marketing name;
   DeviceKey is empty; with no readable sysfs card the ids are 0000. */
static uint32_t display_devices(CPU *c, int wide)
{
    uint32_t devp = ARG(0), idx = ARG(1), dd = ARG(2);
    char dev[128] = "";
    if (devp) {
        if (wide) cw_w2u(devp, dev, sizeof dev);
        else snprintf(dev, sizeof dev, "%s", gstr(devp));
    }
    if (!dd) { set_last_error(87); return 0; }
    uint32_t cb = R32(dd), cw = wide ? 2 : 1;
    uint32_t o_name = 4, o_str = 4 + 32 * cw, o_flags = 4 + 160 * cw, o_id = o_flags + 4, o_key = o_id + 128 * cw;
    if (cb < o_flags + 4) { set_last_error(87); return 0; }
    if (cb > o_key + 128 * cw) cb = o_key + 128 * cw;    /* never past DISPLAY_DEVICE (424 / 840 bytes), whatever cb says */
    char name[64], str[160], id[160], key[8] = "";
    uint32_t flags;
    if (!dev[0]) {
        if (idx != 0) return 0;
        Adapter a;
        adapter_probe(&a);
        snprintf(name, sizeof name, "\\\\.\\DISPLAY1");
        snprintf(str, sizeof str, "Display adapter (%s)", a.driver[0] ? a.driver : "host");
        snprintf(id, sizeof id, "PCI\\VEN_%04X&DEV_%04X&SUBSYS_%04X%04X&REV_%02X", a.ven, a.dev, a.subdev, a.subven, a.rev);
        flags = 0x1 | 0x4;              /* DISPLAY_DEVICE_ATTACHED_TO_DESKTOP | DISPLAY_DEVICE_PRIMARY_DEVICE */
    } else if (!strcasecmp(dev, "\\\\.\\DISPLAY1")) {
        if (idx != 0) return 0;
        snprintf(name, sizeof name, "\\\\.\\DISPLAY1\\Monitor0");
        const char *sn = NULL;
        if (SDL_WasInit(SDL_INIT_VIDEO) && current_cpu() == main_cpu) {
            int w, h;
            program_screen_size(&w, &h);
            sn = SDL_GetDisplayName(screen(w, h));
        }
        snprintf(str, sizeof str, "%s", sn && *sn ? sn : "Generic PnP Monitor");
        snprintf(id, sizeof id, "MONITOR\\Default_Monitor");
        flags = 0x1 | 0x2;              /* DISPLAY_DEVICE_ACTIVE | DISPLAY_DEVICE_ATTACHED */
    } else
        return 0;
    memset(gptr(dd + 4), 0, cb - 4);
    const char *f[4] = {name, str, id, key};
    uint32_t off[4] = {o_name, o_str, o_id, o_key}, cap[4] = {32, 128, 128, 128};
    for (int i = 0; i < 4; i++) {
        if (off[i] + cap[i] * cw > cb) continue;
        if (wide) cw_u2w(dd + off[i], f[i], cap[i]);
        else { char t[200]; cw_u2acp(f[i], t, sizeof t); gstrncpy(dd + off[i], t, cap[i]); }
    }
    W32(dd + o_flags, flags);
    return 1;
}
API(USER32, EnumDisplayDevicesA, 4) { return display_devices(c, 0); }
API(USER32, EnumDisplayDevicesW, 4) { return display_devices(c, 1); }

/* ------------------------------------------------------------------ monitors */
/* MonitorFromRect(RECT *, flags): the one monitor when the rectangle meets the screen (an empty one: when
   its top-left corner is on it); otherwise MONITOR_DEFAULTTONULL (0) gives NULL and DEFAULTTOPRIMARY (1) /
   DEFAULTTONEAREST (2) the monitor. */
API(USER32, MonitorFromRect, 2)
{
    uint32_t r = ARG(0), flags = ARG(1);
    int w, h;
    program_screen_size(&w, &h);
    int32_t l = (int32_t)R32(r), t = (int32_t)R32(r + 4), rr = (int32_t)R32(r + 8), b = (int32_t)R32(r + 12);
    int on;
    if (rr <= l || b <= t) on = l >= 0 && l < w && t >= 0 && t < h;
    else on = l < w && rr > 0 && t < h && b > 0;
    if (on || flags == 1 || flags == 2) return CW_HMONITOR;
    return 0;
}

/* GetMonitorInfoA(monitor, MONITORINFO(EXA) *): cbSize 40, or 72 with szDevice "\\.\DISPLAY1"; the
   rectangles and flags are the runtime's GetMonitorInfoW's (same numbers by construction); other sizes
   or monitors: FALSE with GetMonitorInfoW's error. */
API(USER32, GetMonitorInfoA, 2)
{
    uint32_t mi = ARG(1), size = mi ? R32(mi) : 0;
    if (!mi || (size != 40 && size != 72)) { set_last_error(87); return 0; }
    uint32_t t = galloc(40);
    W32(t, 40);
    uint32_t r = WA_CALL(c, w_USER32_GetMonitorInfoW, ARG(0), t);
    if (r) {
        memcpy(gptr(mi + 4), gptr(t + 4), 36);
        if (size == 72) { memset(gptr(mi + 40), 0, 32); strcpy(gptr(mi + 40), "\\\\.\\DISPLAY1"); }
    }
    gfree(t);
    return r;
}

/* ------------------------------------------------------------------ gamma */
/* SetDeviceGammaRamp / GetDeviceGammaRamp(hdc, WORD ramp[3][256]): one ramp for the one display, kept
   here; it starts as identity (entry i = i * 257 [inferred: what drivers report]). hdc must be a display
   DC (GetObjectType OBJ_DC); a memory DC or anything else: FALSE, ERROR_INVALID_HANDLE; ramp NULL: FALSE,
   ERROR_INVALID_PARAMETER. Get returns what Set stored.
   SIMPLIFIED: the ramp is not applied to the host display (SDL3 has no gamma API and Wayland gives clients
   none); Windows' check of how far a ramp may stray from identity (GdiIcmGammaRange) is not made. */
static uint16_t ramp[3][256];
static int ramp_init;
static pthread_mutex_t glock = PTHREAD_MUTEX_INITIALIZER;
static void ramp_default(void)
{
    if (ramp_init) return;
    for (int ch = 0; ch < 3; ch++)
        for (int i = 0; i < 256; i++) ramp[ch][i] = (uint16_t)(i * 257);
    ramp_init = 1;
}
static int display_dc(CPU *c, uint32_t hdc)
{
    return hdc && WA_CALL(c, w_GDI32_GetObjectType, hdc) == 3;   /* OBJ_DC */
}
API(GDI32, SetDeviceGammaRamp, 2)
{
    if (!display_dc(c, ARG(0))) { set_last_error(6); return 0; }
    if (!ARG(1)) { set_last_error(87); return 0; }
    pthread_mutex_lock(&glock);
    ramp_init = 1;
    memcpy(ramp, gptr(ARG(1)), sizeof ramp);
    pthread_mutex_unlock(&glock);
    LOG(LOG_WIN, "SetDeviceGammaRamp: kept (red %04x %04x %04x), not applied to the host display",
        ramp[0][0], ramp[0][128], ramp[0][255]);
    return 1;
}
API(GDI32, GetDeviceGammaRamp, 2)
{
    if (!display_dc(c, ARG(0))) { set_last_error(6); return 0; }
    if (!ARG(1)) { set_last_error(87); return 0; }
    pthread_mutex_lock(&glock);
    ramp_default();
    memcpy(gptr(ARG(1)), ramp, sizeof ramp);
    pthread_mutex_unlock(&glock);
    return 1;
}
