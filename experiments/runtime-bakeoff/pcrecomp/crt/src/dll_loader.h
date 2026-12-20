/*
 * dll_loader.h - a minimal loader for ONE OR MORE lifted Win32 DLLs on pcrecomp's
 * win32hle runtime (Linux, based memory). win32hle itself has none
 * (module.c's LoadLibraryA maps a relocated copy whose code never runs).
 *
 * What it does, per DLL, in the order the runtime needs:
 *   - recomp_pe_map at the DLL's linked ImageBase (the lifted C uses those VAs;
 *     call it before anything reserves "anywhere" memory, i.e. before the
 *     first hle_call_guest / mach_enter and before big hle_alloc's);
 *   - hle_module_add (so GetModuleHandleA / GetModuleFileNameA know it);
 *   - recomp_pe_bind with a resolver: guest exports of DLLs loaded earlier
 *     first (by name, or "dll#N" for ordinals), then the win32hle shims;
 *   - DllMain via hle_call_guest(entry, 3, {base, reason, reserved}).
 * Not handled: TLS callbacks, DLL_THREAD_ATTACH, forwarded exports, data imports.
 * No game code.
 */
#ifndef DLL_LOADER_H
#define DLL_LOADER_H
#include <stdint.h>
#include "pe_loader.h"

typedef struct {
    pe_image img;
    char     name[64];     /* lower-case base name, e.g. "ijl15.dll" */
    uint32_t exp_rva, exp_size;
} hle_dll;

/* Map + register + bind. strict: fail if any import is unresolved (else bind
 * unknown names to win32hle's self-naming stub). Returns 0 on success. */
int      hle_dll_load(const char *host_path, hle_dll *d, int strict);
/* Export VA by name, or by ordinal when name is NULL. 0 if absent. */
uint32_t hle_dll_export(const hle_dll *d, const char *name, uint32_t ordinal);
/* DllMain(base, reason, reserved): its eax (BOOL). */
uint32_t hle_dll_main(const hle_dll *d, uint32_t reason);
/* Unresolved import count of the last hle_dll_load. */
extern int hle_dll_unresolved;

#endif
