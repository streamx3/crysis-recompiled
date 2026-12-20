#!/usr/bin/env bash
# apply_patches.sh: makes src/lift/patched/{lift32,lift32_sse}.py = pcrecomp's tools/lift/lift32.py and
# tools/lift/lift32_sse.py with patches/*.diff applied (fisttp m16/m32/m64 and movddup, SSE3 forms used by
# Wine's mingw-built msvcr80.dll). The pcrecomp checkout itself is not changed: lift_patched.sh puts
# src/lift/patched first on the lifter's module path (LIFT_OVERRIDE, read by
# scripts/lift/pcrecomp32/lift_driver.py).
# Needs: PCRECOMP (checkout at commit 5c61db4c98cded9c79acb5ff98dea9b907527f4b), patch(1).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
P=${PCRECOMP:?set PCRECOMP to the pcrecomp checkout}
OUT=$D/src/lift/patched
mkdir -p "$OUT"
for m in lift32 lift32_sse; do
  cp "$P/tools/lift/$m.py" "$OUT/$m.py"
  patch --quiet --forward --no-backup-if-mismatch "$OUT/$m.py" < "$D/patches/$m.py.diff"
  echo "patched $OUT/$m.py"
done
if command -v git >/dev/null && [ -d "$P/.git" ]; then
  echo "pcrecomp commit: $(git -C "$P" rev-parse HEAD) (the bake-off used 5c61db4c98cded9c79acb5ff98dea9b907527f4b)"
fi
