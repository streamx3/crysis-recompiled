"""Driver: pcrecomp drive32.lift_image on one 32-bit PE + catalog, then the
recomp_funcs.h / recomp_dispatch.c that per-project drivers write themselves
(drive32 has no CLI and leaves both files to the caller; the formats follow
tools/lift/generate.py). No pcrecomp files are edited.

Merged from two experiment drivers: the CryInput-32 one (lift_driver.py: seeds,
header + dispatch from the entry list) and the CrySystem-32 one (run_lift.py:
streamed log, stats file; write_funcs_h.py: also declares sub_XXXXXXXX names that
the units reference but do not define).

usage: python3 lift_driver.py <pe> <catalog.json> <out_gen_dir> [seeds.json] [--stats stats.json]
  catalog.json  disasm32 output (tools/disasm/disasm32.py ... -o functions.json)
  seeds.json    optional extra entry points (e.g. vtable_scan --seeds output)
  --stats       where to write the drive32 stats (default: lift_stats.json next to out_gen_dir)
Environment: PCRECOMP (required). LIFT_OVERRIDE (optional): a folder searched before pcrecomp's own
tools/lift, for patched copies of lifter modules (used by experiments/runtime-bakeoff/pcrecomp/crt).
Note: lift_image deletes and recreates out_gen_dir.
"""
import glob, json, os, re, sys, time

PCRECOMP = os.environ.get('PCRECOMP')
if not PCRECOMP:
    sys.exit('error: environment variable PCRECOMP is not set (see scripts/env.example.sh)')
args = sys.argv[1:]
statsf = None
if '--stats' in args:
    i = args.index('--stats')
    statsf = args[i + 1]
    del args[i:i + 2]
if len(args) not in (3, 4):
    sys.exit(__doc__)
T = os.path.join(PCRECOMP, 'tools')
for d in ('lift', 'pe', 'disasm'):
    sys.path.insert(0, os.path.join(T, d))
# bake-off: an override folder with patched copies of lifter modules (LIFT_OVERRIDE), searched first
if os.environ.get('LIFT_OVERRIDE'):
    sys.path.insert(0, os.environ['LIFT_OVERRIDE'])
try:
    sys.stdout.reconfigure(line_buffering=True)
except Exception:
    pass
from drive32 import lift_image

pe, cat, out = args[:3]
seeds = []
if len(args) > 3:
    seeds = [e['address'] if isinstance(e, dict) else int(e, 0) for e in json.load(open(args[3]))]
if statsf is None:
    statsf = os.path.join(os.path.dirname(os.path.abspath(out.rstrip('/'))), 'lift_stats.json')
t0 = time.time()
st, entries = lift_image(pe, cat, out, seeds=seeds, log=lambda s: print(s, flush=True))

# names the generated units reference but do not define (write_funcs_h.py behaviour)
defs = set(); refs = set()
for fn in glob.glob(os.path.join(out, 'recomp_0*.c')):
    s = open(fn).read()
    defs |= set(re.findall(r'^void (sub_[0-9A-F]{8})\(void\)', s, re.M))
    refs |= set(re.findall(r'\b(sub_[0-9A-F]{8})\b', s))
entry_names = ['sub_%08X' % a for a in entries]
extra = sorted((defs | refs) - set(entry_names))

with open(os.path.join(out, 'recomp_funcs.h'), 'w') as f:
    f.write('#pragma once\n#include <stdint.h>\n\n/* %d recompiled functions */\n\n' % len(entries))
    for a in entries:
        f.write('void sub_%08X(void);  /* 0x%08X */\n' % (a, a))
    if extra:
        f.write('\n/* %d further names referenced by the units */\n' % len(extra))
        for n in extra:
            f.write('void %s(void);\n' % n)
with open(os.path.join(out, 'recomp_dispatch.c'), 'w') as f:
    f.write('#include "recomp_types.h"\n#include "recomp_funcs.h"\n\n'
            'const recomp_dispatch_entry_t recomp_dispatch_table[] = {\n')
    for a in entries:
        f.write('    { 0x%08Xu, sub_%08X },\n' % (a, a))
    f.write('};\n\nconst uint32_t recomp_dispatch_count = %d;\n' % len(entries))
st['entries'] = len(entries)
st['defined_in_units'] = len(defs)
st['referenced_not_entries'] = len(extra)
st['seconds'] = round(time.time() - t0, 2)
json.dump(st, open(statsf, 'w'), indent=1)
print(json.dumps(st, indent=1))
print('[*] done in %.1fs, %d entries' % (time.time() - t0, len(entries)))
