#!/usr/bin/env bash
# apply_series.sh: apply every diff listed in 'series' (this folder) to a copy of the AntiStatic Recomp Toolkit
# at commit d25ba47b3aed5440857643c29218168aae4fb567.
#
# usage:
#   apply_series.sh --export CHECKOUT DIR   (recommended) write 'git archive d25ba47' of the checkout CHECKOUT
#                                           into DIR (new or empty), then apply the diffs there; CHECKOUT is
#                                           only read
#   apply_series.sh DIR                     DIR is an export of that commit (no .git); patched in place
#   apply_series.sh --in-place CHECKOUT     patch a clean git checkout at that commit in place (it is then no
#                                           longer pristine; refused without --in-place)
#
# Checks before anything is changed:
#   - a git checkout must have HEAD at the pinned commit and no local changes;
#   - every file the diffs touch must have the SHA-256 it has at the pinned commit (pristine.sha256), so a
#     tree that is already patched, or a different version, is refused.
# Every diff must apply exactly (patch -p1, no fuzz). The script stops at the first diff that does not apply
# and names it; the tree is then partly patched and should be thrown away.
# Needs: bash, git (for a checkout or --export), tar, patch, sha256sum.
set -euo pipefail
COMMIT=d25ba47b3aed5440857643c29218168aae4fb567
HERE=$(cd "$(dirname "$0")" && pwd)
die() { echo "apply_series: $*" >&2; exit 1; }

if [ "${1:-}" = --export ]; then
  [ $# -eq 3 ] || die "usage: apply_series.sh --export CHECKOUT DIR"
  SRC=$2; DIR=$3
  git -C "$SRC" cat-file -e "$COMMIT^{commit}" 2>/dev/null || die "$SRC has no commit $COMMIT"
  mkdir -p "$DIR"
  [ -z "$(ls -A "$DIR")" ] || die "$DIR is not empty"
  git -C "$SRC" archive "$COMMIT" | tar -x -C "$DIR"
  echo "exported $COMMIT from $SRC to $DIR"
else
  INPLACE=0
  if [ "${1:-}" = --in-place ]; then INPLACE=1; shift; fi
  [ $# -eq 1 ] || die "usage: apply_series.sh --export CHECKOUT DIR | apply_series.sh DIR | apply_series.sh --in-place CHECKOUT"
  DIR=$1
  [ -d "$DIR" ] || die "$DIR is not a folder"
  if [ -e "$DIR/.git" ]; then
    [ $INPLACE = 1 ] || die "$DIR is a git checkout: use --export CHECKOUT NEWDIR, or --in-place to patch the checkout itself"
    head=$(git -C "$DIR" rev-parse HEAD) || die "cannot read HEAD of $DIR"
    [ "$head" = "$COMMIT" ] || die "$DIR is at $head, not at $COMMIT"
    [ -z "$(git -C "$DIR" status --porcelain)" ] || die "$DIR has local changes (git status is not empty)"
    echo "git checkout at $COMMIT, clean"
  fi
fi

DIR=$(cd "$DIR" && pwd)
(cd "$DIR" && sha256sum --quiet -c "$HERE/pristine.sha256") \
  || die "files in $DIR differ from commit $COMMIT (already patched, or another version): nothing applied"
echo "pristine check: $(grep -c . "$HERE/pristine.sha256") files match commit $COMMIT"

n=0
while read -r path rest; do
  case $path in ''|'#'*) continue;; esac
  p=$HERE/$path
  [ -f "$p" ] || die "listed in series but missing: $path"
  if ! out=$(cd "$DIR" && patch -p1 -F0 --forward --batch --no-backup-if-mismatch --reject-file=- < "$p" 2>&1); then
    echo "$out" >&2
    die "FAILED: $path does not apply (tree in $DIR is now partly patched; start again from a fresh copy)"
  fi
  n=$((n + 1))
  echo "applied $path"
done < "$HERE/series"
echo "all $n diffs applied to $DIR"
