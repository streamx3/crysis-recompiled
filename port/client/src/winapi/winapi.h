/* winapi.h: shared helpers for the port's extra Windows functions (src/winapi/*.c) on AntiStatic's
   runtime. Host code only; no game code. Conventions of the runtime (runtime.h): API(DLL, Name, nargs)
   = stdcall, ARG(n) = n-th stack argument, guest pointers are host pointers (identity mapping). */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "runtime.h"

/* call a runtime stdcall stand-in from host C with the given arguments, on a scratch area of the
   guest stack below the caller's frame; returns its eax, leaves esp/ret/eax as they were */
uint32_t wa_call(CPU *c, void (*fn)(CPU *), int n, const uint32_t *a);
#define WA_CALL(c, fn, ...) ({ void fn(CPU *); uint32_t a_[] = {__VA_ARGS__}; \
                               wa_call((c), fn, (int)(sizeof a_ / sizeof *a_), a_); })
#define WA_CALL0(c, fn) ({ void fn(CPU *); wa_call((c), fn, 0, NULL); })

/* the runtime's file object (files.c:280, "typedef struct { int fd; char path[1024]; int is_std; } File"):
   LAYOUT COPY. files.c keeps it static; handle_get(h, H_FILE) returns it. Re-check after a runtime update. */
typedef struct { int fd; char path[1024]; int is_std; } WaFile;
WaFile *wa_file(uint32_t h);

/* host path back to the Windows path the program sees (PORT_VROOT\rel for files in the user or game
   folder); 0 if the file lies outside both */
int wa_host_to_win(const char *host, char *out, size_t n);
/* Windows error for an errno */
uint32_t wa_win_error(int e);
/* FILETIME (100 ns since 1601) of a host timespec */
uint64_t wa_filetime(int64_t sec, long nsec);

/* call once from the port's game_init (or port_runtime_ready): registers psapi.dll and dbghelp.dll as
   port-supplied modules so LoadLibrary/GetModuleHandle + GetProcAddress find them */
void winapi_init(void);
