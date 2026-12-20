#!/usr/bin/env bash
# stage.sh [DEST]: copy this port folder (config, launcher, scripts, src, tests, tools, toolkit-patches) and the
# sandbox script scripts/bakeoff/sbx.sh to a work folder, where the server is built and run.
#
# The scripts write toolkit/, build/, bin/, logs/ and evidence/ next to themselves, and the sandbox hides /home
# and other drives, so they run from a copy inside $CRYSIS_WORK, not from the repository.
# DEST defaults to $CRYSIS_SERVER, else $CRYSIS_BAKE/server, else $CRYSIS_WORK/bakeoff/server (sbx.sh only lets
# a folder inside $CRYSIS_BAKE, default $CRYSIS_WORK/bakeoff, be writable).
# Existing files are overwritten; nothing is deleted (toolkit/, build/, bin/, evidence/ are kept).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/.." && pwd)
W=${CRYSIS_WORK:?set CRYSIS_WORK (see scripts/env.example.sh)}
DEST=${1:-${CRYSIS_SERVER:-${CRYSIS_BAKE:-$W/bakeoff}/server}}
mkdir -p "$DEST"
for d in config launcher scripts src tests tools toolkit-patches; do
  mkdir -p "$DEST/$d"
  cp -r "$HERE/$d/." "$DEST/$d/"
done
cp "$HERE/README.md" "$DEST/"
cp "$REPO/scripts/bakeoff/sbx.sh" "$DEST/sbx.sh"
echo "staged $HERE -> $DEST (and sbx.sh)"
