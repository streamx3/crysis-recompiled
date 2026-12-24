/* t_sleep0.c: mode "sleep0 [N [HANDOFFS]]": Sleep(0) (default 100,000 calls, then 2,000 hand-offs).
   1. N calls of Sleep(0) in a row, timed.
   2. a hand-off between two threads as engines write it: the main thread sets a flag and waits in a
      Sleep(0) loop until the worker has cleared it (the worker waits in a Sleep(0) loop for the flag): HANDOFFS
      round trips, timed.
   Passes when the calls take under 20 microseconds each on average and a round trip under 200 (Sleep(0) as a
   yield). With the 1 ms nap rule a call takes about 1.06 ms once the run of calls is four long. */
#include "common.h"

static volatile LONG flag, stop, handled;
static DWORD WINAPI worker(LPVOID arg)
{
    (void)arg;
    while (!stop) {
        while (!flag && !stop) Sleep(0);
        if (stop) break;
        handled++;
        flag = 0;
    }
    return 0;
}

void t_sleep0(int argc, char **argv)
{
    u32 n = argc > 1 ? arg_num(argv[1]) : 100000, hand = argc > 2 ? arg_num(argv[2]) : 2000, i, t0, us;
    Line l; l.n = 0;
    t0 = now_us();
    for (i = 0; i < n; i++) Sleep(0);
    us = now_us() - t0;
    l_s(&l, "sleep0: "); l_u(&l, n); l_s(&l, " calls of Sleep(0): "); l_u(&l, us / 1000); l_s(&l, " ms, ");
    l_u(&l, (u32)((unsigned long long)us * 1000 / (n ? n : 1))); l_s(&l, " ns a call"); l_out(&l);
    CHECK2(us / (n ? n : 1) < 20, "Sleep(0) returns at once (microseconds a call, limit 20)", us / (n ? n : 1), 20);

    HANDLE h = CreateThread(0, 0, worker, 0, 0, 0);
    Sleep(20);
    t0 = now_us();
    for (i = 0; i < hand; i++) {
        flag = 1;
        while (flag) Sleep(0);
    }
    us = now_us() - t0;
    stop = 1;
    WaitForSingleObject(h, 2000);
    l_s(&l, "sleep0: "); l_u(&l, hand); l_s(&l, " hand-offs through Sleep(0) loops: "); l_u(&l, us / 1000); l_s(&l, " ms, ");
    l_u(&l, us / (hand ? hand : 1)); l_s(&l, " us a round trip"); l_out(&l);
    CHECK2(handled == (LONG)hand, "every hand-off was taken once (taken, made)", handled, hand);
    CHECK2(us / (hand ? hand : 1) < 200, "a hand-off through Sleep(0) loops is not slowed (microseconds a round trip, limit 200)", us / (hand ? hand : 1), 200);
}
