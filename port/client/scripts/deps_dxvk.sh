#!/usr/bin/env bash
# deps_dxvk.sh: DXVK 3.1.1 built natively (libdxvk_d3d9.so.0, DXVK_WSI_DRIVER SDL3) with the toolkit's own
# tools/d3d9/build_dxvk.sh and NONE of its optional DXVK patches (the client uses DXVK as released). Uses the shared
# SDL3 from deps_sdl3.sh. Result: $DEPS/dxvk/install/{include/dxvk, lib/x86_64-linux-gnu/libdxvk_d3d9.so.0}.
# Before (needs the network, so outside the sandbox): a recursive clone of DXVK at v3.1.1 into $DEPS/dxvk/src:
#   git clone --recursive --branch v3.1.1 https://github.com/doitsujin/dxvk "$DEPS/dxvk/src"
#   The work build's checkout: b1a1c99 ("[meta] Release 3.1.1"); submodules include/native/directx 9df86f2,
#   include/spirv 04f10f6, include/vulkan 8864cdc, subprojects/dxbc-spirv bf14419, subprojects/libdisplay-info 275e645.
#   This script checks these six commits (in full below) and stops if any differs.
# Then, inside the sandbox (no network), from the staged client folder (toolkit/ must exist: setup_toolkit.sh):
#   bash sbx.sh --rw "$DEPS" -- env CRYSIS_WORK="$CRYSIS_WORK" CRYSIS_DEPS="$DEPS" bash scripts/deps_dxvk.sh
# Needs git, meson, ninja, gcc/g++, glslang (glslangValidator) and the Vulkan loader's development files.
# The source is first copied without its .git folders to $DEPS/dxvk/build-src (then meson's git describe fails and
# DXVK_VERSION is the project version "3.1.1", as in the work build). On a file system without symbolic links
# (exFAT) meson installs only libdxvk_d3d9.so.0.30101 and build_dxvk.sh's last check fails; the library is then
# copied to the names the links would have had and that check is repeated. The toolkit's script is not changed.
set -u
. "$(dirname "$0")/common.sh"
X=$DEPS/dxvk
L=$X/install/lib/x86_64-linux-gnu
[ -f "$X/src/meson.build" ] || { echo "no DXVK source in $X/src (clone it first, see the header of this script)"; exit 1; }
[ -f "$SDL/lib/libSDL3.so.0" ] || { echo "no $SDL/lib/libSDL3.so.0 (scripts/deps_sdl3.sh first)"; exit 1; }
# The clone must be the work build's commit, and each submodule the commit named in the header; else stop.
# (safe.directory: the sandbox's user may not be the files' owner as git sees it; git only reads here.)
gitc() { git -c safe.directory='*' -C "$@"; }
want_dxvk=b1a1c99ab52b687cf950d62c88bc2fa316b41663
got=$(gitc "$X/src" rev-parse HEAD 2>/dev/null) || { echo "cannot read the commit of $X/src (a git clone is needed)"; exit 1; }
[ "$got" = "$want_dxvk" ] || { echo "DXVK at $got, not at $want_dxvk (v3.1.1): stop"; exit 1; }
while read -r want sub; do
  got=$(gitc "$X/src/$sub" rev-parse HEAD 2>/dev/null) || { echo "submodule $sub missing (clone with --recursive): stop"; exit 1; }
  [ "$got" = "$want" ] || { echo "submodule $sub at $got, not at $want: stop"; exit 1; }
done <<'SUBS'
9df86f2341616ef1888ae59919feaa6d4fad693d include/native/directx
04f10f650d514df88b76d25e83db360142c7b174 include/spirv
8864cdc896bbc2a9b6eb36b3218fc9ef57908d77 include/vulkan
bf14419e5fa7eacb817b7b632f03cb61d61bbad7 subprojects/dxbc-spirv
275e6459c7ab1ddd4b125f28d0440716e4888078 subprojects/libdisplay-info
SUBS
echo "DXVK source: commit $want_dxvk and its 5 submodules as named"
if [ ! -f "$X/build-src/meson.build" ]; then
  mkdir -p "$X/build-src" && tar -C "$X/src" --exclude=.git -cf - . | tar -C "$X/build-src" -xf -
fi
for f in "$L/libdxvk_d3d9.so.0" "$L/libdxvk_d3d9.so"; do
  [ -f "$f" ] && [ ! -L "$f" ] && rm -f "$f"
done
start=$(date +%s)
bash "$S/toolkit/tools/d3d9/build_dxvk.sh" --src "$X/build-src" --sdl3 "$SDL" --prefix "$X/install" --jobs "${JOBS:-8}"
rc=$?
echo "build_dxvk.sh exit $rc after $(( $(date +%s) - start )) s"
if [ $rc != 0 ] && [ -f "$L/libdxvk_d3d9.so.0.30101" ] && [ ! -e "$L/libdxvk_d3d9.so.0" ]; then
  echo "no symbolic links here: copying libdxvk_d3d9.so.0.30101 to libdxvk_d3d9.so.0 and libdxvk_d3d9.so"
  cp "$L/libdxvk_d3d9.so.0.30101" "$L/libdxvk_d3d9.so.0" && cp "$L/libdxvk_d3d9.so.0.30101" "$L/libdxvk_d3d9.so" || exit 1
  lib=$(ls "$X/install"/lib*/libdxvk_d3d9.so.0 "$X/install"/lib/*/libdxvk_d3d9.so.0 2>/dev/null | head -1)
  echo "${lib:-libdxvk_d3d9.so.0 not found} (patches: none)"
  [ -n "$lib" ] && rc=0
fi
exit $rc
