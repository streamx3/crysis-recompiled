#!/usr/bin/env python3
"""find_regjumps.py GEN DLL: every `jmp reg` among the translated instructions, with the 4 before it
and, when one is `mov reg, [disp + idx*4]`, the table's entries. Reads only."""
import sys, struct, pefile, capstone
gen, dll = sys.argv[1:3]
pe = pefile.PE(dll); b = pe.OPTIONAL_HEADER.ImageBase; img = pe.get_memory_mapped_image()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail = True
for line in open(gen + '/insns.txt'):
    p = [int(x, 16) for x in line.split()]
    if p[0] < b: continue
    addrs = p[1:]
    ins = {a: next(md.disasm(img[a-b:a-b+16], a)) for a in addrs}
    for k, a in enumerate(addrs):
        i = ins[a]
        if i.mnemonic == 'jmp' and i.operands[0].type == capstone.x86.X86_OP_REG:
            print('func %08x: jmp %s at %08x' % (p[0], i.op_str, a))
            for q in addrs[max(0, k-4):k]:
                j = ins[q]; print('    %08x %s %s' % (q, j.mnemonic, j.op_str))
                if j.mnemonic == 'mov' and len(j.operands) == 2 and j.operands[1].type == capstone.x86.X86_OP_MEM and j.operands[1].mem.scale == 4:
                    t = j.operands[1].mem.disp & 0xffffffff
                    ents = []
                    for n in range(64):
                        if not (b <= t + 4*n < b + len(img)): break
                        v = struct.unpack_from('<I', img, t + 4*n - b)[0]
                        if not (b + 0x1000 <= v < b + 0x4f000): break
                        ents.append(v)
                    print('      table %08x: %d code entries: %s' % (t, len(ents), ' '.join('%08x' % v for v in ents)))
