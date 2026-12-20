#!/usr/bin/env python3
"""game_crt_imports.py BIN32 CRT_DLL: every msvcr80.dll import of the PE files in BIN32, and whether the
lifted CRT exports that name (and whether the export is data: outside executable sections). Reads only;
prints a summary and writes nothing but stdout (names only, no game code)."""
import sys, os, pefile
bdir, crt = sys.argv[1:3]
c = pefile.PE(crt)
ex = {}
for e in c.DIRECTORY_ENTRY_EXPORT.symbols:
    if e.name:
        s = c.get_section_by_rva(e.address)
        ex[e.name.decode()] = 'code' if s and s.Characteristics & 0x20000000 else 'data/forward'
imps = {}
for f in sorted(os.listdir(bdir)):
    if not f.lower().endswith(('.exe', '.dll')): continue
    try: pe = pefile.PE(os.path.join(bdir, f), fast_load=True); pe.parse_data_directories(directories=[1])
    except Exception: continue
    for d in getattr(pe, 'DIRECTORY_ENTRY_IMPORT', []):
        if d.dll.decode().lower() == 'msvcr80.dll':
            for i in d.imports:
                imps.setdefault(i.name.decode() if i.name else '#%d' % i.ordinal, set()).add(f)
missing = sorted(n for n in imps if n not in ex)
print('distinct msvcr80 imports: %d; exported by the Wine msvcr80: %d; missing: %d' % (len(imps), len(imps) - len(missing), len(missing)))
for n in missing: print('MISSING', n, ','.join(sorted(imps[n])))
for n in sorted(imps):
    if n in ex and ex[n] != 'code': print('DATA', n, len(imps[n]), 'modules')
