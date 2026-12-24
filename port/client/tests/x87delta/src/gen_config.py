#!/usr/bin/env python3
"""gen_config.py GAME_DIR OUT.py: the toolkit build config of the x87 effect test's guest (port/client/deathfix/tests/x87delta):
xd.exe and Wine's msvcr80.dll at 0x11000000, with the client's HOOKS entry for msvcr80's __dllonexit (as src/client27.py)."""
import sys, os, hashlib
sys.path.insert(0, os.environ.get('SBX_PYTHONPATH', '') or os.path.join(os.environ.get('CRYSIS_WORK', ''), 'pylib'))
import pefile
g, out = sys.argv[1:3]
def sha(f): return hashlib.sha256(open(os.path.join(g, f), 'rb').read()).hexdigest()
mods = [('xd.exe', ''), ('msvcr80.dll', ", base=0x11000000, load='start'")]
lines = ["    dict(file=%r, sha256=%r%s)," % (f, sha(f), extra) for f, extra in mods]
pe = pefile.PE(os.path.join(g, 'msvcr80.dll'))
rva = [e.address for e in pe.DIRECTORY_ENTRY_EXPORT.symbols if e.name == b'__dllonexit'][0]
hooks = "HOOKS = {0x%08x: 'crt_dllonexit'}\n" % (0x11000000 + rva)
open(out, 'w').write('''"""Build config of the x87 effect test's guest (written by tests/x87delta/src/gen_config.py)."""
NAME = 'deathfix-x87delta-tests'
MODULES = [
%s
]
EXTRA_ENTRIES = []
NOT_ENTRIES = []
JUMP_TABLES = {}
NORETURN_IMPORTS = ['ExitProcess', 'ExitThread', 'TerminateProcess', 'exit', '_exit', 'abort',
                    '_CxxThrowException', 'RtlExitUserProcess', 'RtlRaiseStatus']
%s''' % ('\n'.join(lines), hooks))
