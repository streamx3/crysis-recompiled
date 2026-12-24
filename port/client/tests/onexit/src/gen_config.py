#!/usr/bin/env python3
"""gen_config.py GAME_DIR OUT.py [hook]: the toolkit build config of the __dllonexit tests' guest (port/client/exitfix/
tests/onexit): oe.exe, its DLL oe_d.dll and Wine's msvcr80.dll at 0x11000000 (as in the client and server builds).
With 'hook': HOOKS names msvcr80's __dllonexit export (found in the DLL's export table) as 'crt_dllonexit', the
same entry the client's build config has (src/client27.py)."""
import sys, os, hashlib
sys.path.insert(0, os.environ.get('SBX_PYTHONPATH', '') or os.path.join(os.environ.get('CRYSIS_WORK', ''), 'pylib'))
import pefile
g, out = sys.argv[1:3]
hook = len(sys.argv) > 3 and sys.argv[3] == 'hook'
def sha(f): return hashlib.sha256(open(os.path.join(g, f), 'rb').read()).hexdigest()
mods = [('oe.exe', ''), ('msvcr80.dll', ", base=0x11000000, load='start'"), ('oe_d.dll', ", load='start'")]
lines = ["    dict(file=%r, sha256=%r%s)," % (f, sha(f), extra) for f, extra in mods]
hooks = ''
if hook:
    pe = pefile.PE(os.path.join(g, 'msvcr80.dll'))
    rva = [e.address for e in pe.DIRECTORY_ENTRY_EXPORT.symbols if e.name == b'__dllonexit'][0]
    hooks = "HOOKS = {0x%08x: 'crt_dllonexit'}   # msvcr80.dll!__dllonexit at base 0x11000000\n" % (0x11000000 + rva)
open(out, 'w').write('''"""Build config of the __dllonexit tests' guest (written by tests/onexit/src/gen_config.py)."""
NAME = 'exitfix-onexit-tests'
MODULES = [
%s
]
EXTRA_ENTRIES = []
NOT_ENTRIES = []
JUMP_TABLES = {}
NORETURN_IMPORTS = ['ExitProcess', 'ExitThread', 'TerminateProcess', 'exit', '_exit', 'abort',
                    '_CxxThrowException', 'RtlExitUserProcess', 'RtlRaiseStatus']
%s''' % ('\n'.join(lines), hooks))
