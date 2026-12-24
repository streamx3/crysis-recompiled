#!/bin/bash
# inner_game.sh E SECS [program args...]: called by run_game.sh INSIDE the sandbox (see there). GAME (the game folder),
# BIN, MODULES and the run settings come from run_game.sh.
G=$(cd "$(dirname "$0")/.." && pwd)
: "${GAME:?GAME (the game folder) is not set: start runs with scripts/run_game.sh}"
E=$1; SECS=$2; shift 2
cd $E
U=${USERDIR:-$E/user}; mkdir -p "$U"
case "$AUDIO" in disk|dummy) ;; *) echo "AUDIO must be disk or dummy (never a real device)"; exit 3;; esac
export SDL_AUDIODRIVER=$AUDIO
[ "$AUDIO" = disk ] && export SDL_AUDIO_DISK_OUTPUT_FILE=$E/sdl-disk.raw
unset DISPLAY WAYLAND_DISPLAY PULSE_SERVER PIPEWIRE_REMOTE
export CRYCLI_SHOTDIR=$E/shots
export XDG_RUNTIME_DIR=/tmp/xdg; mkdir -p -m 0700 $XDG_RUNTIME_DIR
W=${WSIZE%x*}; H=${WSIZE#*x}
srv=
if [ "$ROUTE" = weston ]; then
  weston --backend=headless --renderer=gl --socket=wayland-9 --width=$W --height=$H --scale=${WSCALE:-1} --idle-time=0 --no-config --debug > weston.log 2>&1 &
  srv=$!
  for i in $(seq 50); do [ -S $XDG_RUNTIME_DIR/wayland-9 ] && break; sleep 0.1; done
  [ -S $XDG_RUNTIME_DIR/wayland-9 ] || { echo "weston did not start"; cat weston.log; exit 3; }
  export WAYLAND_DISPLAY=wayland-9 SDL_VIDEODRIVER=wayland
  RTOPTS=${RTOPTS:---window}
else
  export SDL_VIDEODRIVER=offscreen
  RTOPTS=${RTOPTS:---hidden}
fi
# SEED: a folder copied into the fresh user folder first (the game's own config files); GAMECFG: lines appended
[ -n "${SEED:-}" ] && [ -z "${USERDIR:-}" ] && cp -r "$SEED"/. "$U"/
UC="$U/drive_c/Documents and Settings/Player/My Documents/My Games/Crysis"
if [ -n "${GAMECFG:-}" ]; then mkdir -p "$UC"; printf '%b\n' "$GAMECFG" >> "$UC/game.cfg"; fi
[ -f "$UC/game.cfg" ] && cp "$UC/game.cfg" $E/game.cfg.seeded
{ echo "binary: $BIN $(sha256sum < $BIN | cut -c1-16)"; echo "route: $ROUTE ($WSIZE, output scale ${WSCALE:-1}); SDL_VIDEODRIVER=$SDL_VIDEODRIVER SDL_AUDIODRIVER=$SDL_AUDIODRIVER SDL_AUDIO_DISK_OUTPUT_FILE=${SDL_AUDIO_DISK_OUTPUT_FILE:-unset} WAYLAND_DISPLAY=${WAYLAND_DISPLAY:-unset} (sandbox-private) DISPLAY=${DISPLAY:-unset}";
  echo "runtime options: $RTOPTS"; echo "program args: $*"; echo "user folder: $U"; echo "limit: $SECS s (SIGINT, SIGKILL 20 s later)";
  [ -n "${SEED:-}" ] && echo "user folder seeded from: $SEED"; [ -n "${GAMECFG:-}" ] && echo "game.cfg lines appended: $(printf '%b' "$GAMECFG" | tr '\n' ';')";
  env | grep -E '^(CRYCLI_|DXVK_)' | sed 's/^/env: /'; } > cmd.txt
touch $GAME/.ro-probe 2>/dev/null && { echo "game folder is WRITABLE: refusing to run"; rm -f $GAME/.ro-probe; exit 3; }
echo "game folder read-only: yes" >> cmd.txt
date +%s.%N > start.txt
timeout --preserve-status -s INT -k 20 $SECS $BIN $RTOPTS --game $GAME --modules ${MODULES:-$G/build/modules} --user "$U" \
   --logfile $E/runtime.log -- "$@" > console.log 2>&1 < /dev/null &
pid=$!
t0=$(date +%s.%N); last=0
while kill -0 $pid 2>/dev/null; do
  sleep 1; el=$(awk -v a=$t0 -v b=$(date +%s.%N) 'BEGIN{printf "%d", b-a}')
  p=$(pgrep -P $pid -f crysis-client | head -1); [ -z "$p" ] && p=$(pgrep -f "^$BIN" | head -1)
  if [ -n "$p" ]; then
    echo "$el $(grep -E '^(VmRSS|VmSize|Threads)' /proc/$p/status 2>/dev/null | tr -s ' \t' ' ' | tr '\n' ' ') $(cut -d' ' -f14,15 /proc/$p/stat 2>/dev/null)" >> proc.txt
    if [ $((el % 10)) -eq 0 ]; then for t in /proc/$p/task/*; do echo "$el $(basename $t) $(cat $t/comm 2>/dev/null | tr ' ' _) $(sed 's/.*) //' $t/stat 2>/dev/null | cut -d' ' -f12,13)"; done >> tasks.txt; fi
    echo "$el $(stat -c %s $E/sdl-disk.raw 2>/dev/null) $(find "$U" -iname '*.wav' -printf '%s ' 2>/dev/null)" >> sizes.txt
  fi
    # (port/client/gameplay) every 30 s: DXVK's err and warn line counts so far
    if [ -n "$p" ] && [ $((el % 30)) -eq 0 ]; then echo "$el err $(grep -c '^err:' "$U/crysis-client_d3d9.log" 2>/dev/null) warn $(grep -c '^warn:' "$U/crysis-client_d3d9.log" 2>/dev/null)" >> dxvk30.txt; fi
  if [ -n "$STARVE_AT" ] && [ -n "$p" ] && [ $el -ge $STARVE_AT ] && [ ! -e starved.txt ]; then
    m=$(for t in /proc/$p/task/*; do c=$(cat $t/comm 2>/dev/null); case "$c" in g*:1143ae29) echo "${c%%:*} $(basename $t)";; esac; done | sed 's/^g//' | sort -n | head -1 | cut -d' ' -f2)
    { echo "at $el s: taskset -a -p -c 0 $p; renice 19 -p $m ($(cat /proc/$p/task/$m/comm))"; taskset -a -p -c 0 $p > /dev/null; renice -n 19 -p $m; } > starved.txt 2>&1
  fi
  if [ -n "$srv" ] && [ $((el - last)) -ge $SHOT_EVERY ]; then
    last=$el
    ts=$(date +%s.%N)
    (cd /tmp && timeout 10 weston-screenshooter >> $E/shooter.log 2>&1)
    te=$(date +%s.%N)
    f=$(ls -t /tmp/wayland-screenshot*.png 2>/dev/null | head -1)
    # (port/client/sound2, SHOT_MS=1) the name carries the request and finish times in ms since start.txt
    if [ -n "$f" ] && [ -n "${SHOT_MS:-}" ]; then mv "$f" $E/shots/screen-$(awk -v a=$(cat $E/start.txt) -v b=$ts -v c=$te 'BEGIN{printf "%07d-%07d", (b-a)*1000, (c-a)*1000}')ms.png
    elif [ -n "$f" ]; then mv "$f" $E/shots/screen-$(printf %04d $el)s.png; fi
  fi
done
wait $pid; RC=$?
date +%s.%N > end.txt
echo "exit code $RC" > exit.txt; cat exit.txt
for f in $(find "$U" -maxdepth 1 -iname 'game.log' 2>/dev/null); do cp "$f" $E/Game.log; done
[ -f $E/Game.log ] || for f in $(find "$U" -iname 'game.log' -not -path '*LogBackups*' 2>/dev/null); do cp "$f" $E/Game.log; done
find "$U" -iname game.cfg -not -path '*LogBackups*' -exec cp {} $E/game.cfg \; 2>/dev/null
[ -n "$srv" ] && { kill $srv 2>/dev/null; wait $srv 2>/dev/null; }
tail -5 runtime.log 2>/dev/null
exit 0
