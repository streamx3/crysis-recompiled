#!/usr/bin/env python3
"""Copy lifted units, turning each silent `; /* UNIMPLEMENTED: <insn> */ /* 0xVA: ... */`
marker into a call that records the hit at run time (recomp_unimpl_hit, defined in
the host). Nothing else changes. Also writes unimpl_sites.tsv (va, mnemonic).

usage: instrument_unimpl.py <gen_dir> <out_dir>
"""
import os, re, sys, glob, shutil

gen, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
pat = re.compile(r'^(\s*); /\* UNIMPLEMENTED: ([a-z0-9]+)([^*]*)\*/ /\* (0x[0-9A-F]{8}):')
sites = []
for f in sorted(glob.glob(os.path.join(gen, 'recomp_0*.c'))):
    lines = open(f).read().split('\n')
    for i, l in enumerate(lines):
        if 'UNIMPLEMENTED' not in l:
            continue
        m = pat.match(l)
        if not m:
            sys.exit('unrecognised marker in %s:%d: %s' % (f, i + 1, l))
        ind, mn, _, va = m.groups()
        sites.append((va, mn))
        lines[i] = '%srecomp_unimpl_hit(%su, "%s"); %s' % (ind, va, mn, l[len(ind):])
    src = '\n'.join(lines)
    src = src.replace('#include "recomp_funcs.h"\n',
                      '#include "recomp_funcs.h"\nvoid recomp_unimpl_hit(uint32_t va, const char *mn);\n', 1)
    open(os.path.join(out, os.path.basename(f)), 'w').write(src)
for n in ('recomp_funcs.h', 'recomp_dispatch.c'):
    shutil.copy(os.path.join(gen, n), os.path.join(out, n))
with open(os.path.join(out, 'unimpl_sites.tsv'), 'w') as f:
    for va, mn in sites:
        f.write('%s\t%s\n' % (va, mn))
print('instrumented %d UNIMPLEMENTED sites' % len(sites))
