#!/usr/bin/env python3
"""teb_uses.py DLL GEN: for each translated `mov r, fs:[0x18]` (NtCurrentTeb), the next memory
operands based on r (and one level further), counted: which TEB/PEB fields the code touches. Reads only."""
import sys, pefile, capstone
from collections import Counter
pe = pefile.PE(sys.argv[1]); b = pe.OPTIONAL_HEADER.ImageBase; img = pe.get_memory_mapped_image()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail = True
cnt = Counter()
for line in open(sys.argv[2] + '/insns.txt'):
    p = [int(x, 16) for x in line.split()]
    if p[0] < b: continue
    addrs = sorted(p[1:])
    for k, a in enumerate(addrs):
        i = next(md.disasm(img[a-b:a-b+15], a))
        if i.mnemonic == 'mov' and 'fs:[0x18]' in i.op_str:
            reg = i.op_str.split(',')[0]
            regs = {reg: 'TEB'}
            for q in addrs[k+1:k+6]:
                j = next(md.disasm(img[q-b:q-b+15], q))
                for r, what in list(regs.items()):
                    if '[%s + ' % r in j.op_str or '[%s]' % r in j.op_str:
                        off = j.op_str.split('[%s' % r)[1].split(']')[0].replace(' + ', '') or '0'
                        cnt['%s+%s (%s)' % (what, off, j.mnemonic)] += 1
                        if j.mnemonic == 'mov' and j.op_str.split(',')[0] not in regs:
                            regs[j.op_str.split(',')[0]] = '%s+%s' % (what, off)
for k, v in cnt.most_common(): print(v, k)
