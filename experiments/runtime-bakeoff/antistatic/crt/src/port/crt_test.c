/* crt_test.c: calls into the lifted msvcr80.dll (Wine build) from host C and compares each result with
   what glibc gives for the same call, computed here at run time.
   harness args: TEST USERDIR
     TEST    T01..T20, PERF, or ALL (runs T01..T19 in one process; a fatal stop ends the run)
     USERDIR the runtime's --user folder (host path), where guest writes to C:\CRT\... land
   Output: one line per test "Tnn name: detail ... PASS|FAIL|NOT_RUN". Guest strings and buffers live in
   guest memory (galloc); calls are __cdecl through guest_call (which restores esp). Doubles come back in
   ST(0) of the guest x87 stack (c->st[c->ftop]), which is popped after reading. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>
#include <ctype.h>
#include <locale.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/time.h>
#include "runtime.h"
#include "dll_host.h"

#define DLL "msvcr80.dll"
static CPU *C;
static const char *userdir;
static int npass, nfail, nnot;
static char detail[4096];

static uint32_t fn(const char *name)
{
    uint32_t a = dll_export(DLL, name);
    if (!a)
        fatal("harness: export %s not found", name);
    return a;
}
#define CALL(name, n, ...) guest_call(C, fn(name), n, ##__VA_ARGS__)
static uint32_t gs(const char *s) { return gstrdup(s); }
static char *P(uint32_t a) { return (char *)gptr(a); }
static uint32_t lo(double d) { uint64_t u; memcpy(&u, &d, 8); return (uint32_t)u; }
static uint32_t hi(double d) { uint64_t u; memcpy(&u, &d, 8); return (uint32_t)(u >> 32); }

/* a call that returns a double in ST(0) */
static double callf(const char *name, int n, const uint32_t *args, int *ok)
{
    uint32_t top = C->ftop;
    guest_callv(C, fn(name), n, args);
    if (C->ftop != ((top - 1) & 7)) {
        *ok = 0;
        return NAN;
    }
    CPU *c = C;
    double r = (double)ST(0);
    FPOP();
    return r;
}

static void result(const char *id, const char *name, int r)
{
    const char *w = r > 0 ? "PASS" : r == 0 ? "FAIL" : "NOT_RUN";
    if (r > 0) npass++; else if (r == 0) nfail++; else nnot++;
    printf("%s %s: %s %s\n", id, name, detail, w);
    detail[0] = 0;
}
#define D(...) do { size_t _l = strlen(detail); snprintf(detail + _l, sizeof detail - _l, __VA_ARGS__); } while (0)

/* ---------------------------------------------------------------- tests */
static int t01(void)
{
    const char *s = "hello, crysis";
    uint32_t g = gs(s), r = CALL("strlen", 1, g);
    D("guest=%u host=%zu", r, strlen(s));
    return r == strlen(s);
}
static int t02(void)
{
    int32_t r = (int32_t)CALL("atoi", 1, gs("-12345"));
    D("guest=%d host=%d", r, atoi("-12345"));
    return r == atoi("-12345");
}
static int sgn(int x) { return (x > 0) - (x < 0); }
static int t03(void)
{
    int32_t a = (int32_t)CALL("_stricmp", 2, gs("CryGame.DLL"), gs("crygame.dll"));
    int32_t b = (int32_t)CALL("strcmp", 2, gs("CryAction"), gs("CrySystem"));
    int32_t b2 = (int32_t)CALL("strcmp", 2, gs("CrySystem"), gs("CryAction"));
    int h = strcasecmp("CryGame.DLL", "crygame.dll"), hb = strcmp("CryAction", "CrySystem"), hb2 = strcmp("CrySystem", "CryAction");
    D("_stricmp=%d (host %d) strcmp=%d/%d (host %d/%d)", a, h, b, b2, hb, hb2);
    return a == 0 && h == 0 && sgn(b) == sgn(hb) && sgn(b2) == sgn(hb2) && b != 0;
}
static int t04(void)
{
    enum { N = 4096 };
    uint32_t s = galloc(N), d = galloc(N);
    unsigned char ref[N];
    for (int i = 0; i < N; i++) ref[i] = P(s)[i] = (unsigned char)(i * 7 + 3);
    memset(P(d), 0, N);
    uint32_t r = CALL("memcpy", 3, d, s, N);
    int same = !memcmp(P(d), ref, N);
    int32_t c0 = (int32_t)CALL("memcmp", 3, d, s, N);
    P(d)[1000] ^= 0x40;
    int32_t c1 = (int32_t)CALL("memcmp", 3, d, s, N);
    int h1 = memcmp(P(d), P(s), N);
    D("memcpy ret ok=%d bytes ok=%d memcmp equal=%d changed=%d (host %d)", r == d, same, c0, c1, h1);
    return r == d && same && c0 == 0 && sgn(c1) == sgn(h1) && c1 != 0;
}
static int t05(void)
{
    enum { N = 512 };
    uint32_t b = galloc(N);
    unsigned char h[N];
    CALL("memset", 3, b, 0xA5, N);
    memset(h, 0xA5, N);
    int ok1 = !memcmp(P(b), h, N);
    for (int i = 0; i < 256; i++) P(b)[i] = h[i] = (unsigned char)i;
    CALL("memmove", 3, b + 10, b, 200);     /* forward overlap */
    memmove(h + 10, h, 200);
    int ok2 = !memcmp(P(b), h, N);
    CALL("memmove", 3, b, b + 37, 300);     /* backward overlap */
    memmove(h, h + 37, 300);
    int ok3 = !memcmp(P(b), h, N);
    D("memset=%d memmove fwd=%d back=%d", ok1, ok2, ok3);
    return ok1 && ok2 && ok3;
}
static int t06(void)
{
    uint32_t p = CALL("malloc", 1, 100);
    if (!p) { D("malloc returned NULL"); return 0; }
    for (int i = 0; i < 100; i++) P(p)[i] = (char)(i ^ 0x5a);
    uint32_t q = CALL("realloc", 2, p, 5000);
    int ok = q != 0;
    for (int i = 0; ok && i < 100; i++) ok = P(q)[i] == (char)(i ^ 0x5a);
    memset(P(q) + 100, 1, 4900);        /* the whole new size is writable */
    uint32_t sz = CALL("_msize", 1, q);
    CALL("free", 1, q);
    D("malloc=%08x realloc=%08x kept=%d _msize=%u", p, q, ok, sz);
    return ok && sz >= 5000;
}
static int t07(void)
{
    enum { N = 10000, LIVE = 64 };
    uint32_t live[LIVE] = {0}, lsz[LIVE] = {0};
    unsigned seed = 12345;
    int bad = 0;
    for (int i = 0; i < N; i++) {
        int k = i % LIVE;
        if (live[k]) {
            unsigned char tag = (unsigned char)live[k];
            for (uint32_t j = 0; j < lsz[k]; j += 1 + lsz[k] / 16)
                if ((unsigned char)P(live[k])[j] != (unsigned char)(tag + j)) { bad++; break; }
            CALL("free", 1, live[k]);
        }
        seed = seed * 1103515245u + 12345u;
        uint32_t sz = 1 + (seed >> 8) % 65536;
        uint32_t p = CALL("malloc", 1, sz);
        if (!p) { D("malloc(%u) NULL at %d", sz, i); return 0; }
        for (uint32_t j = 0; j < sz; j += 1 + sz / 16) P(p)[j] = (char)((unsigned char)p + j);
        live[k] = p; lsz[k] = sz;
    }
    for (int k = 0; k < LIVE; k++) if (live[k]) CALL("free", 1, live[k]);
    D("10000 malloc/free (sizes 1..65536, %d live), content errors %d", LIVE, bad);
    return bad == 0;
}
static int t08(void)
{
    const char *f = "%d %u %x %s %c %5d|%-5d|%05d";
    uint32_t buf = galloc(256);
    int32_t n = (int32_t)CALL("sprintf", 10, buf, gs(f), (uint32_t)-42, 4000000000u, 0xbeefu, gs("crysis"), (uint32_t)'Z', 42u, 42u, 42u);
    char h[256];
    int hn = snprintf(h, sizeof h, f, -42, 4000000000u, 0xbeefu, "crysis", 'Z', 42, 42, 42);
    D("guest=\"%s\" (%d) host=\"%s\" (%d)", P(buf), n, h, hn);
    return n == hn && !strcmp(P(buf), h);
}
/* exponents: MSVC-style runtimes print at least 3 digits (e+004); glibc 2. Normalised to 2 digits
   (a leading 0 of a 3-digit exponent removed) before comparing. */
static void norm_exp(char *s)
{
    for (char *p = s; *p; p++)
        if ((*p == 'e' || *p == 'E') && (p[1] == '+' || p[1] == '-') && p[2] == '0' &&
            isdigit((unsigned char)p[3]) && isdigit((unsigned char)p[4]) && !isdigit((unsigned char)p[5]))
            memmove(p + 2, p + 3, strlen(p + 3) + 1);
}
static int t09(void)
{
    const char *f = "%.3f %10.4f %e %g";
    double a = 3.14159265, b = -2.5, cc = 12345.678, d = 0.0001;
    uint32_t buf = galloc(256);
    CALL("sprintf", 10, buf, gs(f), lo(a), hi(a), lo(b), hi(b), lo(cc), hi(cc), lo(d), hi(d));
    char g[256], h[256];
    snprintf(g, sizeof g, "%s", P(buf));
    snprintf(h, sizeof h, f, a, b, cc, d);
    norm_exp(g);
    D("guest=\"%s\" normalised=\"%s\" host=\"%s\"", P(buf), g, h);
    return !strcmp(g, h);
}
static int t10(void)
{
    int ok = 1;
    uint32_t a1[1] = {gs("3.25")};
    double r1 = callf("atof", 1, a1, &ok);
    uint32_t endp = galloc(4), s2 = gs("1e10");
    uint32_t a2[2] = {s2, endp};
    double r2 = callf("strtod", 2, a2, &ok);
    double h1 = atof("3.25"), h2 = strtod("1e10", NULL);
    int b1 = !memcmp(&r1, &h1, 8), b2 = !memcmp(&r2, &h2, 8);
    D("atof=%.17g (host %.17g, bitwise %d) strtod=%.17g (host %.17g, bitwise %d) end+%u x87ok=%d",
      r1, h1, b1, r2, h2, b2, R32(endp) - s2, ok);
    return ok && b1 && b2 && R32(endp) - s2 == 4;
}
static int cmp_host(const void *a, const void *b) { int x = *(const int *)a, y = *(const int *)b; return (x > y) - (x < y); }
static int t11(void)
{
    enum { N = 1000 };
    uint32_t arr = galloc(4 * N);
    int h[N];
    unsigned seed = 99;
    for (int i = 0; i < N; i++) {
        seed = seed * 1664525u + 1013904223u;
        h[i] = (int)(seed >> 4) - (1 << 27);
        W32(arr + 4 * i, (uint32_t)h[i]);
    }
    /* the comparator is guest code: cmp_int, hand-written x86 in the placeholder exe (src/mkexe.py,
       0x401010) and lifted with it */
    CALL("qsort", 4, arr, (uint32_t)N, 4u, 0x401010u);
    qsort(h, N, sizeof(int), cmp_host);
    int same = 1;
    for (int i = 0; i < N; i++) if ((int)R32(arr + 4 * i) != h[i]) { same = 0; D("differs at %d ", i); break; }
    D("1000 ints sorted by guest comparator; equal to host qsort: %d", same);
    return same;
}
static int host_read(const char *rel, unsigned char *buf, long cap, long *n)
{
    char p[2048];
    snprintf(p, sizeof p, "%s/%s", userdir, rel);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    *n = (long)fread(buf, 1, cap, f);
    fclose(f);
    return 1;
}
static int t12(void)
{
    enum { N = 65536 };
    uint32_t data = galloc(N), back = galloc(N);
    for (int i = 0; i < N; i++) P(data)[i] = (char)(i * 31 + (i >> 8));
    uint32_t path = gs("C:\\CRT\\t12.bin");
    uint32_t f = CALL("fopen", 2, path, gs("wb"));
    if (!f) { D("fopen(w) NULL"); return 0; }
    uint32_t w = CALL("fwrite", 4, data, 1u, (uint32_t)N, f);
    uint32_t c1 = CALL("fclose", 1, f);
    f = CALL("fopen", 2, path, gs("rb"));
    if (!f) { D("fopen(r) NULL"); return 0; }
    memset(P(back), 0, N);
    uint32_t r = CALL("fread", 4, back, 1u, (uint32_t)N, f);
    uint32_t c2 = CALL("fclose", 1, f);
    int same = !memcmp(P(back), P(data), N);
    static unsigned char hb[N + 16];
    long hn = 0;
    int hok = host_read("t12.bin", hb, sizeof hb, &hn) && hn == N && !memcmp(hb, P(data), N);
    D("fwrite=%u fclose=%u fread=%u fclose=%u same=%d host file <user>/t12.bin %ld bytes ok=%d", w, c1, r, c2, same, hn, hok);
    return w == N && r == N && !c1 && !c2 && same && hok;
}
static int t13(void)
{
    double v = 2.71828;
    uint32_t path = gs("C:\\CRT\\t13.txt");
    uint32_t f = CALL("fopen", 2, path, gs("w"));
    if (!f) { D("fopen NULL"); return 0; }
    int32_t n = (int32_t)CALL("fprintf", 5, f, gs("value=%.4f name=%s\n"), lo(v), hi(v), gs("nanosuit"));
    CALL("fclose", 1, f);
    char h[128];
    snprintf(h, sizeof h, "value=%.4f name=%s\n", v, "nanosuit");
    f = CALL("fopen", 2, path, gs("r"));
    uint32_t buf = galloc(128);
    memset(P(buf), 0, 128);
    uint32_t got = f ? CALL("fgets", 3, buf, 128u, f) : 0;
    if (f) CALL("fclose", 1, f);
    unsigned char hb[256] = {0};
    long hn = 0;
    host_read("t13.txt", hb, sizeof hb - 1, &hn);
    /* text mode: "\n" is written as "\r\n" on disk and read back as "\n" */
    char hdisk[160];
    snprintf(hdisk, sizeof hdisk, "value=%.4f name=%s\r\n", v, "nanosuit");
    D("fprintf=%d read back=\"%.*s\" host=\"%.*s\" disk %ld bytes crlf=%d", n, (int)strcspn(P(buf), "\n"), P(buf),
      (int)strcspn(h, "\n"), h, hn, !strcmp((char *)hb, hdisk));
    return got && !strcmp(P(buf), h) && n == (int)strlen(h) && !strcmp((char *)hb, hdisk);   /* (fprintf counts the program's characters, not the CR added on disk) */
}
static int t14(void)
{
    static const char *names[5] = {"alpha.txt", "bravo.dat", "charlie.bin", "delta.log", "echo.cfg"};
    static const long sizes[5] = {0, 17, 4096, 70000, 123};
    char dir[2048], p[2300];
    snprintf(dir, sizeof dir, "%s/findtest", userdir);
    mkdir(dir, 0755);
    for (int i = 0; i < 5; i++) {
        snprintf(p, sizeof p, "%s/%s", dir, names[i]);
        FILE *f = fopen(p, "wb");
        for (long j = 0; j < sizes[i]; j++) fputc((int)(j & 0xff), f);
        fclose(f);
    }
    /* struct __finddata64_t: attrib +0, time_create +8, time_access +16, time_write +24, size +32, name +40 */
    uint32_t fd = galloc(304 + 16);
    int32_t h = (int32_t)CALL("_findfirst64", 2, gs("C:\\CRT\\findtest\\*"), fd);
    if (h == -1) { D("_findfirst64 returned -1"); return 0; }
    int seen[5] = {0}, extra = 0, bad = 0, count = 0;
    do {
        const char *n = P(fd + 40);
        uint64_t sz = R64(fd + 32);
        if (!strcmp(n, ".") || !strcmp(n, "..")) continue;
        count++;
        int k = -1;
        for (int i = 0; i < 5; i++) if (!strcmp(n, names[i])) k = i;
        if (k < 0) { extra++; D("extra %s ", n); continue; }
        seen[k]++;
        if ((long)sz != sizes[k]) { bad++; D("%s size %llu want %ld ", n, (unsigned long long)sz, sizes[k]); }
    } while ((int32_t)CALL("_findnext64", 2, (uint32_t)h, fd) == 0);
    int32_t cl = (int32_t)CALL("_findclose", 1, (uint32_t)h);
    int all = 1;
    for (int i = 0; i < 5; i++) all &= seen[i] == 1;
    D("entries=%d all 5 once=%d extra=%d size mismatches=%d _findclose=%d", count, all, extra, bad, cl);
    return all && !extra && !bad && cl == 0;
}
static int t15(void)
{
    uint32_t t = galloc(8);
    CALL("_time64", 1, t);
    int64_t g = (int64_t)R64(t), h = (int64_t)time(NULL);
    /* struct __timeb64: time +0 (8), millitm +8, timezone +10, dstflag +12 */
    uint32_t tb = galloc(16);
    CALL("_ftime64", 1, tb);
    int64_t t1 = (int64_t)R64(tb); unsigned m1 = R16(tb + 8);
    uint32_t c1 = CALL("clock", 0);
    struct timespec ts = {0, 30 * 1000000};
    nanosleep(&ts, NULL);
    volatile double x = 0;
    for (int i = 0; i < 3000000; i++) x += i;      /* clock() counts CPU or wall time: both advance */
    CALL("_ftime64", 1, tb);
    int64_t t2 = (int64_t)R64(tb); unsigned m2 = R16(tb + 8);
    uint32_t c2 = CALL("clock", 0);
    double ft1 = t1 + m1 / 1000.0, ft2 = t2 + m2 / 1000.0;
    D("_time64=%lld host=%lld diff=%lld; _ftime64 %.3f -> %.3f; clock %u -> %u", (long long)g, (long long)h,
      (long long)(g - h), ft1, ft2, c1, c2);
    return llabs(g - h) <= 5 && ft2 > ft1 && c2 > c1 && llabs(t1 - h) <= 5;
}
static uint64_t ord(double d) { int64_t i; memcpy(&i, &d, 8); return i < 0 ? (uint64_t)(-(i & INT64_MAX)) : (uint64_t)i; }
static uint64_t ulps(double a, double b)
{
    if (isnan(a) && isnan(b)) return 0;
    if (isnan(a) || isnan(b)) return UINT64_MAX;
    uint64_t x = ord(a), y = ord(b);
    return x > y ? x - y : y - x;
}
static int t16(void)
{
    static const double v[8] = {0.0, 0.5, -1.25, 3.14159265358979, 10.0, -100.75, 1e-5, 12345.6789};
    static const double w[8] = {2.0, -0.5, 3.0, 0.25, 1.5, 2.0, 7.0, -1.0};   /* second operand: pow, fmod */
    const char *names[6] = {"sin", "cos", "sqrt", "pow", "floor", "fmod"};
    int ok = 1, worst_fail = 0, compared = 0;
    for (int f = 0; f < 6; f++) {
        for (int i = 0; i < 8; i++) {
            double x = v[i], y = w[i], g, h;
            int okx = 1;
            uint32_t a[4] = {lo(x), hi(x), lo(y), hi(y)};
            g = callf(names[f], f == 3 || f == 5 ? 4 : 2, a, &okx);
            switch (f) {
            case 0: h = sin(x); break;
            case 1: h = cos(x); break;
            case 2: h = sqrt(x); break;
            case 3: h = pow(x, y); break;
            case 4: h = floor(x); break;
            default: h = fmod(x, y); break;
            }
            uint64_t u = ulps(g, h);
            compared++;
            if (!okx || u > 1) {
                ok = 0;
                worst_fail++;
                D("%s(%g%s%g)=%.17g host %.17g (%llu ulp, x87ok %d); ", names[f], x, f == 3 || f == 5 ? "," : "",
                  f == 3 || f == 5 ? y : 0.0, g, h, (unsigned long long)u, okx);
            }
        }
    }
    D("%d values compared, %d beyond 1 ulp", compared, worst_fail);
    return ok;
}
static int t17(void)
{
    setlocale(LC_ALL, "C");
    uint32_t r = CALL("setlocale", 2, 0u, gs("C"));
    const char *s = r ? P(r) : "(null)";
    int bad_up = 0, bad_lo = 0, bad_al = 0;
    for (int ch = 0; ch < 256; ch++) {
        if ((int32_t)CALL("toupper", 1, (uint32_t)ch) != toupper(ch)) bad_up++;
        if ((int32_t)CALL("tolower", 1, (uint32_t)ch) != tolower(ch)) bad_lo++;
        if ((CALL("isalnum", 1, (uint32_t)ch) != 0) != (isalnum(ch) != 0)) bad_al++;
    }
    D("setlocale=\"%s\" mismatches over 0..255: toupper %d tolower %d isalnum %d", s, bad_up, bad_lo, bad_al);
    return r && !strcmp(s, "C") && !bad_up && !bad_lo && !bad_al;
}
static double mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static int t18(void)
{
    /* (a) a CRT function as the thread body: _strupr(char *) on a guest string, void(void*)-compatible */
    uint32_t s = gs("thread body ran in msvcr80");
    uint32_t h1 = CALL("_beginthread", 3, fn("_strupr"), 0u, s);
    /* (b) hand-written guest code (placeholder exe, 0x401030: *p = 1) */
    uint32_t flag = galloc(4);
    W32(flag, 0);
    uint32_t h2 = CALL("_beginthread", 3, 0x401030u, 0u, flag);
    double t0 = mono();
    int done1 = 0, done2 = 0;
    while (mono() - t0 < 5.0 && !(done1 && done2)) {
        done1 = !strcmp(P(s), "THREAD BODY RAN IN MSVCR80");
        done2 = __atomic_load_n((uint32_t *)gptr(flag), __ATOMIC_ACQUIRE) == 1;
        usleep(1000);
    }
    usleep(50000);                      /* let both threads leave _endthread */
    D("_beginthread handles %08x %08x; _strupr thread done=%d (\"%s\"); set_flag thread done=%d; %.1f ms",
      h1, h2, done1, P(s), done2, (mono() - t0) * 1e3);
    return h1 != 0xffffffffu && h2 != 0xffffffffu && h1 && h2 && done1 && done2;
}
static int t19(void)
{
    int ok = 1;
    /* strtok */
    char hbuf[64] = "alpha, beta,,gamma delta";
    uint32_t g = gs(hbuf), delim = gs(", ");
    char gt[256] = "", ht[256] = "";
    for (uint32_t t = CALL("strtok", 2, g, delim); t; t = CALL("strtok", 2, 0u, delim)) { strcat(gt, P(t)); strcat(gt, "|"); }
    for (char *t = strtok(hbuf, ", "); t; t = strtok(NULL, ", ")) { strcat(ht, t); strcat(ht, "|"); }
    ok &= !strcmp(gt, ht);
    D("strtok %s (host %s); ", gt, ht);
    /* strstr */
    uint32_t hay = gs("CryEngine2 by Crytek"), r1 = CALL("strstr", 2, hay, gs("Cry")), r2 = CALL("strstr", 2, hay, gs("tek")),
             r3 = CALL("strstr", 2, hay, gs("xyz"));
    const char *H = "CryEngine2 by Crytek";
    int s1 = r1 - hay == strstr(H, "Cry") - H, s2 = r2 - hay == strstr(H, "tek") - H, s3 = r3 == 0;
    ok &= s1 && s2 && s3;
    D("strstr %d%d%d; ", s1, s2, s3);
    /* strncpy: short source pads with NULs, long source not terminated */
    uint32_t d = galloc(16);
    memset(P(d), 'x', 16);
    char hd[16];
    memset(hd, 'x', 16);
    CALL("strncpy", 3, d, gs("abc"), 8u);
    strncpy(hd, "abc", 8);
    int n1 = !memcmp(P(d), hd, 16);
    CALL("strncpy", 3, d, gs("0123456789ABCDEF"), 5u);
    strncpy(hd, "0123456789ABCDEF", 5);
    int n2 = !memcmp(P(d), hd, 16);
    ok &= n1 && n2;
    D("strncpy pad=%d trunc=%d; ", n1, n2);
    /* _snprintf: fits -> length; too long -> -1 and no terminator (MSVC semantics, unlike C99 snprintf) */
    uint32_t b = galloc(64);
    memset(P(b), '#', 64);
    int32_t k1 = (int32_t)CALL("_snprintf", 6, b, 32u, gs("%s-%d-%04x"), gs("crysis"), 2007u, 0xabu);
    char hb[64];
    int hk1 = snprintf(hb, sizeof hb, "%s-%d-%04x", "crysis", 2007, 0xab);
    int e1 = k1 == hk1 && !strcmp(P(b), hb);
    char g1[64];
    snprintf(g1, sizeof g1, "%.40s", P(b));
    memset(P(b), '#', 64);
    int32_t k2 = (int32_t)CALL("_snprintf", 4, b, 5u, gs("%s"), gs("overflowing"));
    int e2 = k2 == -1 && !memcmp(P(b), "overf", 5) && P(b)[5] == '#';
    ok &= e1 && e2;
    D("_snprintf \"%s\"=%d (host \"%s\" %d) fits=%d overflow ret %d ok=%d; ", g1, k1, hb, hk1, e1, k2, e2);
    /* _vsnprintf through a harness wrapper: the va_list is a guest pointer to the arguments as a
       cdecl caller would push them */
    uint32_t va = galloc(16);
    W32(va, (uint32_t)-7);
    W32(va + 4, gs("va"));
    W32(va + 8, 0x1234u);
    memset(P(b), 0, 64);
    int32_t k3 = (int32_t)CALL("_vsnprintf", 4, b, 64u, gs("[%d|%s|%X]"), va);
    snprintf(hb, sizeof hb, "[%d|%s|%X]", -7, "va", 0x1234);
    int e3 = k3 == (int)strlen(hb) && !strcmp(P(b), hb);
    ok &= e3;
    D("_vsnprintf \"%s\" ok=%d; ", P(b), e3);
    /* _itoa: no glibc equivalent; host reference from snprintf / a radix-2 loop */
    int vals[3] = {-12345, 255, 0x7fffffff}, radix[3] = {10, 16, 2};
    int e4 = 1;
    for (int i = 0; i < 3; i++) {
        uint32_t ib = galloc(40);
        uint32_t rr = CALL("_itoa", 3, (uint32_t)vals[i], ib, (uint32_t)radix[i]);
        char ref[40];
        if (radix[i] == 10) snprintf(ref, sizeof ref, "%d", vals[i]);
        else if (radix[i] == 16) snprintf(ref, sizeof ref, "%x", (unsigned)vals[i]);
        else { unsigned u = (unsigned)vals[i]; char t[40]; int n = 0; do { t[n++] = '0' + (u & 1); u >>= 1; } while (u); for (int j = 0; j < n; j++) ref[j] = t[n - 1 - j]; ref[n] = 0; }
        if (rr != ib || strcmp(P(ib), ref)) { e4 = 0; D("_itoa(%d,%d)=\"%s\" want \"%s\" ", vals[i], radix[i], P(ib), ref); }
    }
    ok &= e4;
    D("_itoa=%d", e4);
    return ok;
}

/* ---------------------------------------------------------------- performance */
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }
static size_t (*volatile host_strlen)(const char *) = strlen;
static void *(*volatile host_malloc)(size_t) = malloc;
static void (*volatile host_free)(void *) = free;
static void perf(void)
{
    char s64[65];
    for (int i = 0; i < 64; i++) s64[i] = 'a' + i % 26;
    s64[64] = 0;
    uint32_t g = gs(s64), f_strlen = fn("strlen"), f_malloc = fn("malloc"), f_free = fn("free");
    double gl[5], hl[5], gm[5], hm[5], gc[5];
    uint32_t ia = galloc(8);
    W32(ia, 1); W32(ia + 4, 2);
    volatile size_t sink = 0;
    for (int r = 0; r < 5; r++) {
        double t = mono();
        for (int i = 0; i < 1000000; i++) sink += guest_call(C, f_strlen, 1, g);
        gl[r] = (mono() - t) / 1e6 * 1e9;
        t = mono();
        for (int i = 0; i < 1000000; i++) sink += host_strlen(s64);
        hl[r] = (mono() - t) / 1e6 * 1e9;
        t = mono();
        for (int i = 0; i < 100000; i++) { uint32_t p = guest_call(C, f_malloc, 1, (uint32_t)(16 + (i & 255))); guest_call(C, f_free, 1, p); }
        gm[r] = (mono() - t) / 1e5 * 1e9;
        t = mono();
        for (int i = 0; i < 100000; i++) { void *p = host_malloc(16 + (i & 255)); host_free(p); }
        hm[r] = (mono() - t) / 1e5 * 1e9;
        t = mono();                     /* the bare cost of a host->guest call: the 12-instruction cmp_int */
        for (int i = 0; i < 1000000; i++) sink += guest_call(C, 0x401010u, 2, ia, ia + 4);
        gc[r] = (mono() - t) / 1e6 * 1e9;
    }
    qsort(gc, 5, 8, cmpd);
    qsort(gl, 5, 8, cmpd); qsort(hl, 5, 8, cmpd); qsort(gm, 5, 8, cmpd); qsort(hm, 5, 8, cmpd);
    printf("PERF strlen(64 B) x1e6: lifted median %.1f ns/call (runs %.1f..%.1f), host %.1f ns/call (%.1f..%.1f), overhead %.1f ns/call\n",
           gl[2], gl[0], gl[4], hl[2], hl[0], hl[4], gl[2] - hl[2]);
    printf("PERF malloc+free (16..271 B) x1e5: lifted median %.1f ns/pair (runs %.1f..%.1f), host %.1f ns/pair (%.1f..%.1f), overhead %.1f ns/pair\n",
           gm[2], gm[0], gm[4], hm[2], hm[0], hm[4], gm[2] - hm[2]);
    printf("PERF guest_call of a 12-instruction guest function (cmp_int) x1e6: median %.1f ns/call (runs %.1f..%.1f)\n", gc[2], gc[0], gc[4]);
    (void)sink;
}

static const struct { const char *id, *name; int (*f)(void); } tests[] = {
    {"T01", "strlen", t01}, {"T02", "atoi", t02}, {"T03", "_stricmp/strcmp", t03}, {"T04", "memcpy/memcmp 4KB", t04},
    {"T05", "memset/memmove overlap", t05}, {"T06", "malloc/realloc/free", t06}, {"T07", "10000 malloc/free", t07},
    {"T08", "sprintf integers/strings", t08}, {"T09", "sprintf floats", t09}, {"T10", "atof/strtod", t10},
    {"T11", "qsort with guest comparator", t11}, {"T12", "fopen/fwrite/fread 64KB", t12}, {"T13", "fprintf float+string", t13},
    {"T14", "_findfirst64/_findnext64", t14}, {"T15", "_time64/_ftime64/clock", t15}, {"T16", "sin/cos/sqrt/pow/floor/fmod", t16},
    {"T17", "setlocale C + ctype", t17}, {"T18", "_beginthread guest function", t18}, {"T19", "strtok/strstr/strncpy/_snprintf/_vsnprintf/_itoa", t19},
};

int harness_main(CPU *c)
{
    C = c;
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *which = harness_argc > 0 ? harness_argv[0] : "ALL";
    userdir = harness_argc > 1 ? harness_argv[1] : ".";
    extern int static_cs_inits;
    printf("INFO msvcr80 DllMain(PROCESS_ATTACH) ran and returned nonzero: %d (static critical sections initialised lazily so far: %d)\n",
           dll_started(DLL), static_cs_inits);
    if (!dll_started(DLL))
        return 1;
    if (!strcmp(which, "PERF")) { perf(); return 0; }
    if (!strcmp(which, "EHDIAG")) {
        /* diagnostic, not a test: throw a C++ int through the lifted _CxxThrowException with no
           handler registered (fs:[0] chain empty). Expected: Wine's code builds the exception record
           and calls RaiseException(0xe06d7363), the runtime's dispatcher finds no handler and stops
           with "...C++ exception of type .H that nothing catches". MSVC x86 throw structures: */
        uint32_t td = galloc(16), ct = galloc(28), cta = galloc(8), ti = galloc(16), obj = galloc(4);
        W32(td, 0); W32(td + 4, 0); memcpy(P(td + 8), ".H", 3);            /* TypeDescriptor for int */
        W32(ct, 1); W32(ct + 4, td); W32(ct + 8, 0); W32(ct + 12, (uint32_t)-1); W32(ct + 16, 0);
        W32(ct + 20, 4); W32(ct + 24, 0);                                     /* CatchableType */
        W32(cta, 1); W32(cta + 4, ct);                                        /* CatchableTypeArray */
        W32(ti, 0); W32(ti + 4, 0); W32(ti + 8, 0); W32(ti + 12, cta);        /* ThrowInfo */
        W32(obj, 42);
        printf("EHDIAG fs:[0]=%08x; calling _CxxThrowException(&42, ThrowInfo)\n", R32(c->fs_base));
        CALL("_CxxThrowException", 2, obj, ti);
        printf("EHDIAG _CxxThrowException returned (unexpected)\n");
        return 1;
    }
    if (!strcmp(which, "T20")) {
        snprintf(detail, sizeof detail, "needs guest C++ code: a function that throws (_CxxThrowException with a ThrowInfo) inside a try "
                 "block whose FuncInfo is registered through __CxxFrameHandler3; this harness has no guest C++ code");
        result("T20", "C++ exception round trip", -1);
        return 0;
    }
    for (size_t i = 0; i < sizeof tests / sizeof *tests; i++)
        if (!strcmp(which, "ALL") || !strcmp(which, tests[i].id))
            result(tests[i].id, tests[i].name, tests[i].f());
    printf("SUMMARY %d pass, %d fail, %d not run\n", npass, nfail, nnot);
    return nfail ? 1 : 0;
}
