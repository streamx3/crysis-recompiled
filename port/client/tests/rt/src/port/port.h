/* port.h for the client-runtime tests (tests/rt): the guest is src/guest/crt.exe with crt_d.dll and Wine's
   msvcr80.dll; the runtime is linked as the server links it (toolkit runtime + src/winapi + src/net +
   src/port/port_server.c). PORT_KEEP_EXIT_CODE: the host exit status is the program's own exit code (the
   tests check it). Options come from the command line (--option arena_high=on ...) or -D (build.sh PORTDEF). */
#pragma once
#define PORT_TITLE "client-runtime tests"
#define PORT_SLUG "crysis-client-runtime-tests"
#define PORT_ENV "CRT"
#define PORT_VROOT "C:\\CRT"
#define PORT_START_DIR ""
#define PORT_EXE "crt.exe"
#define PORT_CMDLINE_ARGS ""
#define PORT_VOLUME_LABEL "CRT"
#define PORT_ARENA_START 0x01000000u
#define PORT_KEEP_EXIT_CODE 1
