/* dll_host.h: host-side scaffolding to drive translated DLLs on AntiStatic's runtime (see dll_host.c) */
#pragma once
#include <stdint.h>
#include "cpu.h"

extern int harness_argc;
extern const char *harness_argv[32];
/* the test: runs inside the hooked placeholder entry, the load='start' DLLs already attached;
   its return value becomes the process exit code */
int harness_main(CPU *c);
uint32_t dll_export(const char *module, const char *name);   /* guest address or 0 */
uint32_t dll_base(const char *module);
int dll_started(const char *module);                         /* DllMain(PROCESS_ATTACH) ran and returned nonzero */
