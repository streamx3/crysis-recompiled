#!/usr/bin/env bash
# run.sh [--build] [N | name=count ...]: the exit tests (build/bin/exit_harness, made by build.sh), driven and
# judged by run.py (its head describes every test and its pass rule).
#   no argument      the routine plan: t1=1 t2=300 t3=20 t5=5 t6=30 t7=1 t8=40 t8b=20 t8e=40 t9=20 t9i=5 t10=100
#                    t11=40 t12=20 t13=20 t14=10 t15=10 t16=2
#   N                the routine plan with t2=N (tests/run_suites.sh passes EXIT_RUNS)
#   name=count ...   exactly these, e.g. `t2=1000 t10=1080`; `all=300` stands for every test 300 times
# Prints one line per test ending in PASS or FAIL, the run folder and "TOTAL: n pass, m fail"; details in
# runs/<stamp>/ (summary.txt, rows.jsonl, bad/, sample/).
# Run inside the sandbox, from the staged port folder:  bash sbx.sh --rw "$PWD" -- bash tests/exit/run.sh
# Env: OUT (build folder), JOBS (4), SEED, PREFIX (a command put before each run, e.g. "taskset -c 5": every
# run on one CPU), BIN (another harness binary, e.g. build/bin/exit_harness_lockcheck), RUNDIR, HANG_S.
set -u
D=$(cd "$(dirname "$0")" && pwd)
B=${OUT:-}; [ -n "$B" ] || B=$D/build
ALL="t1 t2 t3 t5 t6 t7 t8 t8b t8e t9 t9i t10 t11 t12 t13 t14 t15 t16"
if [ "${1:-}" = --build ]; then shift; OUT=$B bash "$D/build.sh" > "$D/build.out" 2>&1 || { echo "build failed"; tail -5 "$D/build.out"; echo "TOTAL: 0 pass, 18 fail"; exit 1; }; fi
PLAN="t1=1 t2=300 t3=20 t5=5 t6=30 t7=1 t8=40 t8b=20 t8e=40 t9=20 t9i=5 t10=100 t11=40 t12=20 t13=20 t14=10 t15=10 t16=2"
case "${1:-}" in
  "") ;;
  *=*) PLAN=""; for a in "$@"; do case "$a" in all=*) for t in $ALL; do PLAN="$PLAN $t=${a#all=}"; done ;; *) PLAN="$PLAN $a" ;; esac; done ;;
  *) PLAN=$(echo "$PLAN" | sed "s/t2=300/t2=$1/") ;;
esac
BIN=${BIN:-$B/bin/exit_harness}; GAME=$B/game
[ -x "$BIN" ] || { echo "$BIN missing: run build.sh first"; echo "TOTAL: 0 pass, 18 fail"; exit 1; }
RUN=${RUNDIR:-$D/runs/$(date +%Y%m%d-%H%M%S)}; mkdir -p "$RUN"
exec python3 "$D/run.py" "$RUN" "$BIN" "$GAME" $PLAN
