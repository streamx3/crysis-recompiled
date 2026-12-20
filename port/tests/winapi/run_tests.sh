#!/usr/bin/env bash
# run_tests.sh: runs bin/winapi_harness (made by build.sh) with guest arguments after "--", prints one line
# per check ending in PASS/FAIL and "TOTAL: n pass, m fail"; checks that the console markers reached the
# host's stdout; writes results.tsv and runs/<stamp>/. Run inside the sandbox.
set -u
D=$(cd "$(dirname "$0")" && pwd)
[ -x "$D/bin/winapi_harness" ] || { echo "bin/winapi_harness missing: run build.sh first"; echo "TOTAL: 0 pass, 1 fail"; exit 1; }
RUN=$D/runs/$(date +%Y%m%d-%H%M%S)
mkdir -p "$RUN/user" "$RUN/game"
cp "$D/build/game/"* "$RUN/game/"
# guest arguments: a Crysis-like server line plus quoting cases (space, embedded quote, trailing backslash)
timeout 120 "$D/bin/winapi_harness" --game "$RUN/game" --user "$RUN/user" --logfile "$RUN/run.log" \
    --harness-arg "$RUN/user" --harness-arg "+map" --harness-arg "multiplayer/ia/armada" \
    --harness-arg "a b" --harness-arg 'q"x' --harness-arg 'dir\' \
    -- "+map" "multiplayer/ia/armada" "a b" 'q"x' 'dir\' > "$RUN/stdout.txt" 2>&1
code=$?
grep -E ' (PASS|FAIL)$' "$RUN/stdout.txt"
np=$(grep -c ' PASS$' "$RUN/stdout.txt"); nf=$(grep -c ' FAIL$' "$RUN/stdout.txt")
for m in WA-MARK-WRITECONSOLEA WA-MARK-WRITECONSOLEW WA-MARK-WRITEFILE; do
  if grep -qx "$m" "$RUN/stdout.txt"; then echo "console marker $m on host stdout PASS"; np=$((np+1)); else echo "console marker $m on host stdout FAIL"; nf=$((nf+1)); fi
done
if ! grep -q '^TOTAL:' "$RUN/stdout.txt"; then
  echo "harness did not finish (exit $code): $(grep -m1 FATAL "$RUN/run.log" 2>/dev/null) FAIL"; nf=$((nf+1))
fi
{ printf 'check\tresult\n'; grep -E ' (PASS|FAIL)$' "$RUN/stdout.txt" | sed -E 's/^([^:]*): .* (PASS|FAIL)$/\1\t\2/'; } > "$RUN/results.tsv"
cp "$RUN/results.tsv" "$D/results.tsv"
echo "run folder: $RUN"
echo "TOTAL: $np pass, $nf fail"
