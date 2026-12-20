#!/usr/bin/env bash
# run_tests.sh - run the lifted msvcr80.dll harness (build/crt_host, made by build.sh).
# Run it through the sandbox:  bash "$CRYSIS_BAKE/sbx.sh" -- bash run_tests.sh
# Prints one line per test ending in PASS, FAIL or NOT_RUN, then "TOTAL: n pass, m fail, k not run".
# Run 1: tests T01..T20 + performance (logs/run.out, logs/run.err) -> results.tsv
# Run 2 (unless NOTRACE=1): the same tests with the Windows API trace on -> logs/api_counts.txt
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
CRYSIS_WORK=${CRYSIS_WORK:-$(cd "$HERE/../../.." && pwd)}
DLL=${DLL:-${WINE_MSVCR80:-${CRYSIS_BAKE:-$CRYSIS_WORK/bakeoff}/crt-wine/msvcr80.dll}}
BIN=${BIN:-$HERE/build/crt_host}
cd "$HERE"
mkdir -p logs
RUN=scratch_$(date +%Y%m%d_%H%M%S)_$$        # a fresh guest C:\ for this run
mkdir -p "$RUN"
"$BIN" "$DLL" "$HERE/$RUN" --perf > logs/run.out 2> logs/run.err
rc=$?
grep -E '^(LOAD|DLLMAIN|DATAEXP|PERF|UNIMPL_TOTAL|DETACH)' logs/run.out
{ printf 'test\tresult\tdetail\n'; grep -E '^T[0-9]{2}	' logs/run.out | awk -F'\t' '{r=tolower($2); print $1"\t"r"\t"$3}'; } > results.tsv
grep -E '^T[0-9]{2}	' logs/run.out | awk -F'\t' '{print $1": "$3" ... "$2}'
if [ "${NOTRACE:-0}" != 1 ]; then
  RUN2=${RUN}_trace; mkdir -p "$RUN2"
  "$BIN" "$DLL" "$HERE/$RUN2" --trace > logs/run_trace.out 2> logs/api_trace.txt
  rc2=$?
  grep '^\[hle\]' logs/api_trace.txt | sed 's/^\[hle\] //' | sort | uniq -c | sort -rn > logs/api_counts.txt
  echo "[run] trace run exit $rc2, $(wc -l < logs/api_counts.txt) distinct APIs called (logs/api_counts.txt)"
fi
echo "[run] exit code $rc"
n=$(grep -c '^T[0-9][0-9]	PASS' logs/run.out); m=$(grep -c '^T[0-9][0-9]	FAIL' logs/run.out); k=$(grep -c '^T[0-9][0-9]	NOT_RUN' logs/run.out)
for i in $(seq -w 1 20); do
  grep -q "^T$i	" logs/run.out || { echo "T$i: no result line (the harness stopped before it, see logs/run.err) ... FAIL"; printf 'T%s\tfail\tno result line: harness stopped\n' "$i" >> results.tsv; m=$((m + 1)); }
done
echo "TOTAL: $n pass, $m fail, $k not run"
