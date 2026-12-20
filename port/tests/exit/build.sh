#!/usr/bin/env bash
# build.sh: the exit tests' guest (src/guest: a 32-bit Windows program and six DLLs, built here with
# i686-w64-mingw32-gcc, no C runtime, no game file) -> translated by the toolkit copy's recomp.py -> compiled
# and linked with the runtime exactly as the server is (runtime/cpu/fpu.c, runtime/win32/*.c except win.c,
# src/winapi, src/net, src/port/port_server.c; the same --wrap list as scripts/build.py) -> $OUT/bin/exit_harness.
# Run inside the sandbox, from the staged port folder:  bash sbx.sh --rw "$PWD" -- bash tests/exit/build.sh
# Env: AS (toolkit root: runtime/, translator/; default ../../toolkit), SRC (folder with net/, winapi/,
#      port/port_server.c; default ../../src), OUT (default ./build), OPT (-O1), JOBS (6).
#      LOCKCHECK=1: also links $OUT/bin/exit_harness_lockcheck, the same objects plus src/lockcheck/lockcheck.c
#      (a test-only check that no stopped thread holds a host lock: see that file).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
S=$(cd "$D/../.." && pwd)
AS=${AS:-$S/toolkit}; SRC=${SRC:-$S/src}; B=${OUT:-$D/build}; OPT=${OPT:--O1}; JOBS=${JOBS:-6}
rm -rf "$B"; mkdir -p "$B/game" "$B/gobj" "$B/gen" "$B/obj" "$B/bin" "$B/logs"
G=$D/src/guest
CCW=i686-w64-mingw32-gcc
GF="-O1 -march=i686 -mno-sse -fno-stack-protector -fno-asynchronous-unwind-tables -fno-jump-tables -fno-builtin -fno-tree-loop-distribute-patterns -fno-ident -Wall -Wextra -Wno-unused-function"
# DLLs: each at its own base below the runtime's arena, entry = DllMain, kernel32 (and ws2_32) only
dll() { # name base libs...
  local n=$1 base=$2; shift 2
  $CCW $GF -c "$G/$n.c" -o "$B/gobj/$n.o"
  $CCW -shared -nostdlib -Wl,--entry=_DllMain@12 -Wl,--image-base=$base -Wl,--enable-auto-image-base=no 2>/dev/null \
       -o "$B/game/$n.dll" "$B/gobj/$n.o" "$@" -lkernel32 ||
  $CCW -shared -nostdlib -Wl,--entry=_DllMain@12 -Wl,--image-base=$base -o "$B/game/$n.dll" "$B/gobj/$n.o" "$@" -lkernel32
}
dll dll_a 0x00500000
dll dll_b 0x00580000 "$B/game/dll_a.dll"
dll dll_n 0x00600000 "$B/game/dll_a.dll"
dll dll_t 0x00680000 "$B/game/dll_a.dll"
dll dll_l 0x00700000 "$B/game/dll_a.dll"
dll dll_d 0x00780000 -lws2_32
$CCW $GF -c "$G/exit_test.c" -o "$B/gobj/exit_test.o"
$CCW -nostdlib -Wl,--entry=_start -Wl,--subsystem,console -o "$B/game/exit_test.exe" "$B/gobj/exit_test.o" \
     "$B/game/dll_a.dll" "$B/game/dll_b.dll" "$B/game/dll_n.dll" "$B/game/dll_t.dll" "$B/game/dll_d.dll" -lkernel32 -lws2_32 -ladvapi32
( cd "$B/game" && sha256sum *.exe *.dll ) > "$B/logs/guest_sha256.txt"
python3 "$D/src/gen_config.py" "$B/game" "$B/exit_build.py"
python3 "$AS/translator/recomp.py" "$B/game" "$B/exit_build.py" "$B/gen" > "$B/logs/translate.log" 2>&1 || { tail -20 "$B/logs/translate.log"; exit 1; }
grep -E '^(discovery|generated|imports|warning)' "$B/logs/translate.log" || true
CF="-std=gnu11 $OPT -fno-strict-aliasing -frounding-math -w -DCPU_FAST_MEM -I$D/src/port -I$AS/runtime/win32 -I$AS/runtime/cpu -I$AS/runtime/rewrite -I$SRC/winapi -I$SRC/net -I$B/gen"
{ ls "$B"/gen/*.c; echo "$AS/runtime/cpu/fpu.c"; ls "$AS"/runtime/win32/*.c | grep -v '/win\.c$'; ls "$SRC"/winapi/*.c "$SRC"/net/*.c; echo "$SRC/port/port_server.c"; } > "$B/obj/srcs.txt"
export CF B
: > "$B/logs/compile_fail.txt"; : > "$B/logs/compile_err.txt"
xargs -P "$JOBS" -I{} sh -c 'f="{}"; o="$B/obj/$(basename "$(dirname "$f")")_$(basename "$f" .c).o";
  gcc $CF -c "$f" -o "$o" 2>>"$B/logs/compile_err.txt" || { echo "FAILED: $f" | tee -a "$B/logs/compile_fail.txt"; rm -f "$o"; }' < "$B/obj/srcs.txt"
[ -s "$B/logs/compile_fail.txt" ] && { echo "compile failures:"; cat "$B/logs/compile_fail.txt"; tail -30 "$B/logs/compile_err.txt"; exit 1; }
WRAP=""
for w in tls_thread_init tls_thread_end w_KERNEL32_EnterCriticalSection w_KERNEL32_TryEnterCriticalSection \
         w_KERNEL32_LeaveCriticalSection w_KERNEL32_CloseHandle w_KERNEL32_CancelIo w_KERNEL32_GetOverlappedResult \
         w_KERNEL32_DeviceIoControl; do WRAP="$WRAP -Wl,--wrap=$w"; done
gcc -rdynamic $WRAP -o "$B/bin/exit_harness" "$B"/obj/*.o -pthread -lm -ldl -lz 2> "$B/logs/link_err.txt" || { head -30 "$B/logs/link_err.txt"; exit 1; }
ls -l "$B/bin/exit_harness"
if [ "${LOCKCHECK:-0}" = 1 ]; then
  gcc $CF -c "$D/src/lockcheck/lockcheck.c" -o "$B/lockcheck.o"
  LW="-Wl,--wrap=pthread_mutex_lock -Wl,--wrap=pthread_mutex_unlock -Wl,--wrap=pthread_cond_wait -Wl,--wrap=pthread_cond_timedwait -Wl,--wrap=net_process_exit"
  gcc -rdynamic $WRAP $LW -o "$B/bin/exit_harness_lockcheck" "$B"/obj/*.o "$B/lockcheck.o" -pthread -lm -ldl -lz
  ls -l "$B/bin/exit_harness_lockcheck"
fi
