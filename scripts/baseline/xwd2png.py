#!/usr/bin/env python3
"""Minimal XWD (ZPixmap, 24/32 bpp, TrueColor) -> PNG converter, stdlib only.
Usage: python3 -I xwd2png.py in.xwd out.png
Prints mean brightness so a caller can tell a black/blank frame from a rendered one.
Called by run-bench.sh for its window captures. Environment: none required."""
import struct, sys, zlib


def main(src, dst):
    d = open(src, 'rb').read()
    hdr = struct.unpack('>25I', d[:100])
    (header_size, version, fmt, depth, width, height, xoff, byte_order,
     unit, bit_order, pad, bpp, bpl, visual_class, red_mask, green_mask,
     blue_mask, bits_per_rgb, cmap_entries, ncolors, ww, wh, wx, wy, bw) = hdr
    if fmt != 2 or bpp not in (24, 32):
        raise SystemExit(f'unsupported xwd: format={fmt} bpp={bpp}')
    off = header_size + ncolors * 12
    px = d[off:off + bpl * height]

    def shift(m):
        s = 0
        while m and not (m & 1):
            m >>= 1; s += 1
        return s
    rs, gs, bs = shift(red_mask), shift(green_mask), shift(blue_mask)
    step = bpp // 8
    endian = '<' if byte_order == 0 else '>'
    rows = []
    total = 0
    for y in range(height):
        row = bytearray(b'\x00')
        base = y * bpl
        for x in range(width):
            p = px[base + x * step: base + x * step + step]
            v = int.from_bytes(p, 'little' if endian == '<' else 'big')
            r = (v & red_mask) >> rs; g = (v & green_mask) >> gs; b = (v & blue_mask) >> bs
            row += bytes((r, g, b))
            total += r + g + b
        rows.append(bytes(row))
    raw = b''.join(rows)

    def chunk(t, data):
        c = struct.pack('>I', len(data)) + t + data
        return c + struct.pack('>I', zlib.crc32(t + data) & 0xffffffff)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b'')
    open(dst, 'wb').write(png)
    print(f'{width}x{height} mean={total / (3 * width * height):.1f}')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
