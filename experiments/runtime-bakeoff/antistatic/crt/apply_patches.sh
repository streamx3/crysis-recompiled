#!/usr/bin/env bash
# apply_patches.sh: makes src/translator_patched/{codegen,simd}.py = the toolkit's translator/codegen.py and
# translator/simd.py with patches/translator_{codegen,simd}.py.diff applied (fisttp m16/m32/m64 and
# movddup, SSE3 forms used by Wine's mingw-built msvcr80.dll). The toolkit checkout itself is not changed;
# src/recomp_patched.py loads these copies ahead of the toolkit's own modules.
# Needs: ANTISTATIC (AntiStatic-Recomp-Toolkit checkout at commit d25ba47b3aed5440857643c29218168aae4fb567),
# patch(1).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
AS=${ANTISTATIC:?set ANTISTATIC to the AntiStatic-Recomp-Toolkit checkout}
OUT=$D/src/translator_patched
mkdir -p "$OUT"
for m in codegen simd; do
  cp "$AS/translator/$m.py" "$OUT/$m.py"
  patch --quiet --forward --no-backup-if-mismatch "$OUT/$m.py" < "$D/patches/translator_$m.py.diff"
  echo "patched $OUT/$m.py"
done
if command -v git >/dev/null && [ -d "$AS/.git" ]; then
  echo "toolkit commit: $(git -C "$AS" rev-parse HEAD) (the bake-off used d25ba47b3aed5440857643c29218168aae4fb567)"
fi
