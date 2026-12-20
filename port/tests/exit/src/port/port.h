/* port.h for the exit tests (tests/exit): the guest is src/guest/exit_test.exe with its DLLs; the
   runtime is linked as the server links it (toolkit runtime + src/winapi + src/net + src/port/port_server.c).
   PORT_KEEP_EXIT_CODE: the host exit status is the program's own exit code (the tests check it). */
#pragma once
#define PORT_TITLE "exit tests"
#define PORT_SLUG "crysis-server-exit-tests"
#define PORT_ENV "EXITT"
#define PORT_VROOT "C:\\EXIT"
#define PORT_START_DIR ""
#define PORT_EXE "exit_test.exe"
#define PORT_CMDLINE_ARGS ""
#define PORT_VOLUME_LABEL "EXIT"
#define PORT_ARENA_START 0x01000000u
#define PORT_KEEP_EXIT_CODE 1
