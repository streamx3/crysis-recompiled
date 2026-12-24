#!/usr/bin/env python3
"""check_modules.py CONFIG DIR: compare the SHA-256 of every module listed in the build config (MODULES, file and
sha256) with the file of that name in DIR. Prints one line per module and exits 1 on any missing file or
mismatch. The config is a Python file and is run as one (it is ours: config/server17.py, or the client's src/client27.py)."""
import hashlib
import os
import runpy
import sys


def main():
    cfg = runpy.run_path(sys.argv[1])
    d = sys.argv[2]
    bad = 0
    for m in cfg['MODULES']:
        p = os.path.join(d, m['file'])
        try:
            h = hashlib.sha256(open(p, 'rb').read()).hexdigest()
        except OSError:
            h = 'missing'
        ok = h == m['sha256']
        bad += not ok
        print('%-26s %s %s' % (m['file'], h, 'ok' if ok else 'MISMATCH (expected %s)' % m['sha256']))
    print('modules: %d, %s' % (len(cfg['MODULES']), 'all sha256 match' if not bad else '%d MISMATCH' % bad))
    sys.exit(1 if bad else 0)


main()
