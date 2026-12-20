# gencode.awk: functions in the style of translated code (bench.c's loop_mem32) for the first-launch test
# (step S8 of mac-test.sh): zzqqFIRST..zzqq(FIRST+COUNT-1), BLOCKS blocks each (8 blocks: about 500 bytes of
# x86-64 code at -O1), and a driver zzqqdrv() that calls each of them directly, each result feeding the next.
# Usage: awk -v FIRST=0 -v COUNT=2000 -v BLOCKS=8 -f gencode.awk > unit.c   (reads no input)
BEGIN {
    print "#include <stdint.h>"
    print "#define M32(a) (*(volatile uint32_t *)(m + ((uint32_t)(a) & 0x3fffffcu)))"
    for (k = FIRST; k < FIRST + COUNT; k++) {
        h = (k * 2654435761) % 4294967296
        printf "uint32_t zzqq%d(uint8_t *m, uint32_t eax) {\n", k
        # 32-bit constants as decimal literals: some awks print values above 2^31 wrongly with %x
        printf "    uint32_t ecx = eax ^ %.0fu, edx = %du, ebx = %.0fu, esi = (eax & 0xffffu) + 0x%xu, edi = 0x%xu;\n", h, k % 977, (h * 7) % 4294967296, (k % 4096) * 16, 0x800000 + (k % 256) * 64
        for (b = 0; b < BLOCKS; b++) {
            c1 = (h + b * 40503) % 65536
            printf "    ecx = M32(esi + 0x%x); edx = ecx ^ ebx; edx += M32(edi + %d);\n", c1 * 4, (b * 4 + k) % 64 * 4
            printf "    if ((int32_t)edx < (int32_t)ecx) ebx = (ebx << %d) | (ebx >> %d); else ebx ^= edx >> %d;\n", b % 7 + 1, 31 - b % 7, b % 5 + 1
            printf "    M32(edi + (ecx & 0x3ffcu)) = edx; eax = eax * 1103515245u + %du; esi += %d;\n", 12345 + b + k % 1000, 4 + b % 3 * 4
        }
        print "    return eax ^ ebx ^ edx;\n}"
    }
    print "uint32_t zzqqdrv(uint8_t *m, uint32_t x) {"
    for (k = FIRST; k < FIRST + COUNT; k++)
        printf "    x = zzqq%d(m, x);\n", k
    print "    return x;\n}"
}
