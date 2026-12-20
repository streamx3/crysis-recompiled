"""Coverage of the code section by lifted instructions.
Re-decodes every lifted address with capstone, marks its bytes, then classifies the
unreached bytes (relocated dword / int3 padding / nop / zero / other) and runs a
linear-sweep mnemonic census over 'other' runs of 16 bytes or more.
usage: python3 coverage.py <pe> <lifted_addrs.json>
  lifted_addrs.json: written by census.py --addrs-out
Environment: none required. Requires pefile and capstone."""
import sys, json, struct, collections, pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
pe = pefile.PE(sys.argv[1]); addrs = json.load(open(sys.argv[2]))
base = pe.OPTIONAL_HEADER.ImageBase
text = [s for s in pe.sections if s.Name.rstrip(b'\0') == b'.text'][0]
cs = base + text.VirtualAddress; n = text.Misc_VirtualSize
img = pe.get_memory_mapped_image(); code = img[text.VirtualAddress:text.VirtualAddress + n]
md = Cs(CS_ARCH_X86, CS_MODE_32)
cov = bytearray(n)
for a in addrs:
    va = int(a, 16); off = va - cs
    for i in md.disasm(code[off:off + 16], va, 1):
        cov[off:off + i.size] = b'\1' * i.size
relocated = bytearray(n)
# A PE without a relocation directory (for example CrysisHeadlessServer.exe) has no
# DIRECTORY_ENTRY_BASERELOC attribute: treat it as "no relocations".
has_relocs = hasattr(pe, 'DIRECTORY_ENTRY_BASERELOC')
for b in getattr(pe, 'DIRECTORY_ENTRY_BASERELOC', []):
    for e in b.entries:
        if e.type == 3 and text.VirtualAddress <= e.rva < text.VirtualAddress + n:
            o = e.rva - text.VirtualAddress
            relocated[o:o + 4] = b'\1\1\1\1'
covered = sum(cov)
gap = collections.Counter(); runs = []
i = 0
while i < n:
    if cov[i]: i += 1; continue
    j = i
    while j < n and not cov[j]: j += 1
    runs.append((i, j))
    i = j
for i, j in runs:
    for k in range(i, j):
        b = code[k]
        if relocated[k]: gap['relocated_dword_bytes (jump/pointer tables)'] += 1
        elif b == 0xCC: gap['int3_padding_0xCC'] += 1
        elif b == 0x90: gap['nop_0x90'] += 1
        elif b == 0x00: gap['zero'] += 1
        else: gap['other'] += 1
other_runs = [(i, j) for i, j in runs if any(not relocated[k] and code[k] not in (0xCC, 0x90, 0) for k in range(i, j))]
big = sorted(other_runs, key=lambda r: r[0] - r[1])[:15]
# linear-sweep census of "other" gap runs >= 16 bytes, starting at run start
mn = collections.Counter(); sweep_insns = 0
for i, j in other_runs:
    if j - i < 16: continue
    for ins in md.disasm(code[i:j], cs + i):
        mn[ins.mnemonic] += 1; sweep_insns += 1
out = dict(text_bytes=n, has_relocations=has_relocs, lifted_instruction_bytes=covered, pct=round(100*covered/n, 2),
           unreached_bytes=n - covered, unreached_breakdown=dict(gap), unreached_runs=len(runs),
           other_runs=len(other_runs), other_runs_ge16=sum(1 for i,j in other_runs if j-i>=16),
           largest_other_runs=['0x%08X+%d' % (cs + i, j - i) for i, j in big],
           sweep_of_other_runs_ge16_insns=sweep_insns,
           sweep_top_mnemonics=mn.most_common(40))
print(json.dumps(out, indent=1))
