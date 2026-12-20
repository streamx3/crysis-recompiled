#!/usr/bin/env python3
"""Measure a generate64 output tree against the PE it came from.

Reports: .pdata primary/chained entries and handlers, disasm64 catalog vs final
generate64 entries vs .pdata, capstone truncation inside catalog extents, a census
of the generated C (instruction lines, unique addresses, RECOMP_TODO sites by
mnemonic, div128 runtime guards, comment-only translations), and .text coverage.

usage: python3 measure.py <pe> <funcs.txt> <gen_dir> <out.json>
  funcs.txt: disasm64 --funcs-txt output; gen_dir: generate64 output
Environment: none required. Requires pefile and capstone.
"""
import collections, json, os, re, struct, sys
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

pe_path, funcs_txt, gen, out_json = sys.argv[1:5]
data = open(pe_path, 'rb').read()
pe = pefile.PE(pe_path, fast_load=False)
base = pe.OPTIONAL_HEADER.ImageBase
secs = [(s.Name.rstrip(b'\0').decode(), s.VirtualAddress, s.Misc_VirtualSize,
         s.PointerToRawData, s.SizeOfRawData, s.Characteristics) for s in pe.sections]
text = [s for s in secs if s[0] == '.text'][0]
exec_secs = [s[0] for s in secs if s[5] & 0x20000000]
text_lo, text_hi = base + text[1], base + text[1] + text[2]

def rd(va, n):
    rva = va - base
    for nm, v, vs, ro, rs, ch in secs:
        if v <= rva < v + max(vs, rs):
            o = ro + (rva - v)
            return data[o:o + n]
    return b''

R = {}
R['exec_sections'] = exec_secs
R['sections'] = [(s[0], hex(s[1]), s[2], hex(s[5])) for s in secs]

# ---------------- .pdata reference ----------------
pd = pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
pdo = pe.get_offset_from_rva(pd.VirtualAddress)
prim, chained = set(), set()
eh_flag = uh_flag = 0
handler_rvas = collections.Counter()
for i in range(pd.Size // 12):
    b, e, u = struct.unpack_from('<III', data, pdo + 12 * i)
    if b == 0:
        continue
    if u & 1:
        chained.add(base + b); continue
    uo = pe.get_offset_from_rva(u)
    vf = data[uo]
    if vf & 0x20:
        chained.add(base + b)
    else:
        prim.add(base + b)
        if vf & 0x18:
            nc = data[uo + 2]
            tail = u + 4 + ((nc + 1) & ~1) * 2
            h = struct.unpack_from('<I', data, pe.get_offset_from_rva(tail))[0]
            handler_rvas[h] += 1
            if vf & 0x08: eh_flag += 1
            if vf & 0x10: uh_flag += 1
# name handler RVAs (thunks to imports or local)
imp = {}
for d in getattr(pe, 'DIRECTORY_ENTRY_IMPORT', []):
    for s in d.imports:
        imp[s.address] = '%s!%s' % (d.dll.decode(), (s.name or b'ord').decode())
def name_handler(rva):
    b = rd(base + rva, 6)
    if b[:2] == b'\xff\x25':
        slot = base + rva + 6 + struct.unpack('<i', b[2:6])[0]
        return imp.get(slot, hex(slot))
    return 'local'
R['pdata'] = {'entries_total': pd.Size // 12, 'primary': len(prim), 'chained': len(chained),
              'primary_with_EHANDLER': eh_flag, 'primary_with_UHANDLER': uh_flag,
              'handlers': {('%#x' % (base + h)) + ' ' + name_handler(h): n
                           for h, n in handler_rvas.most_common(10)}}

# ---------------- catalogs ----------------
cat = {}
for ln in open(funcs_txt):
    p = ln.split()
    if len(p) >= 2:
        cat[int(p[0], 16)] = int(p[1], 16)
final = []
for ln in open(os.path.join(gen, 'recomp_funcs.h')):
    m = re.match(r'void L_([0-9A-F]{12})\(CPU \*c\);\s+/\* (0x[0-9a-f]+) (\S+)', ln)
    if m:
        final.append((int(m.group(1), 16), m.group(3)))
fset = set(a for a, _ in final)
kinds = collections.Counter()
for a, n in final:
    k = 'catalog' if a in cat else n.rsplit('_', 1)[-1]
    kinds[k] += 1
R['functions'] = {
    'disasm64_catalog': len(cat),
    'generate64_final': len(final),
    'final_by_origin': dict(kinds),
    'catalog_at_primary_pdata': len(set(cat) & prim),
    'catalog_not_primary_pdata': len(set(cat) - prim),
    'catalog_at_chained_pdata_start': len(set(cat) & chained),
    'final_not_primary_pdata': len(fset - prim),
    'primary_pdata_missing_from_catalog': len(prim - set(cat)),
    'primary_pdata_missing_from_final': len(prim - fset),
}

# ---------------- capstone truncation (silent skip in lift_function) -------------
md = Cs(CS_ARCH_X86, CS_MODE_64)
trunc = []
for a, sz in sorted(cat.items()):
    code = rd(a, sz)
    end = a
    for ins in md.disasm(code, a):
        end = ins.address + ins.size
    if end < a + sz:
        trunc.append((a, sz, end - a, rd(end, 4).hex()))
R['capstone_truncated_catalog_functions'] = {
    'count': len(trunc),
    'bytes_not_decoded_inside_extents': sum(sz - got for _, sz, got, _ in trunc),
    'stop_bytes_top': collections.Counter(t[3][:4] for t in trunc).most_common(10),
    'examples': [('%#x' % a, sz, got, b) for a, sz, got, b in trunc[:15]],
}

# ---------------- generated C census ----------------
INS = re.compile(r'^    (.*?)\s*/\* ([0-9A-F]{12}): (.*?) \*/$')
TODO = re.compile(r'RECOMP_TODO\(0x([0-9A-Fa-f]+), "([^"]*)"\)')
per_ins = 0
uniq = set()
mn_count = collections.Counter()
mn_todo = collections.Counter()
todo_mn = collections.Counter()
todo_detail = collections.Counter()
runtime_guard_todo = 0
lift_error_funcs = 0
comment_only = collections.Counter()
covered = []
fallthrough = 0
ljump = 0
cur = None
seen_in_func = set()
ninsn_lines = 0
for fn in sorted(os.listdir(gen)):
    if not fn.startswith('recomp_funcs_') or not fn.endswith('.c'):
        continue
    for ln in open(os.path.join(gen, fn)):
        if ln.startswith('void L_'):
            cur = ln[7:19]; seen_in_func = {}
            continue
        if '/* ERROR' in ln:
            lift_error_funcs += 1
        if 'extent ends mid-function' in ln:
            fallthrough += 1
        if ln.startswith('  _ljump:'):
            ljump += 1
        m = INS.match(ln.rstrip('\n'))
        if not m:
            continue
        ninsn_lines += 1
        code, addr, asm = m.group(1), int(m.group(2), 16), m.group(3)
        mn = asm.split(' ', 1)[0]
        parts = asm.split()
        if parts[0] in ('lock', 'rep', 'repe', 'repne', 'repz', 'repnz', 'bnd', 'notrack') and len(parts) > 1:
            mn = parts[0] + ' ' + parts[1]
        key = (cur, addr)
        first = key not in seen_in_func
        st = seen_in_func.setdefault(key, {'code': [], 'mn': mn})
        st['code'].append(code)
        if first:
            per_ins += 1
            uniq.add(addr)
            mn_count[mn] += 1
        for t in TODO.finditer(code):
            what = t.group(2)
            if 'true 128-bit numerator' in what:
                runtime_guard_todo += 1
                continue
            todo_mn[mn] += 1
            todo_detail[what.split(' ')[0] if not what.startswith(('sse', 'jcc')) else ' '.join(what.split(' ')[:2])] += 1
        if code.startswith('/*') and code.endswith('*/') and 'RECOMP_TODO' not in code:
            comment_only[(mn, code[:60])] += 1
        # ...
R['generated'] = {
    'instruction_comment_lines': ninsn_lines,
    'instructions_lifted_with_duplicates': per_ins,
    'unique_instruction_addresses': len(uniq),
    'distinct_mnemonics': len(mn_count),
    'lift_error_functions': lift_error_funcs,
    'unimplemented_todo_sites': sum(todo_mn.values()),
    'runtime_guard_todo_sites_div128': runtime_guard_todo,
    'todo_by_mnemonic': todo_mn.most_common(),
    'todo_by_detail': todo_detail.most_common(),
    'comment_only_translations': [(k[0], k[1], v) for k, v in comment_only.most_common()],
    'functions_ending_with_fallthrough_dispatch': fallthrough,
    'functions_with_local_ljump_switch': ljump,
    'mnemonic_census_top40': mn_count.most_common(40),
}

# ---------------- coverage of .text (unique decoded bytes) ----------------
# re-decode each unique address to get its length
cov = bytearray(text[2])
for a in uniq:
    b = rd(a, 15)
    for ins in md.disasm(b, a):
        lo = a - text_lo
        cov[lo:lo + ins.size] = b'\1' * min(ins.size, len(cov) - lo)
        break
tb = rd(text_lo, text[2])
unreached = [i for i in range(len(cov)) if not cov[i]]
pad = sum(1 for i in unreached if tb[i] in (0xcc, 0x90, 0x00))
# runs of unreached non-padding bytes
runs = []
i = 0
n = len(cov)
while i < n:
    if not cov[i] and tb[i] not in (0xcc, 0x90, 0x00):
        j = i
        while j < n and not cov[j]:
            j += 1
        nz = sum(1 for k in range(i, j) if tb[k] not in (0xcc, 0x90, 0x00))
        runs.append((i, j - i, nz))
        i = j
    else:
        i += 1
R['coverage'] = {
    'text_bytes': text[2],
    'bytes_covered_by_lifted_instructions': text[2] - len(unreached),
    'bytes_unreached': len(unreached),
    'bytes_unreached_padding_cc_90_00': pad,
    'bytes_unreached_other': len(unreached) - pad,
    'unreached_nonpad_runs': len(runs),
    'unreached_nonpad_runs_ge_16_bytes': sum(1 for r in runs if r[1] >= 16),
    'largest_unreached_runs': [('%#x' % (text_lo + o), l) for o, l, _ in sorted(runs, key=lambda r: -r[1])[:10]],
}
json.dump(R, open(out_json, 'w'), indent=1, default=str)
print(json.dumps(R, indent=1, default=str)[:20000])
