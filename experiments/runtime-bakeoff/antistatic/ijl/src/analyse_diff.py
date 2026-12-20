#!/usr/bin/env python3
"""analyse_diff.py OUT.bgr REF.bgr W H HS VS: splits the difference between two BGR decodes into luma
and chroma parts (JFIF YCbCr), and compares chroma averaged over HSxVS blocks (the subsampling cell):
a pure chroma-upsampling difference (box vs triangle filter) leaves luma and the block means nearly equal."""
import sys
from PIL import Image
o, r, w, h, hs, vs = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5]), int(sys.argv[6])
def ycc(path):
    b = open(path, 'rb').read()
    im = Image.frombytes('RGB', (w, h), b, 'raw', 'BGR')
    return [list(c.getdata()) for c in im.convert('YCbCr').split()]
O, R = ycc(o), ycc(r)
for k, nm in enumerate('Y Cb Cr'.split()):
    d = [abs(a - b) for a, b in zip(O[k], R[k])]
    print('%-3s mean %.3f max %d   pixels >8: %d' % (nm, sum(d) / len(d), max(d), sum(x > 8 for x in d)))
for k, nm in ((1, 'Cb'), (2, 'Cr')):
    tot = mx = n = 0
    for by in range(0, h - vs + 1, vs):
        for bx in range(0, w - hs + 1, hs):
            so = sr = 0
            for y in range(by, by + vs):
                for x in range(bx, bx + hs):
                    so += O[k][y * w + x]; sr += R[k][y * w + x]
            dd = abs(so - sr) / (hs * vs); tot += dd; mx = max(mx, dd); n += 1
    print('%s block-mean diff: mean %.3f max %.1f' % (nm, tot / n, mx))
