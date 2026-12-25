#!/bin/bash
# build-linux.sh: builds the graphics probe on Linux x86-64 (the reference machine).
#
#   DXVK_PREFIX=<DXVK native install> SDL3_PREFIX=<SDL3 install> [VK_INCLUDE=<dir with vulkan/vulkan_core.h>] \
#   [BUILD=<output folder>] bash scripts/mac/gfx/build-linux.sh
#
# DXVK_PREFIX: holds include/dxvk/d3d9.h and lib*/libdxvk_d3d9.so.0 (DXVK 3.1.1 native, built as the client's
#   port/CLIENT.md says). SDL3_PREFIX: holds include/SDL3/SDL.h and lib*/libSDL3.so (shared SDL3 3.4.22).
# VK_INCLUDE: plain Vulkan headers; default: DXVK's own copy (include/vulkan/include in the DXVK source, named by
#   DXVK_SRC) or /usr/include. The Mac build uses the same DXVK copy, so both read the same header version.
# BUILD: default build/mac-gfx under the repository. Nothing is written anywhere else.
# Needs: cc and c++ (gcc or clang), python3.
set -u
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
BUILD=${BUILD:-$root/build/mac-gfx}
mkdir -p "$BUILD" || exit 1
: "${DXVK_PREFIX:?set DXVK_PREFIX}" "${SDL3_PREFIX:?set SDL3_PREFIX}"
if [ -z "${VK_INCLUDE:-}" ]; then
    if [ -n "${DXVK_SRC:-}" ] && [ -f "$DXVK_SRC/include/vulkan/include/vulkan/vulkan_core.h" ]; then
        VK_INCLUDE=$DXVK_SRC/include/vulkan/include
    else
        VK_INCLUDE=/usr/include
    fi
fi
CC=${CC:-cc}
CXX=${CXX:-c++}
fail=0
log() { printf '%s\n' "$*"; }
log "build-linux: BUILD=$BUILD VK_INCLUDE=$VK_INCLUDE"
grep -m1 "define VK_HEADER_VERSION " "$VK_INCLUDE/vulkan/vulkan_core.h"
python3 -I "$here/genvk.py" "$VK_INCLUDE" "$BUILD/vkcaps_gen.h" || fail=1
W="-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers"
$CC -std=gnu11 -O1 -g $W -o "$BUILD/vkcaps" "$here/vkcaps.c" -I"$VK_INCLUDE" -I"$BUILD" -ldl || { log "FAIL vkcaps"; fail=1; }
sdl_lib=$(ls -d "$SDL3_PREFIX"/lib* 2>/dev/null | head -1)
$CC -std=gnu11 -O1 -g $W -DVKCAPS_SDL3 -o "$BUILD/vkcaps-sdl" "$here/vkcaps.c" -I"$VK_INCLUDE" -I"$BUILD" \
    -I"$SDL3_PREFIX/include" -L"$sdl_lib" -lSDL3 -lpthread -ldl -Wl,-rpath,"$sdl_lib" || { log "FAIL vkcaps-sdl"; fail=1; }
dxvk_lib=$(ls "$DXVK_PREFIX"/lib*/libdxvk_d3d9.so.0 "$DXVK_PREFIX"/lib/*/libdxvk_d3d9.so.0 2>/dev/null | head -1)
[ -n "$dxvk_lib" ] || { log "FAIL no libdxvk_d3d9.so.0 under $DXVK_PREFIX"; exit 1; }
$CXX -std=c++17 -O1 -g $W -o "$BUILD/d3d9probe" "$here/d3d9probe.cpp" -I"$DXVK_PREFIX/include/dxvk" -I"$SDL3_PREFIX/include" \
    "$dxvk_lib" -L"$sdl_lib" -lSDL3 -ldl -Wl,-rpath,"$(dirname "$dxvk_lib")" -Wl,-rpath,"$sdl_lib" || { log "FAIL d3d9probe"; fail=1; }
# the game's process shape (lrhost.c): a stub that reserves the low 2 GB first, the probe as a shared library
$CC -std=gnu11 -O1 -g $W -o "$BUILD/vkcaps-lr" "$here/lrhost.c" -ldl || { log "FAIL lrhost (vkcaps-lr)"; fail=1; }
cp "$BUILD/vkcaps-lr" "$BUILD/d3d9probe-lr" 2>/dev/null
$CC -std=gnu11 -O1 -g $W -shared -fPIC -DLR_DYLIB -o "$BUILD/vkcaps-lr.so" "$here/vkcaps.c" -I"$VK_INCLUDE" -I"$BUILD" -ldl || { log "FAIL vkcaps-lr.so"; fail=1; }
$CXX -std=c++17 -O1 -g $W -shared -fPIC -DLR_DYLIB -o "$BUILD/d3d9probe-lr.so" "$here/d3d9probe.cpp" -I"$DXVK_PREFIX/include/dxvk" -I"$SDL3_PREFIX/include" \
    "$dxvk_lib" -L"$sdl_lib" -lSDL3 -ldl -Wl,-rpath,"$(dirname "$dxvk_lib")" -Wl,-rpath,"$sdl_lib" || { log "FAIL d3d9probe-lr.so"; fail=1; }
ls -l "$BUILD"/vkcaps "$BUILD"/vkcaps-sdl "$BUILD"/d3d9probe "$BUILD"/vkcaps-lr "$BUILD"/vkcaps-lr.so "$BUILD"/d3d9probe-lr "$BUILD"/d3d9probe-lr.so 2>&1
exit $fail
