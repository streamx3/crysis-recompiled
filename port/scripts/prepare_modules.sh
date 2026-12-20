#!/usr/bin/env bash
# prepare_modules.sh [BIN32] [CRT_DIR]: fill build/modules with the 17 images the server is translated from and
# loads at run time, then check all 17 against the sha256 values in config/server17.py.
#   - 10 modules copied unchanged from BIN32 (default $GAME/Bin32, the game copy; see common.sh)
#   - 5 DLLs written by launcher/apply_patches.py --neutralize-relocs (27 launcher patches, 26 neutralised
#     relocation entries); it refuses unless every patch site holds the expected bytes
#   - Wine's msvcr80.dll and msvcp80.dll from CRT_DIR (default $CRYSIS_CRT), which you supply
# Run inside the sandbox when BIN32 and CRT_DIR lie inside $CRYSIS_WORK:
#   bash sbx.sh --rw "$PWD" -- bash scripts/prepare_modules.sh "$CRYSIS_WORK/game/Bin32" "$CRYSIS_WORK/crt-wine"
set -eu
. "$(dirname "$0")/common.sh"
BIN32=${1:-$GAME/Bin32}
CRT=${2:-${CRYSIS_CRT:-}}
[ -n "$CRT" ] || { echo "give the folder with Wine's msvcr80.dll and msvcp80.dll as second argument, or set CRYSIS_CRT" >&2; exit 2; }
M=$S/build/modules
rm -rf "$M.tmp"; mkdir -p "$M.tmp"
python3 -I "$S/launcher/apply_patches.py" "$BIN32" "$M.tmp" --neutralize-relocs > "$S/logs/apply_patches.out" \
  || { cat "$S/logs/apply_patches.out"; echo "apply_patches.py failed"; exit 1; }
tail -1 "$S/logs/apply_patches.out"
for f in CrysisHeadlessServer.exe CryPhysics.dll CryFont.dll CryAISystem.dll CryAnimation.dll Cry3DEngine.dll \
         CryScriptSystem.dll CryEntitySystem.dll IntelLaptopGaming.dll ijl15.dll; do
  cp "$BIN32/$f" "$M.tmp/$f"
done
cp "$CRT/msvcr80.dll" "$CRT/msvcp80.dll" "$M.tmp/"
python3 -I "$S/scripts/check_modules.py" "$CFG" "$M.tmp" || { echo "module check failed: build/modules not changed"; exit 1; }
rm -rf "$M"; mv "$M.tmp" "$M"
echo "build/modules ready"
