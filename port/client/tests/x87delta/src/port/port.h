/* port.h for the deathfix x87 effect tests (tests/cipow; copied from exitfix tests/onexit, from port/client-runtime/tests/rt/src/port/port.h): the guest is
   src/guest/oe.exe with oe_d.dll and Wine's msvcr80.dll; the runtime is linked as the server links it.
   PORT_KEEP_EXIT_CODE: the host exit status is the program's own exit code (the tests check it). */
#pragma once
#define PORT_TITLE "deathfix x87 effect tests"
#define PORT_SLUG "crysis-merged2-cipow-tests"
#define PORT_ENV "CRT"
#define PORT_VROOT "C:\\CRT"
#define PORT_START_DIR ""
#define PORT_EXE "pw.exe"
#define PORT_CMDLINE_ARGS ""
#define PORT_VOLUME_LABEL "CRT"
#define PORT_ARENA_START 0x01000000u
#define PORT_KEEP_EXIT_CODE 1
