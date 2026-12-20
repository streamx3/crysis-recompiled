/* dll_b.dll: static TLS with a TLS callback (the directory is ours: no C runtime), DllMain counts;
   both write to dll_a's order log (b = the TLS callback, B = DllMain). */
#include "common.h"
__declspec(dllimport) void __cdecl a_log(const char *tag);
static volatile LONG cnt[4], tcnt[4];

ULONG _tls_index;
__attribute__((section(".tls"))) char _tls_start = 0;
__attribute__((section(".tls$ZZZ"))) char _tls_end = 0;
__attribute__((section(".CRT$XLA"))) PIMAGE_TLS_CALLBACK __xl_a = 0;
__attribute__((section(".CRT$XLZ"))) PIMAGE_TLS_CALLBACK __xl_z = 0;
static void NTAPI tls_cb(PVOID module, DWORD reason, PVOID reserved);
__attribute__((section(".CRT$XLB"), used)) PIMAGE_TLS_CALLBACK tls_cb_entry = tls_cb;
__attribute__((used)) const IMAGE_TLS_DIRECTORY32 _tls_used = {
    (DWORD)(UINT_PTR)&_tls_start, (DWORD)(UINT_PTR)&_tls_end, (DWORD)(UINT_PTR)&_tls_index,
    (DWORD)(UINT_PTR)(&__xl_a + 1), 0, 0};
/* a thread-local variable by hand (this mingw gcc would emulate __thread): its initial value lies in
   the TLS template, each thread's copy is found through the TEB's ThreadLocalStoragePointer */
__attribute__((section(".tls$M"))) unsigned tls_template = 0x4242;
static unsigned *tls_ptr(void)
{
    void **arr;
    __asm__("movl %%fs:0x2c, %0" : "=r"(arr));
    return (unsigned *)((char *)arr[_tls_index] + ((char *)&tls_template - &_tls_start));
}
#define tls_value (*tls_ptr())

static void NTAPI tls_cb(PVOID module, DWORD reason, PVOID reserved)
{
    (void)module; (void)reserved;
    if (reason < 4) InterlockedIncrement(&tcnt[reason]);
    if (reason == DLL_THREAD_ATTACH) a_log("b+");
    if (reason == DLL_THREAD_DETACH) a_log("b-");
}
__declspec(dllexport) void __cdecl b_counts(LONG *out)
{
    int i;
    for (i = 0; i < 4; i++) { out[i] = cnt[i]; out[4 + i] = tcnt[i]; }
}
__declspec(dllexport) unsigned __cdecl b_tls(void) { return tls_value; }

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved)
{
    (void)h;
    if (reason < 4) InterlockedIncrement(&cnt[reason]);
    if (reason == DLL_THREAD_ATTACH) a_log("B+");
    if (reason == DLL_THREAD_DETACH) a_log("B-");
    if (reason == DLL_PROCESS_DETACH) {
        Line l; l.n = 0;
        l_s(&l, "detach dll_b reserved="); l_u(&l, reserved != 0);
        l_s(&l, " patt="); l_u(&l, cnt[1]); l_s(&l, " tatt="); l_u(&l, cnt[2]); l_s(&l, " tdet="); l_u(&l, cnt[3]);
        l_s(&l, " pdet="); l_u(&l, cnt[0]);
        l_s(&l, " tls: patt="); l_u(&l, tcnt[1]); l_s(&l, " tatt="); l_u(&l, tcnt[2]); l_s(&l, " tdet="); l_u(&l, tcnt[3]);
        l_s(&l, " pdet="); l_u(&l, tcnt[0]);
        l_out(&l);
    }
    return TRUE;
}
