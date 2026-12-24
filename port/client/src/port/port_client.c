/* port_client.c: the client port's start-up glue. A copy of port/server/src/port/port_server.c (same
   Ctrl+C / SIGTERM handling and ExitProcess hook) plus client_winapi_init (port/client/winapi). Host code only. */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>
#include "runtime.h"
void winapi_init(void);
void net_init(void);
void client_winapi_init(void);
void game_init(void) {}
void game_frame(unsigned long frame) { (void)frame; }

/* Ctrl+C / SIGTERM. On Windows a Ctrl+C is CTRL_C_EVENT and closing the console CTRL_CLOSE_EVENT: a new
   thread of the process runs the handlers registered with SetConsoleCtrlHandler (here Wine msvcr80's, which
   passes CTRL_C to a signal(SIGINT) handler: none is set, so it returns FALSE), then the default handler,
   ExitProcess(STATUS_CONTROL_C_EXIT). The runtime does that (console_ctrl_event, sync.c); this thread only
   turns SIGINT into CTRL_C_EVENT and SIGTERM into CTRL_CLOSE_EVENT, woken by a self-pipe (nothing but
   write() runs in the signal handler). Later signals are ignored.
   The pipe and the two handlers are set up before main() (ctrl_early, a constructor), so there is no
   start-up window in which a SIGINT or SIGTERM ends the process by the host's default action: a signal
   that comes while the runtime sets itself up waits in the pipe and becomes the control event as soon
   as the signal thread starts (ctrl_init, from port_runtime_ready, before any DllMain). */
static int sig_pipe[2] = {-1, -1};
static void on_signal(int sig)
{
    unsigned char b = (unsigned char)sig;
    int e = errno;
    if (write(sig_pipe[1], &b, 1) < 0) { /* nothing to do */ }
    errno = e;
}
static void *ctrl_thread(void *arg)
{
    (void)arg;
    unsigned char b;
    while (read(sig_pipe[0], &b, 1) < 0 && errno == EINTR) {}
    extern void console_ctrl_event(uint32_t ev);
    LOG(LOG_ALWAYS, "signal %d: %s", b, b == SIGINT ? "CTRL_C_EVENT" : "CTRL_CLOSE_EVENT");
    /* (a signal from before the program's first thread has its record waits for it: the main thread is
       the first thread of the program in every run, with the same number, id and stack) */
    while (!__atomic_load_n(&main_cpu, __ATOMIC_ACQUIRE))
        usleep(200);
    console_ctrl_event(b == SIGINT ? 0 : 2);
    return NULL;
}
__attribute__((constructor)) static void ctrl_early(void)
{
    if (pipe(sig_pipe) != 0) {
        sig_pipe[0] = sig_pipe[1] = -1;
        return;
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
}
static void ctrl_init(void)
{
    if (sig_pipe[0] < 0)
        return;
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &at, ctrl_thread, NULL) != 0) {   /* (nobody to read the pipe: the host's own action) */
        signal(SIGINT, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
    }
    pthread_attr_destroy(&at);
}

/* ExitProcess, after the other threads of the program have stopped and before the first
   DLL_PROCESS_DETACH (the runtime's hook): the network layer cancels the stopped threads' pending
   overlapped requests, so its reactor thread completes nothing for them during the detach calls.
   (The signal thread above: a control event that comes after the stop has begun is dropped by the
   runtime, console_ctrl_event.) */
void net_process_exit(void);
/* <PORT>_EXIT_TRACE=1 (diagnostic, port/client/exitfix): Wine msvcr80's own atexit table (the program's: Crysis.exe's
   atexit / _onexit land there) as the process stop finds it. Wine's exit() runs and empties it (_cexit) before
   ExitProcess; after an ExitProcess called directly its entries are never run. The table's place (first, last, end:
   three words at 0x11080a60) is read from that msvcr80.dll's _onexit and _cexit code (sha256 8b75ad4c..., base
   0x11000000); another msvcr80 is not read. */
static void exit_trace_crt_table(void)
{
    extern int exit_trace_on(void);
    if (!exit_trace_on())
        return;
    const ModuleEntry *m = module_by_name("msvcr80.dll");
    if (!m || m->base != 0x11000000u || strncmp(m->sha256, "8b75ad4c746de8d4", 16))
        return;
    uint32_t first = R32(0x11080a60u), last = R32(0x11080a64u), end = R32(0x11080a68u);
    LOG(LOG_ALWAYS, "exit trace: msvcr80 program atexit table first %08x last %08x end %08x: %u entries not run",
        first, last, end, first && last > first ? (last - first) / 4 : 0);
    for (uint32_t p = first; first && p < last && p < first + 4 * 64; p += 4) {
        const ModuleEntry *f = module_at(R32(p));
        LOG(LOG_ALWAYS, "exit trace:   entry %u: %08x (%s)", (p - first) / 4, R32(p), f ? f->name : "?");
    }
}
void port_process_exit(void) { exit_trace_crt_table(); net_process_exit(); }

/* after the runtime is set up, before any DllMain: register psapi/dbghelp (winapi) and
   ws2_32/wsock32/mswsock/iphlpapi (net) as port-supplied host modules; Ctrl+C handling */
void port_runtime_ready(void)
{
    winapi_init();
    net_init();
    client_winapi_init();   /* registers ddraw.dll (port/client/winapi) */
    ctrl_init();
}
