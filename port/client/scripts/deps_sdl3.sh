#!/usr/bin/env bash
# deps_sdl3.sh: SDL3 3.4.22 as a SHARED library (libSDL3.so.0) for the client and for DXVK's native window layer,
# with SDL's X11, Wayland, KMSDRM, Vulkan, OpenGL, PipeWire, PulseAudio and ALSA backends plus its offscreen, dummy
# and disk drivers. Result: $DEPS/sdl3/install-shared/{include/SDL3, lib/libSDL3.so.0, lib/pkgconfig/sdl3.pc}
# ($DEPS: see common.sh; default $CRYSIS_BAKE/deps).
# Before (needs the network, so outside the sandbox): download SDL's release archive into $DEPS/sdl3/download/:
#   mkdir -p "$DEPS/sdl3/download"
#   curl -fL --proto '=https' -o "$DEPS/sdl3/download/SDL3-3.4.22.tar.gz" \
#        https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
# Then, inside the sandbox (no network):
#   bash sbx.sh --rw "$DEPS" -- env CRYSIS_WORK="$CRYSIS_WORK" CRYSIS_DEPS="$DEPS" bash scripts/deps_sdl3.sh
# Needs cmake, ninja, gcc and the development headers of the backends you want (X11, Wayland, libxkbcommon,
# PipeWire, PulseAudio, ALSA, libdrm/gbm, EGL/GL, Vulkan); a backend whose headers are missing is left out, which
# configure-shared.log shows. The archive is checked against the SHA-256 the work build used.
# The build folder and the install's staging folder are in the sandbox's private /tmp; the installed tree is copied
# with links resolved (cp -L), so the result also works on file systems without symbolic links (exFAT).
# set -e: any failing step (configure, build, install, copy) stops the script with its status.
set -eu
trap 'echo "deps_sdl3.sh: stopped at line $LINENO (status $?); see the logs in ${D:-the deps folder}/build" >&2' ERR
. "$(dirname "$0")/common.sh"
D=$DEPS/sdl3
A=$D/download/SDL3-3.4.22.tar.gz
WANT=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
[ -f "$A" ] || { echo "no $A (download it first, see the header of this script)"; exit 1; }
GOT=$(sha256sum "$A" | cut -d' ' -f1)
[ "$GOT" = "$WANT" ] || { echo "hash mismatch: $GOT"; exit 1; }
mkdir -p "$D/src" "$D/build"
if [ ! -f "$D/src/SDL3-3.4.22/CMakeLists.txt" ]; then
  rc=0; (cd "$D/src" && tar -xzf "$A" 2> "$D/build/tar-errors.txt") || rc=$?
  echo "tar exit $rc ($(wc -l < "$D/build/tar-errors.txt") error lines; on exFAT the archive's links cannot be made)"
  [ -f "$D/src/SDL3-3.4.22/CMakeLists.txt" ] || { echo "unpack failed: no CMakeLists.txt"; exit 1; }
fi
B=/tmp/sdl3-build-shared
STAGE=/tmp/sdl3-stage
P=$D/install-shared
rm -rf "$B" "$STAGE"
cmake -S "$D/src/SDL3-3.4.22" -B "$B" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$P" \
    -DSDL_STATIC=OFF -DSDL_SHARED=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_INSTALL=ON \
    -DSDL_X11=ON -DSDL_WAYLAND=ON -DSDL_KMSDRM=ON -DSDL_VULKAN=ON -DSDL_OPENGL=ON \
    -DSDL_PIPEWIRE=ON -DSDL_PULSEAUDIO=ON -DSDL_ALSA=ON -DSDL_OFFSCREEN=ON -DSDL_DUMMYVIDEO=ON -DSDL_DUMMYAUDIO=ON \
    > "$D/build/configure-shared.log" 2>&1
echo "configure exit $?"
grep -E 'CMake Error|Could NOT|not found' "$D/build/configure-shared.log" | head -8 || true
cmake --build "$B" -j "${JOBS:-8}" > "$D/build/build-shared.log" 2>&1
echo "build exit $?"
DESTDIR=$STAGE cmake --install "$B" > "$D/build/install-shared.log" 2>&1
echo "install exit $?"
rm -rf "$P"; mkdir -p "$P"
cp -rL "$STAGE$P/." "$P/"
echo "copy exit $?"
ls -la "$P/lib/libSDL3.so.0" "$P/include/SDL3/SDL.h"
echo "--- backends compiled in:"
grep -hE '#define SDL_(VIDEO|AUDIO)_DRIVER_[A-Z0-9]+ +1$|#define SDL_VIDEO_VULKAN +1|#define SDL_VIDEO_OPENGL +1' \
     "$B/include-config-release/build_config/SDL_build_config.h" | cut -c1-110
cp "$B/include-config-release/build_config/SDL_build_config.h" "$D/build/SDL_build_config-shared.h"
