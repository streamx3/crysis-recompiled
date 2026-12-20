#!/usr/bin/env python3
"""stops_table.py TAG: one row per boot evidence/*-map-TAG-N (made by batch.sh or batch_stops.sh), read from its
runtime.log, console.log, Server.log, exit.txt and, if there, evidence/stops-TAG.plan:
signal and time asked; host exit status; exited by itself (status 0 and the log's last line "program exited");
exit time = from the runtime's "signal" line to "program exited", ms; DLLs started / detached; the stop line's
threads and confirmation time; watchdog lines; abandoned-critical-section lines; unconfirmed-stop lines; lines
matching FATAL|fatal|SIGSEGV|signal 11|signal 6|not implemented|unhandled exception; level load time; the
network layer's cancelled requests. Reads only; prints markdown and a totals line.
The evidence folder is the one next to this script's folder (the staged port folder)."""
import glob, os, re, sys
S = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))   # the port folder (staged copy)
tag = sys.argv[1]
plan = {}
p = '%s/evidence/stops-%s.plan' % (S, tag)
if os.path.exists(p):
    for l in open(p):
        k, sig, t = l.split()
        plan[int(k)] = (sig, t)
def rd(f):
    try: return open(f, errors='replace').read()
    except OSError: return ''
rows = []
for d in glob.glob('%s/evidence/*-map-%s-*' % (S, tag)):
    m = re.search(r'-map-%s-(\d+)$' % re.escape(tag), d)
    if m: rows.append((int(m.group(1)), d))
rows.sort()
print('| boot | signal at (s) | host exit | exited by itself | exit took (ms) | level load (s) | DLLs started | DLLs detached | other threads stopped (confirmed in ms) | watchdog | abandoned section | unconfirmed | fatal/signal | net requests cancelled |')
print('|---|---|---|---|---|---|---|---|---|---|---|---|---|---|')
tot = dict(n=0, self=0, wd=0, ab=0, unc=0, fatal=0, full=0, loaded=0)
took_all = []
for k, d in rows:
    rl, cl, sl = rd(d + '/runtime.log'), rd(d + '/console.log'), rd(d + '/Server.log')
    ex = rd(d + '/exit.txt').strip().replace('exit code ', '')
    sig = re.search(r'^\s*([\d.]+) \[-?\d+\] signal (\d+): (\S+)', rl, re.M)
    end = re.search(r'^\s*([\d.]+) \[-?\d+\] program exited with code (-?\d+)', rl, re.M)
    last = rl.strip().split('\n')[-1] if rl.strip() else ''
    byself = ex == '0' and 'program exited with code' in last
    took = '%.0f' % ((float(end.group(1)) - float(sig.group(1))) * 1000) if sig and end else '-'
    started, detached = len(re.findall(r' started \(', rl)), len(re.findall(r' detached \(', rl))
    st = re.search(r'ExitProcess\(-?\d+\): (\d+) other thread\(s\) stopped \((\d+) confirmed in ([\d.]+) ms\)', rl)
    wd = len(re.findall(r'did not finish in 10 s', rl))
    ab = len(re.findall(r'needs critical section', rl))
    unc = len(re.findall(r'did not confirm', rl))
    fatal = len(re.findall(r'FATAL|fatal|SIGSEGV|signal 11|signal 6\b|not implemented|unhandled exception', rl + cl))
    lt = re.search(r'loading time: ([\d.]+) seconds', sl)
    nc = re.search(r'net: process exit: (\d+) pending', rl)
    sg = plan.get(k)
    asked = ('%s %s' % (sig.group(3).replace('_EVENT', ''), sg[1]) if sig and sg else ('%s %s' % (sig.group(3).replace('_EVENT', ''), sig.group(1)) if sig else '-'))
    print('| %s-%d | %s | %s | %s | %s | %s | %d | %d | %s | %d | %d | %d | %d | %s |' % (
        tag, k, asked, ex, 'yes' if byself else 'NO', took, lt.group(1) if lt else 'not loaded', started, detached,
        '%s (%s of %s in %s)' % (st.group(1), st.group(2), st.group(1), st.group(3)) if st else '-', wd, ab, unc, fatal,
        nc.group(1) if nc else '0'))
    tot['n'] += 1; tot['self'] += byself; tot['wd'] += wd; tot['ab'] += ab; tot['unc'] += unc; tot['fatal'] += fatal
    tot['full'] += started == detached and started > 0; tot['loaded'] += bool(lt)
    if took != '-': took_all.append(float(took))
took_all.sort()
print()
print('TOTAL %d boots: exited by themselves %d; all started DLLs detached %d; ended by the abandoned-section rule %d; '
      'watchdog lines %d; unconfirmed stops %d; fatal/signal lines %d; level loaded before the stop %d; exit took '
      'min/median/max %s ms' % (tot['n'], tot['self'], tot['full'], tot['ab'], tot['wd'], tot['unc'], tot['fatal'],
      tot['loaded'], '/'.join('%.0f' % x for x in (took_all[0], took_all[len(took_all) // 2], took_all[-1])) if took_all else '-'))
