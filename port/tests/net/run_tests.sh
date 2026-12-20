#!/usr/bin/env bash
# run_tests.sh [--build]: runs the network harness (build/bin/net_harness, made by build.sh) once per test,
# T1..T16. One process per test, so a fatal stop fails only that test. Prints one line per test ending in PASS
# or FAIL and "TOTAL: n pass, m fail"; writes results.tsv and runs/<stamp>/.
# The tests open sockets on 127.0.0.1 only. Run inside the sandbox (its own network namespace):
#   bash sbx.sh --rw <port folder> -- bash tests/net/run_tests.sh --build
set -u
D=$(cd "$(dirname "$0")" && pwd)
B=${OUT:-$D/build}
if [ "${1:-}" = --build ]; then bash "$D/build.sh" || { echo "build failed"; echo "TOTAL: 0 pass, 16 fail"; exit 1; }; fi
[ -x "$B/bin/net_harness" ] || { echo "build/bin/net_harness missing: run build.sh first"; echo "TOTAL: 0 pass, 16 fail"; exit 1; }
RUN=$D/runs/$(date +%Y%m%d-%H%M%S)
mkdir -p "$RUN"
printf 'test\tresult\tdetail\n' > "$RUN/results.tsv"
np=0; nf=0
echo "network interfaces here (/proc/net/dev): $(tail -n +3 /proc/net/dev | cut -d: -f1 | tr -d ' ' | tr '\n' ' ')"
for i in $(seq 1 16); do
  t=T$i; R=$RUN/$t; mkdir -p "$R/user"
  timeout 120 "$B/bin/net_harness" --game "$B/game" --user "$R/user" --logfile "$R/run.log" --log api,thread \
      --harness-arg "$t" > "$R/stdout.txt" 2>&1
  code=$?
  line=$(grep -E "^$t " "$R/stdout.txt" | tail -1)
  if [ -z "$line" ]; then
    why=$(grep -m1 -E 'FATAL|fatal' "$R/run.log" 2>/dev/null)
    line="$t (no result): harness exit $code; ${why:-no FATAL line} FAIL"
  fi
  echo "$line"
  res=${line##* }; det=${line% *}; det=${det#* }
  case $res in PASS) np=$((np+1));; *) res=FAIL; nf=$((nf+1));; esac
  printf '%s\t%s\t%s\n' "$t" "$res" "$(printf '%s' "$det" | tr '\t' ' ')" >> "$RUN/results.tsv"
done
cp "$RUN/results.tsv" "$D/results.tsv"
echo "results: $D/results.tsv (run folder $RUN)"
echo "TOTAL: $np pass, $nf fail"
