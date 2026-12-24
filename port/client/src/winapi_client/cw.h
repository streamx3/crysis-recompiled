/* cw.h: shared helpers of the client's extra Windows functions (src/winapi_client/*.c), on AntiStatic's
   runtime with the server port's layer (port/server/src/winapi, whose winapi.h this includes for
   WA_CALL). Host code only; no game code. Written for this port.

   Conventions of the runtime (runtime.h): API(DLL, Name, nargs) = stdcall stand-in registered by name
   (GetProcAddress finds it), ARG(n) = n-th stack argument, guest pointers are host pointers. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "winapi.h"

/* --- LAYOUT COPIES of runtime internals (re-check after a runtime update) ---------------------------
   sync.c:   #define MAXH 4096, #define HBASE 0x1000u: handles are HBASE + 4 * index, index 1..MAXH-1
   files.c:  typedef struct { int fd; uint32_t size; } Mapping;   (H_MISC object of CreateFileMappingA)
   user32x.c #define HMONITOR_ 0x00070001u: the one monitor (MonitorFromWindow, GetMonitorInfoW) */
#define CW_HBASE 0x1000u
#define CW_MAXH 4096
typedef struct { int fd; uint32_t size; } CwMapping;
#define CW_HMONITOR 0x00070001u

/* UTF-16 guest string -> UTF-8 host string (surrogate pairs joined; unpaired ones as U+FFFD);
   returns out. NULL guest pointer: "" */
char *cw_w2u(uint32_t w, char *out, size_t n);
/* UTF-8 host -> UTF-16 guest, at most cap units including the terminator; returns units written
   without the terminator */
uint32_t cw_u2w(uint32_t dst, const char *s, uint32_t cap);
/* units a UTF-8 string needs in UTF-16 (without the terminator) */
uint32_t cw_u2w_len(const char *s);
/* Windows-1252 (the runtime's GetACP) <-> UTF-8 */
char *cw_acp2u(const char *a, char *out, size_t n);
/* UTF-8 -> Windows-1252 into a host buffer ('?' for what 1252 lacks); returns bytes without NUL */
size_t cw_u2acp(const char *u, char *out, size_t n);
/* one code point of UTF-8 at *p (advanced); 0 at the end */
uint32_t cw_utf8_next(const char **p);

/* every live handle value of a type whose object is obj (count) */
int cw_handles_of(int type, const void *obj);

/* client_init.c: call once from the port's port_runtime_ready, after winapi_init() and net_init():
   registers ddraw.dll as a port-supplied module (DirectDraw probes, d3dperf_ddraw.c) */
void client_winapi_init(void);
