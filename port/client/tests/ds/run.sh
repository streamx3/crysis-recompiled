#!/usr/bin/env bash
# run.sh [N] (port/client/sound2 tests/ds): N runs (default 1) of the DirectSound guest test (build.sh first), each
# inside the sandbox (started outside it, the script re-runs itself through sbx.sh), with SDL's DISK audio driver
# ONLY (what would be played goes to runs/<stamp>/<i>/sdl-disk.raw; no real device is ever opened) and SDL's
# offscreen video driver (--hidden: no window). Then analyse.py on each run. One line per run, then a total.
# Env: OUT (the build folder, default tests/ds/build).
set -u
D=$(cd "$(dirname "$0")" && pwd)
S=$(cd "$D/../.." && pwd)
if ! { [ "${USER:-}" = player ] && [ "${HOME:-}" = /tmp ]; }; then
  exec bash "$S/sbx.sh" --rw "$S" -- env OUT="${OUT:-}" bash "$D/run.sh" "$@"
fi
B=${OUT:-}; [ -n "$B" ] || B=$D/build
N=${1:-1}
[ -x "$B/bin/ds_harness" ] || { echo "$B/bin/ds_harness missing: run build.sh first"; exit 1; }
RUNS=$D/runs/$(date +%Y%m%d-%H%M%S); mkdir -p "$RUNS"
unset DISPLAY WAYLAND_DISPLAY PULSE_SERVER PIPEWIRE_REMOTE
export SDL_AUDIODRIVER=disk SDL_VIDEODRIVER=offscreen
np=0; nf=0
for i in $(seq 1 "$N"); do
  R=$RUNS/$(printf %02d "$i"); mkdir -p "$R/user"
  export SDL_AUDIO_DISK_OUTPUT_FILE=$R/sdl-disk.raw
  t0=$(date +%s%N)
  timeout -k 5 400 "$B/bin/ds_harness" --hidden --log sound --game "$B/game" --user "$R/user" --logfile "$R/run.log" -- \
      > "$R/stdout.txt" 2>&1 < /dev/null
  code=$?
  echo "$code $(( ($(date +%s%N) - t0) / 1000000 ))" > "$R/status.txt"
  rm -rf "$R/user"
  python3 -I "$D/analyse.py" "$R" > "$R/analysis.txt" 2>&1
  v=$(grep -a '^VERDICT' "$R/analysis.txt" | tail -1)
  if [ "$code" = 0 ] && grep -a -q '^RESULT PASS' "$R/stdout.txt" && [ "${v#VERDICT PASS}" != "$v" ]; then np=$((np+1)); r=PASS; else nf=$((nf+1)); r=FAIL; fi
  echo "run $i: $r (guest exit $code; $(grep -a -c '^CHECK .* PASS' "$R/stdout.txt") guest checks passed, $(grep -a -c '^CHECK .* FAIL' "$R/stdout.txt") failed; $v)"
done
echo "TOTAL: $np pass, $nf fail ($RUNS)"
