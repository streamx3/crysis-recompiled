#!/usr/bin/env bash
# diag_build.sh (after build.sh): bin/ijl_harness_diag, the same program with the generated C compiled
# -finstrument-functions and src/diag/funcenter.c, to list which translated functions ran
# (written to $IJLH_FUNCLOG at exit). Run through the sandbox: bash "$CRYSIS_BAKE/sbx.sh" -- bash diag_build.sh
# Needs: ANTISTATIC (the toolkit checkout).
set -eu
D=$(cd "$(dirname "$0")" && pwd)
AS=${ANTISTATIC:?set ANTISTATIC to the AntiStatic-Recomp-Toolkit checkout (inside CRYSIS_WORK)}
CF="-std=gnu11 -O1 -fno-strict-aliasing -frounding-math -w -DCPU_FAST_MEM -I$D/src/port -I$AS/runtime/win32 -I$AS/runtime/cpu -I$AS/runtime/rewrite -I$D/gen"
mkdir -p "$D/obj_diag"
ls $D/gen/*.c | xargs -P 6 -I{} sh -c "gcc $CF -finstrument-functions -c {} -o $D/obj_diag/gen_\$(basename {} .c).o"
gcc -O1 -c "$D/src/diag/funcenter.c" -o "$D/obj_diag/funcenter.o"
gcc -rdynamic -o "$D/bin/ijl_harness_diag" "$D"/obj_diag/*.o $(ls "$D"/obj/*.o | grep -v '/gen_') -pthread -lm -ldl -lz
