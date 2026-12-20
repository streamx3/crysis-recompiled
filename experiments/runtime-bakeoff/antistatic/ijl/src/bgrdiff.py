#!/usr/bin/env python3
"""bgrdiff.py A.bgr B.bgr: mean and max absolute difference of two raw images of the same size."""
import sys
a, b = open(sys.argv[1], 'rb').read(), open(sys.argv[2], 'rb').read()
assert len(a) == len(b), (len(a), len(b))
d = [abs(x - y) for x, y in zip(a, b)]
print('mean_abs_diff=%.4f max_abs_diff=%d bytes>8: %d' % (sum(d) / len(d), max(d), sum(x > 8 for x in d)))
