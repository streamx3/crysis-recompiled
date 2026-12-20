#!/usr/bin/env bash
# translate.sh [OUTDIR] [CONFIG]: runs AntiStatic's translator, as shipped, on game/ (driver.exe + msvcr80.dll,
# put there by build.sh), with time/memory. Run through the sandbox: bash "$CRYSIS_BAKE/sbx.sh" -- bash translate.sh
# Needs: ANTISTATIC (the toolkit checkout); src/crt_build.py (written by build.sh via src/gen_config.py).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
AS=${ANTISTATIC:?set ANTISTATIC to the AntiStatic-Recomp-Toolkit checkout (inside CRYSIS_WORK)}
OUT=${1:-$D/gen}; CFG=${2:-$D/src/crt_build.py}
mkdir -p "$OUT" "$D/logs"
python3 "$D/src/mkexe.py" "$D/game/driver.exe"
/usr/bin/time -v python3 "$AS/translator/recomp.py" "$D/game" "$CFG" "$OUT" > "$D/logs/translate.log" 2> "$D/logs/translate.time"
tail -30 "$D/logs/translate.log"; grep -E 'Elapsed|Maximum resident|Exit status' "$D/logs/translate.time"
