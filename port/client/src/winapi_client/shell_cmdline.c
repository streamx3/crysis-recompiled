/* shell_cmdline.c: shell32 CommandLineToArgvW (the renderer parses the command line for "forceapi" and
   "adapter"). Host code only; written for this port from the documented rules.

   CommandLineToArgvW(cmdline, &argc): one LocalAlloc block (freed by the caller with LocalFree) holding
   argc + 1 pointers (the last NULL) followed by the strings. Rules (shell32's, as documented):
   - the first argument (the program name) ends at the first space or tab, or, if it starts with a
     quote, at the next quote; backslashes are not special in it
   - in the others: 2n backslashes before a quote give n backslashes and the quote opens or closes a
     quoted part; 2n+1 backslashes before a quote give n backslashes and a literal quote; backslashes
     not followed by a quote are literal; spaces and tabs outside quoted parts separate arguments;
     inside a quoted part a doubled quote "" gives a literal quote (and a tripled one closes, as shell32)
   - an empty command line ("") gives one argument, the program's own path (GetModuleFileNameW)
   - argc NULL: NULL, ERROR_INVALID_PARAMETER */
#include <stdlib.h>
#include <string.h>
#include "cw.h"

static int sp(uint16_t c) { return c == ' ' || c == '\t'; }

/* splits src (n units) into args written into out (units) with NUL after each; returns argc, sets *units */
static int split(const uint16_t *s, uint16_t *out, uint32_t *units)
{
    int argc = 0;
    uint32_t o = 0;
    /* argv[0] */
    if (*s == '"') {
        s++;
        while (*s && *s != '"') out[o++] = *s++;
        if (*s == '"') s++;
    } else {
        while (*s && !sp(*s)) out[o++] = *s++;
    }
    out[o++] = 0;
    argc = 1;
    while (sp(*s)) s++;
    if (!*s) { *units = o; return argc; }
    /* the rest, with backslash/quote rules */
    int qcount = 0, bcount = 0, inarg = 1;
    while (*s) {
        if (sp(*s) && qcount == 0) {
            out[o++] = 0;
            argc++;
            bcount = 0;
            while (sp(*s)) s++;
            inarg = *s != 0;
            continue;
        } else if (*s == '\\') {
            out[o++] = *s++;
            bcount++;
        } else if (*s == '"') {
            if ((bcount & 1) == 0) {
                o -= (uint32_t)(bcount / 2);   /* half the backslashes; the quote toggles */
                qcount++;
            } else {
                o -= (uint32_t)(bcount / 2 + 1);
                out[o++] = '"';
            }
            s++;
            bcount = 0;
            while (*s == '"') {              /* runs of quotes: every third gives a literal quote */
                if (++qcount == 3) {
                    out[o++] = '"';
                    qcount = 0;
                }
                s++;
            }
            if (qcount == 2) qcount = 0;
        } else {
            out[o++] = *s++;
            bcount = 0;
        }
    }
    if (inarg) { out[o++] = 0; argc++; }
    *units = o;
    return argc;
}

API(SHELL32, CommandLineToArgvW, 2)
{
    uint32_t cl = ARG(0), pargc = ARG(1);
    if (!pargc) { set_last_error(87); return 0; }
    uint32_t n = 0;
    uint16_t *src;
    if (!cl || !R16(cl)) {                   /* "": the program's path */
        uint32_t b = galloc(2 * 600);
        uint32_t k = WA_CALL(c, w_KERNEL32_GetModuleFileNameW, 0, b, 600);
        src = calloc(k + 3, 2);
        src[0] = '"';
        for (uint32_t i = 0; i < k; i++) src[i + 1] = (uint16_t)R16(b + 2 * i);
        src[k + 1] = '"';
        gfree(b);
    } else {
        while (R16(cl + 2 * n)) n++;
        src = calloc(n + 1, 2);
        for (uint32_t i = 0; i < n; i++) src[i] = (uint16_t)R16(cl + 2 * i);
    }
    size_t cap = 2 * (n + 600) + 4;
    uint16_t *out = calloc(cap, 2);
    uint32_t units = 0;
    int argc = split(src, out, &units);
    uint32_t block = heap_alloc(process_heap, 4u * (uint32_t)(argc + 1) + 2u * units, 0);
    if (!block) { free(src); free(out); set_last_error(8); return 0; }
    uint32_t strs = block + 4u * (uint32_t)(argc + 1), p = strs;
    int a = 0;
    W32(block, strs);
    for (uint32_t i = 0; i < units; i++) {
        W16(p, out[i]);
        p += 2;
        if (!out[i] && ++a < argc) W32(block + 4u * (uint32_t)a, p);
    }
    W32(block + 4u * (uint32_t)argc, 0);
    W32(pargc, (uint32_t)argc);
    free(src);
    free(out);
    LOG(LOG_API, "CommandLineToArgvW -> %d argument(s)", argc);
    return block;
}
