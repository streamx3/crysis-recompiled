/* fakebridge.c: a stand-in for a Direct3D bridge file, for the tests of the process stop (ExitProcess) only.
   It includes the toolkit's real runtime/d3d9/d3d9_bridge.h, so the function below is made by the bridge's own
   HOSTFN macro (the one every Direct3D 9 entry of the bridge is made with), and supplies the two functions the
   macro calls, d3d_lock / d3d_unlock, as the bridge has them (one recursive device lock). The body does what
   bridge code does between the lock and the unlock: host work under the device lock and under the C library's
   locks (malloc, a stdio stream). With the macro as it was (no count into the runtime) the process stop took
   a thread anywhere in that work, holding those locks, and the exiting thread then hung on them (the 10 s
   watchdog). d3d9.dll!FakeD3DWork(n) is what the guest imports. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "d3d9_bridge.h"

static pthread_mutex_t device_lock;
static pthread_once_t device_lock_once = PTHREAD_ONCE_INIT;
static void device_lock_init(void)
{
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&device_lock, &a);
}
void d3d_lock(void) { pthread_once(&device_lock_once, device_lock_init); pthread_mutex_lock(&device_lock); }
void d3d_unlock(void) { pthread_mutex_unlock(&device_lock); }

static FILE *sink;
HOSTFN(w_D3D9_FakeD3DWork, 1)
{
    uint32_t n = ARG(0), sum = 0;
    if (!sink)
        sink = fopen("/dev/null", "w");
    for (uint32_t i = 0; i < n * 50 + 1; i++) {
        char *p = malloc(64 + (i % 7) * 100);       /* the C library's allocator lock */
        memset(p, (int)i, 64);
        sum += (unsigned char)p[i % 64];
        if (sink)
            fprintf(sink, "%u\n", sum);              /* a stdio stream's lock */
        free(p);
    }
    return sum | 1;
}
