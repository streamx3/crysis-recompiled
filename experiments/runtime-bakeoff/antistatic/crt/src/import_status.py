#!/usr/bin/env python3
"""import_status.py GEN AS_RUNTIME_WIN32 PORTDIR CALLED.txt OUT.tsv: classify every host import of the
translation (gen/table.c) as implemented / stubbed / missing in the shipped runtime, by finding the
definition of its symbol w_DLL_name in runtime/win32/*.c (API, API_WEAK, API_CDECL, HOSTFN, direct
definitions, alias macros as expanded by a regex). 'stubbed': the body found is a single return of a
constant (or SetLastError + return constant) with no other statement. Also notes whether my port
defines it (src/port/*.c) and whether a trace of the tests called it. Reads only."""
import sys, re, os, glob
gen, rt, port, called_f, out = sys.argv[1:6]
imps = re.findall(r'\{0x[0-9a-f]+u, "([^"]+)", "([^"]+)"', open(gen + '/table.c').read())
if not imps:
    imps = re.findall(r'"([A-Za-z0-9_.]+)", "([^"]+)"', open(gen + '/table.c').read())
def sym(dll, name):
    d = re.sub(r'\.dll$', '', dll, flags=re.I).upper()
    return 'w_%s_%s' % (re.sub(r'[^A-Za-z0-9]', '_', d), re.sub(r'[^A-Za-z0-9]', '_', name.lstrip('#')))
def defs(files):
    found = {}
    for fn in files:
        src = open(fn, errors='replace').read()
        for m in re.finditer(r'^\s*(API|API_WEAK|API_CDECL)\(\s*(\w+)\s*,\s*(\w+)[^)]*\)\s*\{', src, re.M):
            s = 'w_%s_%s' % (m.group(2), m.group(3))
            # body: up to matching brace
            i = m.end(); depth = 1
            while depth and i < len(src):
                depth += {'{': 1, '}': -1}.get(src[i], 0); i += 1
            body = src[m.end():i - 1]
            found.setdefault(s, (fn, body, m.group(1)))
        for m in re.finditer(r'HOSTFN\(\s*(w_\w+)', src):
            found.setdefault(m.group(1), (fn, '?', 'HOSTFN'))
        for m in re.finditer(r'^void (w_\w+)\(CPU \*c\)\s*\{', src, re.M):
            found.setdefault(m.group(1), (fn, '?', 'direct'))
        for m in re.finditer(r'^\s*(\w+_ALIAS|ALIAS\w*)\(\s*(\w+)\s*,\s*(\w+)', src, re.M):
            found.setdefault('w_%s_%s' % (m.group(2), m.group(3)), (fn, '?', m.group(1)))
    return found
rtd = defs(sorted(glob.glob(rt + '/*.c')))
pd = defs(sorted(glob.glob(port + '/*.c')))
called = set(l.strip() for l in open(called_f)) if os.path.exists(called_f) else set()
def stubby(body):
    b = re.sub(r'/\*.*?\*/|//[^\n]*', '', body, flags=re.S)
    b = re.sub(r'\(void\)\s*\w+\s*;', '', b).strip()
    stmts = [s.strip() for s in b.split(';') if s.strip()]
    stmts = [s for s in stmts if not re.match(r'set_last_error\(|logmsg\(|api_trace', s)]
    return len(stmts) == 1 and re.match(r'return\s+[-\w()x]+$', stmts[0]) is not None
rows = []
for dll, name in imps:
    s = sym(dll, name)
    if s in rtd:
        fn, body, kind = rtd[s]
        st = 'stubbed' if body != '?' and stubby(body) else 'implemented'
        where = '%s:%s' % (os.path.basename(fn), kind)
    else:
        st, where = 'missing', ''
    if name in ('EnterCriticalSection', 'TryEnterCriticalSection', 'LeaveCriticalSection'):
        where += ' (wrapped by src/port/static_cs.c: lazy init of static sections)'
    rows.append((dll.lower(), name, st, 'yes' if s in pd else 'no', 'yes' if name in called else 'no', where))
with open(out, 'w') as f:
    f.write('dll\tfunction\tstatus_in_runtime\timplemented_by_you\tcalled_in_tests\truntime_definition\n')
    for r in sorted(rows): f.write('\t'.join(r) + '\n')
from collections import Counter
print(Counter((r[0], r[2]) for r in rows))
print('by me:', sum(r[3] == 'yes' for r in rows), 'called:', sum(r[4] == 'yes' for r in rows))
