/* lowres-lib.c: a small library for lowres.c to load (built as lowres-libA, -libB, -libC with LIBID 1-3).
   It has code and thread-local storage of its own, so loading and calling it shows where both land. */
#ifndef LIBID
#define LIBID 0
#endif
static _Thread_local int lib_tls = LIBID;
__attribute__((visibility("default"))) int lr_lib_fn(int x) {
    return x * 3 + LIBID + lib_tls;
}
__attribute__((visibility("default"))) void *lr_lib_tls(void) {
    return &lib_tls;
}
