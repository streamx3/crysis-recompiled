/* port_ds.c (sound2 tests/ds): port/client-runtime/src/port/port_server.c without the winapi and net layers (the
   DirectSound guest imports neither). Host code only. */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>
#include "runtime.h"
void game_init(void) {}
void game_frame(unsigned long frame) { (void)frame; }

/* Ctrl+C / SIGTERM. On Windows a Ctrl+C is CTRL_C_EVENT and closing the console CTRL_CLOSE_EVENT: a new
   thread of the process runs the handlers registered with SetConsoleCtrlHandler (here Wine msvcr80's, which
   passes CTRL_C to a signal(SIGINT) handler: none is set, so it returns FALSE), then the default handler,
   ExitProcess(STATUS_CONTROL_C_EXIT). The runtime does that (console_ctrl_event, sync.c); this thread only
   turns SIGINT into CTRL_C_EVENT and SIGTERM into CTRL_CLOSE_EVENT, woken by a self-pipe (nothing but
   write() runs in the signal handler). Later signals are ignored. */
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
    console_ctrl_event(b == SIGINT ? 0 : 2);
    return NULL;
}
static void ctrl_init(void)
{
    if (pipe(sig_pipe) != 0)
        return;
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &at, ctrl_thread, NULL) != 0)
        return;
    pthread_attr_destroy(&at);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
}

/* ExitProcess, after the other threads of the program have stopped and before the first
   DLL_PROCESS_DETACH (the runtime's hook): the network layer cancels the stopped threads' pending
   overlapped requests, so its reactor thread completes nothing for them during the detach calls.
   (The signal thread above: a control event that comes after the stop has begun is dropped by the
   runtime, console_ctrl_event.) */
void port_process_exit(void) {}

/* after the runtime is set up, before any DllMain: register psapi/dbghelp (winapi) and
   ws2_32/wsock32/mswsock/iphlpapi (net) as port-supplied host modules; Ctrl+C handling */
void port_runtime_ready(void)
{
    ctrl_init();
}
