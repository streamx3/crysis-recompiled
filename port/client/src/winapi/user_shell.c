/* user_shell.c: user32 / shell32 / shlwapi functions of the server path that AntiStatic's runtime lacks.
   Host code only. */
#include <stdio.h>
#include <string.h>
#include <wctype.h>
#include "winapi.h"


/* EnumDisplaySettingsA/W: in the client build they come from port/client/winapi (src/winapi_client/display.c:
   the host display's modes through the window layer). */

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
