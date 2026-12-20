/* fp.c: long double arithmetic and (on x86-64) the x87 unit, as bit patterns.
   Each line "group.name: hex". long double values are printed as their significant bytes, least
   significant first (10 bytes for the x87 80-bit format, sizeof(long double) otherwise), so that
   padding bytes cannot differ. Groups: info. basic. x87.basic. x87.trans. x87.pc. x87.rc. x87.sw. */
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#if LDBL_MANT_DIG == 64
#define LD_BYTES 10
#else
#define LD_BYTES ((int)sizeof(long double))
#endif

static void hexbytes(const char *name, const void *p, int n) {
    const unsigned char *b = (const unsigned char *)p;
    printf("%s: ", name);
    for (int i = 0; i < n; i++)
        printf("%02x", b[i]);
    printf("\n");
}

static void pld(const char *name, long double v) {
    unsigned char b[sizeof(long double)];
    memset(b, 0, sizeof b);
    memcpy(b, &v, LD_BYTES);
    hexbytes(name, b, LD_BYTES);
}

static void pd(const char *name, double v) {
    hexbytes(name, &v, 8);
}

static void pi64(const char *name, int64_t v) {
    hexbytes(name, &v, 8);
}

/* inputs through volatile so that nothing is folded at compile time */
static volatile long double v0 = 0.0L, v1 = 1.0L, v2 = 2.0L, v3 = 3.0L, v7 = 7.0L, v10 = 10.0L;
static volatile long double vtenth = 0.1L, vbig = 1e300L, vsmall = 1e-300L, vneg = -2.5L;
static volatile double d1 = 1.0, d3 = 3.0, dden = 4.9406564584124654e-324, dmax = 1.7976931348623157e308;
static volatile int64_t i_max = INT64_MAX, i_min = INT64_MIN, i_odd = 9007199254740993LL; /* 2^53+1 */

static void portable(void) {
    long double one = v1, two = v2, three = v3, seven = v7, ten = v10;
    long double eps60 = ldexpl(one, -60), eps53 = ldexpl(one, -53), eps64 = ldexpl(one, -64);
    printf("info.sizeof_long_double: %d\n", (int)sizeof(long double));
    printf("info.ldbl_mant_dig: %d\n", (int)LDBL_MANT_DIG);
    printf("info.flt_eval_method: %d\n", (int)FLT_EVAL_METHOD);
    pld("basic.div_1_3", one / three);
    pld("basic.div_2_3", two / three);
    pld("basic.div_10_3", ten / three);
    pld("basic.div_1_7", one / seven);
    pld("basic.div_1_10", one / ten);
    pld("basic.add_1_eps60", one + eps60);
    pld("basic.add_1_eps53", one + eps53);
    pld("basic.add_1_eps53_eps64", one + eps53 + eps64);
    pld("basic.sub_1_eps64", one - eps64);
    pld("basic.sub_tenth_tenth", vtenth - (long double)(double)vtenth);
    pld("basic.mul_1_1", (one + vtenth) * (one + vtenth));
    pld("basic.mul_tenth_3", vtenth * three);
    pld("basic.mul_big_big", vbig * vbig);
    pld("basic.mul_small_small", vsmall * vsmall);
    pld("basic.mul_dmax_2", (long double)dmax * two);
    pld("basic.div_1_0", one / v0);
    pld("basic.div_0_0", v0 / v0);
    pld("basic.neg_zero", -v0);
    pld("basic.sqrt_2", sqrtl(two));
    pld("basic.sqrt_3", sqrtl(three));
    pld("basic.sqrt_tenth", sqrtl(vtenth));
    pld("basic.sqrt_small", sqrtl(vsmall));
    pld("basic.sqrt_neg", sqrtl(vneg));
    pld("basic.ldbl_min_div3", LDBL_MIN / three);
    pld("basic.ldbl_max_mul2", LDBL_MAX * two);
    pld("basic.ldbl_epsilon", LDBL_EPSILON * one);
    pld("basic.dbl_denormal_ld", (long double)dden);
    pld("basic.dbl_denormal_div2", (long double)dden / two);
    pd("basic.to_double_1_3", (double)(one / three));
    pd("basic.to_double_2_3", (double)(two / three));
    pd("basic.to_double_1_eps53_eps64", (double)(one + eps53 + eps64));
    pd("basic.to_double_big_big", (double)(vbig * vbig));
    pd("basic.to_double_small_small", (double)(vsmall * vsmall));
    pld("basic.from_double_1_3", (long double)(d1 / d3));
    pi64("basic.to_i64_neg2_5", (int64_t)vneg);
    pi64("basic.to_i64_1e18_plus", (int64_t)(1e18L * one + 0.75L));
    pi64("basic.to_i64_2p62", (int64_t)ldexpl(one, 62));
    pld("basic.from_i64_max", (long double)i_max);
    pld("basic.from_i64_min", (long double)i_min);
    pld("basic.from_i64_2p53p1", (long double)i_odd);
    pd("basic.i64_2p53p1_via_ld_to_double", (double)(long double)i_odd);
    pld("basic.fma_like", one / three * three - one);
    pld("basic.sum_tenths", vtenth + vtenth + vtenth + vtenth + vtenth + vtenth + vtenth + vtenth + vtenth + vtenth);
    pld("basic.ldexp_m16400", ldexpl(one, -16400));
    pld("basic.float_1_3", (long double)(float)(one / three));
    pld("basic.mixed_double_ld", (long double)d1 / three + (long double)(d1 / d3));
}

#if defined(__x86_64__)
typedef long double ld; /* the 80-bit x87 format in a 16-byte slot */

#define X87_1(name, insn, x)                                                                 \
    do {                                                                                     \
        ld in_ = (x), out_ = 0;                                                              \
        __asm__ __volatile__("fldt %1\n\t" insn "\n\tfstpt %0" : "=m"(out_) : "m"(in_));      \
        pld(name, out_);                                                                     \
    } while (0)

/* st1 = a, st0 = b; insn pops one; result in st0 */
#define X87_2(name, insn, a, b)                                                              \
    do {                                                                                     \
        ld a_ = (a), b_ = (b), out_ = 0;                                                     \
        __asm__ __volatile__("fldt %1\n\tfldt %2\n\t" insn "\n\tfstpt %0"                    \
                             : "=m"(out_)                                                    \
                             : "m"(a_), "m"(b_));                                            \
        pld(name, out_);                                                                     \
    } while (0)

/* st1 = a, st0 = b; insn keeps both; result st0, then st1 dropped; status word recorded */
#define X87_2K(name, insn, a, b)                                                             \
    do {                                                                                     \
        ld a_ = (a), b_ = (b), out_ = 0;                                                     \
        unsigned short sw_ = 0;                                                              \
        char n_[80];                                                                         \
        __asm__ __volatile__("fldt %2\n\tfldt %3\n\t" insn "\n\tfnstsw %1\n\tfstpt %0\n\t"   \
                             "fstp %%st(0)"                                                  \
                             : "=m"(out_), "=m"(sw_)                                         \
                             : "m"(a_), "m"(b_));                                            \
        pld(name, out_);                                                                     \
        snprintf(n_, sizeof n_, "%s.c0c1c2c3", name);                                        \
        sw_ &= 0x4700;                                                                       \
        hexbytes(n_, &sw_, 2);                                                               \
    } while (0)

static void x87_ptan(const char *name, ld x) {
    ld out = 0, one = 0;
    __asm__ __volatile__("fldt %2\n\tfptan\n\tfstpt %1\n\tfstpt %0" : "=m"(out), "=m"(one) : "m"(x));
    pld(name, out);
    if (one != 1.0L)
        pld("x87.trans.fptan_pushed_not_one", one);
}

static void x87_xtract(const char *name, ld x) {
    ld sig = 0, ex = 0;
    char n[80];
    __asm__ __volatile__("fldt %2\n\tfxtract\n\tfstpt %0\n\tfstpt %1" : "=m"(sig), "=m"(ex) : "m"(x));
    snprintf(n, sizeof n, "%s.sig", name);
    pld(n, sig);
    snprintf(n, sizeof n, "%s.exp", name);
    pld(n, ex);
}

static unsigned short x87_cw(void) {
    unsigned short cw = 0;
    __asm__ __volatile__("fnstcw %0" : "=m"(cw));
    return cw;
}

static void x87_pc(void) {
    static const struct { const char *n; unsigned short pc; } pcs[3] = {{"24", 0}, {"53", 2}, {"64", 3}};
    double two = 2.0, three = 3.0;
    for (int i = 0; i < 3; i++) {
        unsigned short save = 0, cw = (unsigned short)((x87_cw() & ~0x0300) | (pcs[i].pc << 8));
        ld r13 = 0, r23 = 0, rs2 = 0, rsum = 0;
        char n[64];
        __asm__ __volatile__("fnstcw %0\n\tfldcw %5\n\t"
                             "fld1\n\tfdivl %6\n\tfstpt %1\n\t"   /* 1/3 */
                             "fldl %7\n\tfdivl %6\n\tfstpt %2\n\t" /* 2/3 */
                             "fldl %7\n\tfsqrt\n\tfstpt %3\n\t"    /* sqrt(2) */
                             "fld1\n\tfdivl %6\n\tfld1\n\tfdivl %6\n\tfaddp\n\tfstpt %4\n\t" /* 1/3+1/3 */
                             "fldcw %0"
                             : "+m"(save), "=m"(r13), "=m"(r23), "=m"(rs2), "=m"(rsum)
                             : "m"(cw), "m"(three), "m"(two));
        snprintf(n, sizeof n, "x87.pc.%s.div_1_3", pcs[i].n);
        pld(n, r13);
        snprintf(n, sizeof n, "x87.pc.%s.div_2_3", pcs[i].n);
        pld(n, r23);
        snprintf(n, sizeof n, "x87.pc.%s.sqrt_2", pcs[i].n);
        pld(n, rs2);
        snprintf(n, sizeof n, "x87.pc.%s.sum_thirds", pcs[i].n);
        pld(n, rsum);
    }
    {
        unsigned short after = x87_cw();
        hexbytes("x87.pc.cw_restored", &after, 2);
    }
}

static void x87_rc(void) {
    static const char *modes[4] = {"nearest", "down", "up", "trunc"};
    static const struct { const char *n; double v; } vals[6] = {
        {"0_5", 0.5}, {"1_5", 1.5}, {"2_5", 2.5}, {"m0_5", -0.5}, {"m1_5", -1.5}, {"1e9_5", 1e9 + 0.5}};
    for (int m = 0; m < 4; m++)
        for (int i = 0; i < 6; i++) {
            unsigned short save = 0, cw = (unsigned short)((x87_cw() & ~0x0C00) | (m << 10));
            int32_t r32 = 0;
            int64_t r64 = 0;
            ld rr = 0;
            double v = vals[i].v;
            char n[64];
            __asm__ __volatile__("fnstcw %0\n\tfldcw %4\n\t"
                                 "fldl %5\n\tfistpl %1\n\t"
                                 "fldl %5\n\tfistpll %2\n\t"
                                 "fldl %5\n\tfrndint\n\tfstpt %3\n\t"
                                 "fldcw %0"
                                 : "+m"(save), "=m"(r32), "=m"(r64), "=m"(rr)
                                 : "m"(cw), "m"(v));
            snprintf(n, sizeof n, "x87.rc.%s.fistpl.%s", modes[m], vals[i].n);
            hexbytes(n, &r32, 4);
            snprintf(n, sizeof n, "x87.rc.%s.fistpll.%s", modes[m], vals[i].n);
            hexbytes(n, &r64, 8);
            snprintf(n, sizeof n, "x87.rc.%s.frndint.%s", modes[m], vals[i].n);
            pld(n, rr);
        }
    /* and the precision of a sum under rounding: 1/3 + 1/3 at 64-bit precision, each mode */
    for (int m = 0; m < 4; m++) {
        unsigned short save = 0, cw = (unsigned short)((x87_cw() & ~0x0C00) | (m << 10));
        double three = 3.0;
        ld r = 0;
        char n[64];
        __asm__ __volatile__("fnstcw %0\n\tfldcw %2\n\tfld1\n\tfdivl %3\n\tfstpt %1\n\tfldcw %0"
                             : "+m"(save), "=m"(r)
                             : "m"(cw), "m"(three));
        snprintf(n, sizeof n, "x87.rc.%s.div_1_3", modes[m]);
        pld(n, r);
    }
}

#define X87_SW(name, body, ...)                                                              \
    do {                                                                                     \
        unsigned short sw_ = 0;                                                              \
        ld out_ = 0;                                                                         \
        char n_[80];                                                                         \
        __asm__ __volatile__("fnclex\n\t" body "\n\tfnstsw %1\n\tfstpt %0\n\tfnclex"         \
                             : "=m"(out_), "=m"(sw_)                                         \
                             : __VA_ARGS__);                                                 \
        snprintf(n_, sizeof n_, "x87.sw.%s.flags", name);                                    \
        sw_ &= 0x007F;                                                                       \
        hexbytes(n_, &sw_, 2);                                                               \
        snprintf(n_, sizeof n_, "x87.sw.%s.value", name);                                    \
        pld(n_, out_);                                                                       \
    } while (0)

static void x87_sw(void) {
    double zero = 0.0, three = 3.0, one = 1.0, den = dden;
    ld big = LDBL_MAX;
    X87_SW("div_1_0", "fld1\n\tfdivl %2", "m"(zero));
    X87_SW("div_0_0", "fldz\n\tfdivl %2", "m"(zero));
    X87_SW("inexact_1_3", "fld1\n\tfdivl %2", "m"(three));
    X87_SW("overflow", "fldt %2\n\tfmul %%st(0), %%st", "m"(big));
    X87_SW("denormal_operand", "fldl %2\n\tfmull %3", "m"(den), "m"(one));
    X87_SW("exact_1_1", "fld1\n\tfmull %2", "m"(one));
}

static void x87_bcd1(const char *name, int64_t v) {
    unsigned char bcd[10];
    memset(bcd, 0, sizeof bcd);
    __asm__ __volatile__("fildll %1\n\tfbstp %0" : "=m"(*(unsigned char(*)[10])bcd) : "m"(v));
    hexbytes(name, bcd, 10);
}

static void x87_bcd(void) {
    /* 19 digits: more than packed BCD holds (18), so the x87 stores its "indefinite" pattern */
    x87_bcd1("x87.basic.fbstp_1234567890123456789", 1234567890123456789LL);
    x87_bcd1("x87.basic.fbstp_123456789012345678", 123456789012345678LL);
    x87_bcd1("x87.basic.fbstp_m42", -42LL);
}

static void x87(void) {
    unsigned short cw = x87_cw();
    hexbytes("x87.basic.default_cw", &cw, 2);
    /* the key tests first, so that an instruction an emulator lacks (SIGILL) cannot hide them */
    x87_pc();
    x87_rc();
    x87_sw();
    static const struct { const char *n; double v; } sins[6] = {
        {"0_5", 0.5}, {"1", 1.0}, {"pi", 3.141592653589793}, {"m2", -2.0}, {"1e10", 1e10}, {"1e18", 1e18}};
    char n[80];
    for (int i = 0; i < 6; i++) {
        snprintf(n, sizeof n, "x87.trans.fsin.%s", sins[i].n);
        X87_1(n, "fsin", (ld)sins[i].v);
        snprintf(n, sizeof n, "x87.trans.fcos.%s", sins[i].n);
        X87_1(n, "fcos", (ld)sins[i].v);
    }
    x87_ptan("x87.trans.fptan.0_5", 0.5L);
    x87_ptan("x87.trans.fptan.1", 1.0L);
    x87_ptan("x87.trans.fptan.1_5", 1.5L);
    X87_2("x87.trans.fpatan.1_1", "fpatan", 1.0L, 1.0L);
    X87_2("x87.trans.fpatan.1_2", "fpatan", 1.0L, 2.0L);
    X87_2("x87.trans.fpatan.m1_m3", "fpatan", -1.0L, -3.0L);
    X87_2("x87.trans.fyl2x.1_10", "fyl2x", 1.0L, 10.0L);
    X87_2("x87.trans.fyl2x.1_0_5", "fyl2x", 1.0L, 0.5L);
    X87_2("x87.trans.fyl2x.ln2_3", "fyl2x", 0.6931471805599453L, 3.0L);
    X87_2("x87.trans.fyl2xp1.1_1em5", "fyl2xp1", 1.0L, 1e-5L);
    X87_2("x87.trans.fyl2xp1.1_m0_25", "fyl2xp1", 1.0L, -0.25L);
    X87_2("x87.trans.fyl2xp1.1_0_4", "fyl2xp1", 1.0L, 0.4L);
    X87_1("x87.trans.f2xm1.0_5", "f2xm1", 0.5L);
    X87_1("x87.trans.f2xm1.m0_5", "f2xm1", -0.5L);
    X87_1("x87.trans.f2xm1.1em10", "f2xm1", 1e-10L);
    X87_1("x87.basic.fsqrt.2", "fsqrt", 2.0L);
    X87_1("x87.basic.fsqrt.3", "fsqrt", 3.0L);
    X87_1("x87.basic.fsqrt.1em300", "fsqrt", 1e-300L);
    X87_2K("x87.basic.fprem.10_3", "fprem", 3.0L, 10.0L);
    X87_2K("x87.basic.fprem.m7_5_2", "fprem", 2.0L, -7.5L);
    X87_2K("x87.basic.fprem.1e10_0_7", "fprem", 0.7L, 1e10L);
    X87_2K("x87.basic.fprem1.10_3", "fprem1", 3.0L, 10.0L);
    X87_2K("x87.basic.fprem1.m7_5_2", "fprem1", 2.0L, -7.5L);
    X87_2K("x87.basic.fprem1.11_3", "fprem1", 3.0L, 11.0L);
    X87_2K("x87.basic.fscale.1_5_10", "fscale", 10.0L, 1.5L);
    X87_2K("x87.basic.fscale.1_m16440", "fscale", -16440.0L, 1.0L);
    X87_2K("x87.basic.fscale.3_m2_7", "fscale", -2.7L, 3.0L);
    x87_xtract("x87.basic.fxtract.10", 10.0L);
    x87_xtract("x87.basic.fxtract.0_1", 0.1L);
    x87_xtract("x87.basic.fxtract.1e300", 1e300L);
    X87_1("x87.basic.frndint.2_5", "frndint", 2.5L);
    X87_1("x87.basic.frndint.m3_5", "frndint", -3.5L);
    X87_1("x87.basic.frndint.1e18_5", "frndint", 1e18L + 0.5L);
    x87_bcd();
}
#endif

int main(void) {
    alarm(60);
    setvbuf(stdout, NULL, _IOLBF, 0);
    portable();
#if defined(__x86_64__)
    x87();
    printf("info.x87: yes\n");
#else
    printf("info.x87: no (not an x86-64 build)\n");
#endif
    printf("RESULT fp done\n");
    return 0;
}
