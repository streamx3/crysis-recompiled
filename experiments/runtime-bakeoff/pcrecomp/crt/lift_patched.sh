#!/usr/bin/env bash
# lift_patched.sh - re-run only the lift step (drive32) with the patched lifter copies in src/lift/patched
# (made by apply_patches.sh from patches/*.diff: fisttp, movddup), reusing lift/functions.json. Output: lift_p/gen.
# Needs: src/lift/lift_driver.py (copied from scripts/lift/pcrecomp32/ by ../../stage.sh), src/lift/patched/.
# Run via: bash "$CRYSIS_BAKE/sbx.sh" -- bash lift_patched.sh
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
CRYSIS_WORK=${CRYSIS_WORK:-$(cd "$HERE/../../.." && pwd)}
export PCRECOMP=${PCRECOMP:-$CRYSIS_WORK/tools/pcrecomp}
export PYTHONDONTWRITEBYTECODE=1
export LIFT_OVERRIDE=$HERE/src/lift/patched
T=${DLL:-${WINE_MSVCR80:-${CRYSIS_BAKE:-$CRYSIS_WORK/bakeoff}/crt-wine/msvcr80.dll}}
O=$HERE/lift_p; mkdir -p "$O/logs"
/usr/bin/time -v -o $O/logs/07_lift.time python3 $HERE/src/lift/lift_driver.py $T $HERE/lift/functions.json $O/gen $HERE/lift/seeds.json --stats $O/lift_stats.json > $O/logs/07_lift.txt 2>&1; echo "lift rc=$?"
: > $O/logs/12_syntax.txt
for c in $O/gen/recomp_0*.c $O/gen/recomp_dispatch.c; do
  r=$(gcc -m64 -O0 -fsyntax-only -w -fwrapv -DRECOMP_MEM_BASE=0x100000000000ull -I$PCRECOMP/runtime/recomp32 -I$O/gen $c 2>&1); rc=$?
  echo "== $(basename $c) rc=$rc" >> $O/logs/12_syntax.txt
  [ $rc -ne 0 ] && echo "$r" | head -5 >> $O/logs/12_syntax.txt
done
grep -c 'rc=0' $O/logs/12_syntax.txt
