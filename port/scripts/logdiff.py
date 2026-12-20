#!/usr/bin/env python3
"""logdiff.py NATIVE_LOG WINE_LOG [ROOT ...]: unified diff of two Server.logs (Wine/Proton first, native second)
after removing what is expected to differ: times and dates, [net hh:mm:ss] stamps, loading-time figures, and
the game folder as the engine prints it. Each ROOT is a literal folder string to replace by 'ROOT' (for
example the Proton path 'Z:\\path\\to\\crysis-work\\game'); the native build's virtual root 'C:\\Crysis' is
always replaced."""
import difflib
import re
import sys


def norm(path, roots):
    out = []
    for line in open(path, encoding='utf-8', errors='replace'):
        line = line.rstrip('\r\n')
        line = re.sub(r'\[net \d\d:\d\d:\d\d\.\d+\]', '[net T]', line)
        line = re.sub(r'Date\(.*?\) Time\(.*?\)', 'Date(D) Time(T)', line)
        line = re.sub(r'\b\d\d:\d\d:\d\d\b', 'T', line)
        line = re.sub(r'\d+/\d+/\d+', 'D', line)
        line = re.sub(r'(Sunday|Monday|Tuesday|Wednesday|Thursday|Friday|Saturday), \w+ \d+, \d+', 'DATE', line)
        line = re.sub(r'loading time: [\d.]+ seconds', 'loading time: N seconds', line)
        for r in roots:
            line = line.replace(r, 'ROOT')
        out.append(line)
    return out


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    roots = sys.argv[3:] + ['C:\\Crysis']
    a, b = norm(sys.argv[2], roots), norm(sys.argv[1], roots)
    for line in difflib.unified_diff(a, b, 'wine/Server.log', 'native/Server.log', lineterm='', n=0):
        print(line)


main()
