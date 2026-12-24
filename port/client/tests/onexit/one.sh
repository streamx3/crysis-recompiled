#!/usr/bin/env bash
# one.sh BUILD NAME -- MODE ARGS...: one run of BUILD/bin/oe_harness inside the sandbox; writes runs/NAME/{stdout.txt,
# run.log,status.txt}; prints "NAME: status S; <RESULT line>; <WALK DONE line>; <FATAL line if any>".
D=$(cd "$(dirname "$0")" && pwd)
B=$1; NAME=$2; shift 3
R=${RUNS:-$D/runs}/$NAME; rm -rf "$R"; mkdir -p "$R/user"
timeout -k 2 30 "$B/bin/oe_harness" --game "$B/game" --user "$R/user" --logfile "$R/run.log" -- "$@" > "$R/stdout.txt" 2>&1 < /dev/null
code=$?; echo "$code" > "$R/status.txt"; rm -rf "$R/user"
echo "$NAME: status $code; $(grep -a '^RESULT' "$R/stdout.txt" | tail -1); $(grep -a '^WALK DONE' "$R/stdout.txt" | tail -1); $(grep -a -m1 'FATAL' "$R/run.log" | sed 's/^ *[0-9.]* \[[0-9]*\] //')"
