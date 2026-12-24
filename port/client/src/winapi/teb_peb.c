/* teb_peb.c: gives every guest thread's TEB the fields Wine-built code reads inline and AntiStatic's
   cpu_new (main.c) leaves zero: TEB+0x30 -> a PEB, TEB+0x20 = process id. In the PEB: +0x18
   ProcessHeap = the runtime's process heap (Wine's inline GetProcessHeap()), +0x02 BeingDebugged = 0.
   Hooked without changing the toolkit: the link wraps tls_thread_init (-Wl,--wrap=tls_thread_init),
   which cpu_new calls for every new CPU record (main thread and CreateThread). SIMPLIFIED: the PEB has
   only those fields; Ldr, ProcessParameters etc. stay 0 (the lifted msvcr80 reads only +0x18: src/teb_uses.py). */
#include <stdint.h>
#include <string.h>
#include "runtime.h"

void __real_tls_thread_init(CPU *c, uint32_t reuse);
static uint32_t peb;

void __wrap_tls_thread_init(CPU *c, uint32_t reuse)
{
    __real_tls_thread_init(c, reuse);
    uint32_t p = __atomic_load_n(&peb, __ATOMIC_ACQUIRE);
    if (!p) {
        uint32_t n = galloc(0x1000);
        memset(gptr(n), 0, 0x1000);
        W32(n + 0x18, process_heap);
        uint32_t exp = 0;
        if (!__atomic_compare_exchange_n(&peb, &exp, n, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            gfree(n);
        p = __atomic_load_n(&peb, __ATOMIC_ACQUIRE);
    }
    W32(c->fs_base + 0x30, p);
    W32(c->fs_base + 0x20, 0x7d0u);     /* = the runtime's GetCurrentProcessId (sync.c) */
}
