/* bench.c: small loops in the style of translated code. Each line "name: <ns per iteration, best of 3>
   (checksum <hex>)". Build at -O2. Optional argument: a scale factor for the iteration counts
   (default 1.0) for the time one run takes. Checksums depend on n, so they are not compared. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <math.h>
#if defined(__x86_64__)
#include <xmmintrin.h>
#endif

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static double g_scale = 1.0;
static volatile uint64_t g_seed = 0x9e3779b97f4a7c15ull;

typedef uint64_t (*loop_fn)(uint64_t n);

/* The iteration count adapts so that one run takes about 0.25 s on any machine (n is printed), so
   a 30x slower emulated loop still finishes in about a second; then best of 3. */
static void bench(const char *name, loop_fn f, uint64_t hint) {
    uint64_t n = hint / 64;
    double t = 0;
    if (n < 1000)
        n = 1000;
    for (;;) {
        double t0 = now();
        f(n);
        t = now() - t0;
        if (t >= 0.02 || n > (1ull << 40))
            break;
        n *= 4;
    }
    if (t > 0)
        n = (uint64_t)((double)n * (0.25 * g_scale / t));
    if (n < 1000)
        n = 1000;
    double best = 1e30;
    uint64_t sum = 0;
    for (int r = 0; r < 3; r++) {
        double t0 = now();
        sum = f(n);
        t = now() - t0;
        if (t < best)
            best = t;
    }
    printf("%s: %.3f (checksum %016llx, n=%llu, best %.3f s)\n", name, best * 1e9 / (double)n,
           (unsigned long long)sum, (unsigned long long)n, best);
}

static uint64_t loop_int(uint64_t n) {
    uint64_t x = g_seed, acc = 0;
    for (uint64_t i = 0; i < n; i++) {
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        acc += x + i;
    }
    return acc ^ x;
}

static uint64_t loop_double(uint64_t n) {
    double x = (double)(g_seed & 0xff) * 1e-3 + 0.5, a = 0.999999, b = 1e-7;
    for (uint64_t i = 0; i < n; i++)
        x = x * a + b;
    uint64_t r;
    memcpy(&r, &x, 8);
    return r;
}

static uint64_t loop_longdouble(uint64_t n) {
    long double x = (long double)(g_seed & 0xff) * 1e-3L + 0.5L, a = 0.999999L, b = 1e-7L;
    for (uint64_t i = 0; i < n; i++)
        x = x * a + b;
    double d = (double)x;
    uint64_t r;
    memcpy(&r, &d, 8);
    return r;
}

static uint64_t loop_sqrt(uint64_t n) {
    double x = 2.0 + (double)(g_seed & 0xf), s = 0;
    for (uint64_t i = 0; i < n; i++) {
        s += sqrt(x);
        x += 1.0;
    }
    uint64_t r;
    memcpy(&r, &s, 8);
    return r;
}

/* the translated-code style: eight 32-bit "registers", memory at 32-bit offsets from a base */
typedef struct {
    uint32_t eax, ecx, edx, ebx, esp, ebp, esi, edi;
} Regs;
#define HEAP (64u << 20)
static uint8_t *g_heap;
#define M32(a) (*(uint32_t *)(g_heap + ((uint32_t)(a) & (HEAP - 4))))

static uint64_t loop_mem32(uint64_t n) {
    Regs r;
    r.eax = (uint32_t)g_seed;
    r.ecx = 0;
    r.edx = 0x1000;
    r.ebx = 0x12345678;
    r.esp = HEAP - 0x1000;
    r.ebp = r.esp;
    r.esi = 0x00400000;
    r.edi = 0x00800000;
    for (uint64_t i = 0; i < n; i++) {
        r.ecx = M32(r.esi + (r.eax & 0xfffc));
        r.edx = r.ecx ^ r.ebx;
        r.edx += M32(r.edi + 8);
        if ((int32_t)r.edx < (int32_t)r.ecx)
            r.ebx = (r.ebx << 3) | (r.ebx >> 29);
        else
            r.ebx ^= r.edx >> 5;
        M32(r.edi + (r.ecx & 0x3ffc)) = r.edx;
        M32(r.esp - 4) = r.eax;
        r.eax = r.eax * 1103515245u + 12345u;
        r.esi += 4;
        r.esi &= 0x00ffffff;
    }
    return (uint64_t)r.eax ^ ((uint64_t)r.ebx << 32) ^ r.edx;
}

#define FN(k)                                                                                \
    __attribute__((noinline)) static uint32_t f##k(uint32_t x) {                             \
        return x * (2u * k + 1u) + k;                                                        \
    }
FN(0) FN(1) FN(2) FN(3) FN(4) FN(5) FN(6) FN(7) FN(8) FN(9) FN(10) FN(11) FN(12) FN(13) FN(14) FN(15)
static uint32_t (*volatile g_tab_init[16])(uint32_t) = {f0, f1, f2,  f3,  f4,  f5,  f6,  f7,
                                                        f8, f9, f10, f11, f12, f13, f14, f15};
static uint32_t (*g_tab[256])(uint32_t);

static uint64_t loop_call(uint64_t n) {
    uint32_t x = (uint32_t)g_seed;
    for (uint64_t i = 0; i < n; i++)
        x = g_tab[(x >> 8) & 255](x);
    return x;
}

static uint64_t g_word;
static uint64_t loop_atomic(uint64_t n) {
    for (uint64_t i = 0; i < n; i++)
        __atomic_fetch_add(&g_word, i, __ATOMIC_SEQ_CST);
    return g_word;
}

#if defined(__x86_64__)
static uint64_t loop_sse(uint64_t n) {
    __m128 x = _mm_set_ps(1.0f, 2.0f, 3.0f, (float)(g_seed & 3)), a = _mm_set1_ps(0.99999f),
           b = _mm_set1_ps(1e-6f);
    for (uint64_t i = 0; i < n; i++)
        x = _mm_add_ps(_mm_mul_ps(x, a), b);
    float o[4];
    _mm_storeu_ps(o, x);
    uint32_t r;
    memcpy(&r, &o[0], 4);
    return r ^ ((uint64_t)o[3] << 32);
}

static uint64_t loop_x87trans(uint64_t n) {
    long double x = 0.5L, y = 1.0L, acc = 0;
    for (uint64_t i = 0; i < n; i++) {
        long double s = 0, l = 0;
        __asm__ __volatile__("fldt %2\n\tfsin\n\tfstpt %0\n\tfldt %3\n\tfldt %2\n\tfyl2x\n\tfstpt %1"
                             : "=m"(s), "=m"(l)
                             : "m"(x), "m"(y));
        acc += s + l;
        x += 1e-6L;
    }
    double d = (double)acc;
    uint64_t r;
    memcpy(&r, &d, 8);
    return r;
}
#endif

int main(int argc, char **argv) {
    alarm(60);
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 1)
        g_scale = atof(argv[1]);
    if (!(g_scale > 0))
        g_scale = 1.0;
    g_heap = (uint8_t *)calloc(1, HEAP);
    if (!g_heap) {
        printf("RESULT bench failed: no memory\n");
        return 1;
    }
    for (int i = 0; i < 256; i++)
        g_tab[i] = g_tab_init[(i * 7) & 15];
    printf("sizeof(long double): %d\n", (int)sizeof(long double));
    bench("int", loop_int, 200000000ull);
    bench("double", loop_double, 100000000ull);
    bench("longdouble", loop_longdouble, 50000000ull);
    bench("sqrt", loop_sqrt, 100000000ull);
    bench("mem32", loop_mem32, 50000000ull);
    bench("call", loop_call, 100000000ull);
    bench("atomic", loop_atomic, 50000000ull);
#if defined(__x86_64__)
    bench("sse", loop_sse, 100000000ull);
    bench("x87trans", loop_x87trans, 5000000ull);
#endif
    printf("RESULT bench done\n");
    free(g_heap);
    return 0;
}
