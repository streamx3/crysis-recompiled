#!/usr/bin/env bash
# build.sh: placeholder exe + build config -> translate msvcr80.dll (AntiStatic recomp.py) -> compile
# generated C + runtime core (runtime/cpu/fpu.c, runtime/win32/*.c except win.c) + src/port -> bin/crt_harness.
# Run from a copy of this folder under $CRYSIS_BAKE (see ../../README.md):
#   bash apply_patches.sh            (once, outside the sandbox or inside: makes src/translator_patched/)
#   bash "$CRYSIS_BAKE/sbx.sh" -- bash build.sh
# Needs: ANTISTATIC (toolkit checkout, commit d25ba47), CRYSIS_WORK, Wine's 32-bit msvcr80.dll from your
#   own Proton install at $WINE_MSVCR80 (default $CRYSIS_BAKE/crt-wine/msvcr80.dll), python3 with capstone
#   and pefile, gcc, zlib headers.
# Env: OPT (default -O1, the toolkit's stubgame flag), JOBS (default 6), SKIP_TRANSLATE=1 to reuse gen/,
#      UNPATCHED=1 to translate with the toolkit's translator as shipped (no fisttp/movddup patch).
# Pass env inside the sandbox: sbx.sh -- env OPT=-O2 bash build.sh (sbx.sh clears the environment).
# Objects are rebuilt only when their source is newer; generated files that did not change keep their
# timestamps (copied from gen.new/ only when different).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
AS=${ANTISTATIC:?set ANTISTATIC to the AntiStatic-Recomp-Toolkit checkout (inside CRYSIS_WORK)}
W=${CRYSIS_WORK:?set CRYSIS_WORK (see scripts/env.example.sh)}
B=${CRYSIS_BAKE:-$W/bakeoff}
DLL=${WINE_MSVCR80:-$B/crt-wine/msvcr80.dll}
JOBS=${JOBS:-6}
OPT=${OPT:--O1}
GEN=$D/gen
[ -f "$D/game/msvcr80.dll" ] || [ -f "$DLL" ] || { echo "no msvcr80.dll at $DLL (set WINE_MSVCR80, see ../../README.md)" >&2; exit 1; }
if [ "${UNPATCHED:-0}" != 1 ] && [ ! -f "$D/src/translator_patched/codegen.py" ]; then
  echo "src/translator_patched/ is missing: run apply_patches.sh first (or set UNPATCHED=1)" >&2; exit 1
fi
mkdir -p "$D/game" "$GEN" "$D/obj" "$D/bin" "$D/logs"
[ -f "$D/game/msvcr80.dll" ] || cp "$DLL" "$D/game/msvcr80.dll"
if [ "${SKIP_TRANSLATE:-0}" != 1 ]; then
  python3 "$D/src/mkexe.py" "$D/game/driver.exe"
  python3 "$D/src/gen_config.py" "$D/game/msvcr80.dll" "$D/src/crt_build.py" "$D/src/extra_entries.txt"
  if [ "${UNPATCHED:-0}" = 1 ]; then   # the toolkit's translator exactly as shipped
    python3 "$AS/translator/recomp.py" "$D/game" "$D/src/crt_build.py" "$GEN.new" > "$D/logs/translate.log" 2>&1
  else                                 # with patches/translator_{codegen,simd}.py.diff (fisttp, movddup)
    python3 "$D/src/recomp_patched.py" "$AS/translator" "$D/game" "$D/src/crt_build.py" "$GEN.new" > "$D/logs/translate.log" 2>&1
  fi
  # keep unchanged generated files' timestamps so only changed files recompile
  for f in "$GEN.new"/*; do b=$(basename "$f"); cmp -s "$f" "$GEN/$b" || cp "$f" "$GEN/$b"; done
  grep -E '^(discovery|generated|imports)' "$D/logs/translate.log"
fi
CF="-std=gnu11 $OPT -fno-strict-aliasing -frounding-math -w -DCPU_FAST_MEM -I$D/src/port -I$AS/runtime/win32 -I$AS/runtime/cpu -I$AS/runtime/rewrite -I$GEN"
echo "CFLAGS: $CF"
SRCS="$(ls $GEN.new/*.c | sed "s#$GEN.new#$GEN#") $AS/runtime/cpu/fpu.c $(ls $AS/runtime/win32/*.c | grep -v '/win\.c$') $D/src/port/*.c"
for f in $SRCS; do echo "$f"; done > "$D/obj/srcs.txt"
export CF D GEN
: > "$D/logs/compile_fail.txt"
xargs -P "$JOBS" -I{} sh -c 'f="{}"; o="$D/obj/$(basename "$(dirname "$f")")_$(basename "$f" .c).o"; 
  if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ "$GEN/funcs.h" -nt "$o" ]; then gcc $CF -c "$f" -o "$o" 2>>"$D/logs/compile_err.txt" || { echo "FAILED: $f" | tee -a "$D/logs/compile_fail.txt"; rm -f "$o"; }; fi' < "$D/obj/srcs.txt"
[ -s "$D/logs/compile_fail.txt" ] && { echo "compile failures:"; cat "$D/logs/compile_fail.txt"; exit 1; }
gcc -rdynamic -Wl,--wrap=tls_thread_init -Wl,--wrap=w_KERNEL32_EnterCriticalSection -Wl,--wrap=w_KERNEL32_TryEnterCriticalSection -Wl,--wrap=w_KERNEL32_LeaveCriticalSection -o "$D/bin/crt_harness" "$D"/obj/*.o -pthread -lm -ldl -lz
ls -l "$D/bin/crt_harness"
