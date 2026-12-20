#!/usr/bin/env python3
"""build.py: incremental compile + link of the server, bin/crysis-server in the port folder.

Sources: every build/gen/*.c named in build/gen.new (the last translation), the toolkit runtime
(toolkit/runtime/cpu/fpu.c and toolkit/runtime/win32/*.c except win.c, the only file that needs SDL3), and
src/winapi, src/net, src/port. A source is recompiled only when the content hash of the source, of every
header it used last time (gcc -MD) or of the compile flags changed. Per-file compile logs in
build/obj/<name>.log, link log in logs/link.log.
Environment: OPT (default -O1), JOBS (default 6). Run inside the sandbox:
    bash sbx.sh --rw "$PWD" -- python3 scripts/build.py
"""
import glob
import hashlib
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

S = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
T = S + '/toolkit'
GEN = S + '/build/gen'
OBJ = S + '/build/obj'
OPT = os.environ.get('OPT', '-O1')
JOBS = int(os.environ.get('JOBS', '6'))
os.makedirs(OBJ, exist_ok=True)
os.makedirs(S + '/bin', exist_ok=True)
os.makedirs(S + '/logs', exist_ok=True)
CF = ['-std=gnu11', OPT, '-fno-strict-aliasing', '-frounding-math', '-w', '-DCPU_FAST_MEM', '-I' + S + '/src/port',
      '-I' + T + '/runtime/win32', '-I' + T + '/runtime/cpu', '-I' + T + '/runtime/rewrite', '-I' + S + '/src/winapi',
      '-I' + S + '/src/net', '-I' + GEN]
gen_new = sorted(os.path.basename(f) for f in glob.glob(S + '/build/gen.new/*.c'))
if not gen_new:
    sys.exit('build/gen.new has no .c files: run scripts/translate.sh first')
srcs = [(GEN + '/' + b, 'gen_' + b[:-2]) for b in gen_new]
srcs += [(T + '/runtime/cpu/fpu.c', 'cpu_fpu')]
srcs += [(f, 'rt_' + os.path.basename(f)[:-2]) for f in sorted(glob.glob(T + '/runtime/win32/*.c'))
         if not f.endswith('/win.c')]
for d in ('winapi', 'net', 'port'):
    srcs += [(f, d + '_' + os.path.basename(f)[:-2]) for f in sorted(glob.glob(S + '/src/%s/*.c' % d))]
hcache = {}


def fh(p):
    if p not in hcache:
        try:
            hcache[p] = hashlib.sha256(open(p, 'rb').read()).hexdigest()
        except OSError:
            hcache[p] = 'missing'
    return hcache[p]


def deps(d):
    try:
        txt = open(d).read().replace('\\\n', ' ')
    except OSError:
        return None
    return sorted(set(txt.split(':', 1)[1].split()))


def key(src, name):
    ds = deps('%s/%s.d' % (OBJ, name))
    if ds is None:
        return None
    h = hashlib.sha256((' '.join(CF)).encode())
    for p in [src] + ds:
        h.update((p + fh(p)).encode())
    return h.hexdigest()


def one(item):
    src, name = item
    o = '%s/%s.o' % (OBJ, name)
    st = '%s/%s.stamp' % (OBJ, name)
    k = key(src, name)
    if k and os.path.exists(o) and os.path.exists(st) and open(st).read() == k:
        return name, 'up-to-date'
    r = subprocess.run(['gcc'] + CF + ['-MD', '-MF', '%s/%s.d' % (OBJ, name), '-c', src, '-o', o],
                       capture_output=True, text=True)
    open('%s/%s.log' % (OBJ, name), 'w').write(r.stdout + r.stderr)
    if r.returncode:
        for f in (o, st):
            if os.path.exists(f):
                os.remove(f)
        return name, 'FAILED'
    hcache.pop(src, None)
    open(st, 'w').write(key(src, name))
    return name, 'compiled'


with ThreadPoolExecutor(JOBS) as ex:
    res = list(ex.map(one, srcs))
fails = [n for n, s in res if s == 'FAILED']
print('sources %d, compiled %d, up-to-date %d, failed %d' % (len(res), sum(s == 'compiled' for n, s in res),
      sum(s == 'up-to-date' for n, s in res), len(fails)))
for n in fails:
    print('FAILED', n)
    print(open('%s/%s.log' % (OBJ, n)).read()[:3000])
if fails:
    sys.exit(1)
objs = ['%s/%s.o' % (OBJ, n) for _, n in srcs]
# host-side wrappers: src/winapi (TEB/PEB fields, FLS callbacks at thread end, statically initialised critical
# sections) and src/net (socket handles and overlapped I/O)
WRAP = ['-Wl,--wrap=' + w for w in ('tls_thread_init', 'tls_thread_end', 'w_KERNEL32_EnterCriticalSection',
        'w_KERNEL32_TryEnterCriticalSection', 'w_KERNEL32_LeaveCriticalSection', 'w_KERNEL32_CloseHandle',
        'w_KERNEL32_CancelIo', 'w_KERNEL32_GetOverlappedResult', 'w_KERNEL32_DeviceIoControl')]
r = subprocess.run(['gcc', '-rdynamic'] + WRAP + ['-o', S + '/bin/crysis-server'] + objs +
                   ['-pthread', '-lm', '-ldl', '-lz'], capture_output=True, text=True)
open(S + '/logs/link.log', 'w').write(r.stdout + r.stderr)
print('link rc', r.returncode)
print((r.stdout + r.stderr)[:4000])
sys.exit(r.returncode)
