#!/usr/bin/env bash
# translate.sh: translate the 17 images in build/modules with the toolkit's translator (toolkit/translator/recomp.py)
# and config/server17.py into build/gen.new (full rewrite), then copy only the files that changed into build/gen
# (unchanged files keep their time stamps, so build.py recompiles only what changed).
# Needs about 8.1 GB of memory and 8 to 10 minutes. Log: logs/translate.log. Run inside the sandbox:
#   bash sbx.sh --rw "$PWD" -- bash scripts/translate.sh
set -u
. "$(dirname "$0")/common.sh"
cd "$S"
mkdir -p build/gen build/gen.new
if command -v /usr/bin/time >/dev/null; then TIME=(/usr/bin/time -v); else TIME=(); fi
"${TIME[@]}" python3 "$S/toolkit/translator/recomp.py" "$S/build/modules" "$CFG" "$S/build/gen.new" > "$S/logs/translate.log" 2>&1
rc=$?; echo "translate exit $rc"; [ $rc = 0 ] || exit $rc
n=0
for f in build/gen.new/*; do
  b=$(basename "$f")
  cmp -s "$f" "build/gen/$b" || { cp "$f" "build/gen/$b"; n=$((n + 1)); }
done
echo "changed generated files: $n"
grep -E '^(discovery|generated|imports|register jumps)' logs/translate.log || true
