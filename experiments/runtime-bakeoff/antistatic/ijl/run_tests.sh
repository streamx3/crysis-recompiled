#!/usr/bin/env bash
# run_tests.sh: runs bin/ijl_harness (default configuration: no registry override, so the library
# picks its own code path) on the shared test JPEGs, 20 decodes each, then check.py.
# Every step runs through the bake-off sandbox ($CRYSIS_BAKE/sbx.sh); started inside the sandbox already
# (bash "$CRYSIS_BAKE/sbx.sh" -- bash run_tests.sh) it runs the steps directly.
# Needs: CRYSIS_WORK; the JPEGs and MANIFEST.tsv in $CRYSIS_BAKE/shared/jpeg (scripts/bakeoff/make_test_jpegs.py).
set -u
D=$(cd "$(dirname "$0")" && pwd)
W=${CRYSIS_WORK:?set CRYSIS_WORK (see scripts/env.example.sh)}
B=${CRYSIS_BAKE:-$W/bakeoff}
J=${JPEG_DIR:-$B/shared/jpeg}
if [ "${USER:-}" = player ] && [ "${HOME:-}" = /tmp ]; then SBX=(); else SBX=(bash "$B/sbx.sh" --); fi
[ -f "$J/MANIFEST.tsv" ] || { echo "no $J/MANIFEST.tsv: run scripts/bakeoff/make_test_jpegs.py first"; exit 1; }
[ -x "$D/bin/ijl_harness" ] || { echo "bin/ijl_harness missing: run build.sh first"; echo "TOTAL: 0 pass, 1 fail"; exit 1; }
RUN=$D/runs/$(date +%Y%m%d-%H%M%S)
mkdir -p "$RUN/user" "$D/out"
"${SBX[@]}" "$D/bin/ijl_harness" --game "$D/game" --user "$RUN/user" --logfile "$RUN/run.log" \
    --harness-arg "$J/MANIFEST.tsv" --harness-arg "$J" --harness-arg "$D/out" --harness-arg 20 > "$RUN/stdout.txt" 2>&1
code=$?
echo "harness exit code $code (run log $RUN/run.log, stdout $RUN/stdout.txt)"
"${SBX[@]}" python3 "$D/check.py" "$D" "$J" "$RUN/run.log"
