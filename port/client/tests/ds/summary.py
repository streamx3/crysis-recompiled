#!/usr/bin/env python3
"""summary.py RUNS_DIR: the 20-run summary of the DirectSound guest test (each NN/analysis.txt, re-made with the current
analyse.py into NN/analysis-final.txt). Our own code; prints one block."""
import sys, os, re, glob, subprocess
D = sys.argv[1]
here = os.path.dirname(os.path.abspath(__file__))
rows = []
for r in sorted(glob.glob(os.path.join(D, '[0-9][0-9]'))):
    first = open(os.path.join(r, 'analysis.txt')).read()
    final = subprocess.run([sys.executable, '-I', os.path.join(here, 'analyse.py'), r], capture_output=True, text=True).stdout
    open(os.path.join(r, 'analysis-final.txt'), 'w').write(final)
    st = open(os.path.join(r, 'status.txt')).read().split()
    g = lambda pat, t=final: re.findall(pat, t)
    worst = float(g(r'worst \|error\| ([\d.]+) dB')[0])
    ratio = float(g(r'ratio ([\d.]+);')[0]); lead = g(r'write lead ([\d.]+)\.\.([\d.]+) ms')[0]
    late = [float(x) for x in g(r'past the offset at the event ([\d. ]+) ms')[0].split()]
    dev = float(g(r'largest deviation ([\d.]+) ms')[0]); pace = float(g(r'pace ([\d.]+)')[-1])
    share = [float(x) for x in g(r'share at full scale ([\d.]+)/')]; step = [float(x) for x in g(r'largest step ([\d.]+)')]
    pieces = g(r'pieces found (\d+), SEG lines (\d+)')[0]
    rows.append(dict(run=os.path.basename(r), exit=st[0], ms=int(st[1]), first=re.findall(r'VERDICT (\w+)', first)[-1],
                     final=re.findall(r'VERDICT (\w+)', final)[-1], fails=re.findall(r'^FAIL .*', final, re.M),
                     worst=worst, ratio=ratio, lead=lead, late=(min(late), max(late)), dev=dev, pace=pace,
                     share=(min(share), max(share)), step=max(step), pieces=pieces,
                     guestfail=len(re.findall(r'^CHECK .* FAIL', open(os.path.join(r, 'stdout.txt'), errors='replace').read(), re.M))))
for x in rows:
    print('%s exit %s %5.1f s  first %s final %s  pieces %s/%s  guest fails %d  worst %.3f dB  loop ratio %.4f  lead %s..%s ms  '
          'notify late %.1f..%.1f ms  wall-interval dev %.1f ms  pace %.4f  sat share %.3f..%.3f step %.3f' % (
          x['run'], x['exit'], x['ms'] / 1000, x['first'], x['final'], x['pieces'][0], x['pieces'][1], x['guestfail'],
          x['worst'], x['ratio'], x['lead'][0], x['lead'][1], x['late'][0], x['late'][1], x['dev'], x['pace'],
          x['share'][0], x['share'][1], x['step']))
    for f in x['fails']: print('    ', f[:300])
n = len(rows)
print('TOTAL %d runs: first verdict PASS %d, final verdict PASS %d; worst level error over all %.3f dB; loop ratio %.4f..%.4f; '
      'notify cursor late %.1f..%.1f ms; wall-interval deviation up to %.1f ms; device pace %.4f..%.4f' % (n,
      sum(x['first'] == 'PASS' for x in rows), sum(x['final'] == 'PASS' for x in rows), max(x['worst'] for x in rows),
      min(x['ratio'] for x in rows), max(x['ratio'] for x in rows), min(x['late'][0] for x in rows),
      max(x['late'][1] for x in rows), max(x['dev'] for x in rows), min(x['pace'] for x in rows), max(x['pace'] for x in rows)))
