#!/usr/bin/env python3
"""peek_chroma.py OUT.bgr REF.bgr W H: prints Cb of both decodes around the largest Cb difference."""
import sys
from PIL import Image
o, r, w, h = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
def cb(path):
    return list(Image.frombytes('RGB', (w, h), open(path, 'rb').read(), 'raw', 'BGR').convert('YCbCr').split()[1].getdata())
O, R = cb(o), cb(r)
i = max(range(len(O)), key=lambda k: abs(O[k] - R[k])); y0, x0 = divmod(i, w)
print('max at x=%d y=%d' % (x0, y0))
for nm, P in (('ours', O), ('ref', R)):
    print(nm)
    for y in range(max(0, y0 - 3), min(h, y0 + 4)):
        print(' '.join('%3d' % P[y * w + x] for x in range(max(0, x0 - 8), min(w, x0 + 9))))
# row/column profile of mean signed diff to spot a shift
import statistics
cols = [statistics.mean(O[y*w+x]-R[y*w+x] for y in range(h)) for x in range(min(w,24))]
print('mean signed diff per column 0..23:', ' '.join('%.1f' % c for c in cols))
