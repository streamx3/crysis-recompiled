/*
 * crt_shims.c - the Windows functions a lifted C runtime DLL (Wine's msvcr80.dll,
 * built with mingw) needs from KERNEL32/NTDLL that pcrecomp's win32hle does not
 * provide (or provides only as a "not implemented" stub), written for the
 * runtime bake-off. Registered BEFORE win32hle's own tables (first match wins).
 *
 * Conventions: every shim is a win32hle shim (void(void), arguments via A32,
 * RET(eax, argc) pops stdcall arguments; the ntdll __wine_dbg_* functions are
 * __cdecl and pop nothing). Wide (W) functions convert UTF-16 to the 8-bit
 * strings win32hle's A functions take and call those through hle_call_guest on
 * their synthetic VA, so file and path behaviour stays win32hle's own.
 * SIMPLIFICATION markers say where an answer is narrower than Windows'.
 * No game code.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <wctype.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include "win32hle.h"

#define ERROR_FILE_NOT_FOUND       2u
#define ERROR_INVALID_PARAMETER    87u
#define ERROR_INSUFFICIENT_BUFFER  122u
#define ERROR_ENVVAR_NOT_FOUND     203u

int crt_winedbg;                         /* host option: show Wine's own err/fixme/warn lines */

/* ---------- helpers ---------- */
static uint32_t call_a(const char *name, int n, const uint32_t *args) {
    uint32_t va = hle_resolve(name);
    if (!va) hle_fatal("crt_shims: no shim %s to delegate to", name);
    return hle_call_guest(va, n, args);
}
static uint32_t wlen(uint32_t w) { uint32_t n = 0; if (!w) return 0; while (MEM16(w + 2 * n)) n++; return n; }
/* UTF-16 guest string -> 8-bit host string. SIMPLIFICATION: code points above
 * U+00FF become '?' (win32hle's A side is Windows-1252/Latin-1 throughout). */
static void w2a(uint32_t w, char *out, size_t cap) {
    size_t k = 0;
    if (w) for (uint32_t i = 0; k + 1 < cap; i++) {
        uint16_t c = MEM16(w + 2 * i);
        if (!c) break;
        out[k++] = c < 0x100 ? (char)c : '?';
    }
    out[k] = 0;
}
/* 8-bit -> UTF-16 into guest buffer of cap WCHARs (with terminator); returns length */
static uint32_t a2w(const char *s, uint32_t w, uint32_t cap) {
    uint32_t n = (uint32_t)strlen(s), i;
    if (!cap) return n;
    for (i = 0; i < n && i + 1 < cap; i++) MEM16(w + 2 * i) = (uint8_t)s[i];
    MEM16(w + 2 * i) = 0;
    return i;
}
/* a guest scratch copy of a narrowed wide string (for passing to an A shim) */
static uint32_t scratch_a(uint32_t w) {
    if (!w) return 0;
    char tmp[2048];
    w2a(w, tmp, sizeof tmp);
    return hle_scratch_copy(tmp, (uint32_t)strlen(tmp) + 1);
}

/* ---------- ntdll: Wine's debug channel interface (__cdecl) ---------- */
/* struct __wine_debug_channel { unsigned char flags; char name[15]; } */
/* A channel's flags start as ~0 (__WINE_DBCL_INIT, bit 7, set: not yet
 * resolved); Wine's ntdll resolves them from WINEDEBUG on first use and stores
 * them back in the channel, so the inlined TRACE_ON/WARN_ON tests are cheap
 * afterwards. Here: WINEDEBUG=-all (0) unless the host passes --winedbg
 * (fixme, err, warn: 0x07). */
static uint32_t chan_flags(uint32_t ch) {
    if (!ch) return 0;
    uint8_t f = MEM8(ch);
    if (f & 0x80u) { f = crt_winedbg ? 0x07u : 0u; MEM8(ch) = f; }
    return f;
}
static void n_wine_dbg_get_channel_flags(void) { RET(chan_flags(A32(0)), 0); }
static void n_wine_dbg_header(void) {          /* (cls, channel, function) -> length, or -1: do not print */
    static const char *cls[] = { "fixme", "err", "warn", "trace" };
    uint32_t c = A32(0), ch = A32(1), fn = A32(2);
    if (c > 3 || !(chan_flags(ch) & (1u << c))) RET(0xFFFFFFFFu, 0);
    fprintf(stderr, "[wine] %s:%.15s:%s ", cls[c], ch ? (const char *)hle_ptr(ch + 1) : "",
            fn ? (const char *)hle_ptr(fn) : "");
    RET(1, 0);
}
static void n_wine_dbg_output(void) {          /* (str) -> length */
    const char *s = ASTR(0);
    if (crt_winedbg && s) fputs(s, stderr);
    RET(s ? strlen(s) : 0, 0);
}
static void n_wine_dbg_strdup(void) {          /* (str) -> a copy valid for a while (Wine: a TEB ring buffer) */
    static uint32_t ring[32]; static int pos;
    const char *s = ASTR(0);
    if (!s) RET(0, 0);
    if (ring[pos]) hle_free(hle_ptr(ring[pos]));
    uint32_t n = (uint32_t)strlen(s) + 1;
    char *p = (char *)hle_alloc(n);
    memcpy(p, s, n);
    ring[pos] = hle_va(p);
    uint32_t r = ring[pos];
    pos = (pos + 1) % 32;
    RET(r, 0);
}

/* ---------- ntdll: bitmaps (RTL_BITMAP { ULONG SizeOfBitMap; ULONG *Buffer; }) ---------- */
static int bit_get(uint32_t bm, uint32_t i) { uint32_t buf = MEM32(bm + 4); return (MEM8(buf + i / 8) >> (i % 8)) & 1; }
static void n_RtlInitializeBitMap(void) {      /* (bm, buf, size) */
    MEM32(A32(0)) = A32(2); MEM32(A32(0) + 4) = A32(1); RETV(3);
}
static void n_RtlSetBits(void) {               /* (bm, start, count) */
    uint32_t bm = A32(0), s = A32(1), n = A32(2), buf = MEM32(bm + 4);
    for (uint32_t i = s; i < s + n && i < MEM32(bm); i++) MEM8(buf + i / 8) |= (uint8_t)(1u << (i % 8));
    RETV(3);
}
static void n_RtlAreBitsSet(void) {
    uint32_t bm = A32(0), s = A32(1), n = A32(2);
    if (s >= MEM32(bm) || n > MEM32(bm) - s || !n) RET(0, 3);
    for (uint32_t i = s; i < s + n; i++) if (!bit_get(bm, i)) RET(0, 3);
    RET(1, 3);
}
static void n_RtlAreBitsClear(void) {
    uint32_t bm = A32(0), s = A32(1), n = A32(2);
    if (s >= MEM32(bm) || n > MEM32(bm) - s || !n) RET(0, 3);
    for (uint32_t i = s; i < s + n; i++) if (bit_get(bm, i)) RET(0, 3);
    RET(1, 3);
}

/* ---------- ntdll: time ---------- */
#define EPOCH_DIFF_100NS 116444736000000000ull     /* 1601-01-01 to 1970-01-01 */
static uint64_t now_filetime(void) {
    struct timespec t; clock_gettime(CLOCK_REALTIME, &t);
    return (uint64_t)t.tv_sec * 10000000ull + (uint64_t)t.tv_nsec / 100u + EPOCH_DIFF_100NS;
}
static void n_NtQuerySystemTime(void) {        /* (&LARGE_INTEGER) -> NTSTATUS */
    uint64_t ft = now_filetime(); uint32_t p = A32(0);
    MEM32(p) = (uint32_t)ft; MEM32(p + 4) = (uint32_t)(ft >> 32);
    RET(0, 1);
}
static void n_RtlTimeToSecondsSince1970(void) {   /* (&LARGE_INTEGER, &secs) -> BOOLEAN */
    uint32_t p = A32(0);
    uint64_t t = (uint64_t)MEM32(p) | (uint64_t)MEM32(p + 4) << 32;
    if (t < EPOCH_DIFF_100NS) RET(0, 2);
    uint64_t s = (t - EPOCH_DIFF_100NS) / 10000000ull;
    if (s > 0xFFFFFFFFull) RET(0, 2);
    MEM32(A32(1)) = (uint32_t)s;
    RET(1, 2);
}

/* ---------- kernel32: pointers, critical sections ---------- */
/* Any bijection is a correct EncodePointer/DecodePointer pair; Windows XORs
 * with a per-process cookie and rotates. */
#define PTR_COOKIE 0x2B992DDFu
static uint32_t rotr(uint32_t v, int s) { return s ? (v >> s) | (v << (32 - s)) : v; }
static uint32_t rotl(uint32_t v, int s) { return s ? (v << s) | (v >> (32 - s)) : v; }
static void k_EncodePointer(void) { RET(rotr(A32(0) ^ PTR_COOKIE, PTR_COOKIE & 31), 1); }
static void k_DecodePointer(void) { RET(rotl(A32(0), PTR_COOKIE & 31) ^ PTR_COOKIE, 1); }
/* (cs, spin, flags) -> BOOL. State as win32hle's InitializeCriticalSection
 * keeps it (LockCount -1, owner 0), plus what Windows does with the debug
 * block: RTL_CRITICAL_SECTION_DEBUG (32 bytes: Type, CreatorBackTraceIndex,
 * CriticalSection, ProcessLocksList, EntryCount, ContentionCount, Flags,
 * CreatorBackTraceIndexHigh, SpareWORD; Wine's code writes a lock name into
 * DebugInfo->Spare[0] at +0x18) unless RTL_CRITICAL_SECTION_FLAG_NO_DEBUG_INFO
 * (0x01000000); otherwise DebugInfo is (void*)-1 as on Windows 8+. */
static void k_InitializeCriticalSectionEx(void) {
    uint32_t cs = A32(0), fl = A32(2);
    if (cs) {
        memset(hle_ptr(cs), 0, 24); MEM32(cs + 4) = 0xFFFFFFFFu; MEM32(cs + 20) = A32(1) & 0x00FFFFFFu;
        if (fl & 0x01000000u) MEM32(cs) = 0xFFFFFFFFu;
        else { uint32_t d = hle_va(hle_alloc(32)); MEM32(d + 8) = cs; MEM32(cs) = d; }
    }
    RET(1, 3);
}

/* ---------- kernel32: command line, environment, module names, version ---------- */
static void k_GetCommandLineW(void) {
    static uint32_t w;
    if (!w) {
        uint32_t a = call_a("GetCommandLineA", 0, NULL);
        const char *s = a ? (const char *)hle_ptr(a) : "";
        uint32_t n = (uint32_t)strlen(s) + 1;
        w = hle_va(hle_alloc(2 * n));
        a2w(s, w, n);
    }
    RET(w, 0);
}
/* The wide block is a fresh copy of the ANSI block each call (freed by FreeEnvironmentStringsW). */
static void k_GetEnvironmentStringsW(void) {
    uint32_t a = call_a("GetEnvironmentStringsA", 0, NULL);
    if (!a) RET(0, 0);
    uint32_t n = 0;
    while (MEM8(a + n)) n += (uint32_t)strlen((const char *)hle_ptr(a + n)) + 1;
    n++;
    uint8_t *w = (uint8_t *)hle_alloc(2 * n + 2);
    for (uint32_t i = 0; i < n; i++) ((uint16_t *)w)[i] = MEM8(a + i);
    RETP(w, 0);
}
static void k_FreeEnvironmentStringsW(void) { if (A32(0)) hle_free(APTR(0)); RET(1, 1); }
static void k_GetEnvironmentVariableW(void) {      /* (name, buf, n) */
    uint32_t mark = hle_scratch_mark();
    uint32_t nm = scratch_a(A32(0));
    uint32_t buf = hle_scratch(4096);
    uint32_t args[3] = { nm, buf, 4096 };
    uint32_t r = call_a("GetEnvironmentVariableA", 3, args);
    uint32_t out = r;
    if (r && r < 4096) {
        if (r + 1 > A32(2)) out = r + 1;
        else a2w((const char *)hle_ptr(buf), A32(1), A32(2));
    }
    hle_scratch_release(mark);
    if (!r) hle_set_last_error(ERROR_ENVVAR_NOT_FOUND);
    RET(out, 3);
}
static void k_SetEnvironmentVariableW(void) {      /* (name, value) */
    uint32_t mark = hle_scratch_mark();
    uint32_t args[2] = { scratch_a(A32(0)), scratch_a(A32(1)) };
    uint32_t r = call_a("SetEnvironmentVariableA", 2, args);
    hle_scratch_release(mark);
    RET(r, 2);
}
static void k_GetModuleFileNameW(void) {           /* (h, buf, n) */
    uint32_t mark = hle_scratch_mark();
    uint32_t buf = hle_scratch(1024);
    uint32_t args[3] = { A32(0), buf, 1024 };
    uint32_t r = call_a("GetModuleFileNameA", 3, args);
    uint32_t n = A32(2), out = 0;
    if (r && n) {
        const char *s = (const char *)hle_ptr(buf);
        uint32_t l = (uint32_t)strlen(s);
        a2w(s, A32(1), n);
        if (l + 1 > n) { out = n; hle_set_last_error(ERROR_INSUFFICIENT_BUFFER); } else out = l;
    }
    hle_scratch_release(mark);
    RET(out, 3);
}
static void k_GetModuleHandleW(void) {
    uint32_t mark = hle_scratch_mark();
    uint32_t args[1] = { scratch_a(A32(0)) };
    uint32_t r = call_a("GetModuleHandleA", 1, args);
    hle_scratch_release(mark);
    RET(r, 1);
}
static void k_LoadLibraryW(void) {
    uint32_t mark = hle_scratch_mark();
    uint32_t args[1] = { scratch_a(A32(0)) };
    uint32_t r = call_a("LoadLibraryA", 1, args);
    hle_scratch_release(mark);
    RET(r, 1);
}
static void k_GetVersionExW(void) {                /* OSVERSIONINFO(EX)W: the A answer, CSD widened */
    uint32_t v = A32(0);
    if (!v) RET(0, 1);
    uint32_t size = MEM32(v);
    uint32_t mark = hle_scratch_mark();
    uint32_t a = hle_scratch(256);
    MEM32(a) = 148;
    uint32_t args[1] = { a };
    uint32_t r = call_a("GetVersionExA", 1, args);
    for (int i = 1; i <= 4; i++) MEM32(v + 4 * i) = MEM32(a + 4 * i);
    a2w((const char *)hle_ptr(a + 20), v + 20, 128);
    if (size >= 284) {                              /* OSVERSIONINFOEXW tail: SP major/minor, suite, product type */
        MEM16(v + 276) = 3; MEM16(v + 278) = 0; MEM16(v + 280) = 0; MEM8(v + 282) = 1; MEM8(v + 283) = 0;
    }
    hle_scratch_release(mark);
    RET(r, 1);
}

/* ---------- kernel32: locales (English, United States only) ---------- */
/* SIMPLIFICATION: one locale exists, en-US (LCID 0x0409), plus the invariant
 * locale (0x007F, name ""). That is what win32hle's A locale functions answer. */
static uint32_t locale_lcid_of(const char *name) {
    if (!name || !name[0] || !strcasecmp(name, "!x-sys-default-locale")) return 0x0409u;   /* user default; "" = invariant handled by caller */
    if (!strcasecmp(name, "en-US") || !strcasecmp(name, "en")) return 0x0409u;
    return 0;
}
static void k_LocaleNameToLCID(void) {             /* (name, flags) */
    uint32_t w = A32(0);
    if (!w) RET(0x0409u, 2);                        /* LOCALE_NAME_USER_DEFAULT */
    char n[128]; w2a(w, n, sizeof n);
    if (!n[0]) RET(0x007Fu, 2);                     /* LOCALE_NAME_INVARIANT */
    uint32_t l = locale_lcid_of(n);
    if (!l) hle_set_last_error(ERROR_INVALID_PARAMETER);
    RET(l, 2);
}
static void k_LCIDToLocaleName(void) {             /* (lcid, buf, n, flags) */
    uint32_t lcid = A32(0) & 0xFFFFu;
    const char *nm = (lcid == 0x0409u || lcid == 0x0400u || lcid == 0x0800u || lcid == 0) ? "en-US" : lcid == 0x7Fu ? "" : NULL;
    if (!nm) { hle_set_last_error(ERROR_INVALID_PARAMETER); RET(0, 4); }
    uint32_t len = (uint32_t)strlen(nm) + 1;
    if (!A32(2)) RET(len, 4);
    if (A32(2) < len) { hle_set_last_error(ERROR_INSUFFICIENT_BUFFER); RET(0, 4); }
    a2w(nm, A32(1), A32(2));
    RET(len, 4);
}
static void k_GetUserDefaultLocaleName(void) {     /* (buf, n) */
    if (A32(1) < 6) { hle_set_last_error(ERROR_INSUFFICIENT_BUFFER); RET(0, 2); }
    a2w("en-US", A32(0), A32(1));
    RET(6, 2);
}
static void k_IsValidLocaleName(void) {
    char n[128]; w2a(A32(0), n, sizeof n);
    RET(!A32(0) || !n[0] || locale_lcid_of(n) ? 1u : 0u, 1);
}
/* GetLocaleInfoW(lcid, type, buf, n): win32hle's GetLocaleInfoA answer, widened.
 * LOCALE_SNAME (0x5C) and LOCALE_IDEFAULTANSICODEPAGE are answered here too. */
static uint32_t locale_info_w(uint32_t lcid, uint32_t type, uint32_t buf, uint32_t n) {
    uint32_t t = type & 0x0FFFFFFFu;
    char v[256];
    if (lcid == 0x7Fu) {                            /* invariant: the numbers a C program expects */
        if (t == 0x1004) snprintf(v, sizeof v, "0");        /* IDEFAULTANSICODEPAGE: none (CP_ACP) */
        else if (t == 0x5C) v[0] = 0;
        else goto en;
    } else if (t == 0x5C) snprintf(v, sizeof v, "en-US");    /* LOCALE_SNAME */
    else {
en:     ;
        uint32_t mark = hle_scratch_mark();
        uint32_t b = hle_scratch(256);
        uint32_t args[4] = { 0x0409u, type & ~0x20000000u, b, 256 };
        uint32_t r = call_a("GetLocaleInfoA", 4, args);
        if (!r) { hle_scratch_release(mark); return 0; }
        snprintf(v, sizeof v, "%s", (const char *)hle_ptr(b));
        hle_scratch_release(mark);
    }
    if (type & 0x20000000u) {                       /* LOCALE_RETURN_NUMBER: a DWORD (2 WCHARs) */
        if (n < 2) { hle_set_last_error(ERROR_INSUFFICIENT_BUFFER); return 0; }
        MEM32(buf) = (uint32_t)strtoul(v, NULL, 10);
        return 2;
    }
    uint32_t len = (uint32_t)strlen(v) + 1;
    if (!n) return len;
    if (n < len) { hle_set_last_error(ERROR_INSUFFICIENT_BUFFER); return 0; }
    a2w(v, buf, n);
    return len;
}
static void k_GetLocaleInfoW(void) {
    uint32_t r = locale_info_w(A32(0), A32(1), A32(2), A32(3));
    if (!r) hle_set_last_error(ERROR_INVALID_PARAMETER);
    RET(r, 4);
}
static void k_GetLocaleInfoEx(void) {              /* (name, type, buf, n) */
    char nm[128]; w2a(A32(0), nm, sizeof nm);
    uint32_t lcid = !A32(0) ? 0x0409u : !nm[0] ? 0x7Fu : locale_lcid_of(nm);
    if (!lcid) { hle_set_last_error(ERROR_INVALID_PARAMETER); RET(0, 4); }
    RET(locale_info_w(lcid, A32(1), A32(2), A32(3)), 4);
}
static void k_EnumSystemLocalesEx(void) {          /* (proc(name, flags, lparam), flags, lparam, reserved) */
    static uint32_t nm;
    if (!nm) { nm = hle_va(hle_alloc(16)); a2w("en-US", nm, 8); }
    uint32_t a[3] = { nm, 1u /* LOCALE_WINDOWS */, A32(2) };
    if (A32(0)) hle_call_guest(A32(0), 3, a);
    RET(1, 4);
}

/* Character types of UTF-16 code units (CT_CTYPE1/2/3). SIMPLIFICATION: exact
 * for U+0000..U+00FF (Latin-1, as Windows' tables give it); above that, glibc's
 * C.UTF-8 classification. */
#define C1_UPPER 0x001u
#define C1_LOWER 0x002u
#define C1_DIGIT 0x004u
#define C1_SPACE 0x008u
#define C1_PUNCT 0x010u
#define C1_CNTRL 0x020u
#define C1_BLANK 0x040u
#define C1_XDIGIT 0x080u
#define C1_ALPHA 0x100u
#define C1_DEFINED 0x200u
static uint16_t wctype1(uint16_t c) {
    uint16_t t = C1_DEFINED;
    if (c < 0x20 || (c >= 0x7F && c < 0xA0)) t |= C1_CNTRL;
    if (c == ' ' || c == '\t' || c == 0xA0) t |= C1_BLANK;
    if ((c >= 9 && c <= 13) || c == ' ' || c == 0xA0 || c == 0x85) t |= C1_SPACE;
    if (c >= '0' && c <= '9') return t | C1_DIGIT | C1_XDIGIT;
    if ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) t |= C1_XDIGIT;
    if (c < 0x100) {
        if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7)) return t | C1_UPPER | C1_ALPHA;
        if ((c >= 'a' && c <= 'z') || (c >= 0xDF && c != 0xF7) || c == 0xAA || c == 0xB5 || c == 0xBA) return t | C1_LOWER | C1_ALPHA;
        if ((c > 0x20 && c < 0x7F) || (c > 0xA0)) t |= C1_PUNCT;
        return t;
    }
    if (iswupper(c)) t |= C1_UPPER | C1_ALPHA;
    else if (iswlower(c)) t |= C1_LOWER | C1_ALPHA;
    else if (iswalpha(c)) t |= C1_ALPHA;
    else if (iswdigit(c)) t |= C1_DIGIT;
    else if (iswspace(c)) t |= C1_SPACE;
    else if (iswpunct(c)) t |= C1_PUNCT;
    return t;
}
static void k_GetStringTypeW(void) {               /* (type, src, n, out) */
    uint32_t type = A32(0), src = A32(1), out = A32(3);
    int n = (int)A32(2);
    if (!src || !out) { hle_set_last_error(ERROR_INVALID_PARAMETER); RET(0, 4); }
    if (n < 0) n = (int)wlen(src) + 1;
    for (int i = 0; i < n; i++) {
        uint16_t c = MEM16(src + 2 * i), v = 0;
        if (type == 1) v = wctype1(c);
        else if (type == 2) v = (c >= '0' && c <= '9') ? 3 : (wctype1(c) & C1_ALPHA) ? 1 : (wctype1(c) & C1_SPACE) ? 10 : 0;  /* C2_EUROPENUMBER/LEFTTORIGHT/WHITESPACE */
        else if (type == 4) v = (wctype1(c) & C1_ALPHA) ? 0x8000u : 0;                                                     /* C3_ALPHA */
        MEM16(out + 2 * i) = v;
    }
    RET(1, 4);
}
static uint16_t wlower(uint16_t c) { if (c < 0x80) return (c >= 'A' && c <= 'Z') ? c + 32 : c; return (uint16_t)towlower(c); }
static uint16_t wupper(uint16_t c) { if (c < 0x80) return (c >= 'a' && c <= 'z') ? c - 32 : c; if (c == 0xFF) return 0x178; if (c == 0xB5 || c == 0xDF) return c; return (uint16_t)towupper(c); }
/* LCMapStringW(lcid, flags, src, n, dst, dn): LCMAP_LOWERCASE/UPPERCASE map case;
 * LCMAP_SORTKEY: SIMPLIFICATION, the upper-cased code units big-endian plus a
 * terminating 0 byte (orders like a case-insensitive ordinal comparison). */
static void k_LCMapStringW(void) {
    uint32_t fl = A32(1), src = A32(2), dst = A32(4);
    int n = (int)A32(3), dn = (int)A32(5);
    if (!src) { hle_set_last_error(ERROR_INVALID_PARAMETER); RET(0, 6); }
    if (n < 0) n = (int)wlen(src) + 1;
    if (fl & 0x400u) {
        int need = 2 * n + 1;
        if (!dn) RET((uint32_t)need, 6);
        if (dn < need) { hle_set_last_error(ERROR_INSUFFICIENT_BUFFER); RET(0, 6); }
        for (int i = 0; i < n; i++) { uint16_t c = wupper(MEM16(src + 2 * i)); MEM8(dst + 2 * i) = (uint8_t)(c >> 8); MEM8(dst + 2 * i + 1) = (uint8_t)c; }
        MEM8(dst + 2 * n) = 0;
        RET((uint32_t)need, 6);
    }
    if (!dn) RET((uint32_t)n, 6);
    if (dn < n) { hle_set_last_error(ERROR_INSUFFICIENT_BUFFER); RET(0, 6); }
    for (int i = 0; i < n; i++) {
        uint16_t c = MEM16(src + 2 * i);
        MEM16(dst + 2 * i) = (fl & 0x100u) ? wlower(c) : (fl & 0x200u) ? wupper(c) : c;
    }
    RET((uint32_t)n, 6);
}
/* CompareStringW(lcid, flags, a, an, b, bn): 1 less, 2 equal, 3 greater.
 * SIMPLIFICATION: ordinal comparison (NORM_IGNORECASE honoured), not Windows' linguistic sort. */
static void k_CompareStringW(void) {
    uint32_t fl = A32(1), a = A32(2), b = A32(4);
    int an = (int)A32(3), bn = (int)A32(5);
    if (!a || !b) { hle_set_last_error(ERROR_INVALID_PARAMETER); RET(0, 6); }
    if (an < 0) an = (int)wlen(a);
    if (bn < 0) bn = (int)wlen(b);
    for (int i = 0; i < an && i < bn; i++) {
        uint16_t x = MEM16(a + 2 * i), y = MEM16(b + 2 * i);
        if (fl & 1u) x = wlower(x), y = wlower(y);
        if (x != y) RET(x < y ? 1u : 3u, 6);
    }
    RET(an < bn ? 1u : an > bn ? 3u : 2u, 6);
}

/* ---------- kernel32: files (W -> win32hle's A) ---------- */
static uint32_t w_to_a_call(const char *aname, int n, uint32_t wmask) {
    /* call aname with the same arguments, those in wmask (bit i) narrowed */
    uint32_t mark = hle_scratch_mark();
    uint32_t args[8];
    for (int i = 0; i < n; i++) args[i] = (wmask >> i & 1) ? scratch_a(A32(i)) : A32(i);
    uint32_t r = call_a(aname, n, args);
    hle_scratch_release(mark);
    return r;
}
static void k_CreateFileW(void)       { RET(w_to_a_call("CreateFileA", 7, 1u), 7); }
static void k_DeleteFileW(void)       { RET(w_to_a_call("DeleteFileA", 1, 1u), 1); }
static void k_GetFileAttributesW(void){ RET(w_to_a_call("GetFileAttributesA", 1, 1u), 1); }
static void k_SetFileAttributesW(void){ RET(w_to_a_call("SetFileAttributesA", 2, 1u), 2); }
static void k_CreateDirectoryW(void)  { RET(w_to_a_call("CreateDirectoryA", 2, 1u), 2); }
static void k_RemoveDirectoryW(void)  { RET(w_to_a_call("RemoveDirectoryA", 1, 1u), 1); }
static void k_MoveFileExW(void)       { RET(w_to_a_call("MoveFileExA", 3, 3u), 3); }
static void k_SetCurrentDirectoryW(void) { RET(w_to_a_call("SetCurrentDirectoryA", 1, 1u), 1); }
static void k_GetCurrentDirectoryW(void) {         /* (n, buf) */
    uint32_t mark = hle_scratch_mark();
    uint32_t b = hle_scratch(1024);
    uint32_t args[2] = { 1024, b };
    uint32_t r = call_a("GetCurrentDirectoryA", 2, args), out = r;
    if (r && r < 1024) out = r + 1 > A32(0) ? r + 1 : a2w((const char *)hle_ptr(b), A32(1), A32(0));
    hle_scratch_release(mark);
    RET(out, 2);
}
static void k_GetFullPathNameW(void) {             /* (name, n, buf, &filepart) */
    uint32_t mark = hle_scratch_mark();
    uint32_t b = hle_scratch(1024);
    uint32_t args[4] = { scratch_a(A32(0)), 1024, b, 0 };
    uint32_t r = call_a("GetFullPathNameA", 4, args), out = r;
    if (r && r < 1024) {
        const char *s = (const char *)hle_ptr(b);
        if (r + 1 > A32(1)) out = r + 1;
        else {
            out = a2w(s, A32(2), A32(1));
            if (A32(3)) {
                const char *p = s + strlen(s);
                while (p > s && p[-1] != '\\' && p[-1] != '/') p--;
                MEM32(A32(3)) = *p ? A32(2) + 2u * (uint32_t)(p - s) : 0;
            }
        }
    }
    hle_scratch_release(mark);
    RET(out, 4);
}
/* WIN32_FIND_DATAA (320 bytes) -> WIN32_FIND_DATAW (592 bytes) */
static void find_a_to_w(uint32_t a, uint32_t w) {
    memcpy(hle_ptr(w), hle_ptr(a), 44);
    a2w((const char *)hle_ptr(a + 44), w + 44, 260);
    a2w((const char *)hle_ptr(a + 44 + 260), w + 44 + 520, 14);
}
static void k_FindFirstFileW(void) {               /* (pattern, &dataW) */
    uint32_t mark = hle_scratch_mark();
    uint32_t fa = hle_scratch(320);
    uint32_t args[2] = { scratch_a(A32(0)), fa };
    uint32_t h = call_a("FindFirstFileA", 2, args);
    if (h != 0xFFFFFFFFu) find_a_to_w(fa, A32(1));
    hle_scratch_release(mark);
    RET(h, 2);
}
static void k_FindNextFileW(void) {
    uint32_t mark = hle_scratch_mark();
    uint32_t fa = hle_scratch(320);
    uint32_t args[2] = { A32(0), fa };
    uint32_t r = call_a("FindNextFileA", 2, args);
    if (r) find_a_to_w(fa, A32(1));
    hle_scratch_release(mark);
    RET(r, 2);
}
/* GetFileAttributesExW(name, GetFileExInfoStandard, &WIN32_FILE_ATTRIBUTE_DATA (36 bytes)) */
static void put_ft(uint32_t p, time_t s, long ns) {
    uint64_t ft = (uint64_t)s * 10000000ull + (uint64_t)ns / 100u + EPOCH_DIFF_100NS;
    MEM32(p) = (uint32_t)ft; MEM32(p + 4) = (uint32_t)(ft >> 32);
}
static void k_GetFileAttributesExW(void) {
    char g[1024], h[1024];
    struct stat st;
    w2a(A32(0), g, sizeof g);
    if (A32(1) != 0 || !hle_host_path(g, h, sizeof h) || stat(h, &st) != 0) { hle_set_last_error(ERROR_FILE_NOT_FOUND); RET(0, 3); }
    uint32_t d = A32(2);
    MEM32(d) = S_ISDIR(st.st_mode) ? 0x10u : (st.st_mode & S_IWUSR) ? 0x80u : 0x01u;   /* DIRECTORY / NORMAL / READONLY */
    put_ft(d + 4, st.st_ctim.tv_sec, st.st_ctim.tv_nsec);
    put_ft(d + 12, st.st_atim.tv_sec, st.st_atim.tv_nsec);
    put_ft(d + 20, st.st_mtim.tv_sec, st.st_mtim.tv_nsec);
    MEM32(d + 28) = (uint32_t)((uint64_t)st.st_size >> 32);
    MEM32(d + 32) = (uint32_t)st.st_size;
    RET(1, 3);
}
static void k_GetFileSizeEx(void) {                /* (h, &LARGE_INTEGER) */
    int fd = hle_file_fd(A32(0));
    struct stat st;
    if (fd < 0 || fstat(fd, &st) != 0) { hle_set_last_error(6u); RET(0, 2); }   /* ERROR_INVALID_HANDLE */
    MEM32(A32(1)) = (uint32_t)st.st_size; MEM32(A32(1) + 4) = (uint32_t)((uint64_t)st.st_size >> 32);
    RET(1, 2);
}

/* ---------- the TEB fields Wine's code reads directly ----------
 * Wine's headers inline GetProcessHeap (TEB+0x30 -> PEB, PEB+0x18 ProcessHeap),
 * GetCurrentProcessId/ThreadId (TEB+0x20/+0x24) and GetLastError/SetLastError
 * (TEB+0x34) as fs: reads; win32hle's simulated TIB has none of them (0).
 * crt_teb_fill completes this thread's TIB; call it holding the machine.
 * SIMPLIFICATION: TEB+0x34 is not kept in step with win32hle's own last-error
 * variable (hle_set_last_error): an error a shim sets is not seen by Wine's
 * inlined GetLastError, and the reverse. */
static uint32_t g_peb;
void crt_teb_fill(void) {
    uint32_t teb = g_fs_base;
    if (!g_peb) {
        g_peb = hle_va(hle_alloc(0x1000));
        MEM32(g_peb + 0x18) = call_a("GetProcessHeap", 0, NULL);
        MEM32(g_peb + 0x08) = 0x00400000u;                     /* ImageBaseAddress: the host's pseudo exe */
    }
    MEM32(teb + 0x30) = g_peb;
    MEM32(teb + 0x20) = call_a("GetCurrentProcessId", 0, NULL);
    MEM32(teb + 0x24) = call_a("GetCurrentThreadId", 0, NULL);
}

/* ---------- kernel32: threads ----------
 * win32hle's CreateThread (kernel32_crt.c) starts the guest routine at once
 * through hle_call_guest, so the new thread's TIB never gets the fields above.
 * This one does the same and fills the TIB first. The handle object has the
 * same layout as kernel32_crt.c's struct thread_arg, so win32hle's
 * ResumeThread, GetExitCodeThread and waits (hle_thread_done) work on it;
 * ExitThread is replaced too, to mark this struct done. */
#include <pthread.h>
struct thread_arg { uint32_t start, param, tid; volatile int suspend, done; uint32_t code; };   /* = kernel32_crt.c */
static __thread struct thread_arg *t_me;
static void *crt_thread_main(void *p) {
    struct thread_arg *a = (struct thread_arg *)p;
    hle_thread_id_adopt(a->tid);
    while (a->suspend > 0) usleep(1000);
    t_me = a;
    mach_enter();
    crt_teb_fill();
    uint32_t args[1] = { a->param };
    a->code = hle_call_guest(a->start, 1, args);
    mach_leave();
    a->done = 1;
    return NULL;
}
static void k_CreateThread(void) {                 /* (sa, stack, start, param, flags, &tid) */
    struct thread_arg *a = (struct thread_arg *)calloc(1, sizeof *a);
    a->start = A32(2); a->param = A32(3); a->suspend = (A32(4) & 4) != 0;
    a->tid = hle_thread_id_new();
    uint32_t h = hle_handle_alloc(HLE_H_THREAD, a);
    pthread_t t;
    if (!h || pthread_create(&t, NULL, crt_thread_main, a) != 0) { if (h) hle_handle_close(h); free(a); RET(0, 6); }
    pthread_detach(t);
    if (A32(5)) MEM32(A32(5)) = a->tid;
    RET(h, 6);
}
static void k_ExitThread(void) {
    if (t_me) t_me->code = A32(0), t_me->done = 1;
    hle_block_begin();       /* the machine goes with it, as in win32hle's ExitThread */
    pthread_exit(NULL);
}

/* ---------- kernel32: IsBadStringPtrA/W(ptr, max): TRUE when any byte up to the
 * terminator (or max characters) cannot be read ---------- */
static int bad_str(uint32_t p, uint32_t max, int w) {
    if (!max) return 0;
    if (!p) return 1;
    for (uint32_t i = 0; i < max; i++) {
        uint32_t a = p + i * (w ? 2u : 1u);
        if (!hle_vm_readable(a, w ? 2u : 1u)) return 1;
        if (w ? MEM16(a) == 0 : MEM8(a) == 0) return 0;
    }
    return 0;
}
static void k_IsBadStringPtrA(void) { RET(bad_str(A32(0), A32(1), 0), 2); }
static void k_IsBadStringPtrW(void) { RET(bad_str(A32(0), A32(1), 1), 2); }

const win32hle_shim crt_shims[] = {
    { "IsBadStringPtrA",              k_IsBadStringPtrA },
    { "IsBadStringPtrW",              k_IsBadStringPtrW },
    { "CreateThread",                 k_CreateThread },
    { "ExitThread",                   k_ExitThread },
    { "__wine_dbg_get_channel_flags", n_wine_dbg_get_channel_flags },
    { "__wine_dbg_header",            n_wine_dbg_header },
    { "__wine_dbg_output",            n_wine_dbg_output },
    { "__wine_dbg_strdup",            n_wine_dbg_strdup },
    { "RtlInitializeBitMap",          n_RtlInitializeBitMap },
    { "RtlSetBits",                   n_RtlSetBits },
    { "RtlAreBitsSet",                n_RtlAreBitsSet },
    { "RtlAreBitsClear",              n_RtlAreBitsClear },
    { "NtQuerySystemTime",            n_NtQuerySystemTime },
    { "RtlTimeToSecondsSince1970",    n_RtlTimeToSecondsSince1970 },
    { "EncodePointer",                k_EncodePointer },
    { "DecodePointer",                k_DecodePointer },
    { "InitializeCriticalSectionEx",  k_InitializeCriticalSectionEx },
    { "GetCommandLineW",              k_GetCommandLineW },
    { "GetEnvironmentStringsW",       k_GetEnvironmentStringsW },
    { "FreeEnvironmentStringsW",      k_FreeEnvironmentStringsW },
    { "GetEnvironmentVariableW",      k_GetEnvironmentVariableW },
    { "SetEnvironmentVariableW",      k_SetEnvironmentVariableW },
    { "GetModuleFileNameW",           k_GetModuleFileNameW },
    { "GetModuleHandleW",             k_GetModuleHandleW },
    { "LoadLibraryW",                 k_LoadLibraryW },
    { "GetVersionExW",                k_GetVersionExW },
    { "LocaleNameToLCID",             k_LocaleNameToLCID },
    { "LCIDToLocaleName",             k_LCIDToLocaleName },
    { "GetUserDefaultLocaleName",     k_GetUserDefaultLocaleName },
    { "IsValidLocaleName",            k_IsValidLocaleName },
    { "GetLocaleInfoW",               k_GetLocaleInfoW },
    { "GetLocaleInfoEx",              k_GetLocaleInfoEx },
    { "EnumSystemLocalesEx",          k_EnumSystemLocalesEx },
    { "GetStringTypeW",               k_GetStringTypeW },
    { "LCMapStringW",                 k_LCMapStringW },
    { "CompareStringW",               k_CompareStringW },
    { "CreateFileW",                  k_CreateFileW },
    { "DeleteFileW",                  k_DeleteFileW },
    { "GetFileAttributesW",           k_GetFileAttributesW },
    { "SetFileAttributesW",           k_SetFileAttributesW },
    { "CreateDirectoryW",             k_CreateDirectoryW },
    { "RemoveDirectoryW",             k_RemoveDirectoryW },
    { "MoveFileExW",                  k_MoveFileExW },
    { "SetCurrentDirectoryW",         k_SetCurrentDirectoryW },
    { "GetCurrentDirectoryW",         k_GetCurrentDirectoryW },
    { "GetFullPathNameW",             k_GetFullPathNameW },
    { "FindFirstFileW",               k_FindFirstFileW },
    { "FindNextFileW",                k_FindNextFileW },
    { "GetFileAttributesExW",         k_GetFileAttributesExW },
    { "GetFileSizeEx",                k_GetFileSizeEx },
    { 0, 0 }
};
