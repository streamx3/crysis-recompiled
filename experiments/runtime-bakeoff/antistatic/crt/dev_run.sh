#!/usr/bin/env bash
# dev_run.sh NAME [harness args...]: one harness run in runs/NAME (fresh user dir).
# Run via the sandbox: bash "$CRYSIS_BAKE/sbx.sh" -- bash dev_run.sh T07
D=$(cd "$(dirname "$0")" && pwd); N=$1; shift
R=$D/runs/$N; mkdir -p "$R/user"
A=(); for x in "$@"; do A+=(--harness-arg "$x"); done
timeout 120 "$D/bin/crt_harness" --game "$D/game" --user "$R/user" --logfile "$R/run.log" "${A[@]}" > "$R/stdout.txt" 2>&1
echo "exit $?"
