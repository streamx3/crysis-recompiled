/* lrstub.c (macOS): a small program that owns 0x00010000..0x7FFFFFFF with a zero-fill segment (as in
   lowres.c, -DLR_SEGMENT is implied) and loads the real program, lowres-prog.dylib from its own
   directory, as a dynamic library; then calls its lr_main(). With -DLR_REEXEC a PIE stub first runs
   itself again with address randomisation off. */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <crt_externs.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#ifndef _POSIX_SPAWN_DISABLE_ASLR
#define _POSIX_SPAWN_DISABLE_ASLR 0x0100
#endif
__asm__(".zerofill LR_LOW,LR_LOW,_lr_low_segment,0x7FFF0000,12");
#endif

int main(int argc, char **argv) {
    char path[4096];
#if defined(__APPLE__) && defined(LR_REEXEC)
    if (_dyld_get_image_vmaddr_slide(0) != 0 && !getenv("LR_REEXEC_DONE")) {
        uint32_t n = sizeof path;
        posix_spawnattr_t at;
        if (_NSGetExecutablePath(path, &n) == 0 && posix_spawnattr_init(&at) == 0) {
            setenv("LR_REEXEC_DONE", "1", 1);
            posix_spawnattr_setflags(&at, POSIX_SPAWN_SETEXEC | _POSIX_SPAWN_DISABLE_ASLR);
            int rc = posix_spawn(NULL, path, NULL, &at, argv, *_NSGetEnviron());
            printf("stub: posix_spawn failed: %d\n", rc);
        }
    }
#endif
    snprintf(path, sizeof path, "%s", argv[0]);
    char *s = strrchr(path, '/');
    if (s)
        s[1] = 0;
    else
        path[0] = 0;
    strncat(path, "lowres-prog.dylib", sizeof path - strlen(path) - 1);
    void *h = dlopen(path, RTLD_NOW);
    if (!h) {
        printf("RESULT lowres failed: stub could not load %s: %s\n", path, dlerror());
        return 1;
    }
    int (*m)(int, char **) = (int (*)(int, char **))dlsym(h, "lr_main");
    if (!m) {
        printf("RESULT lowres failed: no lr_main in the library\n");
        return 1;
    }
    return m(argc, argv);
}
