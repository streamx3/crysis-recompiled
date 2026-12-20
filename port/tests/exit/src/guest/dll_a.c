/* dll_a.dll: counts its DllMain calls by reason and keeps the order log the other modules write to. */
#include "common.h"
static volatile LONG cnt[4];            /* by reason: 0 PROCESS_DETACH, 1 PROCESS_ATTACH, 2 THREAD_ATTACH, 3 THREAD_DETACH */
static char logbuf[4096];
static volatile LONG logn;
static CRITICAL_SECTION logcs;

__declspec(dllexport) void __cdecl a_log(const char *tag)
{
    EnterCriticalSection(&logcs);
    while (*tag && logn < (LONG)sizeof logbuf - 1) logbuf[logn++] = *tag++;
    LeaveCriticalSection(&logcs);
}
/* copies the log to buf and clears it; its length */
__declspec(dllexport) int __cdecl a_log_take(char *buf, int cap)
{
    int n;
    EnterCriticalSection(&logcs);
    for (n = 0; n < logn && n < cap - 1; n++) buf[n] = logbuf[n];
    buf[n] = 0;
    logn = 0;
    LeaveCriticalSection(&logcs);
    return n;
}
__declspec(dllexport) void __cdecl a_counts(LONG *out) { int i; for (i = 0; i < 4; i++) out[i] = cnt[i]; }

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved)
{
    (void)h;
    if (reason == DLL_PROCESS_ATTACH) InitializeCriticalSection(&logcs);
    if (reason < 4) InterlockedIncrement(&cnt[reason]);
    if (reason == DLL_THREAD_ATTACH) a_log("A+");
    if (reason == DLL_THREAD_DETACH) a_log("A-");
    if (reason == DLL_PROCESS_DETACH) {
        Line l; l.n = 0;
        l_s(&l, "detach dll_a reserved="); l_u(&l, reserved != 0);
        l_s(&l, " patt="); l_u(&l, cnt[1]); l_s(&l, " tatt="); l_u(&l, cnt[2]); l_s(&l, " tdet="); l_u(&l, cnt[3]);
        l_s(&l, " pdet="); l_u(&l, cnt[0]);
        l_out(&l);
    }
    return TRUE;
}
