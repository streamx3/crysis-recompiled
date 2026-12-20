/* dll_l.dll: loaded with LoadLibrary in the middle of the test (threads made before that get no
   DLL_THREAD_ATTACH from it, and still its DLL_THREAD_DETACH when they end, as Windows documents). */
#include "common.h"
__declspec(dllimport) void __cdecl a_log(const char *tag);
static volatile LONG cnt[4];

__declspec(dllexport) void __cdecl l_counts(LONG *out) { int i; for (i = 0; i < 4; i++) out[i] = cnt[i]; }
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved)
{
    (void)h;
    if (reason < 4) InterlockedIncrement(&cnt[reason]);
    if (reason == DLL_THREAD_ATTACH) a_log("L+");
    if (reason == DLL_THREAD_DETACH) a_log("L-");
    if (reason == DLL_PROCESS_DETACH) {
        Line l; l.n = 0;
        l_s(&l, "detach dll_l reserved="); l_u(&l, reserved != 0);
        l_s(&l, " patt="); l_u(&l, cnt[1]); l_s(&l, " tatt="); l_u(&l, cnt[2]); l_s(&l, " tdet="); l_u(&l, cnt[3]);
        l_s(&l, " pdet="); l_u(&l, cnt[0]);
        l_out(&l);
    }
    return TRUE;
}
