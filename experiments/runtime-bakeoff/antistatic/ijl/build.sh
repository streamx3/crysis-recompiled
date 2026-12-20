#!/usr/bin/env bash
# build.sh: placeholder exe -> translate (AntiStatic recomp.py) -> compile generated C + runtime core +
# src/port -> link bin/ijl_harness. Run from a copy of this folder under $CRYSIS_BAKE (see ../../README.md):
#   bash "$CRYSIS_BAKE/sbx.sh" -- bash build.sh
# Flags: those of the toolkit's tests/stubgame/run.sh (-O1 ...), without SDL3/FFmpeg (win.c, music/ left out).
# Needs: ANTISTATIC (AntiStatic-Recomp-Toolkit checkout, commit d25ba47), CRYSIS_WORK (game copy in
# $CRYSIS_WORK/game), python3 with capstone, gcc, zlib headers.
# Optional: GAMEDLL (default $CRYSIS_WORK/game/Bin32/ijl15.dll), JOBS (6), OPT (-O1).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
AS=${ANTISTATIC:?set ANTISTATIC to the AntiStatic-Recomp-Toolkit checkout (inside CRYSIS_WORK)}
W=${CRYSIS_WORK:?set CRYSIS_WORK (see scripts/env.example.sh)}
GAMEDLL=${GAMEDLL:-$W/game/Bin32/ijl15.dll}
JOBS=${JOBS:-6}
OPT=${OPT:--O1}
[ -f "$AS/translator/recomp.py" ] || { echo "no translator/recomp.py under ANTISTATIC=$AS" >&2; exit 1; }
mkdir -p "$D/game" "$D/gen" "$D/obj" "$D/bin" "$D/logs"
[ -f "$D/game/ijl15.dll" ] || cp "$GAMEDLL" "$D/game/ijl15.dll"
python3 "$D/src/mkexe.py" "$D/game/driver.exe"
python3 "$AS/translator/recomp.py" "$D/game" "$D/src/ijl_build.py" "$D/gen" > "$D/logs/translate.log" 2>&1
grep -E '^(discovery|generated|imports)' "$D/logs/translate.log"
CF="-std=gnu11 $OPT -fno-strict-aliasing -frounding-math -w -DCPU_FAST_MEM -I$D/src/port -I$AS/runtime/win32 -I$AS/runtime/cpu -I$AS/runtime/rewrite -I$D/gen"
echo "CFLAGS: $CF"
SRCS="$D/gen/*.c $AS/runtime/cpu/fpu.c $(ls $AS/runtime/win32/*.c | grep -v '/win\.c$') $D/src/port/*.c"
for f in $SRCS; do echo "$f"; done > "$D/obj/srcs.txt"
export CF D
xargs -P "$JOBS" -I{} sh -c 'f="{}"; o="$D/obj/$(basename "$(dirname "$f")")_$(basename "$f" .c).o"; gcc $CF -c "$f" -o "$o" || { echo "FAILED: $f"; exit 255; }' < "$D/obj/srcs.txt"
gcc -rdynamic -o "$D/bin/ijl_harness" "$D"/obj/*.o -pthread -lm -ldl -lz
ls -l "$D/bin/ijl_harness"
