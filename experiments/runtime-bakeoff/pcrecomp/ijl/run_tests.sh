#!/usr/bin/env bash
# run_tests.sh - run the lifted ijl15.dll harness and check.py, each through the sandbox.
#   bash run_tests.sh            (from anywhere; calls $CRYSIS_BAKE/sbx.sh itself)
# Needs: build/ijl_host (build.sh); the game copy in $CRYSIS_WORK/game; the test JPEGs in
# $CRYSIS_BAKE/shared/jpeg (scripts/bakeoff/make_test_jpegs.py).
# Run 1 (--trace, 1 rep): the Windows API calls made by the DLL -> logs/api_trace.txt
# Run 2 (20 reps): outputs in out/, timings, then check.py -> results.tsv
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
CRYSIS_WORK=${CRYSIS_WORK:-$(cd "$HERE/../../.." && pwd)}
CRYSIS_BAKE=${CRYSIS_BAKE:-$CRYSIS_WORK/bakeoff}
SBX="bash $CRYSIS_BAKE/sbx.sh --"
DLL=${GAMEDLL:-$CRYSIS_WORK/game/Bin32/ijl15.dll}
JPG=${JPEG_DIR:-$CRYSIS_BAKE/shared/jpeg}
REPS=${REPS:-20}
mkdir -p "$HERE/out" "$HERE/logs"
cd "$HERE"

$SBX build/ijl_host "$DLL" "$JPG/MANIFEST.tsv" "$JPG" out --reps 1 --trace \
    --peek 0x60053C00:0x24 > logs/run_trace.out 2> logs/api_trace.txt
echo "[run] trace run exit $?"
grep '^\[hle\]' logs/api_trace.txt | sed 's/^\[hle\] //' | sort | uniq -c | sort -rn > logs/api_counts.txt

$SBX build/ijl_host "$DLL" "$JPG/MANIFEST.tsv" "$JPG" out --reps "$REPS" \
    --peek 0x60053C00:0x24 > logs/run.out 2> logs/run.err
rc=$?
echo "[run] timed run exit $rc"
grep -E '^(LOAD|DLLMAIN|VERSION|UNIMPL_TOTAL|DETACH|PEEK|NOTE)' logs/run.out

$SBX python3 check.py logs/run.out "$JPG" out results.tsv
