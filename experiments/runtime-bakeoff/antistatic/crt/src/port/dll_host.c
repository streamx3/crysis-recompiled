/* dll_host.c: run a translated DLL's functions from host C on AntiStatic's runtime (reusable).

   How it plugs in: the build translates a placeholder program (src/mkexe.py: driver.exe, entry
   0x401000 = `xor eax,eax; ret`) first and the DLL(s) under test with load='start'. The runtime's
   main() maps every module, binds imports, runs each load='start' DLL's DllMain(PROCESS_ATTACH)
   (fatal if it returns 0), then calls the program's entry. The build config hooks that entry
   (HOOKS = {0x401000: 'harness'}); this file installs the hook in port_runtime_ready and calls
   the test's harness_main(c) there, with the DLLs attached and a live guest CPU/stack.

   Command-line arguments of the harness (taken through the runtime's port_arg):
     --harness-arg VALUE   (repeatable) handed to harness_main via harness_argv[]            */
#include <string.h>
#include <stdio.h>
#include "runtime.h"
#include "funcs.h"
#include "dll_host.h"

int harness_argc;
const char *harness_argv[32];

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

/* An export of a mapped module by name, read from its export table in guest memory. 0 if absent
   (forwarders are not followed: none in the DLLs this is used for). */
uint32_t dll_export(const char *module, const char *name)
{
    const ModuleEntry *m = module_by_name(module);
    if (!m)
        return 0;
    uint32_t b = m->base, pe = b + R32(b + 0x3c);
    uint32_t rva = R32(pe + 24 + 96), size = R32(pe + 24 + 100);
    if (!rva)
        return 0;
    uint32_t ed = b + rva, nnames = R32(ed + 24), afuncs = b + R32(ed + 28);
    uint32_t anames = b + R32(ed + 32), aords = b + R32(ed + 36);
    for (uint32_t i = 0; i < nnames; i++)
        if (!strcmp(gptr(b + R32(anames + 4 * i)), name)) {
            uint32_t f = R32(afuncs + 4 * R16(aords + 2 * i));
            if (f >= rva && f < rva + size)
                return 0;               /* forwarder */
            return b + f;
        }
    return 0;
}

uint32_t dll_base(const char *module)
{
    const ModuleEntry *m = module_by_name(module);
    return m ? m->base : 0;
}

int dll_started(const char *module)
{
    const ModuleEntry *m = module_by_name(module);
    return m && module_started(m);
}

static int harness_hook(CPU *c)
{
    int code = harness_main(c);
    /* replaces the placeholder entry: return to its caller (the runtime's sentinel) with eax */
    c->eax = (uint32_t)code;
    c->ret = R32(c->esp);
    c->esp += 4;
    return 1;
}

void port_runtime_ready(void)
{
    hook_harness = harness_hook;
}
