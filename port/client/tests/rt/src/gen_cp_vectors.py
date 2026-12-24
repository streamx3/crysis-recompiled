#!/usr/bin/env python3
"""gen_cp_vectors.py OUT.h (port/client/textpad): test vectors for the guest test t_cp.c, made with Python's codecs.

Where Python's answer is NOT Windows' answer, the vector is built differently, and that is the list of known differences:
 1. cp1252 decode: Python rejects 0x81 0x8D 0x8F 0x90 0x9D; Windows maps each to the C1 control of the same value. The
    vectors use Windows' answer (U+0081 ...).
 2. cp1252 encode: Python maps only the 251 defined characters and fails otherwise; Windows also encodes U+0081 ...
    back to those five bytes, and maps other characters through its best-fit table unless WC_NO_BEST_FIT_CHARS. The
    vectors use U+0081... -> 0x81..., and for unmappable characters the default character, with WC_NO_BEST_FIT_CHARS
    in the call (so the best-fit table, which the runtime does not have, is not asked for).
 3. UTF-8 decode errors: Python's 'replace' gives one U+FFFD per maximal subpart (Unicode 15, 3.9); Windows Vista and
    later replace invalid input too (XP dropped it). Whether Windows 10 counts the U+FFFDs the same way in every case
    below is NOT verified here (no Windows); the vectors use Python's count.
 4. UTF-8 encode of a lone surrogate: Python 'replace' gives '?'; Windows Vista and later give U+FFFD (EF BF BD). The
    vectors replace lone surrogates by U+FFFD before encoding.
 5. Python's 'utf-8' codec refuses encoded surrogates (ED A0 80) as Windows does (invalid, U+FFFD per byte here since
    ED is followed by a byte outside 80..9F).
 6. cp437 / cp850: equal to Windows for every byte (no MB_USEGLYPHCHARS in the vectors; that table is tested by hand).
"""
import sys
out = sys.argv[1]
W = []

def carr(name, data, typ='unsigned char'):
    W.append('static const %s %s[%d] = {%s};' % (typ, name, max(len(data), 1), ', '.join('0x%x' % b for b in data) or '0'))

def win_decode(cp, b):
    r = []
    for x in b:
        try:
            r.append(ord(bytes([x]).decode('cp%d' % cp)))
        except UnicodeDecodeError:
            assert cp == 1252 and x in (0x81, 0x8d, 0x8f, 0x90, 0x9d)
            r.append(x)
    return r

def u16(s):
    d = s.encode('utf-16-le', 'surrogatepass')
    return [d[i] | d[i + 1] << 8 for i in range(0, len(d), 2)]

allbytes = bytes(range(1, 256))
for cp in (1252, 437, 850):
    carr('dec%d' % cp, win_decode(cp, allbytes), 'unsigned short')

# UTF-8 decode cases: (bytes, valid)
utf8_cases = [
    b'Seven days later\xe2\x80\xa6',            # the intro caption (English.pak game_text_messages.xml)
    b'plain ASCII',
    b'\xc3\xa9t\xc3\xa9 \xd0\x9f\xd1\x80\xd0\xb8 \xe4\xb8\xad\xe6\x96\x87 \xf0\x9f\x98\x80',
    b'\xef\xbb\xbfBOM kept',
    b'\xf4\x8f\xbf\xbf max',
    b'\xc0\x80 overlong NUL', b'\xc1\xbf', b'\xe0\x80\x80', b'\xe0\x9f\xbf', b'\xf0\x80\x80\x80', b'\xf0\x8f\xbf\xbf',
    b'\xed\xa0\x80 surrogate', b'\xed\xbf\xbf', b'\xf4\x90\x80\x80 too big', b'\xf5\x80', b'\xff\xfe',
    b'\x80 stray', b'a\xbfb', b'\xe2\x80', b'\xe2\x80 cut', b'\xe2\x41', b'\xf0\x9f\x98', b'\xf0\x9f\x98A', b'\xc3',
]
def strict_ok(b):
    try:
        b.decode('utf-8'); return True
    except UnicodeDecodeError:
        return False
W.append('typedef struct { const char *in; int inlen; const unsigned short *out; int outlen; int valid; } U8Dec;')
for i, b in enumerate(utf8_cases):
    s = b.decode('utf-8', 'replace')
    carr('u8in%d' % i, list(b), 'char')
    carr('u8out%d' % i, u16(s), 'unsigned short')
W.append('static const U8Dec u8dec[] = {%s};' % ', '.join(
    '{u8in%d, %d, u8out%d, %d, %d}' % (i, len(b), i, len(u16(b.decode('utf-8', 'replace'))), int(strict_ok(b)))
    for i, b in enumerate(utf8_cases)))

# UTF-8 encode cases (UTF-16 units, may hold lone surrogates)
def lone_to_fffd(units):
    r, i = [], 0
    while i < len(units):
        u = units[i]
        if 0xd800 <= u <= 0xdbff and i + 1 < len(units) and 0xdc00 <= units[i + 1] <= 0xdfff:
            r.append(0x10000 + ((u - 0xd800) << 10) + (units[i + 1] - 0xdc00)); i += 2
        elif 0xd800 <= u <= 0xdfff:
            r.append(0xfffd); i += 1
        else:
            r.append(u); i += 1
    return ''.join(chr(c) for c in r)
enc_cases = [u16('Seven days later\u2026'), u16('\u00e9t\u00e9 \u041f\u0440\u0438 \u4e2d\u6587 \U0001f600'),
             [0x41, 0xd800, 0x42], [0xdc00], [0xd83d], [0xd83d, 0xde00], [0xde00, 0xd83d], [0x7f, 0x80, 0x7ff, 0x800, 0xffff]]
W.append('typedef struct { const unsigned short *in; int inlen; const char *out; int outlen; int valid; } U8Enc;')
for i, u in enumerate(enc_cases):
    carr('u8ein%d' % i, u, 'unsigned short')
    o = lone_to_fffd(u).encode('utf-8')
    carr('u8eout%d' % i, list(o), 'char')
valid = lambda u: '\ufffd' not in lone_to_fffd(u)   # (no case holds a real U+FFFD)
W.append('static const U8Enc u8enc[] = {%s};' % ', '.join('{u8ein%d, %d, u8eout%d, %d, %d}' % (i, len(u), i, len(lone_to_fffd(u).encode('utf-8')), int(valid(u))) for i, u in enumerate(enc_cases)))

# cp1252 / 437 / 850 encode of every BMP character 0x0001..0xFFFF except surrogates: byte, or 0 = not in the code page
for cp in (1252, 437, 850):
    t = []
    for c in range(1, 0x10000):
        if 0xd800 <= c <= 0xdfff: t.append(0); continue
        if cp == 1252 and c in (0x81, 0x8d, 0x8f, 0x90, 0x9d): t.append(c); continue
        try:
            e = chr(c).encode('cp%d' % cp)
            t.append(e[0])
        except UnicodeEncodeError:
            t.append(0)
    carr('enc%d' % cp, t)
open(out, 'w').write('/* cp_vectors.h: generated by gen_cp_vectors.py with Python %s (see there). */\n' % sys.version.split()[0] + '\n'.join(W) + '\n')
