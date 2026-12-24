#!/usr/bin/env python3
"""build.py: incremental compile and link of the client program bin/crysis-client from the staged client folder.
Sources: build/gen/*.c (the translation, scripts/translate.sh), toolkit/runtime/cpu/fpu.c, the Direct3D 9 bridge
(toolkit/runtime/d3d9/d3d9.c, d3d9_msaa.c, d3d9_inv.c and build/d3d9gen/d3d9_gen.c from scripts/d3d9gen.sh; compiled
with -I runtime/d3d9 -I build/d3d9gen -I <DXVK>/include/dxvk and -DPORT_D3D9_KEEP_ASPECT=1, the bridge's sources only),
every toolkit/runtime/win32/*.c including win.c (the SDL3 window, input and sound layer; pad.c with
-DPORT_PAD_JOYS=-1), and src/winapi, src/net, src/winapi_client, src/port. Links against SDL3 (libSDL3.so.0) with
RUNPATH $ORIGIN/lib; scripts/stage_libs.sh puts libSDL3.so.0 and DXVK's libdxvk_d3d9.so.0 into bin/lib.
A source is recompiled only when it, a header it used (gcc -MD) or its flags changed. Env: OPT (-O1), JOBS (8),
OUT (bin/crysis-client), KEEP_ASPECT (1), GEN (build/gen), CRYSIS_DEPS or CRYSIS_BAKE (where SDL3 and DXVK were
installed, see scripts/common.sh). Run inside the sandbox:  bash sbx.sh --rw "$PWD" -- python3 scripts/build.py
This file is the build script of the work builds (port/client/merged2, and port/client/deathfix, whose copy differs
from merged2's only in its folder) with its folder paths replaced by these variables; the flags, the source list and
the link line are the same."""
import hashlib, os, subprocess, sys, glob
from concurrent.futures import ThreadPoolExecutor
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))   # the staged client folder
if 'CRYSIS_DEPS' in os.environ: DEPS = os.environ['CRYSIS_DEPS']
elif 'CRYSIS_BAKE' in os.environ: DEPS = os.environ['CRYSIS_BAKE'] + '/deps'
else: DEPS = os.environ['CRYSIS_WORK'] + '/bakeoff/deps'   # (as scripts/common.sh)
DXVK = DEPS + '/dxvk/install'
T = B + '/toolkit'; GEN = os.environ.get('GEN', B + '/build/gen'); OBJ = B + '/build/obj'
SDL = DEPS + '/sdl3/install-shared'
OPT = os.environ.get('OPT', '-O1'); JOBS = int(os.environ.get('JOBS', '8'))
OUT = os.environ.get('OUT', B + '/bin/crysis-client')
os.makedirs(OBJ, exist_ok=True); os.makedirs(B + '/bin', exist_ok=True); os.makedirs(B + '/logs', exist_ok=True)
CF = ['-std=gnu11', OPT, '-fno-strict-aliasing', '-frounding-math', '-w', '-DCPU_FAST_MEM', '-I' + B + '/src/port',
      '-I' + T + '/runtime/win32', '-I' + T + '/runtime/cpu', '-I' + T + '/runtime/rewrite', '-I' + B + '/src/winapi',
      '-I' + B + '/src/net', '-I' + B + '/src/winapi_client', '-I' + SDL + '/include', '-I' + GEN]
D3DINC = ['-I' + T + '/runtime/d3d9', '-I' + B + '/build/d3d9gen', '-I' + DXVK + '/include/dxvk']   # the bridge's sources only
# option A: letterbox, not stretch; only runtime/d3d9/d3d9.c reads it, so it is
# given to the bridge's sources only (the 620 generated objects keep their compile key)
if os.environ.get('KEEP_ASPECT', '1') == '1': D3DINC += ['-DPORT_D3D9_KEEP_ASPECT=1']
srcs = [(f, 'gen_' + os.path.basename(f)[:-2]) for f in sorted(glob.glob(GEN + '/*.c'))]
srcs += [(T + '/runtime/cpu/fpu.c', 'cpu_fpu')]
srcs += [(T + '/runtime/d3d9/' + f + '.c', 'd3d9_' + f) for f in ('d3d9', 'd3d9_msaa', 'd3d9_inv')]
srcs += [(B + '/build/d3d9gen/d3d9_gen.c', 'd3d9_gen')]
srcs += [(f, 'rt_' + os.path.basename(f)[:-2]) for f in sorted(glob.glob(T + '/runtime/win32/*.c'))]
for d in ('winapi', 'net', 'winapi_client', 'port'):
    srcs += [(f, d + '_' + os.path.basename(f)[:-2]) for f in sorted(glob.glob(B + '/src/%s/*.c' % d))]
hcache = {}
def fh(p):
    if p not in hcache:
        try: hcache[p] = hashlib.sha256(open(p, 'rb').read()).hexdigest()
        except OSError: hcache[p] = 'missing'
    return hcache[p]
def deps(d):
    try: txt = open(d).read().replace('\\\n', ' ')
    except OSError: return None
    return sorted(set(txt.split(':', 1)[1].split()))
# the DirectInput joystick comes with the first controller and goes with the last (pad.c's
# PORT_PAD_JOYS -1): Windows lists no joystick when none is plugged in. Only pad.c reads it; port.h (read by every
# generated file) is not changed, so the generated objects keep their compile key.
PADDEF = ['-DPORT_PAD_JOYS=-1']
def flags(name): return CF + (D3DINC if name.startswith('d3d9_') else []) + (PADDEF if name == 'rt_pad' else [])
def key(src, name):
    ds = deps('%s/%s.d' % (OBJ, name))
    if ds is None: return None
    h = hashlib.sha256((' '.join(flags(name))).encode())
    for p in [src] + ds: h.update((p + fh(p)).encode())
    return h.hexdigest()
def one(item):
    src, name = item
    o = '%s/%s.o' % (OBJ, name); st = '%s/%s.stamp' % (OBJ, name)
    k = key(src, name)
    if k and os.path.exists(o) and os.path.exists(st) and open(st).read() == k:
        return name, 'up-to-date'
    r = subprocess.run(['gcc'] + flags(name) + ['-MD', '-MF', '%s/%s.d' % (OBJ, name), '-c', src, '-o', o],
                       capture_output=True, text=True)
    open('%s/%s.log' % (OBJ, name), 'w').write(r.stdout + r.stderr)
    if r.returncode:
        for f in (o, st):
            if os.path.exists(f): os.remove(f)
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
    print('FAILED', n); print(open('%s/%s.log' % (OBJ, n)).read()[:3000])
if fails: sys.exit(1)
objs = ['%s/%s.o' % (OBJ, n) for _, n in srcs]
WRAP = ['-Wl,--wrap=' + w for w in ('tls_thread_init', 'tls_thread_end', 'w_KERNEL32_EnterCriticalSection',
        'w_KERNEL32_TryEnterCriticalSection', 'w_KERNEL32_LeaveCriticalSection', 'w_KERNEL32_CloseHandle',
        'w_KERNEL32_CancelIo', 'w_KERNEL32_GetOverlappedResult', 'w_KERNEL32_DeviceIoControl',
        # named events and mappings, clipboard queries (host code in src/winapi_client)
        'w_KERNEL32_CreateEventA', 'w_KERNEL32_OpenEventW', 'w_KERNEL32_CreateFileMappingA', 'w_KERNEL32_MapViewOfFile',
        'w_KERNEL32_UnmapViewOfFile', 'w_USER32_IsClipboardFormatAvailable', 'w_USER32_CountClipboardFormats')]
r = subprocess.run(['gcc', '-rdynamic'] + WRAP + ['-Wl,-Map,' + B + '/logs/link.map', '-o', OUT] + objs +
                   ['-pthread', '-lm', '-ldl', '-lz', '-L' + SDL + '/lib', '-lSDL3', "-Wl,-rpath,$ORIGIN/lib"],
                   capture_output=True, text=True)
open(B + '/logs/link.log', 'w').write(r.stdout + r.stderr)
print('link rc', r.returncode); print((r.stdout + r.stderr)[:4000])
sys.exit(r.returncode)
