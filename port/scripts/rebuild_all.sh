#!/usr/bin/env bash
# rebuild_all.sh: full clean rebuild. Run inside the sandbox, from the staged port folder:
#   bash sbx.sh --rw "$PWD" -- env TOOLKIT="$TOOLKIT" bash scripts/rebuild_all.sh
#  1. toolkit/ = pristine d25ba47 + toolkit-patches/series (verify_toolkit.sh, needs TOOLKIT, a checkout inside
#     $CRYSIS_WORK so the sandbox can see it; skipped with a note when TOOLKIT is not set)
#  2. the 17 images in build/modules match config/server17.py (check_modules.py)
#  3. build/gen, build/gen.new, build/obj and bin/crysis-server removed; full translation (translate.sh, about
#     8 to 10 minutes and 8.1 GB); full compile and link (build.py)
#  4. the toolkit self-test (selftest.sh), log in logs/selftest-rebuild.log
# KEEP_GEN=1 keeps the last translation (build/gen.new) and only compiles from scratch: enough when no
# translator file changed since that translation (runtime-only changes).
set -u -o pipefail
. "$(dirname "$0")/common.sh"
cd "$S"
echo "== $(date +%T) verify"
if [ -n "${TOOLKIT:-}" ]; then
  bash scripts/verify_toolkit.sh "$TOOLKIT" | tail -1 | grep -q IDENTICAL || { echo "toolkit/ differs from pristine + series"; exit 1; }
  echo "toolkit: IDENTICAL"
else
  echo "TOOLKIT not set: toolkit/ not compared with pristine + series"
fi
python3 -I scripts/check_modules.py "$CFG" build/modules | tail -1 || exit 1
echo "== $(date +%T) clean"
if [ "${KEEP_GEN:-0}" = 1 ]; then
  rm -rf build/obj bin/crysis-server
  echo "translation kept (KEEP_GEN=1): build/gen.new from the last translate.sh"
else
  rm -rf build/gen build/gen.new build/obj bin/crysis-server
  echo "== $(date +%T) translate"
  bash scripts/translate.sh || exit 1
fi
echo "== $(date +%T) build"
python3 scripts/build.py | tail -3 || exit 1
sha256sum bin/crysis-server
echo "== $(date +%T) self-test"
bash scripts/selftest.sh > logs/selftest-rebuild.log 2>&1; tail -2 logs/selftest-rebuild.log
echo "== $(date +%T) done"
