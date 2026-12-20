#!/usr/bin/env python3
"""gen_config.py DLL OUT.py [EXTRA_ENTRIES_FILE]: writes the AntiStatic build config for driver.exe + msvcr80.dll.
CODE_PATCHES: every GCC alignment-padding form `2e 8d b4 26 00 00 00 00` / `2e 8d 74 26 00`
(`lea esi, cs:[esi+eiz]`, a no-op) in executable sections becomes the same-length multi-byte NOP
(`0f 1f 84 00 00 00 00 00` / `0f 1f 44 00 00`). Why: discover.is_weird flags any memory operand with a
cs: segment, so a pointer-found candidate function that falls through such padding is rejected
(115 rejections in the first run). Byte-pattern match (a later decode check confirms each is an
instruction start in a translated function where possible). Writes addresses and byte strings only."""
import sys, os, hashlib, pefile
dll, out = sys.argv[1:3]
extra = []
if len(sys.argv) > 3:
    extra = [int(l.split()[0], 16) for l in open(sys.argv[3]) if l.strip() and not l.startswith('#')]
pe = pefile.PE(dll); b = pe.OPTIONAL_HEADER.ImageBase; img = pe.get_memory_mapped_image()
FORMS = {bytes.fromhex('2e8db42600000000'): '0f1f840000000000', bytes.fromhex('2e8d742600'): '0f1f440000'}
patches = {}
if os.environ.get('NO_PAD_PATCHES') == '1':
    FORMS = {}                          # (experiment: the config without the padding patches)
for sec in pe.sections:
    if not sec.Characteristics & 0x20000000: continue
    lo = sec.VirtualAddress; data = img[lo:lo + sec.Misc_VirtualSize]
    for pat, rep in FORMS.items():
        i = 0
        while (i := data.find(pat, i)) >= 0:
            patches[b + lo + i] = (pat.hex(), rep); i += len(pat)
sha = lambda p: hashlib.sha256(open(p, 'rb').read()).hexdigest()
import os
exe = os.path.join(os.path.dirname(dll), 'driver.exe')
with open(out, 'w') as f:
    f.write('"""Build config (AntiStatic recomp.py) for the msvcr80 bake-off test, written by src/gen_config.py.\n'
            'driver.exe: placeholder program (src/mkexe.py), entry hooked by the harness. msvcr80.dll: Wine LGPL build (mingw)."""\n')
    f.write("NAME = 'msvcr80-wine-bakeoff'\n")
    f.write("MODULES = [\n    dict(file='driver.exe', sha256='%s'),\n    dict(file='msvcr80.dll', sha256='%s', load='start'),\n]\n" % (sha(exe), sha(dll)))
    f.write('EXTRA_ENTRIES = [%s]\n' % ', '.join('0x%08x' % a for a in sorted(set(extra))))
    f.write("NOT_ENTRIES = []\nJUMP_TABLES = {}\n")
    f.write("NORETURN_IMPORTS = ['ExitProcess', 'ExitThread', 'TerminateProcess', 'RtlExitUserProcess', 'RtlRaiseStatus']\n")
    f.write("HOOKS = {0x401000: 'harness'}\n")
    f.write('CODE_PATCHES = {\n')
    for a in sorted(patches): f.write("    0x%08x: ('%s', '%s'),\n" % (a, *patches[a]))
    f.write('}\n')
print('%d code patches' % len(patches))
