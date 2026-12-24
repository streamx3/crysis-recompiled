#!/usr/bin/env bash
# prepare_modules.sh [BIN32] [CRT_DIR] [REDIST]: fill build/modules with the 27 images the client is translated from
# and loads at run time, then check all 27 against the sha256 values in src/client27.py.
#   - 25 written by launcher/apply_patches_client.py: the game modules of the DX9 load list from BIN32 (default
#     $GAME/Bin32), CryGame, CryAction, CryNetwork, CrySystem and CryRenderD3D9 with the 31 launcher rows a DX9 start
#     without -splash gets (the tool also writes CryRenderD3D10 with its 3 rows; the client does not load it, so it
#     is left out here), the relocation entries inside changed bytes neutralised; Wine's msvcr80.dll and msvcp80.dll
#     from CRT_DIR (default $CRYSIS_CRT), which you supply. The tool refuses a module whose patch sites do not hold
#     the expected bytes (checked by SHA-256).
#   - CryRenderNULL.dll copied unchanged from BIN32 (the launcher patches none of it in a client start).
#   - Microsoft's d3dx9_34.dll (x86, June 2007), taken out of Microsoft's DirectX End-User Runtimes (June 2010)
#     package REDIST (default $CRYSIS_DXREDIST), directx_Jun2010_redist.exe, which you download from Microsoft;
#     needs cabextract. Or set D3DX_DLL to a d3dx9_34.dll you already took out of that package.
#     cabextract prints "possible 5960 extra bytes at end of file" for that package: expected, not an error.
# Run inside the sandbox (BIN32, CRT_DIR and REDIST must lie inside $CRYSIS_WORK to be seen there):
#   bash sbx.sh --rw "$PWD" -- env CRYSIS_WORK="$CRYSIS_WORK" bash scripts/prepare_modules.sh \
#        "$CRYSIS_WORK/game/Bin32" "$CRYSIS_CRT" "$CRYSIS_DXREDIST"
set -eu
. "$(dirname "$0")/common.sh"
BIN32=${1:-$GAME/Bin32}
CRT=${2:-${CRYSIS_CRT:-}}
REDIST=${3:-${CRYSIS_DXREDIST:-}}
[ -n "$CRT" ] || { echo "give the folder with Wine's msvcr80.dll and msvcp80.dll as second argument, or set CRYSIS_CRT" >&2; exit 2; }
M=$S/build/modules
rm -rf "$M.tmp"; mkdir -p "$M.tmp/launcher"
python3 -I "$S/launcher/apply_patches_client.py" "$BIN32" "$M.tmp/launcher" --crt-dir "$CRT" > "$S/logs/apply_patches_client.out" \
  || { tail -20 "$S/logs/apply_patches_client.out"; echo "apply_patches_client.py failed"; exit 1; }
grep -c ' applied$' "$S/logs/apply_patches_client.out" | sed 's/^/patch rows applied (CryRenderD3D10 included): /'
for f in "$M.tmp/launcher"/*.dll "$M.tmp/launcher"/*.exe; do
  [ "$(basename "$f")" = CryRenderD3D10.dll ] || mv "$f" "$M.tmp/"
done
cp "$M.tmp/launcher/PATCHLOG.txt" "$S/logs/launcher-PATCHLOG.txt"; rm -rf "$M.tmp/launcher"
cp "$BIN32/CryRenderNULL.dll" "$M.tmp/"
if [ -n "${D3DX_DLL:-}" ]; then
  cp "$D3DX_DLL" "$M.tmp/d3dx9_34.dll"
else
  [ -n "$REDIST" ] || { echo "give directx_Jun2010_redist.exe as third argument (or set CRYSIS_DXREDIST or D3DX_DLL)" >&2; exit 2; }
  command -v cabextract > /dev/null || { echo "cabextract is not installed" >&2; exit 2; }
  X=$M.tmp/redist; mkdir -p "$X"
  cabextract -q -d "$X" -F JUN2007_d3dx9_34_x86.cab "$REDIST"
  cabextract -q -d "$X" -F d3dx9_34.dll "$X/JUN2007_d3dx9_34_x86.cab"
  mv "$X/d3dx9_34.dll" "$M.tmp/"; rm -rf "$X"
fi
python3 -I "$S/scripts/check_modules.py" "$CFG" "$M.tmp" || { echo "module check failed: build/modules not changed"; exit 1; }
n=$(ls "$M.tmp" | wc -l); [ "$n" = 27 ] || { echo "build/modules.tmp holds $n files, not 27"; exit 1; }
rm -rf "$M"; mv "$M.tmp" "$M"
echo "build/modules ready (27 modules)"
