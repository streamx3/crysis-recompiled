/* port.h for the Crysis (GOG 6156) 32-bit headless server on AntiStatic's runtime */
#pragma once
#define PORT_TITLE "Crysis headless server"
#define PORT_SLUG "crysis-server"
#define PORT_ENV "CRYSRV"
#define PORT_VROOT "C:\\Crysis"
#define PORT_START_DIR "Bin32"
#define PORT_EXE "CrysisHeadlessServer.exe"
/* used only when the host command line has no "--" part (diffs/0003 passes the host arguments) */
#define PORT_CMDLINE_ARGS ""
#define PORT_VOLUME_LABEL "CRYSIS"
#define PORT_ARENA_START 0x01000000u
/* the processor the engine sees: the host's vendor, signature, brand and count, features MMX SSE SSE2 (runtime option
   cpu = host, diff 0014; --option cpu=p3 gives the toolkit's fixed Pentium III) */
#define PORT_CPU_MODEL "host"
