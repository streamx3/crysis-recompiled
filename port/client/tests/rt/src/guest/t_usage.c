/* t_usage.c: mode "usage": something to count for the usage counter (runtime option usage, or CRT_USAGE):
   a private heap grown to 300 MB and freed again, 700 critical sections of which 600 are deleted and 2 are
   deleted while held, 6 threads of which 4 end, 20 events; between the steps it sleeps long enough for the
   periodic lines (the run script sets a period of 1 s) and prints "usage: step N" so the script can read
   the line that follows each step. */
#include "common.h"

static HANDLE stay;
static DWORD WINAPI quick(LPVOID a) { (void)a; return 0; }
static DWORD WINAPI stays(LPVOID a) { (void)a; WaitForSingleObject(stay, INFINITE); return 0; }

void t_usage(int argc, char **argv)
{
    (void)argc; (void)argv;
    static CRITICAL_SECTION cs[700];
    static void *blocks[3000];
    HANDLE heap = HeapCreate(0, 0, 0), h[6];
    u32 i;
    stay = CreateEventA(0, TRUE, FALSE, 0);
    say("usage: step 0 (start)");
    Sleep(1300);
    for (i = 0; i < 3000; i++) blocks[i] = HeapAlloc(heap, 0, 100000);            /* 300 MB */
    for (i = 0; i < 700; i++) InitializeCriticalSection(&cs[i]);
    for (i = 0; i < 6; i++) h[i] = CreateThread(0, 0x10000, i < 4 ? quick : stays, 0, STACK_SIZE_PARAM_IS_A_RESERVATION, 0);
    for (i = 0; i < 20; i++) CreateEventA(0, FALSE, FALSE, 0);
    WaitForMultipleObjects(4, h, TRUE, 5000);
    say("usage: step 1 (300 MB heap, 700 sections, 2 threads waiting, 20 events)");
    Sleep(1300);
    for (i = 0; i < 3000; i++) HeapFree(heap, 0, blocks[i]);
    for (i = 0; i < 600; i++) DeleteCriticalSection(&cs[i]);
    EnterCriticalSection(&cs[600]); DeleteCriticalSection(&cs[600]);
    EnterCriticalSection(&cs[601]); DeleteCriticalSection(&cs[601]);
    say("usage: step 2 (heap freed, 602 sections deleted, 2 of them while held)");
    Sleep(1300);
    CHECK(heap != 0, "ran");
}
