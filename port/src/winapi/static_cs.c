/* static_cs.c: statically initialised critical sections. Wine's CRT (like much Windows code) defines
   CRITICAL_SECTIONs as initialised data, { &debug_info, LockCount -1, 0, 0, 0, 0 }, and enters them
   without InitializeCriticalSection: Windows' ntdll allows it (the wait object is made on first
   contention). AntiStatic's EnterCriticalSection (sync.c) wants its own marker at +0x14 and stops
   ("used before InitializeCriticalSection"). The link wraps the three entry points the program
   imports (-Wl,--wrap=w_KERNEL32_EnterCriticalSection etc.), so no toolkit file changes: a section
   that still has the static pattern (marker absent, LockCount -1, RecursionCount 0) is initialised
   through the runtime's InitializeCriticalSection first, keeping its DebugInfo pointer. */
#include <pthread.h>
#include "runtime.h"
#include "funcs.h"

#define CS_MAGIC 0x43534e4cu            /* sync.c's marker */
void __real_w_KERNEL32_EnterCriticalSection(CPU *c);
void __real_w_KERNEL32_TryEnterCriticalSection(CPU *c);
void __real_w_KERNEL32_LeaveCriticalSection(CPU *c);
static pthread_mutex_t init_lock = PTHREAD_MUTEX_INITIALIZER;
int static_cs_inits;                    /* how many were initialised here (reported by the harness) */

static void lazy_init(CPU *c, uint32_t cs)
{
    if (R32(cs + 0x14) == CS_MAGIC)
        return;
    pthread_mutex_lock(&init_lock);
    if (R32(cs + 0x14) != CS_MAGIC && R32(cs + 4) == 0xffffffffu && R32(cs + 8) == 0) {
        uint32_t dbg = R32(cs);
        /* InitializeCriticalSection(cs) on a scratch frame below the caller's */
        uint32_t keep_esp = c->esp, keep_ret = c->ret, keep_eax = c->eax;
        uint32_t e = (c->esp - 256) & ~3u;
        W32(e - 4, cs);
        W32(e - 8, 0);
        c->esp = e - 8;
        w_KERNEL32_InitializeCriticalSection(c);
        c->esp = keep_esp; c->ret = keep_ret; c->eax = keep_eax;
        W32(cs, dbg);
        static_cs_inits++;
    }
    pthread_mutex_unlock(&init_lock);
}
/* (the lazy initialisation takes init_lock and the runtime's own locks outside the runtime's API macro:
   it counts itself into the runtime, rt_enter / rt_leave, so a process stop never takes a thread
   holding one of them; runtime.h "process stop") */
static void lazy(CPU *c, uint32_t cs)
{
    if (R32(cs + 0x14) == CS_MAGIC)
        return;
    rt_enter();
    lazy_init(c, cs);
    rt_leave();
}
void __wrap_w_KERNEL32_EnterCriticalSection(CPU *c) { lazy(c, ARG(0)); __real_w_KERNEL32_EnterCriticalSection(c); }
void __wrap_w_KERNEL32_TryEnterCriticalSection(CPU *c) { lazy(c, ARG(0)); __real_w_KERNEL32_TryEnterCriticalSection(c); }
void __wrap_w_KERNEL32_LeaveCriticalSection(CPU *c) { lazy(c, ARG(0)); __real_w_KERNEL32_LeaveCriticalSection(c); }
