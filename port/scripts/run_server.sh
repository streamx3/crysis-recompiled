#!/usr/bin/env bash
# run_server.sh [SECONDS] [map|nomap] [runtime options...]: one boot of the server with a time limit, started
# from the host. By default it builds what changed first (build.py; NOBUILD=1 skips that).
# The boot runs inside the sandbox: SBX is the command prefix, default "bash <port folder>/sbx.sh --rw <port
# folder> --" (the copy stage.sh puts there); SBX=none runs without a sandbox (then the server's UDP socket is
# on the host's loopback).
# Saves under evidence/<stamp>-<mode>[-TAG]/: runtime.log (runtime --logfile), console.log (stdout+stderr),
# Server.log (copied from the user folder), user/ (the whole --user folder), ss.txt (UDP sockets seen from the
# same sandbox every 10 s), progress.txt (scripts/check_progress.py), cmd.txt, exit.txt, start.txt, end.txt.
# At the end of the time limit it sends SIGINT (SIG=TERM for SIGTERM).
# Environment: NOBUILD=1, TAG=x (stamp suffix), BIN=path (another binary), SIG=INT|TERM,
#   SEED=<evidence folder>: start from a copy of that run's user folder (a second boot, existing profile).
# Runtime options after the mode, for example: --option cpu=p3, --log api,thread, --trace-calls FILE.
set -u
. "$(dirname "$0")/common.sh"
SECS=${1:-60}; MODE=${2:-nomap}; shift 2 2>/dev/null || shift $#
STAMP=$(date +%Y%m%d-%H%M%S)-$MODE${TAG:+-$TAG}
E=$S/evidence/$STAMP; mkdir -p "$E/user"
echo "$E"
if [ -n "${SEED:-}" ]; then cp -r "$SEED/user/." "$E/user/" && echo "user folder seeded from $SEED" > "$E/seed.txt"; fi
SBX=${SBX:-bash $S/sbx.sh --rw $S --}
[ "$SBX" = none ] && SBX=
exec $SBX env CRYSIS_WORK="${CRYSIS_WORK:-}" SERVER_GAME="$GAME" NOBUILD="${NOBUILD:-0}" \
  BIN="${BIN:-$S/bin/crysis-server}" SIG="${SIG:-INT}" bash "$S/scripts/inner_run.sh" "$E" "$SECS" "$MODE" "$@"
