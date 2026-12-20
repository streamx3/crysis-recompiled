#!/usr/bin/env python3
"""Measure a 64-bit pcrecomp lift (written for CryInput-64): catalog vs .pdata,
coverage, lifted-insn census, TODOs. Writes <lift_dir>/analysis.json.

usage: python3 analyze.py <pe> <lift_dir>
  lift_dir must hold funcs.txt (disasm64 --funcs-txt) and gen/ (generate64 output).
  (The experiment version kept this script inside the lift folder and used its own
  location; the folder is now an argument.)

Bug fix (2026-12 verification): the instruction-comment regex used ([^*]*) for the
operands, so instructions whose operands contain '*' (scaled-index addressing)
were not counted; the operand part is now matched lazily up to ' */'.

Environment: none required. Requires pefile and capstone.
"""
import collections, glob, json, os, re, struct, sys
import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_64

if len(sys.argv) != 3:
    sys.exit(__doc__)
T = sys.argv[1]
O = sys.argv[2]
pe = pefile.PE(T)
base = pe.OPTIONAL_HEADER.ImageBase
data = open(T, 'rb').read()
text = pe.sections[0]
tlo = base + text.VirtualAddress
thi = tlo + text.Misc_VirtualSize
tbytes = text.get_data()[:text.Misc_VirtualSize]

# --- .pdata primaries vs chained
pd = pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
raw = pe.get_data(pd.VirtualAddress, pd.Size)
prim, chained = [], []
for i in range(0, len(raw) - 11, 12):
    b, e, u = struct.unpack_from('<III', raw, i)
    if b == 0:
        continue
    if u & 1:
        chained.append(b); continue
    ver_flags = pe.get_data(u, 4)[0]
    flags = ver_flags >> 3
    (chained if flags & 4 else prim).append(b)
prim_va = set(base + b for b in prim)

cat = {}
for ln in open(os.path.join(O, 'funcs.txt')):
    a, s, n = ln.split()[:3]
    cat[int(a, 16)] = (int(s, 16), n)
gen_h = open(os.path.join(O, 'gen', 'recomp_funcs.h')).read()
final = {int(m.group(1), 16): m.group(2) for m in re.finditer(r'/\* (0x[0-9a-f]+) (\S+) \*/', gen_h)}

r = {}
r['pdata_entries_total'] = len(prim) + len(chained)
r['pdata_primary'] = len(prim)
r['pdata_chained'] = len(chained)
r['catalog_disasm64'] = len(cat)
r['catalog_after_generate64'] = len(final)
r['catalog_in_pdata_primary'] = sum(1 for a in cat if a in prim_va)
r['catalog_not_in_pdata_primary'] = sum(1 for a in cat if a not in prim_va)
r['pdata_primary_missing_from_catalog'] = sorted(hex(a) for a in prim_va if a not in cat)
r['final_not_in_pdata_primary'] = sum(1 for a in final if a not in prim_va)
kinds = collections.Counter(re.sub(r'^sub_[0-9A-F]+', '', n) or 'plain' for n in final.values())
r['final_name_kinds'] = dict(kinds)

# --- coverage: bytes decoded by the lifter's linear sweep over final extents
md = Cs(CS_ARCH_X86, CS_MODE_64)
covered = bytearray(len(tbytes))
trunc = []
fsizes = {}
for line in gen_h.splitlines():
    pass
# final sizes: catalog sizes plus generate64 additions (size to next start, cap 0x10000)
starts = sorted(final)
for a in starts:
    if a in cat:
        fsizes[a] = cat[a][0]
    else:
        i = starts.index(a)
        nxt = starts[i + 1] if i + 1 < len(starts) else thi
        fsizes[a] = min(nxt - a, 0x10000)
for a, s in fsizes.items():
    off = a - tlo
    code = tbytes[off:off + s]
    end = a
    for ins in md.disasm(code, a):
        end = ins.address + ins.size
    if end < a + s:
        trunc.append((hex(a), s, end - a))
    for k in range(off, min(off + (end - a), len(covered))):
        covered[k] = 1
unc = [i for i, c in enumerate(covered) if not c]
pad = sum(1 for i in unc if tbytes[i] in (0xcc, 0x90))
r['text_bytes'] = len(tbytes)
r['text_bytes_covered_by_lifted_extents'] = len(tbytes) - len(unc)
r['text_bytes_not_covered'] = len(unc)
r['text_bytes_not_covered_padding_cc_90'] = pad
r['text_bytes_not_covered_other'] = len(unc) - pad
# uncovered non-padding runs
runs = []
i = 0
while i < len(unc):
    j = i
    while j + 1 < len(unc) and unc[j + 1] == unc[j] + 1:
        j += 1
    lo, hi = unc[i], unc[j] + 1
    if any(tbytes[k] not in (0xcc, 0x90) for k in range(lo, hi)):
        runs.append((hex(tlo + lo), hi - lo))
    i = j + 1
r['uncovered_nonpad_runs'] = runs
r['extents_truncated_by_undecodable_bytes'] = trunc

# --- generated C census (every emitted instruction carries /* ADDR: mnem ops */)
cfiles = sorted(glob.glob(os.path.join(O, 'gen', 'recomp_funcs_*.c')))
ins_re = re.compile(r'^    (.*?)\s*/\* ([0-9A-F]{12}): (\S+)(?: (.*?))? \*/$')  # fixed: was ([^*]*)
mn_all = collections.Counter()
mn_todo = collections.Counter()
mn_comment_only = collections.Counter()
todo_lines = []
nins = 0
seen_addr = set()
for f in cfiles:
    for ln in open(f):
        m = ins_re.match(ln.rstrip('\n'))
        if not m:
            continue
        stmt, addr, mn = m.group(1), m.group(2), m.group(3)
        nins += 1
        seen_addr.add(int(addr, 16))
        mn_all[mn] += 1
        if 'RECOMP_TODO(' in stmt:
            mn_todo[mn] += 1
            todo_lines.append(ln.strip())
        elif stmt.startswith('/*') and stmt.endswith('*/'):
            mn_comment_only[mn] += 1
r['instructions_lifted_total_emitted'] = nins
r['instructions_lifted_unique_addresses'] = len(seen_addr)
r['mnemonics_distinct'] = len(mn_all)
r['mnemonic_census'] = dict(mn_all.most_common())
r['todo_by_mnemonic'] = dict(mn_todo.most_common())
r['todo_total_in_insn_lines'] = sum(mn_todo.values())
r['todo_lines'] = todo_lines
r['comment_only_by_mnemonic'] = dict(mn_comment_only.most_common())
allc = ''.join(open(f).read() for f in cfiles)
r['RECOMP_TODO_occurrences_all'] = allc.count('RECOMP_TODO(')
r['fallthrough_mid_function'] = allc.count('extent ends mid-function')
r['generated_c_bytes'] = sum(os.path.getsize(p) for p in glob.glob(os.path.join(O, 'gen', '*')))
r['generated_c_lines'] = sum(open(p).read().count('\n') for p in glob.glob(os.path.join(O, 'gen', '*')))
json.dump(r, open(os.path.join(O, 'analysis.json'), 'w'), indent=1)
for k, v in r.items():
    if k in ('mnemonic_census',):
        continue
    print(k, '=', v)
