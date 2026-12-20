#!/usr/bin/env python3
"""run.py OUTDIR BIN GAME name=count ...: the driver and the pass rules of the exit tests (run.sh calls it).

From the driver of the independent exit check (not published), whose rules are stricter
than round 3's shell rules were (they also demand `heap bad=0` and `file ok=1` in the detach, one ExitProcess
line, the stopped-thread count); the tests of round 4 are added. Each run gets its own folder under /tmp (the
sandbox's private tmpfs); OUTDIR gets rows.jsonl (one line per run), summary.txt (one line per test, ending
in PASS or FAIL), bad/<run>/ (output and log of every bad run) and sample/ (the first two runs of each test).

Tests (the guest's mode is the name unless said):
  t1    DLL_THREAD_ATTACH / DLL_THREAD_DETACH counts and order: output = expected_t1.txt, exit code 3
  t2    ExitProcess(7) under load (10 workers), each run another seed
  t3    a stopped thread owns the critical section the detach enters, another a mutex
  t5    a stopped thread's pending overlapped receive is cancelled at the stop
  t6    ExitProcess(7) from seven threads at once
  t7    ExitProcess(9) from inside a DLL_PROCESS_DETACH
  t8    T2's load, stopped by SIGINT 40..160 ms after the start (console control event)
  t8b   t8 with 40 more SIGINTs 0.25 ms apart (the check's)
  t8e   t8 with the SIGINT 0..40 ms after the start (round 4: no start-up window; a signal before the
        runtime is ready waits and becomes the control event; one that comes before the program has
        registered its handler or started its workers ends it by the default handler alone)
  t9    the check's: a stopped thread waits on a completion port; the detach waits on the same port for a
        packet of its own (3 s limit): it must get it at once
  t9i   the same without a time limit
  t10   the check's: the runtime's fatal error on another thread at the moment of ExitProcess(7): the process
        must end (status 2 with the report, or 7), never hang, never by the watchdog
  t11   the check's: the same with a host fault (a write to address 8)
  t12   the check's: ExitProcess(12) from DllMain(DLL_THREAD_ATTACH) under T2's load
  t13   the check's: ExitProcess(13) from DllMain(DLL_THREAD_DETACH) under T2's load
  t14   round 4: ExitThread(5) on the main thread while a worker runs: output = expected_t14.txt, exit code 21
  t15   round 4: ExitThread(5) on the main thread, then the last thread returns 23: output = expected_t15.txt,
        exit code 23
  t16   round 4: the detach waits for ever for something only a stopped thread would have done: the watchdog
        ends the process after 10 s with the ExitProcess code, one watchdog line, `program exited` the last
        line; three SIGINTs sent meanwhile do not make it fire early
A run is a HANG if it had to be killed (15 s; t16: 25 s). Env: JOBS (4), SEED, RUNTMP, HANG_S, PREFIX.
"""
import ctypes, json, os, random, re, select, shutil, signal, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

out, binp, game = sys.argv[1:4]
plan = [a.split('=') for a in sys.argv[4:]]
JOBS = int(os.environ.get('JOBS', '4'))
SEED = int(os.environ.get('SEED', str(int(time.time()))))
TMP = os.environ.get('RUNTMP', '/tmp/exit-runs-%d' % os.getpid())
HANG_S = float(os.environ.get('HANG_S', '15'))
HERE = os.path.dirname(os.path.abspath(__file__))
os.makedirs(out, exist_ok=True)
os.makedirs(TMP, exist_ok=True)
expected = {m: open(os.path.join(HERE, 'expected_%s.txt' % m)).read() for m in ('t1', 't14', 't15')}
rng = random.Random(SEED)
libc = ctypes.CDLL(None, use_errno=True)
MODE = {'t8b': 't8', 't8e': 't8'}


def wait_for(p, seconds):
    """waits for the process at most that long (through its pidfd: Popen.wait(timeout) polls in steps of up to
    50 ms, which made every measured time a multiple of 4..64 ms); raises TimeoutExpired"""
    if p.returncode is not None:
        return                          # (already ended and collected)
    fd = os.pidfd_open(p.pid)
    try:
        ready = select.select([fd], [], [], seconds)[0]
    finally:
        os.close(fd)
    if not ready:
        raise subprocess.TimeoutExpired(p.args, seconds)
    p.wait()


def one(job):
    name, test, args, sigint_ms = job
    mode = MODE.get(test, test)
    d = os.path.join(TMP, name)
    os.makedirs(os.path.join(d, 'user'), exist_ok=True)
    cmd = os.environ.get('PREFIX', '').split() + [binp, '--game', game, '--user', os.path.join(d, 'user'), '--logfile', os.path.join(d, 'run.log'), '--', mode] + args
    hang_s = 25.0 if test == 't16' else HANG_S
    aimed = 0
    t0 = time.monotonic()
    with open(os.path.join(d, 'stdout.txt'), 'wb') as so:
        p = subprocess.Popen(cmd, stdout=so, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        hang = False
        sig_at = None
        try:
            if sigint_ms is not None:
                try:
                    wait_for(p, sigint_ms / 1000.0)
                except subprocess.TimeoutExpired:
                    sig_at = time.monotonic()
                    p.send_signal(signal.SIGINT)
                    if test == 't8b':                   # a burst: 40 more SIGINTs, 0.25 ms apart
                        for _ in range(40):
                            time.sleep(0.00025)
                            try:
                                p.send_signal(signal.SIGINT)
                            except OSError:
                                break
            if test == 't16':
                # while the watchdog sleeps: a SIGINT to the process at 2 s (the exit is under way: the event
                # is dropped), then at 4 s and 6 s a SIGINT aimed at the watchdog's own thread (the newest
                # thread of the process: tgkill), which must not end its sleep early
                for k in range(3):
                    try:
                        wait_for(p, 2.0)
                        break
                    except subprocess.TimeoutExpired:
                        if k == 0:
                            p.send_signal(signal.SIGINT)
                        else:
                            try:
                                tid = max(int(x) for x in os.listdir('/proc/%d/task' % p.pid))
                                libc.syscall(234, p.pid, tid, int(signal.SIGINT))     # (tgkill, x86-64)
                                aimed += 1
                            except (OSError, ValueError):
                                pass
            wait_for(p, hang_s)
        except subprocess.TimeoutExpired:
            hang = True
            p.kill()
            p.wait()
    t1 = time.monotonic()
    so_txt = open(os.path.join(d, 'stdout.txt'), 'rb').read().decode('latin-1')
    has_log = os.path.exists(os.path.join(d, 'run.log'))
    try:
        log = open(os.path.join(d, 'run.log'), 'rb').read().decode('latin-1')
    except OSError:
        log = ''
    m = re.findall(r'program exited with code (-?\d+)', log)
    cm = re.search(r'confirmed in ([0-9.]+) ms', log)
    loglines = [l for l in log.split('\n') if l]
    r = dict(name=name, test=test, mode=mode, status=p.returncode, hang=hang, ms=round((t1 - t0) * 1000, 1),
             sig_ms=sigint_ms, sig_to_exit_ms=round((t1 - sig_at) * 1000, 1) if sig_at else None,
             own=int(m[-1]) if m else None,
             last_line_exit=bool(loglines and 'program exited with code' in loglines[-1]),
             detach_done=so_txt.count('D: detach done'), rule=log.count('needs critical section'),
             watchdog=log.count('did not finish in 10 s'), unconfirmed=log.count('did not confirm'),
             fatal=len(re.findall(r'FATAL|fatal|SIGSEGV|signal \d+ \(', log + so_txt)),
             dropped=log.count('dropped: the process is exiting'),
             moved=(re.search(r'workers moved=(\d+)', so_txt) or [None, None])[1],
             heap_bad=(re.search(r'D: heap bad=(\d+)', so_txt) or [None, None])[1],
             file_ok=(re.search(r'D: file ok=(\d+)', so_txt) or [None, None])[1],
             confirm_ms=float(cm.group(1)) if cm else None,
             stopped=(re.search(r'ExitProcess\(-?\d+\): (\d+) other thread', log) or [None, None])[1],
             detached=len(re.findall(r' detached \(', log)),
             exitprocess_lines=len(re.findall(r'ExitProcess\(-?\d+\): \d+ other thread', log)),
             cancelled=(re.search(r'(\d+) pending overlapped request', log) or [None, '0'])[1],
             iocp_wait_ms=(re.search(r'D: iocp .* waited_ms=(\d+)', so_txt) or [None, None])[1],
             fatal_line=bool(re.search(r'FATAL', log + so_txt)),
             handler_runs=len(re.findall(r'^t8 console control handler: event 0$', so_txt, re.M)),
             aimed=aimed,
             lc_viol=log.count('LOCKCHECK: VIOLATION'), lc_notes=log.count('LOCKCHECK: note'),
             ready='t8 running until a console control event' in so_txt,
             lc=(lambda m: [int(m.group(1)), int(m.group(2)), int(m.group(3))] if m else None)(
                 re.search(r'LOCKCHECK: after the stop: (\d+) other thread\(s\) that took host locks \((\d+) taken in all\) checked, (\d+) hold one', log)))
    # A SIGINT that ended the process by the host's default action. Since round 4 the port's handler exists
    # before main(), so this can only be a signal that came before the program's first instruction (exec and
    # the dynamic loader): then no log file exists yet, and the run is left out. With a log file it is a fault.
    r['pre_start'] = bool(sigint_ms is not None and p.returncode == -2 and not has_log)
    why = '' if r['pre_start'] else judge(r, so_txt, log)
    r['bad'] = why
    keep = None
    if why:
        keep = os.path.join(out, 'bad', name)
    elif int(name.rsplit('-', 1)[-1]) <= 2:
        keep = os.path.join(out, 'sample', name)
    if keep:
        os.makedirs(keep, exist_ok=True)
        for f in ('stdout.txt', 'run.log'):
            try:
                shutil.copy(os.path.join(d, f), os.path.join(keep, f))
            except OSError:
                pass
    shutil.rmtree(d, ignore_errors=True)
    return r


def facts(so, prefixes):
    return ''.join(l + '\n' for l in so.split('\n') if l.startswith(prefixes))


def judge(r, so, log):
    """'' if the run is good, else the reasons"""
    w = []
    test, mode = r['test'], r['mode']
    if r['hang']:
        w.append('HANG (killed)')
    if r['lc_viol'] or (r['lc'] and r['lc'][2]):
        w.append('lock check: a stopped thread holds a host lock')
    if r['watchdog'] and test != 't16':
        w.append('watchdog line')
    if r['unconfirmed']:
        w.append('unconfirmed stop line')
    if r['fatal'] and test not in ('t10', 't11'):
        w.append('fatal/signal line')
    if r['status'] is not None and (r['status'] < 0 or r['status'] >= 128) and not r['hang'] and test not in ('t10', 't11'):
        w.append('ended by a signal or status >= 128: %s' % r['status'])
    if r['ms'] >= 5000 and not r['hang'] and test != 't16':
        w.append('took %.0f ms' % r['ms'])

    def want(cond, what):
        if not cond:
            w.append(what)
    if test in ('t8', 't8b') and not r['ready']:
        # the SIGINT (40..160 ms after the start) found the program not ready yet (a slow start on a loaded
        # machine: its handler not registered, dll_d not armed): the same case as t8e, judged by its rule
        r['early'] = True
        test = 't8e'
    if test == 't1':
        want(r['status'] == 3 and r['own'] == 3, 'exit code %s/%s, wanted 3' % (r['status'], r['own']))
        want(facts(so, ('t1 ', 'detach ')) == expected['t1'], 'output differs from expected_t1.txt')
        want(r['detached'] == 6, '%d detached lines, wanted 6' % r['detached'])
    elif test in ('t2', 't8', 't8b'):
        code, st = (7, 7) if test == 't2' else (-1073741510, 58)
        want(r['status'] == st and r['own'] == code, 'exit code %s/%s, wanted %s/%s' % (r['status'], r['own'], st, code))
        want(r['moved'] == '0', 'workers moved=%s' % r['moved'])
        want(r['heap_bad'] == '0', 'heap bad=%s' % r['heap_bad'])
        want(r['file_ok'] == '1', 'file ok=%s' % r['file_ok'])
        want(r['detach_done'] + r['rule'] == 1, 'detach done %d + rule lines %d != 1' % (r['detach_done'], r['rule']))
        want(r['exitprocess_lines'] == 1, '%d ExitProcess lines' % r['exitprocess_lines'])
        if test != 't2':
            want(r['handler_runs'] == 1, "the program's handler ran %d times" % r['handler_runs'])
        if r['detach_done'] == 1:       # every DLL detached unless the rule cut it short
            want(r['detached'] >= 5, '%d detached lines' % r['detached'])
    elif test == 't8e':
        # the SIGINT may come before the runtime is ready, before the program registered its handler
        # (then the default handler alone) or before it started its workers and armed dll_d
        want(r['status'] == 58 and r['own'] == -1073741510, 'exit code %s/%s, wanted 58/-1073741510' % (r['status'], r['own']))
        want('signal 2: CTRL_C_EVENT' in log, 'no control event line')
        want(r['exitprocess_lines'] == 1, '%d ExitProcess lines' % r['exitprocess_lines'])
        want(r['handler_runs'] <= 1, "the program's handler ran %d times" % r['handler_runs'])
        want(r['last_line_exit'], "the log's last line is not `program exited`")
        if 'D: detach reserved=1' in so:            # dll_d was armed: the full demands of t8
            want(r['moved'] == '0', 'workers moved=%s' % r['moved'])
            want(r['heap_bad'] == '0' and r['file_ok'] == '1', 'heap bad=%s file ok=%s' % (r['heap_bad'], r['file_ok']))
            want(r['detach_done'] + r['rule'] == 1, 'detach done %d + rule lines %d != 1' % (r['detach_done'], r['rule']))
        else:
            want(r['rule'] <= 1, '%d rule lines' % r['rule'])
        if r['rule'] == 0:
            # no start-up DLL may be detached that was not started, none left out: the detach lines are the
            # reverse of the `started` lines
            st = re.findall(r'\] (\S+) started \(', log)
            de = re.findall(r'\] (\S+) detached \(', log)
            want(de == st[::-1], 'detached %s, started %s' % (de, st))
    elif test == 't3':
        want(r['status'] == 7 and r['own'] == 7, 'exit code %s/%s, wanted 7' % (r['status'], r['own']))
        want(r['rule'] == 1 and r['detach_done'] == 0, 'rule lines %d, detach done %d' % (r['rule'], r['detach_done']))
        want('D: mutex wait=0x00000080\n' in so, 'no WAIT_ABANDONED for the mutex')
        want('D: thread wait=0x00000000 code=7\n' in so, 'thread handle not signalled with code 7')
        want('D: cs entered' not in so, 'the section was entered')
        want(r['heap_bad'] == '0' and r['file_ok'] == '1', 'heap/file in detach')
    elif test == 't5':
        want(r['status'] == 7 and r['own'] == 7, 'exit code %s/%s, wanted 7' % (r['status'], r['own']))
        want(r['detach_done'] == 1, 'no detach done')
        want('t5 overlapped WSARecvFrom pending: error=997 ov=0x00000103\n' in so, 'request not pending before the exit')
        want('D: net sent=5 ov=0xc0000120 bytes=0 buf0=0x000000aa event=0x00000000\n' in so, 'request not cancelled / buffer touched')
        want(r['cancelled'] == '1', 'cancelled count %s' % r['cancelled'])
    elif test == 't6':
        want(r['status'] == 7 and r['own'] == 7, 'exit code %s/%s, wanted 7' % (r['status'], r['own']))
        want(r['detach_done'] == 1, 'no detach done')
        want(r['detached'] == 5, '%d detached lines, wanted 5' % r['detached'])
        n = len(re.findall(r'^detach dll_. reserved=1 patt=1 .* pdet=1', so, re.M))
        want(n == 4, '%d DLL detach lines with pdet=1, wanted 4' % n)
        want(r['exitprocess_lines'] == 1, '%d ExitProcess lines' % r['exitprocess_lines'])
        want(r['stopped'] == '6', 'stopped %s threads, wanted 6' % r['stopped'])
    elif test == 't7':
        want(r['status'] == 9 and r['own'] == 9, 'exit code %s/%s, wanted 9' % (r['status'], r['own']))
        want('D: ExitProcess(9) from DLL_PROCESS_DETACH\n' in so, 'no second ExitProcess line')
        want(r['detached'] == 0, '%d detached lines, wanted 0' % r['detached'])
        want(not re.search(r'^detach dll_a', so, re.M), 'dll_a was detached after the second ExitProcess')
    elif test == 't9':
        want(r['status'] == 7 and r['own'] == 7, 'exit code %s/%s, wanted 7' % (r['status'], r['own']))
        m = re.search(r'^D: iocp assoc=(\d+) recv_error=(\d+) sent=(\d+) ok=(\d+) key=(\d+) bytes=(\d+) ov_match=(\d+) waited_ms=(\d+)$', so, re.M)
        want(m is not None, 'no iocp line')
        if m:
            want(m.group(1) == '1' and m.group(2) == '997' and m.group(3) == '1', 'set-up of the wait failed: %s' % m.group(0))
            want(m.group(4) == '1' and m.group(5) == '5' and m.group(6) == '1' and m.group(7) == '1',
                 "the exiting thread did not get its packet: %s" % m.group(0))
            want(int(m.group(8)) < 1000, 'the exiting thread waited %s ms for its packet' % m.group(8))
        want('t9 worker: GetQueuedCompletionStatus returned' not in so, 'the stopped thread ran on')
        want(r['detach_done'] == 1, 'no detach done')
    elif test == 't9i':
        want(r['status'] == 7 and r['own'] == 7, 'exit code %s/%s, wanted 7' % (r['status'], r['own']))
        want(r['detach_done'] == 1, 'no detach done (the exiting thread never got its packet)')
        want(r['detached'] == 5, '%d detached lines, wanted 5' % r['detached'])
        want('t9 worker: GetQueuedCompletionStatus returned' not in so, 'the stopped thread ran on')
    elif test in ('t10', 't11'):
        # another thread fails at the moment of ExitProcess(7): the process must END: either the failure's
        # report wins (host status 2, a FATAL line) or the exit does (status 7)
        if r['status'] == 2 and r['fatal_line']:
            r['outcome'] = 'the failure ended the process (status 2)'
        elif r['status'] == 7 and r['own'] == 7:
            r['outcome'] = 'ExitProcess ended the process (status 7)' + (', a FATAL line in the log' if r['fatal_line'] else '')
        elif r['hang']:
            r['outcome'] = 'HANG'
        else:
            r['outcome'] = 'other: status %s, own %s, %.0f ms' % (r['status'], r['own'], r['ms'])
            w.append(r['outcome'])
    elif test in ('t12', 't13'):
        code = int(test[1:])
        want(r['status'] == code and r['own'] == code, 'exit code %s/%s, wanted %d' % (r['status'], r['own'], code))
        n = len(re.findall(r'^D: ExitProcess\(%d\) from DLL_THREAD_' % code, so, re.M))
        want(n == 1, 'ExitProcess called from DllMain %d times' % n)
        want(r['moved'] == '0', 'workers moved=%s' % r['moved'])
        want(r['heap_bad'] == '0' and r['file_ok'] == '1', 'heap bad=%s file ok=%s' % (r['heap_bad'], r['file_ok']))
        want(r['detach_done'] + r['rule'] == 1, 'detach done %d + rule lines %d != 1' % (r['detach_done'], r['rule']))
        want(r['exitprocess_lines'] == 1, '%d ExitProcess lines' % r['exitprocess_lines'])
        if r['detach_done'] == 1:
            for d in 'abnt':
                k = len(re.findall(r'^detach dll_%s reserved=1 patt=1 .* pdet=1' % d, so, re.M))
                want(k == 1, 'dll_%s detached %d times' % (d, k))
    elif test in ('t14', 't15'):
        code = 21 if test == 't14' else 23
        want(r['status'] == code and r['own'] == code, 'exit code %s/%s, wanted %d' % (r['status'], r['own'], code))
        want(facts(so, (test + ' ', 'D: ', 'detach ')) == expected[test], 'output differs from expected_%s.txt' % test)
        want(r['detached'] == 5, '%d detached lines, wanted 5' % r['detached'])
        want(r['exitprocess_lines'] == 1, '%d ExitProcess lines' % r['exitprocess_lines'])
        want(r['stopped'] == '0', 'stopped %s threads, wanted 0 (the main thread had ended)' % r['stopped'])
        want(log.count('ExitThread(5) on the first thread') == 1, 'no log line for the first thread\'s end')
        want(log.count('ended as the last thread of the process') == (test == 't15'), 'last-thread log line')
        want(r['last_line_exit'], "the log's last line is not `program exited`")
    elif test == 't16':
        want(r['status'] == 7 and r['own'] == 7, 'exit code %s/%s, wanted 7' % (r['status'], r['own']))
        want(r['watchdog'] == 1, '%d watchdog lines, wanted 1' % r['watchdog'])
        want(r['last_line_exit'], "the log's last line is not `program exited`")
        want('D: waiting for an event' in so and 'D: the wait ended' not in so, 'the detach did not wait / its wait ended')
        want(10000 <= r['ms'] < 12000, 'took %.0f ms, wanted 10 to 12 s' % r['ms'])
        want(r['aimed'] == 2, '%d of 2 signals sent to the watchdog thread' % r['aimed'])
        want(r['dropped'] == 1, '%d dropped-event lines, wanted 1' % r['dropped'])
        want(r['stopped'] == '1', 'stopped %s threads, wanted 1' % r['stopped'])
        want(r['detached'] == 0, '%d detached lines, wanted 0 (dll_d is the first to detach)' % r['detached'])
    else:
        w.append('unknown test')
    return '; '.join(w)


jobs = []
for name, cnt in plan:
    for i in range(1, int(cnt) + 1):
        if name == 't2':
            jobs.append(('t2-%d' % i, 't2', [str(rng.randrange(1, 2 ** 31))], None))
        elif name in ('t8', 't8b'):
            jobs.append(('%s-%d' % (name, i), name, [], rng.randrange(40, 161)))
        elif name == 't8e':
            jobs.append(('t8e-%d' % i, name, [], rng.randrange(0, 41)))
        elif name in ('t10', 't11'):
            jobs.append(('%s-%d' % (name, i), name, [str(rng.randrange(1, 2 ** 31))], None))
        else:
            jobs.append(('%s-%d' % (name, i), name, [], None))

rows = []
t_start = time.time()
with ThreadPoolExecutor(JOBS) as ex, open(os.path.join(out, 'rows.jsonl'), 'w') as f:
    for r in ex.map(one, jobs):
        rows.append(r)
        f.write(json.dumps(r) + '\n')
        f.flush()
shutil.rmtree(TMP, ignore_errors=True)

TITLE = {'t1': 'T1 thread attach/detach', 't2': 'T2 ExitProcess(7) under load', 't3': 'T3 a stopped thread owns the critical section',
         't5': "T5 a stopped thread's pending receive", 't6': 'T6 ExitProcess from seven threads at once',
         't7': 'T7 ExitProcess(9) inside a DLL_PROCESS_DETACH', 't8': 'T8 console control event (SIGINT) under load',
         't8b': 'T8b SIGINT and a burst of 40 more', 't8e': 'T8e SIGINT in the first 40 ms',
         't9': 'T9 a stopped waiter on the completion port (3 s limit)', 't9i': 'T9i the same, no time limit',
         't10': 'T10 fatal error on another thread at ExitProcess', 't11': 'T11 host fault on another thread at ExitProcess',
         't12': 'T12 ExitProcess from DllMain(DLL_THREAD_ATTACH)', 't13': 'T13 ExitProcess from DllMain(DLL_THREAD_DETACH)',
         't14': 'T14 ExitThread on the main thread, a worker goes on', 't15': 'T15 the last thread returns after the main thread ended',
         't16': 'T16 a detach that waits for ever: the watchdog'}
lines = ['exit tests: %s, %d at a time, seed %d, %d runs in %.0f s' % (time.strftime('%Y-%m-%d %H:%M:%S'), JOBS, SEED, len(rows), time.time() - t_start),
         'binary: ' + binp + (' (each run under: %s)' % os.environ['PREFIX'] if os.environ.get('PREFIX') else '')]
np = nf = 0
for name, cnt in plan:
    rs = [r for r in rows if r['test'] == name]
    pre = [r for r in rs if r.get('pre_start')]
    rs = [r for r in rs if not r.get('pre_start')]
    bad = [r for r in rs if r['bad']]
    ms = sorted(r['ms'] for r in rs) or [0]
    cms = sorted(r['confirm_ms'] for r in rs if r['confirm_ms'] is not None)
    s = '%s: %d runs, %d bad; hangs %d, watchdog lines %d, unconfirmed stops %d, fatal/signal lines %d; ' % (
        TITLE.get(name, name), len(rs), len(bad), sum(r['hang'] for r in rs), sum(r['watchdog'] for r in rs),
        sum(r['unconfirmed'] for r in rs), sum(1 for r in rs if r['fatal']))
    if pre:
        s += '%d more left out (SIGINT before the first instruction of the program: no log file yet); ' % len(pre)
    s += 'host status %s; ' % ', '.join('%s x %d' % (k, sum(1 for r in rs if r['status'] == k)) for k in sorted(set(r['status'] for r in rs), key=str))
    s += 'run time %.0f / %.0f / %.0f ms; ' % (ms[0], ms[len(ms) // 2], ms[-1])
    if cms:
        s += 'stop confirmation %.2f / %.2f / %.2f ms; ' % (cms[0], cms[len(cms) // 2], cms[-1])
    if name == 't9':
        iw = sorted(int(r['iocp_wait_ms']) for r in rs if r.get('iocp_wait_ms') is not None)
        if iw:
            s += "the exiting thread's wait for its packet %d / %d / %d ms; " % (iw[0], iw[len(iw) // 2], iw[-1])
    if name in ('t10', 't11'):
        oc = {}
        for r in rs:
            oc[r.get('outcome')] = oc.get(r.get('outcome'), 0) + 1
        s += 'outcomes: %s; ' % ', '.join('%s x %d' % (k, v) for k, v in sorted(oc.items(), key=str))
    if name in ('t2', 't8', 't8e', 't8b', 't12', 't13'):
        s += 'through the critical section %d, by the abandoned-section rule %d; ' % (sum(r['detach_done'] for r in rs), sum(r['rule'] for r in rs))
    if name in ('t8', 't8e', 't8b'):
        se = sorted(r['sig_to_exit_ms'] for r in rs if r['sig_to_exit_ms'] is not None)
        if se:
            s += 'signal to exit %.0f / %.0f / %.0f ms; ' % (se[0], se[len(se) // 2], se[-1])
        if name != 't8e' and any(r.get('early') for r in rs):
            s += '%d of them came before the program was ready (a slow start) and were judged as T8e; ' % sum(bool(r.get('early')) for r in rs)
        if name == 't8e':
            s += "the program's handler ran in %d, not yet registered in %d; dll_d armed in %d; " % (
                sum(r['handler_runs'] == 1 for r in rs), sum(r['handler_runs'] == 0 for r in rs), sum(r['moved'] is not None for r in rs))
    lcs = [r['lc'] for r in rs if r.get('lc')]
    if lcs:
        s += 'lock check: %d stops, %d stopped threads that had taken host locks, %d lock operations, %d holding a lock after the stop, %d violation lines, %d stops with a waiter seen waking with its wait\'s mutex (given back within 10 ms: lockcheck.c); ' % (
            len(lcs), sum(x[0] for x in lcs), sum(x[1] for x in lcs), sum(x[2] for x in lcs), sum(r['lc_viol'] for r in rs), sum(r['lc_notes'] for r in rs))
    if os.path.basename(binp).endswith('_lockcheck') and len(lcs) != len(rs) and name not in ('t7', 't10', 't11'):
        bad = bad or [None]             # (a stop without its lock-check line)
        s += '%d of %d stops have no lock-check line; ' % (len(rs) - len(lcs), len(rs))
    ok = not bad and len(rs) + len(pre) == int(cnt) and len(rs) > 0
    np += ok
    nf += not ok
    lines.append(s + ('PASS' if ok else 'FAIL'))
    for r in [x for x in bad if x][:10]:
        lines.append('    BAD %s: %s' % (r['name'], r['bad']))
lines.append('run folder: ' + out)
lines.append('TOTAL: %d pass, %d fail' % (np, nf))
open(os.path.join(out, 'summary.txt'), 'w').write('\n'.join(lines) + '\n')
print('\n'.join(lines))
sys.exit(1 if nf else 0)
