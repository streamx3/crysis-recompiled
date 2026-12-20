#!/usr/bin/env bash
# build.sh: the winapi test harness, from scratch: placeholder exe (src/harness/mkexe.py) + Wine's msvcr80.dll
# -> translate with the toolkit's recomp.py -> compile the generated C, the runtime core (runtime/cpu/fpu.c,
# runtime/win32/*.c except win.c), src/winapi (the port's Windows functions) and src/harness
# -> bin/winapi_harness. src/winapi is copied in from ../../src/winapi by tests/run_suites.sh.
# Env: AS (the patched toolkit, default ../../toolkit), DLL (Wine's msvcr80.dll, default
# ../../build/modules/msvcr80.dll), JOBS (default 6), OPT (default -O1), SKIP_TRANSLATE=1. Run inside the sandbox.
set -eu
D=$(cd "$(dirname "$0")" && pwd)
AS=${AS:-$D/../../toolkit}
DLL=${DLL:-$D/../../build/modules/msvcr80.dll}
JOBS=${JOBS:-6}
OPT=${OPT:--O1}
GEN=$D/build/gen
[ -f "$DLL" ] || { echo "Wine's msvcr80.dll not found at $DLL (set DLL)" >&2; exit 1; }
[ -d "$D/src/winapi" ] || cp -r "$D/../../src/winapi" "$D/src/winapi"
mkdir -p "$D/build/game" "$GEN" "$D/build/obj" "$D/bin" "$D/build/logs"
cp "$DLL" "$D/build/game/msvcr80.dll"
if [ "${SKIP_TRANSLATE:-0}" != 1 ]; then
  python3 "$D/src/harness/mkexe.py" "$D/build/game/driver.exe"
  python3 "$D/src/harness/gen_config.py" "$D/build/game/msvcr80.dll" "$D/build/harness_build.py" "$D/src/harness/extra_entries.txt"
  python3 "$AS/translator/recomp.py" "$D/build/game" "$D/build/harness_build.py" "$GEN.new" > "$D/build/logs/translate.log" 2>&1
  for f in "$GEN.new"/*; do b=$(basename "$f"); cmp -s "$f" "$GEN/$b" || cp "$f" "$GEN/$b"; done
  grep -E '^(discovery|generated|imports)' "$D/build/logs/translate.log" || true
fi
CF="-std=gnu11 $OPT -fno-strict-aliasing -frounding-math -w -DCPU_FAST_MEM -I$D/src/harness -I$AS/runtime/win32 -I$AS/runtime/cpu -I$AS/runtime/rewrite -I$GEN"
echo "CFLAGS: $CF"
SRCS="$(ls $GEN.new/*.c | sed "s#$GEN.new#$GEN#") $AS/runtime/cpu/fpu.c $(ls $AS/runtime/win32/*.c | grep -v '/win\.c$') $D/src/winapi/*.c $D/src/harness/*.c"
for f in $SRCS; do echo "$f"; done > "$D/build/obj/srcs.txt"
export CF D GEN
: > "$D/build/logs/compile_fail.txt"; : > "$D/build/logs/compile_err.txt"
xargs -P "$JOBS" -I{} sh -c 'f="{}"; o="$D/build/obj/$(basename "$(dirname "$f")")_$(basename "$f" .c).o";
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ "$GEN/funcs.h" -nt "$o" ] || [ "$D/src/winapi/winapi.h" -nt "$o" ]; then gcc $CF -c "$f" -o "$o" 2>>"$D/build/logs/compile_err.txt" || { echo "FAILED: $f" | tee -a "$D/build/logs/compile_fail.txt"; rm -f "$o"; }; fi' < "$D/build/obj/srcs.txt"
[ -s "$D/build/logs/compile_fail.txt" ] && { echo "compile failures:"; cat "$D/build/logs/compile_fail.txt"; head -50 "$D/build/logs/compile_err.txt"; exit 1; }
WRAP="-Wl,--wrap=tls_thread_init -Wl,--wrap=tls_thread_end -Wl,--wrap=w_KERNEL32_EnterCriticalSection -Wl,--wrap=w_KERNEL32_TryEnterCriticalSection -Wl,--wrap=w_KERNEL32_LeaveCriticalSection"
gcc -rdynamic $WRAP -o "$D/bin/winapi_harness" "$D"/build/obj/*.o -pthread -lm -ldl -lz
ls -l "$D/bin/winapi_harness"
