/*
 * ijl_host.c - host harness: run a lifted Intel JPEG Library 1.5 DLL (ijl15.dll)
 * natively on pcrecomp's win32hle runtime (headless, based memory) and decode
 * JPEGs from memory buffers through its exported API. No game code: the guest
 * code comes from the lifted C linked into this program; this file only knows
 * the public IJL interface (ijl.h layout, verified at run time).
 *
 * usage: ijl_host <ijl15.dll> <MANIFEST.tsv> <jpeg_dir> <out_dir> [--reps N] [--trace] [--usecpu N] [--peek VA:LEN]...
 * stdout: machine-readable lines (DLLMAIN, VERSION, RESULT, UNIMPL, PEEK, DETACH).
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "win32hle.h"
#include "dll_loader.h"

/* ---- UNIMPLEMENTED-instruction hits (build.sh rewrites the lifter's silent markers into calls) */
#define MAXSITE 1024
static struct { uint32_t va; const char *mn; uint64_t n; } g_site[MAXSITE];
static int g_nsite;
void recomp_unimpl_hit(uint32_t va, const char *mn) {
    for (int i = 0; i < g_nsite; i++) if (g_site[i].va == va) { g_site[i].n++; return; }
    if (g_nsite < MAXSITE) { g_site[g_nsite].va = va; g_site[g_nsite].mn = mn; g_site[g_nsite].n = 1; g_nsite++; }
}

/* ---- IJL public interface (ijl.h) */
enum { IJL_JBUFF_READPARAMS = 1, IJL_JBUFF_READWHOLEIMAGE = 3 };
enum { IJL_RGB = 1, IJL_BGR = 2, IJL_YCBCR = 3, IJL_G = 4 };
enum { P_DIBBytes = 4, P_DIBWidth = 8, P_DIBHeight = 12, P_DIBPadBytes = 16, P_DIBChannels = 20,
       P_DIBColor = 24, P_DIBSubsampling = 28, P_JPGFile = 32, P_JPGBytes = 36, P_JPGSizeBytes = 40,
       P_JPGWidth = 44, P_JPGHeight = 48, P_JPGChannels = 52, P_JPGColor = 56, P_JPGSubsampling = 60 };
#define PROPS_SIZE (256u * 1024u)

/* ---- argument logging for the dynamic-binding calls (--trace): delegate to win32hle's own shims */
static recomp_func_t orig_LoadLibraryA, orig_GetProcAddress, orig_RegOpenKeyExA;
static int g_trace_args;
static recomp_func_t find_shim(const win32hle_shim *t, const char *name) {
    for (; t->name; t++) if (!strcmp(t->name, name)) return t->fn;
    return NULL;
}
static void w_LoadLibraryA(void) {
    char nm[260]; snprintf(nm, sizeof nm, "%s", A32(0) ? ASTR(0) : "(null)");
    orig_LoadLibraryA();
    if (g_trace_args) fprintf(stderr, "[args] LoadLibraryA(\"%s\") = 0x%08X\n", nm, g_eax);
}
static void w_GetProcAddress(void) {
    uint32_t h = A32(0), n = A32(1);
    char nm[260];
    if (n < 0x10000) snprintf(nm, sizeof nm, "#%u", n); else snprintf(nm, sizeof nm, "%s", (const char *)hle_ptr(n));
    orig_GetProcAddress();
    if (g_trace_args) fprintf(stderr, "[args] GetProcAddress(0x%08X, \"%s\") = 0x%08X\n", h, nm, g_eax);
}
static void w_RegOpenKeyExA(void) {
    uint32_t root = A32(0); char nm[260]; snprintf(nm, sizeof nm, "%s", A32(1) ? ASTR(1) : "(null)");
    orig_RegOpenKeyExA();
    if (g_trace_args) fprintf(stderr, "[args] RegOpenKeyExA(0x%08X, \"%s\") = %d\n", root, nm, (int)g_eax);
}
static const win32hle_shim host_shims[] = {
    { "LoadLibraryA", w_LoadLibraryA }, { "GetProcAddress", w_GetProcAddress }, { "RegOpenKeyExA", w_RegOpenKeyExA }, { 0, 0 }
};

static uint32_t va_GetLibVersion, va_Init, va_Free, va_Read, va_ErrorStr;

static int32_t ijl_call(uint32_t va, int n, uint32_t a0, uint32_t a1) {
    uint32_t args[2] = { a0, a1 };
    return (int32_t)hle_call_guest(va, n, args);
}
static const char *errstr(int32_t code) {
    uint32_t s = (uint32_t)ijl_call(va_ErrorStr, 1, (uint32_t)code, 0);
    return s ? (const char *)hle_ptr(s) : "(null)";
}
static double now_ms(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static double median(double *v, int n) { qsort(v, (size_t)n, sizeof *v, cmpd); return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2; }
static const char *gstr(uint32_t va) { return va ? (const char *)hle_ptr(va) : "(null)"; }

static uint8_t *read_file(const char *path, uint32_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *p = malloc((size_t)n);
    if (fread(p, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(p); return NULL; }
    fclose(f); *len = (uint32_t)n; return p;
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: %s <dll> <manifest.tsv> <jpeg_dir> <out_dir> [--reps N] [--trace] [--usecpu N] [--peek VA:LEN]...\n", argv[0]); return 64; }
    const char *dll = argv[1], *manifest = argv[2], *jdir = argv[3], *odir = argv[4];
    int reps = 20, trace = 0, usecpu = -1;
    const char *peeks[16]; int npeek = 0;
    for (int i = 5; i < argc; i++) {
        if (!strcmp(argv[i], "--reps") && i + 1 < argc) reps = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--trace")) trace = 1;
        else if (!strcmp(argv[i], "--usecpu") && i + 1 < argc) usecpu = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--peek") && i + 1 < argc && npeek < 16) peeks[npeek++] = argv[++i];
    }
    if (reps < 1) reps = 1;
    setvbuf(stdout, NULL, _IOLBF, 0);

    hle_mem_init();
    /* a pseudo main image, so GetModuleHandleA(NULL)/GetModuleFileNameA(NULL) answer as for a host exe */
    hle_module_add("C:\\ijl_host.exe", 0x00400000u, 0, 0, 1);
    hle_set_command_line("ijl_host.exe");
    orig_LoadLibraryA = find_shim(win32hle_module, "LoadLibraryA");
    orig_GetProcAddress = find_shim(win32hle_module, "GetProcAddress");
    orig_RegOpenKeyExA = find_shim(win32hle_advapi32, "RegOpenKeyExA");
    if (orig_LoadLibraryA && orig_GetProcAddress && orig_RegOpenKeyExA) win32hle_register(host_shims);   /* first match wins */
    win32hle_register(win32hle_kernel32);
    win32hle_register(win32hle_kernel32_ext);
    win32hle_register(win32hle_kernel32_crt);
    win32hle_register(win32hle_module);
    win32hle_register(win32hle_eh32);
    win32hle_register(win32hle_user32);
    win32hle_register(win32hle_gdi32);
    win32hle_register(win32hle_advapi32);

    /* optional: the library's documented CPU override (a REG_DWORD it reads at start-up) */
    if (usecpu >= 0) {
        hle_reg_set_dword(0x80000002u, "Software\\Intel Corporation\\PLSuite\\IJLib", "USECPU", (uint32_t)usecpu);
        printf("USECPU\t%d\n", usecpu);
    }
    static hle_dll d;
    if (hle_dll_load(dll, &d, 1) != 0) { printf("LOAD\tFAIL\tunresolved=%d\n", hle_dll_unresolved); return 2; }
    printf("LOAD\tOK\tbase=0x%08X\tentry=0x%08X\tunresolved=%d\n", d.img.base, d.img.entry, hle_dll_unresolved);
    va_GetLibVersion = hle_dll_export(&d, "ijlGetLibVersion", 0);
    va_Init = hle_dll_export(&d, "ijlInit", 0);
    va_Free = hle_dll_export(&d, "ijlFree", 0);
    va_Read = hle_dll_export(&d, "ijlRead", 0);
    va_ErrorStr = hle_dll_export(&d, "ijlErrorStr", 0);
    printf("EXPORTS\tGetLibVersion=0x%08X\tInit=0x%08X\tFree=0x%08X\tRead=0x%08X\tErrorStr=0x%08X\n",
           va_GetLibVersion, va_Init, va_Free, va_Read, va_ErrorStr);
    if (!va_GetLibVersion || !va_Init || !va_Free || !va_Read || !va_ErrorStr) { printf("EXPORTS\tFAIL\n"); return 2; }

    win32hle_trace = trace; g_trace_args = trace;
    uint32_t ok = hle_dll_main(&d, 1);   /* DLL_PROCESS_ATTACH: the DLL's own CRT start-up */
    printf("DLLMAIN\tattach\t%u\n", ok);
    if (!ok) return 3;

    uint32_t v = (uint32_t)ijl_call(va_GetLibVersion, 0, 0, 0);
    if (v) printf("VERSION\tptr=0x%08X\tmajor=%d\tminor=%d\tbuild=%d\tName=%s\tVersion=%s\tInternalVersion=%s\tBuildDate=%s\tCallConv=%s\n",
                  v, (int)MEM32(v), (int)MEM32(v + 4), (int)MEM32(v + 8), gstr(MEM32(v + 12)), gstr(MEM32(v + 16)),
                  gstr(MEM32(v + 20)), gstr(MEM32(v + 24)), gstr(MEM32(v + 28)));
    else printf("VERSION\tptr=0\n");

    uint8_t *props = hle_alloc(PROPS_SIZE);
    uint32_t pva = hle_va(props);
#define P32(off) MEM32(pva + (off))

    FILE *mf = fopen(manifest, "r");
    if (!mf) { perror(manifest); return 4; }
    char line[1024];
    int first = 1;
    while (fgets(line, sizeof line, mf)) {
        if (first) { first = 0; continue; }
        char name[256], mode[16]; int ew, eh;
        if (sscanf(line, "%255[^\t]\t%d\t%d\t%15[^\t]", name, &ew, &eh, mode) != 4) continue;
        int ech = !strcmp(mode, "L") ? 1 : 3;
        char path[2048];
        snprintf(path, sizeof path, "%s/%s", jdir, name);
        uint32_t jlen;
        uint8_t *jhost = read_file(path, &jlen);
        if (!jhost) { printf("RESULT\t%s\tREADFAIL\n", name); continue; }
        uint8_t *jg = hle_alloc(jlen);          /* the JPEG, copied into guest memory */
        memcpy(jg, jhost, jlen);
        free(jhost);

        uint8_t *outg = NULL, *first_out = NULL;
        uint32_t outlen = 0;
        int32_t rp = 0, ri = 0, rp_first = 0, ri_first = 0;
        int consistent = 1, w = 0, h = 0, ch = 0, jcol = 0, jsub = 0, set_g = 0;
        double t_img[256], t_all[256];
        if (reps > 256) reps = 256;
        for (int r = 0; r < reps; r++) {
            memset(props, 0, PROPS_SIZE);
            double t0 = now_ms();
            int32_t ri0 = ijl_call(va_Init, 1, pva, 0);
            if (ri0 != 0) { printf("RESULT\t%s\tINITFAIL\t%d\t%s\n", name, ri0, errstr(ri0)); break; }
            P32(P_JPGBytes) = hle_va(jg);
            P32(P_JPGSizeBytes) = jlen;
            rp = ijl_call(va_Read, 2, pva, IJL_JBUFF_READPARAMS);
            w = (int)P32(P_JPGWidth); h = (int)P32(P_JPGHeight); ch = (int)P32(P_JPGChannels);
            jcol = (int)P32(P_JPGColor); jsub = (int)P32(P_JPGSubsampling);
            if (rp == 0 && w > 0 && h > 0) {
                if (!outg) { outlen = (uint32_t)w * (uint32_t)h * 3u; outg = hle_alloc(outlen); first_out = malloc(outlen); }
                memset(outg, 0, outlen);
                P32(P_DIBWidth) = (uint32_t)w;
                P32(P_DIBHeight) = (uint32_t)h;            /* positive: top-down, as ijl.h documents */
                P32(P_DIBChannels) = 3;
                P32(P_DIBColor) = IJL_BGR;
                P32(P_DIBPadBytes) = 0;
                P32(P_DIBBytes) = hle_va(outg);
                if (ch == 1 && jcol != IJL_G) { P32(P_JPGColor) = IJL_G; set_g = 1; }
                double t1 = now_ms();
                ri = ijl_call(va_Read, 2, pva, IJL_JBUFF_READWHOLEIMAGE);
                t_img[r] = now_ms() - t1;
            } else {
                ri = -9999; t_img[r] = 0;
            }
            int32_t rf = ijl_call(va_Free, 1, pva, 0);
            t_all[r] = now_ms() - t0;
            if (rf != 0) printf("NOTE\t%s\tijlFree returned %d (%s)\n", name, rf, errstr(rf));
            if (r == 0) {
                rp_first = rp; ri_first = ri;
                if (outg) memcpy(first_out, outg, outlen);
                if (rp) printf("NOTE\t%s\tREADPARAMS %d: %s\n", name, rp, errstr(rp));
                if (ri && ri != -9999) printf("NOTE\t%s\tREADWHOLEIMAGE %d: %s\n", name, ri, errstr(ri));
            } else {
                if (rp != rp_first || ri != ri_first || (outg && memcmp(first_out, outg, outlen))) consistent = 0;
            }
            /* --trace stays on for the whole run (use it with --reps 1) */
        }
        if (first_out) {
            char op[2048];
            snprintf(op, sizeof op, "%s/%s.bgr", odir, name);
            char *dot = strstr(op, ".jpg.bgr"); if (dot) strcpy(dot, ".bgr");
            FILE *of = fopen(op, "wb");
            if (of) { fwrite(first_out, 1, outlen, of); fclose(of); }
            free(first_out);
        }
        printf("RESULT\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%.3f\t%.3f\t%d\t%d\t%d\t%d\t%d\n",
               name, w, h, ch, jcol, jsub, rp_first, ri_first,
               median(t_img, reps), median(t_all, reps), reps, consistent, ew, eh, ech);
        if (set_g) printf("NOTE\t%s\tJPGColor was %d after READPARAMS; set to IJL_G\n", name, jcol);
        hle_free(jg);
        if (outg) hle_free(outg);
    }
    fclose(mf);

    for (int i = 0; i < npeek; i++) {
        uint32_t va = (uint32_t)strtoul(peeks[i], NULL, 0);
        const char *c = strchr(peeks[i], ':');
        uint32_t n = c ? (uint32_t)strtoul(c + 1, NULL, 0) : 16;
        printf("PEEK\t0x%08X\t", va);
        for (uint32_t k = 0; k < n; k++) printf("%02X", MEM8(va + k));
        printf("\n");
    }
    int hit_sites = 0; uint64_t hits = 0;
    for (int i = 0; i < g_nsite; i++) { printf("UNIMPL\t0x%08X\t%s\t%llu\n", g_site[i].va, g_site[i].mn, (unsigned long long)g_site[i].n); hit_sites++; hits += g_site[i].n; }
    printf("UNIMPL_TOTAL\tsites_hit=%d\thits=%llu\n", hit_sites, (unsigned long long)hits);
    uint32_t det = hle_dll_main(&d, 0);   /* DLL_PROCESS_DETACH */
    printf("DETACH\t%u\n", det);
    return 0;
}
