#!/usr/bin/env python3
"""boxref.py IN.jpg OUT.bgr: a small independent baseline-JPEG decoder (Huffman, float IDCT, JFIF
YCbCr->RGB) that upsamples chroma by replication (box filter) instead of libjpeg's default "fancy"
triangle filter. Diagnostic only: it shows whether a decoder's difference from the PIL reference is
the upsampling filter. Writes raw BGR, top-down, no padding. Written for this bake-off; no game code."""
import math, struct, sys

data = open(sys.argv[1], 'rb').read()
qt, ht, comps, dri = {}, {}, [], 0
pos = 2
C = [[(math.sqrt(0.5) if u == 0 else 1.0) * math.cos((2 * x + 1) * u * math.pi / 16) / 2 for u in range(8)] for x in range(8)]
ZZ = [0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21,
      28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54,
      47, 55, 62, 63]
while True:
    marker, = struct.unpack('>H', data[pos:pos + 2]); pos += 2
    ln, = struct.unpack('>H', data[pos:pos + 2]); seg = data[pos + 2:pos + ln]
    if marker == 0xFFDB:
        p = 0
        while p < len(seg):
            pq, tq = seg[p] >> 4, seg[p] & 15; p += 1
            if pq: qt[tq] = list(struct.unpack('>64H', seg[p:p + 128])); p += 128
            else: qt[tq] = list(seg[p:p + 64]); p += 64
    elif marker == 0xFFC4:
        p = 0
        while p < len(seg):
            tc, th = seg[p] >> 4, seg[p] & 15; counts = seg[p + 1:p + 17]; p += 17
            codes, code, k = {}, 0, 0
            for l in range(16):
                for _ in range(counts[l]):
                    codes[(l + 1, code)] = seg[p + k]; k += 1; code += 1
                code <<= 1
            p += k; ht[(tc, th)] = codes
    elif marker == 0xFFC0:
        h, w = struct.unpack('>HH', seg[1:5]); n = seg[5]
        for i in range(n):
            cid, hv, tq = seg[6 + 3 * i:9 + 3 * i]; comps.append(dict(id=cid, h=hv >> 4, v=hv & 15, tq=tq))
    elif marker in (0xFFC1, 0xFFC2, 0xFFC3):
        sys.exit('not baseline')
    elif marker == 0xFFDD:
        dri, = struct.unpack('>H', seg[:2])
    elif marker == 0xFFDA:
        ns = seg[0]
        for i in range(ns):
            cid, t = seg[1 + 2 * i:3 + 2 * i]
            for c in comps:
                if c['id'] == cid: c['td'], c['ta'] = t >> 4, t & 15
        pos += ln
        break
    pos += ln

# entropy-coded data with byte stuffing removed, restart markers kept as positions
scan, rst = bytearray(), []
i = pos
while i < len(data):
    b = data[i]
    if b == 0xFF:
        nb = data[i + 1]
        if nb == 0: scan.append(0xFF); i += 2; continue
        if 0xD0 <= nb <= 0xD7: rst.append(len(scan)); i += 2; continue
        break
    scan.append(b); i += 1


class Bits:
    def __init__(s, buf): s.buf, s.p, s.acc, s.n = buf, 0, 0, 0
    def bit(s):
        if s.n == 0:
            s.acc = s.buf[s.p] if s.p < len(s.buf) else 0xFF; s.p += 1; s.n = 8
        s.n -= 1
        return (s.acc >> s.n) & 1
    def bits(s, k):
        v = 0
        for _ in range(k): v = (v << 1) | s.bit()
        return v
    def huff(s, t):
        code = 0
        for l in range(1, 17):
            code = (code << 1) | s.bit()
            if (l, code) in t: return t[(l, code)]
        raise ValueError('bad code')
    def align(s): s.n = 0


def ext(v, k):
    return v - (1 << k) + 1 if k and v < (1 << (k - 1)) else v


hmax, vmax = max(c['h'] for c in comps), max(c['v'] for c in comps)
mcux, mcuy = (w + 8 * hmax - 1) // (8 * hmax), (h + 8 * vmax - 1) // (8 * vmax)
for c in comps:
    c['pw'], c['ph'] = mcux * c['h'] * 8, mcuy * c['v'] * 8
    c['pix'] = [0.0] * (c['pw'] * c['ph'])
    c['pred'] = 0
bs = Bits(scan)
nmcu = 0
for my in range(mcuy):
    for mx in range(mcux):
        if dri and nmcu and nmcu % dri == 0:
            bs.align()
            for c in comps: c['pred'] = 0
        nmcu += 1
        for c in comps:
            q = qt[c['tq']]
            for by in range(c['v']):
                for bx in range(c['h']):
                    coef = [0] * 64
                    t = bs.huff(ht[(0, c['td'])])
                    c['pred'] += ext(bs.bits(t), t)
                    coef[0] = c['pred'] * q[0]
                    k = 1
                    while k < 64:
                        rs = bs.huff(ht[(1, c['ta'])])
                        r, s = rs >> 4, rs & 15
                        if s == 0:
                            if r == 15: k += 16; continue
                            break
                        k += r
                        coef[ZZ[k]] = ext(bs.bits(s), s) * q[k]
                        k += 1
                    # separable float IDCT
                    tmp = [0.0] * 64
                    for y in range(8):
                        row = coef[8 * y:8 * y + 8]
                        for x in range(8):
                            cx = C[x]
                            tmp[8 * y + x] = sum(cx[u] * row[u] for u in range(8) if row[u])
                    ox, oy = (mx * c['h'] + bx) * 8, (my * c['v'] + by) * 8
                    for x in range(8):
                        col = [tmp[8 * v + x] for v in range(8)]
                        for y in range(8):
                            cy = C[y]
                            c['pix'][(oy + y) * c['pw'] + ox + x] = sum(cy[v] * col[v] for v in range(8)) + 128

def clamp(v):
    v = int(math.floor(v + 0.5))
    return 0 if v < 0 else 255 if v > 255 else v

out = bytearray(w * h * 3)
Y = comps[0]
for y in range(h):
    for x in range(w):
        yy = Y['pix'][(y * Y['v'] // vmax) * Y['pw'] + x * Y['h'] // hmax]
        if len(comps) == 1:
            r = g = b = yy
        else:
            cb = comps[1]['pix'][(y * comps[1]['v'] // vmax) * comps[1]['pw'] + x * comps[1]['h'] // hmax] - 128
            cr = comps[2]['pix'][(y * comps[2]['v'] // vmax) * comps[2]['pw'] + x * comps[2]['h'] // hmax] - 128
            r, g, b = yy + 1.402 * cr, yy - 0.344136 * cb - 0.714136 * cr, yy + 1.772 * cb
        o = 3 * (y * w + x)
        out[o], out[o + 1], out[o + 2] = clamp(b), clamp(g), clamp(r)
open(sys.argv[2], 'wb').write(out)
