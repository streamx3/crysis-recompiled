/* port_stall.c (port/client/gameplay): measurement only. A host thread looks at the count of presented frames every
   20 ms; when no frame was presented for more than 1 s, it logs, once frames come again (or every 10 s while none
   come), "stall: at t S s, D s without a frame (frame N)", t being the seconds since the program started.
   Every 30 s it logs "frames30: t S s, frames N (+K in the last 30 s), longest gap G ms". Reads only; changes
   nothing the program sees. Off with CRYCLI_STALL=0. */
#include <pthread.h>
#include <stdlib.h>
#include <time.h>
#include "runtime.h"

static double mono(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static void *stall_thread(void *a)
{
    (void)a;
    double t0 = mono(), last_t = t0, next30 = t0 + 30, reported = 0, longest = 0;
    unsigned long last_f = frame_count, f30 = frame_count;
    struct timespec d = {0, 20 * 1000000L};
    for (;;) {
        nanosleep(&d, NULL);
        double t = mono();
        unsigned long f = frame_count;
        if (f != last_f) {
            double gap = t - last_t;
            if (gap > longest) longest = gap;
            if (gap > 1.0 && f > 10)
                LOG(LOG_ALWAYS, "stall: at t %.1f s, %.2f s without a frame (frame %lu)", last_t - t0, gap, last_f);
            last_f = f;
            last_t = t;
            reported = 0;
        } else if (f > 10 && t - last_t > 10.0 + reported) {
            reported += 10.0;
            LOG(LOG_ALWAYS, "stall: at t %.1f s, still no frame after %.0f s (frame %lu)", last_t - t0, t - last_t, f);
        }
        if (t >= next30) {
            double gap = t - last_t;
            if (gap > longest) longest = gap;
            LOG(LOG_ALWAYS, "frames30: t %.0f s, frames %lu (+%lu in the last 30 s), longest gap %.0f ms",
                t - t0, f, f - f30, longest * 1000);
            f30 = f;
            longest = 0;
            next30 += 30;
        }
    }
    return NULL;
}

__attribute__((constructor)) static void stall_start(void)
{
    const char *e = getenv("CRYCLI_STALL");
    if (e && *e == '0') return;
    pthread_t t;
    if (!pthread_create(&t, NULL, stall_thread, NULL)) pthread_detach(t);
}
