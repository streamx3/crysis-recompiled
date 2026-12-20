/*
 * crt_host.c - host harness: load a lifted C runtime DLL (msvcr80.dll, Wine's
 * LGPL build) on pcrecomp's win32hle runtime (headless, based memory), run its
 * DllMain(DLL_PROCESS_ATTACH), then call its exports (__cdecl, guest strings and
 * buffers in guest memory) and compare each answer with the same C function of
 * the host's glibc, computed here at run time. No game code.
 *
 * usage: crt_host <msvcr80.dll> <scratch_dir> [--trace] [--winedbg] [--perf] [--only Tnn]
 *   scratch_dir: a host folder the tests may write in (mapped to guest drive C:)
 * stdout: "Tnn<TAB>PASS|FAIL|NOT_RUN<TAB>detail" lines, PERF lines, UNIMPL lines.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <unistd.h>
#include <locale.h>
#include <sys/stat.h>
#include <sys/time.h>
#include "win32hle.h"
#include "dll_loader.h"

extern const win32hle_shim crt_shims[];
extern int crt_winedbg;
void crt_teb_fill(void);

/* ---- UNIMPLEMENTED-instruction hits (build.sh rewrites the lifter's silent markers into calls) */
#define MAXSITE 4096
static struct { uint32_t va; const char *mn; uint64_t n; } g_site[MAXSITE];
static int g_nsite;
void recomp_unimpl_hit(uint32_t va, const char *mn) {
    for (int i = 0; i < g_nsite; i++) if (g_site[i].va == va) { g_site[i].n++; return; }
    if (g_nsite < MAXSITE) { g_site[g_nsite].va = va; g_site[g_nsite].mn = mn; g_site[g_nsite].n = 1; g_nsite++; }
}

static hle_dll g_crt;
static uint32_t X(const char *name) {
    uint32_t va = hle_dll_export(&g_crt, name, 0);
    if (!va) { fprintf(stderr, "[host] export %s not found\n", name); }
    return va;
}

/* Call a guest function (__cdecl or __stdcall: the caller's stack is restored
 * either way) and return eax, edx and st(0). Same as win32hle's hle_call_guest,
 * but it reads edx and the x87 top before the registers are put back. */
typedef struct { uint32_t eax, edx; double st0; } gret;
static gret gcall_ex(uint32_t va, int n, const uint32_t *args) {
    gret r;
    mach_enter();
    recomp_func_t f = recomp_lookup(va);
    if (!f) f = recomp_lookup_import(va);
    if (!f) hle_fatal("no lifted function at 0x%08X", va);
    uint32_t s[8] = { g_eax, g_ecx, g_edx, g_esp, g_ebx, g_esi, g_edi, g_ebp };
    double st[8]; memcpy(st, g_st, sizeof st);
    int top = g_fp_top;
    for (int i = n - 1; i >= 0; i--) PUSH32(g_esp, args[i]);
    PUSH32(g_esp, RECOMP_RETADDR);
    f();
    r.eax = g_eax; r.edx = g_edx; r.st0 = g_st[0];
    g_eax = s[0]; g_ecx = s[1]; g_edx = s[2]; g_esp = s[3]; g_ebx = s[4]; g_esi = s[5]; g_edi = s[6]; g_ebp = s[7];
    memcpy(g_st, st, sizeof st); g_fp_top = top;
    mach_leave();
    return r;
}
static uint32_t C0(uint32_t va) { return hle_call_guest(va, 0, NULL); }
static uint32_t C1(uint32_t va, uint32_t a) { uint32_t v[1] = { a }; return hle_call_guest(va, 1, v); }
static uint32_t C2(uint32_t va, uint32_t a, uint32_t b) { uint32_t v[2] = { a, b }; return hle_call_guest(va, 2, v); }
static uint32_t C3(uint32_t va, uint32_t a, uint32_t b, uint32_t c) { uint32_t v[3] = { a, b, c }; return hle_call_guest(va, 3, v); }
static uint32_t CN(uint32_t va, int n, const uint32_t *v) { return hle_call_guest(va, n, v); }

/* guest memory helpers */
static uint32_t galloc(uint32_t n) { return hle_va(hle_alloc(n)); }
static uint32_t gstr(const char *s) { uint32_t n = (uint32_t)strlen(s) + 1, v = galloc(n); memcpy(hle_ptr(v), s, n); return v; }
static const char *hs(uint32_t va) { return va ? (const char *)hle_ptr(va) : "(null)"; }
static void d2(double d, uint32_t *lo, uint32_t *hi) { uint64_t u; memcpy(&u, &d, 8); *lo = (uint32_t)u; *hi = (uint32_t)(u >> 32); }

static int n_pass, n_fail, n_notrun;
static void report(const char *t, int res, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void report(const char *t, int res, const char *fmt, ...) {
    char d[2048]; va_list ap; va_start(ap, fmt); vsnprintf(d, sizeof d, fmt, ap); va_end(ap);
    for (char *p = d; *p; p++) if (*p == '\t' || *p == '\n') *p = ' ';
    const char *r = res > 0 ? "PASS" : res == 0 ? "FAIL" : "NOT_RUN";
    if (res > 0) n_pass++; else if (res == 0) n_fail++; else n_notrun++;
    printf("%s\t%s\t%s\n", t, r, d);
}
static double now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e9 + (double)t.tv_nsec; }
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static double median5(double *v) { qsort(v, 5, sizeof *v, cmpd); return v[2]; }
static int sgn(long v) { return v < 0 ? -1 : v > 0; }
static uint64_t lcg_state = 12345;
static uint32_t lcg(void) { lcg_state = lcg_state * 6364136223846793005ull + 1442695040888963407ull; return (uint32_t)(lcg_state >> 33); }

/* MSVC-style runtimes print exponents with 3 digits (1.2e+004); glibc with at
 * least 2 (1.2e+04). Normalise: drop leading zeros of an exponent beyond 2 digits. */
static void norm_exp(char *s) {
    for (char *p = s; *p; p++) {
        if ((*p == 'e' || *p == 'E') && (p[1] == '+' || p[1] == '-') && isdigit((unsigned char)p[2])) {
            char *d = p + 2, *e = d;
            while (isdigit((unsigned char)*e)) e++;
            while (e - d > 2 && *d == '0') memmove(d, d + 1, strlen(d)), e--;
        }
    }
}
static int ulp_diff(double a, double b, int64_t *out) {
    if (isnan(a) && isnan(b)) { *out = 0; return 1; }
    int64_t x, y; memcpy(&x, &a, 8); memcpy(&y, &b, 8);
    if (x < 0) x = (int64_t)0x8000000000000000ull - x;
    if (y < 0) y = (int64_t)0x8000000000000000ull - y;
    *out = x > y ? x - y : y - x;
    return 1;
}

static const char *g_dir;    /* host scratch dir = guest C:\ */
static char g_only[8];
static int want(const char *t) { return !g_only[0] || !strcmp(g_only, t); }

/* ======================================================================= tests */
static void t01(void) {
    const char *s = "hello, crysis";
    uint32_t r = C1(X("strlen"), gstr(s));
    size_t e = strlen(s);
    report("T01", r == e, "strlen guest=%u host=%zu", r, e);
}
static void t02(void) {
    int r = (int)C1(X("atoi"), gstr("-12345")), e = atoi("-12345");
    report("T02", r == e, "atoi guest=%d host=%d", r, e);
}
static void t03(void) {
    int a = (int)C2(X("_stricmp"), gstr("CryGame.DLL"), gstr("crygame.dll"));
    int ea = strcasecmp("CryGame.DLL", "crygame.dll");
    int b = (int)C2(X("strcmp"), gstr("abc"), gstr("abd")), eb = strcmp("abc", "abd");
    int c = (int)C2(X("strcmp"), gstr("abd"), gstr("abc")), ec = strcmp("abd", "abc");
    int d = (int)C2(X("strcmp"), gstr("same"), gstr("same")), ed = strcmp("same", "same");
    int ok = (a == 0) == (ea == 0) && a == 0 && sgn(b) == sgn(eb) && sgn(c) == sgn(ec) && sgn(d) == sgn(ed);
    report("T03", ok, "_stricmp=%d (host strcasecmp %d); strcmp(abc,abd)=%d host %d; strcmp(abd,abc)=%d host %d; equal=%d host %d",
           a, ea, b, eb, c, ec, d, ed);
}
static void t04(void) {
    uint32_t src = galloc(4096), dst = galloc(4096);
    uint8_t *s = hle_ptr(src), *d = hle_ptr(dst), ref[4096];
    for (int i = 0; i < 4096; i++) s[i] = (uint8_t)(i * 7 + (i >> 5)), ref[i] = s[i];
    uint32_t r = C3(X("memcpy"), dst, src, 4096);
    int same = !memcmp(d, ref, 4096);
    int m0 = (int)C3(X("memcmp"), dst, src, 4096);
    d[3000] ^= 0x80;
    int m1 = (int)C3(X("memcmp"), dst, src, 4096);
    int e1 = memcmp(d, s, 4096);
    report("T04", same && r == dst && m0 == 0 && sgn(m1) == sgn(e1),
           "memcpy ret==dst %d, bytes equal %d, memcmp equal=%d, memcmp after change=%d (host %d)", r == dst, same, m0, m1, e1);
}
static void t05(void) {
    uint32_t b = galloc(512);
    uint8_t *g = hle_ptr(b), h[512];
    for (int i = 0; i < 512; i++) g[i] = h[i] = (uint8_t)i;
    C3(X("memset"), b + 20, 0xAB, 100); memset(h + 20, 0xAB, 100);
    C3(X("memmove"), b + 10, b, 300); memmove(h + 10, h, 300);       /* overlap, forward */
    C3(X("memmove"), b + 50, b + 90, 200); memmove(h + 50, h + 90, 200);   /* overlap, backward */
    int ok = !memcmp(g, h, 512);
    int first = -1; for (int i = 0; i < 512; i++) if (g[i] != h[i]) { first = i; break; }
    report("T05", ok, "memset+memmove(overlap both ways) buffers equal=%d first diff at %d", ok, first);
}
static void t06(void) {
    uint32_t p = C1(X("malloc"), 100);
    if (!p) { report("T06", 0, "malloc(100) returned NULL"); return; }
    for (int i = 0; i < 100; i++) MEM8(p + i) = (uint8_t)(i ^ 0x5A);
    uint32_t q = C2(X("realloc"), p, 5000);
    int ok = q != 0;
    for (int i = 0; ok && i < 100; i++) if (MEM8(q + i) != (uint8_t)(i ^ 0x5A)) ok = 0;
    if (q) { memset(hle_ptr(q), 0x11, 5000); }
    uint32_t sz = q ? C1(X("_msize"), q) : 0;
    if (q) C1(X("free"), q);
    report("T06", ok && sz >= 5000, "malloc=0x%08X realloc(5000)=0x%08X contents kept=%d _msize=%u", p, q, ok, sz);
}
static void t07(void) {
    enum { SLOTS = 64 };
    uint32_t ptr[SLOTS] = {0}, size[SLOTS] = {0}; uint8_t tag[SLOTS] = {0};
    uint32_t vm = X("malloc"), vf = X("free");
    int mallocs = 0, frees = 0, bad = 0, nulls = 0;
    lcg_state = 777;
    for (int it = 0; it < 10000; it++) {
        int s = (int)(lcg() % SLOTS);
        if (ptr[s]) {
            uint8_t *p = hle_ptr(ptr[s]);
            for (uint32_t k = 0; k < size[s]; k += (size[s] > 4096 ? 61 : 1)) if (p[k] != (uint8_t)(tag[s] + k)) { bad++; break; }
            if (p[size[s] - 1] != (uint8_t)(tag[s] + size[s] - 1)) bad++;
            C1(vf, ptr[s]); frees++; ptr[s] = 0;
        }
        uint32_t n = 1 + (lcg() % 65536);
        if (lcg() % 4) n = 1 + (n % 512);      /* mostly small, a quarter up to 64 KB */
        uint32_t p = C1(vm, n); mallocs++;
        if (!p) { nulls++; continue; }
        ptr[s] = p; size[s] = n; tag[s] = (uint8_t)lcg();
        uint8_t *hp = hle_ptr(p);
        for (uint32_t k = 0; k < n; k++) hp[k] = (uint8_t)(tag[s] + k);
    }
    for (int s = 0; s < SLOTS; s++) if (ptr[s]) {
        uint8_t *p = hle_ptr(ptr[s]);
        for (uint32_t k = 0; k < size[s]; k++) if (p[k] != (uint8_t)(tag[s] + k)) { bad++; break; }
        C1(vf, ptr[s]); frees++;
    }
    report("T07", !bad && !nulls && mallocs == 10000 && frees == mallocs, "mallocs=%d frees=%d content errors=%d NULLs=%d", mallocs, frees, bad, nulls);
}
static void t08(void) {
    const char *fmt = "%d %u %x %s %c %5d|%-5d|%05d";
    uint32_t buf = galloc(256);
    uint32_t a[10] = { buf, gstr(fmt), (uint32_t)-42, 4000000000u, 0xBEEFu, gstr("str"), 'Z', 42, 42, 42 };
    int r = (int)CN(X("sprintf"), 10, a);
    char e[256]; int er = snprintf(e, sizeof e, fmt, -42, 4000000000u, 0xBEEFu, "str", 'Z', 42, 42, 42);
    report("T08", r == er && !strcmp(hs(buf), e), "guest=\"%s\" (%d) host=\"%s\" (%d)", hs(buf), r, e, er);
}
static void t09(void) {
    const char *fmt = "%.3f %10.4f %e %g";
    double v[4] = { 3.14159265, -2.5, 12345.678, 0.0001 };
    uint32_t buf = galloc(256), a[10] = { buf, gstr(fmt) };
    for (int i = 0; i < 4; i++) d2(v[i], &a[2 + 2 * i], &a[3 + 2 * i]);
    int r = (int)CN(X("sprintf"), 10, a);
    char g[256], e[256];
    snprintf(g, sizeof g, "%s", hs(buf));
    snprintf(e, sizeof e, fmt, v[0], v[1], v[2], v[3]);
    char gn[256], en[256]; strcpy(gn, g); strcpy(en, e); norm_exp(gn); norm_exp(en);
    report("T09", !strcmp(gn, en), "guest=\"%s\" (ret %d) host=\"%s\"; compared after normalising exponent width to >=2 digits: \"%s\" vs \"%s\"",
           g, r, e, gn, en);
}
static void t10(void) {
    gret a = gcall_ex(X("atof"), 1, (uint32_t[]){ gstr("3.25") });
    uint32_t endp = galloc(4);
    gret b = gcall_ex(X("strtod"), 2, (uint32_t[]){ gstr("1e10"), endp });
    double ea = atof("3.25"), eb = strtod("1e10", NULL);
    int ok = !memcmp(&a.st0, &ea, 8) && !memcmp(&b.st0, &eb, 8);
    uint64_t ua, ub, xa, xb; memcpy(&ua, &a.st0, 8); memcpy(&ub, &b.st0, 8); memcpy(&xa, &ea, 8); memcpy(&xb, &eb, 8);
    report("T10", ok, "atof guest=%.17g (0x%016llX) host 0x%016llX; strtod guest=%.17g (0x%016llX) host 0x%016llX",
           a.st0, (unsigned long long)ua, (unsigned long long)xa, b.st0, (unsigned long long)ub, (unsigned long long)xb);
}
/* the host twin of the guest comparator: wcscmp over 16-bit code units */
static int wcs16cmp(const void *pa, const void *pb) {
    const uint16_t *a = pa, *b = pb;
    while (*a && *a == *b) a++, b++;
    return *a < *b ? -1 : *a > *b;
}
static void t11(void) {
    enum { N = 1000 };
    uint32_t arr = galloc(4 * N);
    int32_t h[N];
    lcg_state = 4242;
    for (int i = 0; i < N; i++) { h[i] = 1 + (int32_t)(lcg() % 65535); MEM32(arr + 4 * i) = (uint32_t)h[i]; }
    uint32_t a[4] = { arr, N, 4, X("wcscmp") };
    CN(X("qsort"), 4, a);
    qsort(h, N, 4, wcs16cmp);
    int bad = -1;
    for (int i = 0; i < N; i++) if ((int32_t)MEM32(arr + 4 * i) != h[i]) { bad = i; break; }
    int sorted = 1; for (int i = 1; i < N; i++) if (h[i - 1] > h[i]) sorted = 0;
    report("T11", bad < 0 && sorted, "qsort of %d ints (1..65535) with the DLL's wcscmp as comparator; first mismatch vs glibc qsort at %d; host order ascending=%d",
           N, bad, sorted);
}
static void t12(void) {
    enum { SZ = 65536 };
    uint32_t path = gstr("C:\\t12.bin");
    uint32_t f = C2(X("fopen"), path, gstr("wb"));
    if (!f) { report("T12", 0, "fopen(\"w\") returned NULL"); return; }
    uint32_t buf = galloc(SZ), in = galloc(SZ);
    for (int i = 0; i < SZ; i++) MEM8(buf + i) = (uint8_t)(i * 13 + (i >> 8));
    uint32_t wa[4] = { buf, 1, SZ, f };
    uint32_t w = CN(X("fwrite"), 4, wa);
    uint32_t c1 = C1(X("fclose"), f);
    char hp[1024]; snprintf(hp, sizeof hp, "%s/t12.bin", g_dir);
    struct stat st; int hst = stat(hp, &st);
    FILE *hf = fopen(hp, "rb"); uint8_t *hb = malloc(SZ); size_t hn = hf ? fread(hb, 1, SZ, hf) : 0; if (hf) fclose(hf);
    int host_same = hn == SZ && !memcmp(hb, hle_ptr(buf), SZ); free(hb);
    f = C2(X("fopen"), path, gstr("rb"));
    uint32_t r = 0, c2 = 1;
    if (f) { uint32_t ra[4] = { in, 1, SZ, f }; r = CN(X("fread"), 4, ra); c2 = C1(X("fclose"), f); }
    int same = f && r == SZ && !memcmp(hle_ptr(in), hle_ptr(buf), SZ);
    report("T12", w == SZ && c1 == 0 && same && c2 == 0 && host_same,
           "fwrite=%u fclose=%u host file %s size=%lld host bytes equal=%d; fread=%u equal=%d fclose=%u",
           w, c1, hst == 0 ? "exists" : "missing", hst == 0 ? (long long)st.st_size : -1LL, host_same, r, same, c2);
}
static void t13(void) {
    uint32_t path = gstr("C:\\t13.txt");
    uint32_t f = C2(X("fopen"), path, gstr("w"));
    if (!f) { report("T13", 0, "fopen returned NULL"); return; }
    const char *fmt = "value=%f name=%s\n";
    uint32_t a[5] = { f, gstr(fmt) }; d2(2.71828, &a[2], &a[3]); a[4] = gstr("crysis");
    int r = (int)CN(X("fprintf"), 5, a);
    C1(X("fclose"), f);
    char e[256]; int er = snprintf(e, sizeof e, fmt, 2.71828, "crysis");
    /* read back through the guest (text mode: \n stays one byte on read) and through the host */
    f = C2(X("fopen"), path, gstr("r"));
    uint32_t in = galloc(256); memset(hle_ptr(in), 0, 256);
    uint32_t got = 0;
    if (f) { uint32_t ra[4] = { in, 1, 255, f }; got = CN(X("fread"), 4, ra); C1(X("fclose"), f); }
    char hp[1024]; snprintf(hp, sizeof hp, "%s/t13.txt", g_dir);
    char hb[256] = {0}; FILE *hf = fopen(hp, "rb"); size_t hn = hf ? fread(hb, 1, 255, hf) : 0; if (hf) fclose(hf);
    /* on disk Windows text mode writes \r\n */
    char ed[260]; snprintf(ed, sizeof ed, "%.*s\r\n", (int)strlen(e) - 1, e);
    int ok = r == er && got == (uint32_t)er && !strcmp(hs(in), e) && hn == strlen(ed) && !memcmp(hb, ed, hn);
    report("T13", ok, "fprintf ret=%d (host %d); guest read back \"%s\" (%u bytes); host sees %zu bytes on disk (expected %zu with CRLF)",
           r, er, hs(in), got, hn, strlen(ed));
}
static void t14(void) {
    char hd[1024]; snprintf(hd, sizeof hd, "%s/find", g_dir);
    mkdir(hd, 0755);
    const char *names[5] = { "alpha.txt", "Beta.dat", "gamma_long_name.bin", "d4.cfg", "e5" };
    long sizes[5] = { 0, 1, 4096, 12345, 70000 };
    for (int i = 0; i < 5; i++) {
        char p[1200]; snprintf(p, sizeof p, "%s/%s", hd, names[i]);
        FILE *f = fopen(p, "wb"); for (long k = 0; k < sizes[i]; k++) fputc((int)(k & 0xFF), f); fclose(f);
    }
    uint32_t fd = galloc(512);
    int found[5] = {0}, extra = 0, count = 0, size_bad = 0;
    char seen[1024] = "";
    int32_t h = (int32_t)C2(X("_findfirst64"), gstr("C:\\find\\*.*"), fd);
    if (h == -1) { report("T14", 0, "_findfirst64 returned -1"); return; }
    int rc = 0;
    do {
        const char *nm = (const char *)hle_ptr(fd + 40);       /* __finddata64_t: attrib, 3 x __time64_t, __int64 size, name */
        uint64_t sz = (uint64_t)MEM32(fd + 32) | (uint64_t)MEM32(fd + 36) << 32;
        if (strcmp(nm, ".") && strcmp(nm, "..")) {
            count++;
            if (strlen(seen) < 900) { strcat(seen, nm); strcat(seen, ","); }
            int k = -1; for (int i = 0; i < 5; i++) if (!strcmp(nm, names[i])) k = i;
            if (k < 0) extra++; else { found[k]++; if ((long)sz != sizes[k]) size_bad++; }
        }
        rc = (int)C2(X("_findnext64"), (uint32_t)h, fd);
    } while (rc == 0 && count < 100);
    int cl = (int)C1(X("_findclose"), (uint32_t)h);
    int all = 1; for (int i = 0; i < 5; i++) if (found[i] != 1) all = 0;
    report("T14", all && !extra && !size_bad && cl == 0, "entries=%d (%s) all 5 found once=%d extra=%d size mismatches=%d _findclose=%d",
           count, seen, all, extra, size_bad, cl);
}
static void t15(void) {
    gret t = gcall_ex(X("_time64"), 1, (uint32_t[]){ 0 });
    int64_t gt = (int64_t)((uint64_t)t.eax | (uint64_t)t.edx << 32);
    int64_t ht = (int64_t)time(NULL);
    uint32_t tb = galloc(16);
    C1(X("_ftime64"), tb);
    int64_t ms1 = (int64_t)((uint64_t)MEM32(tb) | (uint64_t)MEM32(tb + 4) << 32) * 1000 + MEM16(tb + 8);
    usleep(120000);
    C1(X("_ftime64"), tb);
    int64_t ms2 = (int64_t)((uint64_t)MEM32(tb) | (uint64_t)MEM32(tb + 4) << 32) * 1000 + MEM16(tb + 8);
    int32_t c1 = (int32_t)C0(X("clock"));
    double t0 = now_ns(); volatile double x = 0; while (now_ns() - t0 < 50e6) x += 1;
    int32_t c2 = (int32_t)C0(X("clock"));
    int ok = llabs(gt - ht) <= 5 && ms2 - ms1 >= 100 && ms2 - ms1 < 2000 && c2 > c1;
    report("T15", ok, "_time64=%lld host time=%lld diff=%lld; _ftime64 advanced %lld ms over a 120 ms sleep; clock %d -> %d",
           (long long)gt, (long long)ht, (long long)(gt - ht), (long long)(ms2 - ms1), c1, c2);
}
static void t16(void) {
    static const double v[8] = { 0.0, 0.5, -1.25, 3.14159265358979, 10.0, 100.75, -1e-3, 1e6 };
    static const double sq[8] = { 0.0, 0.5, 2.0, 3.0, 10.0, 1e-8, 12345.678, 1e300 };
    static const double pw[8][2] = { {2, 10}, {2, 0.5}, {10, -3}, {1.5, 2.5}, {-2, 3}, {0.5, -1}, {7, 0}, {2.718281828, 3.3} };
    static const double fl[8] = { 0.0, 0.5, -0.5, 1.999, -1.001, 123456.7, -1e10, 4503599627370495.5 };
    static const double fm[8][2] = { {5.5, 2}, {-5.5, 2}, {10, 3}, {1e10, 7}, {0.3, 0.1}, {-7, -3}, {100.25, 0.5}, {1, 1e-3} };
    const char *names[6] = { "sin", "cos", "sqrt", "pow", "floor", "fmod" };
    int fails = 0, n = 0; int64_t worst = 0; char diffs[1500] = "";
    for (int f = 0; f < 6; f++) {
        uint32_t va = X(names[f]);
        for (int i = 0; i < 8; i++) {
            uint32_t a[4]; double e, in0, in1 = 0; int na = 2;
            if (f == 0) { in0 = v[i]; e = sin(in0); } else if (f == 1) { in0 = v[i]; e = cos(in0); }
            else if (f == 2) { in0 = sq[i]; e = sqrt(in0); } else if (f == 3) { in0 = pw[i][0]; in1 = pw[i][1]; e = pow(in0, in1); na = 4; }
            else if (f == 4) { in0 = fl[i]; e = floor(in0); } else { in0 = fm[i][0]; in1 = fm[i][1]; e = fmod(in0, in1); na = 4; }
            d2(in0, &a[0], &a[1]); if (na == 4) d2(in1, &a[2], &a[3]);
            gret r = gcall_ex(va, na, a);
            int64_t u; ulp_diff(r.st0, e, &u);
            n++;
            if (u > worst) worst = u;
            if (u > 1) { fails++; if (strlen(diffs) < 1300) { char t[200]; snprintf(t, sizeof t, "%s(%g%s%g)=%.17g host %.17g (%lld ulp); ", names[f], in0, na == 4 ? "," : "", na == 4 ? in1 : 0.0, r.st0, e, (long long)u); strcat(diffs, t); } }
            else if (u == 1 && strlen(diffs) < 1300) { char t[120]; snprintf(t, sizeof t, "%s(%g%s%g) 1 ulp; ", names[f], in0, na == 4 ? "," : "", na == 4 ? in1 : 0.0); strcat(diffs, t); }
        }
    }
    report("T16", fails == 0, "%d values, %d beyond 1 ulp, worst %lld ulp. %s", n, fails, (long long)worst, diffs[0] ? diffs : "all bit-identical or within 1 ulp");
}
static void t17(void) {
    uint32_t r = C2(X("setlocale"), 0 /* LC_ALL */, gstr("C"));
    char saved[64]; snprintf(saved, sizeof saved, "%s", setlocale(LC_ALL, NULL)); setlocale(LC_ALL, "C");
    int bad_u = 0, bad_l = 0, bad_a = 0, first = -1;
    uint32_t vu = X("toupper"), vl = X("tolower"), va = X("isalnum");
    for (int c = 0; c < 256; c++) {
        int gu = (int)C1(vu, (uint32_t)c), gl = (int)C1(vl, (uint32_t)c), ga = (int)C1(va, (uint32_t)c);
        if (gu != toupper(c)) { bad_u++; if (first < 0) first = c; }
        if (gl != tolower(c)) { bad_l++; if (first < 0) first = c; }
        if ((ga != 0) != (isalnum(c) != 0)) { bad_a++; if (first < 0) first = c; }
    }
    setlocale(LC_ALL, saved);
    int ok = r && !strcmp(hs(r), "C") && !bad_u && !bad_l && !bad_a;
    report("T17", ok, "setlocale(LC_ALL,\"C\")=\"%s\"; mismatches over 0..255: toupper %d tolower %d isalnum %d (first at %d)",
           hs(r), bad_u, bad_l, bad_a, first);
}
static void t18(void) {
    /* Start the DLL's own _putenv on a new thread (void __cdecl f(void *) fits:
     * int _putenv(const char *), result ignored by the thread trampoline), then
     * see its effect from this thread through the DLL's getenv. Also a second
     * thread running the DLL's free on a malloc'ed block. */
    uint32_t vget = X("getenv");
    uint32_t before = C1(vget, gstr("CRT_T18"));
    uint32_t h = C3(X("_beginthread"), X("_putenv"), 0, gstr("CRT_T18=done"));
    uint32_t blk = C1(X("malloc"), 1000);
    uint32_t h2 = C3(X("_beginthread"), X("free"), 0, blk);
    uint32_t got = 0;
    double t0 = now_ns();
    while (now_ns() - t0 < 5e9) {
        got = C1(vget, gstr("CRT_T18"));
        if (got) break;
        usleep(2000);
    }
    usleep(100000);       /* give the free thread time to end */
    int ok = h != 0xFFFFFFFFu && h != 0 && h2 != 0xFFFFFFFFu && h2 != 0 && !before && got && !strcmp(hs(got), "done");
    report("T18", ok, "_beginthread(_putenv)=0x%X, _beginthread(free)=0x%X; getenv before=%s after=%s (waited %.0f ms)",
           h, h2, before ? hs(before) : "NULL", got ? hs(got) : "NULL", (now_ns() - t0) / 1e6);
}
static void t19(void) {
    int ok = 1; char det[1500] = "", t[300];
    /* strtok */
    uint32_t s = gstr("a,b;;c, dd"), d = gstr(",; ");
    char hsrc[] = "a,b;;c, dd"; char gseq[200] = "", hseq[200] = "";
    uint32_t tok = C2(X("strtok"), s, d);
    while (tok) { strcat(gseq, hs(tok)); strcat(gseq, "|"); tok = C2(X("strtok"), 0, d); }
    for (char *p = strtok(hsrc, ",; "); p; p = strtok(NULL, ",; ")) { strcat(hseq, p); strcat(hseq, "|"); }
    if (strcmp(gseq, hseq)) ok = 0;
    snprintf(t, sizeof t, "strtok %s vs %s; ", gseq, hseq); strcat(det, t);
    /* strstr */
    uint32_t hay = gstr("the crysis engine"), r1 = C2(X("strstr"), hay, gstr("sis")), r2 = C2(X("strstr"), hay, gstr("xyz"));
    const char *hh = "the crysis engine"; long e1 = strstr(hh, "sis") - hh;
    if (!r1 || (long)(r1 - hay) != e1 || r2) ok = 0;
    snprintf(t, sizeof t, "strstr off %ld (host %ld) miss=%u; ", r1 ? (long)(r1 - hay) : -1L, e1, r2); strcat(det, t);
    /* strncpy: padding and no terminator */
    uint32_t nb = galloc(16); memset(hle_ptr(nb), 'X', 16);
    char hb[16]; memset(hb, 'X', 16);
    C3(X("strncpy"), nb, gstr("abc"), 8); strncpy(hb, "abc", 8);
    C3(X("strncpy"), nb + 8, gstr("abcdefghij"), 4); strncpy(hb + 8, "abcdefghij", 4);
    if (memcmp(hle_ptr(nb), hb, 16)) ok = 0;
    snprintf(t, sizeof t, "strncpy bytes equal=%d; ", !memcmp(hle_ptr(nb), hb, 16)); strcat(det, t);
    /* _snprintf: MSVC semantics (no terminator and -1 when truncated) checked against glibc's full output */
    uint32_t sb = galloc(32); memset(hle_ptr(sb), '#', 32);
    uint32_t sa1[5] = { sb, 32, gstr("%s-%d"), gstr("ok"), 7 };
    int g1 = (int)CN(X("_snprintf"), 5, sa1);
    char e1s[64]; int e1n = snprintf(e1s, sizeof e1s, "%s-%d", "ok", 7);
    int c1 = g1 == e1n && !strcmp(hs(sb), e1s);
    char g1s[64]; snprintf(g1s, sizeof g1s, "%s", hs(sb));
    memset(hle_ptr(sb), '#', 32);
    uint32_t sa2[5] = { sb, 6, gstr("%s-%d"), gstr("toolong"), 12345 };
    int g2 = (int)CN(X("_snprintf"), 5, sa2);
    char e2s[64]; int e2n = snprintf(e2s, sizeof e2s, "%s-%d", "toolong", 12345);
    int c2 = g2 == (e2n > 6 ? -1 : e2n) && !memcmp(hle_ptr(sb), e2s, 6) && MEM8(sb + 6) == '#';
    if (!c1 || !c2) ok = 0;
    snprintf(t, sizeof t, "_snprintf fits: %d \"%s\" (host %d \"%s\"); truncated to 6: ret %d (expect -1), bytes \"%.6s\" (host prefix \"%.6s\"), byte 6 untouched=%d; ",
             g1, g1s, e1n, e1s, g2, (const char *)hle_ptr(sb), e2s, MEM8(sb + 6) == '#'); strcat(det, t);
    /* _vsnprintf through a harness wrapper: an MSVC x86 va_list is a pointer to the arguments in memory */
    uint32_t vb = galloc(64), va = galloc(16);
    MEM32(va) = (uint32_t)-77; MEM32(va + 4) = gstr("vs"); MEM32(va + 8) = 0x1F;
    uint32_t vaa[4] = { vb, 64, gstr("%d/%s/%X"), va };
    int g3 = (int)CN(X("_vsnprintf"), 4, vaa);
    char e3[64]; int e3n = snprintf(e3, sizeof e3, "%d/%s/%X", -77, "vs", 0x1F);
    if (g3 != e3n || strcmp(hs(vb), e3)) ok = 0;
    snprintf(t, sizeof t, "_vsnprintf \"%s\" %d (host \"%s\" %d); ", hs(vb), g3, e3, e3n); strcat(det, t);
    /* _itoa radix 10, 16 (two's complement for negatives, as MSVC documents), 2 */
    uint32_t ib = galloc(40);
    int vals[3] = { -255, 48879, 5 }, radix[3] = { 10, 16, 2 };
    for (int i = 0; i < 3; i++) {
        uint32_t r = C3(X("_itoa"), (uint32_t)vals[i], ib, (uint32_t)radix[i]);
        char e[40];
        if (radix[i] == 10) snprintf(e, sizeof e, "%d", vals[i]);
        else if (radix[i] == 16) snprintf(e, sizeof e, "%x", (unsigned)vals[i]);
        else { unsigned u = (unsigned)vals[i]; char tmp[40]; int k = 0; do tmp[k++] = (char)('0' + (u & 1)); while (u >>= 1); for (int j = 0; j < k; j++) e[j] = tmp[k - 1 - j]; e[k] = 0; }
        if (r != ib || strcmp(hs(ib), e)) ok = 0;
        snprintf(t, sizeof t, "_itoa(%d,%d)=\"%s\" (expected \"%s\"); ", vals[i], radix[i], hs(ib), e); strcat(det, t);
    }
    report("T19", ok, "%s", det);
}
static void t20(void) {
    report("T20", -1, "not run: a C++ throw needs guest C++ code (a function with an EH FuncInfo, its try/catch landing pads and "
           "a ThrowInfo/CatchableType table) lifted with RECOMP_EH_FRAME; the DLL alone has no such catch site to drive, and "
           "the harness cannot fabricate one without writing guest machine code that the static lifter never saw");
}

/* ======================================================================= perf */
static void perf(void) {
    uint32_t s = galloc(80); memset(hle_ptr(s), 'a', 64); MEM8(s + 64) = 0;
    char hsbuf[80]; memset(hsbuf, 'a', 64); hsbuf[64] = 0;
    uint32_t vs = X("strlen"), vm = X("malloc"), vf = X("free");
    double g1[5], h1[5], g2[5], h2[5];
    for (int r = 0; r < 5; r++) {
        uint32_t acc = 0;
        double t0 = now_ns();
        for (int i = 0; i < 1000000; i++) acc += C1(vs, s);
        g1[r] = (now_ns() - t0) / 1e6;
        if (acc != 64000000u) printf("PERF\tstrlen checksum wrong %u\n", acc);
        volatile size_t hacc = 0; char *volatile hp = hsbuf;
        t0 = now_ns();
        for (int i = 0; i < 1000000; i++) hacc += strlen(hp);
        h1[r] = (now_ns() - t0) / 1e6;
        t0 = now_ns();
        for (int i = 0; i < 100000; i++) { uint32_t p = C1(vm, 16 + (i & 255)); C1(vf, p); }
        g2[r] = (now_ns() - t0) / 1e6;
        t0 = now_ns();
        for (int i = 0; i < 100000; i++) { void *volatile p = malloc(16 + (i & 255)); free(p); }
        h2[r] = (now_ns() - t0) / 1e6;
    }
    double mg1 = median5(g1), mh1 = median5(h1), mg2 = median5(g2), mh2 = median5(h2);
    printf("PERF\tstrlen64_x1e6\tlifted_ms=%.2f\thost_ms=%.2f\tlifted_ns_per_call=%.1f\thost_ns_per_call=%.2f\n", mg1, mh1, mg1 * 1e6 / 1e6, mh1 * 1e6 / 1e6);
    printf("PERF\tmalloc_free_x1e5\tlifted_ms=%.2f\thost_ms=%.2f\tlifted_ns_per_pair=%.1f\thost_ns_per_pair=%.2f\n", mg2, mh2, mg2 * 1e6 / 1e5, mh2 * 1e6 / 1e5);
    printf("PERF\truns\tstrlen lifted ms: %.1f %.1f %.1f %.1f %.1f | malloc/free lifted ms: %.1f %.1f %.1f %.1f %.1f\n",
           g1[0], g1[1], g1[2], g1[3], g1[4], g2[0], g2[1], g2[2], g2[3], g2[4]);
    /* the bare cost of one call into a trivial guest function (__iob_func: returns a constant
     * address), i.e. the harness -> runtime -> lifted-code round trip */
    uint32_t vi = X("__iob_func"); double g3[5];
    for (int r = 0; r < 5; r++) {
        double t0 = now_ns();
        for (int i = 0; i < 1000000; i++) C0(vi);
        g3[r] = (now_ns() - t0) / 1e6;
    }
    double mg3 = median5(g3);
    printf("PERF\ttrivial_call_x1e6\tlifted_ms=%.2f\tns_per_call=%.1f\n", mg3, mg3);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s <msvcr80.dll> <scratch_dir> [--trace] [--winedbg] [--perf] [--only Tnn]\n", argv[0]); return 64; }
    const char *dll = argv[1];
    g_dir = argv[2];
    int trace = 0, do_perf = 0;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--trace")) trace = 1;
        else if (!strcmp(argv[i], "--winedbg")) crt_winedbg = 1;
        else if (!strcmp(argv[i], "--perf")) do_perf = 1;
        else if (!strcmp(argv[i], "--only") && i + 1 < argc) snprintf(g_only, sizeof g_only, "%s", argv[++i]);
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    setlocale(LC_CTYPE, "C.UTF-8");          /* for the wide-character classification above U+00FF (crt_shims.c) */

    hle_mem_init();
    hle_module_add("C:\\crt_host.exe", 0x00400000u, 0, 0, 1);
    hle_set_command_line("crt_host.exe");
    hle_set_drive('C', g_dir);
    if (chdir(g_dir) != 0) { perror(g_dir); return 4; }
    win32hle_register(crt_shims);            /* ours first: the first match wins */
    win32hle_register(win32hle_kernel32);
    win32hle_register(win32hle_kernel32_ext);
    win32hle_register(win32hle_kernel32_crt);
    win32hle_register(win32hle_module);
    win32hle_register(win32hle_eh32);
    win32hle_register(win32hle_user32);
    win32hle_register(win32hle_gdi32);
    win32hle_register(win32hle_advapi32);

    if (hle_dll_load(dll, &g_crt, 0) != 0) { printf("LOAD\tFAIL\n"); return 2; }
    printf("LOAD\tOK\tbase=0x%08X\tentry=0x%08X\tunresolved_bound_to_stub=%d\n", g_crt.img.base, g_crt.img.entry, hle_dll_unresolved);
    mach_enter(); crt_teb_fill(); mach_leave();   /* PEB, ids: what Wine's inlined helpers read */
    win32hle_trace = trace;
    double t0 = now_ns();
    uint32_t ok = hle_dll_main(&g_crt, 1);
    printf("DLLMAIN\tattach\t%u\t%.1f ms\n", ok, (now_ns() - t0) / 1e6);
    if (!ok) { printf("TOTAL: 0 pass, 0 fail, 20 not run (DllMain failed)\n"); return 3; }

    /* Data exports, as a game module's IAT would get them from dll_loader's resolver (the export's VA) */
    {
        uint32_t iob = X("_iob"), argc = X("__argc"), argv = X("__argv"), env = X("_environ"), huge = X("_HUGE"), fdiv = X("_adjust_fdiv");
        uint32_t iobf = C0(X("__iob_func"));
        double hv = 0; if (huge) memcpy(&hv, hle_ptr(huge), 8);
        uint32_t av = argv ? MEM32(argv) : 0;
        printf("DATAEXP\t_iob=0x%08X (__iob_func()=0x%08X)\t__argc=0x%08X -> %u\t__argv=0x%08X -> argv[0]=\"%s\"\t_environ=0x%08X -> 0x%08X\t_HUGE=0x%08X -> %g\t_adjust_fdiv=0x%08X -> %u\n",
               iob, iobf, argc, argc ? MEM32(argc) : 0, argv, av ? hs(MEM32(av)) : "(none)", env, env ? MEM32(env) : 0, huge, hv, fdiv, fdiv ? MEM32(fdiv) : 0);
    }
    void (*tests[])(void) = { t01, t02, t03, t04, t05, t06, t07, t08, t09, t10, t11, t12, t13, t14, t15, t16, t17, t18, t19, t20 };
    for (int i = 0; i < 20; i++) {
        char nm[8]; snprintf(nm, sizeof nm, "T%02d", i + 1);
        if (want(nm)) { fprintf(stderr, "[host] %s\n", nm); tests[i](); }
    }
    if (do_perf) perf();
    uint64_t hits = 0;
    for (int i = 0; i < g_nsite; i++) { printf("UNIMPL\t0x%08X\t%s\t%llu\n", g_site[i].va, g_site[i].mn, (unsigned long long)g_site[i].n); hits += g_site[i].n; }
    printf("UNIMPL_TOTAL\tsites_hit=%d\thits=%llu\n", g_nsite, (unsigned long long)hits);
    win32hle_trace = 0;
    uint32_t det = hle_dll_main(&g_crt, 0);
    printf("DETACH\t%u\n", det);
    printf("TOTAL: %d pass, %d fail, %d not run\n", n_pass, n_fail, n_notrun);
    fflush(stdout);
    _exit(0);
}
