/* t_pulse.c: mode "pulse [ROUNDS]": PulseEvent (default 200 rounds).
   A. manual-reset event, 6 threads waiting: one PulseEvent releases all 6 (every round, 200 rounds), and the
      event is reset afterwards (a wait with timeout 0 times out).
   B. auto-reset event, 6 threads waiting: each PulseEvent releases exactly one; with nobody waiting the pulse
      is lost (the event stays reset).
   C. a thread waiting for all of {auto-reset A, manual-reset M}: a pulse of A while M is not set releases
      nothing; with M set it releases the wait (result 0); A is reset after, M still set.
   D. a thread waiting for any of two events gets the pulsed one's index; a wait with a timeout is released
      by a pulse (not timed out).
   E. two threads pulsing and setting while four wait with short timeouts, 1 s: every wait returns 0 or
      WAIT_TIMEOUT, and no more auto-reset waits succeed than there were pulses and sets.
   "Waiting" is arranged by each waiter raising a counter right before its wait and the main thread sleeping
   10 ms after the counter is complete.
   On the runtime before the change: B's lost pulse stayed set (the next wait succeeded), and A released only
   the waiters that ran before the event was reset again. */
#include "common.h"

#define NW 6
static HANDLE ev, round_go[NW];
static volatile LONG ready, woken, waiter_stop;
static DWORD WINAPI waiter(LPVOID arg)
{
    u32 id = (u32)arg;
    for (;;) {
        WaitForSingleObject(round_go[id], INFINITE);
        if (waiter_stop) return 0;
        InterlockedIncrement((LONG *)&ready);
        DWORD r = WaitForSingleObject(ev, INFINITE);
        if (r == 0) InterlockedIncrement((LONG *)&woken);
    }
}
static int wait_count(volatile LONG *v, LONG want, u32 ms)
{
    u32 t0 = now_us();
    while (*v != want && now_us() - t0 < ms * 1000) Sleep(1);
    return *v == want;
}
static void arm_waiters(void)
{
    int i;
    ready = 0; woken = 0;
    for (i = 0; i < NW; i++) SetEvent(round_go[i]);
    wait_count(&ready, NW, 3000);
    Sleep(10);
}

static HANDLE c_a, c_m, c_x;
static volatile LONG c_res = -1, c_stage;
static DWORD WINAPI wait_all(LPVOID arg)
{
    (void)arg;
    HANDLE hs[2] = {c_a, c_m};
    c_stage = 1;
    c_res = (LONG)WaitForMultipleObjects(2, hs, TRUE, INFINITE);
    c_stage = 2;
    return 0;
}
static DWORD WINAPI wait_any(LPVOID arg)
{
    (void)arg;
    HANDLE hs[2] = {c_x, c_a};
    c_stage = 1;
    c_res = (LONG)WaitForMultipleObjects(2, hs, FALSE, 5000);
    c_stage = 2;
    return 0;
}

static HANDLE e_ev;
static volatile LONG e_stop, e_ok, e_timeout, e_other, e_signals;
static DWORD WINAPI e_waiter(LPVOID arg)
{
    (void)arg;
    while (!e_stop) {
        DWORD r = WaitForSingleObject(e_ev, 3);
        if (r == 0) InterlockedIncrement((LONG *)&e_ok);
        else if (r == WAIT_TIMEOUT) InterlockedIncrement((LONG *)&e_timeout);
        else InterlockedIncrement((LONG *)&e_other);
    }
    return 0;
}
static DWORD WINAPI e_pulser(LPVOID arg)
{
    u32 rng = (u32)arg, n = 0;
    while (!e_stop) {
        if (rng_next(&rng) & 1) PulseEvent(e_ev); else SetEvent(e_ev);
        InterlockedIncrement((LONG *)&e_signals);
        if ((++n & 63) == 0) Sleep(1);
    }
    return 0;
}

void t_pulse(int argc, char **argv)
{
    u32 rounds = argc > 1 ? arg_num(argv[1]) : 200, i, k, bad, t0 = now_us();
    HANDLE th[NW], h;
    for (i = 0; i < NW; i++) round_go[i] = CreateEventA(0, FALSE, FALSE, 0);
    ev = CreateEventA(0, TRUE, FALSE, 0);
    for (i = 0; i < NW; i++) th[i] = CreateThread(0, 0x10000, waiter, (LPVOID)i, STACK_SIZE_PARAM_IS_A_RESERVATION, 0);

    /* A */
    bad = 0;
    for (k = 0; k < rounds; k++) {
        arm_waiters();
        PulseEvent(ev);
        if (WaitForSingleObject(ev, 0) != WAIT_TIMEOUT) { bad++; ResetEvent(ev); }
        if (!wait_count(&woken, NW, 500)) {
            if (bad < 3) say_u("pulse: A: waiters released by one pulse of a manual-reset event: ", (u32)woken);
            bad++;
            SetEvent(ev); wait_count(&woken, NW, 2000); ResetEvent(ev);   /* (let the round end) */
        }
    }
    CHECK2(bad == 0, "A: a manual-reset pulse releases all 6 waiters and leaves the event reset (bad rounds, rounds)", bad, rounds);
    say_u("pulse: A done, ms ", (now_us() - t0) / 1000);

    /* B */
    CloseHandle(ev);
    ev = CreateEventA(0, FALSE, FALSE, 0);
    bad = 0;
    for (k = 0; k < rounds / 10 + 1; k++) {
        arm_waiters();
        for (i = 1; i <= NW; i++) {
            PulseEvent(ev);
            if (!wait_count(&woken, (LONG)i, 500)) bad++;
            Sleep(3);
            if (woken != (LONG)i) bad++;                         /* exactly one a pulse */
        }
        PulseEvent(ev);                                          /* nobody waits: lost */
        if (WaitForSingleObject(ev, 0) != WAIT_TIMEOUT) bad++;
    }
    CHECK2(bad == 0, "B: an auto-reset pulse releases exactly one waiter; with none waiting the event stays reset (bad)", bad, 0);
    waiter_stop = 1;
    for (i = 0; i < NW; i++) SetEvent(round_go[i]);
    WaitForMultipleObjects(NW, th, TRUE, 3000);
    say_u("pulse: B done, ms ", (now_us() - t0) / 1000);

    /* C */
    c_a = CreateEventA(0, FALSE, FALSE, 0);
    c_m = CreateEventA(0, TRUE, FALSE, 0);
    c_x = CreateEventA(0, FALSE, FALSE, 0);
    c_stage = 0; c_res = -1;
    h = CreateThread(0, 0, wait_all, 0, 0, 0);
    wait_count(&c_stage, 1, 2000); Sleep(10);
    PulseEvent(c_a);
    Sleep(20);
    CHECK2(c_stage == 1, "C: a pulse does not release a wait for all while the other object is not set", c_stage, 1);
    SetEvent(c_m);
    Sleep(20);
    CHECK2(c_stage == 1, "C: still waiting with only the manual-reset event set", c_stage, 1);
    PulseEvent(c_a);
    CHECK(wait_count(&c_stage, 2, 2000), "C: the pulse releases the wait for all once the other object is set");
    CHECK2(c_res == 0, "C: the wait's result is WAIT_OBJECT_0", c_res, 0);
    CHECK(WaitForSingleObject(c_a, 0) == WAIT_TIMEOUT, "C: the pulsed auto-reset event is reset");
    CHECK(WaitForSingleObject(c_m, 0) == 0, "C: the manual-reset event is still set");
    WaitForSingleObject(h, 2000); CloseHandle(h);

    /* D */
    c_stage = 0; c_res = -1;
    h = CreateThread(0, 0, wait_any, 0, 0, 0);
    wait_count(&c_stage, 1, 2000); Sleep(10);
    PulseEvent(c_a);
    CHECK(wait_count(&c_stage, 2, 2000), "D: a pulse releases a wait for any (with a timeout)");
    CHECK2(c_res == 1, "D: its result is the pulsed event's index", c_res, 1);
    WaitForSingleObject(h, 2000); CloseHandle(h);
    CHECK(PulseEvent((HANDLE)0x12344) == 0, "PulseEvent without an event handle fails");

    /* E */
    {
        HANDLE t[6];
        e_ev = CreateEventA(0, FALSE, FALSE, 0);
        for (i = 0; i < 4; i++) t[i] = CreateThread(0, 0x10000, e_waiter, 0, STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
        for (i = 4; i < 6; i++) t[i] = CreateThread(0, 0x10000, e_pulser, (LPVOID)(i * 7919), STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
        Sleep(1000);
        e_stop = 1;
        CHECK(WaitForMultipleObjects(6, t, TRUE, 5000) != WAIT_TIMEOUT, "E: every thread ended");
        CHECK2(e_other == 0, "E: waits returned only 0 or WAIT_TIMEOUT (others)", e_other, 0);
        CHECK2(e_ok <= e_signals, "E: no more successful waits than pulses and sets (waits, signals)", e_ok, e_signals);
        Line l; l.n = 0;
        l_s(&l, "pulse: E: "); l_u(&l, (u32)e_signals); l_s(&l, " pulses/sets, "); l_u(&l, (u32)e_ok); l_s(&l, " waits released, ");
        l_u(&l, (u32)e_timeout); l_s(&l, " timed out"); l_out(&l);
    }
    say_u("pulse: total ms ", (now_us() - t0) / 1000);
}
