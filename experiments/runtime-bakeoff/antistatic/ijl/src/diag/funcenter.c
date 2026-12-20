/* funcenter.c (diagnostic build only): with the generated C compiled -finstrument-functions, records
   every translated function (F_xxxxxxxx) that ran, and how often, into $IJLH_FUNCLOG at exit. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#define N 65536
static void *fn[N]; static unsigned long cnt[N];
__attribute__((no_instrument_function)) void __cyg_profile_func_enter(void *f, void *site)
{
    (void)site;
    uintptr_t h = ((uintptr_t)f >> 4) & (N - 1);
    while (fn[h] && fn[h] != f) h = (h + 1) & (N - 1);
    fn[h] = f; __atomic_add_fetch(&cnt[h], 1, __ATOMIC_RELAXED);
}
__attribute__((no_instrument_function)) void __cyg_profile_func_exit(void *f, void *site) { (void)f; (void)site; }
__attribute__((no_instrument_function)) static void dump(void)
{
    const char *p = getenv("IJLH_FUNCLOG");
    FILE *o = p ? fopen(p, "w") : NULL;
    if (!o) return;
    for (int i = 0; i < N; i++) if (fn[i]) {
        Dl_info di;
        if (dladdr(fn[i], &di) && di.dli_sname) fprintf(o, "%s %lu\n", di.dli_sname, cnt[i]);
    }
    fclose(o);
}
/* the runtime leaves with _exit (no destructors): its own at-exit list runs this */
void runtime_at_exit(void (*fn)(void));
__attribute__((no_instrument_function, constructor)) static void reg(void) { runtime_at_exit(dump); }
