#!/usr/bin/env python3
"""check.py - pass/fail checks for the ijl15 end-to-end run.

usage: check.py <run_stdout> <jpeg_dir> <out_dir> <results.tsv>
Reads the harness's machine-readable stdout, the manifest and PIL reference
decodes in <jpeg_dir>, and the decoded <out_dir>/<name>.bgr files. Prints one
line per test ending in PASS or FAIL, then "TOTAL: n pass, m fail".
Thresholds (fixed by the task): mean |diff| <= 2.0, max |diff| <= 24.
"""
import hashlib, os, sys
import numpy as np

MEAN_MAX, MAX_MAX = 2.0, 24
run, jdir, odir, res = sys.argv[1:5]
lines = [l.rstrip('\n').split('\t') for l in open(run)]
tests = []
def t(name, ok, detail=''):
    tests.append(ok)
    print('%-44s %s%s' % (name, detail + '  ' if detail else '', 'PASS' if ok else 'FAIL'))

kv = {}
for l in lines:
    kv.setdefault(l[0], []).append(l)

d = kv.get('DLLMAIN', [])
t('dllmain_attach_returned_true', bool(d) and d[0][1] == 'attach' and int(d[0][2]) != 0,
  'ret=%s' % (d[0][2] if d else 'none'))

v = kv.get('VERSION', [])
ok = False; det = 'none'
if v and v[0][1] != 'ptr=0':
    f = dict(x.split('=', 1) for x in v[0][1:])
    det = 'major=%s minor=%s build=%s Version=%s' % (f['major'], f['minor'], f['build'], f['Version'])
    ok = (f['major'] == '1' and f['minor'] == '5' and int(f['build']) >= 0
          and f['Version'].startswith('%s.%s' % (f['major'], f['minor'])) and f['Name'] not in ('', '(null)'))
t('ijlGetLibVersion_sane', ok, det)

manifest = [l.rstrip('\n').split('\t') for l in open(os.path.join(jdir, 'MANIFEST.tsv'))][1:]
results = {r[1]: r for r in kv.get('RESULT', [])}
rows = []
for m in manifest:
    name, ew, eh, mode = m[0], int(m[1]), int(m[2]), m[3]
    ech = 1 if mode == 'L' else 3
    stem = name[:-4] if name.endswith('.jpg') else name
    r = results.get(name)
    if not r or len(r) < 13:
        t('decode_%s' % stem, False, 'no RESULT line (%s)' % ('\t'.join(r) if r else 'missing'))
        rows.append([name, '', '', '', '', '', '', '', '']); continue
    w, h, ch = int(r[2]), int(r[3]), int(r[4])
    rp, ri, med = int(r[7]), int(r[8]), float(r[9])
    consistent = r[12] == '1'
    outp = os.path.join(odir, stem + '.bgr')
    refp = os.path.join(jdir, m[6])
    mean = mx = float('nan'); sha = ''
    size_ok = False
    if os.path.exists(outp):
        out = open(outp, 'rb').read()
        sha = hashlib.sha256(out).hexdigest()
        ref = open(refp, 'rb').read()
        size_ok = len(out) == len(ref) == ew * eh * 3
        if size_ok:
            a = np.frombuffer(out, np.uint8).astype(np.int16)
            b = np.frombuffer(ref, np.uint8).astype(np.int16)
            dd = np.abs(a - b)
            mean, mx = float(dd.mean()), int(dd.max())
    ok = (rp == 0 and ri == 0 and (w, h, ch) == (ew, eh, ech) and size_ok
          and mean <= MEAN_MAX and mx <= MAX_MAX and consistent)
    t('decode_%s' % stem, ok,
      'params=%d image=%d dims=%dx%dx%d (want %dx%dx%d) mean=%.4f max=%s same_all_reps=%s median=%.3fms'
      % (rp, ri, w, h, ch, ew, eh, ech, mean, mx, consistent, med))
    rows.append([name, w, h, rp, ri, '%.4f' % mean, mx, sha, '%.3f' % med])

with open(res, 'w') as f:
    f.write('file\twidth\theight\tret_params\tret_image\tmean_abs_diff\tmax_abs_diff\tsha256\tmedian_ms\n')
    for r in rows:
        f.write('\t'.join(str(x) for x in r) + '\n')

npass = sum(tests); nfail = len(tests) - npass
print('TOTAL: %d pass, %d fail' % (npass, nfail))
sys.exit(1 if nfail else 0)
