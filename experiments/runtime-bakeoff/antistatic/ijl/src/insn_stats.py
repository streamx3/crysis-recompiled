#!/usr/bin/env python3
"""insn_stats.py GEN_DIR DLL: mnemonic histogram of the instructions the translator decoded
(gen/insns.txt), with MMX/SSE/cpuid called out. Reads only."""
import sys, collections, pefile, capstone
gen, dll = sys.argv[1:3]
pe = pefile.PE(dll); base = pe.OPTIONAL_HEADER.ImageBase; img = pe.get_memory_mapped_image()
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
cnt = collections.Counter(); where = collections.defaultdict(list)
for line in open(gen + '/insns.txt'):
    parts = line.split()
    if int(parts[0], 16) < base: continue
    for a in parts[1:]:
        a = int(a, 16)
        i = next(md.disasm(img[a - base:a - base + 16], a), None)
        if i is None: cnt['<undecodable>'] += 1; continue
        cnt[i.mnemonic] += 1; where[i.mnemonic].append(a)
mmx = {k: v for k, v in cnt.items() if any(r in k for r in ('q', 'emms', 'pmull', 'pmadd', 'pack', 'punpck', 'psra', 'psrl', 'psll', 'padd', 'psub', 'pand', 'por', 'pxor', 'movd'))}
print('total decoded', sum(cnt.values()), 'distinct', len(cnt))
for k in ('cpuid', 'rdtsc', 'emms', 'movq', 'movd', 'pmaddwd', 'ldmxcsr', 'stmxcsr', 'movaps', 'movups', 'mulps', 'fxsave'):
    print('%-10s %6d %s' % (k, cnt.get(k, 0), ' '.join('%08x' % a for a in where.get(k, [])[:8])))
print('all mnemonics:', ' '.join('%s:%d' % kv for kv in sorted(cnt.items(), key=lambda kv: -kv[1])))
