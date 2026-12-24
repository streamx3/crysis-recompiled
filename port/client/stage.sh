#!/usr/bin/env bash
# stage.sh [DEST]: copy what the native client build needs to a work folder, where it is built and run:
#   port/client/{scripts,src,inputs,tests} and port/CLIENT.md  -> DEST/
#   port/toolkit-patches                                      -> DEST/toolkit-patches (series-client and the diffs)
#   port/launcher/apply_patches_client.py, patches-6156-x86-client.tsv -> DEST/launcher
#   port/src (the server's host code; the guest tests build against it) -> DEST/server-src
#   scripts/bakeoff/sbx.sh                                    -> DEST/sbx.sh
# The scripts write toolkit/, build/, bin/, logs/ and evidence/ next to themselves, and the sandbox hides /home
# and other drives, so they run from a copy inside $CRYSIS_WORK, not from the repository.
# DEST defaults to $CRYSIS_CLIENT, else $CRYSIS_BAKE/client, else $CRYSIS_WORK/bakeoff/client (sbx.sh only lets
# a folder inside $CRYSIS_BAKE, default $CRYSIS_WORK/bakeoff, be writable).
# Existing files are overwritten; nothing is deleted (toolkit/, build/, bin/, evidence/ are kept).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
PORT=$(cd "$HERE/.." && pwd)
REPO=$(cd "$PORT/.." && pwd)
W=${CRYSIS_WORK:?set CRYSIS_WORK (see scripts/env.example.sh)}
DEST=${1:-${CRYSIS_CLIENT:-${CRYSIS_BAKE:-$W/bakeoff}/client}}
mkdir -p "$DEST"
for d in scripts src inputs tests; do
  mkdir -p "$DEST/$d"
  cp -r "$HERE/$d/." "$DEST/$d/"
done
mkdir -p "$DEST/toolkit-patches" "$DEST/launcher" "$DEST/server-src"
cp -r "$PORT/toolkit-patches/." "$DEST/toolkit-patches/"
cp "$PORT/launcher/apply_patches_client.py" "$PORT/launcher/patches-6156-x86-client.tsv" "$DEST/launcher/"
cp -r "$PORT/src/." "$DEST/server-src/"
cp "$PORT/CLIENT.md" "$DEST/"
cp "$REPO/scripts/bakeoff/sbx.sh" "$DEST/sbx.sh"
echo "staged $HERE -> $DEST (with toolkit-patches, launcher, server-src and sbx.sh)"
