#!/usr/bin/env bash
# run-crysis-proton.sh - play the original Crysis (GOG build 6156) on Linux through
# Valve Proton (DXVK) running inside the Steam Linux Runtime 4.0 container.
#
# Usage:
#   bash run-crysis-proton.sh [64|32] [dx9|dx10] [--windowed] [--size WxH] [--vram MB] [--fps] [--wine-d3dx] [-- extra game args]
# Examples:
#   bash run-crysis-proton.sh                 # 64-bit, DX9, fullscreen at native resolution
#   bash run-crysis-proton.sh 32 dx9 --windowed --size 1280x800
#   bash run-crysis-proton.sh 64 dx10 -- -DEVMODE +map island +exec benchmark_gpu   # GPU benchmark
#
# Known issues (see baseline report):
#   * Start it from an UNLOCKED, active desktop session. If the game window does not get
#     keyboard focus during start-up, CryInput's DirectInput Acquire deadlocks under Wine
#     and Game.log stops at "Input initialization" with a black window. Clicking the window
#     may or may not release it; otherwise quit and start again.
#   * After a timedemo finishes (demo_quit=1) the engine may hang on exit; close it with
#     this script's process group (Ctrl+C in the terminal) or `wineserver -k` for the prefix.
#   * DX10 was not verified to render on this machine (every DX10 attempt happened while the
#     screen was locked, see above).
#
# Environment (see scripts/env.example.sh):
#   CRYSIS_PROTON_BASE  required unless PROTON_DIR, RUNTIME_DIR, PREFIX_DIR and LOG_DIR are all set
#   CRYSIS_WORK         required unless GAME_DIR is set (the game copy is $CRYSIS_WORK/game)
#
# Installation layout (what the baseline used; adjust the variables below):
#   Proton  : Proton Experimental (Steam app 1493710, fetched anonymously with Valve's steamcmd:
#             steamcmd +login anonymous +app_update 1493710), "experimental-11.0-20261209"
#   Runtime : SteamLinuxRuntime_4.tar.xz from repo.steampowered.com/steamrt4/images/latest-public-stable/
#   Prefix  : any ext4 directory (Wine prefixes cannot live on exFAT)
#   Game    : a copy of the GOG install (the engine writes Game.log into the game root)
set -euo pipefail

# ---------------------------------------------------------------- configuration
for a in "$@"; do case "$a" in -h|--help) sed -n '2,31p' "$0"; exit 0 ;; --) break ;; esac; done
need() { echo "error: $1 is not set (see scripts/env.example.sh)" >&2; exit 1; }
CR_BASE="${CRYSIS_PROTON_BASE:-}"
if [ -z "$CR_BASE" ]; then
  for v in PROTON_DIR RUNTIME_DIR PREFIX_DIR LOG_DIR; do [ -n "${!v:-}" ] || need "CRYSIS_PROTON_BASE (or $v)"; done
fi
[ -n "${GAME_DIR:-}" ] || [ -n "${CRYSIS_WORK:-}" ] || need "CRYSIS_WORK (or GAME_DIR)"
PROTON_DIR="${PROTON_DIR:-$CR_BASE/proton/ProtonExperimental}"
RUNTIME_DIR="${RUNTIME_DIR:-$CR_BASE/runtime/SteamLinuxRuntime_4}"
PREFIX_DIR="${PREFIX_DIR:-$CR_BASE/prefix}"                     # STEAM_COMPAT_DATA_PATH
GAME_DIR="${GAME_DIR:-$CRYSIS_WORK/game}"
STEAM_CLIENT_DIR="${STEAM_CLIENT_DIR:-$HOME/.steam/root}"      # only read by Proton
LOG_DIR="${LOG_DIR:-$CR_BASE/logs}"                             # Proton log (PROTON_LOG=1)
# -----------------------------------------------------------------------------

BITS=64; DX=dx9; FULLSCREEN=1; SIZE=""; VRAM_MB=4096; WINE_D3DX=0; SHOW_FPS=0; EXTRA=()
while [ $# -gt 0 ]; do
  case "$1" in
    32|64) BITS=$1 ;;
    dx9|dx10) DX=$1 ;;
    --windowed) FULLSCREEN=0 ;;
    --fullscreen) FULLSCREEN=1 ;;
    --size) SIZE=$2; shift ;;
    --vram) VRAM_MB=$2; shift ;;
    --wine-d3dx) WINE_D3DX=1 ;;
    --fps) SHOW_FPS=1 ;;
    --) shift; EXTRA=("$@"); break ;;
    -h|--help) sed -n '2,31p' "$0"; exit 0 ;;
    *) echo "unknown argument: $1" >&2; exit 2 ;;
  esac
  shift
done

# Default size: the native (preferred) mode of the primary output, from xrandr.
if [ -z "$SIZE" ]; then
  SIZE=$(xrandr --query 2>/dev/null | awk '/ connected primary/{p=1;next} p&&/^ /{print $1; exit}')
  [ -z "$SIZE" ] && SIZE=$(xrandr --query | awk '/ connected/{c=1;next} c&&/^ /{print $1; exit}')
fi
W=${SIZE%x*}; H=${SIZE#*x}

for d in "$PROTON_DIR" "$RUNTIME_DIR" "$GAME_DIR"; do
  [ -e "$d" ] || { echo "missing: $d (edit the variables at the top)" >&2; exit 1; }
done
mkdir -p "$PREFIX_DIR" "$LOG_DIR"

if [ "$BITS" = 32 ]; then BIN=Bin32; else BIN=Bin64; fi
EXE="$GAME_DIR/$BIN/Crysis.exe"

# The DX10 renderer initialises from the user's game.cfg (inside the prefix) before
# command-line cvars are applied, so keep the window mode and size in sync there too.
CFG="$PREFIX_DIR/pfx/drive_c/users/steamuser/Documents/My Games/Crysis/game.cfg"
if [ -f "$CFG" ]; then
  sed -i -e "s/^r_Fullscreen = .*/r_Fullscreen = $FULLSCREEN/" \
         -e "s/^r_Width = .*/r_Width = $W/" -e "s/^r_Height = .*/r_Height = $H/" "$CFG"
fi

export STEAM_COMPAT_DATA_PATH="$PREFIX_DIR"
export STEAM_COMPAT_CLIENT_INSTALL_PATH="$STEAM_CLIENT_DIR"
export STEAM_COMPAT_MOUNTS="$GAME_DIR${STEAM_COMPAT_MOUNTS:+:$STEAM_COMPAT_MOUNTS}"  # expose the game into the container
export SteamAppId="${SteamAppId:-0}" SteamGameId="${SteamGameId:-0}"
export PROTON_LOG="${PROTON_LOG:-1}" PROTON_LOG_DIR="$LOG_DIR"
# DXVK reports all shared system memory (tens of GB) as video memory to the 2008 engine;
# cap it at a value the engine was designed for (precaution; DX9 already reports ~4 GB).
export DXVK_CONFIG="${DXVK_CONFIG:-dxgi.maxDeviceMemory = $VRAM_MB; dxgi.maxSharedMemory = $VRAM_MB}"
# --fps: DXVK draws a frames-per-second counter in the top-left corner (DirectX 9 and 10).
[ "$SHOW_FPS" = 1 ] && export DXVK_HUD="${DXVK_HUD:-fps}"
# The game compiles some shaders at run time through d3dx9_34 / d3dx10_34 / d3dcompiler_34.
# Prefer Microsoft's DLLs when install-ms-d3dx.sh has put them into the prefix ("n,b" falls back
# to Wine's own versions when they are absent); --wine-d3dx forces Wine's versions for comparison.
if [ "$WINE_D3DX" = 1 ]; then D3DX_ORDER=b; else D3DX_ORDER=n,b; fi
export WINEDLLOVERRIDES="d3dx9_34,d3dx10_34,d3dcompiler_34=$D3DX_ORDER${WINEDLLOVERRIDES:+;$WINEDLLOVERRIDES}"

ARGS=(-"$DX" +r_fullscreen "$FULLSCREEN" +r_width "$W" +r_height "$H" "${EXTRA[@]}")
echo "Crysis $BIN $DX ${W}x${H} fullscreen=$FULLSCREEN  (Proton log: $LOG_DIR, Game.log: $GAME_DIR/Game.log)"

cd "$GAME_DIR/$BIN"
exec "$RUNTIME_DIR/_v2-entry-point" --verb=waitforexitandrun -- \
     "$PROTON_DIR/proton" waitforexitandrun "$EXE" "${ARGS[@]}"
