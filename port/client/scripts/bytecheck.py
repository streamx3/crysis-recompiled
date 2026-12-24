#!/usr/bin/env python3
"""bytecheck.py BIN32 D3DX_DLL: every module this build translated (build/modules) against its source: BIN32 (your
game's Bin32) for the game's files, D3DX_DLL (the d3dx9_34.dll you took out of Microsoft's package) for d3dx9_34.dll,
$CRYSIS_CRT for Wine's msvcr80/msvcp80. Differing bytes are explained by the launcher's patch rows
(launcher/patches-6156-x86-client.tsv: rva, length, old_sha256, new_hex) or lie in the .reloc section (the
neutralised relocation entries); anything else is 'unexplained'. Then the hooks per module from build/gen/table.c
(the game's own modules must have 0). Static, reads only. Needs pefile.
Work result (2026-12-21): 27 modules, differing 948 = rows 913 + .reloc 35 + unexplained 0; hooks msvcr80.dll 1."""
import csv, hashlib, os, sys, pefile
G = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN32, D3DX = sys.argv[1], sys.argv[2]
CRT = os.environ.get('CRYSIS_CRT', '')
rows = list(csv.DictReader(open(G + '/launcher/patches-6156-x86-client.tsv'), delimiter='\t'))
tot = {'diff': 0, 'rows': 0, 'reloc': 0, 'unexpl': 0}
for f in sorted(os.listdir(G + '/build/modules')):
    src = D3DX if f == 'd3dx9_34.dll' else os.path.join(BIN32, f)
    if not os.path.exists(src): src = os.path.join(CRT, f); print(f, 'not a game file: compared with', src)
    a = open(src, 'rb').read(); b = open(G + '/build/modules/' + f, 'rb').read()
    if len(a) != len(b): print(f, 'SIZE DIFFERS'); continue
    diff = [i for i in range(len(a)) if a[i] != b[i]]
    pe = pefile.PE(data=a, fast_load=True)
    expl = set(); bad_old = 0
    for r in rows:
        if r['module'].lower() != f.lower(): continue
        off = pe.get_offset_from_rva(int(r['rva'], 16)); n = int(r['length'])
        if hashlib.sha256(a[off:off + n]).hexdigest() != r['old_sha256'] or b[off:off + n].hex() != r['new_hex']: bad_old += 1
        expl.update(range(off, off + n))
    rel = [s for s in pe.sections if s.Name.rstrip(b'\0') == b'.reloc']
    rr = range(rel[0].PointerToRawData, rel[0].PointerToRawData + rel[0].SizeOfRawData) if rel else range(0)
    nr = sum(1 for i in diff if i in expl); nrel = sum(1 for i in diff if i not in expl and i in rr)
    un = len(diff) - nr - nrel
    for k, v in (('diff', len(diff)), ('rows', nr), ('reloc', nrel), ('unexpl', un)): tot[k] += v
    if diff or bad_old: print('%-22s differing %5d = rows %5d + .reloc %3d + unexplained %d%s' % (f, len(diff), nr, nrel, un, ' ROW BYTES MISMATCH %d' % bad_old if bad_old else ''))
print('all %d modules: differing %d = rows %d + .reloc %d + unexplained %d' % (len(os.listdir(G + '/build/modules')), tot['diff'], tot['rows'], tot['reloc'], tot['unexpl']))
# hooks per module: the build config's HOOKS become gen/table.c's hooked_table. A hook replaces or wraps
# a translated function at run time, so it is counted here beside the bytes: the game's own modules must have 0. (Since
# exitfix the build has ONE hook, in Wine's msvcr80, the stand-in C runtime: its __dllonexit, runtime/win32/crt_onexit.c.)
import re
cfg = {}; exec(open(G + '/src/client27.py').read(), cfg)
place = []
for d in cfg['MODULES']:
    pe = pefile.PE(G + '/build/modules/' + d['file'], fast_load=True)
    base = d.get('base', pe.OPTIONAL_HEADER.ImageBase); place.append((d['file'], base, base + pe.OPTIONAL_HEADER.SizeOfImage))
tab = open(G + '/build/gen/table.c').read()
body = tab[tab.index('hooked_table[] = {'):tab.index('hooked_count')]
hooks = [int(a, 16) for a in re.findall(r'\{0x([0-9a-f]+)u, F_', body)]
count = re.search(r'hooked_count = (\d+);', tab).group(1)
per = {f: [] for f, _, _ in place}
for a in hooks:
    per[next(f for f, lo, hi in place if lo <= a < hi)].append(a)
print('hooks (gen/table.c hooked_count = %s): %s' % (count, ', '.join('%s %d (%s)' % (f, len(v), ' '.join('%08x' % a for a in v)) for f, v in per.items() if v) or 'none'))
game = [f for f, v in per.items() if v and f.lower() not in ('msvcr80.dll', 'msvcp80.dll', 'd3dx9_34.dll')]
print('hooks in the game\'s own modules: %d%s' % (sum(len(per[f]) for f in game), (' (' + ', '.join(game) + ')') if game else ''))
