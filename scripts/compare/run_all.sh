#!/bin/bash
# usage: run_all.sh <work dir> <out dir>; runs compare.py per module, 6 at a time.
# Compares function discovery of pcrecomp (A) and AntiStatic (B) on the 15 headless-server modules and
# CryInput.dll (docs/experiments/2026-12-runtime-bakeoff.md, section 7). Reads only; writes <out dir>/<Module>.json
# and .log. The JSON files hold short disassembly of the game modules: keep them in your work folder.
# Inputs (defaults follow the bake-off layout under <work dir>):
#   <work dir>/game/Bin32/<module>                      the game copy
#   A_ROOT=<work dir>/lift/headless32-pcrecomp          pcrecomp lifts, one folder per module (functions.json, gen/)
#   A_CRYINPUT=<work dir>/lift/CryInput-32              the earlier CryInput lift (analysis/functions.json, gen/)
#   B_BULK=<work dir>/bakeoff/antistatic/bulk           AntiStatic bulk translation (functions/<Module>.txt, gen/insns.txt)
# Needs: python3 with pefile and capstone.
W=${1:?usage: run_all.sh <work dir> <out dir>}; O=${2:?usage: run_all.sh <work dir> <out dir>}; S=$(cd "$(dirname "$0")" && pwd)
A_ROOT=${A_ROOT:-$W/lift/headless32-pcrecomp}
A_CRYINPUT=${A_CRYINPUT:-$W/lift/CryInput-32}
B_BULK=${B_BULK:-$W/bakeoff/antistatic/bulk}
mkdir -p "$O"
export W O S B_BULK
mods="CrysisHeadlessServer.exe CrySystem.dll CryGame.dll CryAction.dll CryNetwork.dll CryRenderNULL.dll CryPhysics.dll CryFont.dll CryAISystem.dll CryAnimation.dll Cry3DEngine.dll CryScriptSystem.dll CryEntitySystem.dll IntelLaptopGaming.dll ijl15.dll CryInput.dll"
for m in $mods; do
  n=${m%.*}
  if [ "$n" = CryInput ]; then AD=$A_CRYINPUT; AF=$AD/analysis/functions.json
  else AD=$A_ROOT/$n; AF=$AD/functions.json; fi
  echo "$m $AD $AF $n"
done | xargs -P 6 -L 1 bash -c 'python3 "$S/compare.py" "$0" "$W/game/Bin32/$0" "$1" "$2" "$B_BULK/functions/$3.txt" "$B_BULK/gen/insns.txt" "$O/$3.json" > "$O/$3.log" 2>&1; echo "$0 rc=$?"'
