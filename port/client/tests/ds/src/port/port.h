/* port.h for the sound2 DirectSound guest test (tests/ds): the guest is src/guest/dstest.exe (no C runtime); the
   runtime is linked as the client-runtime tests link it (toolkit runtime + src/winapi + src/net + port_server.c +
   the fake Direct3D bridge) PLUS win.c and SDL3, so that the mixer is pulled by SDL's audio device (the disk driver
   in every run: tests/ds/run.sh refuses others). PORT_KEEP_EXIT_CODE: the host exit status is the guest's. */
#pragma once
#define PORT_TITLE "dsound guest test"
#define PORT_SLUG "crysis-sound2-dstest"
#define PORT_ENV "DST"
#define PORT_VROOT "C:\\DST"
#define PORT_START_DIR ""
#define PORT_EXE "dstest.exe"
#define PORT_CMDLINE_ARGS ""
#define PORT_VOLUME_LABEL "DST"
#define PORT_ARENA_START 0x01000000u
#define PORT_KEEP_EXIT_CODE 1
