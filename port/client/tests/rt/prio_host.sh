#!/usr/bin/env bash
# prio_host.sh OUT NAME MODE: the "prio" mode run with --option thread_priority=MODE (keep|apply|lower) and
# --log thread; while the guest holds its seven threads, every host thread's nice value is read from
# /proc/<pid>/task/<tid>/stat (field 19) into runs/NAME/nice.txt ("tid nice" lines). Inside the sandbox.
D=$(cd "$(dirname "$0")" && pwd)
B=$1; NAME=$2; MODE=$3
R=${RUNS:-$D/runs}/$NAME; rm -rf "$R"; mkdir -p "$R/user"
"$B/bin/crt_harness" --game "$B/game" --user "$R/user" --logfile "$R/run.log" --log thread --option thread_priority=$MODE -- prio > "$R/stdout.txt" 2>&1 < /dev/null &
pid=$!
for i in $(seq 1 100); do grep -a -q '^prio: HOLD' "$R/stdout.txt" 2>/dev/null && break; sleep 0.05; done
for t in /proc/$pid/task/*; do echo "$(basename $t) $(awk '{print $19}' $t/stat 2>/dev/null)"; done > "$R/nice.txt"
wait $pid; echo "$? 0 0" > "$R/status.txt"
rm -rf "$R/user"
echo "$NAME: status $(cut -d' ' -f1 "$R/status.txt"); $(grep -a '^RESULT' "$R/stdout.txt" | tail -1); host nice values: $(awk '{print $2}' "$R/nice.txt" | sort -n | uniq -c | awk '{printf "%sx%s ", $1, $2}')"
