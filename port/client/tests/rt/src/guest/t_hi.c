/* t_hi.c: mode "hi": program memory above 2 GB (runtime option arena_high), used through every class of
   function.
   The low block is filled first (VirtualAlloc in 16 MB, 1 MB and 64 KB pieces until each size is answered with
   an address above 2 GB; the pieces are never touched, so they cost no host memory). From then on the heap,
   VirtualAlloc and the C runtime's malloc give memory above 2 GB, and the mode checks, reading back sums:
     1  what the program is told: GetSystemInfo's highest address, GlobalMemoryStatus(Ex)'s 4 GB
     2  VirtualAlloc / VirtualQuery / VirtualProtect / IsBadReadPtr / VirtualFree there; an address of its own
        up to the last byte (0xfffeffff); refusals past the end and in the gap between the two ranges
     3  heaps: a private heap of 200 MB of mixed blocks, the process heap, HeapSize, HeapValidate,
        HeapReAlloc, GlobalAlloc, LocalAlloc
     4  the translated code itself on such addresses: indexed and scaled operands, negative displacements,
        pointer comparisons, rep movs / stos in both directions, x87 loads and stores, SSE2 loads and stores,
        lock-prefixed instructions
     5  the translated C runtime (Wine's msvcr80): malloc / calloc / realloc / _strdup, memcpy, memmove,
        memset, memcmp (20 MB each), the string functions, sprintf, strtoul, the wide-character functions,
        qsort of 3,000,000 numbers with a comparison function of the program's
     6  files: names, WriteFile from and ReadFile into such memory, FindFirstFile's data
     7  sockets: UDP and TCP over 127.0.0.1 with addresses, buffers, WSABUF, OVERLAPPED and fd_set there
     8  critical sections and Interlocked variables stored there, used by two threads; event handles in an
        array there
     9  threads: parameter block and TLS data there (CreateThread and the C runtime's _beginthreadex); their
        stacks stay below 2 GB and can still be made although the low block is full
     10 an exception raised with its arguments there and handled by frames on the stack (a handler that
        declines, then one that continues)
   Without the range (the runtime before the change, or the option off) the first step ends with no memory. */
#include "common.h"

__declspec(dllimport) void *__cdecl memcpy(void *, const void *, size_t);
__declspec(dllimport) void *__cdecl memmove(void *, const void *, size_t);
__declspec(dllimport) void *__cdecl memset(void *, int, size_t);
__declspec(dllimport) int __cdecl memcmp(const void *, const void *, size_t);
__declspec(dllimport) size_t __cdecl strlen(const char *);
__declspec(dllimport) char *__cdecl strcpy(char *, const char *);
__declspec(dllimport) char *__cdecl strcat(char *, const char *);
__declspec(dllimport) int __cdecl strcmp(const char *, const char *);
__declspec(dllimport) char *__cdecl strncpy(char *, const char *, size_t);
__declspec(dllimport) char *__cdecl strchr(const char *, int);
__declspec(dllimport) char *__cdecl strstr(const char *, const char *);
__declspec(dllimport) int __cdecl sprintf(char *, const char *, ...);
__declspec(dllimport) void *__cdecl malloc(size_t);
__declspec(dllimport) void __cdecl free(void *);
__declspec(dllimport) void *__cdecl realloc(void *, size_t);
__declspec(dllimport) void *__cdecl calloc(size_t, size_t);
__declspec(dllimport) void __cdecl qsort(void *, size_t, size_t, int (__cdecl *)(const void *, const void *));
__declspec(dllimport) int __cdecl atoi(const char *);
__declspec(dllimport) unsigned long __cdecl strtoul(const char *, char **, int);
__declspec(dllimport) size_t __cdecl wcslen(const wchar_t *);
__declspec(dllimport) wchar_t *__cdecl wcscpy(wchar_t *, const wchar_t *);
__declspec(dllimport) char *__cdecl _strdup(const char *);
__declspec(dllimport) int __cdecl _stricmp(const char *, const char *);
__declspec(dllimport) uintptr_t __cdecl _beginthreadex(void *, unsigned, unsigned (__stdcall *)(void *), void *, unsigned, unsigned *);

#define HI(p) ((u32)(p) >= 0x80000000u)
static u32 sum_bytes(const void *p, u32 n)
{
    const u8 *b = p; u32 s = 0, i;
    for (i = 0; i < n; i++) s = s * 31 + b[i];
    return s;
}
static void pattern(void *p, u32 n, u32 seed)
{
    u8 *b = p; u32 i;
    for (i = 0; i < n; i++) { seed = seed * 1664525u + 1013904223u; b[i] = (u8)(seed >> 24); }
}
static u32 pattern_sum(u32 n, u32 seed)        /* sum_bytes of what pattern() writes, computed apart */
{
    u32 s = 0, i;
    for (i = 0; i < n; i++) { seed = seed * 1664525u + 1013904223u; s = s * 31 + (u8)(seed >> 24); }
    return s;
}

/* ---------------------------------------------------------------- filling the low block */
static u32 fill_low(u32 *first_high)
{
    static const u32 steps[3] = {16u << 20, 1u << 20, 0x10000};
    u32 low = 0, k;
    *first_high = 0;
    for (k = 0; k < 3; k++)
        for (;;) {
            u32 a = (u32)VirtualAlloc(0, steps[k], MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!a) return low;                              /* no memory at all: no range above 2 GB */
            if (HI(a)) { if (!*first_high) *first_high = a; else VirtualFree((void *)a, 0, MEM_RELEASE); break; }
            low += steps[k] >> 16;
        }
    return low;                                              /* in 64 KB units */
}

/* ---------------------------------------------------------------- 4: the translated code itself */
typedef struct { u32 a; unsigned short b; u8 c, d; double e; float f; u32 g[3]; } Rec;   /* 32 bytes */
static __attribute__((noinline)) u32 code_forms(u8 *base, u32 n)
{
    Rec *r = (Rec *)base;
    u32 cnt = n / sizeof *r, i, s = 0;
    volatile u32 vi;
    for (i = 0; i < cnt; i++) {                 /* [base + index*32 + disp] stores of every size */
        r[i].a = i * 3; r[i].b = (unsigned short)i; r[i].c = (u8)(i >> 3); r[i].d = (u8)~i;
        r[i].e = i * 0.5; r[i].f = (float)i * 0.25f; r[i].g[i % 3] = i ^ 0x55aa;
    }
    for (i = 0; i < cnt; i++)
        s += r[i].a + r[i].b + r[i].c + r[i].d + (u32)r[i].e + (u32)(r[i].f * 4) + r[i].g[i % 3];
    {   /* from the end down: negative displacements and an index counted from the top */
        Rec *end = r + cnt;
        int k;
        for (k = -1; k >= -(int)cnt; k--) s += end[k].a ^ (u32)k;
        u32 *w = (u32 *)(base + n);
        for (vi = 1; vi <= 64; vi++) s += w[-(int)vi];
    }
    {   /* pointer comparisons and differences */
        u8 *p = base, *q = base + n;
        u32 steps = 0;
        while (p < q) { p += 4096; steps++; }
        s += steps + (u32)(q - base) + (p >= q) + (base > (u8 *)0x7fffffff) + ((u8 *)0x10000 < base);
    }
    return s;
}
static __attribute__((noinline)) u32 code_forms_expected(u32 n)
{
    u32 cnt = n / sizeof(Rec), i, s = 0;
    for (i = 0; i < cnt; i++)
        s += i * 3 + (unsigned short)i + (u8)(i >> 3) + (u8)~i + (u32)(i * 0.5) + (u32)((float)i * 0.25f * 4) + (i ^ 0x55aa);
    {
        int k;
        for (k = -1; k >= -(int)cnt; k--) s += ((cnt + (u32)k) * 3) ^ (u32)k;
        /* the last 64 dwords of the area: the fields of the last 8 records */
        for (i = 1; i <= 64; i++) {
            u32 rec = cnt - 1 - (i - 1) / 8, slot = 8 - 1 - (i - 1) % 8, v = 0;   /* dword `slot` of record `rec` */
            Rec t;
            u32 *tw = (u32 *)&t, z;
            for (z = 0; z < 8; z++) tw[z] = 0;
            t.a = rec * 3; t.b = (unsigned short)rec; t.c = (u8)(rec >> 3); t.d = (u8)~rec;
            t.e = rec * 0.5; t.f = (float)rec * 0.25f; t.g[rec % 3] = rec ^ 0x55aa;
            v = tw[slot];
            s += v;
        }
    }
    s += (n + 4095) / 4096 + n + 1 + 1 + 1;
    return s;
}
static __attribute__((noinline)) void rep_ops(u8 *dst, const u8 *src, u32 n, int backward)
{
    if (!backward)
        __asm__ volatile("cld; rep movsb" : "+D"(dst), "+S"(src), "+c"(n) : : "memory", "cc");
    else {
        dst += n - 1; src += n - 1;
        __asm__ volatile("std; rep movsb; cld" : "+D"(dst), "+S"(src), "+c"(n) : : "memory", "cc");
    }
}
static __attribute__((noinline)) void rep_fill(u32 *dst, u32 v, u32 n)
{
    __asm__ volatile("cld; rep stosl" : "+D"(dst), "+c"(n) : "a"(v) : "memory", "cc");
}
static __attribute__((noinline, target("sse2"))) u32 sse_ops(float *f, u32 n)
{
    typedef float v4 __attribute__((vector_size(16), aligned(1)));
    typedef double v2 __attribute__((vector_size(16), aligned(1)));
    u32 i, s = 0;
    for (i = 0; i + 4 <= n; i += 4) {
        v4 x = *(v4 *)(f + i);                  /* movups load / store */
        x = x + x;
        *(v4 *)(f + i) = x;
    }
    {
        v2 *d = (v2 *)((u8 *)f + 4);            /* (unaligned doubles over the same memory: movupd) */
        v2 y = d[0];
        d[1] = y;
    }
    for (i = 0; i < n; i++) s = s * 31 + ((u32 *)f)[i];
    return s;
}
static volatile LONG *lock_var;
static DWORD WINAPI lock_worker(LPVOID arg)
{
    u32 n = (u32)arg, i;
    for (i = 0; i < n; i++) {
        __sync_fetch_and_add(lock_var, 3);              /* lock xadd / lock add on the address */
        __sync_fetch_and_sub(lock_var + 1, 1);
        InterlockedIncrement((LONG *)lock_var + 2);     /* the runtime's function on the address */
        InterlockedExchangeAdd((LONG *)lock_var + 3, 2);
    }
    return 0;
}

/* ---------------------------------------------------------------- 5: qsort's comparison */
static int __cdecl cmp_u32(const void *a, const void *b)
{
    u32 x = *(const u32 *)a, y = *(const u32 *)b;
    return x < y ? -1 : x > y;
}

/* ---------------------------------------------------------------- 8, 9: threads */
typedef struct {
    CRITICAL_SECTION cs;
    volatile LONG plain;                 /* under cs */
    volatile LONG inter;                 /* InterlockedIncrement */
    HANDLE done[2];
    u32 rounds, tls_index;
    u32 stack_seen[4], tls_ok[4], param_ok[4];
    u32 *tls_data[4];
} Shared;
static DWORD WINAPI hi_thread(LPVOID arg)
{
    Shared *s = arg;                     /* the parameter block lives above 2 GB */
    u32 id = (u32)InterlockedIncrement((LONG *)&s->inter) - 1, i;
    volatile u32 local = 0;
    s->stack_seen[id & 3] = (u32)&local;
    s->param_ok[id & 3] = HI(s);
    TlsSetValue(s->tls_index, s->tls_data[id & 3]);
    for (i = 0; i < s->rounds; i++) {
        u32 *t = TlsGetValue(s->tls_index);
        t[i & 255]++;
        EnterCriticalSection(&s->cs);
        s->plain = s->plain + 1;
        LeaveCriticalSection(&s->cs);
    }
    s->tls_ok[id & 3] = TlsGetValue(s->tls_index) == s->tls_data[id & 3] && HI(TlsGetValue(s->tls_index));
    SetEvent(s->done[id & 1]);
    return 0;
}
static unsigned __stdcall crt_thread(void *arg)
{
    u32 *p = arg;
    p[1] = p[0] * 2 + HI(p);
    return 5;
}

/* ---------------------------------------------------------------- 10: exception frames on the stack */
typedef struct Frame { struct Frame *next; void *handler; u32 tag; } Frame;
static volatile LONG eh_calls, eh_declined;
static EXCEPTION_DISPOSITION __cdecl eh_handler(EXCEPTION_RECORD *rec, void *frame, CONTEXT *ctx, void *disp)
{
    Frame *f = frame;
    (void)ctx; (void)disp;
    eh_calls++;
    if (rec->ExceptionFlags & 6) return ExceptionContinueSearch;        /* (unwinding) */
    if (f->tag == 1) { eh_declined++; return ExceptionContinueSearch; }  /* the inner frame declines */
    if (rec->ExceptionCode == 0xe0001234 && rec->NumberParameters == 2) {
        u32 *out = (u32 *)rec->ExceptionInformation[0];                 /* a pointer above 2 GB */
        *out = (u32)rec->ExceptionInformation[1] + 1000 + HI(out) + !HI(frame) * 10 + !HI(rec) * 100;
        return ExceptionContinueExecution;
    }
    return ExceptionContinueSearch;
}
static __attribute__((noinline)) void raise_with_frames(ULONG_PTR *args)
{
    Frame outer, inner;
    __asm__ volatile("movl %%fs:0, %0" : "=r"(outer.next));
    outer.handler = eh_handler; outer.tag = 2;
    __asm__ volatile("movl %0, %%fs:0" : : "r"(&outer));
    inner.next = &outer; inner.handler = eh_handler; inner.tag = 1;
    __asm__ volatile("movl %0, %%fs:0" : : "r"(&inner));
    RaiseException(0xe0001234, 0, 2, args);
    __asm__ volatile("movl %0, %%fs:0" : : "r"(outer.next));
}

void t_hi(int argc, char **argv)
{
    (void)argc; (void)argv;
    u32 first_high, i;
    Line l; l.n = 0;

    /* 1 */
    {
        SYSTEM_INFO si;
        MEMORYSTATUSEX mx;
        MEMORYSTATUS ms;
        GetSystemInfo(&si);
        mx.dwLength = sizeof mx; GlobalMemoryStatusEx(&mx);
        GlobalMemoryStatus(&ms);
        l_s(&l, "hi: highest address "); l_x(&l, (u32)si.lpMaximumApplicationAddress); l_s(&l, ", total virtual ");
        l_u(&l, (u32)(mx.ullTotalVirtual >> 20)); l_s(&l, " MB, available "); l_u(&l, (u32)(mx.ullAvailVirtual >> 20)); l_s(&l, " MB"); l_out(&l);
        CHECK2((u32)si.lpMaximumApplicationAddress == 0xfffeffffu, "1: GetSystemInfo: the highest address is 0xfffeffff", si.lpMaximumApplicationAddress, 0);
        CHECK2(mx.ullTotalVirtual == 0xfffe0000ull, "1: GlobalMemoryStatusEx: 4 GB less 128 KB of virtual memory", (u32)mx.ullTotalVirtual, 0);
        CHECK2(ms.dwTotalVirtual == 0xfffe0000u, "1: GlobalMemoryStatus: the same", ms.dwTotalVirtual, 0);
        CHECK2(mx.ullAvailVirtual > 0xe0000000ull, "1: more than 3.5 GB of it available at the start (MB)", (u32)(mx.ullAvailVirtual >> 20), 0);
    }
    u32 low64k = fill_low(&first_high);
    l_s(&l, "hi: low block filled with "); l_u(&l, low64k >> 4); l_s(&l, " MB; first address above it: "); l_x(&l, first_high); l_out(&l);
    if (!CHECK2(HI(first_high), "memory above 2 GB once the low block is full (address got, MB filled)", first_high, low64k >> 4))
        return;
    CHECK2((low64k >> 4) > 1500, "the low block held more than 1.5 GB first (MB)", low64k >> 4, 0);
    {
        MEMORYSTATUSEX mx;
        mx.dwLength = sizeof mx; GlobalMemoryStatusEx(&mx);
        CHECK2((u32)(mx.ullAvailVirtual >> 20) < 2100 && (u32)(mx.ullAvailVirtual >> 20) > 1900, "1: about 2 GB still available with the low block full (MB)", (u32)(mx.ullAvailVirtual >> 20), 0);
    }

    /* 2 */
    {
        MEMORY_BASIC_INFORMATION mi;
        DWORD old = 0;
        u8 *v = VirtualAlloc(0, 8u << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        CHECK2(HI(v), "2: VirtualAlloc above 2 GB", v, 0);
        pattern(v, 8u << 20, 7);
        CHECK2(sum_bytes(v, 8u << 20) == pattern_sum(8u << 20, 7), "2: 8 MB written and read back", 0, 0);
        CHECK(VirtualQuery(v + 0x1234, &mi, sizeof mi) == sizeof mi && mi.BaseAddress == v + 0x1000 && mi.AllocationBase == v &&
              mi.State == MEM_COMMIT && mi.Type == MEM_PRIVATE, "2: VirtualQuery inside it");
        CHECK2(VirtualProtect(v, 4096, PAGE_READONLY, &old) && old == PAGE_READWRITE, "2: VirtualProtect", old, 0);
        CHECK(!IsBadReadPtr(v + 100, 5000) && !IsBadWritePtr(v, 1), "2: IsBadReadPtr / IsBadWritePtr");
        CHECK(VirtualFree(v + 0x10000, 0x10000, MEM_DECOMMIT), "2: VirtualFree(MEM_DECOMMIT) of a part");
        CHECK(VirtualFree(v, 0, MEM_RELEASE), "2: VirtualFree(MEM_RELEASE)");
        CHECK(VirtualQuery(v, &mi, sizeof mi) == sizeof mi && mi.State == MEM_FREE, "2: VirtualQuery says free afterwards");
        CHECK(IsBadReadPtr(v, 1), "2: IsBadReadPtr says so too");
        CHECK2(VirtualAlloc(v, 0x20000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) == v, "2: VirtualAlloc at that address again", v, 0);
        CHECK2(v[0] == 0 && v[0x1ffff] == 0, "2: ... reads as zero", v[0], 0);
        VirtualFree(v, 0, MEM_RELEASE);
        u8 *top = VirtualAlloc((void *)0xfff00000u, 0xf0000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        CHECK2(top == (u8 *)0xfff00000u, "2: VirtualAlloc of the last megabyte up to 0xffff0000", top, 0);
        if (top) {
            top[0xeffff] = 0x5a;                                 /* the byte at 0xfffeffff */
            pattern(top + 0xe0000, 0x10000, 9);
            CHECK2(sum_bytes(top + 0xe0000, 0x10000) == pattern_sum(0x10000, 9), "2: the last 64 KB written and read back", 0, 0);
            VirtualFree(top, 0, MEM_RELEASE);
        }
        CHECK(!VirtualAlloc((void *)0xfffe0000u, 0x20000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE), "2: past 0xffff0000: refused");
        CHECK(!VirtualAlloc((void *)0x7fff0000u, 0x20000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE), "2: across 2 GB: refused");
        CHECK(!VirtualAlloc((void *)0x78000000u, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE), "2: between the two ranges: refused");
    }

    /* 3 */
    HANDLE heap = HeapCreate(0, 0, 0), ph = GetProcessHeap();
    {
        u32 n = 0, bad = 0, low = 0, rng = 99, total = 0, cap = 400000;
        u32 *ptr = HeapAlloc(ph, 0, cap * 4), *len = HeapAlloc(ph, 0, cap * 4);
        CHECK2(ptr && len, "3: process heap blocks", ptr, len);
        while (total < (200u << 20) && n < cap) {
            u32 r = rng_next(&rng), sz = r % 100 < 97 ? 16 + r % 2000 : 4096 + (r >> 8) % 600000;
            u8 *p = HeapAlloc(heap, 0, sz);
            if (!p) { bad++; break; }
            if (!HI(p)) low++;
            p[0] = (u8)n; p[sz - 1] = (u8)(n >> 8); p[sz / 2] = (u8)(n >> 16);
            ptr[n] = (u32)p; len[n] = sz; n++; total += sz;
        }
        CHECK2(!bad && !low, "3: 200 MB of heap blocks, all above 2 GB (failed, below)", bad, low);
        for (i = 0, bad = 0; i < n; i++) {
            u8 *p = (u8 *)ptr[i]; u32 sz = len[i];
            if (p[0] != (u8)i || p[sz - 1] != (u8)(i >> 8) || (sz > 2 && p[sz / 2] != (u8)(i >> 16))) bad++;
            if (i % 1013 == 0 && (HeapSize(heap, 0, p) < sz || !HeapValidate(heap, 0, p) || HeapValidate(ph, 0, p))) bad++;
        }
        CHECK2(!bad, "3: their contents, HeapSize and HeapValidate (bad blocks)", bad, n);
        for (i = 0, bad = 0; i < n; i += 37) {
            u8 *p = HeapReAlloc(heap, 0, (void *)ptr[i], len[i] * 2 + 100);
            if (!p || !HI(p) || p[0] != (u8)i) bad++; else ptr[i] = (u32)p;
        }
        CHECK2(!bad, "3: HeapReAlloc keeps the contents (bad)", bad, 0);
        for (i = 0, bad = 0; i < n; i++) if (!HeapFree(heap, 0, (void *)ptr[i])) bad++;
        CHECK2(!bad && HeapValidate(heap, 0, 0), "3: HeapFree of all, the heap still valid (bad)", bad, 0);
        /* (the process heap is older than the filling: only a block too large for its free holes must be above) */
        HGLOBAL g = GlobalAlloc(GMEM_FIXED | GMEM_ZEROINIT, 20u << 20);
        HLOCAL lo = LocalAlloc(LMEM_FIXED, 20u << 20);
        CHECK2(HI(g) && HI(lo) && ((u8 *)g)[(20u << 20) - 1] == 0 && GlobalSize(g) >= (20u << 20), "3: GlobalAlloc / LocalAlloc above 2 GB", g, lo);
        GlobalFree(g); LocalFree(lo);
        HeapFree(ph, 0, ptr); HeapFree(ph, 0, len);
        say_u("hi: heap blocks above 2 GB: ", n);
    }

    /* 4 */
    {
        u32 n = 4u << 20;
        u8 *a = VirtualAlloc(0, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE), *b = HeapAlloc(heap, 0, n);
        CHECK2(HI(a) && HI(b), "4: two areas above 2 GB", a, b);
        u32 got = code_forms(a, n), want = code_forms_expected(n);
        CHECK2(got == want, "4: indexed, scaled and negative-displacement operands, pointer comparisons (got, expected)", got, want);
        pattern(a, n, 21);
        rep_ops(b, a, n, 0);
        CHECK2(sum_bytes(b, n) == pattern_sum(n, 21), "4: rep movsb forward", 0, 0);
        memset(b, 0, n);
        rep_ops(b, a, n, 1);
        CHECK2(sum_bytes(b, n) == pattern_sum(n, 21), "4: rep movsb backward (direction flag set)", 0, 0);
        rep_ops(a + 3, a, n - 3, 1);                             /* overlapping, backward: a memmove up */
        CHECK2(sum_bytes(a + 3, n - 3) == pattern_sum(n - 3, 21), "4: overlapping rep movsb backward", 0, 0);
        rep_fill((u32 *)b, 0xa5a5c3c3u, n / 4);
        for (i = 0, got = 0; i < n / 4; i++) got += ((u32 *)b)[i] != 0xa5a5c3c3u;
        CHECK2(got == 0, "4: rep stosd", got, 0);
        {
            float *f = (float *)a;
            u32 want2 = 0;
            for (i = 0; i < 1024; i++) f[i] = (float)i * 1.5f;
            got = sse_ops(f, 1024);
            {   /* the same without SSE, on the stack */
                float t[1024]; u8 tmp[16]; u32 k;
                for (i = 0; i < 1024; i++) t[i] = (float)i * 1.5f * 2;
                for (k = 0; k < 16; k++) tmp[k] = ((u8 *)t)[4 + k];      /* 16 bytes from offset 4 to offset 20 */
                for (k = 0; k < 16; k++) ((u8 *)t)[20 + k] = tmp[k];
                for (i = 0; i < 1024; i++) want2 = want2 * 31 + ((u32 *)t)[i];
            }
            CHECK2(got == want2, "4: SSE2 loads and stores (got, expected)", got, want2);
        }
        {
            HANDLE t[2];
            lock_var = (volatile LONG *)(a + 0x100000);
            lock_var[0] = lock_var[1] = lock_var[2] = lock_var[3] = 0;
            t[0] = CreateThread(0, 0x10000, lock_worker, (LPVOID)200000, STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
            t[1] = CreateThread(0, 0x10000, lock_worker, (LPVOID)200000, STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
            CHECK(t[0] && t[1], "4: two threads although the low block is full");
            WaitForMultipleObjects(2, t, TRUE, INFINITE);
            CHECK2(lock_var[0] == 1200000 && lock_var[1] == -400000 && lock_var[2] == 400000 && lock_var[3] == 800000,
                   "4: lock-prefixed and Interlocked operations from two threads", lock_var[0], lock_var[2]);
        }
        VirtualFree(a, 0, MEM_RELEASE); HeapFree(heap, 0, b);
    }

    /* 5 */
    {
        /* (the C runtime's heap is older than the filling: blocks of 20 MB cannot come from its free holes) */
        u32 n = 20u << 20, got, want;
        u8 *m = malloc(n), *m2 = calloc(n, 1);
        char *s1 = (char *)malloc(n) + 4096, *s2, low_buf[64];
        CHECK2(HI(m) && HI(m2) && HI(s1), "5: malloc / calloc above 2 GB", m, m2);
        for (i = 0, got = 0; i < n; i += 4099) got |= m2[i];
        CHECK2(got == 0, "5: calloc's memory is zero", got, 0);
        pattern(m, n, 31);
        memcpy(m2, m, n);
        CHECK2(sum_bytes(m2, n) == pattern_sum(n, 31) && memcmp(m, m2, n) == 0, "5: memcpy and memcmp", 0, 0);
        memmove(m2 + 5, m2, n - 5);
        CHECK2(sum_bytes(m2 + 5, n - 5) == pattern_sum(n - 5, 31), "5: memmove upwards, overlapping", 0, 0);
        memmove(m2, m2 + 5, n - 5);
        CHECK2(sum_bytes(m2, n - 5) == pattern_sum(n - 5, 31), "5: memmove downwards, overlapping", 0, 0);
        m2[100] ^= 1;
        CHECK(memcmp(m, m2, n - 5) != 0, "5: memcmp sees one changed byte");
        memset(m2, 0xa7, n);
        for (i = 0, got = 0; i < n; i++) got += m2[i] != 0xa7;
        CHECK2(got == 0, "5: memset", got, 0);
        memcpy(low_buf, m, 64); memcpy(m2 + 7, low_buf, 64);
        CHECK(memcmp(m, m2 + 7, 64) == 0, "5: memcpy between the stack and memory above 2 GB");
        strcpy(s1, "above two gigabytes");
        strcat(s1, ", and beyond");
        CHECK2(strlen(s1) == 31 && strcmp(s1, "above two gigabytes, and beyond") == 0, "5: strcpy, strcat, strlen, strcmp", strlen(s1), 0);
        CHECK2(strchr(s1, ',') == s1 + 19 && strstr(s1, "beyond") == s1 + 25 && !strstr(s1, "below"), "5: strchr, strstr return pointers above 2 GB", strchr(s1, ','), s1);
        s2 = _strdup(s1);
        CHECK2(s2 && s2 != s1 && _stricmp(s2, "ABOVE TWO GIGABYTES, AND BEYOND") == 0 && _stricmp(s1, s2) == 0, "5: _strdup, _stricmp", s2, 0);
        strncpy(s2, "xyz", 3);
        CHECK(memcmp(s2, "xyzve two", 9) == 0, "5: strncpy");
        got = (u32)sprintf(s1 + 100, "%s|%d|%x|%08x|%u|%c", s2, -12345, 0xfffe1234u, (u32)s2 & 0x80000000u, 4000000000u, 'q');
        CHECK2(got == strlen(s1 + 100) && strcmp(s1 + 100, "xyzve two gigabytes, and beyond|-12345|fffe1234|80000000|4000000000|q") == 0, "5: sprintf into memory above 2 GB", got, 0);
        strcpy(s1 + 300, "3221225473 next");
        {
            char *endp = 0;
            unsigned long v = strtoul(s1 + 300, &endp, 10);
            CHECK2(v == 3221225473ul && endp == s1 + 310 && atoi(s1 + 302) == 21225473, "5: strtoul, atoi (value, end pointer)", v, endp);
        }
        {
            wchar_t *w = (wchar_t *)(s1 + 1000), *w2 = (wchar_t *)(s1 + 2000);
            for (i = 0; i < 40; i++) w[i] = (wchar_t)(0x400 + i);
            w[40] = 0;
            wcscpy(w2, w);
            CHECK2(wcslen(w2) == 40 && w2[39] == 0x427, "5: wcscpy, wcslen", wcslen(w2), 0);
        }
        {
            u32 cnt = 3000000, *arr = malloc(cnt * 4), r = 5, bad = 0;
            want = 0;
            for (i = 0; i < cnt; i++) { arr[i] = rng_next(&r); want += arr[i]; }
            qsort(arr, cnt, 4, cmp_u32);
            for (i = 0, got = 0; i < cnt; i++) { got += arr[i]; if (i && arr[i - 1] > arr[i]) bad++; }
            CHECK2(HI(arr) && !bad && got == want, "5: qsort of 3,000,000 numbers above 2 GB (out of order, sum)", bad, got);
            arr = realloc(arr, cnt * 8);
            for (i = 1, bad = 0; i < cnt; i++) if (arr[i - 1] > arr[i]) bad++;
            CHECK2(HI(arr) && !bad, "5: realloc keeps them", bad, arr);
            free(arr);
        }
        free(m); free(m2); free(s1 - 4096); free(s2);
    }

    /* 6 */
    {
        u32 n = 3u << 20, got = 0;
        DWORD w = 0, r = 0;
        u8 *out = HeapAlloc(heap, 0, n), *in = HeapAlloc(heap, 0, n + 0x200);
        char *name = HeapAlloc(heap, 0, 64);
        WIN32_FIND_DATAA *fd = HeapAlloc(heap, 0, sizeof *fd);
        DWORD *count = HeapAlloc(heap, 0, 8);
        strcpy(name, "hi_file.bin");
        pattern(out, n, 41);
        HANDLE f = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        CHECK(f != INVALID_HANDLE_VALUE && HI(name), "6: CreateFileA with a name above 2 GB");
        CHECK2(WriteFile(f, out, n, count, 0) && *count == n, "6: WriteFile from memory above 2 GB (count kept there too)", *count, n);
        CHECK2(GetFileSize(f, 0) == n, "6: the file's size", GetFileSize(f, 0), n);
        SetFilePointer(f, 0, 0, FILE_BEGIN);
        CHECK2(ReadFile(f, in + 0x101, n, &r, 0) && r == n, "6: ReadFile into memory above 2 GB", r, n);
        CHECK2(sum_bytes(in + 0x101, n) == pattern_sum(n, 41), "6: what was read is what was written", 0, 0);
        SetFilePointer(f, 1000000, 0, FILE_BEGIN);
        ReadFile(f, in, 4096, &w, 0);
        got = memcmp(in, out + 1000000, 4096);
        CHECK2(w == 4096 && got == 0, "6: a read from the middle", w, got);
        CloseHandle(f);
        HANDLE h = FindFirstFileA(name, fd);
        CHECK2(h != INVALID_HANDLE_VALUE && fd->nFileSizeLow == n && _stricmp(fd->cFileName, "hi_file.bin") == 0, "6: FindFirstFileA's data above 2 GB", fd->nFileSizeLow, 0);
        if (h != INVALID_HANDLE_VALUE) FindClose(h);
        CHECK(DeleteFileA(name), "6: DeleteFileA");
        HeapFree(heap, 0, out); HeapFree(heap, 0, in); HeapFree(heap, 0, name); HeapFree(heap, 0, fd); HeapFree(heap, 0, count);
    }

    /* 7 */
    {
        WSADATA *wd = HeapAlloc(heap, 0, sizeof *wd);
        struct sockaddr_in *sa = HeapAlloc(heap, HEAP_ZERO_MEMORY, 4 * sizeof *sa), *from = sa + 2;
        int *alen = HeapAlloc(heap, 0, 16);
        u8 *tx = HeapAlloc(heap, 0, 70000), *rx = HeapAlloc(heap, 0, 70000);
        CHECK(WSAStartup(0x202, wd) == 0, "7: WSAStartup");
        SOCKET a = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP), b = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sa[0].sin_family = AF_INET; sa[0].sin_addr.s_addr = htonl(0x7f000001); sa[0].sin_port = 0;
        CHECK(bind(a, (struct sockaddr *)&sa[0], sizeof sa[0]) == 0 && bind(b, (struct sockaddr *)&sa[0], sizeof sa[0]) == 0, "7: bind with an address above 2 GB");
        *alen = sizeof sa[1];
        CHECK(getsockname(b, (struct sockaddr *)&sa[1], alen) == 0 && sa[1].sin_port != 0, "7: getsockname into memory above 2 GB");
        pattern(tx, 1400, 51);
        CHECK2(sendto(a, (char *)tx, 1400, 0, (struct sockaddr *)&sa[1], sizeof sa[1]) == 1400, "7: sendto from memory above 2 GB", WSAGetLastError(), 0);
        {
            fd_set *rs = HeapAlloc(heap, 0, sizeof *rs);
            struct timeval *tv = HeapAlloc(heap, 0, sizeof *tv);
            FD_ZERO(rs); FD_SET(b, rs);
            tv->tv_sec = 2; tv->tv_usec = 0;
            CHECK(select(0, rs, 0, 0, tv) == 1 && FD_ISSET(b, rs), "7: select with its sets above 2 GB");
            HeapFree(heap, 0, rs); HeapFree(heap, 0, tv);
        }
        alen[1] = sizeof *from;
        int got = recvfrom(b, (char *)rx, 70000, 0, (struct sockaddr *)from, &alen[1]);
        CHECK2(got == 1400 && sum_bytes(rx, 1400) == pattern_sum(1400, 51) && from->sin_addr.s_addr == htonl(0x7f000001), "7: recvfrom into memory above 2 GB", got, 0);
        {   /* overlapped receive: WSABUF, OVERLAPPED, flags, byte count and the event's handle above 2 GB */
            WSABUF *wb = HeapAlloc(heap, 0, sizeof *wb);
            WSAOVERLAPPED *ov = HeapAlloc(heap, HEAP_ZERO_MEMORY, sizeof *ov);
            DWORD *nums = HeapAlloc(heap, HEAP_ZERO_MEMORY, 16);
            wb->buf = (char *)rx + 100; wb->len = 2000;
            ov->hEvent = CreateEventA(0, TRUE, FALSE, 0);
            alen[2] = sizeof *from;
            int rc = WSARecvFrom(b, wb, 1, &nums[0], &nums[1], (struct sockaddr *)from, &alen[2], ov, 0);
            CHECK2(rc == SOCKET_ERROR && WSAGetLastError() == WSA_IO_PENDING, "7: an overlapped WSARecvFrom is pending", rc, WSAGetLastError());
            pattern(tx, 900, 61);
            sendto(a, (char *)tx, 900, 0, (struct sockaddr *)&sa[1], sizeof sa[1]);
            CHECK(WaitForSingleObject(ov->hEvent, 3000) == 0, "7: its event is set");
            CHECK2(WSAGetOverlappedResult(b, ov, &nums[2], FALSE, &nums[3]) && nums[2] == 900 && sum_bytes(rx + 100, 900) == pattern_sum(900, 61),
                   "7: the overlapped receive's data and count above 2 GB", nums[2], 0);
            CloseHandle(ov->hEvent);
            HeapFree(heap, 0, wb); HeapFree(heap, 0, ov); HeapFree(heap, 0, nums);
        }
        closesocket(a); closesocket(b);
        {   /* TCP */
            SOCKET ls = socket(AF_INET, SOCK_STREAM, 0), c = socket(AF_INET, SOCK_STREAM, 0), s;
            int sent = 0, rcvd = 0, k;
            sa[0].sin_port = 0;
            bind(ls, (struct sockaddr *)&sa[0], sizeof sa[0]);
            listen(ls, 1);
            *alen = sizeof sa[1];
            getsockname(ls, (struct sockaddr *)&sa[1], alen);
            CHECK2(connect(c, (struct sockaddr *)&sa[1], sizeof sa[1]) == 0, "7: TCP connect", WSAGetLastError(), 0);
            alen[1] = sizeof sa[3];
            s = accept(ls, (struct sockaddr *)&sa[3], &alen[1]);
            CHECK(s != INVALID_SOCKET, "7: accept with its address above 2 GB");
            pattern(tx, 65536, 71);
            while (sent < 65536 && (k = send(c, (char *)tx + sent, 65536 - sent, 0)) > 0) sent += k;
            while (rcvd < 65536 && (k = recv(s, (char *)rx + rcvd, 65536 - rcvd, 0)) > 0) rcvd += k;
            CHECK2(sent == 65536 && rcvd == 65536 && sum_bytes(rx, 65536) == pattern_sum(65536, 71), "7: 64 KB over TCP between buffers above 2 GB", sent, rcvd);
            closesocket(s); closesocket(c); closesocket(ls);
        }
        HeapFree(heap, 0, wd); HeapFree(heap, 0, sa); HeapFree(heap, 0, alen); HeapFree(heap, 0, tx); HeapFree(heap, 0, rx);
    }

    /* 8, 9 */
    {
        Shared *s = HeapAlloc(heap, HEAP_ZERO_MEMORY, sizeof *s);
        HANDLE *th = HeapAlloc(heap, 0, 4 * sizeof *th);
        u32 bad = 0, sum = 0;
        InitializeCriticalSection(&s->cs);
        s->done[0] = CreateEventA(0, FALSE, FALSE, 0);
        s->done[1] = CreateEventA(0, FALSE, FALSE, 0);
        s->rounds = 100000;
        s->tls_index = TlsAlloc();
        for (i = 0; i < 4; i++) s->tls_data[i] = HeapAlloc(heap, HEAP_ZERO_MEMORY, 256 * 4);
        CHECK2(HI(s) && HI(&s->cs) && HI(th) && HI(s->tls_data[0]), "8: a critical section, events' handles and TLS data above 2 GB", s, th);
        for (i = 0; i < 4; i++) th[i] = CreateThread(0, 0, hi_thread, s, 0, 0);
        CHECK(th[0] && th[1] && th[2] && th[3], "9: four threads made although the low block is full");
        CHECK(WaitForMultipleObjects(2, s->done, TRUE, 20000) == 0, "8: WaitForMultipleObjects on a handle array above 2 GB");
        CHECK(WaitForMultipleObjects(4, th, TRUE, 20000) == 0, "9: the threads ended");
        CHECK2(s->plain == 400000, "8: the counter under the critical section is exact", s->plain, 400000);
        for (i = 0; i < 4; i++) {
            u32 k;
            if (HI(s->stack_seen[i]) || !s->stack_seen[i] || !s->tls_ok[i] || !s->param_ok[i]) bad++;
            for (k = 0; k < 256; k++) sum += s->tls_data[i][k];
        }
        CHECK2(!bad, "9: stacks below 2 GB, parameter and TLS pointers above (bad threads; first stack address)", bad, s->stack_seen[0]);
        CHECK2(sum == 400000, "9: every thread wrote through its own TLS pointer", sum, 400000);
        CHECK(TryEnterCriticalSection(&s->cs), "8: TryEnterCriticalSection above 2 GB");
        LeaveCriticalSection(&s->cs);
        DeleteCriticalSection(&s->cs);
        {
            u32 *arg = HeapAlloc(heap, 0, 8);
            unsigned tid = 0;
            DWORD code = 0;
            arg[0] = 21; arg[1] = 0;
            HANDLE h = (HANDLE)_beginthreadex(0, 0, crt_thread, arg, 0, &tid);
            CHECK(h && WaitForSingleObject(h, 5000) == 0, "9: the C runtime's _beginthreadex");
            GetExitCodeThread(h, &code);
            CHECK2(arg[1] == 43 && code == 5, "9: its argument above 2 GB and its exit code", arg[1], code);
            CloseHandle(h);
        }
        TlsFree(s->tls_index);
    }

    /* 10 */
    {
        ULONG_PTR *args = HeapAlloc(heap, 0, 16);
        u32 *out = HeapAlloc(heap, HEAP_ZERO_MEMORY, 8);
        void *chain0, *chain1;
        __asm__ volatile("movl %%fs:0, %0" : "=r"(chain0));
        args[0] = (ULONG_PTR)out; args[1] = 77;
        raise_with_frames(args);
        __asm__ volatile("movl %%fs:0, %0" : "=r"(chain1));
        CHECK2(*out == 77 + 1000 + 1 + 10 + 100, "10: the handler got the arguments above 2 GB and wrote there (frames and record on the stack)", *out, 1188);
        CHECK2(eh_calls == 2 && eh_declined == 1, "10: the inner frame declined, the outer one continued (calls, declined)", eh_calls, eh_declined);
        CHECK2(chain0 == chain1, "10: the handler chain is as before", chain0, chain1);
    }
    CHECK(HeapDestroy(heap), "HeapDestroy of the heap above 2 GB");
    {
        MEMORYSTATUSEX mx;
        mx.dwLength = sizeof mx; GlobalMemoryStatusEx(&mx);
        say_u("hi: available virtual at the end, MB: ", (u32)(mx.ullAvailVirtual >> 20));
        CHECK2((u32)(mx.ullAvailVirtual >> 20) > 1900, "the range above 2 GB is free again at the end (MB)", (u32)(mx.ullAvailVirtual >> 20), 0);
    }
}
