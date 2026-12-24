/* cw_common.c: text conversions and handle queries shared by src/winapi_client. Written for this port. */
#include <string.h>
#include "cw.h"

uint32_t cw_utf8_next(const char **pp)
{
    const unsigned char *p = (const unsigned char *)*pp;
    uint32_t c = *p;
    if (!c) return 0;
    int n = c < 0x80 ? 0 : c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
    if (n) c &= 0x3f >> n;
    p++;
    for (int i = 0; i < n; i++) {
        if ((*p & 0xc0) != 0x80) { c = 0xfffd; break; }
        c = (c << 6) | (*p++ & 0x3f);
    }
    *pp = (const char *)p;
    return c;
}

static size_t put8(char *out, size_t k, size_t n, uint32_t c)
{
    char b[4];
    int m;
    if (c < 0x80) { b[0] = (char)c; m = 1; }
    else if (c < 0x800) { b[0] = (char)(0xc0 | c >> 6); b[1] = (char)(0x80 | (c & 63)); m = 2; }
    else if (c < 0x10000) { b[0] = (char)(0xe0 | c >> 12); b[1] = (char)(0x80 | (c >> 6 & 63)); b[2] = (char)(0x80 | (c & 63)); m = 3; }
    else { b[0] = (char)(0xf0 | c >> 18); b[1] = (char)(0x80 | (c >> 12 & 63)); b[2] = (char)(0x80 | (c >> 6 & 63)); b[3] = (char)(0x80 | (c & 63)); m = 4; }
    if (k + (size_t)m + 1 > n) return k;
    memcpy(out + k, b, (size_t)m);
    return k + (size_t)m;
}

char *cw_w2u(uint32_t w, char *out, size_t n)
{
    size_t k = 0;
    if (!n) return out;
    if (w)
        for (;; w += 2) {
            uint32_t c = R16(w);
            if (!c) break;
            if (c >= 0xd800 && c < 0xdc00 && R16(w + 2) >= 0xdc00 && R16(w + 2) < 0xe000) {
                c = 0x10000 + ((c - 0xd800) << 10) + (R16(w + 2) - 0xdc00);
                w += 2;
            } else if (c >= 0xd800 && c < 0xe000)
                c = 0xfffd;
            size_t k2 = put8(out, k, n, c);
            if (k2 == k) break;
            k = k2;
        }
    out[k] = 0;
    return out;
}

uint32_t cw_u2w_len(const char *s)
{
    uint32_t n = 0, c;
    while ((c = cw_utf8_next(&s))) n += c >= 0x10000 ? 2 : 1;
    return n;
}

uint32_t cw_u2w(uint32_t dst, const char *s, uint32_t cap)
{
    uint32_t k = 0, c;
    if (!cap) return 0;
    while ((c = cw_utf8_next(&s))) {
        if (c >= 0x10000) {
            if (k + 2 >= cap) break;
            c -= 0x10000;
            W16(dst + 2 * k++, (uint16_t)(0xd800 + (c >> 10)));
            W16(dst + 2 * k++, (uint16_t)(0xdc00 + (c & 0x3ff)));
        } else {
            if (k + 1 >= cap) break;
            W16(dst + 2 * k++, (uint16_t)c);
        }
    }
    W16(dst + 2 * k, 0);
    return k;
}

/* Windows-1252 0x80..0x9f (0: undefined there, kept as the C1 control of the same value, as
   MultiByteToWideChar does for 1252's five holes) */
static const uint16_t cp1252_hi[32] = {
    0x20ac, 0, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017d, 0,
    0, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0, 0x017e, 0x0178};
static uint32_t acp_to_cp(unsigned char b)
{
    if (b >= 0x80 && b < 0xa0 && cp1252_hi[b - 0x80]) return cp1252_hi[b - 0x80];
    return b;
}

char *cw_acp2u(const char *a, char *out, size_t n)
{
    size_t k = 0;
    if (!n) return out;
    for (; a && *a; a++) {
        size_t k2 = put8(out, k, n, acp_to_cp((unsigned char)*a));
        if (k2 == k) break;
        k = k2;
    }
    out[k] = 0;
    return out;
}

size_t cw_u2acp(const char *u, char *out, size_t n)
{
    size_t k = 0;
    uint32_t c;
    if (!n) return 0;
    while ((c = cw_utf8_next(&u)) && k + 1 < n) {
        int b = -1;
        if (c < 0x80 || (c >= 0xa0 && c < 0x100)) b = (int)c;
        else
            for (int i = 0; i < 32; i++)
                if (cp1252_hi[i] == c || (!cp1252_hi[i] && c == 0x80u + (uint32_t)i)) { b = 0x80 + i; break; }
        out[k++] = (char)(b < 0 ? '?' : b);
    }
    out[k] = 0;
    return k;
}

int cw_handles_of(int type, const void *obj)
{
    int n = 0;
    for (uint32_t i = 1; i < CW_MAXH; i++) {
        void *o = handle_get(CW_HBASE + 4u * i, type);
        if (o && o == obj) n++;
    }
    return n;
}
