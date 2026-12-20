#!/usr/bin/env bash
# build.sh - lifted msvcr80.dll (Wine build) C + pcrecomp win32hle runtime (headless, based memory)
# + our host harness and shims -> build/crt_host (a 64-bit Linux program).
# Adapted from ../ijl/build.sh (the ijl15 trial).
#
# Run it through the sandbox:  bash "$CRYSIS_BAKE/sbx.sh" -- bash build.sh
# Environment (all optional):
#   CRYSIS_WORK   the work folder (default: three levels above this script)
#   PCRECOMP      the pcrecomp checkout (default: $CRYSIS_WORK/tools/pcrecomp)
#   CRT_GEN       the lifted msvcr80 gen/ folder (default: ./lift_p/gen, written by lift_patched.sh with the
#                 patched lifter copies; ./lift/gen is the unpatched lift from lift.sh)
#   GEN_OPT       flags for generated C (default: -O0, pcrecomp's cmake/pcrecomp_gen.cmake)
#   RT_OPT        flags for the runtime and host (default: -O1, win32hle/build_selftests.sh)
#   JOBS          parallel compiles (default 6)
#   BUILD         output folder (default: ./build)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
CRYSIS_WORK=${CRYSIS_WORK:-$(cd "$HERE/../../.." && pwd)}
PCRECOMP=${PCRECOMP:-$CRYSIS_WORK/tools/pcrecomp}
CRT_GEN=${CRT_GEN:-$HERE/lift_p/gen}
GEN_OPT=${GEN_OPT:--O0}
RT_OPT=${RT_OPT:--O1}
JOBS=${JOBS:-6}
BUILD=${BUILD:-$HERE/build}
CC=${CC:-gcc}
MEMBASE=-DRECOMP_MEM_BASE=0x100000000000ull   # based mode, fixed block (never RECOMP_FLAT_MEMORY)

RT=$PCRECOMP/runtime/win32hle
R32=$PCRECOMP/runtime/recomp32
mkdir -p "$BUILD/gen" "$BUILD/obj/gen" "$BUILD/obj/rt" "$BUILD/obj/host"
echo "[build] pcrecomp=$PCRECOMP gen=$CRT_GEN GEN_OPT=$GEN_OPT RT_OPT=$RT_OPT"

# 1. lifted C: copy, with the silent UNIMPLEMENTED markers turned into hit counters
python3 "$HERE/src/instrument_unimpl.py" "$CRT_GEN" "$BUILD/gen"

# 2. compile in parallel (at most $JOBS at once)
GEN_FLAGS="-m64 $GEN_OPT -w -fwrapv $MEMBASE -I$BUILD/gen -I$R32"
RT_FLAGS="-m64 $RT_OPT -g -w -D_GNU_SOURCE $MEMBASE -I$R32 -I$RT"
# runtime: every win32hle .c except the selftests, host.c and the four SDL files
RT_SRCS=()
for c in "$RT"/*.c; do
  b=$(basename "$c")
  case $b in
    *_selftest.c|host.c|dsound.c|gdidc.c|screen.c|present.c) continue ;;
  esac
  RT_SRCS+=("$c")
done
jobs_list=()
for c in "$BUILD"/gen/recomp_0*.c "$BUILD/gen/recomp_dispatch.c"; do
  jobs_list+=("gen|$c")
done
for c in "${RT_SRCS[@]}"; do jobs_list+=("rt|$c"); done
for c in "$HERE"/src/*.c; do jobs_list+=("host|$c"); done

compile_one() {
  kind=${1%%|*}; src=${1#*|}; b=$(basename "$src" .c)
  case $kind in
    gen)  flags=$GEN_FLAGS ;;
    rt)   flags=$RT_FLAGS ;;
    host) flags="$RT_FLAGS -Wall -Wno-unused-function" ;;
  esac
  o=$BUILD/obj/$kind/$b.o
  if [ -f "$o" ] && [ "$o" -nt "$src" ] && [ "$o" -nt "$HERE/build.sh" ] && [ "$kind" != host ]; then return 0; fi
  t0=$(date +%s.%N)
  # shellcheck disable=SC2086
  if ! $CC $flags -c "$src" -o "$o.tmp" 2> "$BUILD/obj/$kind/$b.err"; then
    echo "[build] FAIL $kind $b"; cat "$BUILD/obj/$kind/$b.err"; return 1
  fi
  mv "$o.tmp" "$o"
  printf '[build] %-5s %-28s %6.1fs\n' "$kind" "$b" "$(awk -v a="$t0" -v b="$(date +%s.%N)" 'BEGIN{print b-a}')"
}
export -f compile_one
export GEN_FLAGS RT_FLAGS BUILD HERE CC
printf '%s\n' "${jobs_list[@]}" | xargs -P "$JOBS" -I{} bash -c 'compile_one "$@"' _ {}

# 3. link
# shellcheck disable=SC2046
OBJS=()
for c in "$BUILD"/gen/recomp_0*.c "$BUILD/gen/recomp_dispatch.c"; do OBJS+=("$BUILD/obj/gen/$(basename "$c" .c).o"); done
for c in "${RT_SRCS[@]}" "$HERE"/src/*.c; do
  case $c in "$HERE"/src/*) k=host ;; *) k=rt ;; esac
  OBJS+=("$BUILD/obj/$k/$(basename "$c" .c).o")
done
$CC -m64 -o "$BUILD/crt_host" "${OBJS[@]}" -lpthread -lm
echo "[build] linked $BUILD/crt_host"
echo "[build] generated C flags: $GEN_FLAGS"
echo "[build] runtime/host flags: $RT_FLAGS"
