"""Code bytes outside every catalog body; padding (CC/00/90) vs other.
Lists the 15 largest gaps by non-padding byte count.
usage: python3 gaps.py <pe> <functions.json>     (functions.json: disasm32 catalog)
Environment: none required. Requires pefile."""
import json, sys, pefile
pe = pefile.PE(sys.argv[1]); base = pe.OPTIONAL_HEADER.ImageBase; m = pe.get_memory_mapped_image()
t = [s for s in pe.sections if s.Name.rstrip(b'\0') == b'.text'][0]
cs = base + t.VirtualAddress; ce = cs + t.Misc_VirtualSize
cov = bytearray(ce - cs)
for f in json.load(open(sys.argv[2]))['functions']:
    for a in range(max(f['address'], cs), min(f['end'], ce)): cov[a - cs] = 1
gaps = []; i = 0
while i < len(cov):
    if not cov[i]:
        j = i
        while j < len(cov) and not cov[j]: j += 1
        b = m[cs - base + i: cs - base + j]
        np = sum(1 for x in b if x not in (0xCC, 0x00, 0x90))
        gaps.append((cs + i, j - i, np)); i = j
    else: i += 1
tot = sum(g[1] for g in gaps); nonpad = sum(g[2] for g in gaps)
print('text vsize', ce - cs, 'uncovered bytes', tot, 'of which non-padding', nonpad, 'gaps', len(gaps))
for g in sorted(gaps, key=lambda g: -g[2])[:15]:
    print('  0x%08X len %d nonpad %d' % g)
