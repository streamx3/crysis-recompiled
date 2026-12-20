/* bench.c (version 2): small loops in the style of translated code, and single x87 instructions next to
   the same work in SSE2 double (x86-64) and in arm64 double (native arm64).

   Each line: "name: <ns per op, best of 3> (checksum <hex>, n=<iterations>, ops/iteration=<k>, best <s> s)".
   An op is one loop iteration for the first group and one instruction (or one load-op-store group, see
   the names) for the instruction group, where each iteration runs the same instruction 8 times.
   Build at -O2. Arguments: [scale] [name ...]: a factor for the time of one run (default 1.0) and,
   optionally, the loops to run (default: all that this architecture has). Run with "list" to print the
   names.

   Version 1 lost its sse loop: Apple clang inlined it, dropped the calibration call whose result was
   unused, and the iteration count ran away. Now every result goes into a volatile sink, loops are called
   through a volatile pointer, calibration stops at 2^34 iterations, a loop that still takes no time is
   reported as invalid, and every loop runs in a child process with its own 30 s limit: a loop that hangs
   prints "name: timeout" and the others still run. */
#define _GNU_SOURCE
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#if defined(__x86_64__)
#include <xmmintrin.h>
#endif
#if defined(__aarch64__)
#include <arm_neon.h>
#endif

static double now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static double g_scale = 1.0;
static volatile uint64_t g_seed = 0x9e3779b97f4a7c15ull;
static volatile uint64_t g_sink;
static volatile double g_vx = 0.7;

typedef uint64_t (*loop_fn)(uint64_t n);
typedef struct {
    const char *name;
    loop_fn f;
    int ops; /* ops per iteration */
} Loop;

#define MAXN (1ull << 34)

static uint64_t bits(double d) {
    uint64_t r;
    memcpy(&r, &d, 8);
    return r;
}

/* the iteration count adapts so that one run takes about 0.25 s (times scale) on any machine; best of 3 */
static void bench(const Loop *L) {
    loop_fn volatile f = L->f;
    uint64_t n = 1000;
    double t = 0;
    for (;;) {
        double t0 = now();
        g_sink ^= f(n);
        t = now() - t0;
        if (t >= 0.02 || n >= MAXN)
            break;
        n *= 4;
    }
    if (t < 0.002) {
        printf("%s: invalid (n=%llu took %.6f s: the loop was optimised away)\n", L->name, (unsigned long long)n, t);
        return;
    }
    double want = (double)n * (0.25 * g_scale / t);
    n = want > (double)MAXN ? MAXN : want < 1000 ? 1000 : (uint64_t)want;
    double best = 1e30;
    uint64_t sum = 0;
    for (int r = 0; r < 3; r++) {
        double t0 = now();
        sum = f(n);
        t = now() - t0;
        g_sink ^= sum;
        if (t < best)
            best = t;
    }
    printf("%s: %.3f (checksum %016llx, n=%llu, ops/iteration=%d, best %.3f s)\n", L->name,
           best * 1e9 / ((double)n * L->ops), (unsigned long long)sum, (unsigned long long)n, L->ops, best);
}

/* ------------------------------------------------------------------ loops in the style of translated code */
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
    return bits(x);
}

static uint64_t loop_longdouble(uint64_t n) {
    long double x = (long double)(g_seed & 0xff) * 1e-3L + 0.5L, a = 0.999999L, b = 1e-7L;
    for (uint64_t i = 0; i < n; i++)
        x = x * a + b;
    return bits((double)x);
}

static uint64_t loop_sqrt(uint64_t n) {
    double x = 2.0 + (double)(g_seed & 0xf), s = 0;
    for (uint64_t i = 0; i < n; i++) {
        s += sqrt(x);
        x += 1.0;
    }
    return bits(s);
}

/* eight 32-bit "registers", memory at 32-bit offsets from a base */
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

#define FN(k)                                                                                                     \
    __attribute__((noinline)) static uint32_t f##k(uint32_t x) {                                                  \
        return x * (2u * k + 1u) + k;                                                                             \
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

/* sin and log2 in double through the C library: the same work as x87trans */
static uint64_t loop_trans_double(uint64_t n) {
    double x = 0.5, y = 1.0, acc = 0;
    for (uint64_t i = 0; i < n; i++) {
        acc += sin(x) + y * log2(x);
        x += 1e-6;
    }
    return bits(acc);
}

/* one sin() per iteration on a value read from memory: the same work as x87_sin */
static uint64_t loop_c_sin(uint64_t n) {
    double s = 0;
    for (uint64_t i = 0; i < n; i++)
        s += sin(g_vx);
    return bits(s);
}

#if defined(__x86_64__)
static uint64_t loop_sse(uint64_t n) {
    __m128 x = _mm_set_ps(1.0f, 2.0f, 3.0f, (float)(g_seed & 3)), a = _mm_set1_ps(0.99999f), b = _mm_set1_ps(1e-6f);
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
    return bits((double)acc);
}
#endif

#if defined(__aarch64__)
/* the sse loop's work on NEON */
static uint64_t loop_neon(uint64_t n) {
    float init[4] = {(float)(g_seed & 3), 3.0f, 2.0f, 1.0f};
    float32x4_t x = vld1q_f32(init), a = vdupq_n_f32(0.99999f), b = vdupq_n_f32(1e-6f);
    for (uint64_t i = 0; i < n; i++)
        x = vaddq_f32(vmulq_f32(x, a), b);
    float o[4];
    vst1q_f32(o, x);
    uint32_t r;
    memcpy(&r, &o[0], 4);
    return r ^ ((uint64_t)o[3] << 32);
}
#endif

/* ------------------------------------------------------------------ single instructions, 8 per iteration */
#define REP8(s) ".rept 8\n\t" s "\n\t.endr\n\t"

#if defined(__x86_64__)
#define X87_LOOP "1:\n\t"
#define X87_END "dec %[n]\n\tjnz 1b\n\t"
/* x87 control words: 0x037F is the default (64-bit precision), 0x027F double, 0x007F single precision */
static uint16_t g_cw = 0x037F;

/* fld + fstp of a float (32-bit memory), and of a double (64-bit memory): one op = one load and one store */
#define X87_LDST(NAME, T, LD, ST)                                                                                 \
    static uint64_t NAME(uint64_t n) {                                                                            \
        T x = (T)1.25, y = 0;                                                                                     \
        uint16_t old;                                                                                             \
        __asm__ __volatile__("fnstcw %[old]\n\tfldcw %[cw]\n\t" X87_LOOP REP8(LD " %[x]\n\t" ST " %[y]") X87_END  \
                             "fldcw %[old]\n\t"                                                                   \
                             : [y] "=m"(y), [n] "+r"(n), [old] "=m"(old)                                          \
                             : [x] "m"(x), [cw] "m"(g_cw)                                                         \
                             : "cc", "memory");                                                                   \
        return (uint64_t)(y * 1000);                                                                              \
    }
X87_LDST(x87_ld_st_f32, float, "flds", "fstps")
X87_LDST(x87_ld_st_f64, double, "fldl", "fstpl")

static uint64_t x87_ild_ist_i32(uint64_t n) {
    int32_t x = 12345, y = 0;
    __asm__ __volatile__(X87_LOOP REP8("fildl %[x]\n\tfistpl %[y]") X87_END
                         : [y] "=m"(y), [n] "+r"(n)
                         : [x] "m"(x)
                         : "cc", "memory");
    return (uint64_t)y;
}

/* a dependent chain on the register stack: st0 = st0 op st1 */
#define X87_CHAIN(NAME, A, B, INSN)                                                                               \
    static uint64_t NAME(uint64_t n) {                                                                            \
        double a = A, b = B, out = 0;                                                                             \
        uint16_t old;                                                                                             \
        __asm__ __volatile__("fnstcw %[old]\n\tfldcw %[cw]\n\tfldl %[b]\n\tfldl %[a]\n\t" X87_LOOP REP8(INSN)     \
                                 X87_END "fstpl %[out]\n\tfstp %%st(0)\n\tfldcw %[old]\n\t"                       \
                             : [out] "=m"(out), [n] "+r"(n), [old] "=m"(old)                                      \
                             : [a] "m"(a), [b] "m"(b), [cw] "m"(g_cw)                                             \
                             : "cc", "memory");                                                                   \
        return bits(out);                                                                                         \
    }
X87_CHAIN(x87_add, 1.0, 1e-9, "fadd %%st(1), %%st")
X87_CHAIN(x87_mul, 1.0, 0.999999999, "fmul %%st(1), %%st")
X87_CHAIN(x87_div, 1.0, 1.000000001, "fdiv %%st(1), %%st")
X87_CHAIN(x87_xch, 1.0, 2.0, "fxch %%st(1)")
X87_CHAIN(x87_comi, 1.0, 2.0, "fcomi %%st(1), %%st")

/* load, one instruction, store: one op = the whole group */
#define X87_LOS(NAME, INSN)                                                                                       \
    static uint64_t NAME(uint64_t n) {                                                                            \
        double x = g_vx, y = 0;                                                                                   \
        __asm__ __volatile__(X87_LOOP REP8("fldl %[x]\n\t" INSN "\n\tfstpl %[y]") X87_END                         \
                             : [y] "=m"(y), [n] "+r"(n)                                                           \
                             : [x] "m"(x)                                                                         \
                             : "cc", "memory");                                                                   \
        return bits(y);                                                                                           \
    }
X87_LOS(x87_sqrt, "fsqrt")
X87_LOS(x87_sin, "fsin")

/* the precision-control variants set g_cw first */
#define X87_PC(NAME, BASE, CW)                                                                                    \
    static uint64_t NAME(uint64_t n) {                                                                            \
        g_cw = CW;                                                                                                \
        uint64_t r = BASE(n);                                                                                     \
        g_cw = 0x037F;                                                                                            \
        return r;                                                                                                 \
    }
X87_PC(x87_add_pc53, x87_add, 0x027F)
X87_PC(x87_add_pc24, x87_add, 0x007F)
X87_PC(x87_mul_pc53, x87_mul, 0x027F)
X87_PC(x87_mul_pc24, x87_mul, 0x007F)
X87_PC(x87_div_pc53, x87_div, 0x027F)
X87_PC(x87_div_pc24, x87_div, 0x007F)
X87_PC(x87_ld_st_f32_pc24, x87_ld_st_f32, 0x007F)
X87_PC(x87_ld_st_f64_pc53, x87_ld_st_f64, 0x027F)

/* the same work in SSE2 double */
static uint64_t sse_ld_st_f32(uint64_t n) { /* float in, widened to double, narrowed back, float out */
    float x = 1.25f, y = 0;
    __asm__ __volatile__(X87_LOOP REP8("cvtss2sd %[x], %%xmm0\n\tcvtsd2ss %%xmm0, %%xmm0\n\tmovss %%xmm0, %[y]") X87_END
                         : [y] "=m"(y), [n] "+r"(n)
                         : [x] "m"(x)
                         : "cc", "memory", "xmm0");
    return (uint64_t)(y * 1000);
}
static uint64_t sse_ld_st_f64(uint64_t n) {
    double x = 1.25, y = 0;
    __asm__ __volatile__(X87_LOOP REP8("movsd %[x], %%xmm0\n\tmovsd %%xmm0, %[y]") X87_END
                         : [y] "=m"(y), [n] "+r"(n)
                         : [x] "m"(x)
                         : "cc", "memory", "xmm0");
    return bits(y);
}
static uint64_t sse_ild_ist_i32(uint64_t n) {
    int32_t x = 12345, y = 0;
    __asm__ __volatile__(X87_LOOP REP8("cvtsi2sdl %[x], %%xmm0\n\tcvtsd2si %%xmm0, %%eax\n\tmovl %%eax, %[y]") X87_END
                         : [y] "=m"(y), [n] "+r"(n)
                         : [x] "m"(x)
                         : "cc", "memory", "eax", "xmm0");
    return (uint64_t)y;
}
#define SSE_CHAIN(NAME, A, B, INSN)                                                                               \
    static uint64_t NAME(uint64_t n) {                                                                            \
        double a = A, b = B, out = 0;                                                                             \
        __asm__ __volatile__("movsd %[a], %%xmm0\n\tmovsd %[b], %%xmm1\n\t" X87_LOOP REP8(INSN) X87_END           \
                             "movsd %%xmm0, %[out]\n\t"                                                           \
                             : [out] "=m"(out), [n] "+r"(n)                                                       \
                             : [a] "m"(a), [b] "m"(b)                                                             \
                             : "cc", "memory", "xmm0", "xmm1", "xmm2");                                           \
        return bits(out);                                                                                         \
    }
SSE_CHAIN(sse_add, 1.0, 1e-9, "addsd %%xmm1, %%xmm0")
SSE_CHAIN(sse_mul, 1.0, 0.999999999, "mulsd %%xmm1, %%xmm0")
SSE_CHAIN(sse_div, 1.0, 1.000000001, "divsd %%xmm1, %%xmm0")
SSE_CHAIN(sse_xch, 1.0, 2.0, "movapd %%xmm0, %%xmm2\n\tmovapd %%xmm1, %%xmm0\n\tmovapd %%xmm2, %%xmm1")
SSE_CHAIN(sse_comi, 1.0, 2.0, "ucomisd %%xmm1, %%xmm0")
static uint64_t sse_sqrt(uint64_t n) {
    double x = g_vx, y = 0;
    __asm__ __volatile__(X87_LOOP REP8("movsd %[x], %%xmm0\n\tsqrtsd %%xmm0, %%xmm0\n\tmovsd %%xmm0, %[y]") X87_END
                         : [y] "=m"(y), [n] "+r"(n)
                         : [x] "m"(x)
                         : "cc", "memory", "xmm0");
    return bits(y);
}
#endif

#if defined(__aarch64__)
/* the same work in arm64 double */
#define A64_LOOP "1:\n\t"
#define A64_END "subs %[n], %[n], #1\n\tb.ne 1b\n\t"
static uint64_t a64_ld_st_f32(uint64_t n) {
    float x = 1.25f, y = 0;
    __asm__ __volatile__(A64_LOOP REP8("ldr s0, %[x]\n\tfcvt d0, s0\n\tfcvt s0, d0\n\tstr s0, %[y]") A64_END
                         : [y] "=m"(y), [n] "+r"(n)
                         : [x] "m"(x)
                         : "cc", "memory", "v0");
    return (uint64_t)(y * 1000);
}
static uint64_t a64_ld_st_f64(uint64_t n) {
    double x = 1.25, y = 0;
    __asm__ __volatile__(A64_LOOP REP8("ldr d0, %[x]\n\tstr d0, %[y]") A64_END
                         : [y] "=m"(y), [n] "+r"(n)
                         : [x] "m"(x)
                         : "cc", "memory", "v0");
    return bits(y);
}
static uint64_t a64_ild_ist_i32(uint64_t n) {
    int32_t x = 12345, y = 0;
    __asm__ __volatile__(A64_LOOP REP8("ldr w9, %[x]\n\tscvtf d0, w9\n\tfcvtns w9, d0\n\tstr w9, %[y]") A64_END
                         : [y] "=m"(y), [n] "+r"(n)
                         : [x] "m"(x)
                         : "cc", "memory", "x9", "v0");
    return (uint64_t)y;
}
#define A64_CHAIN(NAME, A, B, INSN)                                                                               \
    static uint64_t NAME(uint64_t n) {                                                                            \
        double a = A, b = B, out = 0;                                                                             \
        __asm__ __volatile__("ldr d0, %[a]\n\tldr d1, %[b]\n\t" A64_LOOP REP8(INSN) A64_END "str d0, %[out]\n\t"  \
                             : [out] "=m"(out), [n] "+r"(n)                                                       \
                             : [a] "m"(a), [b] "m"(b)                                                             \
                             : "cc", "memory", "v0", "v1", "v2");                                                 \
        return bits(out);                                                                                         \
    }
A64_CHAIN(a64_add, 1.0, 1e-9, "fadd d0, d0, d1")
A64_CHAIN(a64_mul, 1.0, 0.999999999, "fmul d0, d0, d1")
A64_CHAIN(a64_div, 1.0, 1.000000001, "fdiv d0, d0, d1")
A64_CHAIN(a64_xch, 1.0, 2.0, "fmov d2, d0\n\tfmov d0, d1\n\tfmov d1, d2")
A64_CHAIN(a64_comi, 1.0, 2.0, "fcmp d0, d1")
static uint64_t a64_sqrt(uint64_t n) {
    double x = g_vx, y = 0;
    __asm__ __volatile__(A64_LOOP REP8("ldr d0, %[x]\n\tfsqrt d0, d0\n\tstr d0, %[y]") A64_END
                         : [y] "=m"(y), [n] "+r"(n)
                         : [x] "m"(x)
                         : "cc", "memory", "v0");
    return bits(y);
}
#endif

static const Loop k_loops[] = {
    {"int", loop_int, 1},
    {"double", loop_double, 1},
    {"longdouble", loop_longdouble, 1},
    {"sqrt", loop_sqrt, 1},
    {"mem32", loop_mem32, 1},
    {"call", loop_call, 1},
    {"atomic", loop_atomic, 1},
    {"trans_double", loop_trans_double, 1},
    {"c_sin", loop_c_sin, 1},
#if defined(__x86_64__)
    {"sse", loop_sse, 1},
    {"x87trans", loop_x87trans, 1},
    {"x87_ld_st_f32", x87_ld_st_f32, 8},
    {"x87_ld_st_f64", x87_ld_st_f64, 8},
    {"x87_ild_ist_i32", x87_ild_ist_i32, 8},
    {"x87_add", x87_add, 8},
    {"x87_mul", x87_mul, 8},
    {"x87_div", x87_div, 8},
    {"x87_xch", x87_xch, 8},
    {"x87_comi", x87_comi, 8},
    {"x87_sqrt", x87_sqrt, 8},
    {"x87_sin", x87_sin, 8},
    {"x87_add_pc53", x87_add_pc53, 8},
    {"x87_add_pc24", x87_add_pc24, 8},
    {"x87_mul_pc53", x87_mul_pc53, 8},
    {"x87_mul_pc24", x87_mul_pc24, 8},
    {"x87_div_pc53", x87_div_pc53, 8},
    {"x87_div_pc24", x87_div_pc24, 8},
    {"x87_ld_st_f32_pc24", x87_ld_st_f32_pc24, 8},
    {"x87_ld_st_f64_pc53", x87_ld_st_f64_pc53, 8},
    {"sse_ld_st_f32", sse_ld_st_f32, 8},
    {"sse_ld_st_f64", sse_ld_st_f64, 8},
    {"sse_ild_ist_i32", sse_ild_ist_i32, 8},
    {"sse_add", sse_add, 8},
    {"sse_mul", sse_mul, 8},
    {"sse_div", sse_div, 8},
    {"sse_xch", sse_xch, 8},
    {"sse_comi", sse_comi, 8},
    {"sse_sqrt", sse_sqrt, 8},
#endif
#if defined(__aarch64__)
    {"neon", loop_neon, 1},
    {"a64_ld_st_f32", a64_ld_st_f32, 8},
    {"a64_ld_st_f64", a64_ld_st_f64, 8},
    {"a64_ild_ist_i32", a64_ild_ist_i32, 8},
    {"a64_add", a64_add, 8},
    {"a64_mul", a64_mul, 8},
    {"a64_div", a64_div, 8},
    {"a64_xch", a64_xch, 8},
    {"a64_comi", a64_comi, 8},
    {"a64_sqrt", a64_sqrt, 8},
#endif
};
#define NLOOPS (int)(sizeof k_loops / sizeof k_loops[0])

/* one loop in a child process with its own time limit */
static void run_one(const Loop *L) {
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        alarm(30);
        bench(L);
        fflush(stdout);
        _exit(0);
    }
    if (pid < 0) {
        bench(L);
        return;
    }
    int st = 0;
    while (waitpid(pid, &st, 0) < 0)
        ;
    if (WIFSIGNALED(st))
        printf("%s: %s (signal %d)\n", L->name, WTERMSIG(st) == SIGALRM ? "timeout" : "crashed", WTERMSIG(st));
    else if (WIFEXITED(st) && WEXITSTATUS(st) != 0)
        printf("%s: failed (exit %d)\n", L->name, WEXITSTATUS(st));
}

int main(int argc, char **argv) {
    int first_name = 1;
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 1 && !strcmp(argv[1], "list")) {
        for (int i = 0; i < NLOOPS; i++)
            printf("%s\n", k_loops[i].name);
        return 0;
    }
    if (argc > 1 && atof(argv[1]) > 0) {
        g_scale = atof(argv[1]);
        first_name = 2;
    }
    g_heap = (uint8_t *)calloc(1, HEAP);
    if (!g_heap) {
        printf("RESULT bench failed: no memory\n");
        return 1;
    }
    for (int i = 0; i < 256; i++)
        g_tab[i] = g_tab_init[(i * 7) & 15];
    printf("sizeof(long double): %d\n", (int)sizeof(long double));
    int ran = 0;
    for (int i = 0; i < NLOOPS; i++) {
        int want = first_name >= argc;
        for (int j = first_name; j < argc && !want; j++)
            want = !strcmp(argv[j], k_loops[i].name);
        if (want) {
            run_one(&k_loops[i]);
            ran++;
        }
    }
    printf("RESULT bench done loops=%d\n", ran);
    free(g_heap);
    return 0;
}
