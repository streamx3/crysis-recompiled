/* avx2.c: a few AVX2 results (x86-64 only; build with -mavx2). Run only when cpuid says AVX2, and it
   checks again itself (cpuid and the OS's saved register state through xgetbv) before using any. */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#if !defined(__x86_64__)
int main(void) {
    printf("RESULT avx2 skipped: not an x86-64 build\n");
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

static volatile int32_t vi[16] = {1, -2, 3, -4, 0x7fffffff, 6, 7, 8, 9, 10, -11, 12, 13, 14, 15, 0x40000000};
static volatile float vf[8] = {1.0f, -2.5f, 3.3333333f, 1e-3f, 0.5f, 1.5f, -0.5f, 2.5f};

__attribute__((noinline)) static void run(void) {
    __m256i a = _mm256_set_epi32(vi[7], vi[6], vi[5], vi[4], vi[3], vi[2], vi[1], vi[0]);
    __m256i b = _mm256_set_epi32(vi[15], vi[14], vi[13], vi[12], vi[11], vi[10], vi[9], vi[8]);
    __m256 f = _mm256_set_ps(vf[7], vf[6], vf[5], vf[4], vf[3], vf[2], vf[1], vf[0]);
    int32_t o[8];
    float of[8];
    _mm256_storeu_si256((__m256i *)o, _mm256_mullo_epi32(a, b));
    hexbytes("avx2.pmulld", o, 32);
    _mm256_storeu_si256((__m256i *)o, _mm256_permutevar8x32_epi32(a, b));
    hexbytes("avx2.permd", o, 32);
    _mm256_storeu_si256((__m256i *)o, _mm256_sllv_epi32(a, _mm256_and_si256(b, _mm256_set1_epi32(31))));
    hexbytes("avx2.psllvd", o, 32);
    _mm256_storeu_ps(of, _mm256_mul_ps(f, f));
    hexbytes("avx2.mulps256", of, 32);
}

int main(void) {
    unsigned a = 0, b = 0, c = 0, d = 0;
    alarm(60);
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (!__get_cpuid_count(1, 0, &a, &b, &c, &d) || !((c >> 27) & 1) || !((c >> 28) & 1)) {
        printf("RESULT avx2 skipped: no AVX or OSXSAVE in cpuid\n");
        return 0;
    }
    unsigned lo, hi;
    __asm__ __volatile__("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0));
    if ((lo & 6) != 6) {
        printf("RESULT avx2 skipped: the OS does not save the AVX registers (xcr0=%08x)\n", lo);
        return 0;
    }
    if (!__get_cpuid_count(7, 0, &a, &b, &c, &d) || !((b >> 5) & 1)) {
        printf("RESULT avx2 skipped: no AVX2 in cpuid\n");
        return 0;
    }
    run();
    printf("RESULT avx2 done\n");
    return 0;
}
#endif
