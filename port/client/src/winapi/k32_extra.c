/* k32_extra.c: kernel32 functions the Crysis server path (15 modules, Wine's msvcr80/msvcp80) needs and
   AntiStatic's runtime (d25ba47) lacks: fiber-local storage, memory and process figures, power status,
   synchronisation helpers, delay-load resolution, time-zone conversion, wide date/time formats, console
   helpers. Host code only. Every simplification against Windows is marked SIMPLIFIED. */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <time.h>
#include <sched.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/sysinfo.h>
#include <sys/syscall.h>
#include <linux/membarrier.h>
#include "winapi.h"

/* ================================================================ fiber-local storage
   No fibers here (ConvertThreadToFiber is not offered), so FLS behaves as TLS with destructors:
   FlsAlloc(cb) gives an index (FLS_OUT_OF_INDEXES 0xffffffff when none is left), values are per
   thread, the callback runs with a thread's non-zero value when that thread ends (link wrap of the
   runtime's tls_thread_end, which sync.c calls on every guest thread exit) and, for every thread's
   value, when FlsFree releases the index (as Windows' RtlFlsFree). 128 indexes (Windows: 128 in XP-era
   layouts, 4080 since Vista: SIMPLIFIED count). */
#define FLS_MAX 128
typedef struct FlsBlock { uint32_t v[FLS_MAX]; struct FlsBlock *next; int dead; } FlsBlock;
static pthread_mutex_t fls_lock = PTHREAD_MUTEX_INITIALIZER;
static uint32_t fls_cb[FLS_MAX];
static uint8_t fls_used[FLS_MAX];
static FlsBlock *fls_all;
static __thread FlsBlock *fls_mine;

static FlsBlock *fls_block(void)
{
    if (!fls_mine) {
        fls_mine = calloc(1, sizeof *fls_mine);
        pthread_mutex_lock(&fls_lock);
        fls_mine->next = fls_all;
        fls_all = fls_mine;
        pthread_mutex_unlock(&fls_lock);
    }
    return fls_mine;
}

API(KERNEL32, FlsAlloc, 1)
{
    pthread_mutex_lock(&fls_lock);
    for (uint32_t i = 0; i < FLS_MAX; i++)
        if (!fls_used[i]) {
            fls_used[i] = 1;
            fls_cb[i] = ARG(0);
            for (FlsBlock *b = fls_all; b; b = b->next)
                b->v[i] = 0;
            pthread_mutex_unlock(&fls_lock);
            set_last_error(0);
            return i;
        }
    pthread_mutex_unlock(&fls_lock);
    set_last_error(8);                  /* ERROR_NOT_ENOUGH_MEMORY, as Windows when the indexes run out */
    return 0xffffffffu;
}
API(KERNEL32, FlsGetValue, 1)
{
    uint32_t i = ARG(0);
    if (i >= FLS_MAX || !fls_used[i]) { set_last_error(87); return 0; }
    set_last_error(0);
    return fls_block()->v[i];
}
API(KERNEL32, FlsSetValue, 2)
{
    uint32_t i = ARG(0);
    if (i >= FLS_MAX || !fls_used[i]) { set_last_error(87); return 0; }
    fls_block()->v[i] = ARG(1);
    return 1;
}
API(KERNEL32, FlsFree, 1)
{
    uint32_t i = ARG(0);
    pthread_mutex_lock(&fls_lock);
    if (i >= FLS_MAX || !fls_used[i]) { pthread_mutex_unlock(&fls_lock); set_last_error(87); return 0; }
    uint32_t cb = fls_cb[i];
    uint32_t vals[256];
    int n = 0;
    for (FlsBlock *b = fls_all; b; b = b->next) {
        if (b->v[i] && n < 256) vals[n++] = b->v[i];
        b->v[i] = 0;
    }
    fls_used[i] = 0;
    fls_cb[i] = 0;
    pthread_mutex_unlock(&fls_lock);
    if (cb)
        for (int k = 0; k < n; k++)
            guest_call(c, cb, 1, vals[k]);
    return 1;
}
void __real_tls_thread_end(CPU *c);
void __wrap_tls_thread_end(CPU *c)
{
    FlsBlock *b = fls_mine;
    if (b) {
        for (uint32_t i = 0; i < FLS_MAX; i++) {
            pthread_mutex_lock(&fls_lock);
            uint32_t v = b->v[i], cb = fls_used[i] ? fls_cb[i] : 0;
            b->v[i] = 0;
            pthread_mutex_unlock(&fls_lock);
            if (v && cb)
                guest_call(c, cb, 1, v);
        }
    }
    __real_tls_thread_end(c);
}

/* ================================================================ memory and process figures */
/* host memory from sysinfo(2); physical figures capped at 4 GB (a 32-bit Windows box), page file =
   physical + swap (each capped), virtual = the 2 GB user space of 32-bit XP (0x7ffe0000, what GetVersion's
   XP answer implies even though the exe is large-address aware) minus what the program has mapped.
   With the runtime's range above 2 GB in use (option arena_high) virtual = 4 GB less 128 KB (0xfffe0000),
   what 64-bit Windows reports to a large-address-aware 32-bit program (the engine's "4095MB virtual memory"
   under Proton), and available = what the two ranges still have free. */
#define GB4 0x100000000ull
static uint32_t mem_load;            /* percent in use, from the host's uncapped figures */
static void host_mem(uint64_t *tot, uint64_t *avail, uint64_t *ptot, uint64_t *pavail)
{
    struct sysinfo si;
    sysinfo(&si);
    uint64_t u = si.mem_unit ? si.mem_unit : 1;
    uint64_t t = (uint64_t)si.totalram * u, a = ((uint64_t)si.freeram + si.bufferram) * u;
    /* MemAvailable is the host's own "available" figure (free + reclaimable cache) */
    FILE *f = fopen("/proc/meminfo", "r");
    if (f) {
        char line[256];
        unsigned long long kb;
        while (fgets(line, sizeof line, f))
            if (sscanf(line, "MemAvailable: %llu kB", &kb) == 1) { a = kb * 1024ull; break; }
        fclose(f);
    }
    uint64_t st = (uint64_t)si.totalswap * u, sf = (uint64_t)si.freeswap * u;
    mem_load = t ? (uint32_t)((t - (a < t ? a : t)) * 100 / t) : 0;
    if (t > GB4) t = GB4 - 0x100000ull;   /* (1 MB below 4 GB: a real 4 GB machine never reports a whole 4096 MB,
                                           and the engine's "installed" figure is MB + 1, which printed 4097MB) */
    if (a > t) a = t;
    if (st > GB4) st = GB4;
    if (sf > st) sf = st;
    *tot = t; *avail = a; *ptot = t + st; *pavail = a + sf;
}
/* (mem_mapped: every region; mem_ranges with a table of 1,024 missed the rest once a heap had many segments) */
static uint64_t guest_mapped(void) { return mem_mapped(); }
#define VIRT_TOTAL (mem_high() ? 0xfffe0000ull : 0x7ffe0000ull)
static uint64_t virt_avail(void)
{
    if (mem_high())
        return mem_room();
    uint64_t used = guest_mapped();
    return used < VIRT_TOTAL ? VIRT_TOTAL - used : 0;
}
API(KERNEL32, GlobalMemoryStatusEx, 1)
{
    uint32_t p = ARG(0);
    if (R32(p) != 64) { set_last_error(87); return 0; }     /* dwLength must be sizeof(MEMORYSTATUSEX) */
    uint64_t t, a, pt, pa;
    host_mem(&t, &a, &pt, &pa);
    W32(p + 4, mem_load);                                    /* dwMemoryLoad */
    W64(p + 8, t);  W64(p + 16, a);
    W64(p + 24, pt); W64(p + 32, pa);
    W64(p + 40, VIRT_TOTAL); W64(p + 48, virt_avail());
    W64(p + 56, 0);                                          /* ullAvailExtendedVirtual: always 0 */
    return 1;
}
/* the runtime's GlobalMemoryStatus (weak) answers PORT_MEMORY_MB; this one is the host's, with Windows'
   rule for 32-bit callers: every figure capped at 2 GB - 1 (MEMORYSTATUS has SIZE_T fields); a program
   linked large-address-aware gets them up to 4 GB - 1 (the function's documentation, as remembered: not
   verified on Windows here), which is what the range above 2 GB stands for */
API(KERNEL32, GlobalMemoryStatus, 1)
{
    uint32_t p = ARG(0);
    uint64_t t, a, pt, pa;
    host_mem(&t, &a, &pt, &pa);
    uint64_t cap = mem_high() ? 0xffffffffull : 0x7fffffffull;
#define CAP2(v) ((uint32_t)((v) > cap ? cap : (v)))
    W32(p, 32);
    W32(p + 4, mem_load);
    W32(p + 8, CAP2(t)); W32(p + 12, CAP2(a));
    W32(p + 16, CAP2(pt)); W32(p + 20, CAP2(pa));
    W32(p + 24, (uint32_t)VIRT_TOTAL); W32(p + 28, (uint32_t)virt_avail());
#undef CAP2
    return 0;
}

static uint64_t ft_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return wa_filetime(t.tv_sec, t.tv_nsec);
}
/* (process, creation, exit, kernel, user): only this process (the pseudo handle or its id's handle).
   Creation = now - time since the runtime started (now_ms); kernel/user from getrusage(RUSAGE_SELF),
   which counts the host runtime's own work too (SIMPLIFIED: Windows counts the process, which is the
   same thing here, but the host's translation overhead is included). Exit time 0 while running. */
API(KERNEL32, GetProcessTimes, 5)
{
    uint32_t h = ARG(0);
    if (h != 0xffffffffu) { set_last_error(6); return 0; }
    struct rusage ru;
    getrusage(RUSAGE_SELF, &ru);
    uint64_t created = ft_now() - (uint64_t)(now_ms() * 10000.0);
    W64(ARG(1), created);
    W64(ARG(2), 0);
    W64(ARG(3), (uint64_t)ru.ru_stime.tv_sec * 10000000ull + (uint64_t)ru.ru_stime.tv_usec * 10ull);
    W64(ARG(4), (uint64_t)ru.ru_utime.tv_sec * 10000000ull + (uint64_t)ru.ru_utime.tv_usec * 10ull);
    return 1;
}

/* SYSTEM_POWER_STATUS: AC online, no system battery (BatteryFlag 128), unknown percentage/lifetimes */
API(KERNEL32, GetSystemPowerStatus, 1)
{
    uint32_t p = ARG(0);
    W8(p, 1);                           /* ACLineStatus: online */
    W8(p + 1, 128);                     /* BatteryFlag: no system battery */
    W8(p + 2, 255);                     /* BatteryLifePercent: unknown */
    W8(p + 3, 0);                       /* SystemStatusFlag (Reserved1 on XP) */
    W32(p + 4, 0xffffffffu);            /* BatteryLifeTime: unknown */
    W32(p + 8, 0xffffffffu);            /* BatteryFullLifeTime: unknown */
    return 1;
}

/* the runtime says Windows XP 32-bit (GetVersion): no WOW64 there, so these fail as on 32-bit Windows */
API(KERNEL32, GetSystemWow64DirectoryA, 2) { set_last_error(120); return 0; }   /* ERROR_CALL_NOT_IMPLEMENTED */
API(KERNEL32, GetSystemWow64DirectoryW, 2) { set_last_error(120); return 0; }

/* ================================================================ synchronisation */
/* (to signal, to wait on, ms, alertable): signal an event (SetEvent), mutex (ReleaseMutex) or semaphore
   (ReleaseSemaphore by 1), then wait as WaitForSingleObjectEx. SIMPLIFIED: the two steps are separate
   calls under the runtime's kernel lock, not one atomic kernel operation (a waiter woken by the signal
   may run before this thread starts waiting; no lost wake-up for events/semaphores). */
API(KERNEL32, SignalObjectAndWait, 4)
{
    uint32_t s = ARG(0), w = ARG(1), ms = ARG(2), alert = ARG(3);
    uint32_t ok;
    switch (handle_type(s)) {
    case H_EVENT: ok = WA_CALL(c, w_KERNEL32_SetEvent, s); break;
    case H_MUTEX: ok = WA_CALL(c, w_KERNEL32_ReleaseMutex, s); if (!ok) { set_last_error(288); return 0xffffffffu; } break;
    case H_SEMAPHORE: ok = WA_CALL(c, w_KERNEL32_ReleaseSemaphore, s, 1, 0); if (!ok) { set_last_error(298); return 0xffffffffu; } break;
    default: set_last_error(6); return 0xffffffffu;   /* WAIT_FAILED, ERROR_INVALID_HANDLE */
    }
    (void)ok;
    return WA_CALL(c, w_KERNEL32_WaitForSingleObjectEx, w, ms, alert);
}

/* CREATE_EVENT_MANUAL_RESET 1, CREATE_EVENT_INITIAL_SET 2; the runtime's events are unnamed (a name is
   logged and ignored, as its CreateEventA does) */
API(KERNEL32, CreateEventExW, 4)
{
    char b[256];
    if (ARG(1)) LOG(LOG_THREAD, "CreateEventExW(\"%s\"): name ignored", gwstr(ARG(1), b, sizeof b));
    return WA_CALL(c, w_KERNEL32_CreateEventA, ARG(0), (ARG(2) & 1) != 0, (ARG(2) & 2) != 0, 0);
}
API(KERNEL32, CreateEventExA, 4)
{
    return WA_CALL(c, w_KERNEL32_CreateEventA, ARG(0), (ARG(2) & 1) != 0, (ARG(2) & 2) != 0, 0);
}
/* (sa, initial, max, name, flags, access) */
API(KERNEL32, CreateSemaphoreExW, 6)
{
    return WA_CALL(c, w_KERNEL32_CreateSemaphoreA, ARG(0), ARG(1), ARG(2), 0);
}
API(KERNEL32, CreateSemaphoreW, 4)
{
    return WA_CALL(c, w_KERNEL32_CreateSemaphoreA, ARG(0), ARG(1), ARG(2), 0);
}

/* INIT_ONCE (one pointer): low 2 bits 0 = not run, 1 = running, 2 = done (context in the upper bits),
   as Windows' RTL_RUN_ONCE. fn(once, param, &context) is a guest stdcall BOOL function. */
static pthread_mutex_t once_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t once_cond = PTHREAD_COND_INITIALIZER;
API(KERNEL32, InitOnceExecuteOnce, 4)
{
    uint32_t once = ARG(0), fn = ARG(1), param = ARG(2), ctx = ARG(3);
    pthread_mutex_lock(&once_lock);
    for (;;) {
        uint32_t v = R32(once);
        if ((v & 3) == 2) {
            pthread_mutex_unlock(&once_lock);
            if (ctx) W32(ctx, v & ~3u);
            return 1;
        }
        if ((v & 3) == 0) break;
        rt_cond_wait(&once_cond, &once_lock);   /* (a process stop: the thread ends its wait here) */
    }
    W32(once, 1);
    pthread_mutex_unlock(&once_lock);
    uint32_t cbox = galloc(4);
    W32(cbox, 0);
    uint32_t r = guest_call(c, fn, 3, once, param, cbox);
    uint32_t cv = R32(cbox);
    gfree(cbox);
    pthread_mutex_lock(&once_lock);
    W32(once, r ? ((cv & ~3u) | 2u) : 0);
    pthread_cond_broadcast(&once_cond);
    pthread_mutex_unlock(&once_lock);
    if (r && ctx) W32(ctx, cv & ~3u);
    return r ? 1 : 0;
}

/* milliseconds since the runtime started (the runtime's GetTickCount counts from there too) */
API(KERNEL32, GetTickCount64, 0)
{
    uint64_t t = (uint64_t)now_ms();
    c->edx = (uint32_t)(t >> 32);
    return (uint32_t)t;
}
/* the host CPU this thread runs on, folded into the processor count GetSystemInfo reports */
API(KERNEL32, GetCurrentProcessorNumber, 0)
{
    uint32_t si = galloc(36);
    WA_CALL(c, w_KERNEL32_GetSystemInfo, si);
    uint32_t n = R32(si + 20);
    gfree(si);
    int cpu = sched_getcpu();
    return (uint32_t)(cpu < 0 ? 0 : cpu) % (n ? n : 1);
}
/* Windows makes every processor running this process's threads flush its write buffers: the host's
   membarrier(PRIVATE_EXPEDITED) does the same (registered on first use); a full fence if unavailable */
API(KERNEL32, FlushProcessWriteBuffers, 0)
{
    static int state;                   /* 0 unknown, 1 membarrier works, -1 not available */
    if (state == 0)
        state = syscall(SYS_membarrier, MEMBARRIER_CMD_REGISTER_PRIVATE_EXPEDITED, 0, 0) == 0 ? 1 : -1;
    if (state < 0 || syscall(SYS_membarrier, MEMBARRIER_CMD_PRIVATE_EXPEDITED, 0, 0) != 0)
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
    return 0;
}

/* Thread-pool timers and waits (Wine's msvcp80 imports them from shared msvcp code; msvcp80's own
   exports do not use them as far as checked: not reached). NOT IMPLEMENTED: creating one fails with
   ERROR_NOT_SUPPORTED, so no object exists that the other calls could act on; they do nothing.
   Listed in REPORT.md as not done. */
API(KERNEL32, CreateThreadpoolTimer, 3) { LOG(LOG_ALWAYS, "CreateThreadpoolTimer: not supported"); set_last_error(50); return 0; }
API(KERNEL32, CreateThreadpoolWait, 3) { LOG(LOG_ALWAYS, "CreateThreadpoolWait: not supported"); set_last_error(50); return 0; }
API(KERNEL32, SetThreadpoolTimer, 4) { return 0; }
API(KERNEL32, SetThreadpoolWait, 3) { return 0; }
API(KERNEL32, CloseThreadpoolTimer, 1) { return 0; }
API(KERNEL32, CloseThreadpoolWait, 1) { return 0; }
API(KERNEL32, WaitForThreadpoolTimerCallbacks, 2) { return 0; }
API(KERNEL32, FreeLibraryWhenCallbackReturns, 2) { return 0; }   /* (only valid inside a callback: none runs) */

/* ================================================================ delay loading
   ResolveDelayLoadedAPI(module base, IMAGE_DELAYLOAD_DESCRIPTOR *, failure dll hook, failure system hook,
   IAT slot, flags): loads the DLL through the runtime's LoadLibraryA (once: the handle is kept at
   ModuleHandleRVA), finds the function through the runtime's GetProcAddress (by name or ordinal), writes
   it into the slot and returns it. The name entry is INT + (slot - IAT), signed: Wine's descriptors in its
   builtin msvcr80 point one past the tables' terminators, Windows' at their starts; the same formula
   serves both (scripts/delayimports.py). On failure: SIMPLIFIED: the failure hooks are not called (Wine
   passes its DelayLoadFailureHook, which returns NULL, so the program would jump to 0); the run stops
   with the DLL and function named instead. */
API(KERNEL32, ResolveDelayLoadedAPI, 6)
{
    uint32_t base = ARG(0), d = ARG(1), slot = ARG(4);
    uint32_t attrs = R32(d);
    uint32_t rv = (attrs & 1) ? base : 0;    /* RVA-based (1) or VA-based (0, old VC6 format) */
    uint32_t name = rv + R32(d + 4), phmod = rv + R32(d + 8), iat = rv + R32(d + 12), intab = rv + R32(d + 16);
    int32_t off = (int32_t)(slot - iat);
    uint32_t ent = R32(intab + off);
    uint32_t h = R32(phmod);
    if (!h) {
        h = WA_CALL(c, w_KERNEL32_LoadLibraryA, name);
        if (h) W32(phmod, h);
    }
    char what[300];
    if (ent & 0x80000000u) snprintf(what, sizeof what, "#%u", ent & 0xffffu);
    else snprintf(what, sizeof what, "%s", gstr(rv + ent + 2));
    uint32_t proc = 0;
    if (h)
        proc = WA_CALL(c, w_KERNEL32_GetProcAddress, h, (ent & 0x80000000u) ? (ent & 0xffffu) : rv + ent + 2);
    LOG(LOG_API, "ResolveDelayLoadedAPI(%s!%s) -> %x", gstr(name), what, proc);
    if (!proc)
        fatal("delay-loaded %s!%s is not available (%s)", gstr(name), what, h ? "no such function" : "DLL not found");
    W32(slot, proc);
    return proc;
}
/* (dll name, function name): Windows returns a stub for some known system functions, else NULL (Wine
   returns NULL); NULL here, logged */
API(KERNEL32, DelayLoadFailureHook, 2)
{
    LOG(LOG_ALWAYS, "DelayLoadFailureHook(%s, %s) -> NULL", ARG(0) ? gstr(ARG(0)) : "?",
        ARG(1) < 0x10000u ? "(ordinal)" : gstr(ARG(1)));
    return 0;
}

/* ================================================================ time */
static int is_leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
static int mdays(int y, int m) { static const int d[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}; return m == 2 && is_leap(y) ? 29 : d[m - 1]; }
static int64_t days_from_civil(int y, int m, int d)
{
    struct tm t = {0};
    t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d;
    return (int64_t)timegm(&t) / 86400;
}
/* a transition date of TIME_ZONE_INFORMATION (SYSTEMTIME at s) in year y, as seconds since 1970 of
   that local wall time; wYear 0 = "wDay-th wDayOfWeek of wMonth" (5 = last) */
static int64_t transition(uint32_t s, int y)
{
    int mon = R16(s + 2), dow = R16(s + 4), wd = R16(s + 6);
    int day;
    if (R16(s)) day = wd;
    else {
        int first_dow = (int)((days_from_civil(y, mon, 1) + 4) % 7);   /* 1970-01-01 was a Thursday */
        if (first_dow < 0) first_dow += 7;
        day = 1 + (dow - first_dow + 7) % 7 + 7 * (wd - 1);
        while (day > mdays(y, mon)) day -= 7;
    }
    return days_from_civil(y, mon, day) * 86400 + R16(s + 8) * 3600 + R16(s + 10) * 60 + R16(s + 12);
}
static void put_st(uint32_t p, int64_t secs, int ms)
{
    time_t t = (time_t)secs;
    struct tm tm;
    gmtime_r(&t, &tm);
    W16(p, tm.tm_year + 1900); W16(p + 2, tm.tm_mon + 1); W16(p + 4, tm.tm_wday); W16(p + 6, tm.tm_mday);
    W16(p + 8, tm.tm_hour); W16(p + 10, tm.tm_min); W16(p + 12, tm.tm_sec); W16(p + 14, ms);
}
/* (TIME_ZONE_INFORMATION * or NULL, UTC SYSTEMTIME *, local SYSTEMTIME *). NULL: the host's zone
   (localtime_r, the same zone the runtime's GetLocalTime uses). Otherwise Windows' rule: local = UTC -
   (Bias + StandardBias), or - (Bias + DaylightBias) between DaylightDate and StandardDate of that year
   when StandardDate.wMonth != 0. */
API(KERNEL32, SystemTimeToTzSpecificLocalTime, 3)
{
    uint32_t tz = ARG(0), u = ARG(1), out = ARG(2);
    int y = R16(u), mo = R16(u + 2), d = R16(u + 6);
    if (mo < 1 || mo > 12 || d < 1 || d > mdays(y, mo) || R16(u + 8) > 23 || R16(u + 10) > 59 || R16(u + 12) > 59 || R16(u + 14) > 999) {
        set_last_error(87);
        return 0;
    }
    int64_t secs = days_from_civil(y, mo, d) * 86400 + R16(u + 8) * 3600 + R16(u + 10) * 60 + R16(u + 12);
    if (!tz) {
        time_t t = (time_t)secs;
        struct tm tm;
        localtime_r(&t, &tm);
        put_st(out, secs + tm.tm_gmtoff, R16(u + 14));
        return 1;
    }
    int32_t bias = (int32_t)R32(tz), sbias = (int32_t)R32(tz + 84), dbias = (int32_t)R32(tz + 168);
    uint32_t sdate = tz + 68, ddate = tz + 152;
    int32_t use = bias + sbias;
    if (R16(sdate + 2) && R16(ddate + 2)) {
        int64_t lstd = secs - (int64_t)(bias + sbias) * 60, ldst = secs - (int64_t)(bias + dbias) * 60;
        int64_t ds = transition(ddate, y), ss = transition(sdate, y);
        int in_dst = ds < ss ? (lstd >= ds && ldst < ss) : !(ldst >= ss && lstd < ds);   /* southern hemisphere: wraps */
        if (in_dst) use = bias + dbias;
    }
    put_st(out, secs - (int64_t)use * 60, R16(u + 14));
    return 1;
}

/* wide forms of the runtime's GetDateFormatA / GetTimeFormatA (lcid, flags, SYSTEMTIME *, format, buf,
   len): the A function formats into a scratch buffer, the result is widened; a wide format string is
   narrowed first (Latin-1, as the runtime's other W functions) */
static uint32_t date_w(CPU *c, void (*fa)(CPU *))
{
    uint32_t fmt = 0, tmp = galloc(256);
    if (ARG(3)) {
        char f[256];
        gwstr(ARG(3), f, sizeof f);
        fmt = gstrdup(f);
    }
    uint32_t n = wa_call(c, fa, 6, (uint32_t[]){ARG(0), ARG(1), ARG(2), fmt, tmp, 256});
    uint32_t r = n;
    if (n && ARG(5)) {
        if (ARG(5) < n) { set_last_error(122); r = 0; }
        else gwput(ARG(4), gptr(tmp), ARG(5));
    }
    if (fmt) gfree(fmt);
    gfree(tmp);
    return r;
}
void w_KERNEL32_GetDateFormatA(CPU *c);
void w_KERNEL32_GetTimeFormatA(CPU *c);
API(KERNEL32, GetDateFormatW, 6) { return date_w(c, w_KERNEL32_GetDateFormatA); }
API(KERNEL32, GetTimeFormatW, 6) { return date_w(c, w_KERNEL32_GetTimeFormatA); }

/* ================================================================ console */
/* a console handle is a std handle that is a terminal on the host (a redirected std handle is a file or
   pipe on Windows too, for which this is FALSE) */
API(KERNEL32, VerifyConsoleIoHandle, 1)
{
    WaFile *f = wa_file(ARG(0));
    return f && f->is_std && isatty(f->fd);
}
API(KERNEL32, SetConsoleTitleA, 1)
{
    LOG(LOG_API, "SetConsoleTitleA(\"%s\")", ARG(0) ? gstr(ARG(0)) : "");
    return 1;
}
API(KERNEL32, GetConsoleTitleA, 2) { if (ARG(1)) W8(ARG(0), 0); return 0; }
