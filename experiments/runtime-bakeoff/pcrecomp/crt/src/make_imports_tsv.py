#!/usr/bin/env python3
"""imports.tsv: dll, function, status_in_runtime (implemented/stubbed/missing in win32hle as shipped, by
pcrecomp_match.py's rules), implemented_by_you (yes: a shim in src/crt_shims.c answers it), called_in_tests
(yes: the DLL itself called it during attach + T01..T19 + detach, from the --trace run; calls that our own W
shims make to win32hle's A functions are subtracted).
usage: make_imports_tsv.py imports_raw.txt imports_match.txt src/crt_shims.c logs/api_counts.txt out.tsv"""
import re, sys
raw, match, shims, counts, out = sys.argv[1:6]
status = {}
for l in open(match):
    m = re.match(r'^(\w+)\s+(\S+)\s+(impl|stub)\s', l)
    if m: status[m.group(2)] = {'impl': 'implemented', 'stub': 'stubbed'}[m.group(3)]
mine = set(re.findall(r'\{\s*"([^"]+)",\s*\w+\s*\}', open(shims).read()))
cnt = {}
for l in open(counts):
    n, name = l.split()
    cnt[name] = int(n)
# our W shims call these A functions once per call (GetCommandLineW: once in all)
deleg = {'CreateFileA': 'CreateFileW', 'FindFirstFileA': 'FindFirstFileW', 'FindNextFileA': 'FindNextFileW',
         'GetModuleFileNameA': 'GetModuleFileNameW', 'GetVersionExA': 'GetVersionExW',
         'SetEnvironmentVariableA': 'SetEnvironmentVariableW', 'GetEnvironmentStringsA': 'GetEnvironmentStringsW',
         'GetEnvironmentVariableA': 'GetEnvironmentVariableW', 'GetModuleHandleA': 'GetModuleHandleW',
         'DeleteFileA': 'DeleteFileW', 'GetFileAttributesA': 'GetFileAttributesW', 'GetFullPathNameA': 'GetFullPathNameW',
         'GetCurrentDirectoryA': 'GetCurrentDirectoryW', 'GetLocaleInfoA': 'GetLocaleInfoW'}
direct = dict(cnt)
for a, w in deleg.items():
    if a in direct: direct[a] -= min(direct[a], cnt.get(w, 0))
if 'GetCommandLineA' in direct and cnt.get('GetCommandLineW'): direct['GetCommandLineA'] -= 1
with open(out, 'w') as o:
    o.write('dll\tfunction\tstatus_in_runtime\timplemented_by_you\tcalled_in_tests\n')
    for l in open(raw):
        dll, fn = l.rstrip('\n').split('\t')
        st = status.get(fn, 'missing')
        o.write('%s\t%s\t%s\t%s\t%s\n' % (dll, fn, st, 'yes' if fn in mine else 'no', 'yes' if direct.get(fn, 0) > 0 else 'no'))
