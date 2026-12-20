#!/usr/bin/env python3
"""regjump_targets.py DLL GEN: the targets of ijl15.dll's register jumps (three bounded jump tables
read into a register, and one jump ladder of 8-byte slots) that are not translated functions yet: AntiStatic translates `jmp reg` (other than a copy run) as an indirect tail call, so each
target must be a function (EXTRA_ENTRIES). Reads only; prints a Python list."""
import sys, struct, pefile
dll, gen = sys.argv[1:3]
pe = pefile.PE(dll); b = pe.OPTIONAL_HEADER.ImageBase; img = pe.get_memory_mapped_image()
u32 = lambda a: struct.unpack_from('<I', img, a - b)[0]
known = set(int(l.split()[0], 16) for l in open(gen + '/insns.txt'))
tables = [(0x600571a0, 0x100 + 1), (0x600577c0, 0x65 + 1), (0x60057f58, 7 + 1)]   # (table address, entries = bound + 1)
targets = set()
for t, n in tables:
    targets |= set(u32(t + 4 * k) for k in range(n))
lad = 0x6002d1c7
k = 0
while img[lad + 8 * k - b] == 0xe9 and bytes(img[lad + 8 * k + 5 - b:lad + 8 * k + 8 - b]) == b'\x90' * 3:
    targets.add(lad + 8 * k); k += 1
print('# %d table targets + %d ladder slots; %d already functions' % (len(targets) - k, k, len(targets & known)), file=sys.stderr)
print('[' + ', '.join('0x%08x' % a for a in sorted(targets - known)) + ']')
