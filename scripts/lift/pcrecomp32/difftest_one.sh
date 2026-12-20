#!/bin/sh
# difftest_one.sh - one function through pcrecomp difftest --pe (Unicorn reference vs the
# lifted C, seed 12345, 100 cases); log per VA to <log_dir>/<va>.txt, with "rc=N" appended.
#
# usage: sh difftest_one.sh <pe> <gen_dir> <log_dir> <va>
#   e.g. xargs -P 8 -n 1 sh difftest_one.sh "$CRYSIS_GAME/Bin32/CryInput.dll" gen logs/difftest < sample.txt
# Environment: PCRECOMP (required).
: "${PCRECOMP:?is not set (see scripts/env.example.sh)}"
[ $# -eq 4 ] || { echo "usage: sh difftest_one.sh <pe> <gen_dir> <log_dir> <va>" >&2; exit 2; }
pe=$1; gen=$2; logdir=$3; va=$4
mkdir -p "$logdir"
timeout 300 python3 "$PCRECOMP/tools/lift/difftest.py" --pe "$pe" --gen "$gen" --seed 12345 --cases 100 "$va" > "$logdir/$va.txt" 2>&1
echo "rc=$?" >> "$logdir/$va.txt"
