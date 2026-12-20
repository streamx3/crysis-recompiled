/* exit_test.exe: the guest of tests/exit (a real 32-bit Windows program, no C runtime, no game code).
   Its mode is the first word after the program name on the command line:
     t1        DLL_THREAD_ATTACH / DLL_THREAD_DETACH: counts and order (dll_a, dll_b, dll_n, dll_t, dll_l)
     t2 SEED   ExitProcess(7) under load: 10 workers on the heap, files, a critical section, events,
               a mutex, thread starts and ends, the registry, TLS slots, virtual memory, LoadLibrary,
               the debug output (the runtime's log) and a UDP socket with overlapped receives on a
               completion port; dll_d's DLL_PROCESS_DETACH uses the heap, a file and that section
     t3        ExitProcess(7) while one stopped thread owns the critical section dll_d enters and another
               owns a mutex dll_d waits for
     t5        ExitProcess(7) while a stopped thread has an overlapped UDP receive pending; dll_d sends
               to that socket during DLL_PROCESS_DETACH
     t6        six threads and the main thread call ExitProcess(7) at the same moment: one exit, each DLL
               detached once
     t7        dll_d calls ExitProcess(9) inside its DLL_PROCESS_DETACH: the process ends there, code 9
     t8        the load of t2 with the main thread working too, until a console control event comes
               (the harness sends SIGINT): the registered handler returns FALSE, the default handler
               exits the process with STATUS_CONTROL_C_EXIT on the control thread
     t9, t9i, t10, t11, t12, t13   the independent check's additions (port/verify/exit/tests-extra), described
               at their code below
     t14, t15, t16                  round 4: ExitThread on the main thread, the last thread's end, the watchdog
   What it prints is judged by run.py. */
#include "common.h"

__declspec(dllimport) void __cdecl a_log(const char *tag);
__declspec(dllimport) int __cdecl a_log_take(char *buf, int cap);
__declspec(dllimport) void __cdecl a_counts(LONG *out);
__declspec(dllimport) void __cdecl b_counts(LONG *out);
__declspec(dllimport) unsigned __cdecl b_tls(void);
__declspec(dllimport) void __cdecl n_counts(LONG *out);
__declspec(dllimport) void __cdecl t_counts(LONG *out);
__declspec(dllimport) void __cdecl d_arm(const DArm *a);

/* ------------------------------------------------------------------ t1 */
static DWORD fls_index;
static HANDLE ev_started, ev_go, ev_never;
static void WINAPI fls_cb(PVOID v) { (void)v; a_log("F"); }
static DWORD WINAPI th_ret(LPVOID arg) { FlsSetValue(fls_index, (PVOID)1); return 11 + (DWORD)(UINT_PTR)arg; }
static DWORD WINAPI th_exit(LPVOID arg) { (void)arg; FlsSetValue(fls_index, (PVOID)1); ExitThread(22); return 0; }
static DWORD WINAPI th_wait(LPVOID arg)
{
    FlsSetValue(fls_index, (PVOID)1);
    SetEvent(ev_started);
    WaitForSingleObject((HANDLE)arg, INFINITE);
    return 33;
}
/* one thread from start to end; its exit code */
static DWORD run_thread(LPTHREAD_START_ROUTINE fn, LPVOID arg)
{
    DWORD code = 0xdead, id;
    HANDLE h = CreateThread(0, 0, fn, arg, 0, &id);
    WaitForSingleObject(h, INFINITE);
    GetExitCodeThread(h, &code);
    CloseHandle(h);
    return code;
}
static void counts_line(const char *name, const LONG *c)
{
    Line l; l.n = 0;
    l_s(&l, name); l_s(&l, " patt="); l_u(&l, c[1]); l_s(&l, " tatt="); l_u(&l, c[2]);
    l_s(&l, " tdet="); l_u(&l, c[3]); l_s(&l, " pdet="); l_u(&l, c[0]);
    l_out(&l);
}
static void t1(void)
{
    LONG c[8];
    char log[256];
    int i;
    DWORD id;
    Line l; l.n = 0;
    ev_started = CreateEventA(0, FALSE, FALSE, 0);
    ev_go = CreateEventA(0, TRUE, FALSE, 0);
    ev_never = CreateEventA(0, TRUE, FALSE, 0);
    fls_index = FlsAlloc(fls_cb);
    n_counts(c);
    say_u("t1 dll_n DisableThreadLibraryCalls=", c[4]);
    t_counts(c);
    l_s(&l, "t1 dll_t (static TLS) DisableThreadLibraryCalls="); l_u(&l, c[4]); l_s(&l, " error="); l_u(&l, c[5]); l_out(&l);
    /* phase 1: three threads that return, two that call ExitThread */
    for (i = 0; i < 3; i++) say_u("t1 returning thread: exit code ", run_thread(th_ret, (LPVOID)(UINT_PTR)i));
    for (i = 0; i < 2; i++) say_u("t1 ExitThread thread: exit code ", run_thread(th_exit, 0));
    a_counts(c); counts_line("t1 phase1 dll_a", c);
    /* a thread from before dll_l is loaded, still alive after */
    HANDLE early = CreateThread(0, 0, th_wait, ev_go, 0, &id);
    WaitForSingleObject(ev_started, INFINITE);
    HMODULE hl = LoadLibraryA("dll_l.dll");
    void (__cdecl *l_counts)(LONG *) = (void (__cdecl *)(LONG *))(void *)GetProcAddress(hl, "l_counts");
    say_u("t1 dll_l loaded=", hl != 0 && l_counts != 0);
    /* phase 2: the order of one thread's calls, start to end (the log holds nothing else) */
    a_log_take(log, sizeof log);
    run_thread(th_ret, 0);
    a_log_take(log, sizeof log);
    l_s(&l, "t1 order, a thread that returns: "); l_s(&l, log); l_out(&l);
    run_thread(th_exit, 0);
    a_log_take(log, sizeof log);
    l_s(&l, "t1 order, a thread that calls ExitThread: "); l_s(&l, log); l_out(&l);
    /* the early thread ends: no attach from dll_l, its detach all the same */
    SetEvent(ev_go);
    WaitForSingleObject(early, INFINITE);
    a_log_take(log, sizeof log);
    l_s(&l, "t1 order, the end of a thread older than dll_l: "); l_s(&l, log); l_out(&l);
    /* a thread that never ends (stopped by ExitProcess: no detach) and one never resumed (no calls) */
    CreateThread(0, 0, th_wait, ev_never, 0, &id);
    WaitForSingleObject(ev_started, INFINITE);
    CreateThread(0, 0, th_ret, 0, CREATE_SUSPENDED, &id);
    Sleep(50);
    a_counts(c); counts_line("t1 end dll_a", c);
    b_counts(c); counts_line("t1 end dll_b", c);
    l_s(&l, "t1 end dll_b TLS callbacks: patt="); l_u(&l, c[5]); l_s(&l, " tatt="); l_u(&l, c[6]);
    l_s(&l, " tdet="); l_u(&l, c[7]); l_s(&l, " pdet="); l_u(&l, c[4]); l_out(&l);
    n_counts(c); counts_line("t1 end dll_n", c);
    t_counts(c); counts_line("t1 end dll_t", c);
    if (l_counts) { l_counts(c); counts_line("t1 end dll_l", c); }
    l_s(&l, "t1 main thread TLS value of dll_b=0x"); l_x(&l, b_tls()); l_out(&l);
    say("t1 ExitProcess(3)");
    ExitProcess(3);
}

/* ------------------------------------------------------------------ t2, t3, t5 */
#define NPROG 16
static CRITICAL_SECTION shared;
static volatile LONG progress[NPROG], shared_counter;
static HANDLE evt, mtx, ev_a, ev_b;

static void name_of(char *b, const char *stem, unsigned id)
{
    unsigned n = 0;
    while (*stem) b[n++] = *stem++;
    b[n++] = (char)('0' + id);
    b[n++] = '.'; b[n++] = 't'; b[n++] = 'm'; b[n++] = 'p'; b[n] = 0;
}
static DWORD WINAPI w_heap(LPVOID arg)
{
    unsigned id = (unsigned)(UINT_PTR)arg, i;
    HANDLE heap = GetProcessHeap();
    for (i = 0;; i++) {
        unsigned n = 16 + (i * 37u) % 3000u;
        unsigned char *p = HeapAlloc(heap, 0, n), *q = HeapAlloc(heap, HEAP_ZERO_MEMORY, 24);
        if (p) { p[0] = (unsigned char)i; p[n - 1] = 1; }
        EnterCriticalSection(&shared);
        shared_counter++;
        LeaveCriticalSection(&shared);
        HeapFree(heap, 0, q);
        HeapFree(heap, 0, p);
        if ((i & 63) == 0) Sleep(0);
        progress[id]++;
    }
    return 0;
}
static DWORD WINAPI w_file(LPVOID arg)
{
    unsigned id = (unsigned)(UINT_PTR)arg;
    char name[32];
    name_of(name, "w_file", id);
    for (;;) {
        DWORD w;
        HANDLE f = CreateFileA(name, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        if (f != INVALID_HANDLE_VALUE) {
            WriteFile(f, "0123456789abcdef", 16, &w, 0);
            CloseHandle(f);
        }
        EnterCriticalSection(&shared);
        shared_counter++;
        LeaveCriticalSection(&shared);
        Sleep(0);
        progress[id]++;
    }
    return 0;
}
static DWORD WINAPI w_cs(LPVOID arg)
{
    unsigned id = (unsigned)(UINT_PTR)arg;
    volatile unsigned k;
    for (;;) {
        EnterCriticalSection(&shared);
        EnterCriticalSection(&shared);
        shared_counter++;
        LeaveCriticalSection(&shared);
        LeaveCriticalSection(&shared);
        for (k = 0; k < 2000; k++) {}    /* (most of its time outside the section) */
        progress[id]++;
    }
    return 0;
}
static DWORD WINAPI w_sync(LPVOID arg)
{
    unsigned id = (unsigned)(UINT_PTR)arg;
    for (;;) {
        WaitForSingleObject(mtx, INFINITE);
        ReleaseMutex(mtx);
        SetEvent(evt);
        WaitForSingleObject(evt, 1);
        EnterCriticalSection(&shared);
        LeaveCriticalSection(&shared);
        progress[id]++;
    }
    return 0;
}
static DWORD WINAPI w_short(LPVOID arg) { return (DWORD)(UINT_PTR)arg; }
static DWORD WINAPI w_threads(LPVOID arg)
{
    unsigned id = (unsigned)(UINT_PTR)arg;
    for (;;) {
        DWORD tid;
        HANDLE h = CreateThread(0, 0, w_short, 0, 0, &tid);
        if (h) {
            WaitForSingleObject(h, INFINITE);
            CloseHandle(h);
        }
        progress[id]++;
    }
    return 0;
}
static DWORD WINAPI w_privheap(LPVOID arg)
{
    unsigned id = (unsigned)(UINT_PTR)arg, i;
    HANDLE heap = HeapCreate(0, 0x10000, 0);
    for (i = 1;; i++) {
        void *p = HeapAlloc(heap, 0, 100 + (i & 1023));
        void *q = HeapReAlloc(heap, 0, p, 300 + (i & 255));
        HeapFree(heap, 0, q ? q : p);
        if ((i & 255) == 0) { HeapDestroy(heap); heap = HeapCreate(0, 0x10000, 0); Sleep(0); }
        progress[id]++;
    }
    return 0;
}
static DWORD WINAPI w_misc(LPVOID arg)
{
    unsigned id = (unsigned)(UINT_PTR)arg, i;
    for (i = 0;; i++) {
        HKEY k;
        DWORD t = TlsAlloc();
        TlsSetValue(t, (LPVOID)1);
        TlsFree(t);
        HANDLE e = CreateEventA(0, FALSE, FALSE, 0);
        CloseHandle(e);
        void *v = VirtualAlloc(0, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (v) VirtualFree(v, 0, MEM_RELEASE);
        if (RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\ExitTest", 0, KEY_READ, &k) == 0) RegCloseKey(k);
        GetModuleHandleA("dll_a.dll");
        if ((i & 63) == 0) {
            HMODULE m = LoadLibraryA("dll_l.dll");
            if (m) GetProcAddress(m, "l_counts");
            OutputDebugStringA("w_misc");
        }
        progress[id]++;
    }
    return 0;
}
static OVERLAPPED wn_ov;
static char wn_buf[64];
static DWORD WINAPI w_net(LPVOID arg)
{
    unsigned id = (unsigned)(UINT_PTR)arg;
    WSADATA wd;
    struct sockaddr_in me, from;
    int ml = sizeof me;
    WSAStartup(0x0202, &wd);
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    fill(&me, sizeof me, 0);
    me.sin_family = AF_INET;
    me.sin_addr.s_addr = 0x0100007fu;
    bind(s, (struct sockaddr *)&me, sizeof me);
    getsockname(s, (struct sockaddr *)&me, &ml);
    HANDLE port = CreateIoCompletionPort((HANDLE)s, 0, 1, 0);
    for (;;) {
        WSABUF wb;
        DWORD got = 0, flags = 0, n = 0;
        ULONG_PTR key = 0;
        OVERLAPPED *po = 0;
        int fl = sizeof from;
        wb.len = sizeof wn_buf; wb.buf = wn_buf;
        fill(&wn_ov, sizeof wn_ov, 0);
        WSARecvFrom(s, &wb, 1, &got, &flags, (struct sockaddr *)&from, &fl, &wn_ov, 0);
        sendto(s, "ping", 4, 0, (struct sockaddr *)&me, sizeof me);
        GetQueuedCompletionStatus(port, &n, &key, &po, 50);
        progress[id]++;
    }
    return 0;
}
static void common_setup(void)
{
    InitializeCriticalSection(&shared);
    evt = CreateEventA(0, FALSE, FALSE, 0);
    mtx = CreateMutexA(0, FALSE, 0);
    ev_a = CreateEventA(0, FALSE, FALSE, 0);
    ev_b = CreateEventA(0, FALSE, FALSE, 0);
}
static const LPTHREAD_START_ROUTINE worker_fns[10] = {w_heap, w_heap, w_file, w_file, w_cs, w_sync, w_threads,
                                                        w_privheap, w_misc, w_net};
static void start_workers(DArm *a)
{
    DWORD id;
    unsigned i;
    common_setup();
    for (i = 0; i < 10; i++) CreateThread(0, 0, worker_fns[i], (LPVOID)(UINT_PTR)i, 0, &id);
    fill(a, sizeof *a, 0);
    a->mode = 2; a->cs = &shared; a->progress = progress; a->nprogress = NPROG;
    d_arm(a);
}
static BOOL WINAPI ctrl_handler(DWORD ev)
{
    say_u("t8 console control handler: event ", ev);
    return FALSE;
}
static void t8(void)
{
    DArm a;
    unsigned i;
    HANDLE heap = GetProcessHeap();
    start_workers(&a);
    SetConsoleCtrlHandler(ctrl_handler, TRUE);
    say("t8 running until a console control event");
    for (i = 0;; i++) {                 /* the main thread works too: the control thread exits the process */
        void *p = HeapAlloc(heap, 0, 32 + (i & 511));
        EnterCriticalSection(&shared);
        shared_counter++;
        LeaveCriticalSection(&shared);
        HeapFree(heap, 0, p);
        if ((i & 255) == 0) Sleep(0);
        progress[15]++;
    }
}
static void t2(unsigned seed)
{
    DArm a;
    volatile unsigned spin;
    start_workers(&a);
    /* a random short time: 0..39 ms of sleep, then up to 200,000 turns of a loop */
    Sleep(seed % 40u);
    for (spin = (seed >> 8) % 200000u; spin; spin--) {}
    say_u("t2 ExitProcess(7) after seed ", seed);
    ExitProcess(7);
}
static DWORD WINAPI hold_cs(LPVOID arg)
{
    (void)arg;
    EnterCriticalSection(&shared);
    SetEvent(ev_a);
    Sleep(INFINITE);
    return 0;
}
static DWORD WINAPI hold_mutex(LPVOID arg)
{
    (void)arg;
    WaitForSingleObject(mtx, INFINITE);
    SetEvent(ev_b);
    Sleep(INFINITE);
    return 0;
}
static void t3(void)
{
    DArm a;
    DWORD id;
    common_setup();
    CreateThread(0, 0, hold_cs, 0, 0, &id);
    HANDLE hb = CreateThread(0, 0, hold_mutex, 0, 0, &id);
    WaitForSingleObject(ev_a, INFINITE);
    WaitForSingleObject(ev_b, INFINITE);
    fill(&a, sizeof a, 0);
    a.mode = 3; a.cs = &shared; a.mutex = mtx; a.thread = hb;
    d_arm(&a);
    say("t3 ExitProcess(7): one thread holds the critical section, one the mutex");
    ExitProcess(7);
}
static OVERLAPPED net_ov;
static unsigned char net_buf[64];
static unsigned short net_port;
static int net_state;
static DWORD WINAPI net_recv(LPVOID arg)
{
    (void)arg;
    WSADATA wd;
    struct sockaddr_in me, from;
    int ml = sizeof me, fl = sizeof from;
    WSABUF wb;
    DWORD got = 0, flags = 0;
    WSAStartup(0x0202, &wd);
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    fill(&me, sizeof me, 0);
    me.sin_family = AF_INET;
    me.sin_addr.s_addr = 0x0100007fu;
    bind(s, (struct sockaddr *)&me, sizeof me);
    getsockname(s, (struct sockaddr *)&me, &ml);
    net_port = me.sin_port;
    net_ov.hEvent = CreateEventA(0, TRUE, FALSE, 0);
    fill(net_buf, sizeof net_buf, 0xaa);
    wb.len = sizeof net_buf; wb.buf = (char *)net_buf;
    int r = WSARecvFrom(s, &wb, 1, &got, &flags, (struct sockaddr *)&from, &fl, &net_ov, 0);
    net_state = r == SOCKET_ERROR ? WSAGetLastError() : 0;
    SetEvent(ev_a);
    Sleep(INFINITE);
    return 0;
}
static void t5(void)
{
    DArm a;
    DWORD id;
    Line l; l.n = 0;
    common_setup();
    CreateThread(0, 0, net_recv, 0, 0, &id);
    WaitForSingleObject(ev_a, INFINITE);
    l_s(&l, "t5 overlapped WSARecvFrom pending: error="); l_u(&l, (unsigned)net_state);
    l_s(&l, " ov=0x"); l_x(&l, (unsigned)net_ov.Internal); l_out(&l);
    fill(&a, sizeof a, 0);
    a.mode = 5; a.port = net_port; a.ov = &net_ov; a.buf = net_buf;
    d_arm(&a);
    say("t5 ExitProcess(7): a stopped thread has a receive pending");
    ExitProcess(7);
}

static HANDLE ev_all;
static DWORD WINAPI th_exit_process(LPVOID arg)
{
    (void)arg;
    WaitForSingleObject(ev_all, INFINITE);
    ExitProcess(7);
    return 0;
}
static void t6(void)
{
    DArm a;
    DWORD id;
    int i;
    ev_all = CreateEventA(0, TRUE, FALSE, 0);
    for (i = 0; i < 6; i++) CreateThread(0, 0, th_exit_process, 0, 0, &id);
    fill(&a, sizeof a, 0);
    a.mode = 6;
    d_arm(&a);
    Sleep(20);
    say("t6 ExitProcess(7) on seven threads at once");
    SetEvent(ev_all);
    ExitProcess(7);
}
static void t7(void)
{
    DArm a;
    fill(&a, sizeof a, 0);
    a.mode = 7;
    d_arm(&a);
    say("t7 ExitProcess(3); dll_d will call ExitProcess(9) in its detach");
    ExitProcess(3);
}

/* ------------------------------------------------------------------ CHECKER's additions (port/verify/exit/tests-extra)
   t9         a stopped thread waits in GetQueuedCompletionStatus on a port; dll_d's DLL_PROCESS_DETACH then
              waits on the same port for a packet of its own
   t10 SEED   a thread makes the runtime's fatal error (a call of a place that is no code) at the moment the
              main thread calls ExitProcess(7): the process must end (exit code 2 or 7), not hang
   t11 SEED   the same with a host fault (a write to address 8)
   t12        ExitProcess(12) from inside dll_d's DllMain(DLL_THREAD_ATTACH), the T2 workers running
   t13        ExitProcess(13) from inside dll_d's DllMain(DLL_THREAD_DETACH), the T2 workers running */
static HANDLE iocp;
static DWORD WINAPI th_gqcs(LPVOID arg)
{
    DWORD n = 0;
    ULONG_PTR key = 0;
    OVERLAPPED *po = 0;
    (void)arg;
    SetEvent(ev_a);
    GetQueuedCompletionStatus(iocp, &n, &key, &po, INFINITE);
    say("t9 worker: GetQueuedCompletionStatus returned (a stopped thread ran on)");
    Sleep(INFINITE);
    return 0;
}
static void t9(int infinite)
{
    DArm a;
    DWORD id;
    WSADATA wd;
    common_setup();
    WSAStartup(0x0202, &wd);
    iocp = CreateIoCompletionPort(INVALID_HANDLE_VALUE, 0, 0, 0);
    CreateThread(0, 0, th_gqcs, 0, 0, &id);
    WaitForSingleObject(ev_a, INFINITE);
    Sleep(30);                          /* (the worker is inside its wait by now) */
    fill(&a, sizeof a, 0);
    a.mode = 9; a.iocp = iocp; a.port = (unsigned short)infinite;
    d_arm(&a);
    say_u("t9 ExitProcess(7): a stopped thread waits on the completion port, port made=", iocp != 0);
    ExitProcess(7);
}
static void (*volatile bad_fn)(void) = (void (*)(void))0x00000010;
static volatile int *volatile bad_ptr = (volatile int *)8;
static DWORD WINAPI th_fatal(LPVOID arg)
{
    WaitForSingleObject(ev_all, INFINITE);
    if (arg) *bad_ptr = 1;              /* t11: a write to address 8 (a host fault) */
    else bad_fn();                      /* t10: a call of a place that is no code (the runtime's fatal) */
    return 0;
}
static void t10(int segv, unsigned seed)
{
    DArm a;
    DWORD id;
    volatile unsigned spin;
    ev_all = CreateEventA(0, TRUE, FALSE, 0);
    CreateThread(0, 0, th_fatal, (LPVOID)(UINT_PTR)segv, 0, &id);
    fill(&a, sizeof a, 0);
    a.mode = 6;
    d_arm(&a);
    Sleep(20);
    say_u("t10 ExitProcess(7) while another thread fails, seed ", seed);
    SetEvent(ev_all);
    for (spin = seed % 100000u; spin; spin--) {}
    ExitProcess(7);
}
static DWORD WINAPI th_quick(LPVOID arg) { (void)arg; return 0; }
static void t12(int mode)
{
    DArm a;
    DWORD id;
    start_workers(&a);
    Sleep(30);
    a.mode = mode;
    d_arm(&a);
    say_u("t12 a new thread now: dll_d calls ExitProcess inside its DllMain, mode ", (unsigned)mode);
    CreateThread(0, 0, th_quick, 0, 0, &id);
    Sleep(INFINITE);
}

/* ------------------------------------------------------------------ round 4 additions
   t14        the main thread calls ExitThread(5) while a worker runs: the process lives on; the worker finds
              the main thread's handle signalled with exit code 5 and the DLLs' DLL_THREAD_DETACH calls
              made for it (order T-b-B-A-), is still running 50 ms later and then calls ExitProcess(21)
   t15        the main thread calls ExitThread(5); the one worker returns 23 as the last thread of the
              process: the process ends as by ExitProcess(23) (DLL_PROCESS_DETACH for every DLL, no
              DLL_THREAD_DETACH for the last thread)
   t16        dll_d's DLL_PROCESS_DETACH waits without a time limit for an event that only a stopped thread
              would have set: the 10 s watchdog ends the process with the ExitProcess code */
static HANDLE h_main, ev_w_started;
static void main_end_facts(const char *t)
{
    LONG c[8];
    char log[256];
    DWORD code = 0xdead, r;
    Line l; l.n = 0;
    WaitForSingleObject(ev_all, INFINITE);      /* (the main thread is about to end) */
    r = WaitForSingleObject(h_main, 5000);
    GetExitCodeThread(h_main, &code);
    l_s(&l, t); l_s(&l, " worker: main thread wait=0x"); l_x(&l, r); l_s(&l, " code="); l_u(&l, code); l_out(&l);
    a_log_take(log, sizeof log);
    l_s(&l, t); l_s(&l, " worker: order of the main thread's end: "); l_s(&l, log); l_out(&l);
    a_counts(c);
    l_s(&l, t); l_s(&l, " worker: dll_a patt="); l_u(&l, c[1]); l_s(&l, " tatt="); l_u(&l, c[2]);
    l_s(&l, " tdet="); l_u(&l, c[3]); l_s(&l, " pdet="); l_u(&l, c[0]); l_out(&l);
}
static DWORD WINAPI th14(LPVOID arg)
{
    SetEvent(ev_w_started);
    main_end_facts(arg ? "t15" : "t14");
    Sleep(50);
    if (arg) {
        say("t15 worker: still running 50 ms after the main thread's end; returns 23 as the last thread");
        return 23;
    }
    say("t14 worker: still running 50 ms after the main thread's end; ExitProcess(21)");
    ExitProcess(21);
    return 0;
}
static void t14(int last)
{
    DArm a;
    DWORD id;
    char log[256];
    ev_all = CreateEventA(0, TRUE, FALSE, 0);
    ev_w_started = CreateEventA(0, FALSE, FALSE, 0);
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h_main, 0, FALSE, DUPLICATE_SAME_ACCESS);
    fill(&a, sizeof a, 0);
    a.mode = 6;
    d_arm(&a);
    CreateThread(0, 0, th14, (LPVOID)(UINT_PTR)last, 0, &id);
    WaitForSingleObject(ev_w_started, INFINITE);
    a_log_take(log, sizeof log);        /* (from here the order log holds the main thread's end only) */
    say(last ? "t15 main thread: ExitThread(5)" : "t14 main thread: ExitThread(5)");
    SetEvent(ev_all);
    ExitThread(5);
}
static DWORD WINAPI th_never(LPVOID arg)
{
    SetEvent(ev_w_started);
    Sleep(INFINITE);
    SetEvent((HANDLE)arg);              /* (never reached: the thread is stopped by ExitProcess) */
    return 0;
}
static void t16(void)
{
    DArm a;
    DWORD id;
    ev_w_started = CreateEventA(0, FALSE, FALSE, 0);
    fill(&a, sizeof a, 0);
    a.mode = 16;
    a.never = CreateEventA(0, TRUE, FALSE, 0);
    d_arm(&a);
    CreateThread(0, 0, th_never, a.never, 0, &id);
    WaitForSingleObject(ev_w_started, INFINITE);
    say("t16 ExitProcess(7): dll_d will wait for an event that only the stopped thread would have set");
    ExitProcess(7);
}

static unsigned parse_u(const char *s)
{
    unsigned v = 0;
    while (*s == ' ') s++;
    while (*s >= '0' && *s <= '9') v = v * 10 + (unsigned)(*s++ - '0');
    return v;
}

void start(void)
{
    const char *c = GetCommandLineA();
    /* past the program name (quoted or not) */
    if (*c == '"') { c++; while (*c && *c != '"') c++; if (*c) c++; }
    else while (*c && *c != ' ') c++;
    while (*c == ' ') c++;
    if (c[0] == 't' && c[1] == '1' && c[2] == '4') t14(0);
    if (c[0] == 't' && c[1] == '1' && c[2] == '5') t14(1);
    if (c[0] == 't' && c[1] == '1' && c[2] == '6') t16();
    if (c[0] == 't' && c[1] == '9') t9(c[2] == 'i');
    if (c[0] == 't' && c[1] == '1' && c[2] == '0') t10(0, parse_u(c + 3));
    if (c[0] == 't' && c[1] == '1' && c[2] == '1') t10(1, parse_u(c + 3));
    if (c[0] == 't' && c[1] == '1' && c[2] == '2') t12(12);
    if (c[0] == 't' && c[1] == '1' && c[2] == '3') t12(13);
    if (c[0] == 't' && c[1] == '1') t1();
    if (c[0] == 't' && c[1] == '2') t2(parse_u(c + 2));
    if (c[0] == 't' && c[1] == '3') t3();
    if (c[0] == 't' && c[1] == '5') t5();
    if (c[0] == 't' && c[1] == '6') t6();
    if (c[0] == 't' && c[1] == '7') t7();
    if (c[0] == 't' && c[1] == '8') t8();
    say("usage: exit_test t1 | t2 SEED | t3 | t5 | t6 | t7 | t8 | t9 | t9i | t10 SEED | t11 SEED | t12 | t13 | t14 | t15 | t16");
    ExitProcess(99);
}
