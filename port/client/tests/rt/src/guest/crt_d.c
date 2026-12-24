/* crt_d.dll: what a DLL sees at DLL_PROCESS_DETACH after ExitProcess stopped the other threads (armed by the
   exe with d_arm): the counters of the program's other threads (a multimedia timer's callback among them)
   read twice, 30 ms apart, must not move; the heap and a file must work (no stopped thread holds a lock of the
   runtime); the stand-in Direct3D bridge function must be callable (no stopped thread holds the device lock). */
#include "common.h"
volatile LONG g_checks, g_failed;
static DArm arm;
static int armed;
__declspec(dllexport) void __cdecl d_arm(const DArm *a) { arm = *a; armed = 1; }

static LONG progress_sum(void)
{
    LONG s = 0;
    int i;
    for (i = 0; i < arm.nprogress; i++) s += arm.progress[i];
    return s;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved)
{
    (void)h; (void)reserved;
    if (reason != DLL_PROCESS_DETACH || !armed)
        return TRUE;
    Line l; l.n = 0;
    say("D: detach");
    if (arm.progress) {
        LONG a = progress_sum();
        Sleep(30);
        LONG b = progress_sum();
        l_s(&l, "D: workers moved="); l_u(&l, (unsigned)(b - a)); l_s(&l, " total="); l_u(&l, (unsigned)b); l_out(&l);
    }
    {
        int i, bad = 0;
        HANDLE heap = GetProcessHeap();
        for (i = 0; i < 200; i++) {
            unsigned char *p = HeapAlloc(heap, 0, 64 + 37 * i);
            if (!p) { bad++; continue; }
            p[0] = (unsigned char)i; p[63 + 37 * i] = (unsigned char)i;
            if (!HeapFree(heap, 0, p)) bad++;
        }
        l_s(&l, "D: heap bad="); l_u(&l, bad); l_out(&l);
        HANDLE f = CreateFileA("d_detach.tmp", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        DWORD w = 0;
        int ok = f != INVALID_HANDLE_VALUE && WriteFile(f, "detach", 6, &w, 0) && w == 6;
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        l_s(&l, "D: file ok="); l_u(&l, ok); l_out(&l);
    }
    if (arm.use_bridge) {
        DWORD r = FakeD3DWork(3);
        l_s(&l, "D: bridge call="); l_u(&l, r); l_out(&l);
    }
    if (arm.cs) {
        EnterCriticalSection(arm.cs);
        say("D: cs entered");
        LeaveCriticalSection(arm.cs);
    }
    say("D: detach done");
    return TRUE;
}
