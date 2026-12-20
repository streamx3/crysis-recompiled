/* dll_d.dll: what a DLL may do at DLL_PROCESS_DETACH while the process's other threads were
   terminated wherever they were (modes 2, 3, 5: armed by the exe with d_arm before ExitProcess):
   - reads the workers' progress counters twice, 20 ms apart: they must not move any more;
   - uses the process heap and a file (the runtime's own locks: no stopped thread may hold one);
   - mode 3: waits for a mutex a stopped thread owns (WAIT_ABANDONED) and for that thread's handle
     (signalled, exit code = the process's);
   - mode 5: sends a datagram to the socket a stopped thread had an overlapped receive pending on:
     the request must have been cancelled at the stop and its buffer must stay untouched;
   - enters the critical section the workers use (owned by a stopped thread: Windows since Vista
     ends the process there; free: it goes on and says so);
   - mode 7: calls ExitProcess(9) from inside DLL_PROCESS_DETACH: the process ends there with code 9;
   - modes 9, 12, 13: the independent check's additions (port/verify/exit, brought in in round 4);
   - mode 16 (round 4): waits without a time limit for an event that only a stopped thread would have set:
     Windows hangs there for ever; the runtime's 10 s watchdog ends the process. */
#include "common.h"
static DArm arm;
__declspec(dllexport) void __cdecl d_arm(const DArm *a) { arm = *a; }

static LONG progress_sum(void)
{
    LONG s = 0;
    int i;
    for (i = 0; i < arm.nprogress; i++) s += arm.progress[i];
    return s;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved)
{
    (void)h;
    /* CHECKER's additions (port/verify/exit/tests-extra): ExitProcess from inside DllMain for a thread's
       start (mode 12) or end (mode 13), under the loader lock, while the workers run */
    if (reason == DLL_THREAD_ATTACH && arm.mode == 12) { say("D: ExitProcess(12) from DLL_THREAD_ATTACH"); ExitProcess(12); }
    if (reason == DLL_THREAD_DETACH && arm.mode == 13) { say("D: ExitProcess(13) from DLL_THREAD_DETACH"); ExitProcess(13); }
    if (reason != DLL_PROCESS_DETACH || !arm.mode)
        return TRUE;
    Line l; l.n = 0;
    l_s(&l, "D: detach reserved="); l_u(&l, reserved != 0); l_out(&l);
    if (arm.progress) {
        LONG a = progress_sum();
        Sleep(20);
        LONG b = progress_sum();
        l_s(&l, "D: workers moved="); l_u(&l, (unsigned)(b - a)); l_s(&l, " total="); l_u(&l, (unsigned)b); l_out(&l);
    }
    {
        int i, bad = 0;
        HANDLE heap = GetProcessHeap();
        for (i = 0; i < 200; i++) {
            unsigned char *p = HeapAlloc(heap, 0, 64 + 37 * i);
            if (!p) { bad++; continue; }
            fill(p, 64 + 37 * i, i);
            if (!HeapFree(heap, 0, p)) bad++;
        }
        l_s(&l, "D: heap bad="); l_u(&l, bad); l_out(&l);
        HANDLE f = CreateFileA("d_detach.tmp", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        DWORD w = 0;
        int ok = f != INVALID_HANDLE_VALUE && WriteFile(f, "detach", 6, &w, 0) && w == 6;
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        l_s(&l, "D: file ok="); l_u(&l, ok); l_out(&l);
    }
    if (arm.mutex) {
        DWORD r = WaitForSingleObject(arm.mutex, 3000);
        l_s(&l, "D: mutex wait=0x"); l_x(&l, r); l_out(&l);
    }
    if (arm.thread) {
        DWORD code = 0xdead;
        DWORD r = WaitForSingleObject(arm.thread, 3000);
        GetExitCodeThread(arm.thread, &code);
        l_s(&l, "D: thread wait=0x"); l_x(&l, r); l_s(&l, " code="); l_u(&l, code); l_out(&l);
    }
    if (arm.mode == 5) {
        struct sockaddr_in to;
        SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        fill(&to, sizeof to, 0);
        to.sin_family = AF_INET;
        to.sin_port = arm.port;         /* (network order already) */
        to.sin_addr.s_addr = 0x0100007fu;
        int sent = sendto(s, "hello", 5, 0, (struct sockaddr *)&to, sizeof to);
        Sleep(150);
        l_s(&l, "D: net sent="); l_u(&l, (unsigned)sent);
        l_s(&l, " ov=0x"); l_x(&l, (unsigned)arm.ov->Internal);
        l_s(&l, " bytes="); l_u(&l, (unsigned)arm.ov->InternalHigh);
        l_s(&l, " buf0=0x"); l_x(&l, arm.buf[0]);
        l_s(&l, " event=0x"); l_x(&l, WaitForSingleObject(arm.ov->hEvent, 0));
        l_out(&l);
        closesocket(s);
    }
    if (arm.mode == 9) {
        /* CHECKER (mode 9): a stopped thread still sits in GetQueuedCompletionStatus on arm.iocp. The
           exiting thread issues an overlapped receive on a new socket of that port, sends itself a
           datagram and waits for the completion packet: on Windows it gets it at once (the other
           waiter was terminated). */
        static OVERLAPPED ov;
        static char rbuf[16];
        struct sockaddr_in me, from;
        int ml = sizeof me, fl = sizeof from;
        WSABUF wb;
        DWORD got = 0, flags = 0, n = 0;
        ULONG_PTR key = 0;
        OVERLAPPED *po = 0;
        SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        fill(&me, sizeof me, 0);
        me.sin_family = AF_INET;
        me.sin_addr.s_addr = 0x0100007fu;
        bind(s, (struct sockaddr *)&me, sizeof me);
        getsockname(s, (struct sockaddr *)&me, &ml);
        HANDLE assoc = CreateIoCompletionPort((HANDLE)s, arm.iocp, 5, 0);
        wb.len = sizeof rbuf; wb.buf = rbuf;
        int r = WSARecvFrom(s, &wb, 1, &got, &flags, (struct sockaddr *)&from, &fl, &ov, 0);
        int e = r == SOCKET_ERROR ? WSAGetLastError() : 0;
        DWORD t0 = GetTickCount();
        int sent = sendto(s, "x", 1, 0, (struct sockaddr *)&me, sizeof me);
        BOOL ok = GetQueuedCompletionStatus(arm.iocp, &n, &key, &po, arm.port ? INFINITE : 3000);   /* (t9i: no time limit) */
        DWORD dt = GetTickCount() - t0;
        l_s(&l, "D: iocp assoc="); l_u(&l, assoc != 0); l_s(&l, " recv_error="); l_u(&l, (unsigned)e);
        l_s(&l, " sent="); l_u(&l, (unsigned)sent); l_s(&l, " ok="); l_u(&l, ok != 0); l_s(&l, " key="); l_u(&l, (unsigned)key);
        l_s(&l, " bytes="); l_u(&l, n); l_s(&l, " ov_match="); l_u(&l, po == &ov); l_s(&l, " waited_ms="); l_u(&l, dt);
        l_out(&l);
    }
    if (arm.mode == 16) {
        say("D: waiting for an event that only a stopped thread would have set");
        WaitForSingleObject(arm.never, INFINITE);
        say("D: the wait ended");
    }
    if (arm.mode == 7) {
        say("D: ExitProcess(9) from DLL_PROCESS_DETACH");
        ExitProcess(9);
    }
    if (arm.cs) {
        EnterCriticalSection(arm.cs);
        say("D: cs entered");
        LeaveCriticalSection(arm.cs);
    }
    say("D: detach done");
    return TRUE;
}
