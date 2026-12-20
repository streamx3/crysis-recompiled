#!/bin/bash
# syntax_one.sh - gcc -O0 -fsyntax-only on one generate64 translation unit, timed; writes
# <log_dir>/<name>.syntax.log and <name>.syntax.time and prints "<name> rc=N <time line>".
#
# usage: bash syntax_one.sh <gen_dir> <log_dir> <file.c>
#   e.g. ls gen/*.c | xargs -P4 -n1 bash syntax_one.sh gen logs/cc
# Environment: PCRECOMP (required; headers from $PCRECOMP/runtime/recomp64_cpu).
: "${PCRECOMP:?is not set (see scripts/env.example.sh)}"
[ $# -eq 3 ] || { echo "usage: bash syntax_one.sh <gen_dir> <log_dir> <file.c>" >&2; exit 2; }
gen=$1; logdir=$2; f=$3; b=$(basename "$f" .c)
mkdir -p "$logdir"
/usr/bin/time -f "%e s %M KB rc=%x" -o "$logdir/$b.syntax.time" gcc -std=gnu11 -O0 -fsyntax-only -fmax-errors=0 -I"$PCRECOMP/runtime/recomp64_cpu" -I"$gen" "$f" > "$logdir/$b.syntax.log" 2>&1
echo "$b rc=$? $(tail -1 "$logdir/$b.syntax.time")"
