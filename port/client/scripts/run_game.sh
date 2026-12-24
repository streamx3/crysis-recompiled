#!/usr/bin/env bash
# run_game.sh TAG SECS [program args...]: one headless test run of bin/crysis-client inside the sandbox WITH --gpu, on a
# headless weston started inside the sandbox (private XDG_RUNTIME_DIR, SDL_VIDEODRIVER=wayland; ROUTE=offscreen: SDL's
# offscreen driver), a fresh private user folder, the game folder read-only (the runner refuses a writable one), a time
# limit (SIGINT at SECS, SIGKILL 20 s later). Nothing is shown on your desktop and no sound is played: sound goes only
# to SDL's dummy or disk driver. Run from the host (it starts the sandbox itself), in the staged client folder.
# Evidence in evidence/<stamp>-TAG/: cmd.txt, runtime.log, console.log, weston.log, Game.log, game.cfg, user/, shots/
# (weston pictures every SHOT_EVERY s, and the back-buffer pictures a scripted input asks for), proc.txt (memory,
# threads), tasks.txt, sizes.txt, dxvk30.txt, exit.txt, sdl-disk.raw (AUDIO=disk).
# Env: AUDIO     dummy (default) | disk: SDL's dummy or disk audio driver ONLY (never a real device; inner refuses others);
#                disk writes what SDL would play to evidence/.../sdl-disk.raw (raw samples in the format the runtime
#                opened the device with; see runtime.log)
#      SEED      a folder copied into the fresh user folder first (for example a folder holding the game's own
#                game.cfg or save games under drive_c/Documents and Settings/Player/My Documents/My Games/Crysis)
#      GAMECFG   lines appended to the user folder's game.cfg (created if no SEED made one) before the start
#      USERDIR   an existing user folder to use instead of a fresh one
#      RTOPTS    runtime options (default "--window" on weston, "--hidden" offscreen), ROUTE (weston | offscreen),
#      SHOT_EVERY (10 s), SHOT_MS (1: picture names carry times in ms), WSIZE (1280x800), WSCALE (output scale, 1),
#      MODULES (build/modules), BIN (bin/crysis-client), STARVE_AT (s: a CPU-starvation test of FMOD's mixer thread);
#      CRYCLI_* and DXVK_HUD are passed through (CRYCLI_INPUT: a scripted-input file, see inputs/; CRYCLI_SHOT: frames
#      to picture; CRYCLI_CALLCOUNT=1: count the program's Windows calls, with RTOPTS="--window --trace-calls /dev/null")
# Example (the game's main menu, 60 s, no sound):
#   bash scripts/run_game.sh menu 60 +s_SoundEnable 0 +r_Fullscreen 0 +r_Width 1280 +r_Height 800
. "$(dirname "$0")/common.sh"
G=$S
TAG=$1; SECS=${2:-60}; shift 2
E=$G/evidence/$(date +%Y%m%d-%H%M%S)-$TAG; mkdir -p $E/user $E/shots; echo "$E"
PASS=()
for v in $(env | grep -E '^(CRYCLI_|DXVK_HUD)' | cut -d= -f1); do PASS+=("$v=${!v}"); done
exec bash "$G/sbx.sh" --rw "$G" --gpu -- env BIN=${BIN:-$G/bin/crysis-client} GAME="$GAME" \
  ROUTE=${ROUTE:-weston} SEED="${SEED:-}" GAMECFG="${GAMECFG:-}" USERDIR="${USERDIR:-}" MODULES="${MODULES:-$G/build/modules}" AUDIO=${AUDIO:-dummy} \
  STARVE_AT=${STARVE_AT:-} RTOPTS="${RTOPTS:-}" SHOT_EVERY=${SHOT_EVERY:-10} WSIZE=${WSIZE:-1280x800} WSCALE=${WSCALE:-1} SHOT_MS=${SHOT_MS:-} "${PASS[@]}" \
  bash "$G/scripts/inner_game.sh" "$E" "$SECS" "$@"
