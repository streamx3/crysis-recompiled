/* t_cs.c: mode "cs [THREADS [CYCLES]]": critical-section slots (default 8 threads x 12,500 cycles = 100,000
   InitializeCriticalSection / DeleteCriticalSection cycles, on top of 64 live sections a thread).
   Each thread keeps a ring of 64 sections of its own and holds every one of them. A cycle takes the oldest:
   leaves it, deletes it, initialises it again (every second time with InitializeCriticalSectionAndSpinCount),
   and must get it with TryEnterCriticalSection at once: a new section whose slot were still another live
   section's (all of them held by their threads) could not be entered. Every 16th cycle goes through one
   long-lived section shared by all threads and adds to a plain counter there (its total must be exact).
   Every 500th cycle initialises a section twice without deleting it; every 1,000th deletes one while holding
   it and uses the structure again after a new InitializeCriticalSection.
   Then sections that were never initialised, only filled in as static data (as Wine's C runtime has them:
   {debug info, LockCount -1, 0, 0, 0, 0}) are entered by all threads at once for the first time, deleted and
   used again; the counters they guard must be exact.
   On the runtime before the change the 1,025th InitializeCriticalSection stops the program ("too many
   critical sections"). */
#include "common.h"

#define RING 64
static CRITICAL_SECTION shared;
static volatile LONG shared_plain;       /* written under `shared` only, with plain adds */
static LONG shared_expected;
static volatile LONG inits, deletes, try_failed;
static u32 n_cycles;
static CRITICAL_SECTION statics[4] = {
    {0, -1, 0, 0, 0, 0}, {0, -1, 0, 0, 0, 0}, {0, -1, 0, 0, 0, 0}, {0, -1, 0, 0, 0, 0}};
static volatile LONG static_plain[4];
static HANDLE go;

static void init_cs(CRITICAL_SECTION *cs, u32 n)
{
    if (n & 1) InitializeCriticalSectionAndSpinCount(cs, 4000); else InitializeCriticalSection(cs);
    InterlockedIncrement((LONG *)&inits);
}
static void del_cs(CRITICAL_SECTION *cs) { DeleteCriticalSection(cs); InterlockedIncrement((LONG *)&deletes); }

static DWORD WINAPI worker(LPVOID arg)
{
    u32 id = (u32)arg, c, k;
    CRITICAL_SECTION *ring = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, (RING + 2) * sizeof *ring);
    CRITICAL_SECTION *x = &ring[RING], *y = &ring[RING + 1];
    for (k = 0; k < RING; k++) {
        init_cs(&ring[k], k);
        if (!TryEnterCriticalSection(&ring[k])) InterlockedIncrement((LONG *)&try_failed);
    }
    WaitForSingleObject(go, INFINITE);
    for (c = 0; c < n_cycles; c++) {
        CRITICAL_SECTION *v = &ring[c % RING];
        LeaveCriticalSection(v);
        del_cs(v);
        init_cs(v, c + id);
        if (!TryEnterCriticalSection(v)) InterlockedIncrement((LONG *)&try_failed);   /* held from here on */
        if (c % 16 == 0) {
            EnterCriticalSection(&shared);
            EnterCriticalSection(&shared);                       /* (recursion) */
            shared_plain = shared_plain + 1;
            LeaveCriticalSection(&shared);
            LeaveCriticalSection(&shared);
        }
        if (c % 500 == 250) {                                    /* initialised twice, no delete between */
            init_cs(x, 0);
            init_cs(x, 1);
            if (!TryEnterCriticalSection(x)) InterlockedIncrement((LONG *)&try_failed);
            LeaveCriticalSection(x);
            del_cs(x);
        }
        if (c % 1000 == 500) {                                   /* deleted while held, then made again */
            init_cs(y, 0);
            EnterCriticalSection(y);
            del_cs(y);
            init_cs(y, 0);
            if (!TryEnterCriticalSection(y)) InterlockedIncrement((LONG *)&try_failed);
            LeaveCriticalSection(y);
            del_cs(y);
        }
    }
    for (k = 0; k < RING; k++) { LeaveCriticalSection(&ring[k]); del_cs(&ring[k]); }
    return 0;
}

static DWORD WINAPI static_worker(LPVOID arg)
{
    u32 rounds = (u32)arg, i;
    WaitForSingleObject(go, INFINITE);
    for (i = 0; i < rounds; i++) {
        CRITICAL_SECTION *cs = &statics[i & 3];
        if (i & 4) { if (!TryEnterCriticalSection(cs)) EnterCriticalSection(cs); } else EnterCriticalSection(cs);
        static_plain[i & 3] = static_plain[i & 3] + 1;
        LeaveCriticalSection(cs);
    }
    return 0;
}

static void run_threads(LPTHREAD_START_ROUTINE fn, u32 n, int same_arg, u32 arg)
{
    HANDLE h[64];
    u32 i;
    ResetEvent(go);
    for (i = 0; i < n; i++)
        h[i] = CreateThread(0, 0x10000, fn, (LPVOID)(same_arg ? arg : i), STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
    Sleep(50);
    SetEvent(go);
    WaitForMultipleObjects(n, h, TRUE, INFINITE);
    for (i = 0; i < n; i++) CloseHandle(h[i]);
}

void t_cs(int argc, char **argv)
{
    u32 nthreads = argc > 1 ? arg_num(argv[1]) : 8, t0 = now_us(), j;
    n_cycles = argc > 2 ? arg_num(argv[2]) : 12500;
    if (nthreads > 64) nthreads = 64;
    go = CreateEventA(0, TRUE, FALSE, 0);
    InitializeCriticalSection(&shared);
    shared_expected = (LONG)(nthreads * ((n_cycles + 15) / 16));
    run_threads(worker, nthreads, 0, 0);
    {
        Line l; l.n = 0;
        l_s(&l, "cs: "); l_u(&l, nthreads); l_s(&l, " threads x "); l_u(&l, n_cycles); l_s(&l, " cycles: ");
        l_u(&l, (u32)inits); l_s(&l, " InitializeCriticalSection, "); l_u(&l, (u32)deletes); l_s(&l, " DeleteCriticalSection, ");
        l_u(&l, (now_us() - t0) / 1000); l_s(&l, " ms"); l_out(&l);
    }
    CHECK2(inits >= (LONG)(nthreads * n_cycles), "every cycle ran (initialisations, cycles)", inits, nthreads * n_cycles);
    CHECK2(try_failed == 0, "a new section is free: TryEnterCriticalSection right after InitializeCriticalSection (failures)", try_failed, 0);
    CHECK2(shared_plain == shared_expected, "the long-lived section kept its counter exact (got, expected)", shared_plain, shared_expected);
    DeleteCriticalSection(&shared);

    /* sections that are static data, never initialised: first use by all threads at once */
    run_threads(static_worker, nthreads, 1, 40000);
    for (j = 0; j < 4; j++)
        CHECK2(static_plain[j] == (LONG)(nthreads * 10000), "a static section's counter is exact (got, expected)", static_plain[j], nthreads * 10000);
    /* deleted (as a C runtime does at its end) and used again */
    for (j = 0; j < 4; j++) { DeleteCriticalSection(&statics[j]); static_plain[j] = 0; }
    run_threads(static_worker, nthreads, 1, 40000);
    for (j = 0; j < 4; j++)
        CHECK2(static_plain[j] == (LONG)(nthreads * 10000), "a static section used again after DeleteCriticalSection (got, expected)", static_plain[j], nthreads * 10000);
    /* a thread that does not own a section cannot be let in by its own leave */
    {
        CRITICAL_SECTION a;
        InitializeCriticalSection(&a);
        EnterCriticalSection(&a);
        EnterCriticalSection(&a);
        LeaveCriticalSection(&a);
        CHECK(TryEnterCriticalSection(&a), "the owner enters again");
        LeaveCriticalSection(&a);
        LeaveCriticalSection(&a);
        DeleteCriticalSection(&a);
    }
    say_u("cs: total ms ", (now_us() - t0) / 1000);
}
