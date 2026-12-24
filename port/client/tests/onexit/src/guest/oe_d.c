/* oe_d.dll: the guest DLL of the __dllonexit tests (port/client/exitfix/tests/onexit). Written for these tests; no game
   code, no Microsoft or Wine source. It keeps its own atexit table the way a DLL built with Visual C++ 2005 does, as
   read in CrySystem.dll's start-up code (port/client/exitfix REPORT, "the VC8 pattern"):
   - at DLL_PROCESS_ATTACH: a block of 32 entries from msvcr80's _malloc_crt; start = end = the block, both kept
     encoded (_encode_pointer);
   - a registration (dll_onexit): _lock(8); decode start and end; __dllonexit(encoded function, &start, &end); keep
     the start and end it gives back, encoded; _unlock(8);
   - at DLL_PROCESS_DETACH: decode start and end ONCE, walk from the end to the start calling each entry that is not
     NULL and not _encoded_null(), then free(start) and set both to _encoded_null().
   The test modes (oe_setup, called by oe.exe) fill the table and pick which walked function registers another one.
   Results are printed by the walk; the last line of a good run is "WALK DONE ...". */
#include "common.h"   /* (a copy of port/client-runtime/tests/rt/src/guest/common.h) */

typedef void (__cdecl *PVFV)(void);
__declspec(dllimport) PVFV __cdecl __dllonexit(PVFV f, PVFV **pbegin, PVFV **pend);
__declspec(dllimport) void *__cdecl _malloc_crt(unsigned n);
__declspec(dllimport) void __cdecl free(void *p);
__declspec(dllimport) unsigned __cdecl _msize(void *p);
__declspec(dllimport) void *__cdecl _encode_pointer(void *p);
__declspec(dllimport) void *__cdecl _decode_pointer(void *p);
__declspec(dllimport) void *__cdecl _encoded_null(void);
__declspec(dllimport) void __cdecl _lock(int n);
__declspec(dllimport) void __cdecl _unlock(int n);
__declspec(dllimport) int __cdecl _set_sbh_threshold(unsigned n);
/* _get_heap_handle: declared by the MinGW headers (intptr_t) */

volatile LONG g_checks, g_failed;
static void *enc_begin, *enc_end;       /* the table's start and end, encoded (as VC8 keeps __onexitbegin/__onexitend) */

/* what the walk saw */
#define MAXREC 4096
static unsigned char rec[MAXREC];
static unsigned nrec, extra_called, trigger_at, trigger_done, mode_lifo, nreg_expected;
static unsigned char seq[MAXREC];       /* the registration order of the LIFO mode */
static unsigned reg_before_cap, reg_before_count, reg_moved, reg_inside_ok;
static void *reg_before_begin, *reg_after_begin;

static PVFV dll_onexit(PVFV f)
{
    PVFV *b, *e, r;
    _lock(8);
    b = (PVFV *)_decode_pointer(enc_begin);
    e = (PVFV *)_decode_pointer(enc_end);
    r = __dllonexit((PVFV)_encode_pointer((void *)f), &b, &e);
    enc_begin = _encode_pointer(b);
    enc_end = _encode_pointer(e);
    _unlock(8);
    return r ? f : 0;
}
/* the bytes a table may use from its start: _msize for a block of msvcrt's main heap; for a block of Wine msvcrt's
   small-block heap (not a block start of the main heap), from p to the end of the block whose start Wine keeps in the
   word below p (Wine's _msize gives that whole block's size, 4..20 bytes more than p has) */
static unsigned usable(void *p)
{
    if (HeapValidate((HANDLE)_get_heap_handle(), 0, p)) return _msize(p);
    return _msize(p) - (unsigned)((char *)p - (char *)((void **)p)[-1]);
}
static PVFV *tbl_begin(void) { return (PVFV *)_decode_pointer(enc_begin); }
static PVFV *tbl_end(void) { return (PVFV *)_decode_pointer(enc_end); }

static void extra(void) { extra_called++; }
/* sixteen distinct functions; each records its number; the one the walk reaches as trigger_at registers `extra` */
static void hit(unsigned k)
{
    if (nrec < MAXREC) rec[nrec] = (unsigned char)k;
    nrec++;
    if (trigger_at && nrec == trigger_at && !trigger_done) {
        PVFV *b = tbl_begin(), *e = tbl_end();
        trigger_done = 1;
        reg_before_begin = b;
        reg_before_count = (unsigned)(e - b);
        reg_before_cap = usable(b) / 4;
        reg_inside_ok = dll_onexit(extra) == extra;
        reg_after_begin = tbl_begin();
        reg_moved = reg_after_begin != reg_before_begin;
    }
}
#define F(k) static void f##k(void) { hit(k); }
F(0) F(1) F(2) F(3) F(4) F(5) F(6) F(7) F(8) F(9) F(10) F(11) F(12) F(13) F(14) F(15)
static const PVFV fns[16] = {f0, f1, f2, f3, f4, f5, f6, f7, f8, f9, f10, f11, f12, f13, f14, f15};

/* mode "walk N T": N registrations of f(i % 16); the T-th function the walk calls registers `extra` (T = 1: the
   first one called, the last registered). mode "lifo N": N registrations in a pseudo-random order of the sixteen,
   checking at every registration that the block moves only when it is full, and the growth steps. */
__declspec(dllexport) int oe_setup(const char *mode, unsigned n, unsigned t, unsigned sbh)
{
    unsigned i, s = 12345;
    nreg_expected = n;
    if (sbh) {
        /* Wine msvcrt's small-block heap, as in the game after CrySystem's _set_sbh_threshold: a new 32-entry table
           taken after it (as a DLL loaded later has it) */
        PVFV *t0;
        CHECK(_set_sbh_threshold(sbh), "_set_sbh_threshold");
        free(tbl_begin());
        t0 = (PVFV *)_malloc_crt(32 * sizeof(PVFV));
        *t0 = 0;
        enc_begin = enc_end = _encode_pointer(t0);
        say_x("sbh: table ", (unsigned)t0);
    }
    if (str_eq(mode, "walk")) {
        trigger_at = t;
        for (i = 0; i < n; i++)
            if (!CHECK(dll_onexit(fns[i % 16]) == fns[i % 16], "registration")) return 1;
        /* a used heap, as a game's is at exit: for every size class up to 64 KB, two blocks, the first freed again (its
           neighbours stay in use), so no free list is empty and a block freed later gets a non-zero link in its first
           word (the runtime's heap keeps its free links in a free block's first two words) */
        {
            unsigned sz;
            for (sz = 8; sz <= 65536; sz += (sz < 512 ? 8 : sz / 2)) {
                void *a = _malloc_crt(sz), *b = _malloc_crt(sz);
                (void)b;
                free(a);
            }
        }
        say_u("walk: registered ", n);
        say_u("walk: capacity before the walk ", usable(tbl_begin()) / 4);
        say_x("walk: table ", (unsigned)tbl_begin());
        return 0;
    }
    if (str_eq(mode, "lifo")) {
        unsigned grows = 0, moves = 0, badmove = 0, badstep = 0;
        mode_lifo = 1;
        for (i = 0; i < n && i < MAXREC; i++) {
            PVFV *b0 = tbl_begin();
            unsigned cnt = (unsigned)(tbl_end() - b0), cap = usable(b0) / 4, cap1;
            u32 r = rng_next(&s) % 16;
            seq[i] = (unsigned char)r;
            if (!CHECK(dll_onexit(fns[r]) == fns[r], "registration")) return 1;
            cap1 = usable(tbl_begin()) / 4;
            if (cnt < cap) {
                /* room: the entry is written in place, nothing moves */
                if (!CHECK2(tbl_begin() == b0 && cap1 == cap, "a registration with room moved or resized the block", cnt, cap)) badmove++;
            } else {
                /* full: it grows by its size, at most 512 entries (the heap may round the block up: at least that) */
                unsigned want = cnt + (cnt < 512 ? cnt : 512);
                grows++;
                if (tbl_begin() != b0) moves++;
                {
                    Line l; l.n = 0;
                    l_s(&l, "lifo: full at "); l_u(&l, cnt); l_s(&l, " -> capacity "); l_u(&l, cap1);
                    l_s(&l, tbl_begin() != b0 ? " (moved)" : " (in place)"); l_out(&l);
                }
                if (!CHECK2(cap1 >= want && cap1 < want + 8, "growth step", cap1, want)) badstep++;
            }
            if (!CHECK2(tbl_end() - tbl_begin() == (int)(i + 1), "entry count", tbl_end() - tbl_begin(), i + 1)) return 1;
        }
        {
            Line l; l.n = 0;
            l_s(&l, "lifo: registered "); l_u(&l, n); l_s(&l, ", grown "); l_u(&l, grows); l_s(&l, " times ("); l_u(&l, moves);
            l_s(&l, " moved), moves with room "); l_u(&l, badmove); l_s(&l, ", wrong steps "); l_u(&l, badstep); l_out(&l);
        }
        return 0;
    }
    say("unknown mode");
    return 1;
}

static void walk(void)
{
    PVFV *b = (PVFV *)_decode_pointer(enc_begin);
    if (b) {
        PVFV *e = (PVFV *)_decode_pointer(enc_end);     /* read once, as VC8 does */
        while (--e >= b) {
            if (*e && *e != (PVFV)_encoded_null()) {
                PVFV f = (PVFV)_decode_pointer((void *)*e);
                f();
            }
        }
        free(b);
        enc_begin = enc_end = _encoded_null();
    }
}

static void report(void)
{
    Line l; l.n = 0;
    unsigned i, bad = 0;
    l_s(&l, "WALK DONE calls="); l_u(&l, nrec); l_s(&l, " expected="); l_u(&l, nreg_expected);
    l_s(&l, " extra_called="); l_u(&l, extra_called);
    if (trigger_at) {
        l_s(&l, " registered_inside="); l_u(&l, reg_inside_ok); l_s(&l, " count_then="); l_u(&l, reg_before_count);
        l_s(&l, " capacity_then="); l_u(&l, reg_before_cap); l_s(&l, reg_moved ? " MOVED" : " not_moved");
    }
    if (mode_lifo) {
        for (i = 0; i < nrec && i < nreg_expected && i < MAXREC; i++)
            if (rec[i] != seq[nreg_expected - 1 - i]) bad++;
        l_s(&l, " lifo_mismatches="); l_u(&l, bad);
    } else {
        for (i = 0; i < nrec && i < MAXREC; i++)
            if (rec[i] != (nreg_expected - 1 - i) % 16) bad++;
        l_s(&l, " order_mismatches="); l_u(&l, bad);
    }
    l_out(&l);
    l.n = 0;
    l_s(&l, (nrec == nreg_expected && !bad && !extra_called && !g_failed && (!trigger_at || reg_inside_ok)) ? "RESULT PASS" : "RESULT FAIL");
    l_out(&l);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID r)
{
    (void)h; (void)r;
    if (why == DLL_PROCESS_ATTACH) {
        PVFV *t = (PVFV *)_malloc_crt(32 * sizeof(PVFV));
        if (!t) return FALSE;
        *t = 0;
        enc_begin = enc_end = _encode_pointer(t);
    } else if (why == DLL_PROCESS_DETACH) {
        walk();
        report();
    }
    return TRUE;
}
