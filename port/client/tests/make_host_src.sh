#!/usr/bin/env bash
# make_host_src.sh: tests/host-src = the server's host code (server-src/, a copy of the repository's port/src made by
# stage.sh) + the two diffs in tests/host-src-patches (GlobalMemoryStatus with the runtime's range above 2 GB; the
# client's runtime options header). The guest tests (rt, cipow, onexit) link their harness with it: net/, winapi/
# (with headless_win.c, the stand-in for the toolkit's SDL3 layer) and port/port_server.c. Plain copies and patch only.
# Difference from the work runs: those used the server's host code as of round 3 of the server work with the same two
# diffs; this is the published round-4 code (net_iocp.c and port_server.c differ: completion-port wake-ups and the
# start-up signal handling).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
S=$(cd "$D/.." && pwd)
[ -d "$S/server-src/winapi" ] || { echo "no $S/server-src (run port/client/stage.sh)" >&2; exit 1; }
T=$D/host-src.tmp; rm -rf "$T"; mkdir -p "$T"
cp -r "$S/server-src" "$T/src"
for p in "$D"/host-src-patches/*.diff; do
  tail -n +2 "$p" | (cd "$T" && patch -p1 -F0 --no-backup-if-mismatch --batch -s) || { echo "FAILED: $p"; exit 1; }
  echo "applied $(basename "$p")"
done
rm -rf "$D/host-src"; mv "$T/src" "$D/host-src"; rm -rf "$T"
echo "tests/host-src ready"
