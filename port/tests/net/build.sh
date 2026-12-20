#!/usr/bin/env bash
# build.sh: the network test harness, from scratch: placeholder exe (src/harness/mkexe.py) + build config
# (src/harness/gen_config.py) -> translate with the toolkit's recomp.py -> compile the generated C, the runtime
# core (runtime/cpu/fpu.c, runtime/win32/*.c except win.c), src/net and src/harness -> build/bin/net_harness.
# src/net is the port's socket layer (tests/run_suites.sh copies it in from ../../src/net).
# Env: AS (the patched toolkit, default ../../toolkit), OPT (default -O1), JOBS (default 6), OUT (build folder,
# default ./build), NET_REAL_DNS=1 (host resolver for names other than numeric/localhost/own name; off by
# default). Run inside the sandbox.
set -eu
D=$(cd "$(dirname "$0")" && pwd)
AS=${AS:-$D/../../toolkit}
JOBS=${JOBS:-6}
OPT=${OPT:--O1}
B=${OUT:-$D/build}
[ -d "$D/src/net" ] || cp -r "$D/../../src/net" "$D/src/net"
mkdir -p "$B/game" "$B/gen" "$B/obj" "$B/bin" "$B/logs"
python3 "$D/src/harness/mkexe.py" "$B/game/driver.exe"
python3 "$D/src/harness/gen_config.py" "$B/game" "$B/net_build.py"
python3 "$AS/translator/recomp.py" "$B/game" "$B/net_build.py" "$B/gen" > "$B/logs/translate.log" 2>&1
grep -E '^(discovery|generated|imports)' "$B/logs/translate.log"
DNS=""
[ "${NET_REAL_DNS:-0}" = 1 ] && DNS="-DNET_REAL_DNS=1"
CF="-std=gnu11 $OPT -fno-strict-aliasing -frounding-math -w -DCPU_FAST_MEM $DNS -I$D/src/harness -I$D/src/net -I$AS/runtime/win32 -I$AS/runtime/cpu -I$AS/runtime/rewrite -I$B/gen"
echo "CFLAGS: $CF"
{ ls "$B"/gen/*.c; echo "$AS/runtime/cpu/fpu.c"; ls "$AS"/runtime/win32/*.c | grep -v '/win\.c$'; ls "$D"/src/net/*.c "$D"/src/harness/*.c; } > "$B/obj/srcs.txt"
export CF B
: > "$B/logs/compile_fail.txt"
: > "$B/logs/compile_err.txt"
xargs -P "$JOBS" -I{} sh -c 'f="{}"; o="$B/obj/$(basename "$(dirname "$f")")_$(basename "$f" .c).o";
  gcc $CF -c "$f" -o "$o" 2>>"$B/logs/compile_err.txt" || { echo "FAILED: $f" | tee -a "$B/logs/compile_fail.txt"; rm -f "$o"; }' < "$B/obj/srcs.txt"
[ -s "$B/logs/compile_fail.txt" ] && { echo "compile failures:"; cat "$B/logs/compile_fail.txt"; tail -30 "$B/logs/compile_err.txt"; exit 1; }
# warnings of our own sources (the runtime is compiled with -w as the toolkit does)
for f in "$D"/src/net/*.c; do gcc ${CF/-w /} -Wall -Wextra -Wno-unused-parameter -fsyntax-only "$f" 2>&1 | grep -E 'warning|error' || true; done > "$B/logs/net_warnings.txt"
WRAP="-Wl,--wrap=w_KERNEL32_CloseHandle -Wl,--wrap=w_KERNEL32_CancelIo -Wl,--wrap=w_KERNEL32_GetOverlappedResult -Wl,--wrap=w_KERNEL32_DeviceIoControl"
gcc -rdynamic $WRAP -o "$B/bin/net_harness" "$B"/obj/*.o -pthread -lm -ldl -lz
ls -l "$B/bin/net_harness"
echo "own-source warnings: $(wc -l < "$B/logs/net_warnings.txt") (build/logs/net_warnings.txt)"
