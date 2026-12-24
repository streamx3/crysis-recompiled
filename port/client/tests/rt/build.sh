#!/usr/bin/env bash
# [port/client/textpad copy: + t_cp.c and its vectors (gen_cp_vectors.py)] build.sh: the client-runtime tests' guest (src/guest: crt.exe and crt_d.dll, 32-bit Windows programs built here
# with i686-w64-mingw32-gcc, no game file; plus Wine's msvcr80.dll as the translated C runtime, as the server has
# it) -> translated by the toolkit copy's recomp.py -> compiled and linked with the runtime exactly as the server
# is (runtime/cpu/fpu.c, runtime/win32/*.c except win.c, src/winapi, src/net, src/port/port_server.c, the same
# --wrap list as port/server/scripts/build.py) plus src/host/fakebridge.c (a stand-in for a Direct3D bridge
# file: it includes the toolkit's real d3d9_bridge.h for its call macros) -> $OUT/bin/crt_harness.
# Run inside the sandbox:  bash .../bakeoff/sbx.sh --rw <client-runtime folder> -- bash tests/rt/build.sh
# Env: AS (toolkit root; default ../../toolkit), SRC (folder with net/, winapi/, port/port_server.c; default
#      ../../src), OUT (default ./build), OPT (-O1), JOBS (4), PORTDEF (extra -D for port.h, e.g.
#      -DPORT_ARENA_HIGH=1). Incremental: the guest is rebuilt and re-translated only when its sources or the
#      translator changed; a runtime object only when its source or any header is newer.
set -eu
D=$(cd "$(dirname "$0")" && pwd)
S=$(cd "$D/../.." && pwd)
AS=${AS:-$S/toolkit}; SRC=${SRC:-$S/tests/host-src}; B=${OUT:-$D/build}; OPT=${OPT:--O1}; JOBS=${JOBS:-4}; PORTDEF=${PORTDEF:-}
mkdir -p "$B/game" "$B/gobj" "$B/gen" "$B/obj" "$B/bin" "$B/logs"
G=$D/src/guest
CCW=i686-w64-mingw32-gcc
GF="-O1 -march=i686 -mno-sse -fno-stack-protector -fno-asynchronous-unwind-tables -fno-jump-tables -fno-builtin -fno-tree-loop-distribute-patterns -fno-ident -Wall -Wextra -Wno-unused-function"
gsum=$(cat "$G"/*.c "$G"/*.h "$G"/*.def "$D/src/gen_config.py" "$D/src/gen_cp_vectors.py" "$AS"/translator/*.py "$D/build.sh" | sha256sum | cut -d' ' -f1)
if [ "$(cat "$B/logs/guest.sum" 2>/dev/null)" != "$gsum" ]; then
  rm -rf "$B/gen" "$B/gobj" "$B/game"; mkdir -p "$B/game" "$B/gobj" "$B/gen"
  cp "${CRYSIS_CRT:?set CRYSIS_CRT to the folder holding Wine msvcr80.dll}/msvcr80.dll" "$B/game/msvcr80.dll"
  python3 -I "$D/src/gen_cp_vectors.py" "$B/gobj/cp_vectors.h"   # (port/client/textpad) t_cp.c's vectors
  i686-w64-mingw32-dlltool -d "$G/msvcr80.def" -l "$B/gobj/libmsvcr80.a"
  i686-w64-mingw32-dlltool -k -d "$G/d3d9.def" -l "$B/gobj/libd3d9.a"
  $CCW $GF -DCRT_D_BUILD -c "$G/crt_d.c" -o "$B/gobj/crt_d.o"
  $CCW -shared -nostdlib -Wl,--entry=_DllMain@12 -Wl,--image-base=0x00500000 -o "$B/game/crt_d.dll" "$B/gobj/crt_d.o" "$B/gobj/libd3d9.a" -lkernel32
  for f in "$G"/t_*.c "$G/crt.c"; do $CCW $GF -I"$B/gobj" -c "$f" -o "$B/gobj/$(basename "$f" .c).o"; done
  $CCW -nostdlib -Wl,--entry=_start -Wl,--subsystem,console -o "$B/game/crt.exe" "$B"/gobj/t_*.o "$B/gobj/crt.o" \
       "$B/game/crt_d.dll" "$B/gobj/libmsvcr80.a" "$B/gobj/libd3d9.a" -lkernel32 -lws2_32 -lwinmm -lgcc
  ( cd "$B/game" && sha256sum *.exe *.dll ) > "$B/logs/guest_sha256.txt"
  python3 "$D/src/gen_config.py" "$B/game" "$B/crt_build.py"
  python3 "$AS/translator/recomp.py" "$B/game" "$B/crt_build.py" "$B/gen" > "$B/logs/translate.log" 2>&1 || { tail -20 "$B/logs/translate.log"; exit 1; }
  grep -E '^(discovery|generated|imports|warning)' "$B/logs/translate.log" || true
  rm -f "$B"/obj/gen_*.o
  echo "$gsum" > "$B/logs/guest.sum"
fi
CF="-std=gnu11 $OPT -fno-strict-aliasing -frounding-math -w -DCPU_FAST_MEM $PORTDEF -I$D/src/port -I$D/src/host -I$AS/runtime/win32 -I$AS/runtime/cpu -I$AS/runtime/rewrite -I$AS/runtime/d3d9 -I$SRC/winapi -I$SRC/net -I$B/gen"
{ ls "$B"/gen/*.c; echo "$AS/runtime/cpu/fpu.c"; ls "$AS"/runtime/win32/*.c | grep -v '/win\.c$'; ls "$SRC"/winapi/*.c "$SRC"/net/*.c; echo "$SRC/port/port_server.c"; ls "$D"/src/host/*.c; } > "$B/obj/srcs.txt"
# the newest header decides for the runtime objects (generated objects depend on cpu.h and the generated headers only)
hdr=$(ls -t "$AS"/runtime/win32/*.h "$AS"/runtime/cpu/*.h "$AS"/runtime/d3d9/*.h "$SRC"/winapi/*.h "$SRC"/net/*.h "$D"/src/port/*.h "$D"/src/host/*.h "$B"/gen/*.h | head -1)
ghdr=$(ls -t "$AS"/runtime/cpu/*.h "$D"/src/port/*.h "$B"/gen/*.h | head -1)
[ "$(cat "$B/logs/cflags.txt" 2>/dev/null)" = "$CF" ] || { rm -f "$B"/obj/*.o; echo "$CF" > "$B/logs/cflags.txt"; }
export CF B hdr ghdr
: > "$B/logs/compile_fail.txt"; : > "$B/logs/compile_err.txt"
xargs -P "$JOBS" -I{} sh -c 'f="{}"; d=$(basename "$(dirname "$f")"); o="$B/obj/${d}_$(basename "$f" .c).o"; h="$hdr"; [ "$d" = gen ] && h="$ghdr";
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ "$h" -nt "$o" ]; then
    gcc $CF -c "$f" -o "$o" 2>>"$B/logs/compile_err.txt" || { echo "FAILED: $f" | tee -a "$B/logs/compile_fail.txt"; rm -f "$o"; }; fi' < "$B/obj/srcs.txt"
[ -s "$B/logs/compile_fail.txt" ] && { echo "compile failures:"; cat "$B/logs/compile_fail.txt"; grep -m30 -E "error|undefined" "$B/logs/compile_err.txt"; exit 1; }
WRAP=""
for w in tls_thread_init tls_thread_end w_KERNEL32_EnterCriticalSection w_KERNEL32_TryEnterCriticalSection \
         w_KERNEL32_LeaveCriticalSection w_KERNEL32_CloseHandle w_KERNEL32_CancelIo w_KERNEL32_GetOverlappedResult \
         w_KERNEL32_DeviceIoControl; do WRAP="$WRAP -Wl,--wrap=$w"; done
objs=$(sed -e 's#^.*/\([^/]*\)/\([^/]*\)\.c$#'"$B"'/obj/\1_\2.o#' "$B/obj/srcs.txt")
gcc -rdynamic $WRAP -o "$B/bin/crt_harness" $objs -pthread -lm -ldl -lz 2> "$B/logs/link_err.txt" || { head -30 "$B/logs/link_err.txt"; exit 1; }
ls -l "$B/bin/crt_harness"
