# silent_check.py - look for lifted instructions that produced no C statement.
# usage: python3 silent_check.py <gen_dir>      Environment: none required.
#
# For every lifted instruction, look at the text on its line before its address comment.
# If that text is empty or only comments/';', record it as "no statement on its own line" and
# show the next non-comment line, so a human can tell lazy-flag emission (cmp/test) from a skip.
import re, sys, glob, collections
# Bug fix (2026-12 verification): the operand part was [^*]*, which skipped every
# instruction whose operands contain '*' (scaled-index addressing). Now matched lazily.
pat = re.compile(r'/\* 0x([0-9A-F]{8}): ((?:(?:rep|repe|repne|repz|repnz|lock) )?[a-z0-9]+)(.*?)\*/')
empty = collections.Counter(); total = collections.Counter(); sample = {}
for fn in sorted(glob.glob(sys.argv[1] + '/recomp_0*.c')):
    lines = open(fn).read().split('\n')
    for i, line in enumerate(lines):
        for m in pat.finditer(line):
            mn = m.group(2); total[mn] += 1
            pre = line[:m.start()]
            code = re.sub(r'/\*.*?\*/', '', pre).replace(';', '').replace('{','').replace('}','').strip()
            if not code:
                nxt = lines[i + 1].strip() if i + 1 < len(lines) else ''
                follows = bool(nxt) and not nxt.startswith('L_') and not pat.search(nxt) and not nxt.startswith('/*')
                key = (mn, follows)
                empty[key] += 1
                sample.setdefault(key, (line.strip()[:140], nxt[:100]))
print('%-14s %8s %8s %s' % ('mnemonic', 'total', 'no-stmt', 'followed-by-code'))
for (mn, fol), n in sorted(empty.items(), key=lambda kv: -kv[1]):
    print('%-14s %8d %8d %-5s | %s || next: %s' % (mn, total[mn], n, fol, *sample[(mn, fol)]))
