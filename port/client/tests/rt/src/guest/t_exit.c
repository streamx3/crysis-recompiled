/* t_exit.c: the process stop (ExitProcess) with the two kinds of code that were outside it.
   mode "timerexit SEED": three periodic multimedia timers (timeSetEvent, 1 ms) and a chain of one-shot
     timers whose callbacks use the heap, a critical section, the debug output (the runtime's log) and a
     counter each; two worker threads do the same; after a random 5..60 ms the main thread calls
     ExitProcess(7). crt_d.dll's DLL_PROCESS_DETACH reads the counters twice, 30 ms apart: none may move (the
     timers' threads were stopped with the others), uses the heap and a file, and enters the critical
     section (or the process ends by the abandoned-section rule, one log line). With the runtime before
     the change the timers' callbacks went on running during the detach calls.
   mode "bridgeexit SEED": four threads call d3d9.dll!FakeD3DWork in a tight loop: a function made by the
     toolkit's Direct3D 9 bridge macro (tests/rt/src/host/fakebridge.c) that does host work under the device
     lock and the C library's locks; after a random 5..40 ms ExitProcess(7); crt_d.dll calls the same
     function at DLL_PROCESS_DETACH. With the macro as it was a thread could be stopped inside that work,
     holding those locks, and the detach call hung until the 10 s watchdog. */
#include "common.h"
#include <mmsystem.h>

#define NPROG 8
static volatile LONG progress[NPROG];
static CRITICAL_SECTION shared;
static volatile LONG shared_plain;

static void work(int slot, u32 n)
{
    HANDLE heap = GetProcessHeap();
    u8 *p = HeapAlloc(heap, 0, 40 + (n % 50) * 31);
    if (p) { p[0] = (u8)n; HeapFree(heap, 0, p); }
    EnterCriticalSection(&shared);
    shared_plain = shared_plain + 1;
    LeaveCriticalSection(&shared);
    if ((n & 15) == 0) OutputDebugStringA("timer tick");
    InterlockedIncrement((LONG *)&progress[slot]);
}
static void CALLBACK tick(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR a, DWORD_PTR b)
{
    (void)id; (void)msg; (void)a; (void)b;
    work((int)user, (u32)progress[user]);
}
static void CALLBACK once(UINT id, UINT msg, DWORD_PTR user, DWORD_PTR a, DWORD_PTR b)
{
    (void)id; (void)msg; (void)a; (void)b;
    work((int)user, (u32)progress[user]);
    timeSetEvent(1, 0, once, user, TIME_ONESHOT);       /* the next one of the chain */
}
static DWORD WINAPI worker(LPVOID arg)
{
    u32 n = 0;
    for (;;) work((int)(UINT_PTR)arg, n++);
}

void t_timer_exit(int argc, char **argv)
{
    u32 seed = argc > 1 ? arg_num(argv[1]) : 1, i;
    DArm a;
    InitializeCriticalSection(&shared);
    a.progress = progress; a.nprogress = NPROG; a.cs = &shared; a.use_bridge = 0;
    d_arm(&a);
    timeBeginPeriod(1);
    for (i = 0; i < 3; i++)
        CHECK(timeSetEvent(1, 0, tick, i, TIME_PERIODIC) != 0, "timeSetEvent (periodic)");
    CHECK(timeSetEvent(1, 0, once, 3, TIME_ONESHOT) != 0, "timeSetEvent (one shot)");
    for (i = 4; i < 6; i++) CreateThread(0, 0, worker, (LPVOID)(UINT_PTR)i, 0, 0);
    Sleep(5 + rng_next(&seed) % 56);
    {
        Line l; l.n = 0;
        l_s(&l, "timerexit: ticks before the exit:");
        for (i = 0; i < 4; i++) { l_s(&l, " "); l_u(&l, (u32)progress[i]); }
        l_out(&l);
    }
    ExitProcess(7);
}

/* (one call instruction through the import slot, `call [slot]`, as a program calls Direct3DCreate9: the
   translator makes that a direct call of the bridge's function. A call through a register would go through
   the runtime's thunk dispatcher, which counts itself into the runtime whatever the bridge's macro does.) */
static __attribute__((noinline)) DWORD call_bridge(DWORD n) { return FakeD3DWork(n) + 1; }
static DWORD WINAPI bridge_worker(LPVOID arg)
{
    u32 n = (u32)arg;
    for (;;) { call_bridge(n & 3); InterlockedIncrement((LONG *)&progress[n & 7]); }
    return 0;
}
void t_bridge_exit(int argc, char **argv)
{
    u32 seed = argc > 1 ? arg_num(argv[1]) : 1, i;
    DArm a;
    a.progress = progress; a.nprogress = NPROG; a.cs = 0; a.use_bridge = 1;
    d_arm(&a);
    for (i = 0; i < 4; i++) CreateThread(0, 0, bridge_worker, (LPVOID)i, 0, 0);
    Sleep(5 + rng_next(&seed) % 36);
    ExitProcess(7);
}
