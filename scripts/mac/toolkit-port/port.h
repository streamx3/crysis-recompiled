/* port.h for mac-test.sh's syntax check of the AntiStatic runtime (S5): the minimum the runtime core
   needs from a port to compile. Nothing is linked or run. */
#pragma once
#define PORT_TITLE "mac-test syntax check"
#define PORT_SLUG "mac-test-syntax"
#define PORT_ENV "MACTEST"
#define PORT_VROOT "C:\\TEST"
#define PORT_START_DIR ""
#define PORT_EXE "test.exe"
#define PORT_CMDLINE_ARGS ""
#define PORT_VOLUME_LABEL "TEST"
#define PORT_ARENA_START 0x01000000u
