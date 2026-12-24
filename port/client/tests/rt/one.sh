#!/usr/bin/env bash
# one.sh OUT NAME TIMEOUT [runtime options...] -- MODE [args...]: one run of OUT/bin/crt_harness (inside the
# sandbox). Writes runs/NAME/{stdout.txt,run.log,status.txt (host exit status, wall ms, peak RSS kB)}.
# Env: RUNS (default <this folder>/runs), CRT_* variables pass through to the runtime (its PORT_ENV is CRT).
D=$(cd "$(dirname "$0")" && pwd)
B=$1; NAME=$2; TMO=$3; shift 3
ropts=(); while [ $# -gt 0 ] && [ "$1" != -- ]; do ropts+=("$1"); shift; done; shift
R=${RUNS:-$D/runs}/$NAME; rm -rf "$R"; mkdir -p "$R/user"
t0=$(date +%s%N)
/usr/bin/time -f '%M' -o "$R/rss.txt" timeout -k 2 "$TMO" "$B/bin/crt_harness" --game "$B/game" --user "$R/user" --logfile "$R/run.log" "${ropts[@]}" -- "$@" > "$R/stdout.txt" 2>&1 < /dev/null
code=$?
ms=$(( ($(date +%s%N) - t0) / 1000000 ))
echo "$code $ms $(tail -1 "$R/rss.txt" 2>/dev/null)" > "$R/status.txt"
rm -rf "$R/user"
echo "$NAME: status $code, $ms ms, peak RSS $(tail -1 "$R/rss.txt") kB; $(grep -a '^RESULT' "$R/stdout.txt" | tail -1)"
