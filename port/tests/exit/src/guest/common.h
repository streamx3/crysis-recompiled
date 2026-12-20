/* common.h: helpers of the exit-test guest programs (32-bit Windows, no C runtime: kernel32 only).
   Written for these tests; no game code. */
#include <winsock2.h>
#include <windows.h>

static unsigned g_len(const char *s) { unsigned n = 0; while (s[n]) n++; return n; }
/* one line, one WriteFile (lines of different threads do not mix) */
typedef struct { char b[512]; unsigned n; } Line;
static void l_s(Line *l, const char *s) { while (*s && l->n < sizeof l->b - 2) l->b[l->n++] = *s++; }
static void l_u(Line *l, unsigned v)
{
    char t[12]; int k = 0;
    do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (k && l->n < sizeof l->b - 2) l->b[l->n++] = t[--k];
}
static void l_x(Line *l, unsigned v)
{
    int i;
    for (i = 28; i >= 0; i -= 4)
        if (l->n < sizeof l->b - 2) l->b[l->n++] = "0123456789abcdef"[(v >> i) & 15];
}
static void l_out(Line *l)
{
    DWORD w;
    l->b[l->n++] = '\n';
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), l->b, l->n, &w, 0);
    l->n = 0;
}
static void say(const char *s) { Line l; l.n = 0; l_s(&l, s); l_out(&l); }
static void say_u(const char *k, unsigned v) { Line l; l.n = 0; l_s(&l, k); l_u(&l, v); l_out(&l); }
static void fill(void *p, unsigned n, int v) { volatile unsigned char *q = p; while (n--) *q++ = (unsigned char)v; }

/* what the exe hands dll_d before it calls ExitProcess (d_arm) */
typedef struct {
    int mode;                           /* 2: load test, 3: a held critical section, 5: a pending receive,
                                           6: several ExitProcess calls at once, 7: dll_d exits again in its detach,
                                           9: a wait on a completion port, 12 / 13: ExitProcess from DllMain for a
                                           thread's start / end, 16: a wait that never ends (the watchdog) */
    CRITICAL_SECTION *cs;               /* the workers' critical section, entered at DLL_PROCESS_DETACH */
    volatile LONG *progress;            /* the workers' counters */
    int nprogress;
    HANDLE mutex;                       /* owned by a stopped thread (mode 3) */
    HANDLE thread;                      /* a stopped thread (mode 3) */
    unsigned short port;                /* mode 5: the UDP port a stopped thread waits on */
    OVERLAPPED *ov;                     /* ... its request */
    unsigned char *buf;                 /* ... and buffer */
    HANDLE iocp;                        /* CHECKER (mode 9): a completion port a stopped thread waits on */
    HANDLE never;                       /* mode 16: an event that only a stopped thread would have set */
} DArm;
