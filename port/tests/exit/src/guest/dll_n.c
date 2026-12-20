/* dll_n.dll: calls DisableThreadLibraryCalls on itself at DLL_PROCESS_ATTACH (no static TLS: it
   succeeds), so its DllMain must see no DLL_THREAD_ATTACH / DLL_THREAD_DETACH. */
#include "common.h"
__declspec(dllimport) void __cdecl a_log(const char *tag);
static volatile LONG cnt[4];
static int disabled = -1;

__declspec(dllexport) void __cdecl n_counts(LONG *out)
{
    int i;
    for (i = 0; i < 4; i++) out[i] = cnt[i];
    out[4] = disabled;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved)
{
    if (reason < 4) InterlockedIncrement(&cnt[reason]);
    if (reason == DLL_PROCESS_ATTACH) disabled = DisableThreadLibraryCalls(h);
    if (reason == DLL_THREAD_ATTACH) a_log("N+");
    if (reason == DLL_THREAD_DETACH) a_log("N-");
    if (reason == DLL_PROCESS_DETACH) {
        Line l; l.n = 0;
        l_s(&l, "detach dll_n reserved="); l_u(&l, reserved != 0);
        l_s(&l, " patt="); l_u(&l, cnt[1]); l_s(&l, " tatt="); l_u(&l, cnt[2]); l_s(&l, " tdet="); l_u(&l, cnt[3]);
        l_s(&l, " pdet="); l_u(&l, cnt[0]);
        l_out(&l);
    }
    return TRUE;
}
