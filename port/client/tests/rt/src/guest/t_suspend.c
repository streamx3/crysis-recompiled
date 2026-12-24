/* t_suspend.c: mode "suspend": SuspendThread / ResumeThread counts.
   1. a thread suspends itself (pseudo handle): it must stay suspended (50 ms) until another thread's
      ResumeThread, which returns 1; its own SuspendThread returns 0.
   2. the video player's pattern: a thread made with CREATE_SUSPENDED, its handle kept in a global, resumed,
      then suspending itself through that global at two places in a loop, 1,000 rounds each; another thread
      resumes it. Every ResumeThread that finds it suspended returns 1, and exactly 2,000 do.
   3. CREATE_SUSPENDED counts: SuspendThread on the not-yet-started thread returns 1, ResumeThread 2 (it must
      still not run), ResumeThread 1 (it runs), ResumeThread 0 after its end.
   4. another thread raises the count of a thread that is waiting in its own SuspendThread: 1, then
      ResumeThread 2 (still suspended), ResumeThread 1 (it goes on).
   5. the main thread suspends itself and a helper resumes it through a duplicated handle.
   6. SIMPLIFIED case: SuspendThread on a thread that is running fails with (DWORD)-1 and
      ERROR_NOT_SUPPORTED (the runtime logs one line a call), the thread runs on and ResumeThread returns 0.
   7. failures: no handle (ERROR_INVALID_HANDLE), a finished thread (ERROR_ACCESS_DENIED).
   On the runtime before the change SuspendThread did nothing and returned 0: checks 1 to 5 fail. */
#include "common.h"

static volatile LONG stage, rounds_done, self_ret = -2;
static HANDLE g_thread;                  /* the thread's own handle, as the video code keeps it */

static DWORD WINAPI self_suspender(LPVOID arg)
{
    (void)arg;
    stage = 1;
    self_ret = (LONG)SuspendThread(GetCurrentThread());
    stage = 2;
    return 0;
}
static int wait_stage(LONG want, u32 ms)
{
    u32 t0 = now_us();
    while (stage != want && now_us() - t0 < ms * 1000) Sleep(1);
    return stage == want;
}

static DWORD WINAPI video_like(LPVOID arg)
{
    u32 n = (u32)arg, i;
    stage = 1;
    for (i = 0; i < n; i++) {
        InterlockedIncrement((LONG *)&rounds_done);
        SuspendThread(g_thread);                    /* site 1 */
        InterlockedIncrement((LONG *)&rounds_done);
        SuspendThread(g_thread);                    /* site 2 */
    }
    stage = 2;
    return 7;
}
static DWORD WINAPI flag_thread(LPVOID arg) { (void)arg; stage = 5; return 9; }
static volatile LONG spin_count, spin_stop;
static DWORD WINAPI spinner(LPVOID arg) { (void)arg; while (!spin_stop) InterlockedIncrement((LONG *)&spin_count); return 0; }
static HANDLE main_dup;
static volatile LONG helper_ret = -2;
static DWORD WINAPI resume_main(LPVOID arg)
{
    (void)arg;
    u32 t0 = now_us();
    for (;;) {                                      /* until the main thread is in its SuspendThread */
        DWORD r = ResumeThread(main_dup);
        if (r == 1) { helper_ret = 1; break; }
        if (r != 0 || now_us() - t0 > 3000000) { helper_ret = (LONG)r; break; }
        Sleep(1);
    }
    return 0;
}

void t_suspend(int argc, char **argv)
{
    (void)argc; (void)argv;
    DWORD r, code;
    HANDLE h;
    /* 1 */
    stage = 0;
    h = CreateThread(0, 0, self_suspender, 0, 0, 0);
    CHECK(wait_stage(1, 2000), "1: the thread reached its SuspendThread");
    Sleep(50);
    CHECK2(stage == 1, "1: it stays suspended (stage after 50 ms)", stage, 1);
    r = ResumeThread(h);
    CHECK2(r == 1, "1: ResumeThread returns the count before, 1", r, 1);
    CHECK(wait_stage(2, 2000), "1: it goes on after ResumeThread");
    CHECK2(self_ret == 0, "1: its own SuspendThread returned 0", self_ret, 0);
    WaitForSingleObject(h, 2000);
    CloseHandle(h);

    /* 2 */
    {
        u32 n = 1000, resumed = 0, zero = 0, other = 0, t0 = now_us();
        stage = 0; rounds_done = 0;
        g_thread = CreateThread(0, 0, video_like, (LPVOID)n, CREATE_SUSPENDED, 0);
        Sleep(30);
        CHECK2(stage == 0, "2: a CREATE_SUSPENDED thread does not run before ResumeThread", stage, 0);
        r = ResumeThread(g_thread);
        CHECK2(r == 1, "2: the first ResumeThread returns 1", r, 1);
        while (resumed < 2 * n && now_us() - t0 < 20000000) {
            r = ResumeThread(g_thread);
            if (r == 1) resumed++; else if (r == 0) { zero++; Sleep(0); } else other++;
        }
        CHECK2(resumed == 2 * n, "2: ResumeThread found the thread suspended 2,000 times (got)", resumed, 2 * n);
        CHECK2(other == 0, "2: ResumeThread returned only 0 or 1 (others)", other, 0);
        CHECK2(WaitForSingleObject(g_thread, 5000) == 0, "2: the thread ended", 0, 0);
        CHECK2(rounds_done == (LONG)(2 * n), "2: every round ran once (rounds)", rounds_done, 2 * n);
        GetExitCodeThread(g_thread, &code);
        CHECK2(code == 7, "2: exit code", code, 7);
        Line l; l.n = 0;
        l_s(&l, "suspend: 2,000 self-suspensions resumed by another thread in "); l_u(&l, (now_us() - t0) / 1000);
        l_s(&l, " ms ("); l_u(&l, zero); l_s(&l, " ResumeThread calls found it running)"); l_out(&l);
        CloseHandle(g_thread);
    }

    /* 3 */
    stage = 0;
    h = CreateThread(0, 0, flag_thread, 0, CREATE_SUSPENDED, 0);
    r = SuspendThread(h);
    CHECK2(r == 1, "3: SuspendThread on a CREATE_SUSPENDED thread returns 1", r, 1);
    r = ResumeThread(h);
    CHECK2(r == 2, "3: ResumeThread returns 2", r, 2);
    Sleep(30);
    CHECK2(stage == 0, "3: it still does not run (count 1)", stage, 0);
    r = ResumeThread(h);
    CHECK2(r == 1, "3: ResumeThread returns 1", r, 1);
    CHECK2(WaitForSingleObject(h, 2000) == 0 && stage == 5, "3: it ran and ended", stage, 5);
    r = ResumeThread(h);
    CHECK2(r == 0, "3: ResumeThread on the ended thread returns 0", r, 0);
    SetLastError(0);
    r = SuspendThread(h);
    CHECK2(r == 0xffffffffu && GetLastError() == 5, "7: SuspendThread on an ended thread fails, ERROR_ACCESS_DENIED", r, GetLastError());
    CloseHandle(h);

    /* 4 */
    stage = 0; self_ret = -2;
    h = CreateThread(0, 0, self_suspender, 0, 0, 0);
    CHECK(wait_stage(1, 2000), "4: the thread reached its SuspendThread");
    Sleep(30);
    r = SuspendThread(h);
    CHECK2(r == 1, "4: SuspendThread on a self-suspended thread returns 1", r, 1);
    r = ResumeThread(h);
    CHECK2(r == 2, "4: ResumeThread returns 2", r, 2);
    Sleep(30);
    CHECK2(stage == 1, "4: still suspended at count 1", stage, 1);
    r = ResumeThread(h);
    CHECK2(r == 1, "4: ResumeThread returns 1", r, 1);
    CHECK(wait_stage(2, 2000), "4: it goes on");
    WaitForSingleObject(h, 2000);
    CloseHandle(h);

    /* 5 */
    {
        u32 t0 = now_us();
        CHECK(DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &main_dup, 0, FALSE, DUPLICATE_SAME_ACCESS), "5: DuplicateHandle");
        h = CreateThread(0, 0, resume_main, 0, 0, 0);
        r = SuspendThread(GetCurrentThread());
        CHECK2(r == 0, "5: the main thread's SuspendThread returns 0 once resumed", r, 0);
        WaitForSingleObject(h, 2000);
        CHECK2(helper_ret == 1, "5: the helper's ResumeThread found the main thread suspended (1)", helper_ret, 1);
        say_u("suspend: main thread suspended for us ", now_us() - t0);
        CloseHandle(h);
    }

    /* 6: SIMPLIFIED */
    {
        LONG a, b;
        h = CreateThread(0, 0, spinner, 0, 0, 0);
        Sleep(20);
        SetLastError(0);
        r = SuspendThread(h);
        CHECK2(r == 0xffffffffu && GetLastError() == 50, "6: SuspendThread on a running thread fails ((DWORD)-1, ERROR_NOT_SUPPORTED)", r, GetLastError());
        a = spin_count; Sleep(20); b = spin_count;
        CHECK2(b != a, "6: the thread runs on (documented simplification)", a, b);
        r = ResumeThread(h);
        CHECK2(r == 0, "6: ResumeThread then returns 0 (was not suspended)", r, 0);
        spin_stop = 1;
        WaitForSingleObject(h, 2000);
        CloseHandle(h);
    }
    /* 7 */
    SetLastError(0);
    r = SuspendThread((HANDLE)0x12344);
    CHECK2(r == 0xffffffffu && GetLastError() == 6, "7: SuspendThread without a handle fails, ERROR_INVALID_HANDLE", r, GetLastError());
    SetLastError(0);
    r = ResumeThread((HANDLE)0x12344);
    CHECK2(r == 0xffffffffu && GetLastError() == 6, "7: ResumeThread without a handle fails, ERROR_INVALID_HANDLE", r, GetLastError());
}
