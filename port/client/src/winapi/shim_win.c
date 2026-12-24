/* shim_win.c (taken over from bakeoff/antistatic/crt/src/port, reviewed and finished here): Windows (kernel32/ntdll) functions that Wine's msvcr80.dll imports and AntiStatic's
   runtime (d25ba47) does not provide, written as the lifted CRT reached them.
   Conventions of the runtime: API(DLL, Name, nargs) = stdcall (nargs dwords popped), API_CDECL = caller
   pops; ARG(n) reads the n-th stack argument; guest pointers are host pointers (identity mapping).
   Every simplification against real Windows is marked SIMPLIFIED. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include <strings.h>
#include "runtime.h"
#include "funcs.h"

/* runtime functions reused (not imported by msvcr80, so not declared in funcs.h) */
void w_KERNEL32_RtlUnwind(CPU *c);

/* call a runtime stdcall function whose arguments are the first `target` of ours (we take `own`):
   the return address is moved up so the callee pops exactly our own arguments */
/* run a runtime stdcall stand-in from host C with the given arguments on a scratch area of the guest
   stack below the current frame; returns its eax and leaves the caller's registers as they were */
static uint32_t host_stdcall(CPU *c, void (*fn)(CPU *), int n, const uint32_t *a)
{
    uint32_t keep_esp = c->esp, keep_ret = c->ret, keep_eax = c->eax;
    uint32_t e = (c->esp - 256) & ~3u;
    for (int i = n - 1; i >= 0; i--) { e -= 4; W32(e, a[i]); }
    e -= 4;
    W32(e, 0);
    c->esp = e;
    fn(c);
    uint32_t r = c->eax;
    c->esp = keep_esp; c->ret = keep_ret; c->eax = keep_eax;
    return r;
}

static void fwd(CPU *c, void (*fn)(CPU *), int own, int target)
{
    uint32_t ret = R32(c->esp), ne = c->esp + 4u * (uint32_t)(own - target);
    for (int i = target - 1; i >= 0; i--)
        W32(ne + 4 + 4 * i, R32(c->esp + 4 + 4 * i));
    W32(ne, ret);
    c->esp = ne;
    fn(c);
}

/* ---------------------------------------------------------------- Wine debug channels (ntdll, cdecl)
   struct __wine_debug_channel { unsigned char flags; char name[15]; }; flag bits: 0 FIXME, 1 ERR,
   2 WARN, 3 TRACE, 7 INIT (not yet looked up). SIMPLIFIED: no WINEDEBUG parsing: every channel gets
   Wine's default (fixme + err on); output goes to the runtime log. */
static unsigned channel_flags(uint32_t ch)
{
    uint8_t f = R8(ch);
    if (f & 0x80) {
        f = 0x03;
        W8(ch, f);
    }
    return f;
}
API_CDECL(NTDLL, __wine_dbg_get_channel_flags) { return channel_flags(ARG(0)); }
API_CDECL(NTDLL, __wine_dbg_header)
{
    static const char *const cls[] = {"fixme", "err", "warn", "trace"};
    uint32_t k = ARG(0), ch = ARG(1), fn = ARG(2);
    if (k > 3 || !(channel_flags(ch) & (1u << k)))
        return (uint32_t)-1;
    char name[16];
    memcpy(name, gptr(ch + 1), 15);
    name[15] = 0;
    logmsg(LOG_ALWAYS, "wine %s:%s:%s ", cls[k], name, fn ? (const char *)gptr(fn) : "");
    return 1;
}
API_CDECL(NTDLL, __wine_dbg_output)
{
    const char *s = gptr(ARG(0));
    logmsg(LOG_ALWAYS, "wine> %s", s);
    return (uint32_t)strlen(s);
}
/* returns a copy that stays valid: SIMPLIFIED: Wine reuses a per-thread ring buffer; here a ring of
   32 guest blocks, freed when reused */
API_CDECL(NTDLL, __wine_dbg_strdup)
{
    static uint32_t ring[32];
    static unsigned n;
    unsigned i = __atomic_fetch_add(&n, 1, __ATOMIC_RELAXED) & 31;
    uint32_t old = __atomic_exchange_n(&ring[i], gstrdup(gptr(ARG(0))), __ATOMIC_ACQ_REL);
    if (old)
        gfree(old);
    return ring[i];
}

/* ---------------------------------------------------------------- pointers, critical sections */
/* Windows (ntdll RtlEncodePointer): rotate right by (cookie & 31) of (p ^ cookie), with a per-process
   cookie; DecodePointer is the inverse. The cookie is made once from the host clock and pid (taken over
   from the CRT trial's identity encoding, finished here). */
static uint32_t ptr_cookie(void)
{
    static uint32_t ck;
    uint32_t v = __atomic_load_n(&ck, __ATOMIC_ACQUIRE);
    if (!v) {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        v = (uint32_t)(t.tv_nsec ^ (t.tv_sec << 7) ^ ((uint32_t)getpid() << 16)) | 1u;
        uint32_t z = 0;
        if (!__atomic_compare_exchange_n(&ck, &z, v, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            v = z;
    }
    return v;
}
static uint32_t rotr32(uint32_t v, unsigned n) { n &= 31; return n ? (v >> n) | (v << (32 - n)) : v; }
static uint32_t rotl32(uint32_t v, unsigned n) { n &= 31; return n ? (v << n) | (v >> (32 - n)) : v; }
uint32_t wa_encode_pointer(uint32_t p) { uint32_t k = ptr_cookie(); return rotr32(p ^ k, k & 31); }
uint32_t wa_decode_pointer(uint32_t p) { uint32_t k = ptr_cookie(); return rotl32(p, k & 31) ^ k; }
/* (<PORT>_EXIT_TRACE=1, a diagnostic: the calls made while the process exits, with the caller, kernel32.c) */
extern int exit_trace_on(void);
API(KERNEL32, EncodePointer, 1)
{
    uint32_t r = wa_encode_pointer(ARG(0));
    if (exit_trace_on())
        LOG(LOG_ALWAYS, "exit trace: EncodePointer(%08x) from %08x -> %08x", ARG(0), R32(c->esp), r);
    return r;
}
API(KERNEL32, DecodePointer, 1)
{
    uint32_t r = wa_decode_pointer(ARG(0));
    if (exit_trace_on())
        LOG(LOG_ALWAYS, "exit trace: DecodePointer(%08x) from %08x -> %08x", ARG(0), R32(c->esp), r);
    return r;
}
API(NTDLL, RtlEncodePointer, 1) { return wa_encode_pointer(ARG(0)); }
API(NTDLL, RtlDecodePointer, 1) { return wa_decode_pointer(ARG(0)); }
/* the system variants use a fixed (boot-time) cookie on Windows; the process cookie is used here too */
API(KERNEL32, EncodeSystemPointer, 1) { return wa_encode_pointer(ARG(0)); }
API(KERNEL32, DecodeSystemPointer, 1) { return wa_decode_pointer(ARG(0)); }
/* (cs, spin count, flags): the spin count has no effect on the runtime's pthread mutexes. With
   RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO (0x10000000, which Wine's CRT passes and then writes
   cs->DebugInfo->Spare[0]) Windows gives the section a RTL_CRITICAL_SECTION_DEBUG: one is allocated
   here (0x20 bytes, zeroed, CriticalSection back-pointer set). SIMPLIFIED: never freed. */
void w_KERNEL32_InitializeCriticalSectionEx(CPU *c)
{
    uint32_t cs = ARG(0), flags = ARG(2);
    rt_enter();                         /* (host code outside the API macro: runtime.h "process stop") */
    fwd(c, w_KERNEL32_InitializeCriticalSection, 3, 1);
    if (flags & 0x10000000u) {
        uint32_t dbg = galloc(0x20);
        memset(gptr(dbg), 0, 0x20);
        W32(dbg + 4, cs);
        W32(cs, dbg);
    }
    c->eax = 1;
    rt_leave();
}
/* same function as kernel32's (Wine's kernel32 forwards to it) */
void w_NTDLL_RtlUnwind(CPU *c) { w_KERNEL32_RtlUnwind(c); }

/* ---------------------------------------------------------------- locale names (Vista+ API)
   SIMPLIFIED: the runtime's locale is US English only (kernel32x.c: GetUserDefaultLCID 0x409); these
   know "en-US" (0x409, also for "en", NULL = user default, "!x-sys-default-locale") and the invariant
   locale "" (0x7f). Any other name fails with ERROR_INVALID_PARAMETER, as an unknown name does. */
static uint32_t name_to_lcid(uint32_t wname)
{
    if (!wname)
        return 0x409;
    char n[96];
    gwstr(wname, n, sizeof n);
    if (!n[0])
        return 0x7f;
    if (!strcasecmp(n, "en-US") || !strcasecmp(n, "en") || !strcmp(n, "!x-sys-default-locale"))
        return 0x409;
    return 0;
}
static const char *lcid_to_name(uint32_t lcid)
{
    if (lcid == 0x409 || lcid == 0x400 || lcid == 0x800 || lcid == 0)
        return "en-US";
    if (lcid == 0x7f)
        return "";
    return NULL;
}
static uint32_t put_wname(uint32_t buf, uint32_t len, const char *s)
{
    uint32_t n = (uint32_t)strlen(s) + 1;
    if (!len)
        return n;
    if (len < n) { set_last_error(122); return 0; }      /* ERROR_INSUFFICIENT_BUFFER */
    gwput(buf, s, len);
    return n;
}
API(KERNEL32, GetUserDefaultLocaleName, 2) { return put_wname(ARG(0), ARG(1), "en-US"); }
API(KERNEL32, LocaleNameToLCID, 2)
{
    uint32_t l = name_to_lcid(ARG(0));
    if (!l) set_last_error(87);
    return l;
}
API(KERNEL32, LCIDToLocaleName, 4)
{
    const char *s = lcid_to_name(ARG(0));
    if (!s) { set_last_error(87); return 0; }
    return put_wname(ARG(1), ARG(2), s);
}
API(KERNEL32, IsValidLocaleName, 1) { return name_to_lcid(ARG(0)) != 0; }
/* (name, type, buf, len): LOCALE_SNAME (0x5c) answered here; LOCALE_RETURN_NUMBER (0x20000000), which the
   runtime's GetLocaleInfoW ignores, gives the number as a DWORD (2 WCHARs); everything else is the runtime's
   GetLocaleInfoW (US English values whatever the lcid). */
void w_KERNEL32_GetLocaleInfoW(CPU *c);
API(KERNEL32, GetLocaleInfoEx, 4)
{
    uint32_t lcid = name_to_lcid(ARG(0)), type = ARG(1), buf = ARG(2), len = ARG(3);
    if (!lcid) { set_last_error(87); return 0; }
    if ((type & 0xffff) == 0x5c)
        return put_wname(buf, len, lcid_to_name(lcid));
    /* ask the runtime's GetLocaleInfoW for the string, through a scratch guest buffer */
    uint32_t tmp = galloc(512 * 2);
    uint32_t a[4] = {lcid, type & ~0x20000000u, tmp, 512};
    uint32_t r = host_stdcall(c, w_KERNEL32_GetLocaleInfoW, 4, a);
    uint32_t out;
    if (type & 0x20000000u) {
        char s[64];
        gwstr(tmp, s, sizeof s);
        /* only numeric values can be returned as numbers (fixed here: the trial's version turned
           "English" into 0); anything else is ERROR_INVALID_FLAGS, as Windows */
        if (!r || !s[0] || strspn(s, "0123456789") != strlen(s)) { gfree(tmp); set_last_error(1004); return 0; }
        if (len && len < 2) { gfree(tmp); set_last_error(122); return 0; }
        if (len) W32(buf, (uint32_t)strtoul(s, NULL, 10));
        out = 2;
    } else {
        char s[1024];
        gwstr(tmp, s, sizeof s);
        out = r ? put_wname(buf, len, s) : 0;
    }
    gfree(tmp);
    return out;
}
/* (proc, flags, lparam, reserved): proc(L"en-US", flags, lparam), stdcall, the only locale there is */
API(KERNEL32, EnumSystemLocalesEx, 4)
{
    uint32_t s = galloc(16);
    gwput(s, "en-US", 8);
    guest_call(c, ARG(0), 3, s, ARG(1), ARG(2));
    gfree(s);
    return 1;
}

/* ---------------------------------------------------------------- pointer probes
   Windows walks the string (up to max chars or its terminator) under an exception handler and answers
   TRUE if any byte cannot be read. Here each chunk is probed with process_vm_readv on our own pid,
   which fails with EFAULT on unmapped/unreadable memory instead of faulting (finished: the trial's
   version only refused the first 64 KB). max 0 -> FALSE, as Windows. */
#include <sys/uio.h>
static int readable(uint32_t a, size_t n, void *out)
{
    struct iovec l = {out, n}, r = {(void *)(uintptr_t)a, n};
    return process_vm_readv(getpid(), &l, 1, &r, 1, 0) == (ssize_t)n;
}
static uint32_t bad_string(uint32_t p, uint32_t max, int wide)
{
    if (!max)
        return 0;
    if (p < 0x10000u)
        return 1;
    uint64_t left = (uint64_t)max * (wide ? 2 : 1);
    uint8_t buf[256];
    while (left) {
        size_t n = left < sizeof buf ? (size_t)left : sizeof buf;
        uint32_t page_left = 0x1000u - (p & 0xfffu);
        if (n > page_left) n = page_left;
        if (!readable(p, n, buf))
            return 1;
        for (size_t i = 0; i + (wide ? 1 : 0) < n; i += wide ? 2 : 1)
            if (buf[i] == 0 && (!wide || buf[i + 1] == 0))
                return 0;
        p += (uint32_t)n;
        left -= n;
    }
    return 0;
}
API(KERNEL32, IsBadStringPtrA, 2) { return bad_string(ARG(0), ARG(1), 0); }
API(KERNEL32, IsBadStringPtrW, 2) { return bad_string(ARG(0), ARG(1), 1); }
/* IsBadReadPtr / IsBadWritePtr are in the runtime already (not replaced) */

/* ---------------------------------------------------------------- time (ntdll) */
static uint64_t filetime_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return (uint64_t)t.tv_sec * 10000000u + (uint64_t)t.tv_nsec / 100u + 116444736000000000ull;
}
API(NTDLL, NtQuerySystemTime, 1) { W64(ARG(0), filetime_now()); return 0; }   /* STATUS_SUCCESS */
API(NTDLL, RtlTimeToSecondsSince1970, 2)
{
    uint64_t t = R64(ARG(0)) / 10000000u;
    if (t < 11644473600ull || t - 11644473600ull > 0xffffffffull)
        return 0;
    W32(ARG(1), (uint32_t)(t - 11644473600ull));
    return 1;
}

/* ---------------------------------------------------------------- bitmaps (ntdll)
   RTL_BITMAP { ULONG SizeOfBitMap; PULONG Buffer; }: bit i is bit (i & 7) of byte i >> 3 */
API(NTDLL, RtlInitializeBitMap, 3) { W32(ARG(0), ARG(2)); W32(ARG(0) + 4, ARG(1)); return 0; }
static int bit_get(uint32_t bm, uint32_t i) { return (R8(R32(bm + 4) + (i >> 3)) >> (i & 7)) & 1; }
API(NTDLL, RtlSetBits, 3)
{
    uint32_t bm = ARG(0), s = ARG(1), n = ARG(2), size = R32(bm), buf = R32(bm + 4);
    if (s > size || n > size - s)
        return 0;                       /* (Windows: undefined; nothing written here) */
    for (uint32_t i = s; i < s + n; i++)
        W8(buf + (i >> 3), R8(buf + (i >> 3)) | (1u << (i & 7)));
    return 0;
}
static uint32_t bits_all(CPU *c, int want)
{
    uint32_t bm = ARG(0), s = ARG(1), n = ARG(2), size = R32(bm);
    if (!n || s > size || n > size - s)
        return 0;
    for (uint32_t i = s; i < s + n; i++)
        if (bit_get(bm, i) != want)
            return 0;
    return 1;
}
API(NTDLL, RtlAreBitsSet, 3) { return bits_all(c, 1); }
API(NTDLL, RtlAreBitsClear, 3) { return bits_all(c, 0); }

/* ---------------------------------------------------------------- environment */
/* Windows exports the same function under both names; the runtime only has GetEnvironmentStrings */
void w_KERNEL32_GetEnvironmentStrings(CPU *c);
void w_KERNEL32_GetEnvironmentStringsA(CPU *c) { w_KERNEL32_GetEnvironmentStrings(c); }
