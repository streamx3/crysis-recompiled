/* port_client_runtime.h: the runtime options the playable client is built with, for the client's port.h
   to include after its own PORT_ names (#include "port_client_runtime.h"). The server's port.h does not
   include it, so the server keeps the toolkit's defaults until these are tested there. Each is also a
   run-time option (--option key=value, or options.txt in the user folder), which wins over the default.

   arena_high = on       program memory above 2 GB too (0x80000000-0xffff0000, runtime/win32/mem.c): the
                         original is large-address-aware and had 4 GB on 64-bit Windows.
   sleep0 = yield        Sleep(0) gives the processor away and returns, as on Windows; the toolkit's default
                         (nap) turns the fourth Sleep(0) in a row into a 1 ms sleep, which costs a
                         millisecond a wait wherever two threads hand work over in a Sleep(0) loop.
   thread_priority       left at the toolkit's default, apply: SetThreadPriority's value becomes the
                         thread's nice value only where the host lets the process undo it (RLIMIT_NICE). */
#pragma once
#define PORT_ARENA_HIGH 1
#define PORT_SLEEP0 "yield"
