#!/usr/bin/env bash
# build.sh (port/client/sound2 tests/ds): the DirectSound guest test. src/guest/dstest.c -> dstest.exe (32-bit Windows,
# i686-w64-mingw32-gcc, no C runtime; imports KERNEL32, USER32 and DSOUND) -> translated by THIS folder's toolkit
# (translator/recomp.py; a few functions, seconds) -> compiled and linked with the runtime as the client-runtime tests
# link it (port/client-runtime/tests/rt/build.sh: runtime/cpu/fpu.c, runtime/win32/*.c, the fake bridge; without
# src/winapi and src/net, which the guest does not import: src/port/port_ds.c is port_server.c without them) PLUS runtime/win32/win.c and SDL3 (the client's audio output: the mixer is
# pulled by SDL's audio device) -> $OUT/bin/ds_harness. Run INSIDE the sandbox:
#   bash .../bakeoff/sbx.sh --rw <sound2> -- bash tests/ds/build.sh
# Env: AS (toolkit; default <sound2>/toolkit), OUT (default tests/ds/build), OPT (-O1), JOBS (8).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
S=$(cd "$D/../.." && pwd)
AS=${AS:-$S/toolkit}; B=${OUT:-$D/build}; OPT=${OPT:--O1}; JOBS=${JOBS:-8}
SDL=${SDL:-${CRYSIS_DEPS:-${CRYSIS_BAKE:-$CRYSIS_WORK/bakeoff}/deps}/sdl3/install-shared}
mkdir -p "$B/game" "$B/gobj" "$B/gen" "$B/obj" "$B/bin/lib" "$B/logs"
G=$D/src/guest
CCW=i686-w64-mingw32-gcc
GF="-O1 -march=i686 -mno-sse -fno-stack-protector -fno-asynchronous-unwind-tables -fno-jump-tables -fno-builtin -fno-tree-loop-distribute-patterns -fno-ident -Wall -Wextra -Wno-unused-function -Wno-missing-field-initializers -Wno-cast-function-type"
gsum=$(cat "$G"/*.c "$D/src/gen_config.py" "$AS"/translator/*.py "$D/build.sh" | sha256sum | cut -d' ' -f1)
if [ "$(cat "$B/logs/guest.sum" 2>/dev/null)" != "$gsum" ]; then
  rm -rf "$B/gen" "$B/gobj" "$B/game"; mkdir -p "$B/game" "$B/gobj" "$B/gen"
  $CCW $GF -c "$G/dstest.c" -o "$B/gobj/dstest.o"
  $CCW -nostdlib -Wl,--entry=_start@0 -Wl,--subsystem,console -o "$B/game/dstest.exe" "$B/gobj/dstest.o" \
       -ldsound -ldxguid -luser32 -lkernel32 -lgcc
  ( cd "$B/game" && sha256sum *.exe ) > "$B/logs/guest_sha256.txt"
  python3 "$D/src/gen_config.py" "$B/game" "$B/ds_build.py"
  python3 "$AS/translator/recomp.py" "$B/game" "$B/ds_build.py" "$B/gen" > "$B/logs/translate.log" 2>&1 || { tail -20 "$B/logs/translate.log"; exit 1; }
  grep -E '^(discovery|generated|imports|warning)' "$B/logs/translate.log" || true
  rm -f "$B"/obj/gen_*.o
  echo "$gsum" > "$B/logs/guest.sum"
fi
CF="-std=gnu11 $OPT -fno-strict-aliasing -frounding-math -w -DCPU_FAST_MEM -I$D/src/port -I$D/src/host -I$AS/runtime/win32 -I$AS/runtime/cpu -I$AS/runtime/rewrite -I$AS/runtime/d3d9 -I$SDL/include -I$B/gen"
{ ls "$B"/gen/*.c; echo "$AS/runtime/cpu/fpu.c"; ls "$AS"/runtime/win32/*.c; echo "$D/src/port/port_ds.c"; ls "$D"/src/host/*.c; } > "$B/obj/srcs.txt"
hdr=$(ls -t "$AS"/runtime/win32/*.h "$AS"/runtime/cpu/*.h "$AS"/runtime/d3d9/*.h "$D"/src/port/*.h "$D"/src/host/*.h "$B"/gen/*.h | head -1)
ghdr=$(ls -t "$AS"/runtime/cpu/*.h "$D"/src/port/*.h "$B"/gen/*.h | head -1)
[ "$(cat "$B/logs/cflags.txt" 2>/dev/null)" = "$CF" ] || { rm -f "$B"/obj/*.o; echo "$CF" > "$B/logs/cflags.txt"; }
export CF B hdr ghdr
: > "$B/logs/compile_fail.txt"; : > "$B/logs/compile_err.txt"
xargs -P "$JOBS" -I{} sh -c 'f="{}"; d=$(basename "$(dirname "$f")"); o="$B/obj/${d}_$(basename "$f" .c).o"; h="$hdr"; [ "$d" = gen ] && h="$ghdr";
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ "$h" -nt "$o" ]; then
    gcc $CF -c "$f" -o "$o" 2>>"$B/logs/compile_err.txt" || { echo "FAILED: $f" | tee -a "$B/logs/compile_fail.txt"; rm -f "$o"; }; fi' < "$B/obj/srcs.txt"
[ -s "$B/logs/compile_fail.txt" ] && { echo "compile failures:"; cat "$B/logs/compile_fail.txt"; grep -m30 -E "error|undefined" "$B/logs/compile_err.txt"; exit 1; }
# (no --wrap list: the wrapped functions belong to src/winapi, which is not linked)
WRAP=""
objs=$(sed -e 's#^.*/\([^/]*\)/\([^/]*\)\.c$#'"$B"'/obj/\1_\2.o#' "$B/obj/srcs.txt")
cp "$SDL/lib/libSDL3.so.0" "$B/bin/lib/"
gcc -rdynamic $WRAP -o "$B/bin/ds_harness" $objs -pthread -lm -ldl -lz -L"$SDL/lib" -lSDL3 '-Wl,-rpath,$ORIGIN/lib' 2> "$B/logs/link_err.txt" || { head -30 "$B/logs/link_err.txt"; exit 1; }
ls -l "$B/bin/ds_harness"
