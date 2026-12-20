#!/usr/bin/env bash
# install-ms-d3dx.sh - put Microsoft's D3DX (June 2007) DLLs into the Proton prefix used by
# run-crysis-proton.sh, or put Wine's versions back.
#
# Why: Crysis compiles some of its shaders at run time (D3DXCompileShader in d3dx9_34.dll for
# DirectX 9; d3dx10_34.dll + d3dcompiler_34.dll for DirectX 10). Proton ships Wine's own
# versions of these DLLs, which compile with Wine's HLSL compiler instead of Microsoft's.
# On the test machine the game compiled several water shaders that way, DXVK rejected one pixel
# shader ("Invalid PS float constant index 49"), and water and fog rendered wrong.
# See docs/experiments/ for what was measured.
#
# The DLLs come from Microsoft's "DirectX End-User Runtimes (June 2010)" package,
# directx_Jun2010_redist.exe (about 96 MB). It is Microsoft's file: this repository does not
# contain it. Download it yourself from Microsoft, or let this script fetch it with --download.
#
# Usage:
#   bash install-ms-d3dx.sh <path to directx_Jun2010_redist.exe>
#   bash install-ms-d3dx.sh --download      # fetch from download.microsoft.com first
#   bash install-ms-d3dx.sh --restore       # put Wine's own DLLs back
# Needs: cabextract (and curl for --download). Close the game first.
#
# What it changes:
#   - <prefix>/pfx/drive_c/windows/system32 (64-bit) and syswow64 (32-bit):
#     d3dx9_34.dll, d3dx10_34.dll, d3dcompiler_34.dll are replaced (the replaced files are kept
#     under $CR_BASE/backup/).
#   - the game's per-user shader cache (shaders compiled at run time by the previous compiler)
#     is moved to $CR_BASE/backup/ so the game compiles them again.
set -euo pipefail

CR_BASE="${CRYSIS_PROTON_BASE:-${CR_BASE:-$HOME/.local/share/crysis-recompiled}}"
PROTON_DIR="${PROTON_DIR:-$CR_BASE/proton/ProtonExperimental}"
PREFIX_DIR="${PREFIX_DIR:-$CR_BASE/prefix}"
REDIST_URL='https://download.microsoft.com/download/8/4/A/84A35BF1-DAFE-4AE8-82AF-AD2AE20B6B14/directx_Jun2010_redist.exe'
DLLS="d3dx9_34.dll d3dx10_34.dll d3dcompiler_34.dll"

WIN="$PREFIX_DIR/pfx/drive_c/windows"
USER_SHADERS="$PREFIX_DIR/pfx/drive_c/users/steamuser/Documents/My Games/Crysis/Shaders"
STAMP=$(date +%Y%m%d-%H%M%S)
BACKUP="$CR_BASE/backup/$STAMP"

[ $# -eq 1 ] || { sed -n '2,29p' "$0"; exit 2; }
[ -d "$WIN/system32" ] || { echo "no prefix at $PREFIX_DIR (run the game once first)" >&2; exit 1; }
if pgrep -f 'Bin(32|64)/Crysis\.exe' >/dev/null; then
  echo "the game is running: close it first" >&2; exit 1
fi

set_aside_shader_cache() {
  if [ -d "$USER_SHADERS/Cache" ]; then
    mkdir -p "$BACKUP"
    mv "$USER_SHADERS/Cache" "$BACKUP/user-shader-cache"
    echo "moved the per-user shader cache to $BACKUP/user-shader-cache"
  fi
}

if [ "$1" = "--restore" ]; then
  for pair in "system32:x86_64-windows" "syswow64:i386-windows"; do
    dir=${pair%%:*}; lib=${pair##*:}
    for f in $DLLS; do
      src="$PROTON_DIR/files/lib/wine/$lib/$f"
      [ -f "$src" ] || { echo "missing in Proton: $src" >&2; exit 1; }
      mkdir -p "$BACKUP/$dir"
      [ -e "$WIN/$dir/$f" ] && mv "$WIN/$dir/$f" "$BACKUP/$dir/$f"
      install -m 644 "$src" "$WIN/$dir/$f"
    done
  done
  set_aside_shader_cache
  echo "Wine's own D3DX DLLs are back in $WIN (previous files: $BACKUP)"
  exit 0
fi

command -v cabextract >/dev/null || { echo "cabextract is not installed" >&2; exit 1; }
if [ "$1" = "--download" ]; then
  mkdir -p "$CR_BASE/redist"
  REDIST="$CR_BASE/redist/directx_Jun2010_redist.exe"
  if [ ! -s "$REDIST" ]; then
    echo "downloading $REDIST_URL"
    curl -fL --proto '=https' -o "$REDIST" "$REDIST_URL"
  fi
else
  REDIST=$1
fi
[ -s "$REDIST" ] || { echo "not found: $REDIST" >&2; exit 1; }

X="$CR_BASE/redist/d3dx-jun2007-$STAMP"
mkdir -p "$X/cabs" "$X/x86" "$X/x64"
cabextract -q -d "$X/cabs" -F 'JUN2007_d3dx9_34_x86.cab' -F 'JUN2007_d3dx9_34_x64.cab' \
           -F 'JUN2007_d3dx10_34_x86.cab' -F 'JUN2007_d3dx10_34_x64.cab' "$REDIST"
for arch in x86 x64; do
  for c in d3dx9_34 d3dx10_34; do
    cabextract -q -d "$X/$arch" -F '*.dll' "$X/cabs/JUN2007_${c}_$arch.cab"
  done
  for f in $DLLS; do
    [ -s "$X/$arch/$f" ] || { echo "extraction failed: $arch/$f" >&2; exit 1; }
  done
done

for pair in "system32:x64" "syswow64:x86"; do
  dir=${pair%%:*}; arch=${pair##*:}
  for f in $DLLS; do
    mkdir -p "$BACKUP/$dir"
    [ -e "$WIN/$dir/$f" ] && mv "$WIN/$dir/$f" "$BACKUP/$dir/$f"
    install -m 644 "$X/$arch/$f" "$WIN/$dir/$f"
  done
done
set_aside_shader_cache
echo "Microsoft's D3DX DLLs are in $WIN (replaced files: $BACKUP)"
echo "run-crysis-proton.sh prefers them by default; pass --wine-d3dx to it to compare with Wine's versions."
