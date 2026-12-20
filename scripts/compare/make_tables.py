#!/usr/bin/env python3
"""Build compare.tsv and markdown tables (tables.md) from out/<Module>.json.
Usage: make_tables.py <out dir> <compare.tsv> <tables.md>"""
import glob
import json
import os
import sys

OUT, TSV, MD = sys.argv[1:4]
ORDER = ['CrysisHeadlessServer', 'CrySystem', 'CryGame', 'CryAction', 'CryNetwork', 'CryRenderNULL', 'CryPhysics',
         'CryFont', 'CryAISystem', 'CryAnimation', 'Cry3DEngine', 'CryScriptSystem', 'CryEntitySystem',
         'IntelLaptopGaming', 'ijl15', 'CryInput']
R = {m: json.load(open(os.path.join(OUT, m + '.json'))) for m in ORDER if os.path.exists(os.path.join(OUT, m + '.json'))}

cols = ['module', 'A_bodies', 'A_alias', 'B_starts', 'A_and_B', 'A_only', 'B_only', 'B_only_that_are_A_alias',
        'B_only_vs_all_A_entries', 'A_only_starts_live', 'B_only_starts_live',
        'exec_bytes', 'bytes_both', 'bytes_A_only', 'bytes_B_only', 'bytes_neither_nonpad', 'bytes_neither_padding',
        'bytes_A_only_live', 'bytes_A_only_dead', 'bytes_both_not_reached_by_closure',
        'unreached_for_A_runs', 'unreached_for_A_bytes', 'unreached_for_A_unreferenced_bytes',
        'unreached_for_B_runs', 'unreached_for_B_bytes', 'unreached_for_B_bytes_that_A_covers', 'unreached_for_B_unreferenced_bytes_in_neither',
        'A_untranslated', 'pcrecomp_lift_dir']
rows = []
for m, r in R.items():
    s, b, u, l = r['set'], r['bytes'], r['unreached'], r['live']
    rows.append([m, s['A_bodies'], s['A_alias'], s['B'], s['A_and_B'], s['A_only'], s['B_only'], s['B_and_Aalias'],
                 s['B_only_vs_all_A_entries'], l['A_only_live'], l['B_only_live'],
                 b['exec_bytes'], b['both'], b['A_only'], b['B_only'], b['neither'], b['neither_padding'],
                 b['A_only_live'], b['A_only_dead'], b['both_dead'],
                 u['A']['runs'], u['A']['bytes'], u['A']['unreferenced_bytes_in_neither'],
                 u['B']['runs'], u['B']['bytes'], u['B']['bytes_covered_by_other'], u['B']['unreferenced_bytes_in_neither'],
                 sum(r['a_unimpl'].values()), 'CryInput-32' if m == 'CryInput' else 'headless32-pcrecomp/' + m])
with open(TSV, 'w') as f:
    f.write('\t'.join(cols) + '\n')
    for row in rows:
        f.write('\t'.join(str(x) for x in row) + '\n')


def tot(i, ms=None):
    return sum(row[i] for row in rows if ms is None or row[0] in ms)


SERVER = [m for m in R if m != 'CryInput']
md = []
md.append('### Step 1: function entry sets\n')
md.append('| module | A bodies | A alias stubs | B starts | A and B | A only | B only | B only that are A alias stubs | B only vs all A entries | A-only starts reachable | B-only starts reachable |')
md.append('|---|---|---|---|---|---|---|---|---|---|---|')
for row in rows:
    md.append('| %s |' % row[0] + ' | '.join('{:,}'.format(x) for x in row[1:11]) + ' |')
md.append('| **total, 15 server modules** |' + ' | '.join('{:,}'.format(tot(i, SERVER)) for i in range(1, 11)) + ' |')
md.append('')
md.append('### Step 2: code-byte coverage of .text (instruction bytes)\n')
md.append('| module | .text bytes | both | A only | B only | neither (not padding) | neither, padding | A-only bytes reachable | A-only bytes unreachable | both, not reached by my closure |')
md.append('|---|---|---|---|---|---|---|---|---|---|')
for row in rows:
    md.append('| %s |' % row[0] + ' | '.join('{:,}'.format(x) for x in row[11:20]) + ' |')
md.append('| **total, 15 server modules** |' + ' | '.join('{:,}'.format(tot(i, SERVER)) for i in range(11, 20)) + ' |')
md.append('')
md.append('### Step 4: clean-decoding runs (>= 16 bytes) that a lifter did not cover\n')
md.append('| module | not covered by A: runs | bytes | of these with no reference of any kind | not covered by B: runs | bytes | of these A covers | B-missed bytes in "neither" with no reference |')
md.append('|---|---|---|---|---|---|---|---|')
for row in rows:
    md.append('| %s |' % row[0] + ' | '.join('{:,}'.format(x) for x in row[20:27]) + ' |')
md.append('| **total, 15 server modules** |' + ' | '.join('{:,}'.format(tot(i, SERVER)) for i in range(20, 27)) + ' |')
md.append('')
md.append('Top 5 runs per lifter and module (address, length, instructions, flags, first instructions):\n')
for m, r in R.items():
    for side in 'AB':
        t = r['unreached'][side]['top5']
        if not t:
            continue
        md.append('- %s, not covered by %s: ' % (m, side) + '; '.join(
            '`%s` %d B %s%s%s' % (x['addr'], x['len'], 'rel' if x['raw_referenced'] else 'noref',
                                  ', live-ref' if x['live_referenced'] else '',
                                  ', %d B covered by %s' % (x['bytes_other_covers'], 'B' if side == 'A' else 'A') if x['bytes_other_covers'] else '')
            for x in t))
md.append('')
md.append('### Step 3: classification counts (sample of <= 60 per side and module; live = reachable by my closure)\n')
md.append('| module | A-only total | sampled | i | ii | iii | iv | of sample unreachable | unreachable and no raw reference | B-only total | sampled | i | ii | iii | iv |')
md.append('|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|')
agg = {'A': {}, 'B': {}}
for m, r in R.items():
    c = r['classify']
    line = [m]
    for side in 'AB':
        cc = c[side]['counts']
        line += [c[side]['total'], c[side]['sampled']] + [cc.get(k, 0) for k in ('i', 'ii', 'iii', 'iv')]
        if side == 'A':
            line += [c['A_sample_dead'], c['A_sample_dead_without_any_raw_ref']]
        if m != 'CryInput':
            for k in ('i', 'ii', 'iii', 'iv'):
                agg[side][k] = agg[side].get(k, 0) + cc.get(k, 0)
    md.append('| ' + ' | '.join(str(x) for x in line) + ' |')
md.append('')
md.append('Server-module sample totals: A-only %s; B-only %s.' % (agg['A'], agg['B']))
md.append('')
md.append('Live/dead split of the sample per class:\n')
for m, r in R.items():
    md.append('- %s: A-only %s; B-only %s' % (m, r['classify']['A_live'], r['classify']['B_live']))
md.append('')
md.append('### Step 3 examples (first 3 per class per side over all modules, in module order)\n')
for side in 'AB':
    for k in ('i', 'ii', 'iii', 'iv'):
        ex = []
        for m, r in R.items():
            for x in r['classify'][side]['rows']:
                if x['class'] == k:
                    ex.append((m, x))
        # spread: take examples from different modules first
        seen, pick = set(), []
        for m, x in ex:
            if m not in seen:
                pick.append((m, x))
                seen.add(m)
            if len(pick) == 3:
                break
        for m, x in ex:
            if len(pick) >= 3:
                break
            if (m, x) not in pick:
                pick.append((m, x))
        md.append('**%s-only, class %s** (%d in samples)' % (side, k, len(ex)))
        for m, x in pick:
            md.append('- %s `%s` %s: %s. `%s`' % (m, x['addr'], 'live' if x['live'] else 'unreachable', x['why'], x['dis'][:150]))
        md.append('')
md.append('### Untranslated instructions in A output (UNIMPLEMENTED markers; sites also translated-as-instruction by B; sites reachable)\n')
for m, r in R.items():
    if r['a_unimpl_groups']:
        md.append('- %s: ' % m + ', '.join('%s %d (B has %d, live %d)' % (k, v['sites'], v['also_B_instr'], v['live'])
                                          for k, v in sorted(r['a_unimpl_groups'].items(), key=lambda kv: -kv[1]['sites'])))
md.append('')
if 'CryInput' in R and 'probes' in R['CryInput']:
    md.append('### CryInput probes (raw)\n')
    for p in R['CryInput']['probes']:
        md.append('- `%s`' % json.dumps(p))
open(MD, 'w').write('\n'.join(md) + '\n')
print('ok', len(rows))
