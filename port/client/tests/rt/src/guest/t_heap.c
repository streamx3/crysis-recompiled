/* t_heap.c: mode "heap [MB [SEED]]": the heap beyond 1 GB.
   One private heap takes MB megabytes (default 1300) of small and mixed blocks (99.5 % of them 16..512
   bytes, 0.45 % up to 8 KB, 0.045 % up to 256 KB, 0.005 % up to 4 MB: about 450 bytes on average, 3 million
   blocks), the process heap 200 MB more, every block filled with a pattern of its own. Then: every block's content checked; every second block freed; the rest checked; the holes
   filled again; everything freed: the arena's free space must be back (GlobalMemoryStatusEx's available
   virtual memory within 64 MB of the start, and one VirtualAlloc of MB megabytes must succeed); then the
   same growth again with another seed, checked, the private heap destroyed.
   Also: HeapValidate on single blocks (what Wine's msvcr80 asks at every free()) timed; a wrong pointer and
   a block of the other heap must be refused.
   On the runtime before the change HeapAlloc returns NULL at 1,024 segments (about 1 GB): the test says how
   far it got and fails. */
#include "common.h"

static u32 *ptrs, *sizes;
static u32 nblocks, cap_blocks;

static u32 pick_size(u32 *rng)
{
    u32 r = rng_next(rng), k = r % 100000, v = rng_next(rng);
    if (k < 99500) return 16 + v % 497;
    if (k < 99950) return 513 + v % 7680;
    if (k < 99995) return 8193 + v % 247808;
    return 262145 + v % 3932160;
}
static u32 pat(u32 i) { return i * 2654435761u + 0x9e3779b9u; }
static void fill_block(u32 p, u32 n, u32 i)
{
    u32 v = pat(i), k;
    u32 *w = (u32 *)p;
    for (k = 0; k + 4 <= n; k += 4) *w++ = v + k;
    for (; k < n; k++) ((u8 *)p)[k] = (u8)(v + k);
}
static int check_block(u32 p, u32 n, u32 i)
{
    u32 v = pat(i), k;
    const u32 *w = (const u32 *)p;
    for (k = 0; k + 4 <= n; k += 4) if (*w++ != v + k) return 0;
    for (; k < n; k++) if (((const u8 *)p)[k] != (u8)(v + k)) return 0;
    return 1;
}
static u32 avail_mb(void)
{
    MEMORYSTATUSEX m;
    m.dwLength = sizeof m;
    GlobalMemoryStatusEx(&m);
    return (u32)(m.ullAvailVirtual >> 20);
}
static void phase(const char *name, u32 t0, u32 blocks, u32 mb)
{
    Line l; l.n = 0;
    l_s(&l, "heap: "); l_s(&l, name); l_s(&l, ": "); l_u(&l, blocks); l_s(&l, " blocks, "); l_u(&l, mb);
    l_s(&l, " MB, "); l_u(&l, (now_us() - t0) / 1000); l_s(&l, " ms, available virtual "); l_u(&l, avail_mb()); l_s(&l, " MB");
    l_out(&l);
}

/* grows `heap` by target bytes of blocks from index nblocks on; returns the bytes got (less than target:
   HeapAlloc returned NULL) */
static unsigned long long grow(HANDLE heap, unsigned long long target, u32 *rng, int zero)
{
    unsigned long long got = 0;
    while (got < target && nblocks < cap_blocks) {
        u32 n = pick_size(rng);
        u32 p = (u32)HeapAlloc(heap, zero ? HEAP_ZERO_MEMORY : 0, n);
        if (!p) {
            Line l; l.n = 0;
            l_s(&l, "heap: HeapAlloc("); l_u(&l, n); l_s(&l, ") returned NULL after "); l_u(&l, (u32)(got >> 20));
            l_s(&l, " MB in this heap ("); l_u(&l, nblocks); l_s(&l, " blocks in all)"); l_out(&l);
            break;
        }
        if (zero && n >= 8 && (((u32 *)p)[0] | ((u32 *)p)[n / 4 - 1])) { CHECK2(0, "HEAP_ZERO_MEMORY block not zero", p, n); }
        fill_block(p, n, nblocks);
        ptrs[nblocks] = p; sizes[nblocks] = n; nblocks++;
        got += n;
    }
    return got;
}
static u32 verify(u32 from, u32 to, u32 step)
{
    u32 bad = 0, i;
    for (i = from; i < to; i += step)
        if (ptrs[i] && !check_block(ptrs[i], sizes[i], i)) {
            if (bad < 3) CHECK2(0, "block content changed", ptrs[i], i);
            bad++;
        }
    return bad;
}

void t_heap(int argc, char **argv)
{
    u32 mb = argc > 1 ? arg_num(argv[1]) : 1300, seed = argc > 2 ? arg_num(argv[2]) : 12345, i, t0, rng;
    unsigned long long target = (unsigned long long)mb << 20, extra = 200ull << 20, got;
    HANDLE heap = HeapCreate(0, 0, 0), ph = GetProcessHeap();
    cap_blocks = (u32)((target + extra) / 150);          /* (the mean block is about 450 bytes) */
    ptrs = VirtualAlloc(0, cap_blocks * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    sizes = VirtualAlloc(0, cap_blocks * 4, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!CHECK(heap && ptrs && sizes, "set-up")) return;
    u32 avail0 = avail_mb();
    say_u("heap: target MB in the private heap: ", mb);
    say_u("heap: available virtual at start, MB: ", avail0);

    /* 1. grow */
    rng = seed; t0 = now_us();
    got = grow(heap, target, &rng, 0);
    u32 n_private = nblocks;
    CHECK2(got >= target, "private heap reached its target (MB got, MB wanted)", (u32)(got >> 20), mb);
    got = grow(ph, extra, &rng, 1);
    CHECK2(got >= extra, "process heap took 200 MB more (MB got)", (u32)(got >> 20), 200);
    phase("grown", t0, nblocks, (u32)((target + extra) >> 20));
    u32 avail1 = avail_mb();
    t0 = now_us();
    CHECK(verify(0, nblocks, 1) == 0, "every block's content after the growth");
    for (i = 0; i < nblocks; i += 997) {
        if (HeapSize(i < n_private ? heap : ph, 0, (void *)ptrs[i]) < sizes[i]) { CHECK2(0, "HeapSize", ptrs[i], sizes[i]); break; }
        if (ptrs[i] & 7) { CHECK2(0, "block not 8-aligned", ptrs[i], 0); break; }
    }
    phase("verified", t0, nblocks, 0);

    /* HeapValidate on single blocks, timed (Wine's msvcr80 asks it at every free()) */
    {
        u32 calls = 200000, ok = 0, k, r = seed ^ 0x55aa;
        t0 = now_us();
        for (k = 0; k < calls; k++) ok += HeapValidate(heap, 0, (void *)ptrs[rng_next(&r) % n_private]) != 0;
        u32 us = now_us() - t0;
        Line l; l.n = 0;
        l_s(&l, "heap: HeapValidate(block) x "); l_u(&l, calls); l_s(&l, ": "); l_u(&l, us / 1000); l_s(&l, " ms, ");
        l_u(&l, (u32)((unsigned long long)us * 1000 / calls)); l_s(&l, " ns a call"); l_out(&l);
        CHECK2(ok == calls, "HeapValidate accepts its heap's blocks", ok, calls);
        CHECK(!HeapValidate(heap, 0, (void *)(ptrs[5] + 8)), "HeapValidate refuses a pointer inside a block");
        CHECK(!HeapValidate(heap, 0, (void *)ptrs[n_private]), "HeapValidate refuses the other heap's block");
        CHECK(HeapValidate(ph, 0, (void *)ptrs[n_private]), "HeapValidate accepts it for its own heap");
        CHECK(!HeapValidate(heap, 0, (void *)ptrs), "HeapValidate refuses a VirtualAlloc address");
    }

    /* 2. free every second block; the others must be untouched */
    t0 = now_us();
    for (i = 1; i < nblocks; i += 2) {
        if (!HeapFree(i < n_private ? heap : ph, 0, (void *)ptrs[i])) { CHECK2(0, "HeapFree", ptrs[i], i); break; }
        ptrs[i] = 0;
    }
    phase("every second block freed", t0, nblocks / 2, 0);
    t0 = now_us();
    CHECK(verify(0, nblocks, 2) == 0, "the remaining blocks' content after freeing every second one");
    CHECK(HeapValidate(heap, 0, 0), "HeapValidate(whole private heap) after freeing every second block");
    phase("remaining verified, whole heap validated", t0, (nblocks + 1) / 2, 0);

    /* 3. fill the holes again (same sizes, new pattern index = i), check everything */
    t0 = now_us();
    for (i = 1; i < nblocks; i += 2) {
        u32 p = (u32)HeapAlloc(i < n_private ? heap : ph, 0, sizes[i]);
        if (!p) { CHECK2(0, "HeapAlloc into the holes", i, sizes[i]); break; }
        fill_block(p, sizes[i], i);
        ptrs[i] = p;
    }
    phase("holes filled again", t0, nblocks / 2, 0);
    CHECK(verify(0, nblocks, 1) == 0, "every block's content after filling the holes");
    u32 avail2 = avail_mb();

    /* 4. free all: the arena's free space must come back */
    t0 = now_us();
    for (i = 0; i < nblocks; i++)
        if (ptrs[i] && !HeapFree(i < n_private ? heap : ph, 0, (void *)ptrs[i])) { CHECK2(0, "HeapFree (all)", ptrs[i], i); break; }
    phase("all freed", t0, nblocks, 0);
    u32 avail3 = avail_mb();
    {
        Line l; l.n = 0;
        l_s(&l, "heap: available virtual MB: start "); l_u(&l, avail0); l_s(&l, ", grown "); l_u(&l, avail1);
        l_s(&l, ", holes refilled "); l_u(&l, avail2); l_s(&l, ", all freed "); l_u(&l, avail3); l_out(&l);
    }
    CHECK2(avail1 + mb <= avail0 + 64, "the growth shows in the available virtual memory (MB grown, MB start)", avail1, avail0);
    CHECK2(avail3 + 64 >= avail0, "free space is back after freeing everything (MB now, MB at start)", avail3, avail0);
    void *big = VirtualAlloc(0, mb << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    CHECK2(big != 0, "one VirtualAlloc of the heap's former size after freeing everything (MB)", mb, 0);
    if (big) {
        ((u32 *)big)[0] = 1; ((u32 *)big)[(mb << 20) / 4 - 1] = 2;
        CHECK(VirtualFree(big, 0, MEM_RELEASE), "VirtualFree of it");
    }

    /* 5. grow again with another seed, check, destroy the private heap */
    nblocks = 0; rng = seed * 7 + 1; t0 = now_us();
    got = grow(heap, target, &rng, 0);
    CHECK2(got >= target, "private heap reached its target again (MB got, MB wanted)", (u32)(got >> 20), mb);
    phase("grown again", t0, nblocks, (u32)(got >> 20));
    CHECK(verify(0, nblocks, 1) == 0, "every block's content after the second growth");
    /* realloc of a sample: grown blocks keep their content */
    for (i = 0; i < nblocks; i += 5003) {
        u32 n = sizes[i], p = (u32)HeapReAlloc(heap, 0, (void *)ptrs[i], n * 2 + 64);
        if (!p) { CHECK2(0, "HeapReAlloc", i, n); break; }
        if (!check_block(p, n, i)) { CHECK2(0, "content after HeapReAlloc", p, i); break; }
        fill_block(p, n * 2 + 64, i);
        ptrs[i] = p; sizes[i] = n * 2 + 64;
    }
    CHECK(verify(0, nblocks, 1) == 0, "every block's content after reallocating a sample");
    t0 = now_us();
    CHECK(HeapDestroy(heap), "HeapDestroy");
    phase("private heap destroyed", t0, nblocks, 0);
    u32 avail4 = avail_mb();
    CHECK2(avail4 + 64 >= avail0, "free space is back after HeapDestroy (MB now, MB at start)", avail4, avail0);
    /* a small heap's life: many create/alloc/free/destroy rounds leave nothing behind */
    for (i = 0; i < 2000; i++) {
        HANDLE h = HeapCreate(0, 0, 0);
        void *a = h ? HeapAlloc(h, 0, 100 + i) : 0, *b = h ? HeapAlloc(h, 0, 3000000) : 0;
        if (!a || !b || !HeapFree(h, 0, b) || !HeapDestroy(h)) { CHECK2(0, "heap create/destroy round", i, 0); break; }
    }
    CHECK2(avail_mb() + 64 >= avail0, "free space after 2,000 heap create/destroy rounds (MB now, MB at start)", avail_mb(), avail0);
}
