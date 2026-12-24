#!/usr/bin/env bash
# run.sh [N_EXIT]: every client-runtime test on one build (OUT, default ./build), inside the sandbox (started
# outside it re-runs itself through sbx.sh). One line a test ending in PASS or FAIL, then "TOTAL: n pass, m fail".
#   T1  heap        1,300 MB in one heap + 200 MB in the process heap, patterns, free space back      (item 1)
#   T2  cs          100,000 InitializeCriticalSection / DeleteCriticalSection cycles on 8 threads, x3  (item 2)
#   T3  suspend     SuspendThread on itself / ResumeThread counts, CREATE_SUSPENDED counts, x3         (item 3a)
#   T4  prio        Set/GetThreadPriority values; the host's nice values under keep / apply / lower    (item 3b)
#   T5  pulse       PulseEvent on manual- and auto-reset events, wait-all, wait-any, x3                (item 3c)
#   T6  sleep0      100,000 Sleep(0) and 2,000 hand-offs with option sleep0=yield                      (item 3d)
#   T7  timerexit   ExitProcess while multimedia timers run, N_EXIT runs (default 100), 4 at a time    (item 3e)
#   T8  bridgeexit  ExitProcess while threads are inside a Direct3D bridge macro's function, N_EXIT    (item 3e)
#   T9  hi          memory above 2 GB through every class of function (option arena_high=on); and the
#                   same with the option off must fail at its first step                               (item 4)
#   T10 usage       the usage counter's lines against what the guest made                              (item 5)
# Details in runs/<stamp>/. Env: OUT (the build folder), JOBS (4), HEAP_MB (1300).
set -u
D=$(cd "$(dirname "$0")" && pwd)
S=$(cd "$D/../.." && pwd)
if ! { [ "${USER:-}" = player ] && [ "${HOME:-}" = /tmp ]; }; then
  exec bash "$S/sbx.sh" --rw "$S" -- env OUT="${OUT:-}" JOBS="${JOBS:-4}" HEAP_MB="${HEAP_MB:-1300}" bash "$D/run.sh" "$@"
fi
B=${OUT:-}; [ -n "$B" ] || B=$D/build
JOBS=${JOBS:-4}; NE=${1:-100}; HEAP_MB=${HEAP_MB:-1300}
[ -x "$B/bin/crt_harness" ] || { echo "$B/bin/crt_harness missing: run build.sh first"; exit 1; }
export RUNS=$D/runs/$(date +%Y%m%d-%H%M%S)-$(basename "$B"); mkdir -p "$RUNS"
np=0; nf=0
res() { if [ "$1" = PASS ]; then np=$((np+1)); else nf=$((nf+1)); fi; echo "$2 $1"; }
ok() { [ "$(cut -d' ' -f1 "$RUNS/$1/status.txt" 2>/dev/null)" = 0 ] && grep -a -q "^RESULT .* PASS" "$RUNS/$1/stdout.txt"; }
fails() { grep -a -c '^CHECK FAILED' "$RUNS/$1/stdout.txt" 2>/dev/null; }
first() { grep -a -m1 "$2" "$RUNS/$1/stdout.txt" 2>/dev/null | sed 's/^ *[0-9.]* \[[-0-9]*\] //' | cut -c1-150; }
run() { bash "$D/one.sh" "$B" "$@" > /dev/null; }

# ---- T1
run heap 900 -- heap $HEAP_MB
if ok heap; then v=PASS; else v=FAIL; fi
res $v "T1 heap: $(first heap 'grown:' | sed 's/^heap: //'); $(first heap 'HeapValidate(block)' | sed 's/^heap: //'); $(first heap 'available virtual MB' | sed 's/^heap: //'); failed checks $(fails heap)$( [ $v = FAIL ] && echo "; first: $(first heap 'returned NULL\|CHECK FAILED\|FATAL')")"

# ---- T2
bad=0; for i in 1 2 3; do run cs-$i 120 -- cs; ok cs-$i || bad=$((bad+1)); done
[ $bad = 0 ] && v=PASS || v=FAIL
res $v "T2 critical-section slots: 3 runs, $bad bad; $(first cs-1 '^cs: 8 threads' | sed 's/^cs: //')$( [ $v = FAIL ] && echo "; first: $(first cs-1 'FATAL\|CHECK FAILED')")"

# ---- T3
bad=0; for i in 1 2 3; do run suspend-$i 120 -- suspend; ok suspend-$i || bad=$((bad+1)); done
simp=$(grep -a -c 'SIMPLIFIED, a running thread is not suspended' "$RUNS/suspend-1/run.log" 2>/dev/null)
[ $bad = 0 ] && [ "$simp" = 1 ] && v=PASS || v=FAIL
res $v "T3 SuspendThread / ResumeThread: 3 runs, $bad bad, failed checks in the first $(fails suspend-1); SIMPLIFIED log lines for the one suspension of a running thread: $simp; $(first suspend-1 '2,000 self-suspensions' | sed 's/^suspend: //')"

# ---- T4
run prio 60 -- prio
bash "$D/prio_host.sh" "$B" prio-keep keep > /dev/null; bash "$D/prio_host.sh" "$B" prio-apply apply > /dev/null; bash "$D/prio_host.sh" "$B" prio-lower lower > /dev/null
nz() { awk '$2 != 0' "$RUNS/$1/nice.txt" 2>/dev/null | wc -l; }
host="host nice values (threads not at 0): keep $(nz prio-keep), apply $(nz prio-apply), lower $(nz prio-lower) of $(wc -l < "$RUNS/prio-lower/nice.txt" 2>/dev/null)"
lim=$(awk '/Max nice priority/ {print $4}' /proc/self/limits)
v=FAIL
if ok prio && ok prio-keep && ok prio-apply && ok prio-lower && [ "$(nz prio-keep)" = 0 ]; then
  if [ "$lim" = 0 ]; then
    # this host lets nothing be undone: apply changes nothing, lower changes something
    [ "$(nz prio-apply)" = 0 ] && [ "$(nz prio-lower)" -gt 0 ] && grep -a -q 'changes nothing (SIMPLIFIED)' "$RUNS/prio-apply/run.log" && v=PASS
  else
    v=PASS; host="$host (RLIMIT_NICE $lim: the applied values are not checked by this script)"
  fi
fi
res $v "T4 thread priority: values read back, failed checks $(fails prio); RLIMIT_NICE $lim; $host"

# ---- T5
bad=0; for i in 1 2 3; do run pulse-$i 120 -- pulse; ok pulse-$i || bad=$((bad+1)); done
[ $bad = 0 ] && v=PASS || v=FAIL
res $v "T5 PulseEvent: 3 runs, $bad bad$( [ $v = FAIL ] && echo "; status of the first: $(cat "$RUNS/pulse-1/status.txt" | cut -d' ' -f1) (124 = it hung), $(first pulse-1 'CHECK FAILED\|pulse: A:')"); $(first pulse-1 '^pulse: E:' | sed 's/^pulse: //')"

# ---- T6
run sleep0 300 --option sleep0=yield -- sleep0
if ok sleep0; then v=PASS; else v=FAIL; fi
res $v "T6 Sleep(0), option sleep0=yield: $(first sleep0 'calls of Sleep(0)' | sed 's/^sleep0: //'); $(first sleep0 'hand-offs' | sed 's/^sleep0: //')"

# ---- T7, T8
exit_runs() { # mode
  seq 1 "$NE" | xargs -P "$JOBS" -I{} bash "$D/one.sh" "$B" $1-{} 40 -- $1 {}7 > /dev/null
  local bad=0 rule=0 wd=0 moved=0 unc=0 max=0 hung=0
  for i in $(seq 1 "$NE"); do
    r=$RUNS/$1-$i; read -r code ms rss < "$r/status.txt"
    [ "$ms" -gt "$max" ] && max=$ms
    m=$(grep -a -o 'workers moved=[0-9]*' "$r/stdout.txt" | head -1 | cut -d= -f2)
    w=$(grep -a -c 'did not finish in 10 s' "$r/run.log"); u=$(grep -a -c 'did not confirm' "$r/run.log")
    ru=$(grep -a -c 'needs critical section' "$r/run.log"); dn=$(grep -a -c '^D: detach done' "$r/stdout.txt")
    wd=$((wd + w)); unc=$((unc + u)); rule=$((rule + ru)); [ "${m:-x}" != 0 ] && moved=$((moved + 1)); [ "$code" != 7 ] && hung=$((hung + 1))
    good=1
    [ "$code" = 7 ] && [ "${m:-x}" = 0 ] && [ "$w" = 0 ] && [ "$u" = 0 ] && [ $((ru + dn)) = 1 ] && grep -a -q '^D: heap bad=0' "$r/stdout.txt" && grep -a -q '^D: file ok=1' "$r/stdout.txt" || good=0
    [ "$1" = bridgeexit ] && { grep -a -q '^D: bridge call=' "$r/stdout.txt" || good=0; }
    [ $good = 1 ] || bad=$((bad + 1))
  done
  [ $bad = 0 ] && v=PASS || v=FAIL
  echo "$NE runs, $bad bad: counters moved after the stop in $moved, the 10 s watchdog in $wd, not ended with code 7 in $hung, unconfirmed stops $unc, ended by the abandoned-section rule $rule; longest run $max ms|$v"
}
l=$(exit_runs timerexit); res "${l##*|}" "T7 ExitProcess with multimedia timers running: ${l%|*}"
l=$(exit_runs bridgeexit); res "${l##*|}" "T8 ExitProcess with threads inside a Direct3D bridge macro's function: ${l%|*}"

# ---- T9
run hi-on 300 --option arena_high=on -- hi
run hi-off 300 --option arena_high=off -- hi
if ok hi-on && ! ok hi-off && grep -a -q 'memory above 2 GB once the low block is full' "$RUNS/hi-off/stdout.txt"; then v=PASS; else v=FAIL; fi
res $v "T9 memory above 2 GB: option on: $(grep -a '^RESULT' "$RUNS/hi-on/stdout.txt" | tail -1 | cut -d' ' -f3-), $(first hi-on 'low block filled' | sed 's/^hi: //'); option off: $(grep -a '^RESULT' "$RUNS/hi-off/stdout.txt" | tail -1 | cut -d' ' -f3-) (must fail: no memory there)$( ok hi-on || echo "; first: $(first hi-on 'CHECK FAILED\|FATAL')")"

# ---- T10
run usage 60 --option usage=1 -- usage
u=$RUNS/usage/stdout.txt
after() { awk -v s="$1" -v k="$2" '$0 ~ "^usage: step " s {on=1; next} on && $0 ~ k {print; exit}' "$u" | sed 's/^ *[0-9.]* \[[-0-9]*\] //'; }
m1=$(after 1 'usage: heaps'); c1=$(after 1 'usage: critical'); c2=$(after 2 'usage: critical'); m2=$(after 2 'usage: heaps'); r1=$(after 1 'usage: memory')
v=FAIL
if ok usage && echo "$c1" | grep -q 'critical sections 70[0-9] in use' && echo "$c1" | grep -q 'threads 3 alive, 7 made' &&
   echo "$m1" | grep -q -E 'by size: 7e00000[0-9] [0-9]+ segment\(s\) 3[0-9][0-9] MB' && echo "$c2" | grep -q 'deleted while held 2; ' &&
   echo "$c2" | grep -q 'critical sections 10[0-9] in use' && echo "$m2" | grep -q -E 'heaps [0-9]+: [0-9]+ segment\(s\), [0-9] MB' &&
   [ "$(grep -a -c 'usage: memory' "$u")" -ge 4 ]; then v=PASS; fi
res $v "T10 usage counter: after step 1: ${m1#usage: } | ${c1#usage: }; after step 2: ${c2#usage: }"

echo "run folder: $RUNS"
echo "TOTAL: $np pass, $nf fail"
