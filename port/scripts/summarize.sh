#!/usr/bin/env bash
# summarize.sh TAG: one line per boot evidence/*-map-TAG-N (exit, level loaded and load time, checkpoints,
# first fatal/crash line), then the totals.
set -u
. "$(dirname "$0")/common.sh"
cd "$S"
n=0; crash=0; loaded=0
for E in $(ls -d evidence/*-map-"$1"-* 2>/dev/null | sort -t- -k5n); do
  n=$((n+1))
  ex=$(cat "$E/exit.txt" 2>/dev/null)
  c=$(grep -aE -m1 "FATAL|fatal|signal 11|SIGSEGV|not implemented" "$E/runtime.log" "$E/console.log" 2>/dev/null | head -1)
  [ -n "$c" ] && crash=$((crash+1))
  lt=$(grep -ao "loading time: [0-9.]* seconds" "$E/Server.log" 2>/dev/null | head -1)
  [ -n "$lt" ] && loaded=$((loaded+1))
  cp=$(tail -1 "$E/progress.txt" 2>/dev/null)
  echo "$(basename "$E") | $ex | ${lt:-not loaded} | $cp | ${c:-no crash}"
done
echo "TOTAL boots $n, crashes $crash, level loaded $loaded"
