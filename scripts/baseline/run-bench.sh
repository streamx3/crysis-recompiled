#!/usr/bin/env bash
# Measurement harness: run one Crysis configuration under Proton (inside SLR 4.0),
# windowed, time-boxed; collect Game.log, Proton log, benchmark log,
# screenshots of the game window only.
# usage: bash run-bench.sh <label> <32|64> <dx9|dx10> <timeout_sec> [extra game args...]
#   e.g. bash run-bench.sh A_bin64_dx9 64 dx9 700 -DEVMODE +map island +exec benchmark_gpu
# Optional variables: RW/RH (window size, default 1280x800), MUTE=1 (mute the game in the system
# mixer for the run), VDESK=WxH (run inside a Wine
# virtual desktop), NOACTIVATE=1 (do not send window activation requests).
# Required environment (see scripts/env.example.sh):
#   CRYSIS_PROTON_BASE  proton/ProtonExperimental, runtime/SteamLinuxRuntime_4 and prefix live here
#   CRYSIS_WORK         game copy at $CRYSIS_WORK/game; results go to $CRYSIS_WORK/baseline/runs/<label>
# Needs X11 tools (xwininfo, xprop, xwd), pactl, and python-xlib for activate_window.py.
set -u
: "${CRYSIS_PROTON_BASE:?is not set (see scripts/env.example.sh)}"
: "${CRYSIS_WORK:?is not set (see scripts/env.example.sh)}"
[ $# -ge 4 ] || { echo "usage: bash run-bench.sh <label> <32|64> <dx9|dx10> <timeout_sec> [extra game args...]" >&2; exit 2; }
LABEL=$1; BITS=$2; DX=$3; TMO=$4; shift 4
EXTRA=("$@")
SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

BASE="$CRYSIS_PROTON_BASE"
PROTON="$BASE/proton/ProtonExperimental"
RT="$BASE/runtime/SteamLinuxRuntime_4"
WORK="$CRYSIS_WORK"
GAME="$WORK/game"
OUT="$WORK/baseline/runs/$LABEL"
mkdir -p "$OUT"

export STEAM_COMPAT_DATA_PATH="$BASE/prefix"
export STEAM_COMPAT_CLIENT_INSTALL_PATH="$HOME/.steam/root"
export STEAM_COMPAT_MOUNTS="$WORK"
export PROTON_LOG=1
export PROTON_LOG_DIR="$OUT"
export SteamAppId=0 SteamGameId=0
export DXVK_LOG_LEVEL=info
export DXVK_HUD=0

if [ "$BITS" = 32 ]; then BIN=Bin32; else BIN=Bin64; fi
EXE="$GAME/$BIN/Crysis.exe"

# Clear previous engine outputs in the working copy (never touches the pristine install)
rm -f "$GAME/Game.log" "$GAME/Game/Levels/island/benchmark_gpu.log"

# The DX10 renderer initialises from the persisted user game.cfg before command-line
# cvars are applied, so force windowed 1280x800 there too (file lives in our own prefix).
CFG="$STEAM_COMPAT_DATA_PATH/pfx/drive_c/users/steamuser/Documents/My Games/Crysis/game.cfg"
# Keep the user's settings file as it was: the game writes changed settings back to it on exit.
[ -f "$CFG" ] && cp -p "$CFG" "$OUT/game.cfg.before"
if [ -f "$CFG" ]; then
  sed -i -e 's/^r_Fullscreen = .*/r_Fullscreen = 0/' -e "s/^r_Width = .*/r_Width = ${RW:-1280}/" -e "s/^r_Height = .*/r_Height = ${RH:-800}/" "$CFG"
fi

# Do NOT silence the game with +s_*Volume 0: those cvars are saved to game.cfg and the next normal
# run starts silent. MUTE=1 mutes the game's stream in the system mixer instead, and undoes it at the end.
ARGS=(-"$DX" +r_fullscreen 0 +r_width ${RW:-1280} +r_height ${RH:-800} "${EXTRA[@]}")
echo "$(date -Is) start label=$LABEL exe=$EXE args=${ARGS[*]}" | tee "$OUT/harness.log"

cd "$GAME/$BIN"
setsid "$RT/_v2-entry-point" --verb=waitforexitandrun -- \
  "$PROTON/proton" waitforexitandrun ${VDESK:+explorer.exe "/desktop=crysis,$VDESK"} "$EXE" "${ARGS[@]}" > "$OUT/stdout.log" 2>&1 &
TOP=$!
echo "top pid=$TOP" >> "$OUT/harness.log"

own_pids() {  # every process that carries our prefix path in its environment
  for p in /proc/[0-9]*; do
    { tr '\0' '\n' < "$p/environ"; } 2>/dev/null | grep -qx "STEAM_COMPAT_DATA_PATH=$STEAM_COMPAT_DATA_PATH" && echo "${p#/proc/}"
  done
}

own_streams() {
  pactl list sink-inputs 2>/dev/null | awk '/^Sink Input #/{id=substr($3,2)} /application.process.binary|application.name/{print id" "$0}' \
   | grep -iE 'crysis|wine|fmod|c1-launcher' | awk '{print $1}' | sort -u
}
unmute_own_streams() {  # the mixer remembers mute per application: leave it unmuted
  own_streams | while read -r id; do
      pactl set-sink-input-mute "$id" 0 2>/dev/null && echo "$(date -Is) unmuted sink-input $id" >> "$OUT/harness.log"
  done
}
mute_own_streams() {
  pactl list sink-inputs 2>/dev/null | awk '/^Sink Input #/{id=substr($3,2)} /application.process.binary|application.name/{print id" "$0}' \
   | grep -iE 'crysis|wine|fmod' | awk '{print $1}' | sort -u | while read -r id; do
      pactl set-sink-input-mute "$id" 1 2>/dev/null && echo "$(date -Is) muted sink-input $id" >> "$OUT/harness.log"
   done
}

game_wid() {  # largest mapped window whose WM_CLASS is Proton's steam_app_* (the game)
  for w in $(xwininfo -root -tree 2>/dev/null | grep -oE '^ +0x[0-9a-f]+'); do
    xprop -id "$w" WM_CLASS 2>/dev/null | grep -q '"steam_app_' || continue
    xwininfo -id "$w" 2>/dev/null | awk '/Width:/{w=$2}/Height:/{h=$2}/Map State:/{m=$3}END{if(m=="IsViewable")print w*h}' | sed "s/\$/ $w/"
  done | sort -n | tail -1 | awk '$1>10000{print $2}'
}

shot() {  # capture only the game window, never the desktop
  local wid n=$1
  wid=$(game_wid); [ -z "$wid" ] && return 1
  { xwininfo -id "$wid"; xprop -id "$wid" WM_CLASS WM_NAME _NET_WM_STATE; } > "$OUT/window-$n.txt" 2>&1
  xwd -silent -id "$wid" -out "$OUT/shot-$n.xwd" 2>>"$OUT/harness.log" || return 1
  python3 -I "$SCRIPT_DIR/xwd2png.py" "$OUT/shot-$n.xwd" "$OUT/shot-$n.png" >> "$OUT/harness.log" 2>&1 && rm -f "$OUT/shot-$n.xwd"
  echo "$(date -Is) shot $n wid=$wid" >> "$OUT/harness.log"
}

START=$(date +%s); N=0
while kill -0 "$TOP" 2>/dev/null; do
  sleep 5
  EL=$(( $(date +%s) - START ))
  [ "${MUTE:-0}" = 1 ] && mute_own_streams
  # Workaround: if the game window is not focused, CryInput's DirectInput Acquire deadlocks
  # at "Input initialization". Ask the WM to activate OUR game window (only steam_app_* class).
  if [ -z "${NOACTIVATE:-}" ] && [ "${ACT:-0}" -lt 3 ]; then
    GW=$(game_wid)
    if [ -n "$GW" ] && ! xprop -id "$GW" _NET_WM_STATE 2>/dev/null | grep -q FOCUSED; then
      python3 -I "$SCRIPT_DIR/activate_window.py" "$GW" >> "$OUT/harness.log" 2>&1; ACT=$(( ${ACT:-0} + 1 ))
    fi
  fi
  # screenshot about every 60 s once a window exists
  if [ $((EL % 60)) -lt 5 ] && [ $EL -gt 30 ]; then N=$((N+1)); shot "$N"; fi
  # the engine hangs on quit after the timedemo: tear down 20 s after the result is written
  if grep -q "TimeDemo Play Ended" "$GAME/Game/Levels/island/benchmark_gpu.log" 2>/dev/null; then
    [ -z "${DONE_AT:-}" ] && DONE_AT=$EL && N=$((N+1)) && shot "$N-after-demo"
    if [ $((EL - DONE_AT)) -ge 20 ]; then echo "$(date -Is) benchmark finished, tearing down" >> "$OUT/harness.log"; break; fi
  fi
  if [ $EL -ge "$TMO" ]; then
    echo "$(date -Is) TIMEOUT after ${EL}s, killing own processes" >> "$OUT/harness.log"
    break
  fi
done
EL=$(( $(date +%s) - START ))
echo "$(date -Is) loop end elapsed=${EL}s" >> "$OUT/harness.log"

[ "${MUTE:-0}" = 1 ] && { unmute_own_streams; sleep 2; }
# Teardown: only our own processes (identified by our prefix in their environment)
for sig in TERM KILL; do
  P=$(own_pids); [ -z "$P" ] && break
  echo "kill -$sig $P" >> "$OUT/harness.log"; kill -"$sig" $P 2>/dev/null; sleep 4
done
kill -KILL "$TOP" 2>/dev/null
wait "$TOP" 2>/dev/null; echo "top exit=$?" >> "$OUT/harness.log"
echo "remaining own pids: $(own_pids | tr '\n' ' ')" >> "$OUT/harness.log"

cp -f "$GAME/Game.log" "$OUT/Game.log" 2>/dev/null
cp -f "$GAME/Game/Levels/island/benchmark_gpu.log" "$OUT/benchmark_gpu.log" 2>/dev/null
[ -f "$OUT/game.cfg.before" ] && cp -p "$OUT/game.cfg.before" "$CFG" && echo "$(date -Is) restored game.cfg" >> "$OUT/harness.log"
echo "$(date -Is) done" >> "$OUT/harness.log"
