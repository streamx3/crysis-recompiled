#!/usr/bin/env bash
# setup_toolkit.sh [CHECKOUT]: make toolkit/ in the staged client folder = AntiStatic Recomp Toolkit commit d25ba47
# (git archive of CHECKOUT, default $TOOLKIT, else $ANTISTATIC) + every diff in toolkit-patches/series-client (the
# server's 33 diffs, then the client's 67). The checkout is only read. Refuses when toolkit/ exists (remove it first,
# or FORCE=1 to replace it). Runs git, tar and patch only; it executes no toolkit code, so it may run outside the
# sandbox.
set -eu
. "$(dirname "$0")/common.sh"
CHECKOUT=${1:-${TOOLKIT:-${ANTISTATIC:-}}}
[ -n "$CHECKOUT" ] || { echo "give the toolkit checkout as argument, or set TOOLKIT" >&2; exit 2; }
if [ -e "$S/toolkit" ]; then
  [ "${FORCE:-0}" = 1 ] || { echo "$S/toolkit exists (FORCE=1 replaces it)" >&2; exit 1; }
  rm -rf "$S/toolkit"
fi
bash "$S/toolkit-patches/apply_series.sh" --series series-client --export "$CHECKOUT" "$S/toolkit"
