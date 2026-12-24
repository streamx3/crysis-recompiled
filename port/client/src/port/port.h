/* port.h for the Crysis (GOG 6156) 32-bit CLIENT on AntiStatic's runtime (port/client/build).
   Derived from port/server/src/port/port.h: only the program's name, title and environment prefix differ. */
#pragma once
#define PORT_TITLE "Crysis"
#define PORT_SLUG "crysis-client"
#define PORT_ENV "CRYCLI"
#define PORT_VROOT "C:\\Crysis"
#define PORT_START_DIR "Bin32"
#define PORT_EXE "Crysis.exe"
/* used only when the host command line has no "--" part (the host arguments after "--" are the program's) */
#define PORT_CMDLINE_ARGS ""
#define PORT_VOLUME_LABEL "CRYSIS"
#define PORT_ARENA_START 0x01000000u
/* the processor the engine sees: the host's vendor, signature, brand and count, features MMX SSE SSE2 (as the server) */
#define PORT_CPU_MODEL "host"
/* the client's runtime options (port/client-runtime port-0011: arena_high on, sleep0 yield); included after the
   PORT_ names above, as that header asks (port/client/level) */
#include "port_client_runtime.h"
