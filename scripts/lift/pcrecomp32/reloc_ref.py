"""Reference counts from base relocations: HIGHLOW relocs whose dword value
points into the code section; split by where the reloc site lives. Compares
against the catalog and the lifted entries (read from <gen_dir>/recomp_dispatch.c,
which lift_driver.py writes). Relocations only show address-taken code, so the
result is a lower bound for the function count, not ground truth.
usage: python3 reloc_ref.py <pe> <functions.json> <gen_dir>
Environment: none required. Requires pefile."""
import json, os, re, sys, pefile
pe = pefile.PE(sys.argv[1]); base = pe.OPTIONAL_HEADER.ImageBase
text = [s for s in pe.sections if s.Name.rstrip(b'\0') == b'.text'][0]
cs = base + text.VirtualAddress; ce = cs + text.Misc_VirtualSize
mapped = pe.get_memory_mapped_image()
tgt_code_site, tgt_data_site = set(), set(); n = 0
for blk in pe.DIRECTORY_ENTRY_BASERELOC:
    for e in blk.entries:
        if e.type != 3: continue
        n += 1
        site = base + e.rva
        v = int.from_bytes(mapped[e.rva:e.rva + 4], 'little')
        if cs <= v < ce:
            (tgt_code_site if cs <= site < ce else tgt_data_site).add(v)
cat = {f['address']: f for f in json.load(open(sys.argv[2]))['functions']}
gen_entries = set(int(x, 16) for x in re.findall(r'\{ 0x([0-9A-F]{8})u', open(os.path.join(sys.argv[3], 'recomp_dispatch.c')).read()))
def cov(s):
    inside = sum(1 for v in s if any(f['address'] <= v < f['end'] for f in cat.values()))
    return dict(total=len(s), are_catalog_entries=len(s & set(cat)), are_lifted_entries=len(s & gen_entries), inside_some_catalog_body=inside)
print(json.dumps(dict(highlow_relocs=n, code_range='0x%08X-0x%08X' % (cs, ce),
    code_ptrs_from_data_sites=cov(tgt_data_site), code_ptrs_from_code_sites=cov(tgt_code_site),
    union=cov(tgt_data_site | tgt_code_site),
    data_site_ptrs_not_entries=sorted('0x%08X' % v for v in tgt_data_site - set(cat))), indent=1))
