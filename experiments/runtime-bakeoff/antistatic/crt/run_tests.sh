#!/usr/bin/env bash
# run_tests.sh: runs the msvcr80 harness (bin/crt_harness, made by build.sh) once per test, T01..T20, then
# the performance run. One process per test, so a fatal stop (missing import, untranslated instruction)
# fails only that test; its FATAL line is the detail. Prints one line per test ending in PASS, FAIL or
# NOT_RUN and "TOTAL: n pass, m fail, k not run"; writes results.tsv and runs/<stamp>/.
# Run: bash "$CRYSIS_BAKE/sbx.sh" -- bash run_tests.sh
# (started outside the sandbox it runs each harness through $CRYSIS_BAKE/sbx.sh itself). Needs: CRYSIS_WORK.
set -u
D=$(cd "$(dirname "$0")" && pwd)
W=${CRYSIS_WORK:?set CRYSIS_WORK (see scripts/env.example.sh)}
B=${CRYSIS_BAKE:-$W/bakeoff}
if [ "${USER:-}" = player ] && [ "${HOME:-}" = /tmp ]; then SBX=(); else SBX=(bash "$B/sbx.sh" --); fi
[ -x "$D/bin/crt_harness" ] || { echo "bin/crt_harness missing: run build.sh first"; echo "TOTAL: 0 pass, 20 fail, 0 not run"; exit 1; }
RUN=$D/runs/$(date +%Y%m%d-%H%M%S)
mkdir -p "$RUN"
printf 'test\tresult\tdetail\n' > "$RUN/results.tsv"
np=0; nf=0; nn=0
for i in $(seq -w 1 20); do
  t=T$i; R=$RUN/$t; mkdir -p "$R/user"
  "${SBX[@]}" timeout 120 "$D/bin/crt_harness" --game "$D/game" --user "$R/user" --logfile "$R/run.log" \
      --harness-arg "$t" --harness-arg "$R/user" > "$R/stdout.txt" 2>&1
  code=$?
  line=$(grep -E "^$t " "$R/stdout.txt" | tail -1)
  if [ -z "$line" ]; then
    why=$(grep -m1 -E 'FATAL' "$R/run.log" 2>/dev/null | sed 's/^ *[0-9.]* \[[-0-9]*\] //')
    line="$t (no result): harness exit $code; ${why:-no FATAL line} FAIL"
  fi
  echo "$line"
  res=${line##* }; det=${line% *}; det=${det#* }
  case $res in PASS) np=$((np+1));; NOT_RUN) nn=$((nn+1));; *) res=FAIL; nf=$((nf+1));; esac
  printf '%s\t%s\t%s\n' "$t" "$res" "$(printf '%s' "$det" | tr '\t' ' ')" >> "$RUN/results.tsv"
done
R=$RUN/PERF; mkdir -p "$R/user"
"${SBX[@]}" timeout 300 "$D/bin/crt_harness" --game "$D/game" --user "$R/user" --logfile "$R/run.log" \
    --harness-arg PERF --harness-arg "$R/user" > "$R/stdout.txt" 2>&1
grep '^PERF' "$R/stdout.txt" || echo "PERF run failed (see $R/run.log)"
cp "$RUN/results.tsv" "$D/results.tsv"
echo "results: $D/results.tsv (run folder $RUN)"
echo "TOTAL: $np pass, $nf fail, $nn not run"
