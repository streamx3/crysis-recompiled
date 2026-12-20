/* dll_t.dll: has static TLS and calls DisableThreadLibraryCalls on itself: Windows refuses that
   ("fails if the DLL has active static thread local storage", ERROR_MOD_NOT_FOUND), so its DllMain
   keeps getting DLL_THREAD_ATTACH / DLL_THREAD_DETACH. */
#include "common.h"
__declspec(dllimport) void __cdecl a_log(const char *tag);
static volatile LONG cnt[4];
static int disabled = -1;
static DWORD disable_err;

ULONG _tls_index;
__attribute__((section(".tls"))) char _tls_start = 0;
__attribute__((section(".tls$ZZZ"))) char _tls_end = 0;
__attribute__((section(".CRT$XLA"))) PIMAGE_TLS_CALLBACK __xl_a = 0;
__attribute__((section(".CRT$XLZ"))) PIMAGE_TLS_CALLBACK __xl_z = 0;
__attribute__((used)) const IMAGE_TLS_DIRECTORY32 _tls_used = {
    (DWORD)(UINT_PTR)&_tls_start, (DWORD)(UINT_PTR)&_tls_end, (DWORD)(UINT_PTR)&_tls_index,
    (DWORD)(UINT_PTR)(&__xl_a + 1), 0, 0};
/* a thread-local variable by hand (this mingw gcc would emulate __thread): its initial value lies in
   the TLS template, each thread's copy is found through the TEB's ThreadLocalStoragePointer */
__attribute__((section(".tls$M"))) unsigned tls_template = 0x7474;
static unsigned *tls_ptr(void)
{
    void **arr;
    __asm__("movl %%fs:0x2c, %0" : "=r"(arr));
    return (unsigned *)((char *)arr[_tls_index] + ((char *)&tls_template - &_tls_start));
}
#define tls_value (*tls_ptr())

__declspec(dllexport) void __cdecl t_counts(LONG *out)
{
    int i;
    for (i = 0; i < 4; i++) out[i] = cnt[i];
    out[4] = disabled;
    out[5] = (LONG)disable_err;
    out[6] = (LONG)tls_value;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved)
{
    if (reason < 4) InterlockedIncrement(&cnt[reason]);
    if (reason == DLL_PROCESS_ATTACH) {
        SetLastError(0);
        disabled = DisableThreadLibraryCalls(h);
        disable_err = GetLastError();
    }
    if (reason == DLL_THREAD_ATTACH) a_log("T+");
    if (reason == DLL_THREAD_DETACH) a_log("T-");
    if (reason == DLL_PROCESS_DETACH) {
        Line l; l.n = 0;
        l_s(&l, "detach dll_t reserved="); l_u(&l, reserved != 0);
        l_s(&l, " patt="); l_u(&l, cnt[1]); l_s(&l, " tatt="); l_u(&l, cnt[2]); l_s(&l, " tdet="); l_u(&l, cnt[3]);
        l_s(&l, " pdet="); l_u(&l, cnt[0]);
        l_out(&l);
    }
    return TRUE;
}
