"""Mnemonic census of 32-bit pcrecomp output (each lifted instruction carries a
`/* 0xVA: mnem ops */` comment), plus a check for instructions whose emitted
line holds no C statement (possible silent skip), plus the handler set
statically extracted from lift32.py/lift32_sse.py.

Merged from the CryInput-32 census.py and the CrySystem-32 census_gen.py (which
also wrote the lifted-address map that coverage.py reads; use --addrs-out).

Bug fix (2026-12 verification): the original comment regexes used `[^*]*` for the
operands, so any instruction whose operands contain '*' (scaled-index addressing
such as [eax*4+0x10]) was not counted. The operand part is now matched lazily up
to the closing '*/'. Indirect jmps that drive32 emits without an address comment
(`_itail_tgt = ...; goto _ljump`) are still not counted by any comment-based census.

usage: python3 census.py <gen_dir> <out.json> [--addrs-out lifted_addrs.json]
                         [--lifter lift32.py lift32_sse.py]
  --lifter defaults to $PCRECOMP/tools/lift/lift32.py and lift32_sse.py.
Environment: PCRECOMP (required unless --lifter is given).
"""
import collections, json, os, re, sys

args = sys.argv[1:]
addrs_out = None
lifter = None
if '--addrs-out' in args:
    i = args.index('--addrs-out'); addrs_out = args[i + 1]; del args[i:i + 2]
if '--lifter' in args:
    i = args.index('--lifter'); lifter = args[i + 1:i + 3]; del args[i:i + 3]
if len(args) != 2:
    sys.exit(__doc__)
gen, outp = args
if lifter is None:
    P = os.environ.get('PCRECOMP')
    if not P:
        sys.exit('error: environment variable PCRECOMP is not set (or pass --lifter lift32.py lift32_sse.py)')
    lifter = [os.path.join(P, 'tools', 'lift', 'lift32.py'), os.path.join(P, 'tools', 'lift', 'lift32_sse.py')]
l32, lsse = lifter

# fixed: operands matched with (.*?) instead of [^*]* (see header)
CMT = re.compile(r'/\* 0x([0-9A-F]{8}): ((?:(?:rep|repe|repne|repz|repnz|lock) )?[a-z0-9]+)\b(.*?)\*/')
PREFIXES = {'rep', 'repe', 'repne', 'repz', 'repnz', 'lock'}
total = collections.Counter(); uniq = {}; commentonly = collections.Counter(); co_examples = {}
unimpl = collections.Counter()
for fn in sorted(os.listdir(gen)):
    if not fn.endswith('.c'): continue
    for line in open(os.path.join(gen, fn)):
        if 'UNIMPLEMENTED:' in line:
            m = re.search(r'UNIMPLEMENTED: (\S+)', line); unimpl[m.group(1)] += 1
        m = CMT.search(line)
        if not m: continue
        va = int(m.group(1), 16); mn = m.group(2)
        total[mn] += 1; uniq[va] = mn
        code = re.sub(r'/\*.*?\*/', '', line).strip()
        if code in ('', ';'):
            commentonly[mn] += 1; co_examples.setdefault(mn, line.strip()[:160])
ucount = collections.Counter(uniq.values())
src = open(l32).read() + open(lsse).read()
lits = set(re.findall(r"'([a-z][a-z0-9]{1,11})'", src))
def handled(mn):
    parts = mn.split()
    base = parts[-1]
    return base in lits or any(base.startswith(p) for p in ('prefetch',))
no_handler = {mn: c for mn, c in ucount.items() if not handled(mn)}
res = dict(emitted_instruction_lines=sum(total.values()), unique_instruction_vas=len(uniq),
           distinct_mnemonics=len(ucount), census_unique=dict(ucount.most_common()),
           unimplemented_markers=dict(unimpl), comment_only_lines=dict(commentonly.most_common()),
           comment_only_examples=co_examples, mnemonics_without_literal_in_lifter=no_handler)
json.dump(res, open(outp, 'w'), indent=1)
if addrs_out:
    # address -> mnemonic map, the format coverage.py reads (was census_gen.py's output)
    json.dump({'%08X' % a: s for a, s in uniq.items()}, open(addrs_out, 'w'))
print('emitted instr lines', res['emitted_instruction_lines'], 'unique VAs', len(uniq), 'distinct mnemonics', len(ucount))
print('UNIMPLEMENTED markers:', dict(unimpl))
print('comment-only lines by mnemonic:', dict(commentonly.most_common()))
print('mnemonics with no string literal in lifter source:', no_handler)
print('census:', ' '.join('%s:%d' % kv for kv in ucount.most_common()))
