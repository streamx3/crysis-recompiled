/* harness_host.c: drives host-C tests on AntiStatic's runtime from the hooked entry of a placeholder
   program (driver.exe, src/harness/mkexe.py; build config HOOKS = {0x401000: 'harness'}), as the
   msvcr80 trial's dll_host.c does. Registers the network DLLs (net_init) in port_runtime_ready.
     --harness-arg VALUE   (repeatable) handed to harness_main via harness_argv[]            */
#include <string.h>
#include <stdio.h>
#include "runtime.h"
#include "funcs.h"

int harness_argc;
const char *harness_argv[32];
int harness_main(CPU *c);
void net_init(void);

int port_arg(int argc, char **argv, int i)
{
    if (!strcmp(argv[i], "--harness-arg") && i + 1 < argc) {
        if (harness_argc < 32)
            harness_argv[harness_argc++] = argv[i + 1];
        return 2;
    }
    return 0;
}
void port_usage(void) { fprintf(stderr, "  harness: [--harness-arg VALUE]...\n"); }

static int harness_hook(CPU *c)
{
    int code = harness_main(c);
    c->eax = (uint32_t)code;
    c->ret = R32(c->esp);
    c->esp += 4;
    return 1;
}

void port_runtime_ready(void)
{
    net_init();
    hook_harness = harness_hook;
}
