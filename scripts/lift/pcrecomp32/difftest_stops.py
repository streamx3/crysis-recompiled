"""How the Unicorn reference run of each difftest case ended (fault/hang are
skipped by difftest, i.e. a 'match' there is vacuous). Uses the same seed (12345)
and case count (100) as difftest_one.sh.
usage: python3 difftest_stops.py <pe> <gen_dir> <sample.txt>   (sample.txt: one VA per line)
Environment: PCRECOMP (required). Requires unicorn and capstone (via pcrecomp's difftest)."""
import collections, os, sys
if not os.environ.get('PCRECOMP'):
    sys.exit('error: environment variable PCRECOMP is not set (see scripts/env.example.sh)')
sys.path.insert(0, os.path.join(os.environ['PCRECOMP'], 'tools', 'lift'))
import difftest as d
base, img = d.pe_image(sys.argv[1]); bodies = d.gen_bodies(sys.argv[2])
cases = d.fn_cases(12345, 100)
tot = collections.Counter(); fn_all_skipped = 0; fn_some = 0; FRET = d.FN_RET
for v in open(sys.argv[3]).read().split():
    va = int(v, 16); ins = d.body_insns(bodies[va]); c = collections.Counter()
    for k in cases:
        s = d.uc_function(base, img, va, ins, k)['stop']
        c['fault' if s == 'fault' else 'hang' if s == 'hang' else 'ret' if s == FRET else 'exit_to_callee']+=1
    tot.update(c)
    if c['fault'] + c['hang'] == 100: fn_all_skipped += 1
    elif c['fault'] + c['hang']: fn_some += 1
print('case stops over all sampled functions:', dict(tot))
print('functions with all 100 cases skipped (fault/hang in Unicorn):', fn_all_skipped)
print('functions with some cases skipped:', fn_some)
