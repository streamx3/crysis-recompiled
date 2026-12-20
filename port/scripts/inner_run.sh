#!/usr/bin/env bash
# inner_run.sh E SECS MODE [runtime options...]: one boot; called by run_server.sh (inside the sandbox).
# The server arguments: LAN only, bound to 127.0.0.1:64087, no GameSpy reporting, no patch check; MODE map adds
# +sv_gamerules InstantAction +map multiplayer/ia/armada.
set -u
. "$(dirname "$0")/common.sh"
E=$1; SECS=$2; MODE=$3; shift 3
cd "$S"
if [ "${NOBUILD:-0}" = 1 ]; then echo "build skipped (NOBUILD=1)" > "$E/build.txt"; else
  python3 scripts/build.py > "$E/build.txt" 2>&1 || { echo "BUILD FAILED"; tail -40 "$E/build.txt"; exit 1; }
fi
tail -3 "$E/build.txt"
ARGS=(+sv_lanonly 1 +sv_bind 127.0.0.1 +sv_port 64087 +sv_gs_report 0 +sv_gs_trackstats 0
      +net_check_for_patch 0 +net_download_patch 0 +sv_servername crdedtest)
[ "$MODE" = map ] && ARGS+=(+sv_gamerules InstantAction +map multiplayer/ia/armada)
echo "args: ${ARGS[*]}" > "$E/cmd.txt"
echo "runtime options: $*" >> "$E/cmd.txt"
date +%s.%N > "$E/start.txt"
( while sleep 10; do echo "== $(date +%T)"; ss -lunp 2>/dev/null; done ) > "$E/ss.txt" 2>&1 &
SSP=$!
timeout --preserve-status -s "${SIG:-INT}" -k 15 "$SECS" "${BIN:-$S/bin/crysis-server}" --game "$GAME" \
   --modules "$S/build/modules" --user "$E/user" --logfile "$E/runtime.log" "$@" -- "${ARGS[@]}" \
   > "$E/console.log" 2>&1 < /dev/null
RC=$?
kill $SSP 2>/dev/null
echo "exit code $RC" | tee "$E/exit.txt"
date +%s.%N > "$E/end.txt"
for f in $(find "$E/user" -iname 'server.log' 2>/dev/null); do cp "$f" "$E/Server.log"; done
[ -f "$E/Server.log" ] && python3 scripts/check_progress.py "$E/Server.log" > "$E/progress.txt" 2>&1 && tail -1 "$E/progress.txt"
tail -25 "$E/runtime.log" 2>/dev/null
