#!/usr/bin/env bash
# build.sh (port/client/deathfix tests/x87delta, cut from merged2 tests/cipow/build.sh): the x87 effect test's guest
# (src/guest: xd.exe, see xd.c; a 32-bit Windows program of ours built with i686-w64-mingw32-gcc, no game file) plus
# Wine's msvcr80.dll -> translated by a toolkit's recomp.py (AS) -> compiled and linked with that toolkit's runtime ->
# $OUT/bin/xd_harness. With the toolkit before diff 0091 the run stops with a FATAL; with 0091 it passes.
# Run inside the sandbox (tests/run_tests.sh does):  env AS=<toolkit> OUT=<dir> bash tests/x87delta/build.sh
# Env: AS (toolkit root; default ../../toolkit = the fixed one), SRC (default tests/host-src, made by tests/make_host_src.sh), OUT (./build),
#      HOOK (1: the build config names msvcr80's __dllonexit as HOOKS 'crt_dllonexit'; 0: it does not), OPT (-O1), JOBS (4).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
S=$(cd "$D/../.." && pwd)
AS=${AS:-$S/toolkit}; SRC=${SRC:-$S/tests/host-src}; B=${OUT:-$D/build}; OPT=${OPT:--O1}; JOBS=${JOBS:-4}; HOOK=${HOOK:-1}
rm -rf "$B"; mkdir -p "$B/game" "$B/gobj" "$B/gen" "$B/obj" "$B/bin" "$B/logs"
G=$D/src/guest
CCW=i686-w64-mingw32-gcc
GF="-O1 -march=i686 -mno-sse -fno-stack-protector -fno-asynchronous-unwind-tables -fno-jump-tables -fno-builtin -fno-tree-loop-distribute-patterns -fno-ident -Wall -Wextra -Wno-unused-function -Wno-unused-parameter"
cp "${CRYSIS_CRT:?set CRYSIS_CRT to the folder holding Wine msvcr80.dll}/msvcr80.dll" "$B/game/msvcr80.dll"
i686-w64-mingw32-dlltool -d "$G/xd_msvcr80.def" -l "$B/gobj/libmsvcr80.a"
$CCW $GF -c "$G/xd.c" -o "$B/gobj/xd.o"
$CCW -nostdlib -Wl,--entry=_start -Wl,--subsystem,console -o "$B/game/xd.exe" "$B/gobj/xd.o" "$B/gobj/libmsvcr80.a" -lkernel32 -lgcc
( cd "$B/game" && sha256sum *.exe *.dll ) > "$B/logs/guest_sha256.txt"
python3 "$D/src/gen_config.py" "$B/game" "$B/xd_build.py"
echo "toolkit $AS: $(grep '^HOOKS' "$B/xd_build.py" || echo 'no HOOKS')" | tee "$B/logs/what.txt"
python3 "$AS/translator/recomp.py" "$B/game" "$B/xd_build.py" "$B/gen" > "$B/logs/translate.log" 2>&1 || { tail -20 "$B/logs/translate.log"; exit 1; }
grep -E '^(discovery|generated|imports|warning)' "$B/logs/translate.log" || true
grep -h "hooked_count" "$B"/gen/table.c | tee -a "$B/logs/what.txt"
CF="-std=gnu11 $OPT -fno-strict-aliasing -frounding-math -w -DCPU_FAST_MEM -I$D/src/port -I$AS/runtime/win32 -I$AS/runtime/cpu -I$AS/runtime/rewrite -I$AS/runtime/d3d9 -I$SRC/winapi -I$SRC/net -I$B/gen"
{ ls "$B"/gen/*.c; echo "$AS/runtime/cpu/fpu.c"; ls "$AS"/runtime/win32/*.c | grep -v '/win\.c$'; ls "$SRC"/winapi/*.c "$SRC"/net/*.c; echo "$SRC/port/port_server.c"; } > "$B/obj/srcs.txt"
export CF B
: > "$B/logs/compile_fail.txt"; : > "$B/logs/compile_err.txt"
xargs -P "$JOBS" -I{} sh -c 'f="{}"; d=$(basename "$(dirname "$f")"); o="$B/obj/${d}_$(basename "$f" .c).o";
  gcc $CF -c "$f" -o "$o" 2>>"$B/logs/compile_err.txt" || { echo "FAILED: $f" | tee -a "$B/logs/compile_fail.txt"; rm -f "$o"; }' < "$B/obj/srcs.txt"
[ -s "$B/logs/compile_fail.txt" ] && { echo "compile failures:"; cat "$B/logs/compile_fail.txt"; grep -m30 -E "error|undefined" "$B/logs/compile_err.txt"; exit 1; }
WRAP=""
for w in tls_thread_init tls_thread_end w_KERNEL32_EnterCriticalSection w_KERNEL32_TryEnterCriticalSection \
         w_KERNEL32_LeaveCriticalSection w_KERNEL32_CloseHandle w_KERNEL32_CancelIo w_KERNEL32_GetOverlappedResult \
         w_KERNEL32_DeviceIoControl; do WRAP="$WRAP -Wl,--wrap=$w"; done
objs=$(sed -e 's#^.*/\([^/]*\)/\([^/]*\)\.c$#'"$B"'/obj/\1_\2.o#' "$B/obj/srcs.txt")
gcc -rdynamic $WRAP -o "$B/bin/xd_harness" $objs -pthread -lm -ldl -lz 2> "$B/logs/link_err.txt" || { head -30 "$B/logs/link_err.txt"; exit 1; }
ls -l "$B/bin/xd_harness"
