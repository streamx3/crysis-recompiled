/* port.h for the ijl15.dll bake-off harness (a placeholder program, driver.exe, plus ijl15.dll) */
#pragma once
#define PORT_TITLE "ijl15 harness"
#define PORT_SLUG "antistatic-ijl15-harness"
#define PORT_ENV "IJLH"
#define PORT_VROOT "C:\\IJL"
#define PORT_START_DIR ""
#define PORT_EXE "driver.exe"
#define PORT_CMDLINE_ARGS ""
#define PORT_VOLUME_LABEL "IJL"
#define PORT_ARENA_START 0x01000000u     /* above driver.exe (0x400000-0x402000); ijl15.dll (0x60000000) sits inside */
