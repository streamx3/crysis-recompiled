/* crt.exe: the guest of the client-runtime tests (a real 32-bit Windows program; no game code). The mode is
   the first word after the program name; each mode's file says what it checks. The process's exit code is 0
   when every check passed, 1 otherwise (modes that end through ExitProcess elsewhere say so). */
#include "common.h"
volatile LONG g_checks, g_failed;

static char cmd[512];
void start(void)
{
    char *argv[16];
    int argc = 0, i;
    const char *c = GetCommandLineA();
    char *p = cmd;
    for (i = 0; c[i] && i < (int)sizeof cmd - 1; i++) cmd[i] = c[i];
    cmd[i] = 0;
    /* the program name (quoted or not), then words */
    if (*p == '"') { p++; while (*p && *p != '"') p++; if (*p) p++; } else while (*p && *p != ' ') p++;
    while (*p && argc < 16) {
        while (*p == ' ') p++;
        if (!*p) break;
        argv[argc++] = p;
        while (*p && *p != ' ') p++;
        if (*p) *p++ = 0;
    }
    const char *mode = argc ? argv[0] : "";
    if (str_eq(mode, "heap")) t_heap(argc, argv);
    else if (str_eq(mode, "cs")) t_cs(argc, argv);
    else if (str_eq(mode, "suspend")) t_suspend(argc, argv);
    else if (str_eq(mode, "prio")) t_prio(argc, argv);
    else if (str_eq(mode, "pulse")) t_pulse(argc, argv);
    else if (str_eq(mode, "sleep0")) t_sleep0(argc, argv);
    else if (str_eq(mode, "timerexit")) t_timer_exit(argc, argv);
    else if (str_eq(mode, "bridgeexit")) t_bridge_exit(argc, argv);
    else if (str_eq(mode, "hi")) t_hi(argc, argv);
    else if (str_eq(mode, "usage")) t_usage(argc, argv);
    else if (str_eq(mode, "cp")) t_cp(argc, argv);
    else { say("unknown mode"); ExitProcess(2); }
    {
        Line l; l.n = 0;
        l_s(&l, "RESULT "); l_s(&l, mode); l_s(&l, g_failed ? " FAIL" : " PASS");
        l_s(&l, " checks="); l_u(&l, (unsigned)g_checks); l_s(&l, " failed="); l_u(&l, (unsigned)g_failed);
        l_out(&l);
    }
    ExitProcess(g_failed ? 1 : 0);
}
