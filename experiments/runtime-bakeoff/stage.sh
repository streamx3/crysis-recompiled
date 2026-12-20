#!/usr/bin/env bash
# stage.sh [antistatic/ijl|antistatic/crt|pcrecomp/ijl|pcrecomp/crt|all]
# Copies trial folders from this repository into the bake-off folder ($CRYSIS_BAKE, default
# $CRYSIS_WORK/bakeoff), where they are built and run: the sandbox (scripts/bakeoff/sbx.sh) hides /home,
# so the scripts cannot run from a checkout there, and they write gen/, obj/, bin/ and logs next to
# themselves. Also copies sbx.sh and sbx-selftest.sh to $CRYSIS_BAKE/, and for pcrecomp/crt the lift
# driver and census from scripts/lift/pcrecomp32/ to src/lift/. For the two crt trials it runs
# apply_patches.sh when ANTISTATIC / PCRECOMP is set.
# Existing files in the destination are overwritten; nothing is deleted.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
W=${CRYSIS_WORK:?set CRYSIS_WORK (see scripts/env.example.sh)}
B=${CRYSIS_BAKE:-$W/bakeoff}
what=${1:-all}
[ "$what" = all ] && what="antistatic/ijl antistatic/crt pcrecomp/ijl pcrecomp/crt"
mkdir -p "$B/shared"
cp "$REPO/scripts/bakeoff/sbx.sh" "$REPO/scripts/bakeoff/sbx-selftest.sh" "$B/"
for t in $what; do
  case $t in antistatic/ijl|antistatic/crt|pcrecomp/ijl|pcrecomp/crt) ;; *) echo "unknown trial: $t" >&2; exit 2;; esac
  mkdir -p "$B/$t"
  cp -r "$HERE/$t/." "$B/$t/"
  echo "staged $t -> $B/$t"
  case $t in
    pcrecomp/crt)
      mkdir -p "$B/$t/src/lift"
      cp "$REPO/scripts/lift/pcrecomp32/lift_driver.py" "$REPO/scripts/lift/pcrecomp32/census.py" "$B/$t/src/lift/"
      if [ -n "${PCRECOMP:-}" ]; then bash "$B/$t/apply_patches.sh"; else echo "  PCRECOMP not set: run $B/$t/apply_patches.sh later"; fi ;;
    antistatic/crt)
      if [ -n "${ANTISTATIC:-}" ]; then bash "$B/$t/apply_patches.sh"; else echo "  ANTISTATIC not set: run $B/$t/apply_patches.sh later"; fi ;;
  esac
done
