#!/usr/bin/env bash
# run.sh BUILD N [TAG]: the __dllonexit cases on one build (build-before or build-after), inside the sandbox (started
# outside it, it re-runs itself through sbx.sh). Each case N times, except lifo (N/10, at least 1). Pass rules:
#   E1a walk 44 1   44 registrations (CrySystem's count at its detach in run d01), the first function the walk calls
#                   registers another one: status 0, RESULT PASS (44 calls in reverse order, the new one not called,
#                   no FATAL)
#   E1b walk 40 1   the same with 40;  E1c walk 20 1: below 32, Wine's rule does not move either (control)
#   E1d lifo 1000   1,000 registrations: last-in-first-out order, the block moves only when full, growth steps
#   E1f walk 44 1 1016 / lifo 1000 0 1016: the same with Wine msvcrt's small-block heap on (_set_sbh_threshold(1016),
#                   as CrySystem does), the table taken after it
#   E1e walk 32 1   REPORT ONLY: the table exactly full when the walk registers: Microsoft's rule grows it too, and
#                   the block may move (here: the runtime's heap never grows a block in place)
# Prints one line per case and writes runs/<stamp>-<build>-<TAG>/summary.txt.
set -u
D=$(cd "$(dirname "$0")" && pwd)
X=$(cd "$D/../.." && pwd)
if ! { [ "${USER:-}" = player ] && [ "${HOME:-}" = /tmp ]; }; then
  exec bash "$X/sbx.sh" --rw "$X" -- bash "$D/run.sh" "$@"
fi
B=$D/$1; N=$2; TAG=${3:-run}
export RUNS=$D/runs/$(date +%Y%m%d-%H%M%S)-$1-$TAG; mkdir -p "$RUNS"
one() { # name args...: prints PASS/FAIL per run into $RUNS/name.rows
  local name=$1; shift
  bash "$D/one.sh" "$B" "$name" -- "$@" >> "$RUNS/$name.rows"
}
for c in "walk 44 1" "walk 40 1" "walk 20 1" "lifo 1000" "walk 44 1 1016" "lifo 1000 0 1016" "walk 32 1"; do
  name=${c// /_}; n=$N; [ "${c%% *}" = lifo ] && { n=$((N / 10)); [ $n -lt 1 ] && n=1; }
  for i in $(seq $n); do one "$name-$i" $c; done
  cat "$RUNS"/$name-*.rows > "$RUNS/$name.all"; rm -f "$RUNS"/$name-*.rows
  pass=$(grep -c 'status 0; RESULT PASS' "$RUNS/$name.all"); fatal=$(grep -c 'FATAL' "$RUNS/$name.all")
  echo "$name: $n runs, $pass PASS (status 0 and RESULT PASS), $fatal with a FATAL; first: $(head -1 "$RUNS/$name.all" | cut -d';' -f2-4)" | tee -a "$RUNS/summary.txt"
done
echo "runs in $RUNS"
