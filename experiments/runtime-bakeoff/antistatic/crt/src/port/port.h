/* port.h for the msvcr80 bake-off harness (a placeholder program, driver.exe, plus msvcr80.dll) */
#pragma once
#define PORT_TITLE "msvcr80 harness"
#define PORT_SLUG "antistatic-crt-harness"
#define PORT_ENV "CRTH"
#define PORT_VROOT "C:\\CRT"
#define PORT_START_DIR ""
#define PORT_EXE "driver.exe"
#define PORT_CMDLINE_ARGS ""
#define PORT_VOLUME_LABEL "CRT"
#define PORT_ARENA_START 0x01000000u     /* above driver.exe (0x400000-0x402000); msvcr80.dll (0x10000000) sits inside */
