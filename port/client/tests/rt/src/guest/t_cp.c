/* t_cp.c (port/client/textpad): code pages. MultiByteToWideChar / WideCharToMultiByte against vectors made with
   Python's codecs (cp_vectors.h, gen_cp_vectors.py: the known differences from Windows are listed there), GetCPInfo,
   IsValidCodePage, IsDBCSLeadByte(Ex), the error codes, and what Wine's msvcr80 (the stand-in C runtime) gives
   through them: mbstowcs / wcstombs in the "C" locale and in ".1252", ".65001" is refused. Written for these tests;
   no game code. */
#include "common.h"
#include "cp_vectors.h"

__declspec(dllimport) char *__cdecl setlocale(int, const char *);
__declspec(dllimport) unsigned __cdecl mbstowcs(unsigned short *, const char *, unsigned);
__declspec(dllimport) unsigned __cdecl wcstombs(char *, const unsigned short *, unsigned);

static int eq16(const unsigned short *a, const unsigned short *b, int n) { int i; for (i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }
static int eq8(const char *a, const char *b, int n) { int i; for (i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }
static void fill16(unsigned short *p, int n) { int i; for (i = 0; i < n; i++) p[i] = 0xcccc; }
static void fill8(char *p, int n) { int i; for (i = 0; i < n; i++) p[i] = (char)0xcc; }

#define ERR(expect, what) CHECK2(GetLastError() == (expect), what, GetLastError(), expect)

static void single_byte(void)
{
    static unsigned short w[300];
    static char b[300], src[256];
    static const unsigned cps[3] = {1252, 437, 850};
    static const unsigned short *dec[3] = {dec1252, dec437, dec850};
    static const unsigned char *enc[3] = {enc1252, enc437, enc850};
    int k, i, r;
    for (i = 0; i < 255; i++) src[i] = (char)(i + 1);
    src[255] = 0;
    for (k = 0; k < 3; k++) {
        fill16(w, 300);
        r = MultiByteToWideChar(cps[k], 0, src, -1, w, 300);
        CHECK2(r == 256, "sbcs decode: count with terminator", cps[k], r);
        CHECK2(eq16(w, dec[k], 255) && w[255] == 0, "sbcs decode: every byte as Python's table", cps[k], 0);
        /* encode: every BMP character, one at a time, no best fit */
        int badenc = 0, baddef = 0;
        unsigned c;
        for (c = 1; c < 0x10000; c++) {
            unsigned short ch = (unsigned short)c;
            BOOL used = 7;
            char out[4] = {0, 0, 0, 0};
            if (c >= 0xd800 && c <= 0xdfff) continue;
            r = WideCharToMultiByte(cps[k], WC_NO_BEST_FIT_CHARS, (LPCWSTR)&ch, 1, out, 4, "*", &used);
            if (enc[k][c - 1]) { if (r != 1 || (unsigned char)out[0] != enc[k][c - 1] || used) badenc++; }
            else if (r != 1 || out[0] != '*' || used != TRUE) baddef++;
        }
        CHECK2(badenc == 0, "sbcs encode: mapped characters", cps[k], badenc);
        CHECK2(baddef == 0, "sbcs encode: unmapped characters -> lpDefaultChar, used TRUE", cps[k], baddef);
    }
    /* the ANSI and OEM code pages by their names */
    fill16(w, 300);
    r = MultiByteToWideChar(CP_ACP, 0, src, 255, w, 300);
    CHECK2(r == 255 && eq16(w, dec1252, 255), "CP_ACP is 1252", r, w[127]);
    r = MultiByteToWideChar(CP_THREAD_ACP, 0, src, 255, w, 300);
    CHECK2(r == 255 && eq16(w, dec1252, 255), "CP_THREAD_ACP is 1252", r, 0);
    r = MultiByteToWideChar(CP_OEMCP, 0, src, 255, w, 300);
    CHECK2(r == 255 && eq16(w, dec437, 255), "CP_OEMCP is 437", r, 0);
    CHECK2(GetACP() == 1252 && GetOEMCP() == 437, "GetACP 1252, GetOEMCP 437", GetACP(), GetOEMCP());
    /* MB_USEGLYPHCHARS on 437 (Windows' glyph forms; by hand: U+263A for 0x01, U+2302 for 0x7F; 1252 has none) */
    {
        char g[3] = {1, 0x7f, 'A'};
        fill16(w, 4);
        r = MultiByteToWideChar(437, MB_USEGLYPHCHARS, g, 3, w, 4);
        CHECK2(r == 3 && w[0] == 0x263a && w[1] == 0x2302 && w[2] == 'A', "437 MB_USEGLYPHCHARS", w[0], w[1]);
        r = MultiByteToWideChar(1252, MB_USEGLYPHCHARS, g, 3, w, 4);
        CHECK2(r == 3 && w[0] == 1 && w[1] == 0x7f, "1252 MB_USEGLYPHCHARS: no glyphs", w[0], w[1]);
    }
    /* the default character: '?' without lpDefaultChar; used flag */
    {
        unsigned short s2[3] = {'a', 0x4e2d, 'b'};
        BOOL used = 7;
        fill8(b, 8);
        r = WideCharToMultiByte(1252, 0, (LPCWSTR)s2, 3, b, 8, NULL, &used);
        CHECK2(r == 3 && b[0] == 'a' && b[1] == '?' && b[2] == 'b' && used == TRUE, "1252 default '?' and used", r, used);
        used = 7;
        r = WideCharToMultiByte(1252, 0, (LPCWSTR)s2, 1, b, 8, NULL, &used);
        CHECK2(r == 1 && used == FALSE, "1252 used FALSE when not needed", r, used);
        /* 20127: msvcr80's "C" locale asks for it */
        r = WideCharToMultiByte(20127, 0, (LPCWSTR)s2, 3, b, 8, NULL, NULL);
        CHECK2(r == 3 && b[1] == '?', "20127 encode", r, b[1]);
        char hi[2] = {(char)0xc1, 0x41};
        r = MultiByteToWideChar(20127, 0, hi, 2, w, 4);
        CHECK2(r == 2 && w[0] == 0x41 && w[1] == 0x41, "20127 decode: top bit cleared", w[0], w[1]);
    }
}

static void utf8(void)
{
    static unsigned short w[64];
    static char b[64];
    unsigned i;
    int r;
    for (i = 0; i < sizeof u8dec / sizeof *u8dec; i++) {
        const U8Dec *t = &u8dec[i];
        fill16(w, 64);
        r = MultiByteToWideChar(CP_UTF8, 0, t->in, t->inlen, w, 64);
        CHECK2(r == t->outlen && eq16(w, t->out, t->outlen), "utf8 decode as Python (replace)", i, r);
        r = MultiByteToWideChar(CP_UTF8, 0, t->in, t->inlen, NULL, 0);
        CHECK2(r == t->outlen, "utf8 decode size query", i, r);
        SetLastError(0);
        r = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, t->in, t->inlen, w, 64);
        if (t->valid) CHECK2(r == t->outlen, "utf8 MB_ERR_INVALID_CHARS valid", i, r);
        else { CHECK2(r == 0, "utf8 MB_ERR_INVALID_CHARS invalid fails", i, r); ERR(ERROR_NO_UNICODE_TRANSLATION, "utf8 invalid -> 1113"); }
    }
    for (i = 0; i < sizeof u8enc / sizeof *u8enc; i++) {
        const U8Enc *t = &u8enc[i];
        fill8(b, 64);
        r = WideCharToMultiByte(CP_UTF8, 0, (LPCWSTR)t->in, t->inlen, b, 64, NULL, NULL);
        CHECK2(r == t->outlen && eq8(b, t->out, t->outlen), "utf8 encode (lone surrogate -> U+FFFD)", i, r);
        r = WideCharToMultiByte(CP_UTF8, 0, (LPCWSTR)t->in, t->inlen, NULL, 0, NULL, NULL);
        CHECK2(r == t->outlen, "utf8 encode size query", i, r);
        SetLastError(0);
        r = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, (LPCWSTR)t->in, t->inlen, b, 64, NULL, NULL);
        if (t->valid) CHECK2(r == t->outlen, "utf8 WC_ERR_INVALID_CHARS valid", i, r);
        else { CHECK2(r == 0, "utf8 WC_ERR_INVALID_CHARS invalid fails", i, r); ERR(ERROR_NO_UNICODE_TRANSLATION, "utf8 lone surrogate -> 1113"); }
    }
    /* the caption as CrySystem converts it: count -1, size = its byte length (19): fits as 17 units + terminator */
    fill16(w, 64);
    r = MultiByteToWideChar(CP_UTF8, 0, "Seven days later\xe2\x80\xa6", -1, w, 19);
    CHECK2(r == 18 && w[16] == 0x2026 && w[17] == 0, "caption -1 into 19 units", r, w[16]);
    /* CrySystem's "HELENA" with size 6 and count -1: the 6 letters are written, then ERROR_INSUFFICIENT_BUFFER */
    fill16(w, 64);
    SetLastError(0);
    r = MultiByteToWideChar(CP_UTF8, 0, "HELENA", -1, w, 6);
    CHECK2(r == 0 && w[0] == 'H' && w[5] == 'A' && w[6] == 0xcccc, "too small: what fits written, 0", r, w[6]);
    ERR(ERROR_INSUFFICIENT_BUFFER, "too small -> 122");
    /* a surrogate pair does not split at the end of the buffer */
    fill16(w, 64);
    r = MultiByteToWideChar(CP_UTF8, 0, "a\xf0\x9f\x98\x80", 5, w, 2);
    CHECK2(r == 0 && w[0] == 'a' && w[1] == 0xcccc, "pair not split", r, w[1]);
    /* nor a UTF-8 sequence */
    {
        unsigned short e[2] = {'a', 0x2026};
        fill8(b, 8);
        r = WideCharToMultiByte(CP_UTF8, 0, (LPCWSTR)e, 2, b, 3, NULL, NULL);
        CHECK2(r == 0 && b[0] == 'a' && b[1] == (char)0xcc, "utf8 sequence not split", r, b[1]);
        ERR(ERROR_INSUFFICIENT_BUFFER, "utf8 too small -> 122");
        BOOL used;
        SetLastError(0);
        r = WideCharToMultiByte(CP_UTF8, 0, (LPCWSTR)e, 2, b, 8, NULL, &used);
        CHECK2(r == 0, "utf8 with lpUsedDefaultChar fails", r, 0);
        ERR(ERROR_INVALID_PARAMETER, "utf8 lpUsedDefaultChar -> 87");
        SetLastError(0);
        r = WideCharToMultiByte(CP_UTF8, 0, (LPCWSTR)e, 2, b, 8, "?", NULL);
        CHECK2(r == 0, "utf8 with lpDefaultChar fails", r, 0);
        ERR(ERROR_INVALID_PARAMETER, "utf8 lpDefaultChar -> 87");
    }
}

static void errors(void)
{
    static unsigned short w[16];
    static char b[16];
    int r;
    static const unsigned bad[] = {42, 10000, CP_MACCP, 65000, 1250, 932, 12345};
    unsigned i;
    for (i = 0; i < sizeof bad / sizeof *bad; i++) {
        SetLastError(0);
        r = MultiByteToWideChar(bad[i], 0, "abc", 3, w, 16);
        CHECK2(r == 0, "unimplemented code page refused (MB)", bad[i], r);
        ERR(ERROR_INVALID_PARAMETER, "unimplemented code page -> 87 (MB)");
        SetLastError(0);
        r = WideCharToMultiByte(bad[i], 0, L"abc", 3, b, 16, NULL, NULL);
        CHECK2(r == 0, "unimplemented code page refused (WC)", bad[i], r);
        ERR(ERROR_INVALID_PARAMETER, "unimplemented code page -> 87 (WC)");
        if (bad[i] > 3) CHECK2(!IsValidCodePage(bad[i]), "IsValidCodePage FALSE", bad[i], 0);
        CPINFO ci;
        SetLastError(0);
        CHECK2(!GetCPInfo(bad[i], &ci), "GetCPInfo FALSE", bad[i], 0);
        ERR(ERROR_INVALID_PARAMETER, "GetCPInfo -> 87");
    }
    static const unsigned good[] = {437, 850, 1252, 20127, 65001};
    for (i = 0; i < sizeof good / sizeof *good; i++) {
        CPINFO ci;
        CHECK2(IsValidCodePage(good[i]), "IsValidCodePage TRUE", good[i], 0);
        CHECK2(GetCPInfo(good[i], &ci) && ci.MaxCharSize == (good[i] == 65001 ? 4u : 1u) && ci.DefaultChar[0] == '?' &&
               ci.LeadByte[0] == 0, "GetCPInfo values", good[i], ci.MaxCharSize);
        CHECK2(!IsDBCSLeadByteEx(good[i], 0xe2), "IsDBCSLeadByteEx FALSE", good[i], 0);
    }
    CHECK(!IsValidCodePage(CP_ACP) && !IsValidCodePage(CP_UTF7), "IsValidCodePage(0 / UTF-7) FALSE");
    CHECK(!IsDBCSLeadByte(0x81) && !IsDBCSLeadByte(0xe2), "IsDBCSLeadByte FALSE");
    /* parameters */
    SetLastError(0); r = MultiByteToWideChar(1252, 0, "abc", 0, w, 16); CHECK(r == 0, "count 0"); ERR(ERROR_INVALID_PARAMETER, "count 0 -> 87");
    SetLastError(0); r = MultiByteToWideChar(1252, 0, NULL, 3, w, 16); CHECK(r == 0, "NULL src"); ERR(ERROR_INVALID_PARAMETER, "NULL src -> 87");
    SetLastError(0); r = MultiByteToWideChar(1252, 0, "abc", 3, NULL, 16); CHECK(r == 0, "NULL dst with size"); ERR(ERROR_INVALID_PARAMETER, "NULL dst -> 87");
    SetLastError(0); r = MultiByteToWideChar(1252, 0, "abc", 3, w, -1); CHECK(r == 0, "negative size"); ERR(ERROR_INVALID_PARAMETER, "negative size -> 87");
    SetLastError(0); r = MultiByteToWideChar(1252, 0, (char *)w, 4, w, 8); CHECK(r == 0, "overlap"); ERR(ERROR_INVALID_PARAMETER, "overlap -> 87");
    SetLastError(0); r = MultiByteToWideChar(1252, 0x10, "abc", 3, w, 16); CHECK(r == 0, "bad MB flag"); ERR(ERROR_INVALID_FLAGS, "bad MB flag -> 1004");
    SetLastError(0); r = MultiByteToWideChar(1252, MB_PRECOMPOSED | MB_COMPOSITE, "abc", 3, w, 16); CHECK(r == 0, "precomposed+composite"); ERR(ERROR_INVALID_FLAGS, "precomposed+composite -> 1004");
    SetLastError(0); r = MultiByteToWideChar(CP_UTF8, MB_PRECOMPOSED, "abc", 3, w, 16); CHECK(r == 0, "utf8 MB_PRECOMPOSED"); ERR(ERROR_INVALID_FLAGS, "utf8 MB_PRECOMPOSED -> 1004");
    SetLastError(0); r = WideCharToMultiByte(1252, WC_ERR_INVALID_CHARS, L"abc", 3, b, 16, NULL, NULL); CHECK(r == 0, "1252 WC_ERR_INVALID_CHARS"); ERR(ERROR_INVALID_FLAGS, "1252 WC_ERR_INVALID_CHARS -> 1004");
    SetLastError(0); r = WideCharToMultiByte(CP_UTF8, WC_COMPOSITECHECK, L"abc", 3, b, 16, NULL, NULL); CHECK(r == 0, "utf8 WC_COMPOSITECHECK"); ERR(ERROR_INVALID_FLAGS, "utf8 WC_COMPOSITECHECK -> 1004");
    r = MultiByteToWideChar(1252, MB_PRECOMPOSED, "abc", 3, w, 16); CHECK2(r == 3, "MB_PRECOMPOSED accepted", r, 0);
    r = WideCharToMultiByte(1252, WC_COMPOSITECHECK | WC_SEPCHARS, L"abc", 3, b, 16, NULL, NULL); CHECK2(r == 3, "ijl15's WC flags accepted", r, 0);
    /* counts: explicit (no terminator written), -1 (terminator counted), size query */
    fill16(w, 16);
    r = MultiByteToWideChar(1252, 0, "abc", 3, w, 16); CHECK2(r == 3 && w[3] == 0xcccc, "explicit count: no terminator", r, w[3]);
    r = MultiByteToWideChar(1252, 0, "abc", -1, w, 16); CHECK2(r == 4 && w[3] == 0, "-1: terminator", r, w[3]);
    r = MultiByteToWideChar(1252, 0, "abc", -1, NULL, 0); CHECK2(r == 4, "size query -1", r, 0);
    r = WideCharToMultiByte(1252, 0, L"abc", -1, NULL, 0, NULL, NULL); CHECK2(r == 4, "WC size query -1", r, 0);
    fill8(b, 16);
    SetLastError(0);
    r = WideCharToMultiByte(1252, 0, L"abcdef", -1, b, 3, NULL, NULL);
    CHECK2(r == 0 && b[0] == 'a' && b[2] == 'c' && b[3] == (char)0xcc, "WC too small: what fits", r, b[3]);
    ERR(ERROR_INSUFFICIENT_BUFFER, "WC too small -> 122");
}

/* what Wine's msvcr80 (the stand-in C runtime) gives through the conversions */
static void crt(void)
{
    static unsigned short w[16];
    static char b[16];
    unsigned r;
    const char *s = "a\xe9\x80z";          /* a, e-acute, euro (1252), z */
    fill16(w, 16);
    r = mbstowcs(w, s, 16);
    Line l; l.n = 0; l_s(&l, "crt: C locale mbstowcs -> "); l_u(&l, r); l_s(&l, ": ");
    { int i; for (i = 0; i < 5; i++) { l_x(&l, w[i]); l_s(&l, " "); } }
    l_out(&l);
    /* which locale names Wine's msvcr80 accepts here (logged), then the 1252 checks under the first that works */
    static const char *names[] = {".1252", "English_United States.1252", "", "English"};
    static const int cats[] = {0 /* LC_ALL */, 2 /* LC_CTYPE */};
    char *loc = NULL;
    int ni, ci;
    for (ci = 0; ci < 2; ci++)
        for (ni = 0; ni < 4; ni++) {
            char *x = setlocale(cats[ci], names[ni]);
            l.n = 0; l_s(&l, "crt: setlocale("); l_u(&l, (unsigned)cats[ci]); l_s(&l, ", \""); l_s(&l, names[ni]); l_s(&l, "\") -> ");
            l_s(&l, x ? x : "NULL"); l_out(&l);
            if (x && !loc && cats[ci] == 2 && ni < 2) loc = x;
        }
    loc = setlocale(2, ".1252");
    CHECK(loc != NULL, "setlocale(LC_CTYPE, .1252)");
    fill16(w, 16);
    r = mbstowcs(w, s, 16);
    CHECK2(r == 4 && w[0] == 'a' && w[1] == 0xe9 && w[2] == 0x20ac && w[3] == 'z' && w[4] == 0, ".1252 mbstowcs", r, w[2]);
    fill8(b, 16);
    r = wcstombs(b, w, 16);
    CHECK2(r == 4 && eq8(b, s, 5), ".1252 wcstombs round trip", r, (unsigned char)b[2]);
    loc = setlocale(0, ".65001");
    l.n = 0; l_s(&l, "crt: setlocale .65001 -> "); l_s(&l, loc ? loc : "NULL"); l_out(&l);
    loc = setlocale(0, ".1250");
    CHECK(loc == NULL, "setlocale .1250 refused (code page not implemented)");
    setlocale(0, "C");
}

void t_cp(int argc, char **argv)
{
    (void)argc; (void)argv;
    single_byte();
    utf8();
    errors();
    crt();
}
