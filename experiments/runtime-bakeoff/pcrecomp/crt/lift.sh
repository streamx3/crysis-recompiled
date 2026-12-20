#!/usr/bin/env bash
# lift.sh - lift msvcr80.dll (Wine build; or any 32-bit DLL given as DLL=..., with OUT=...) with pcrecomp's
# 32-bit lifter, same pipeline as
# the headless-server lift (scripts/lift/pcrecomp32/). Run via: bash "$CRYSIS_BAKE/sbx.sh" -- bash lift.sh
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
CRYSIS_WORK=${CRYSIS_WORK:-$(cd "$HERE/../../.." && pwd)}
export PCRECOMP=${PCRECOMP:-$CRYSIS_WORK/tools/pcrecomp}
export PYTHONDONTWRITEBYTECODE=1
T=${DLL:-${WINE_MSVCR80:-${CRYSIS_BAKE:-$CRYSIS_WORK/bakeoff}/crt-wine/msvcr80.dll}}
O=${OUT:-$HERE/lift}
P=$PCRECOMP/tools; S=$HERE/src/lift
[ -f "$S/lift_driver.py" ] || { echo "no $S/lift_driver.py: stage this folder with ../../stage.sh" >&2; exit 1; }
[ -f "$T" ] || { echo "no input DLL at $T (set DLL or WINE_MSVCR80)" >&2; exit 1; }
mkdir -p "$O/logs" "$O/tmp"; cd "$O"; export TMPDIR=$O/tmp; L=$O/logs
python3 $P/pe/pe_analyze.py $T --json $O/pe_analysis.json > $L/01_pe_analyze.txt 2>&1; echo "01 rc=$?"
python3 $P/pe/analyze_sections.py $T > $L/02_analyze_sections.txt 2>&1; echo "02 rc=$?"
python3 $P/cpp/rtti.py $T -o $O/rtti.json --seeds $O/rtti_seeds.json > $L/04_rtti.txt 2>&1; echo "04 rc=$?"
python3 $P/cpp/vtable_scan.py $T -o $O/vtables.json --seeds $O/vtable_seeds.json > $L/05_vtable_scan.txt 2>&1; echo "05 rc=$?"
python3 - "$O" <<'PY' > $L/05b_merge_seeds.txt 2>&1
import json,os,sys
O=sys.argv[1]; s=set()
for f in (O+'/rtti_seeds.json',O+'/vtable_seeds.json'):
    if os.path.exists(f):
        for e in json.load(open(f)): s.add(e['address'] if isinstance(e,dict) else int(e,0))
json.dump([{'address':a,'address_hex':'0x%08X'%a} for a in sorted(s)],open(O+'/seeds.json','w'),indent=1)
print('merged seeds',len(s))
PY
/usr/bin/time -v -o $L/06_disasm32.time python3 $P/disasm/disasm32.py $T --seed-functions $O/seeds.json -o $O/functions.json > $L/06_disasm32.txt 2>&1; echo "06 rc=$?"
/usr/bin/time -v -o $L/07_lift.time python3 $S/lift_driver.py $T $O/functions.json $O/gen $O/seeds.json --stats $O/lift_stats.json > $L/07_lift.txt 2>&1; echo "07 rc=$?"
python3 $S/census.py $O/gen $O/census.json --addrs-out $O/lifted_addrs.json > $L/08_census.txt 2>&1; echo "08 rc=$?"
: > $L/12_syntax.txt
for c in $O/gen/*.c; do
  r=$(gcc -m64 -O0 -fsyntax-only -w -fwrapv -DRECOMP_MEM_BASE=0x100000000000ull -I$PCRECOMP/runtime/recomp32 -I$O/gen $c 2>&1); rc=$?
  echo "== $(basename $c) rc=$rc" >> $L/12_syntax.txt
  [ $rc -ne 0 ] && echo "$r" | head -5 >> $L/12_syntax.txt
done
echo done > $O/DONE
