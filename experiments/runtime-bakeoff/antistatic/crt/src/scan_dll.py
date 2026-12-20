#!/usr/bin/env python3
"""scan_dll.py DLL [addr...]: (1) for each addr, the export(s) at or just below it; (2) count of GCC
padding forms `cs: lea esi,[esi+eiz]` / `cs: nop` byte patterns in executable sections. Reads only."""
import sys, pefile, capstone
pe = pefile.PE(sys.argv[1]); b = pe.OPTIONAL_HEADER.ImageBase; img = pe.get_memory_mapped_image()
ex = sorted((b + e.address, (e.name or b'#%d' % e.ordinal).decode()) for e in pe.DIRECTORY_ENTRY_EXPORT.symbols)
import bisect
for s in sys.argv[2:]:
    a = int(s, 16); k = bisect.bisect_right([x[0] for x in ex], a) - 1
    near = [n for x, n in ex if x == ex[k][0]]
    print('%08x: in/after export %s @%08x (+%x)' % (a, ','.join(near[:4]), ex[k][0], a - ex[k][0]))
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
from collections import Counter
cnt = Counter()
for sec in pe.sections:
    if not sec.Characteristics & 0x20000000: continue
    lo = sec.VirtualAddress; data = img[lo:lo + sec.Misc_VirtualSize]
    i = 0
    while True:
        i = data.find(b'\x2e\x8d', i)
        if i < 0: break
        ins = next(md.disasm(data[i:i+16], b + lo + i), None)
        if ins and ins.mnemonic == 'lea': cnt[ins.bytes.hex() + ' ' + ins.op_str] += 1
        i += 1
for k, v in cnt.most_common(): print(v, k)
