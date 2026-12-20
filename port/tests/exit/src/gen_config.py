#!/usr/bin/env python3
"""gen_config.py GAME_DIR OUT.py: the toolkit build config of the exit-test guest: exit_test.exe and its
DLLs. dll_l (loaded with LoadLibrary) is listed first among the DLLs on purpose: the order of DllMain
calls must follow the order the DLLs were started in, not the order of this table."""
import sys, os, hashlib
g, out = sys.argv[1:3]
def sha(f): return hashlib.sha256(open(os.path.join(g, f), 'rb').read()).hexdigest()
mods = [('exit_test.exe', None), ('dll_l.dll', 'lib'), ('dll_a.dll', 'start'), ('dll_b.dll', 'start'),
        ('dll_n.dll', 'start'), ('dll_t.dll', 'start'), ('dll_d.dll', 'start')]
lines = []
for f, load in mods:
    lines.append("    dict(file=%r, sha256=%r%s)," % (f, sha(f), ", load=%r" % load if load else ''))
open(out, 'w').write('''"""Build config of the exit tests' guest (written by tests/exit/src/gen_config.py)."""
NAME = 'exit-tests'
MODULES = [
%s
]
EXTRA_ENTRIES = []
NOT_ENTRIES = []
JUMP_TABLES = {}
NORETURN_IMPORTS = ['ExitProcess', 'ExitThread', 'TerminateProcess']
''' % '\n'.join(lines))
