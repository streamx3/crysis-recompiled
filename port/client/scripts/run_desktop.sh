#!/usr/bin/env bash
# run_desktop.sh [options] [-- game arguments...]: play: start bin/crysis-client in a window on your own desktop,
# with sound through SDL's normal choice of device. It does NOT use the sandbox (it needs your desktop session and
# your sound server). Run it from the staged client folder after the build (scripts/build.py, scripts/stage_libs.sh).
# Options:
#   --size WxH      window size and game resolution (default 1280x800): the game gets +r_Fullscreen 0 +r_Width W
#                   +r_Height H
#   --fullscreen    full screen: the runtime starts full screen (--fullscreen) and the game gets +r_Fullscreen 1;
#                   the bridge shows a full-screen device as a borderless window at the desktop's size (no mode change)
#   --audio NAME    SDL's audio driver (SDL_AUDIODRIVER: pipewire, pulseaudio, alsa, ...; dummy for no sound);
#                   default: SDL's own choice
#   --user DIR      the user folder (the game's profile, game.cfg, save games, Game.log; default
#                   $CRYSIS_WORK/client-user); made when missing
#   --log FILE      the runtime's log (default <user folder>/runtime.log)
#   --dry-run       print the command and the environment, start nothing
# Anything after -- goes to the game (for example -DEVMODE, +map island). The game folder ($GAME: CLIENT_GAME, else
# $CRYSIS_WORK/game) is only read; files the game writes there go to the user folder.
set -eu
. "$(dirname "$0")/common.sh"
SIZE=1280x800; FULL=0; AUDIO=; U=${CRYSIS_WORK:-}/client-user; LOG=; DRY=0
while [ $# -gt 0 ]; do
  case "$1" in
    --size) SIZE=$2; shift 2 ;;
    --fullscreen) FULL=1; shift ;;
    --audio) AUDIO=$2; shift 2 ;;
    --user) U=$2; shift 2 ;;
    --log) LOG=$2; shift 2 ;;
    --dry-run) DRY=1; shift ;;
    --) shift; break ;;
    *) echo "unknown option $1 (see the header of this script)" >&2; exit 2 ;;
  esac
done
case "$SIZE" in [0-9]*x[0-9]*) ;; *) echo "--size takes WxH, for example 1920x1080" >&2; exit 2 ;; esac
W=${SIZE%x*}; H=${SIZE#*x}
LOG=${LOG:-$U/runtime.log}
BIN=${BIN:-$S/bin/crysis-client}
if [ "$FULL" = 1 ]; then RT=(--fullscreen); GA=(+r_Fullscreen 1); else RT=(--window); GA=(+r_Fullscreen 0 +r_Width "$W" +r_Height "$H"); fi
CMD=("$BIN" "${RT[@]}" --game "$GAME" --modules "$S/build/modules" --user "$U" --logfile "$LOG" -- "${GA[@]}" "$@")
if [ "$DRY" = 1 ]; then
  echo "SDL_AUDIODRIVER=${AUDIO:-(not set: SDL chooses)}"
  printf '%q ' "${CMD[@]}"; echo
  exit 0
fi
[ -x "$BIN" ] || { echo "no $BIN (build first: scripts/build.py, then scripts/stage_libs.sh)" >&2; exit 1; }
[ -f "$S/bin/lib/libdxvk_d3d9.so.0" ] || { echo "no bin/lib/libdxvk_d3d9.so.0 (scripts/stage_libs.sh)" >&2; exit 1; }
mkdir -p "$U"
[ -n "$AUDIO" ] && export SDL_AUDIODRIVER=$AUDIO
exec "${CMD[@]}"
