#!/usr/bin/env python3
"""gen_config.py GAME_DIR OUT.py: the toolkit build config of the client-runtime tests' guest: crt.exe, its DLL
crt_d.dll and Wine's msvcr80.dll (placed at 0x11000000 as in the server's build)."""
import sys, os, hashlib
g, out = sys.argv[1:3]
def sha(f): return hashlib.sha256(open(os.path.join(g, f), 'rb').read()).hexdigest()
mods = [('crt.exe', ''), ('msvcr80.dll', ", base=0x11000000, load='start'"), ('crt_d.dll', ", load='start'")]
lines = ["    dict(file=%r, sha256=%r%s)," % (f, sha(f), extra) for f, extra in mods]
open(out, 'w').write('''"""Build config of the client-runtime tests' guest (written by tests/rt/src/gen_config.py)."""
NAME = 'client-runtime-tests'
MODULES = [
%s
]
EXTRA_ENTRIES = []
NOT_ENTRIES = []
JUMP_TABLES = {}
NORETURN_IMPORTS = ['ExitProcess', 'ExitThread', 'TerminateProcess', 'exit', '_exit', 'abort',
                    '_CxxThrowException', 'RtlExitUserProcess', 'RtlRaiseStatus']
''' % '\n'.join(lines))
