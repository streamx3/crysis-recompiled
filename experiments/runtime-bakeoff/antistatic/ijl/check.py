#!/usr/bin/env python3
"""check.py DIR JPEG_DIR RUNLOG: checks the ijl15 harness run against the pass criteria and writes
DIR/results.tsv. Prints one line per test ending in PASS or FAIL, then "TOTAL: n pass, m fail".
Thresholds (fixed by the task): mean |diff| <= 2.0 and max |diff| <= 24 against the PIL reference."""
import hashlib, os, re, sys

d, jdir, runlog = sys.argv[1:4]
MEAN_MAX, ABS_MAX = 2.0, 24
results = []


def test(name, ok, detail):
    results.append(ok)
    print('%-44s %s  %s' % (name, detail, 'PASS' if ok else 'FAIL'))


log = open(runlog, errors='replace').read() if os.path.exists(runlog) else ''
m = re.search(r'ijl15\.dll started \((\d+)\)', log)
test('dllmain_attach', bool(m) and int(m.group(1)) != 0,
     'DllMain(PROCESS_ATTACH) returned %s' % (m.group(1) if m else 'nothing (no log line)'))

h = {}
files = {}
tsv = os.path.join(d, 'out', 'harness.tsv')
for line in open(tsv) if os.path.exists(tsv) else []:
    p = line.rstrip('\n').split('\t')
    if p[0] == 'file':
        files[p[1]] = p
    else:
        h[p[0]] = p[1] if len(p) > 1 else ''
ver_ok = (h.get('version_ptr', '0') not in ('', '00000000') and h.get('version_major') == '1'
          and h.get('version_minor') == '5' and h.get('version_Version', '').startswith('1.5')
          and all(h.get('version_' + k, '(bad pointer)') not in ('', '(bad pointer)')
                  for k in ('Name', 'Version', 'InternalVersion', 'BuildDate', 'CallConv')))
test('ijlGetLibVersion', ver_ok, 'major=%s minor=%s build=%s Name=%s Version=%s Internal=%s Date=%s CallConv=%s' % tuple(
    h.get(k, '?') for k in ('version_major', 'version_minor', 'version_build', 'version_Name', 'version_Version',
                            'version_InternalVersion', 'version_BuildDate', 'version_CallConv')))

rows = []
man = [l.rstrip('\n').split('\t') for l in open(os.path.join(jdir, 'MANIFEST.tsv'))][1:]
for mrow in man:
    name, w, hgt, ref = mrow[0], int(mrow[1]), int(mrow[2]), mrow[6]
    p = files.get(name)
    if not p:
        test('decode ' + name, False, 'no harness result')
        rows.append([name, '', '', '', '', '', '', '', ''])
        continue
    jw, jh, rinit, rpar, rimg, rfree = int(p[2]), int(p[3]), int(p[4]), int(p[5]), int(p[6]), int(p[7])
    med_ms = float(p[12])
    outp = os.path.join(d, 'out', name[:-4] + '.bgr' if name.endswith('.jpg') else name + '.bgr')
    out = open(outp, 'rb').read() if os.path.exists(outp) else b''
    refb = open(os.path.join(jdir, ref), 'rb').read()
    sha = hashlib.sha256(out).hexdigest() if out else ''
    if len(out) == len(refb) == w * hgt * 3:
        tot = mx = 0
        for a, b in zip(out, refb):
            x = a - b if a >= b else b - a
            tot += x
            if x > mx:
                mx = x
        mean = tot / len(out)
    else:
        mean, mx = float('inf'), 999
    ok = rpar == 0 and rimg == 0 and jw == w and jh == hgt and mean <= MEAN_MAX and mx <= ABS_MAX
    test('decode ' + name, ok, 'ret_params=%d ret_image=%d %dx%d (manifest %dx%d) mean_abs_diff=%.4f max_abs_diff=%d median=%.3fms'
         % (rpar, rimg, jw, jh, w, hgt, mean, mx, med_ms))
    rows.append([name, str(jw), str(jh), str(rpar), str(rimg), '%.4f' % mean, str(mx), sha, '%.4f' % med_ms])

with open(os.path.join(d, 'results.tsv'), 'w') as fh:
    fh.write('file\twidth\theight\tret_params\tret_image\tmean_abs_diff\tmax_abs_diff\tsha256\tmedian_ms\n')
    for r in rows:
        fh.write('\t'.join(r) + '\n')
n = sum(results)
print('TOTAL: %d pass, %d fail' % (n, len(results) - n))
sys.exit(0 if n == len(results) else 1)
