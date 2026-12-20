/* dll_loader.c - see dll_loader.h. No game code. */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "win32hle.h"
#include "dll_loader.h"

#define MAX_DLLS 32
static const hle_dll *g_dlls[MAX_DLLS];
static int g_ndll;
int hle_dll_unresolved;

static void base_name(const char *path, char *out, size_t n) {
    const char *b = strrchr(path, '/');
    b = b ? b + 1 : path;
    size_t k = 0;
    for (; b[k] && k + 1 < n; k++) out[k] = (char)((b[k] >= 'A' && b[k] <= 'Z') ? b[k] + 32 : b[k]);
    out[k] = 0;
}

static int g_strict;
/* resolver: "Name" or "dll#N" (pe_loader passes no DLL name for by-name imports) */
static uint32_t resolve(const char *name) {
    const char *hash = strchr(name, '#');
    for (int i = 0; i < g_ndll; i++) {
        const hle_dll *d = g_dlls[i];
        uint32_t va = 0;
        if (hash) {
            size_t n = (size_t)(hash - name);
            if (!strncasecmp(d->name, name, n) && (d->name[n] == 0 || d->name[n] == '.'))
                va = hle_dll_export(d, NULL, (uint32_t)strtoul(hash + 1, NULL, 10));
        } else {
            va = hle_dll_export(d, name, 0);
        }
        if (va) return va;
    }
    uint32_t va = hle_resolve(name);
    if (va) return va;
    if (!g_strict) return hle_resolve_or_stub(name);
    fprintf(stderr, "[loader] unresolved import %s\n", name);
    return 0;
}

int hle_dll_load(const char *host_path, hle_dll *d, int strict) {
    memset(d, 0, sizeof *d);
    if (recomp_pe_map(host_path, &d->img) != 0) return 1;
    if (d->img.base != d->img.image_base)
        fprintf(stderr, "[loader] warning: %s mapped at 0x%08X, not its base 0x%08X: lifted VAs will not match\n",
                host_path, d->img.base, d->img.image_base);
    base_name(host_path, d->name, sizeof d->name);
    /* export directory from the mapped headers */
    uint32_t b = d->img.base;
    uint32_t nt = b + MEM32(b + 0x3C);
    uint32_t opt = nt + 24;
    if (MEM16(opt) == 0x10B && MEM32(opt + 92) > 0) {     /* PE32, NumberOfRvaAndSizes */
        d->exp_rva = MEM32(opt + 96);
        d->exp_size = MEM32(opt + 100);
    }
    char guest[1024];
    hle_guest_path(host_path, guest, sizeof guest);
    hle_module_add(guest, d->img.base, d->img.resource_rva, d->img.resource_size, 0);
    g_strict = strict;
    hle_dll_unresolved = recomp_pe_bind(&d->img, resolve);
    if (g_ndll < MAX_DLLS) g_dlls[g_ndll++] = d;
    fprintf(stderr, "[loader] %s at 0x%08X, entry 0x%08X, exports %u, %d unresolved imports\n",
            d->name, d->img.base, d->img.entry,
            d->exp_rva ? MEM32(b + d->exp_rva + 20) : 0, hle_dll_unresolved);
    return strict && hle_dll_unresolved ? 2 : 0;
}

uint32_t hle_dll_export(const hle_dll *d, const char *name, uint32_t ordinal) {
    if (!d->exp_rva) return 0;
    uint32_t b = d->img.base, e = b + d->exp_rva;
    uint32_t obase = MEM32(e + 16), nfun = MEM32(e + 20), nnam = MEM32(e + 24);
    uint32_t funcs = b + MEM32(e + 28), names = b + MEM32(e + 32), ords = b + MEM32(e + 36);
    uint32_t idx = 0xFFFFFFFFu;
    if (name) {
        for (uint32_t i = 0; i < nnam; i++)
            if (!strcmp((const char *)hle_ptr(b + MEM32(names + 4 * i)), name)) { idx = MEM16(ords + 2 * i); break; }
    } else if (ordinal >= obase) {
        idx = ordinal - obase;
    }
    if (idx >= nfun) return 0;
    uint32_t rva = MEM32(funcs + 4 * idx);
    if (!rva) return 0;
    if (rva >= d->exp_rva && rva < d->exp_rva + d->exp_size) return 0;   /* forwarder: not supported */
    return b + rva;
}

uint32_t hle_dll_main(const hle_dll *d, uint32_t reason) {
    uint32_t args[3] = { d->img.base, reason, 0 };
    return hle_call_guest(d->img.entry, 3, args);
}
