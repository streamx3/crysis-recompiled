#!/usr/bin/env python3
"""pcrecomp_match.py WIN32HLE_DIR API_LIST MISSING_OUT
Read-only matcher: which of the traced APIs (API_LIST: one 'provider.Function' per line, e.g. the 229
functions of the headless-server trace) pcrecomp's win32hle registers a shim for.
WIN32HLE_DIR is $PCRECOMP/runtime/win32hle (the bake-off used pcrecomp commit 5c61db4). Prints the
per-provider table and every match to stdout; writes the missing list to MISSING_OUT.
Reads pcrecomp/runtime/win32hle/*.c (not *_selftest.c) as text; never imports/executes them.
Rules (re-checkable):
 1. Shim names = every {"Name", fn} entry and every SHIM2(ord,"Name",fn)/AUT(ord,"Name",fn) inside a
    'const win32hle_shim win32hle_X[] = {' table, to its closing '};'.
    wsock32.c: only the Linux table (one table, shared); the _WIN32 branch's function bodies (lines
    before the '#else' at the end of the _WIN32 block) are ignored when locating bodies.
    bink.c: has 3 tables (ffmpeg/non-ffmpeg/web variants) - irrelevant to the 229 APIs.
 2. Binding is by bare function name; the DLL name is ignored for by-name imports
    (pe_loader.c:135-136 -> hle_resolve strcmp on name, host_lite.c:306-309). So a trace entry
    'dll.Func' matches if 'Func' equals a shim name exactly (case-sensitive).
 3. Body classification: the C function 'static void fn(void) {...}' named in the table is located
    (first definition after skipping the _WIN32 block of wsock32.c). Comments stripped. If every
    statement is one of RET(<literal>,<n>) / RETV(<n>) / g_last_error = <literal> /
    hle_set_last_error(<literal or MACRO>) and the body never reads A32/APTR/ASTR, it is 'stub';
    otherwise 'impl' (which may still be partial).
"""
import re, sys, os, glob, json
if len(sys.argv) != 4:
    sys.exit(__doc__)
ROOT = sys.argv[1]
API = sys.argv[2]
OUT = sys.argv[3]
files = sorted(f for f in glob.glob(os.path.join(ROOT, '*.c')) if not f.endswith('_selftest.c'))
shims = {}   # name -> list of (file, line, fn)
bodies = {}  # (file, fn) -> body text
def strip_comments(s):
    s = re.sub(r'/\*.*?\*/', ' ', s, flags=re.S)
    return re.sub(r'//[^\n]*', ' ', s)
for f in files:
    raw = open(f, encoding='utf-8', errors='replace').read()
    lines = raw.split('\n')
    base = os.path.basename(f)
    # skip the _WIN32 block in wsock32.c for body lookup
    text_for_bodies = raw
    if base == 'wsock32.c':
        i = raw.index('#else\n#define _GNU_SOURCE')
        text_for_bodies = re.sub(r'[^\n]', ' ', raw[:i]) + raw[i:]
    # tables
    for m in re.finditer(r'const win32hle_shim win32hle_\w+\[\]\s*=\s*\{', raw):
        start = m.end()
        end = raw.index('};', start)
        tbl = raw[start:end]
        lineno0 = raw.count('\n', 0, start) + 1
        for e in re.finditer(r'\{\s*"([^"]+)"\s*,\s*(\w+)\s*\}|(?:SHIM2|AUT)\(\s*\w+\s*,\s*"([^"]+)"\s*,\s*(\w+)\s*\)', tbl):
            name = e.group(1) or e.group(3); fn = e.group(2) or e.group(4)
            ln = lineno0 + tbl.count('\n', 0, e.start())
            shims.setdefault(name, []).append((base, ln, fn))
    # bodies: static void fn(void) { ... } (brace matching)
    tb = text_for_bodies
    for m in re.finditer(r'(?:static\s+)?void\s+(\w+)\s*\(\s*void\s*\)\s*\{', tb):
        fn = m.group(1)
        if (base, fn) in bodies: continue
        i = m.end(); depth = 1
        while depth and i < len(tb):
            c = tb[i]
            if c == '{': depth += 1
            elif c == '}': depth -= 1
            i += 1
        bodies[(base, fn)] = (tb.count('\n', 0, m.start()) + 1, tb[m.end():i-1])
    # macro-generated function definitions (#define X(fn,n) static void fn(void){...})
    for m in re.finditer(r'^\s*#define\s+(\w+)\(([^)]*)\)\s*static void\s+\w+\s*\(void\)\s*\{(.*)\}\s*$', tb, re.M):
        pass
STUB_STMT = re.compile(r'^(RET\(\s*(0x[0-9A-Fa-f]+u?|\d+u?)\s*,\s*\d+\s*\)|RETV\(\s*\d+\s*\)|g_last_error\s*=\s*(0x[0-9A-Fa-f]+u?|\d+u?|[A-Z_]+)|hle_set_last_error\(\s*(0x[0-9A-Fa-f]+u?|\d+u?|[A-Z_]+)\s*\))$')
def classify(base, fn):
    b = bodies.get((base, fn))
    if b is None: return 'body-not-found', None
    ln, body = b
    s = strip_comments(body)
    if re.search(r'\bA32\b|\bAPTR\b|\bASTR\b', s): return 'impl', ln
    stmts = [x.strip() for x in s.replace('\n', ' ').split(';') if x.strip()]
    if stmts and all(STUB_STMT.match(x) for x in stmts): return 'stub', ln
    return 'impl', ln
apis = [l.strip() for l in open(API) if l.strip()]
res = []
for a in apis:
    dll, fn = a.split('.', 1)
    if fn in shims:
        base, ln, cfn = shims[fn][0]
        cls, bl = classify(base, cfn)
        res.append((dll, fn, cls, '%s:%d' % (base, ln), cfn, bl))
    else:
        res.append((dll, fn, 'missing', '', '', None))
from collections import defaultdict
summ = defaultdict(lambda: defaultdict(int))
for dll, fn, cls, *_ in res:
    summ[dll][cls] += 1; summ['TOTAL'][cls] += 1
print('provider\ttotal\timpl\tstub\tmissing')
for dll in sorted(summ, key=lambda d: (d == 'TOTAL', d)):
    s = summ[dll]; t = sum(s.values())
    print('%s\t%d\t%d\t%d\t%d' % (dll, t, s['impl'], s['stub'], s['missing']))
print()
for r in res:
    if r[2] != 'missing':
        print('%-9s %-40s %-5s table %-22s fn %s body line %s' % (r[0], r[1][:40], r[2], r[3], r[4], r[5]))
with open(OUT, 'w') as o:
    o.write('# pcrecomp 5c61db4 runtime/win32hle: traced APIs (api-unique.txt) with NO shim registered under that name\n')
    o.write('# method: pcrecomp_match.py in this folder (exact bare-name match against win32hle shim tables)\n')
    for r in res:
        if r[2] == 'missing': o.write('%s.%s\n' % (r[0], r[1]))
