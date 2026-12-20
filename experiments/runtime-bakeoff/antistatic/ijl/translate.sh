#!/usr/bin/env bash
# translate.sh: runs AntiStatic's translator on game/ (driver.exe + ijl15.dll, both put there by build.sh)
# into gen/. Run through the sandbox: bash "$CRYSIS_BAKE/sbx.sh" -- bash translate.sh
# Needs: ANTISTATIC (the toolkit checkout).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
AS=${ANTISTATIC:?set ANTISTATIC to the AntiStatic-Recomp-Toolkit checkout (inside CRYSIS_WORK)}
mkdir -p "$D/gen" "$D/logs"
python3 "$AS/translator/recomp.py" "$D/game" "$D/src/ijl_build.py" "$D/gen" > "$D/logs/translate.log" 2>&1
tail -40 "$D/logs/translate.log"
