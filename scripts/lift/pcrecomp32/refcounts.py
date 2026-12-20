"""Reference counts for a 32-bit catalog (there is no ground truth for x86 PE):
HIGHLOW relocation targets in .text split by data/code site, a raw E8 call scan,
the catalog's own call targets, and how many of each are catalog entries.
usage: python3 refcounts.py <pe> <functions.json>     (functions.json: disasm32 catalog)
Environment: none required. Requires pefile and capstone."""
import sys, json, struct, pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
pe = pefile.PE(sys.argv[1]); cat = json.load(open(sys.argv[2]))
base = pe.OPTIONAL_HEADER.ImageBase
text = [s for s in pe.sections if s.Name.rstrip(b'\0') == b'.text'][0]
cs = base + text.VirtualAddress; ce = cs + text.Misc_VirtualSize
img = pe.get_memory_mapped_image()
relocs = []
for b in pe.DIRECTORY_ENTRY_BASERELOC:
    for e in b.entries:
        if e.type == 3: relocs.append(e.rva)
tgt_all = set(); tgt_from_data = set(); tgt_from_code = set()
for r in relocs:
    v = struct.unpack_from('<I', img, r)[0]
    if cs <= v < ce:
        tgt_all.add(v)
        (tgt_from_code if text.VirtualAddress <= r < text.VirtualAddress + text.Misc_VirtualSize else tgt_from_data).add(v)
# direct call targets (linear-sweep-free: raw E8 scan where target in .text and target is relocation-independent)
code = img[text.VirtualAddress:text.VirtualAddress + text.Misc_VirtualSize]
calls = set()
for i in range(len(code) - 5):
    if code[i] == 0xE8:
        t = cs + i + 5 + struct.unpack_from('<i', code, i + 1)[0]
        if cs <= t < ce: calls.add(t)
A = {f['address'] for f in cat['functions']}
# call targets from catalogued instructions only: use calls_to
cat_calls = set()
for f in cat['functions']:
    for c in f.get('calls_to') or []: cat_calls.add(c)
cat_calls = {c for c in cat_calls if cs <= c < ce}
out = dict(relocs_hilow=len(relocs), reloc_targets_in_text=len(tgt_all),
  reloc_targets_from_data=len(tgt_from_data), reloc_targets_from_code=len(tgt_from_code),
  reloc_data_targets_in_catalog=len(tgt_from_data & A),
  raw_E8_scan_targets=len(calls), raw_E8_targets_in_catalog=len(calls & A),
  catalog_call_targets=len(cat_calls), catalog_call_targets_that_are_entries=len(cat_calls & A),
  union_data_reloc_and_catalog_calls=len(tgt_from_data | cat_calls),
  union_in_catalog=len((tgt_from_data | cat_calls) & A), catalog=len(A))
print(json.dumps(out, indent=1))
