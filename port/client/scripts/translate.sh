#!/usr/bin/env bash
# translate.sh: translate the 27 images in build/modules with the toolkit's translator (toolkit/translator/recomp.py)
# and src/client27.py into build/gen.new (full rewrite), then copy only the files that changed into build/gen
# (unchanged files keep their time stamps). The work build took 35 min 5 s and about 13 GB of memory on a shared
# machine (for orientation only). Log: logs/translate.log, time and peak memory in logs/translate.time.
# Run alone, inside the sandbox, in the background:
#   nohup bash sbx.sh --rw "$PWD" -- bash scripts/translate.sh > logs/translate.nohup 2>&1 &
set -u
. "$(dirname "$0")/common.sh"
cd "$S"
mkdir -p build/gen build/gen.new
date '+start %F %T' > logs/translate.time
if command -v /usr/bin/time >/dev/null; then TIME=(/usr/bin/time -v); else TIME=(); fi
"${TIME[@]}" python3 "$S/toolkit/translator/recomp.py" "$S/build/modules" "$CFG" "$S/build/gen.new" > "$S/logs/translate.log" 2>&1
rc=$?
date '+end   %F %T' >> logs/translate.time
echo "translate exit $rc" | tee -a logs/translate.time; [ $rc = 0 ] || exit $rc
grep -E 'Elapsed|Maximum resident' logs/translate.log >> logs/translate.time || true
n=0
for f in build/gen.new/*; do
  b=$(basename "$f")
  cmp -s "$f" "build/gen/$b" || { cp "$f" "build/gen/$b"; n=$((n + 1)); }
done
echo "changed generated files: $n"
grep -E '^(discovery|generated|imports|register jumps|exception tables|setjmp|warning)' logs/translate.log || true
