/* lockcheck.c: a TEST-ONLY checker of the rule "a thread stopped by ExitProcess holds no lock of the host
   side" (runtime.h "process stop"). It is linked only into the *-lockcheck binaries (tests/exit/build.sh
   LOCKCHECK=1, tests/exit/link_server_lockcheck.sh), with
     -Wl,--wrap=pthread_mutex_lock,--wrap=pthread_mutex_unlock,--wrap=pthread_cond_wait,
         --wrap=pthread_cond_timedwait,--wrap=net_process_exit
   so every pthread mutex operation of the runtime's and the port's objects comes through here (the C
   library's own locks do not: they are covered by the rule itself, not by this check).

   What it records: per thread, the mutexes it has taken while inside the runtime (rt_depth > 0) and not
   yet given back. A mutex taken with rt_depth == 0 is not recorded: on a thread of the program that is,
   by the runtime's own convention, a lock of the program (a critical section) or the loader lock, both
   of which a stopped thread may be left waiting for or (a critical section) owning; host threads (the
   network reactor) never have rt_depth > 0. Mutexes taken with trylock are not recorded either (the
   runtime uses trylock only on critical sections and the loader lock). A condition wait gives its
   mutex back for the time of the wait.

   What it checks: when the exiting thread reaches net_process_exit (after every other thread has
   confirmed its stop, before the first DLL_PROCESS_DETACH), no other thread's record may hold a
   mutex. One log line says how many threads and lock operations were looked at and how many threads
   hold a lock; each lock held is named by its address and the address it was taken at.

   Round 4: one case is told apart. A thread that waits on a condition variable counts as stopped
   (sync.c rt_cond_timedwait) and may be waking at the very moment of the look (a time-out, a
   completion packet): pthread_cond_wait hands it the wait's own mutex back, and it holds that for the
   few instructions until it sees the stop, gives the mutex back and parks. That is no thread parked
   with a lock (seen once in 450 stops, on a completion port's mutex). So a lock whose record was made
   in rt_cond_timedwait is looked at again for up to 10 ms: gone = a waking waiter, said in a
   "LOCKCHECK: note" line and not counted; still held = a violation like any other. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/syscall.h>

extern __thread int rt_depth;
void logmsg(unsigned cat, const char *fmt, ...);
#define LOG_ALWAYS 0x40000000u
#define MAXHELD 32

typedef struct Held {
    struct Held *next;
    long tid;
    volatile int n;
    pthread_mutex_t *volatile m[MAXHELD];
    void *volatile site[MAXHELD];
} Held;
static Held *volatile all;
static __thread Held *mine;
static volatile long taken;

int __real_pthread_mutex_lock(pthread_mutex_t *m);
int __real_pthread_mutex_unlock(pthread_mutex_t *m);
int __real_pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m);
int __real_pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t);
void __real_net_process_exit(void);

static Held *me(void)
{
    if (!mine) {
        Held *h = calloc(1, sizeof *h), *old;
        h->tid = syscall(SYS_gettid);
        do { old = all; h->next = old; } while (!__sync_bool_compare_and_swap(&all, old, h));
        mine = h;
    }
    return mine;
}
static void push(pthread_mutex_t *m, void *site)
{
    Held *h = me();
    if (h->n < MAXHELD) { h->m[h->n] = m; h->site[h->n] = site; }
    h->n++;
    __sync_fetch_and_add(&taken, 1);
}
static int pop(pthread_mutex_t *m)
{
    Held *h = mine;
    if (!h) return 0;
    for (int i = (h->n < MAXHELD ? h->n : MAXHELD) - 1; i >= 0; i--)
        if (h->m[i] == m) {
            for (int j = i; j + 1 < h->n && j + 1 < MAXHELD; j++) { h->m[j] = h->m[j + 1]; h->site[j] = h->site[j + 1]; }
            h->n--;
            return 1;
        }
    return 0;
}

int __wrap_pthread_mutex_lock(pthread_mutex_t *m)
{
    int inside = rt_depth > 0;
    int r = __real_pthread_mutex_lock(m);
    if (!r && inside) push(m, __builtin_return_address(0));
    return r;
}
int __wrap_pthread_mutex_unlock(pthread_mutex_t *m)
{
    pop(m);
    return __real_pthread_mutex_unlock(m);
}
int __wrap_pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m)
{
    int had = pop(m);
    int r = __real_pthread_cond_wait(c, m);
    if (had) push(m, __builtin_return_address(0));
    return r;
}
int __wrap_pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t)
{
    int had = pop(m);
    int r = __real_pthread_cond_timedwait(c, m, t);
    if (had) push(m, __builtin_return_address(0));
    return r;
}

static const char *where(void *a, char *b, size_t n)
{
    Dl_info d;
    if (dladdr(a, &d) && d.dli_sname)
        snprintf(b, n, "%s+%#lx", d.dli_sname, (unsigned long)((char *)a - (char *)d.dli_saddr));
    else
        snprintf(b, n, "%p", a);
    return b;
}
#include <stdio.h>
void __wrap_net_process_exit(void)
{
    long self = syscall(SYS_gettid);
    int threads = 0, bad = 0, waking = 0;
    for (Held *h = all; h; h = h->next) {
        if (h->tid == self) continue;
        threads++;
        if (h->n > 0) {
            /* a waiter that is waking (see the head of this file): its one lock was recorded in
               rt_cond_timedwait and is given back within microseconds */
            Dl_info d;
            void *site = h->site[0];
            if (h->n == 1 && dladdr(site, &d) && d.dli_sname && !strcmp(d.dli_sname, "rt_cond_timedwait")) {
                for (int k = 0; k < 100 && h->n > 0; k++)
                    usleep(100);
                if (h->n == 0) { waking++; continue; }
            }
            bad++;
            for (int i = 0; i < h->n && i < MAXHELD; i++) {
                char b1[160], b2[160];
                logmsg(LOG_ALWAYS, "LOCKCHECK: VIOLATION: thread %ld is stopped holding host lock %s, taken at %s",
                       h->tid, where(h->m[i], b1, sizeof b1), where(h->site[i], b2, sizeof b2));
            }
        }
    }
    if (waking)
        logmsg(LOG_ALWAYS, "LOCKCHECK: note: %d thread(s) counted as waiting were waking at the look and held their wait's "
               "mutex; they gave it back within 10 ms and parked (no thread parked with a lock)", waking);
    logmsg(LOG_ALWAYS, "LOCKCHECK: after the stop: %d other thread(s) that took host locks (%ld taken in all) checked, "
           "%d hold one", threads, taken, bad);
    __real_net_process_exit();
}
