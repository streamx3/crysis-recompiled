#!/usr/bin/env python3
"""Independent recount of a pcrecomp gen/ directory (32-bit drive32 or 64-bit generate64).

Counts function definitions, alias stubs, ERROR bodies, UNIMPLEMENTED / RECOMP_TODO
markers, instruction lines and unique addresses, comment-only translations; then
checks every lifted address against objdump's instruction boundaries and looks for
fall-through holes (a lifted instruction that can fall through whose objdump
successor is not lifted).

The operand part of the instruction-comment regex is matched lazily ((.*?) up to
'*/'), so operands containing '*' are counted; this is the corrected counter used
to fix the experiment's instruction totals. 32-bit indirect jmps emitted without an
address comment are still not counted.

usage: python3 census.py GEN_DIR BITS PE_PATH OUT_JSON      (BITS: 32 or 64)
Environment: none required. Needs objdump (binutils) on PATH.
"""
import sys, re, os, json, glob, subprocess, collections

gen, bits, pe, out = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4]

if bits == 32:
    ins_re = re.compile(r'/\* 0x([0-9A-F]{8}): ([a-z0-9]+)(?: (.*?))?\s*\*/')
    fdef_re = re.compile(r'^void (sub_[0-9A-F]+)\(void\) \{(.*)$')
else:
    ins_re = re.compile(r'/\* ([0-9A-F]{12}): ([a-z0-9]+)(?: (.*?))?\s*\*/')
    fdef_re = re.compile(r'^void (L_[0-9A-F]+)\(CPU \*c\)\s*(.*)$')

cmt_re = re.compile(r'/\*.*?\*/')
files = sorted(glob.glob(os.path.join(gen, '*.c')))
total_bytes = sum(os.path.getsize(f) for f in glob.glob(os.path.join(gen, '*')))
c_bytes = sum(os.path.getsize(f) for f in files)

funcs = set(); alias = 0; nfdefs = 0
mn_lines = collections.Counter(); vas = {}; mn_commentonly = collections.Counter()
unimpl = collections.Counter(); todo = []; errors = 0; ins_lines = 0
trap_lines = collections.Counter()
for f in files:
    for line in open(f, errors='replace'):
        m = fdef_re.match(line)
        if m:
            nfdefs += 1; funcs.add(m.group(1))
            if 'g_alias_entry' in m.group(2): alias += 1
        if line.startswith('/* ERROR'): errors += 1
        for u in re.findall(r'UNIMPLEMENTED: (\S+)', line): unimpl[u] += 1
        for t in re.findall(r'RECOMP_TODO\((0x[0-9A-Fa-f]+), "([^"]*)"\)', line):
            todo.append(t)
        im = ins_re.search(line)
        if not im: continue
        ins_lines += 1
        va = int(im.group(1), 16); mn = im.group(2)
        mn_lines[mn] += 1; vas[va] = mn
        code = line[:im.start()]
        code = cmt_re.sub('', code).strip()
        if code in ('', ';'):
            mn_commentonly[mn] += 1
        if 'RECOMP_TRAP' in line: trap_lines[mn] += 1

# objdump instruction map over the whole image (text sections)
od = subprocess.run(['objdump', '-d', '-M', 'intel', '-w', pe], capture_output=True, text=True).stdout
odmap = {}
odre = re.compile(r'^\s*([0-9a-f]+):\t((?:[0-9a-f]{2} )+)\s*\t?(.*)$')
for l in od.splitlines():
    m = odre.match(l)
    if not m: continue
    a = int(m.group(1), 16); n = len(m.group(2).split())
    txt = m.group(3).strip()
    toks = txt.split()
    while toks and toks[0] in ('lock', 'rep', 'repz', 'repnz', 'repe', 'repne', 'data16', 'addr32', 'bnd', 'notrack', 'ds', 'cs', 'es', 'ss', 'fs', 'gs', 'rex', 'rex.W', 'rex.B', 'rex.X', 'rex.R', 'rex.WB', 'rex.WR', 'rex.WX', 'rex.RB'):
        toks = toks[1:]
    mn = toks[0] if toks else '(bad)'
    odmap[a] = (n, mn, txt)

# lifted addresses that objdump disagrees about (not on an objdump boundary)
not_on_boundary = [hex(v) for v in vas if v not in odmap]
# silent-drop check: lifted va whose objdump successor (va+len) is not lifted
# but the instruction can fall through
nofall = re.compile(r'^(jmp|ret|retn|retf|int3|hlt|ud2|iret|iretd|iretq)\b')
holes = []
for v, mn in vas.items():
    if v not in odmap: continue
    n, omn, txt = odmap[v]
    if nofall.match(omn) or omn in ('ret', 'jmp'): continue
    nxt = v + n
    if nxt not in vas:
        nm = odmap.get(nxt, (0, '?', '?'))
        holes.append((hex(v), txt, hex(nxt), nm[2]))

# census of objdump mnemonics over lifted VAs vs over all text
od_mn_lifted = collections.Counter(odmap[v][1] for v in vas if v in odmap)
od_mn_all = collections.Counter(x[1] for x in odmap.values())
res = dict(gen=gen, files=len(files), c_bytes=c_bytes, gen_dir_bytes=total_bytes,
           func_defs=nfdefs, unique_funcs=len(funcs), alias_stubs=alias,
           bodies=nfdefs - alias, error_bodies=errors,
           instruction_lines=ins_lines, unique_vas=len(vas),
           unimplemented=dict(unimpl), recomp_todo_total=len(todo),
           recomp_todo_by_text=dict(collections.Counter(t[1] for t in todo)),
           recomp_todo_distinct_va=len(set(t[0] for t in todo)),
           mnemonics_in_output=len(mn_lines),
           comment_only=dict(mn_commentonly.most_common()),
           trap_lines=dict(trap_lines),
           not_on_objdump_boundary=len(not_on_boundary), not_on_boundary_sample=not_on_boundary[:20],
           fallthrough_holes=len(holes), holes_by_mn=dict(collections.Counter(h[1].split()[0] for h in holes).most_common(15)), holes_sample=holes[:60],
           mn_lines=dict(mn_lines.most_common()),
           od_mn_lifted=dict(od_mn_lifted.most_common()),
           od_mn_all=dict(od_mn_all.most_common()))
json.dump(res, open(out, 'w'), indent=1)
for k in ['files', 'c_bytes', 'gen_dir_bytes', 'func_defs', 'unique_funcs', 'alias_stubs', 'bodies', 'error_bodies',
          'instruction_lines', 'unique_vas', 'unimplemented', 'recomp_todo_total', 'recomp_todo_distinct_va',
          'recomp_todo_by_text', 'mnemonics_in_output', 'comment_only', 'trap_lines', 'not_on_objdump_boundary', 'fallthrough_holes', 'holes_by_mn']:
    v = res[k]
    if isinstance(v, dict) and len(v) > 40: v = dict(list(v.items())[:40])
    print(k, '=', v)
