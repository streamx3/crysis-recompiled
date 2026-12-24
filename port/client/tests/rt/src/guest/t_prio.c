/* t_prio.c: mode "prio": SetThreadPriority / GetThreadPriority.
   The value set is the value read back, for the calling thread and for other threads (running, and made
   suspended); a new thread starts at THREAD_PRIORITY_NORMAL whatever its maker has; values outside
   {-15, -2..2, 15} and handles that are no thread fail as documented.
   Then seven threads are left waiting with priorities idle, lowest, below normal, normal (after lowest),
   highest, time critical and untouched; the mode prints each one's thread id and "prio: HOLD" and waits
   0.7 s: the run script reads the host's nice value of each thread from /proc meanwhile and compares it with
   what the runtime's option thread_priority says it does on this host.
   On the runtime before the change GetThreadPriority returned 0 for everything. */
#include "common.h"

static HANDLE hold;
static volatile LONG child_prio = 99;
static DWORD WINAPI waiter(LPVOID arg) { (void)arg; WaitForSingleObject(hold, INFINITE); return 0; }
static DWORD WINAPI child(LPVOID arg) { (void)arg; child_prio = GetThreadPriority(GetCurrentThread()); return 0; }
static DWORD WINAPI maker(LPVOID arg)
{
    (void)arg;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    HANDLE h = CreateThread(0, 0, child, 0, 0, 0);
    WaitForSingleObject(h, 2000);
    CloseHandle(h);
    return 0;
}

void t_prio(int argc, char **argv)
{
    (void)argc; (void)argv;
    static const int vals[7] = {-15, -2, -1, 0, 1, 2, 15};
    static const char *const names[7] = {"idle", "lowest", "below", "normal-after-lowest", "highest", "critical", "untouched"};
    static const int final[7] = {-15, -2, -1, 0, 2, 15, 0};
    HANDLE h[7], me = GetCurrentThread(), m;
    DWORD id[7];
    int i;
    hold = CreateEventA(0, TRUE, FALSE, 0);
    CHECK2(GetThreadPriority(me) == 0, "the main thread starts at THREAD_PRIORITY_NORMAL", GetThreadPriority(me), 0);
    for (i = 0; i < 7; i++) {
        CHECK2(SetThreadPriority(me, vals[i]), "SetThreadPriority on the calling thread", vals[i], GetLastError());
        CHECK2(GetThreadPriority(me) == vals[i], "GetThreadPriority reads the value back (got, set)", GetThreadPriority(me), vals[i]);
    }
    SetThreadPriority(me, 0);
    SetLastError(0);
    CHECK2(!SetThreadPriority(me, 7) && GetLastError() == 87, "an undefined value fails, ERROR_INVALID_PARAMETER", GetLastError(), 87);
    CHECK2(GetThreadPriority(me) == 0, "... and leaves the priority as it was", GetThreadPriority(me), 0);
    SetLastError(0);
    CHECK2(!SetThreadPriority((HANDLE)0x12344, 1) && GetLastError() == 6, "no thread handle: ERROR_INVALID_HANDLE", GetLastError(), 6);
    SetLastError(0);
    CHECK2(GetThreadPriority((HANDLE)0x12344) == 0x7fffffff && GetLastError() == 6, "GetThreadPriority without a thread: THREAD_PRIORITY_ERROR_RETURN", GetThreadPriority((HANDLE)0x12344), GetLastError());
    /* a new thread starts at normal, whatever its maker has */
    m = CreateThread(0, 0, maker, 0, 0, 0);
    WaitForSingleObject(m, 3000);
    CloseHandle(m);
    CHECK2(child_prio == 0, "a thread made by a lowest-priority thread starts at normal", child_prio, 0);
    /* other threads: one made suspended (set before it runs), the rest running */
    for (i = 0; i < 7; i++) {
        h[i] = CreateThread(0, 0, waiter, 0, i == 0 ? CREATE_SUSPENDED : 0, &id[i]);
        CHECK2(GetThreadPriority(h[i]) == 0, "a new thread's priority is normal", GetThreadPriority(h[i]), 0);
    }
    SetThreadPriority(h[0], THREAD_PRIORITY_IDLE);
    ResumeThread(h[0]);
    Sleep(30);
    SetThreadPriority(h[1], THREAD_PRIORITY_LOWEST);
    SetThreadPriority(h[2], THREAD_PRIORITY_BELOW_NORMAL);
    SetThreadPriority(h[3], THREAD_PRIORITY_LOWEST);
    SetThreadPriority(h[3], THREAD_PRIORITY_NORMAL);
    SetThreadPriority(h[4], THREAD_PRIORITY_HIGHEST);
    SetThreadPriority(h[5], THREAD_PRIORITY_TIME_CRITICAL);
    for (i = 0; i < 7; i++) {
        Line l; l.n = 0;
        CHECK2(GetThreadPriority(h[i]) == final[i], "another thread's priority reads back (got, set)", GetThreadPriority(h[i]), final[i]);
        l_s(&l, "prio: thread "); l_s(&l, names[i]); l_s(&l, " id="); l_x(&l, id[i]); l_s(&l, " priority="); l_i(&l, final[i]); l_out(&l);
    }
    say("prio: HOLD");
    Sleep(700);
    SetEvent(hold);
    WaitForMultipleObjects(7, h, TRUE, 3000);
}
