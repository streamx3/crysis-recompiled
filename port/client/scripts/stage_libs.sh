#!/usr/bin/env bash
# stage_libs.sh: copy DXVK's and SDL3's shared libraries beside the program (bin/lib; the program's RUNPATH is
# $ORIGIN/lib). Plain copies, so the folder also works on file systems without symbolic links (exFAT).
set -eu
. "$(dirname "$0")/common.sh"
mkdir -p "$S/bin/lib"
cp "$DXVK/lib/x86_64-linux-gnu/libdxvk_d3d9.so.0" "$SDL/lib/libSDL3.so.0" "$S/bin/lib/"
sha256sum "$S/bin/lib/"*
