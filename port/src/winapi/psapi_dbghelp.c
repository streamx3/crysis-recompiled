/* psapi_dbghelp.c: psapi!GetProcessMemoryInfo (CryNetwork, CrySystem; the launcher looks it up by name in
   psapi.dll) and dbghelp's symbol/stack functions (the launcher's and CrySystem's crash reporting).
   dbghelp fails cleanly: SymInitialize returns FALSE (ERROR_NOT_SUPPORTED); the launcher's caller
   (CrysisHeadlessServer.exe 0x4074a7: SymInitialize(process, NULL, TRUE); test eax; je) then skips the
   symbol part, so FALSE is not fatal there. winapi_init registers psapi.dll and dbghelp.dll as port-supplied
   modules (the runtime's loader_add_host_module) so LoadLibrary/GetProcAddress find them. Host code only. */
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include "winapi.h"

/* host figures from /proc/self/status (kB) */
static uint64_t status_kb(const char *key)
{
    FILE *f = fopen("/proc/self/status", "r");
    if (!f) return 0;
    char line[256];
    size_t k = strlen(key);
    unsigned long long v = 0;
    while (fgets(line, sizeof line, f))
        if (!strncmp(line, key, k) && line[k] == ':') { sscanf(line + k + 1, "%llu", &v); break; }
    fclose(f);
    return v * 1024ull;
}
static uint32_t cap32(uint64_t v) { return v > 0xffffffffull ? 0xffffffffu : (uint32_t)v; }

/* (process, PROCESS_MEMORY_COUNTERS(_EX) *, cb): cb 40 (or 44 for _EX, PrivateUsage). Working set = the
   host process's resident set (VmRSS, peak VmHWM): the host runtime's own memory is in it too, SIMPLIFIED;
   page-file usage / private usage = the guest memory the program has mapped (mem_ranges), peak = the largest
   seen by this function; page faults from getrusage. Only this process. */
API(PSAPI, GetProcessMemoryInfo, 3)
{
    uint32_t h = ARG(0), p = ARG(1), cb = ARG(2);
    if (h != 0xffffffffu) { set_last_error(6); return 0; }
    if (cb < 40) { set_last_error(24); return 0; }     /* ERROR_BAD_LENGTH */
    static uint64_t peak_priv;
    uint32_t b[1024], s[1024];
    int n = mem_ranges(b, s, 1024);
    uint64_t priv = 0;
    for (int i = 0; i < n; i++) priv += s[i];
    if (priv > peak_priv) peak_priv = priv;
    struct rusage ru;
    getrusage(RUSAGE_SELF, &ru);
    W32(p, cb >= 44 ? 44 : 40);
    W32(p + 4, cap32((uint64_t)ru.ru_minflt + (uint64_t)ru.ru_majflt));
    W32(p + 8, cap32(status_kb("VmHWM")));
    W32(p + 12, cap32(status_kb("VmRSS")));
    W32(p + 16, 0); W32(p + 20, 0);    /* quota paged pool: none */
    W32(p + 24, 0); W32(p + 28, 0);    /* quota non-paged pool: none */
    W32(p + 32, cap32(priv));
    W32(p + 36, cap32(peak_priv));
    if (cb >= 44) W32(p + 40, cap32(priv));
    return 1;
}
/* the kernel32 name (Windows 7 and later export it there too) */
void w_KERNEL32_K32GetProcessMemoryInfo(CPU *c) { void w_PSAPI_GetProcessMemoryInfo(CPU *); w_PSAPI_GetProcessMemoryInfo(c); }

/* ---------------------------------------------------------------- dbghelp: no symbols here */
static uint32_t sym_options;
API(DBGHELP, SymSetOptions, 1) { sym_options = ARG(0); return sym_options; }
API(DBGHELP, SymGetOptions, 0) { return sym_options; }
API(DBGHELP, SymInitialize, 3)
{
    LOG(LOG_API, "SymInitialize: no symbol support in this runtime (FALSE)");
    set_last_error(50);                 /* ERROR_NOT_SUPPORTED */
    return 0;
}
/* the rest need an initialised process: ERROR_INVALID_HANDLE / ERROR_NOT_SUPPORTED, FALSE or 0 */
API(DBGHELP, SymCleanup, 1) { set_last_error(6); return 0; }
API(DBGHELP, SymFromAddr, 4) { if (ARG(2)) W64(ARG(2), 0); set_last_error(6); return 0; }
API(DBGHELP, SymGetLineFromAddr, 4) { if (ARG(2)) W32(ARG(2), 0); set_last_error(6); return 0; }
API(DBGHELP, SymGetModuleInfo, 3) { set_last_error(6); return 0; }
API(DBGHELP, SymGetModuleBase, 2) { set_last_error(6); return 0; }
API(DBGHELP, SymFunctionTableAccess, 2) { set_last_error(6); return 0; }
/* StackWalk(machine, process, thread, frame, context, read, functable, modulebase, translate): 9 args;
   no unwinding here: FALSE at once, so a crash reporter's walk loop ends with no frames */
API(DBGHELP, StackWalk, 9) { set_last_error(50); return 0; }
API(DBGHELP, MiniDumpWriteDump, 7) { set_last_error(50); return 0; }

/* ---------------------------------------------------------------- registration */
void w_DBGHELP_SymSetOptions(CPU *); void w_DBGHELP_SymGetOptions(CPU *); void w_DBGHELP_SymInitialize(CPU *);
void w_DBGHELP_SymCleanup(CPU *); void w_DBGHELP_SymFromAddr(CPU *); void w_DBGHELP_SymGetLineFromAddr(CPU *);
void w_DBGHELP_SymGetModuleInfo(CPU *); void w_DBGHELP_SymGetModuleBase(CPU *);
void w_DBGHELP_SymFunctionTableAccess(CPU *); void w_DBGHELP_StackWalk(CPU *); void w_DBGHELP_MiniDumpWriteDump(CPU *);
void w_PSAPI_GetProcessMemoryInfo(CPU *);
static const HostExport psapi_exports[] = {{"GetProcessMemoryInfo", w_PSAPI_GetProcessMemoryInfo}};
static const HostExport dbghelp_exports[] = {
    {"SymSetOptions", w_DBGHELP_SymSetOptions}, {"SymGetOptions", w_DBGHELP_SymGetOptions},
    {"SymInitialize", w_DBGHELP_SymInitialize}, {"SymCleanup", w_DBGHELP_SymCleanup},
    {"SymFromAddr", w_DBGHELP_SymFromAddr}, {"SymGetLineFromAddr", w_DBGHELP_SymGetLineFromAddr},
    {"SymGetModuleInfo", w_DBGHELP_SymGetModuleInfo}, {"SymGetModuleBase", w_DBGHELP_SymGetModuleBase},
    {"SymFunctionTableAccess", w_DBGHELP_SymFunctionTableAccess}, {"StackWalk", w_DBGHELP_StackWalk},
    {"MiniDumpWriteDump", w_DBGHELP_MiniDumpWriteDump},
};
void winapi_init(void)
{
    static int done;
    if (done++) return;
    loader_add_host_module("psapi.dll", psapi_exports, (int)(sizeof psapi_exports / sizeof *psapi_exports));
    loader_add_host_module("dbghelp.dll", dbghelp_exports, (int)(sizeof dbghelp_exports / sizeof *dbghelp_exports));
}
