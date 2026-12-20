/* user_shell.c: user32 / shell32 / shlwapi functions of the server path that AntiStatic's runtime lacks.
   Display: one mode, 1920x1200, 32 bits, 60 Hz. Host code only. */
#include <stdio.h>
#include <string.h>
#include <wctype.h>
#include "winapi.h"

#define MODE_W 1920
#define MODE_H 1200
#define MODE_BPP 32
#define MODE_HZ 60

/* EnumDisplaySettingsA(device, mode, DEVMODEA *): ENUM_CURRENT_SETTINGS (-1), ENUM_REGISTRY_SETTINGS (-2)
   and index 0 give the one mode; index 1 and up: FALSE (end of the list). device: NULL or the primary
   "\\.\DISPLAY1". Fields are written only inside the caller's dmSize (+ dmDriverExtra untouched). */
API(USER32, EnumDisplaySettingsA, 3)
{
    uint32_t dev = ARG(0), mode = ARG(1), dm = ARG(2);
    if (dev && gstr(dev)[0] && strcasecmp(gstr(dev), "\\\\.\\DISPLAY1")) { set_last_error(87); return 0; }
    if (mode != 0xffffffffu && mode != 0xfffffffeu && mode != 0) return 0;
    uint32_t size = R16(dm + 36);
    if (size < 124) size = 124;         /* (DEVMODEA up to dmDisplayFrequency; Windows accepts the older sizes) */
    if (size > 156) size = 156;
    memset(gptr(dm), 0, 32);
    strcpy(gptr(dm), "DISPLAY");        /* dmDeviceName */
    W16(dm + 32, 0x0401);               /* dmSpecVersion */
    W16(dm + 34, 0);                    /* dmDriverVersion */
    W16(dm + 36, (uint16_t)size);
    memset(gptr(dm + 40), 0, size - 40);
    W32(dm + 40, 0x00040000u | 0x00080000u | 0x00100000u | 0x00200000u | 0x00400000u);   /* BPP, W, H, FLAGS, FREQ */
    W16(dm + 102, 0);                   /* dmLogPixels: (not in dmFields) */
    W32(dm + 104, MODE_BPP);
    W32(dm + 108, MODE_W);
    W32(dm + 112, MODE_H);
    W32(dm + 116, 0);                   /* dmDisplayFlags */
    W32(dm + 120, MODE_HZ);
    return 1;
}
API(USER32, EnumDisplaySettingsW, 3)
{
    uint32_t dev = ARG(0), mode = ARG(1), dm = ARG(2);
    char d[64];
    if (dev && gwstr(dev, d, sizeof d)[0] && strcasecmp(d, "\\\\.\\DISPLAY1")) { set_last_error(87); return 0; }
    if (mode != 0xffffffffu && mode != 0xfffffffeu && mode != 0) return 0;
    uint32_t size = R16(dm + 68);       /* DEVMODEW: 64-byte name, dmSize at 68 */
    if (size < 156) size = 156;
    if (size > 220) size = 220;
    memset(gptr(dm), 0, size);
    gwput(dm, "DISPLAY", 32);
    W16(dm + 64, 0x0401); W16(dm + 68, (uint16_t)size);
    W32(dm + 72, 0x00040000u | 0x00080000u | 0x00100000u | 0x00200000u | 0x00400000u);
    W32(dm + 136, MODE_BPP); W32(dm + 140, MODE_W); W32(dm + 144, MODE_H); W32(dm + 148, 0); W32(dm + 152, MODE_HZ);
    return 1;
}

/* GetKeyboardType(0 type, 1 subtype, 2 function keys): an IBM enhanced (101/102-key) keyboard, subtype 0,
   12 function keys; other values 0 */
API(USER32, GetKeyboardType, 1)
{
    switch (ARG(0)) {
    case 0: return 4;
    case 1: return 0;
    case 2: return 12;
    default: return 0;
    }
}

/* MessageBoxIndirectW(MSGBOXPARAMSW *): the runtime's MessageBoxW with the owner, text, caption and style.
   SIMPLIFIED: text/caption given as resource ids (hInstance set, value < 0x10000) are shown as "#id";
   the icon and help fields are ignored. */
API(USER32, MessageBoxIndirectW, 1)
{
    uint32_t p = ARG(0);
    uint32_t text = R32(p + 12), cap = R32(p + 16), tb = 0, cb = 0;
    if (text && text < 0x10000u) { char s[16]; snprintf(s, sizeof s, "#%u", text); tb = galloc(32); gwput(tb, s, 16); text = tb; }
    if (cap && cap < 0x10000u) { char s[16]; snprintf(s, sizeof s, "#%u", cap); cb = galloc(32); gwput(cb, s, 16); cap = cb; }
    uint32_t r = WA_CALL(c, w_USER32_MessageBoxW, R32(p + 4), text, cap, R32(p + 20));
    if (tb) gfree(tb);
    if (cb) gfree(cb);
    return r;
}

/* SHGetFolderPathA(hwnd, csidl, token, flags, path[MAX_PATH]): the runtime's SHGetFolderPathW (its special
   folders, mapped into the user folder by files.c), narrowed */
API(SHELL32, SHGetFolderPathA, 5)
{
    uint32_t w = galloc(2 * 260);
    W16(w, 0);
    uint32_t hr = WA_CALL(c, w_SHELL32_SHGetFolderPathW, ARG(0), ARG(1), ARG(2), ARG(3), w);
    char b[520];
    gwstr(w, b, sizeof b);
    gstrncpy(ARG(4), b, 260);
    gfree(w);
    return hr;
}

/* StrStrIW(haystack, needle): first case-insensitive match (towlower on UTF-16 units: BMP only), NULL if
   none or if either string is NULL or the needle is empty (as shlwapi) */
static uint32_t wlen(uint32_t s) { uint32_t n = 0; while (R16(s + 2 * n)) n++; return n; }
API(SHLWAPI, StrStrIW, 2)
{
    uint32_t h = ARG(0), nd = ARG(1);
    if (!h || !nd || !R16(nd)) return 0;
    uint32_t nl = wlen(nd);
    for (; R16(h); h += 2) {
        uint32_t i = 0;
        while (i < nl && R16(h + 2 * i) && towlower(R16(h + 2 * i)) == towlower(R16(nd + 2 * i))) i++;
        if (i == nl) return h;
    }
    return 0;
}

/* PathRemoveFileSpecW(path): removes the last component and its backslash ("C:\a\b.txt" -> "C:\a",
   "C:\a.txt" -> "C:\", "\\srv\share" -> "\\srv"), TRUE if anything was removed. Same walk as shlwapi's. */
API(SHLWAPI, PathRemoveFileSpecW, 1)
{
    uint32_t p = ARG(0);
    if (!p) return 0;
    uint32_t spec = p;
    if (R16(p) == '\\') spec = (p += 2);
    if (R16(p) == '\\') spec = (p += 2);
    while (R16(p)) {
        if (R16(p) == '\\') spec = p;
        else if (R16(p) == ':') {
            spec = (p += 2);
            if (R16(p) == '\\') spec += 2;
            if (!R16(p)) break;
        }
        p += 2;
    }
    if (R16(spec)) { W16(spec, 0); return 1; }
    return 0;
}
