#!/usr/bin/env python3
"""gen_config.py GAME_DIR OUT.py: the toolkit build config of the sound2 DirectSound guest test (dstest.exe only)."""
import sys, os, hashlib
g, out = sys.argv[1:3]
sha = hashlib.sha256(open(os.path.join(g, 'dstest.exe'), 'rb').read()).hexdigest()
open(out, 'w').write('''"""Build config of the sound2 DirectSound guest test (written by tests/ds/src/gen_config.py)."""
NAME = 'sound2-dstest'
MODULES = [
    dict(file='dstest.exe', sha256=%r),
]
EXTRA_ENTRIES = []
NOT_ENTRIES = []
JUMP_TABLES = {}
NORETURN_IMPORTS = ['ExitProcess', 'ExitThread', 'TerminateProcess', 'RtlExitUserProcess']
''' % sha)
