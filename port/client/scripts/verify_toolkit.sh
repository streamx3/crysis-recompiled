#!/usr/bin/env bash
# verify_toolkit.sh [CHECKOUT]: check that toolkit/ in the staged client folder equals a fresh export of commit
# d25ba47 from CHECKOUT (default $TOOLKIT, else $ANTISTATIC) with every diff of toolkit-patches/series-client applied.
# Prints IDENTICAL, or DIFFERENT and the start of the difference (full list in logs/verify_toolkit.diff).
# toolkit/build (the self-test's output) and __pycache__ folders are not compared.
set -eu
. "$(dirname "$0")/common.sh"
CHECKOUT=${1:-${TOOLKIT:-${ANTISTATIC:-}}}
[ -n "$CHECKOUT" ] || { echo "give the toolkit checkout as argument, or set TOOLKIT" >&2; exit 2; }
[ -d "$S/toolkit" ] || { echo "$S/toolkit does not exist (scripts/setup_toolkit.sh)" >&2; exit 1; }
V=$S/verify-tree-$$
trap 'rm -rf "$V"' EXIT
bash "$S/toolkit-patches/apply_series.sh" --series series-client --export "$CHECKOUT" "$V" > "$S/logs/verify_toolkit.apply" 2>&1 \
  || { cat "$S/logs/verify_toolkit.apply"; echo DIFFERENT; exit 1; }
if diff -r --exclude=__pycache__ --exclude=build "$V" "$S/toolkit" > "$S/logs/verify_toolkit.diff"; then
  echo IDENTICAL
else
  echo DIFFERENT; head -20 "$S/logs/verify_toolkit.diff"; exit 1
fi
