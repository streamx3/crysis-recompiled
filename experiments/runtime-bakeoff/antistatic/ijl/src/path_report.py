#!/usr/bin/env python3
"""path_report.py GEN DLL FUNCLOG: for the translated functions that ran (FUNCLOG from the diagnostic
build), how many of their instructions are MMX (mm registers), SSE (xmm registers) or x87; and the same
totals for the functions that did not run. Reads only."""
import sys, collections, pefile, capstone
gen, dll, flog = sys.argv[1:4]
pe = pefile.PE(dll); b = pe.OPTIONAL_HEADER.ImageBase; img = pe.get_memory_mapped_image()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
ran = {}
for l in open(flog):
    n, c = l.split()
    if n.startswith('F_') and len(n) == 10:
        ran[int(n[2:], 16)] = int(c)
def kinds(addrs):
    k = collections.Counter()
    for a in addrs:
        i = next(md.disasm(img[a-b:a-b+16], a), None)
        if not i: continue
        s = i.op_str
        if 'xmm' in s: k['sse'] += 1
        elif 'mm' in s or i.mnemonic == 'emms': k['mmx'] += 1
        elif i.mnemonic.startswith('f'): k['x87'] += 1
        k['all'] += 1
    return k
tot_run, tot_not = collections.Counter(), collections.Counter()
rows = []
for l in open(gen + '/insns.txt'):
    p = [int(x, 16) for x in l.split()]
    if p[0] < b: continue
    k = kinds(p[1:])
    if p[0] in ran:
        tot_run += k
        if k['mmx'] or k['sse']: rows.append((p[0], ran[p[0]], k))
    else:
        tot_not += k
print('functions that ran: %d; instructions in them: %s' % (len(ran), dict(tot_run)))
print('functions that did not run: instructions in them: %s' % dict(tot_not))
print('ran, with MMX/SSE instructions (address, calls, mmx, sse, all):')
for a, c, k in sorted(rows):
    print('  %08x %6d mmx=%d sse=%d all=%d' % (a, c, k['mmx'], k['sse'], k['all']))
