/* oe.exe: the program of the __dllonexit tests (port/client/exitfix/tests/onexit). Written for these tests; no game
   code. Usage: oe.exe walk N T [SBH] | lifo N [0 SBH] (SBH: _set_sbh_threshold first). It hands the mode to oe_d.dll (oe_setup), then ends with ExitProcess(0):
   the DLL's detach walks its table and prints the result ("RESULT PASS|FAIL"). */
#include "common.h"
volatile LONG g_checks, g_failed;
__declspec(dllimport) int oe_setup(const char *mode, unsigned n, unsigned t, unsigned sbh);

static char cmd[512];
void start(void)
{
    char *argv[8];
    int argc = 0, i;
    const char *c = GetCommandLineA();
    char *p = cmd;
    for (i = 0; c[i] && i < (int)sizeof cmd - 1; i++) cmd[i] = c[i];
    cmd[i] = 0;
    if (*p == '"') { p++; while (*p && *p != '"') p++; if (*p) p++; } else while (*p && *p != ' ') p++;
    while (*p && argc < 8) {
        while (*p == ' ') p++;
        if (!*p) break;
        argv[argc++] = p;
        while (*p && *p != ' ') p++;
        if (*p) *p++ = 0;
    }
    if (argc < 2) { say("usage: oe.exe walk N T [SBH] | lifo N [0 SBH]"); ExitProcess(2); }
    if (oe_setup(argv[0], arg_num(argv[1]), argc > 2 ? arg_num(argv[2]) : 0, argc > 3 ? arg_num(argv[3]) : 0)) { say("setup failed"); ExitProcess(1); }
    say("exe: ExitProcess(0)");
    ExitProcess(0);
}
