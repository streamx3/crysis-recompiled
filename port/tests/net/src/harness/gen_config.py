#!/usr/bin/env python3
"""gen_config.py GAME_DIR OUT.py: AntiStatic build config for the network harness: only the placeholder
driver.exe (mkexe.py), entry hooked by the harness."""
import sys, os, hashlib
g, out = sys.argv[1:3]
sha = hashlib.sha256(open(os.path.join(g, 'driver.exe'), 'rb').read()).hexdigest()
open(out, 'w').write('''"""Build config for the AntiStatic network harness (written by src/harness/gen_config.py)."""
NAME = 'net-harness'
MODULES = [dict(file='driver.exe', sha256='%s')]
EXTRA_ENTRIES = []
NOT_ENTRIES = []
JUMP_TABLES = {}
NORETURN_IMPORTS = ['ExitProcess']
HOOKS = {0x401000: 'harness'}
''' % sha)
