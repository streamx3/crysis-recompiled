#!/usr/bin/env python3
"""make_test_jpegs.py OUT_DIR [EXTRA.jpg [NAME]]

Writes the synthetic test JPEGs of the runtime bake-off (docs/experiments/2026-12-runtime-bakeoff.md)
and a reference decode of each, made with PIL:

  t1_640x480_420_q85.jpg    640x480,   4:2:0, quality 85
  t2_320x240_444_q95.jpg    320x240,   4:4:4, quality 95
  t3_123x77_422_q60.jpg     123x77,    4:2:2, quality 60
  t4_256x256_gray_q80.jpg   256x256,   grayscale, quality 80
  t5_1024x768_420_q75.jpg   1024x768,  4:2:0, quality 75

All are baseline (not progressive), not optimised. The pictures are our own: a gradient, 40 random
rectangles and ellipses (random.seed(20261220), drawn in the order above) and a text label.

EXTRA.jpg (optional) is copied in unchanged, under NAME (default "g1_" + its file name). The bake-off
used the 128x128 dialog logo JPEG from the game's Bin32 folder this way; it is your own file and is
not part of this repository.

For each JPEG, <name>.ref.bgr is PIL's decode converted to RGB and written as raw BGR, top-down,
no padding. MANIFEST.tsv lists file, width, height, mode, bytes, sha256, ref file, ref sha256,
sorted by file name.

Needs: Pillow. The bake-off files were made with Pillow 10.2.0; another Pillow or libjpeg version
may write different bytes (compare the sha256 column with the table in the README of
experiments/runtime-bakeoff/).
"""
import hashlib
import os
import random
import shutil
import sys

from PIL import Image, ImageDraw


def scene(w, h, mode='RGB'):
    im = Image.new('RGB', (w, h))
    px = im.load()
    for y in range(h):
        for x in range(w):
            px[x, y] = ((x * 255) // max(1, w - 1), (y * 255) // max(1, h - 1), ((x + y) * 7) % 256)
    d = ImageDraw.Draw(im)
    for i in range(40):
        x0, y0 = random.randrange(w), random.randrange(h)
        x1, y1 = x0 + random.randrange(1, max(2, w // 3)), y0 + random.randrange(1, max(2, h // 3))
        c = tuple(random.randrange(256) for _ in range(3))
        (d.ellipse if i % 2 else d.rectangle)([x0, y0, x1, y1], outline=c, fill=c if i % 3 == 0 else None)
    d.text((5, 5), 'crysis-recompiled test', fill=(255, 255, 255))
    return im.convert(mode)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    random.seed(20261220)
    # The scenes share one random sequence: keep this order.
    cases = [
        ('t1_640x480_420_q85.jpg', scene(640, 480), dict(quality=85, subsampling=2)),
        ('t2_320x240_444_q95.jpg', scene(320, 240), dict(quality=95, subsampling=0)),
        ('t3_123x77_422_q60.jpg', scene(123, 77), dict(quality=60, subsampling=1)),
        ('t4_256x256_gray_q80.jpg', scene(256, 256, 'L'), dict(quality=80)),
        ('t5_1024x768_420_q75.jpg', scene(1024, 768), dict(quality=75, subsampling=2)),
    ]
    names = []
    for name, im, kw in cases:
        im.save(os.path.join(out, name), 'JPEG', optimize=False, progressive=False, **kw)
        names.append(name)
    if len(sys.argv) > 2:
        extra = sys.argv[2]
        name = sys.argv[3] if len(sys.argv) > 3 else 'g1_' + os.path.basename(extra)
        shutil.copyfile(extra, os.path.join(out, name))
        names.append(name)
    with open(os.path.join(out, 'MANIFEST.tsv'), 'w') as mf:
        mf.write('file\twidth\theight\tjpeg_mode\tbytes\tsha256\tref_bgr_file\tref_bgr_sha256\n')
        for name in sorted(names):
            path = os.path.join(out, name)
            im = Image.open(path)
            mode = im.mode
            w, h = im.size
            r, g, b = im.convert('RGB').split()
            bgr = Image.merge('RGB', (b, g, r)).tobytes()
            ref = os.path.splitext(name)[0] + '.ref.bgr'
            with open(os.path.join(out, ref), 'wb') as f:
                f.write(bgr)
            with open(path, 'rb') as f:
                sha = hashlib.sha256(f.read()).hexdigest()
            mf.write('%s\t%d\t%d\t%s\t%d\t%s\t%s\t%s\n' % (name, w, h, mode, os.path.getsize(path), sha, ref,
                                                         hashlib.sha256(bgr).hexdigest()))
    with open(os.path.join(out, 'MANIFEST.tsv')) as f:
        print(f.read(), end='')


if __name__ == '__main__':
    main()
