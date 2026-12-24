/* common.h: helpers of the client-runtime tests' guest programs (32-bit Windows, kernel32 only here; the
   C runtime functions the high-memory test calls are imported from msvcr80.dll in t_hi.c).
   Written for these tests; no game code. */
#include <winsock2.h>
#include <windows.h>

typedef unsigned int u32;
typedef unsigned char u8;

/* one line, one WriteFile (lines of different threads do not mix) */
typedef struct { char b[600]; unsigned n; } Line;
static void l_s(Line *l, const char *s) { while (*s && l->n < sizeof l->b - 2) l->b[l->n++] = *s++; }
static void l_u(Line *l, unsigned v)
{
    char t[12]; int k = 0;
    do { t[k++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (k && l->n < sizeof l->b - 2) l->b[l->n++] = t[--k];
}
static void l_i(Line *l, int v) { if (v < 0) { l_s(l, "-"); l_u(l, (unsigned)-v); } else l_u(l, (unsigned)v); }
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
static void say_x(const char *k, unsigned v) { Line l; l.n = 0; l_s(&l, k); l_s(&l, "0x"); l_x(&l, v); l_out(&l); }

/* checks: every failed one prints a line; the mode's last line is "RESULT <mode> PASS|FAIL checks=N failed=M" */
extern volatile LONG g_checks, g_failed;
static int check_(int ok, const char *what, unsigned a, unsigned b)
{
    InterlockedIncrement((LONG *)&g_checks);
    if (!ok) {
        Line l; l.n = 0;
        InterlockedIncrement((LONG *)&g_failed);
        l_s(&l, "CHECK FAILED: "); l_s(&l, what); l_s(&l, " (0x"); l_x(&l, a); l_s(&l, ", 0x"); l_x(&l, b); l_s(&l, ")");
        l_out(&l);
    }
    return ok;
}
#define CHECK(cond, what) check_(!!(cond), what, 0, 0)
#define CHECK2(cond, what, a, b) check_(!!(cond), what, (unsigned)(a), (unsigned)(b))

static u32 rng_next(u32 *s) { u32 x = *s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
static u32 arg_num(const char *s) { u32 v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (u32)(*s++ - '0'); return v; }
static int str_eq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
/* microseconds from the performance counter */
static u32 now_us(void)
{
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return (u32)(t.QuadPart * 1000000 / f.QuadPart);
}

/* the modes (crt.c dispatches by the first word after the program name) */
void t_heap(int argc, char **argv);
void t_cs(int argc, char **argv);
void t_suspend(int argc, char **argv);
void t_prio(int argc, char **argv);
void t_pulse(int argc, char **argv);
void t_sleep0(int argc, char **argv);
void t_timer_exit(int argc, char **argv);
void t_bridge_exit(int argc, char **argv);
void t_hi(int argc, char **argv);
void t_usage(int argc, char **argv);
void t_cp(int argc, char **argv);          /* (port/client/textpad) */

/* crt_d.dll: what its DLL_PROCESS_DETACH checks (armed before ExitProcess) */
typedef struct {
    volatile LONG *progress;            /* counters that must not move after the stop */
    int nprogress;
    CRITICAL_SECTION *cs;               /* entered at detach if not NULL */
    int use_bridge;                     /* calls the stand-in Direct3D bridge function at detach */
} DArm;
#ifndef CRT_D_BUILD
__declspec(dllimport) void __cdecl d_arm(const DArm *a);
#endif
__declspec(dllimport) DWORD WINAPI FakeD3DWork(DWORD n);
