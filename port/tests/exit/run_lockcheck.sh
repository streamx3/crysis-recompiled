#!/usr/bin/env bash
# run_lockcheck.sh [N2 [N8]]: the load tests T2 (N2 runs, default 100) and T8 (N8, default 40) with
# build/bin/exit_harness_lockcheck (build.sh with LOCKCHECK=1): the same runtime objects plus
# src/lockcheck/lockcheck.c, which checks at every ExitProcess, after the stop, that no stopped thread holds
# a pthread mutex it took inside the runtime. It runs through run.sh / run.py (the same driver and pass rules
# as the plain tests; each test's line carries the lock-check sums: stops checked, stopped threads, lock
# operations, threads holding a lock, violation lines). Other tests with the same binary:
#   BIN=$PWD/tests/exit/build/bin/exit_harness_lockcheck bash tests/exit/run.sh t12=100 t13=100 ...
# Run inside the sandbox, from the staged port folder:  bash sbx.sh --rw "$PWD" -- bash tests/exit/run_lockcheck.sh
set -u
D=$(cd "$(dirname "$0")" && pwd)
B=${OUT:-}; [ -n "$B" ] || B=$D/build
[ -x "$B/bin/exit_harness_lockcheck" ] || { echo "$B/bin/exit_harness_lockcheck missing: LOCKCHECK=1 bash build.sh"; exit 1; }
BIN=$B/bin/exit_harness_lockcheck RUNDIR=${RUNDIR:-$D/runs/lockcheck-$(date +%Y%m%d-%H%M%S)} exec bash "$D/run.sh" t2=${1:-100} t8=${2:-40}
