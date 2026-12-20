/* sse.c: x86 SSE through SSE4.2 on fixed inputs, as bit patterns (x86-64 only; build with -msse4.2).
   Groups: info.cpuid. (differs between CPUs by nature) sse. sse.approx. (low bits differ between
   CPUs) sse.mxcsr. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#if !defined(__x86_64__)
int main(void) {
    printf("RESULT sse skipped: not an x86-64 build\n");
    return 0;
}
#else
#include <cpuid.h>
#include <immintrin.h>

static void hexbytes(const char *name, const void *p, int n) {
    const unsigned char *b = (const unsigned char *)p;
    printf("%s: ", name);
    for (int i = 0; i < n; i++)
        printf("%02x", b[i]);
    printf("\n");
}
static void p128(const char *name, __m128i v) {
    unsigned char b[16];
    _mm_storeu_si128((__m128i *)b, v);
    hexbytes(name, b, 16);
}
static void p128f(const char *name, __m128 v) {
    p128(name, _mm_castps_si128(v));
}
static void p128d(const char *name, __m128d v) {
    p128(name, _mm_castpd_si128(v));
}

/* fixed inputs, read through volatile */
static volatile float vf[8] = {1.0f, -2.5f, 3.3333333f, 1e-3f, 0.5f, 1.5f, -0.5f, 2.5f};
static volatile float vg[8] = {7.0f, 0.1f, -4.25f, 1e10f, -1.5f, 2.5f, 3.5f, -2.5f};
static volatile double vd[4] = {2.0, 1.0 / 3.0, -7.25, 1e300};
static volatile uint32_t vu[8] = {0x01234567u, 0x89abcdefu, 0xdeadbeefu, 0x7fffffffu,
                                  0x80000000u, 0x00000003u, 0xfffffffeu, 0x55aa55aau};
static volatile uint8_t vb[16] = {0x0f, 0x0e, 0x0d, 0x0c, 0x80, 0x00, 0x01, 0x02,
                                  0x83, 0x07, 0x06, 0x05, 0x10, 0x1f, 0x09, 0x08};

static __m128 ldf(volatile float *p) {
    return _mm_set_ps(p[3], p[2], p[1], p[0]);
}
static __m128i ldu(volatile uint32_t *p) {
    return _mm_set_epi32((int)p[3], (int)p[2], (int)p[1], (int)p[0]);
}

static void cpuid_info(void) {
    unsigned a = 0, b = 0, c = 0, d = 0, maxl = 0;
    char vendor[13], brand[49];
    memset(brand, 0, sizeof brand);
    __get_cpuid_count(0, 0, &maxl, &b, &c, &d);
    memcpy(vendor + 0, &b, 4);
    memcpy(vendor + 4, &d, 4);
    memcpy(vendor + 8, &c, 4);
    vendor[12] = 0;
    printf("info.cpuid.vendor: %s\n", vendor);
    printf("info.cpuid.max_leaf: %u\n", maxl);
    unsigned ext = 0;
    __get_cpuid_count(0x80000000u, 0, &ext, &b, &c, &d);
    if (ext >= 0x80000004u) {
        for (unsigned l = 0; l < 3; l++) {
            __get_cpuid_count(0x80000002u + l, 0, &a, &b, &c, &d);
            memcpy(brand + l * 16 + 0, &a, 4);
            memcpy(brand + l * 16 + 4, &b, 4);
            memcpy(brand + l * 16 + 8, &c, 4);
            memcpy(brand + l * 16 + 12, &d, 4);
        }
    }
    printf("info.cpuid.brand: %s\n", brand);
    unsigned l1c = 0, l1d = 0, l7b = 0, l7c = 0;
    if (__get_cpuid_count(1, 0, &a, &b, &l1c, &l1d))
        printf("info.cpuid.leaf1: eax=%08x ecx=%08x edx=%08x\n", a, l1c, l1d);
    if (maxl >= 7 && __get_cpuid_count(7, 0, &a, &l7b, &l7c, &d))
        printf("info.cpuid.leaf7: ebx=%08x ecx=%08x edx=%08x\n", l7b, l7c, d);
    printf("info.cpuid.sse2: %u\n", (l1d >> 26) & 1);
    printf("info.cpuid.sse3: %u\n", l1c & 1);
    printf("info.cpuid.ssse3: %u\n", (l1c >> 9) & 1);
    printf("info.cpuid.sse41: %u\n", (l1c >> 19) & 1);
    printf("info.cpuid.sse42: %u\n", (l1c >> 20) & 1);
    printf("info.cpuid.popcnt: %u\n", (l1c >> 23) & 1);
    printf("info.cpuid.f16c: %u\n", (l1c >> 29) & 1);
    printf("info.cpuid.fma: %u\n", (l1c >> 12) & 1);
    printf("info.cpuid.osxsave: %u\n", (l1c >> 27) & 1);
    printf("info.cpuid.avx: %u\n", (l1c >> 28) & 1);
    printf("info.cpuid.avx2: %u\n", (l7b >> 5) & 1);
    printf("info.cpuid.bmi1: %u\n", (l7b >> 3) & 1);
    printf("info.cpuid.bmi2: %u\n", (l7b >> 8) & 1);
    printf("info.cpuid.avx512f: %u\n", (l7b >> 16) & 1);
}

/* MXCSR-dependent operations in one asm statement each, so the compiler cannot move them */
static unsigned get_csr(void) {
    unsigned v = 0;
    __asm__ __volatile__("stmxcsr %0" : "=m"(v));
    return v;
}
static int cvtss2si_csr(float f, unsigned csr) {
    int r;
    unsigned save = 0;
    __asm__ __volatile__("stmxcsr %1\n\tldmxcsr %2\n\tcvtss2si %3, %0\n\tldmxcsr %1"
                         : "=r"(r), "+m"(save)
                         : "m"(csr), "m"(f));
    return r;
}
static __m128i cvtps2dq_csr(const float *in4, unsigned csr) {
    _Alignas(16) float a[4];
    _Alignas(16) int32_t o[4];
    unsigned save = 0;
    memcpy(a, in4, sizeof a);
    __asm__ __volatile__("stmxcsr %1\n\tldmxcsr %2\n\tmovaps %3, %%xmm0\n\tcvtps2dq %%xmm0, %%xmm0\n\t"
                         "movaps %%xmm0, %0\n\tldmxcsr %1"
                         : "=m"(o), "+m"(save)
                         : "m"(csr), "m"(a)
                         : "xmm0");
    return _mm_loadu_si128((const __m128i *)o);
}
static float mulss_csr(float x, float y, unsigned csr, unsigned *flags) {
    float out = 0;
    unsigned save = 0, after = 0;
    __asm__ __volatile__("stmxcsr %1\n\tldmxcsr %3\n\tmovss %4, %%xmm0\n\tmulss %5, %%xmm0\n\t"
                         "movss %%xmm0, %0\n\tstmxcsr %2\n\tldmxcsr %1"
                         : "=m"(out), "+m"(save), "=m"(after)
                         : "m"(csr), "m"(x), "m"(y)
                         : "xmm0");
    *flags = after & 0x3f;
    return out;
}

int main(void) {
    alarm(60);
    setvbuf(stdout, NULL, _IOLBF, 0);
    unsigned def = get_csr(); /* before any arithmetic: no sticky flags yet */
    cpuid_info();
    __m128 a = ldf(vf), b = ldf(vg), a2 = ldf(vf + 4), b2 = ldf(vg + 4);
    __m128i ia = ldu(vu), ib = ldu(vu + 4);
    __m128d da = _mm_set_pd(vd[1], vd[0]), db = _mm_set_pd(vd[3], vd[2]);
    /* SSE / SSE2 */
    p128f("sse.sse.addps", _mm_add_ps(a, b));
    p128f("sse.sse.mulps", _mm_mul_ps(a, b));
    p128f("sse.sse.divps", _mm_div_ps(a, b));
    p128f("sse.sse.sqrtps", _mm_sqrt_ps(_mm_max_ps(a, b)));
    p128f("sse.sse.minps_nan", _mm_min_ps(_mm_div_ps(_mm_setzero_ps(), _mm_sub_ps(a, a)), b));
    p128d("sse.sse2.addpd", _mm_add_pd(da, db));
    p128d("sse.sse2.divpd", _mm_div_pd(da, db));
    p128d("sse.sse2.sqrtpd", _mm_sqrt_pd(da));
    p128d("sse.sse2.mulpd_overflow", _mm_mul_pd(db, db));
    p128("sse.sse2.cvttpd2dq", _mm_cvttpd_epi32(db));
    p128("sse.sse2.cvttps2dq", _mm_cvttps_epi32(_mm_mul_ps(b, _mm_set1_ps(1e3f))));
    p128("sse.sse2.paddd", _mm_add_epi32(ia, ib));
    p128("sse.sse2.pmuludq", _mm_mul_epu32(ia, ib));
    p128("sse.sse2.pmulhw", _mm_mulhi_epi16(ia, ib));
    p128("sse.sse2.packsswb", _mm_packs_epi16(ia, ib));
    p128("sse.sse2.psrad", _mm_srai_epi32(ia, 7));
    p128("sse.sse2.pcmpgtd", _mm_cmpgt_epi32(ia, ib));
    p128("sse.sse2.psadbw", _mm_sad_epu8(ia, ib));
    /* SSE3 */
    p128d("sse.sse3.movddup", _mm_movedup_pd(db));
    p128f("sse.sse3.haddps", _mm_hadd_ps(a, b));
    p128f("sse.sse3.addsubps", _mm_addsub_ps(a, b));
    /* SSSE3 */
    __m128i shuf = _mm_set_epi8((char)vb[15], (char)vb[14], (char)vb[13], (char)vb[12], (char)vb[11],
                                (char)vb[10], (char)vb[9], (char)vb[8], (char)vb[7], (char)vb[6],
                                (char)vb[5], (char)vb[4], (char)vb[3], (char)vb[2], (char)vb[1], (char)vb[0]);
    p128("sse.ssse3.pshufb", _mm_shuffle_epi8(ia, shuf));
    p128("sse.ssse3.palignr", _mm_alignr_epi8(ia, ib, 5));
    p128("sse.ssse3.pmulhrsw", _mm_mulhrs_epi16(ia, ib));
    /* SSE4.1 */
    p128f("sse.sse41.blendvps", _mm_blendv_ps(a, b, _mm_castsi128_ps(ia)));
    p128f("sse.sse41.roundps_nearest", _mm_round_ps(a2, _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC));
    p128f("sse.sse41.roundps_down", _mm_round_ps(a2, _MM_FROUND_TO_NEG_INF | _MM_FROUND_NO_EXC));
    p128f("sse.sse41.roundps_up", _mm_round_ps(a2, _MM_FROUND_TO_POS_INF | _MM_FROUND_NO_EXC));
    p128f("sse.sse41.roundps_trunc", _mm_round_ps(b2, _MM_FROUND_TO_ZERO | _MM_FROUND_NO_EXC));
    p128("sse.sse41.pmulld", _mm_mullo_epi32(ia, ib));
    p128f("sse.sse41.dpps", _mm_dp_ps(a, b, 0xf1));
    p128("sse.sse41.pminsd", _mm_min_epi32(ia, ib));
    {
        int t = _mm_testz_si128(ia, ib);
        hexbytes("sse.sse41.ptest_z", &t, 4);
    }
    /* SSE4.2 */
    {
        uint32_t c = 0xffffffffu;
        c = _mm_crc32_u8(c, (uint8_t)vb[0]);
        c = _mm_crc32_u32(c, vu[2]);
        uint64_t c64 = _mm_crc32_u64(c, ((uint64_t)vu[1] << 32) | vu[0]);
        hexbytes("sse.sse42.crc32", &c64, 8);
        int idx = _mm_cmpestri(ia, 16, ib, 16, _SIDD_UBYTE_OPS | _SIDD_CMP_EQUAL_ANY);
        hexbytes("sse.sse42.pcmpestri", &idx, 4);
    }
    /* approximations */
    p128f("sse.approx.rcpps", _mm_rcp_ps(a));
    p128f("sse.approx.rsqrtps", _mm_rsqrt_ps(_mm_max_ps(a, b)));
    p128f("sse.approx.rcpss", _mm_rcp_ss(b));
    p128f("sse.approx.rsqrtss", _mm_rsqrt_ss(b));
    /* MXCSR */
    {
        /* control bits only: start-up code (dyld, libc) may already have set sticky flags */
        unsigned def_ctl = def & ~0x3fu, def_flags = def & 0x3fu;
        hexbytes("sse.mxcsr.default", &def_ctl, 4);
        hexbytes("info.mxcsr.default_flags", &def_flags, 4);
        static const char *modes[4] = {"nearest", "down", "up", "trunc"};
        static const float in4[4] = {2.5f, -2.5f, 1.5f, -0.5f};
        unsigned base = def & ~0x603fu; /* rounding bits and sticky flags cleared */
        char n[64];
        for (int m = 0; m < 4; m++) {
            unsigned csr = base | ((unsigned)m << 13);
            for (int i = 0; i < 4; i++) {
                int r = cvtss2si_csr(in4[i], csr);
                snprintf(n, sizeof n, "sse.mxcsr.%s.cvtss2si.%d", modes[m], i);
                hexbytes(n, &r, 4);
            }
            snprintf(n, sizeof n, "sse.mxcsr.%s.cvtps2dq", modes[m]);
            p128(n, cvtps2dq_csr(in4, csr));
        }
        float tiny = 1e-20f, tiny2 = 1e-20f, den = 1e-39f, two = 2.0f;
        unsigned fl = 0;
        float r = mulss_csr(tiny, tiny2, base, &fl);
        hexbytes("sse.mxcsr.denormal_product.plain", &r, 4);
        hexbytes("sse.mxcsr.denormal_product.plain.flags", &fl, 4);
        r = mulss_csr(tiny, tiny2, base | 0x8000u, &fl); /* FTZ */
        hexbytes("sse.mxcsr.denormal_product.ftz", &r, 4);
        hexbytes("sse.mxcsr.denormal_product.ftz.flags", &fl, 4);
        r = mulss_csr(den, two, base, &fl);
        hexbytes("sse.mxcsr.denormal_input.plain", &r, 4);
        hexbytes("sse.mxcsr.denormal_input.plain.flags", &fl, 4);
        r = mulss_csr(den, two, base | 0x0040u, &fl); /* DAZ */
        hexbytes("sse.mxcsr.denormal_input.daz", &r, 4);
        hexbytes("sse.mxcsr.denormal_input.daz.flags", &fl, 4);
        unsigned after = get_csr() & ~0x3fu;
        hexbytes("sse.mxcsr.restored_without_flags", &after, 4);
    }
    printf("RESULT sse done\n");
    return 0;
}
#endif
