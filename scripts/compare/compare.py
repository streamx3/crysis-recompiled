#!/usr/bin/env python3
"""Compare function discovery of two x86-32 lifters on one PE module.

Usage: compare.py <module file name> <pe path> <A dir (pcrecomp module folder)>
                  <A functions.json> <B functions txt> <B insns.txt> <out json>

A (pcrecomp): bodies and alias stubs are read from the generated C
(gen/recomp_NNNN.c): a line `void sub_XXXXXXXX(void) {` that contains
`g_alias_entry =` is an alias stub, every other such line opens a body. The
body's instruction addresses are the `/* 0xXXXXXXXX: ...` comments and the
`L_XXXXXXXX:` labels up to the next `void sub_` line; indirect jumps without a
comment that sit in a gap between two of these are added by decoding the gap.
B (AntiStatic): starts from functions/<Module>.txt, instructions from
gen/insns.txt (first token = function entry, the rest instruction addresses).
No game bytes or lifted code are written out; only addresses, counts and short
disassembly of the module itself, which stays in the work folder.
"""
import bisect
import collections
import glob
import json
import os
import random
import re
import sys

import pefile
from capstone import Cs, CS_ARCH_X86, CS_MODE_32

MOD, PE_PATH, A_DIR, A_FUNCS, B_FUNCS, B_INSNS, OUT = sys.argv[1:8]

pe = pefile.PE(PE_PATH, fast_load=True)
pe.parse_data_directories(directories=[
    pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_EXPORT'],
    pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_BASERELOC']])
BASE = pe.OPTIONAL_HEADER.ImageBase
IMG = pe.get_memory_mapped_image()
SIZE = len(IMG)
EXEC = []
SECS = []
for s in pe.sections:
    lo = BASE + s.VirtualAddress
    hi = lo + max(s.Misc_VirtualSize, 0)
    SECS.append((lo, hi, s.Name.rstrip(b'\0').decode(errors='replace'), bool(s.Characteristics & 0x20000000)))
    if s.Characteristics & 0x20000000:
        EXEC.append((lo, hi))
assert len(EXEC) == 1, EXEC
TS, TE = EXEC[0]


def in_exec(a):
    return TS <= a < TE


def sec_of(a):
    for lo, hi, n, x in SECS:
        if lo <= a < hi:
            return n
    return None


def dword(a):
    o = a - BASE
    return int.from_bytes(IMG[o:o + 4], 'little') if 0 <= o <= SIZE - 4 else None


RELOC_LOCS = set()
if hasattr(pe, 'DIRECTORY_ENTRY_BASERELOC'):
    for blk in pe.DIRECTORY_ENTRY_BASERELOC:
        for e in blk.entries:
            if e.type == 3:
                RELOC_LOCS.add(BASE + e.rva)
RELOC_TARGET = {}   # target -> list of locations
for l in RELOC_LOCS:
    t = dword(l)
    if t is not None:
        RELOC_TARGET.setdefault(t, []).append(l)
EXPORTS = set()
if hasattr(pe, 'DIRECTORY_ENTRY_EXPORT'):
    for s in pe.DIRECTORY_ENTRY_EXPORT.symbols:
        if s.address:
            EXPORTS.add(BASE + s.address)

md = Cs(CS_ARCH_X86, CS_MODE_32)
_cache = {}


def dec(a):
    """(size, mnemonic, op_str) or None."""
    r = _cache.get(a)
    if r is None and a not in _cache:
        o = a - BASE
        r = None
        if 0 <= o < SIZE:
            for i in md.disasm_lite(IMG[o:o + 16], a, 1):
                r = (i[1], i[2], i[3])
        _cache[a] = r
    return r


# ---------------------------------------------------------------- lifter A
a_bodies, a_alias = {}, {}
re_def = re.compile(r'^void sub_([0-9A-F]{8})\(void\) \{(.*)$')
re_cmt = re.compile(r'/\* 0x([0-9A-F]{8}): ')
re_lab = re.compile(r'^L_([0-9A-F]{8}):')
re_unimpl = re.compile(r'UNIMPLEMENTED: (\w+)[^*]*\*/ /\* 0x([0-9A-F]{8}):')
a_unimpl = []
units = sorted(glob.glob(os.path.join(A_DIR, 'gen', 'recomp_[0-9]*.c')))
for u in units:
    cur = None
    with open(u, errors='replace') as f:
        for line in f:
            if line.startswith('void sub_'):
                m = re_def.match(line)
                if m:
                    a = int(m.group(1), 16)
                    if 'g_alias_entry =' in m.group(2):
                        tgt = re.search(r'sub_([0-9A-F]{8})\(\); \}', m.group(2))
                        a_alias[a] = int(tgt.group(1), 16) if tgt else None
                        cur = None
                    else:
                        cur = set()
                        a_bodies[a] = cur
                    continue
            if cur is None:
                continue
            if line.startswith('L_'):
                m = re_lab.match(line)
                if m:
                    cur.add(int(m.group(1), 16))
                    continue
            for m in re_cmt.finditer(line):
                cur.add(int(m.group(1), 16))
            if 'UNIMPLEMENTED' in line:
                m = re_unimpl.search(line)
                if m:
                    a_unimpl.append((m.group(1), int(m.group(2), 16)))
a_cat = json.load(open(A_FUNCS))['functions']
a_cat_kind = {f['address']: f.get('entry_kind') for f in a_cat}
a_cat_end = {f['address']: f.get('end') for f in a_cat}

# gap fill for A: indirect jmps carry no address comment
a_gapfill = 0
for a, ins in a_bodies.items():
    s = sorted(ins)
    for x, y in zip(s, s[1:] + [None]):
        d = dec(x)
        if not d:
            continue
        g = x + d[0]
        if y is not None and g >= y:
            continue
        d2 = dec(g)
        if d2 and d2[1] in ('jmp', 'call') and not d2[2].startswith('0x') and (y is None or g + d2[0] <= y):
            if g not in ins:
                ins.add(g)
                a_gapfill += 1

# ---------------------------------------------------------------- lifter B
b_starts = set()
b_ext = {}
with open(B_FUNCS) as f:
    for line in f:
        p = line.split()
        if p:
            b_starts.add(int(p[0], 16))
            b_ext[int(p[0], 16)] = int(p[1], 16)
lo_mod, hi_mod = BASE, BASE + SIZE
b_funcs = {}
with open(B_INSNS) as f:
    for line in f:
        sp = line.find(' ')
        e = int(line[:sp] if sp > 0 else line, 16)
        if lo_mod <= e < hi_mod:
            b_funcs[e] = {int(t, 16) for t in line[sp + 1:].split()} if sp > 0 else set()
assert set(b_funcs) == b_starts, (len(b_funcs), len(b_starts))

# ---------------------------------------------------------------- instruction maps
A_INS = set().union(*a_bodies.values()) if a_bodies else set()
B_INS = set().union(*b_funcs.values()) if b_funcs else set()
ALL_INS = A_INS | B_INS


def owner_map(funcs):
    m = {}
    for e, ins in funcs.items():
        for i in ins:
            m.setdefault(i, e)
    return m


A_OWN = owner_map(a_bodies)
A_CNT = collections.Counter(i for ins in a_bodies.values() for i in ins)
B_CNT = collections.Counter(i for ins in b_funcs.values() for i in ins)
B_OWN = owner_map(b_funcs)

# byte coverage of the exec section
N = TE - TS
cov = bytearray(N)
ins_start = bytearray(N)   # 1 = instruction start of A, 2 = of B
for bit, S in ((1, A_INS), (2, B_INS)):
    for a in S:
        d = dec(a)
        if not d or not in_exec(a):
            continue
        o = a - TS
        ins_start[o] |= bit
        for k in range(o, min(o + d[0], N)):
            cov[k] |= bit

# direct branch targets from all lifted instructions (either lifter)
call_t = collections.defaultdict(set)
jmp_t = collections.defaultdict(set)
for a in ALL_INS:
    d = dec(a)
    if not d:
        continue
    mn, op = d[1], d[2]
    if (mn == 'call' or mn == 'jmp' or mn.startswith('j') or mn.startswith('loop')) and op.startswith('0x'):
        try:
            t = int(op, 16)
        except ValueError:
            continue
        (call_t if mn == 'call' else jmp_t)[t].add(a)

# a relocation location that sits inside an instruction of either lifter is a
# code immediate; any other location is data
code_bytes_owner = cov  # nonzero = some lifter has an instruction covering the byte


def reloc_kind(loc):
    if in_exec(loc) and cov[loc - TS]:
        return 'code'
    return 'data'


def ptr_array_len(loc):
    """Length of the run of consecutive relocated dwords around loc that all
    point into the exec section."""
    n = 1
    k = loc - 4
    while k in RELOC_LOCS and in_exec(dword(k) or 0):
        n += 1
        k -= 4
    k = loc + 4
    while k in RELOC_LOCS and in_exec(dword(k) or 0):
        n += 1
        k += 4
    return n


JUNK = {'in', 'out', 'insb', 'insw', 'insd', 'outsb', 'outsw', 'outsd', 'hlt', 'cli', 'sti',
        'iret', 'iretd', 'retf', 'ljmp', 'lcall', 'into', 'bound', 'arpl', 'les', 'lds', 'lss',
        'aaa', 'aas', 'daa', 'das', 'aam', 'aad', 'salc', 'pushal', 'popal', 'pushad', 'popad',
        'xlatb', 'int1', 'icebp', 'cmc', 'smsw', 'lmsw', 'lgdt',
        'sgdt', 'lidt', 'sidt', 'lldt', 'sldt', 'ltr', 'str', 'verr', 'verw', 'lar', 'lsl',
        'clts', 'invd', 'wbinvd', 'rsm', 'ud2', 'ud0', 'ud1', 'loopne', 'loope', 'jecxz', 'enter'}
TERM = {'ret', 'jmp'}


def junk_insn(d, a):
    if d is None:
        return True
    mn, op = d[1], d[2]
    if mn in JUNK:
        return True
    if mn == 'int':
        return True          # int3 is padding, handled separately; int n is junk
    if re.search(r'\b(cs|ds|es|ss|gs):', op) and not re.match(r'(rep[a-z]* )?(stos|movs|cmps|scas|lods)', mn):
        return True     # capstone prints es:[edi] for string instructions; those are fine
    if mn == 'add' and op == 'byte ptr [eax], al':
        return True
    # a relocation location that does not lie wholly inside the operand bytes
    for l in range(a - 3, a + d[0]):
        if l in RELOC_LOCS and not (a < l and l + 4 <= a + d[0]):
            return True
    return False


def window(a, maxn=48):
    out, x = [], a
    for _ in range(maxn):
        d = dec(x)
        out.append((x, d))
        if d is None:
            break
        if d[1] in TERM:
            break
        x += d[0]
    return out


def is_ascii(a, n=8):
    o = a - BASE
    b = IMG[o:o + n]
    return len(b) == n and all(32 <= c < 127 for c in b)


PROLOGUE = re.compile(r'^(push ebp|mov edi, edi|sub esp, |push (esi|edi|ebx|ecx)|mov eax, dword ptr \[esp|mov ecx, dword ptr \[esp|mov edx, dword ptr \[esp|push -1|push 0x[0-9a-f]+$|mov eax, 0x[0-9a-f]+$)')


def describe(a, n=5):
    w = window(a, n)
    return '; '.join(('%s %s' % (d[1], d[2])).strip() if d else '(bad)' for _, d in w)


def code_ptr_table(x):
    """x sits in an aligned run of >=2 dwords that all hold addresses in the
    exec section (a jump table, also where there are no relocations)."""
    for b in (x - (x % 4), ):
        hits = [in_exec(dword(k) or 0) for k in (b - 4, b, b + 4)]
        if hits[1] and (hits[0] or hits[2]):
            return True
    return False


_runs_cache = {}


def main_run(funcs, e):
    """[lo, hi) of the contiguous stretch of function e's instructions that
    contains e (gaps of up to 16 bytes allowed)."""
    key = (id(funcs), e)
    if key in _runs_cache:
        return _runs_cache[key]
    ins = sorted(funcs[e])
    i = bisect.bisect_left(ins, e)
    lo = hi = e
    j = i
    while j < len(ins):
        d = dec(ins[j])
        if ins[j] > hi + 16:
            break
        hi = max(hi, ins[j] + (d[0] if d else 1))
        j += 1
    j = i - 1
    while j >= 0:
        d = dec(ins[j])
        if ins[j] + (d[0] if d else 1) < lo - 16:
            break
        lo = ins[j]
        j -= 1
    _runs_cache[key] = (lo, hi)
    return lo, hi


# ---------------------------------------------------------------- liveness (own closure)
# Roots: entry point, exports, every relocated dword located in a
# non-executable section (vtables, callback tables, EH tables, ...).
# Edges: from the body (A body, else B function) that owns an address, every
# direct call/jmp/jcc target and every relocated immediate inside its
# instructions (if that immediate points at a relocated pointer table in
# .text, every entry of the table too). An address reached this way is "live"; code that is only
# reachable from unreferenced code is not.
def body_of(t):
    if t in a_bodies:
        return ('A', t)
    if t in A_OWN:
        return ('A', A_OWN[t])
    if t in b_funcs:
        return ('B', t)
    if t in B_OWN:
        return ('B', B_OWN[t])
    return None


roots = set(EXPORTS)
roots.add(BASE + pe.OPTIONAL_HEADER.AddressOfEntryPoint)
for l in RELOC_LOCS:
    if not in_exec(l):          # pointers held in data sections only
        t = dword(l)
        if t is not None and in_exec(t):
            roots.add(t)
LIVE_BODIES = set()
LIVE_TARGETS = set()
work = list(roots)
while work:
    t = work.pop()
    if t in LIVE_TARGETS:
        continue
    LIVE_TARGETS.add(t)
    b = body_of(t)
    if b is None or b in LIVE_BODIES:
        continue
    LIVE_BODIES.add(b)
    ins = a_bodies[b[1]] if b[0] == 'A' else b_funcs[b[1]]
    for a in ins:
        d = dec(a)
        if not d:
            continue
        mn, op = d[1], d[2]
        if (mn in ('call', 'jmp') or mn.startswith('j') or mn.startswith('loop')) and op.startswith('0x'):
            try:
                work.append(int(op, 16))
            except ValueError:
                pass
        for l in range(a + 1, a + d[0] - 3):
            if l in RELOC_LOCS:
                v = dword(l)
                if v is not None and in_exec(v):
                    work.append(v)
                    k = v               # a table of code pointers inside .text (switch)
                    while k in RELOC_LOCS and in_exec(dword(k) or 0):
                        work.append(dword(k))
                        k += 4
LIVE_INS = set()
for b in LIVE_BODIES:
    LIVE_INS |= a_bodies[b[1]] if b[0] == 'A' else b_funcs[b[1]]
live_cov = bytearray(N)
for a in LIVE_INS:
    d = dec(a)
    if d and in_exec(a):
        for k in range(a - TS, min(a - TS + d[0], N)):
            live_cov[k] = 1


RAW_REL32 = collections.defaultdict(list)   # target -> source addresses (E8/E9 rel32, 0F 8x rel32)
_t = IMG[TS - BASE:TE - BASE]
for _op, _len in ((b'\xe8', 5), (b'\xe9', 5)) + tuple((bytes((0x0f, c)), 6) for c in range(0x80, 0x90)):
    _i = _t.find(_op)
    while 0 <= _i <= len(_t) - _len:
        _tg = (TS + _i + _len + int.from_bytes(_t[_i + _len - 4:_i + _len], 'little', signed=True)) & 0xFFFFFFFF
        if TS <= _tg < TE:
            RAW_REL32[_tg].append(TS + _i)
        _i = _t.find(_op, _i + 1)


def raw_refs(x):
    """Raw evidence independent of both lifters: E8/E9 rel32 byte patterns
    anywhere in the exec section that land on x, and any (unaligned) dword in
    the image equal to x."""
    pat = x.to_bytes(4, 'little')
    n, k = 0, IMG.find(pat)
    while k >= 0 and n < 50:
        n += 1
        k = IMG.find(pat, k + 1)
    return len(RAW_REL32.get(x, ())), n


def is_live(x):
    return x in LIVE_INS or x in LIVE_TARGETS


def classify(x, side):
    """side 'A' (x is an A-only start) or 'B'; returns (class, reason)."""
    other_ins = B_INS if side == 'A' else A_INS
    other_own = B_OWN if side == 'A' else A_OWN
    if not in_exec(x):
        return 'iii', 'not in an executable section (%s)' % sec_of(x)
    w = window(x)
    bad = [(a, d) for a, d in w if junk_insn(d, a)]
    coherent = not bad and w[-1][1] is not None and w[-1][1][1] in TERM
    prologue = bool(w[0][1]) and bool(PROLOGUE.match(('%s %s' % (w[0][1][1], w[0][1][2])).strip()))
    if x in RELOC_LOCS or (x - 4 in RELOC_LOCS and x + 4 in RELOC_LOCS):
        return 'iii', 'inside a relocated pointer table'
    if code_ptr_table(x):
        return 'iii', 'inside a table of code addresses (%08x %08x)' % (dword(x) or 0, dword(x + 4) or 0)
    if is_ascii(x, 12):
        return 'iii', 'ASCII string bytes'
    if bad and bad[0][0] - x < 16:
        a, d = bad[0]
        return 'iii', 'decodes to junk at +%d (%s)' % (a - x, ('%s %s' % (d[1], d[2])) if d else 'bad')
    locs = RELOC_TARGET.get(x, [])
    data_locs = [l for l in locs if reloc_kind(l) == 'data']
    code_locs = [l for l in locs if reloc_kind(l) == 'code']
    table = [l for l in data_locs if ptr_array_len(l) >= 3]
    inside_table_in_text = [l for l in table if in_exec(l)]
    refs = []
    if call_t.get(x):
        refs.append('direct call from %s' % ','.join('%08x' % c for c in sorted(call_t[x])[:2]))
    if x in EXPORTS:
        refs.append('export')
    vt = [l for l in table if not in_exec(l)]
    if vt:
        refs.append('in pointer array at %08x (len %d)' % (vt[0], ptr_array_len(vt[0])))
    inside = x in other_ins
    mid_insn = False
    if not inside and in_exec(x):
        o = x - TS
        mask = 2 if side == 'A' else 1
        if cov[o] & mask and not ins_start[o] & mask:
            mid_insn = True
    if refs and (coherent or prologue or len(w) >= 8 and not bad):
        return 'i', '; '.join(refs) + ('; prologue' if prologue else '') + ('; also inside other lifter function %08x' % other_own[x] if inside else '')
    if inside:
        e = other_own[x]
        lo, hi = main_run(b_funcs if side == 'A' else a_bodies, e)
        if not lo <= x < hi and jmp_t.get(x) and (coherent or prologue):
            return 'i', ('jump target from %08x, outside the contiguous code of other lifter function %08x '
                         '(%08x-%08x), which merged it as a tail%s' % (min(jmp_t[x]), e, lo, hi, '; prologue' if prologue else ''))
        why = []
        if jmp_t.get(x):
            why.append('jump target from %08x' % min(jmp_t[x]))
        if inside_table_in_text:
            why.append('switch-table arm (table at %08x)' % inside_table_in_text[0])
        elif data_locs:
            why.append('data pointer at %08x (EH scope/funclet or callback)' % data_locs[0])
        if code_locs:
            why.append('address taken by instruction at %08x' % code_locs[0])
        if not why:
            why.append('fall-through / tail')
        return 'ii', 'instruction of other lifter function %08x; %s' % (other_own[x], '; '.join(why))
    sw = [l for l in data_locs if in_exec(l) and ptr_array_len(l) >= 2]
    if sw and len(sw) == len(data_locs) and not call_t.get(x) and not code_locs:
        return 'ii', 'switch-case arm: only referenced from a code-pointer table inside .text at %08x' % sw[0]
    own_cnt = (A_CNT if side == 'A' else B_CNT).get(x, 0)
    if own_cnt >= 2 and not call_t.get(x) and not data_locs and not code_locs:
        return 'ii', 'also an instruction of another body of the same lifter (label inside it)'
    if mid_insn:
        return 'iv', 'in the middle of an instruction of the other lifter (overlapping decode)'
    weak = []
    if data_locs:
        weak.append('data pointer at %08x' % data_locs[0])
    if code_locs:
        weak.append('address taken by instruction at %08x' % code_locs[0])
    if jmp_t.get(x):
        weak.append('jump target from %08x' % min(jmp_t[x]))
    if weak and (coherent or prologue):
        return 'i', '; '.join(weak) + ('; prologue' if prologue else '') + '; not inside other lifter'
    if bad:
        a, d = bad[0]
        return 'iii' if not weak else 'iv', 'junk at +%d (%s)%s' % (a - x, ('%s %s' % (d[1], d[2])) if d else 'bad', '; ' + '; '.join(weak) if weak else '')
    return 'iv', ('coherent' if coherent else 'no terminator in window') + (', prologue' if prologue else '') + ', no reference found' + ('; ' + '; '.join(weak) if weak else '')


# ---------------------------------------------------------------- step 1
A = set(a_bodies)
AL = set(a_alias)
B = b_starts
res = {'module': MOD, 'a_units': len(units), 'a_gapfill_indirect': a_gapfill}
res['set'] = {
    'A_bodies': len(A), 'A_alias': len(AL), 'A_catalog': len(a_cat), 'B': len(B),
    'A_and_B': len(A & B), 'A_only': len(A - B), 'B_only': len(B - A),
    'B_and_Aalias': len(B & AL), 'B_only_vs_all_A_entries': len(B - A - AL),
    'A_bodies_not_in_catalog': len(A - set(a_cat_kind)),
    'A_instr': len(A_INS), 'B_instr': len(B_INS), 'instr_both': len(A_INS & B_INS),
}

# ---------------------------------------------------------------- step 2: byte coverage
def padding_mask():
    pad = bytearray(N)
    t = IMG[TS - BASE:TE - BASE]
    i = 0
    while i < N:
        if cov[i]:
            i += 1
            continue
        j = i
        while j < N and not cov[j]:
            j += 1
        # uncovered run [i, j)
        k = i
        while k < j:
            c = t[k]
            if c == 0xCC or c == 0x90:
                pad[k] = 1
                k += 1
                continue
            if c == 0:
                r = k
                while r < j and t[r] == 0:
                    r += 1
                if r - k >= 2:
                    for q in range(k, r):
                        pad[q] = 1
                k = r if r > k else k + 1
                continue
            # MSVC multi-byte alignment nops right before a 16-aligned address
            for pat in (b'\x8d\xa4\x24\x00\x00\x00\x00', b'\x8d\x9b\x00\x00\x00\x00', b'\x8d\x64\x24\x00',
                        b'\x8d\x49\x00', b'\x8d\x40\x00', b'\x8b\xff', b'\x8b\xc0', b'\x8d\x00'):
                if t[k:k + len(pat)] == pat and ((TS + k + len(pat)) % 4 == 0):
                    for q in range(k, k + len(pat)):
                        pad[q] = 1
                    k += len(pat)
                    break
            else:
                k += 1
        i = j
    return pad


PAD = padding_mask()
c = collections.Counter()
for i in range(N):
    v = cov[i]
    if v == 3:
        c['both'] += 1
    elif v == 1:
        c['A_only'] += 1
    elif v == 2:
        c['B_only'] += 1
    elif PAD[i]:
        c['neither_padding'] += 1
    else:
        c['neither'] += 1
res['bytes'] = dict(exec_bytes=N, **{k: c[k] for k in ('both', 'A_only', 'B_only', 'neither', 'neither_padding')})
res['bytes']['A_total'] = c['both'] + c['A_only']
lc = collections.Counter((cov[i], live_cov[i]) for i in range(N))
res['bytes']['A_only_live'] = lc[(1, 1)]
res['bytes']['A_only_dead'] = lc[(1, 0)]
res['bytes']['B_only_live'] = lc[(2, 1)]
res['bytes']['B_only_dead'] = lc[(2, 0)]
res['bytes']['both_live'] = lc[(3, 1)]
res['bytes']['both_dead'] = lc[(3, 0)]
res['live'] = {'roots': len(roots), 'live_bodies_A': sum(1 for b in LIVE_BODIES if b[0] == 'A'),
               'live_bodies_B_only': sum(1 for b in LIVE_BODIES if b[0] == 'B'),
               'A_bodies_live': sum(1 for a in A if is_live(a)), 'B_starts_live': sum(1 for a in B if is_live(a)),
               'A_only_live': sum(1 for a in A - B if is_live(a)), 'B_only_live': sum(1 for a in B - A if is_live(a)),
               'roots_not_in_any_lifter': sorted('%08x' % t for t in roots if body_of(t) is None)[:40],
               'roots_not_in_any_lifter_count': sum(1 for t in roots if body_of(t) is None),
               'roots_not_in_B': sum(1 for t in roots if t not in B_INS and t not in b_starts),
               'roots_not_in_A': sum(1 for t in roots if t not in A_INS and t not in a_bodies)}
res['bytes']['B_total'] = c['both'] + c['B_only']

# ---------------------------------------------------------------- step 3: classification
rng = random.Random('lifter-compare-' + MOD)
cls = {}
for side, S in (('A', sorted(A - B)), ('B', sorted(B - A))):
    total = len(S)
    sample = S if total <= 60 else sorted(rng.sample(S, 60))
    rows = []
    for x in sample:
        k, why = classify(x, side)
        if side == 'B' and x in AL:
            why += '; is an A alias stub into %08x' % (a_alias[x] or 0)
        rr = raw_refs(x)
        rows.append({'addr': '%08x' % x, 'class': k, 'why': why, 'live': is_live(x), 'raw_rel32': rr[0], 'raw_dword': rr[1], 'dis': describe(x)})
    lv = collections.Counter((r['class'], r['live']) for r in rows)
    cls[side + '_live'] = {'%s_%s' % (k, 'live' if v else 'dead'): n for (k, v), n in sorted(lv.items())}
    cls[side + '_all_live'] = sum(1 for x in S if is_live(x))
    cls[side + '_sample_dead_without_any_raw_ref'] = sum(1 for r in rows if not r['live'] and r['raw_rel32'] == 0 and r['raw_dword'] == 0)
    cls[side + '_sample_dead'] = sum(1 for r in rows if not r['live'])
    full = [classify(x, side) for x in S]
    cls[side + '_full_counts'] = dict(collections.Counter(k for k, _ in full))
    cls[side + '_full_iii'] = [('%08x' % x, w) for x, (k, w) in zip(S, full) if k == 'iii'][:40]
    cls[side] = {'total': total, 'sampled': len(sample), 'counts': dict(collections.Counter(r['class'] for r in rows)), 'rows': rows}
res['classify'] = cls

# ---------------------------------------------------------------- step 4: unreached clean code
def clean_runs(mask_bit):
    """Runs of >=16 bytes not covered by the lifter `mask_bit` that decode as
    clean code. Returns list of (start, length, n_insns, referenced, also_other)."""
    t = IMG[TS - BASE:TE - BASE]
    out = []
    i = 0
    while i < N:
        if cov[i] & mask_bit or PAD[i]:
            i += 1
            continue
        j = i
        while j < N and not (cov[j] & mask_bit) and not PAD[j]:
            j += 1
        # sweep [i, j)
        k = i
        while k < j:
            s = k
            n = 0
            nadd0 = 0
            ctl = 0
            while k < j:
                a = TS + k
                d = dec(a)
                if d is None or k + d[0] > j or junk_insn(d, a):
                    break
                n += 1
                if d[1] == 'add' and d[2].startswith('byte ptr [e'):
                    nadd0 += 1
                if d[1] in ('ret', 'jmp', 'call') or d[1].startswith('j'):
                    ctl += 1
                k += d[0]
            ln = k - s
            if ln >= 16 and n >= 4 and ctl >= 1 and nadd0 * 4 < n:
                lo_, hi_ = TS + s, TS + k
                ext = lambda srcs: any(not lo_ <= y < hi_ for y in srcs)  # noqa: E731
                ref = any(ext(call_t.get(q, ())) or ext(jmp_t.get(q, ())) or q in RELOC_TARGET or q in EXPORTS
                          for q in range(lo_, hi_))
                rawref = ref or any(ext(RAW_REL32.get(q, ())) for q in range(lo_, hi_))
                liveref = any(q in LIVE_TARGETS for q in range(lo_, hi_))
                other = 3 - mask_bit
                also = sum(1 for q in range(s, k) if cov[q] & other)
                out.append((TS + s, ln, n, ref, also, rawref, liveref))
            if k == s:
                k += 1
        i = j
    return out


un = {}
for side, bit in (('A', 1), ('B', 2)):
    runs = clean_runs(bit)
    runs_n = [r for r in runs if r[4] == 0]          # inside "covered by neither"
    runs_o = [r for r in runs if r[4] > 0]           # overlapping bytes the other lifter covers
    un[side] = {
        'runs': len(runs), 'bytes': sum(r[1] for r in runs),
        'bytes_covered_by_other': sum(r[4] for r in runs),
        'runs_in_neither': len(runs_n), 'bytes_in_neither': sum(r[1] for r in runs_n),
        'referenced_runs': sum(1 for r in runs if r[3]), 'referenced_bytes': sum(r[1] for r in runs if r[3]),
        'raw_referenced_runs': sum(1 for r in runs if r[5]), 'raw_referenced_bytes': sum(r[1] for r in runs if r[5]),
        'live_referenced_runs': sum(1 for r in runs if r[6]), 'live_referenced_bytes': sum(r[1] for r in runs if r[6]),
        'unreferenced_bytes_in_neither': sum(r[1] for r in runs if not r[5] and r[4] == 0),
        'top5': [{'addr': '%08x' % r[0], 'len': r[1], 'insns': r[2], 'referenced': r[3],
                  'bytes_other_covers': r[4], 'raw_referenced': r[5], 'live_referenced': r[6], 'dis': describe(r[0], 4)} for r in sorted(runs, key=lambda r: -r[1])[:5]],
    }
res['unreached'] = un


def neither_runs():
    out = []
    i = 0
    while i < N:
        if cov[i] or PAD[i]:
            i += 1
            continue
        j = i
        while j < N and not cov[j] and not PAD[j]:
            j += 1
        nrel = sum(1 for q in range(i, j) if TS + q in RELOC_LOCS)
        out.append((TS + i, j - i, nrel, code_ptr_table(TS + i)))
        i = j
    return out


nr = neither_runs()
res['neither_runs'] = {'count': len(nr), 'bytes': sum(r[1] for r in nr),
                       'bytes_with_reloc_inside': sum(r[1] for r in nr if r[2]),
                       'bytes_code_ptr_table_start': sum(r[1] for r in nr if r[3]),
                       'top10': [{'addr': '%08x' % r[0], 'len': r[1], 'relocs_inside': r[2], 'ptr_table': r[3],
                                  'dis': describe(r[0], 4)} for r in sorted(nr, key=lambda r: -r[1])[:10]]}

# ---------------------------------------------------------------- step 6 support
res['a_unimpl'] = dict(collections.Counter(m for m, _ in a_unimpl))
res['a_unimpl_sites'] = [(m, '%08x' % a, describe(a, 3), '%08x' % A_OWN.get(a, 0), a in B_INS, is_live(a)) for m, a in a_unimpl]
_g = collections.defaultdict(lambda: [0, 0, 0])
for m, a in a_unimpl:
    _g[m][0] += 1
    _g[m][1] += a in B_INS
    _g[m][2] += is_live(a)
res['a_unimpl_groups'] = {m: {'sites': v[0], 'also_B_instr': v[1], 'live': v[2]} for m, v in _g.items()}


# ---------------------------------------------------------------- probes (CryInput spots)
def probe(x, n=None):
    o = x - TS
    r = {'addr': '%08x' % x,
         'A_body': x in A, 'A_alias': x in AL, 'A_catalog_kind': a_cat_kind.get(x),
         'A_catalog_end': ('%08x' % a_cat_end[x]) if x in a_cat_end else None,
         'A_instr': x in A_INS, 'A_owner': '%08x' % A_OWN[x] if x in A_OWN else None,
         'B_start': x in B, 'B_instr': x in B_INS, 'B_owner': '%08x' % B_OWN[x] if x in B_OWN else None,
         'reloc_targets': ['%08x' % l for l in RELOC_TARGET.get(x, [])],
         'call_from': ['%08x' % c for c in sorted(call_t.get(x, ()))], 'jmp_from': ['%08x' % c for c in sorted(jmp_t.get(x, ()))],
         'dis': describe(x, 6)}
    if n:
        r['range_len'] = n
        r['A_instr_in_range'] = sum(1 for a in A_INS if x <= a < x + n)
        r['B_instr_in_range'] = sum(1 for a in B_INS if x <= a < x + n)
        r['A_bytes_in_range'] = sum(1 for q in range(o, o + n) if cov[q] & 1)
        r['B_bytes_in_range'] = sum(1 for q in range(o, o + n) if cov[q] & 2)
        r['A_bodies_in_range'] = ['%08x' % a for a in sorted(A) if x <= a < x + n][:5]
        r['A_unimpl_in_range'] = dict(collections.Counter(m for m, a in a_unimpl if x <= a < x + n))
        mn = collections.Counter(dec(a)[1] for a in A_INS if x <= a < x + n and dec(a))
        r['A_top_mnemonics_in_range'] = mn.most_common(5)
    return r


if MOD.lower().startswith('cryinput'):
    res['probes'] = [probe(0x3351F4A0, 4096), probe(0x335075D2), probe(0x33507569)]

_r, i = [], 0
while i < N:
    if cov[i] == 1 and live_cov[i]:
        j = i
        while j < N and cov[j] == 1 and live_cov[j]:
            j += 1
        _r.append((TS + i, j - i))
        i = j
    else:
        i += 1
res['A_only_live_runs'] = [('%08x' % a, n, describe(a, 3)) for a, n in sorted(_r, key=lambda r: -r[1])[:8]]
# both lifters cover it but the closure does not reach it: list the functions
bd = collections.Counter()
for i in range(N):
    if cov[i] == 3 and not live_cov[i] and ins_start[i]:
        b = body_of(TS + i)
        bd[b[1] if b else None] += (dec(TS + i) or (1,))[0]
res['both_dead_top'] = [('%08x' % (k or 0), n, len(RELOC_TARGET.get(k, [])), raw_refs(k) if k else None, describe(k, 3) if k else '') for k, n in bd.most_common(8)]
json.dump(res, open(OUT, 'w'), indent=1)
print(MOD, json.dumps(res['set']), json.dumps(res['bytes']))
