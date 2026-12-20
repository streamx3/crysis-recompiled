#!/usr/bin/env python3
"""regjumps.py GEN DLL: every `jmp reg` / `jmp [mem]` (non-import) among the translated instructions, with
the function holding it and the export nearest below. Reads only."""
import sys, bisect, pefile, capstone
gen, dll = sys.argv[1:3]
pe = pefile.PE(dll); b = pe.OPTIONAL_HEADER.ImageBase; img = pe.get_memory_mapped_image()
ex = sorted((b + e.address, (e.name or b'?').decode()) for e in pe.DIRECTORY_ENTRY_EXPORT.symbols)
ea = [x[0] for x in ex]
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail = True
n = 0
for line in open(gen + '/insns.txt'):
    p = [int(x, 16) for x in line.split()]
    if p[0] < b: continue
    for a in p[1:]:
        i = next(md.disasm(img[a-b:a-b+16], a))
        if i.mnemonic == 'jmp' and i.operands[0].type != capstone.x86.X86_OP_IMM:
            if i.operands[0].type == capstone.x86.X86_OP_MEM and i.operands[0].mem.base == 0 and i.operands[0].mem.index == 0:
                continue                    # jmp [IAT slot]
            k = bisect.bisect_right(ea, p[0]) - 1
            print('%08x in F_%08x (export %s+%x): jmp %s' % (a, p[0], ex[k][1], p[0] - ex[k][0], i.op_str)); n += 1
print('%d indirect jumps' % n)
