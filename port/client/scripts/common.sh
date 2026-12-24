# common.sh: sourced by the client's scripts. Sets:
#   S      the staged client folder these scripts belong to (port/client/stage.sh); every output goes here:
#          toolkit/, build/modules, build/gen, build/gen.new, build/obj, build/d3d9gen, bin/ (bin/lib), logs/,
#          evidence/
#   GAME   the game folder the client reads (contains Bin32 and Game): $CLIENT_GAME, else $CRYSIS_WORK/game.
#          Only read, never written (the runner refuses to start when it is writable from inside the sandbox).
#   CFG    the build config (src/client27.py)
#   DEPS   the dependency folder (SDL3 and DXVK built by deps_sdl3.sh and deps_dxvk.sh): $CRYSIS_DEPS, else
#          $CRYSIS_BAKE/deps, else $CRYSIS_WORK/bakeoff/deps
#   SDL    $DEPS/sdl3/install-shared (include/SDL3, lib/libSDL3.so.0)
#   DXVK   $DEPS/dxvk/install (include/dxvk, lib/x86_64-linux-gnu/libdxvk_d3d9.so.0)
# No personal defaults: CRYSIS_WORK (or CLIENT_GAME) must be set. The sandbox (sbx.sh) passes CRYSIS_WORK and
# CRYSIS_BAKE through; pass the others with env.
S=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
CFG=$S/src/client27.py
if [ -n "${CLIENT_GAME:-}" ]; then
  GAME=$CLIENT_GAME
elif [ -n "${CRYSIS_WORK:-}" ]; then
  GAME=$CRYSIS_WORK/game
else
  echo "set CRYSIS_WORK (game copy in \$CRYSIS_WORK/game) or CLIENT_GAME (see port/CLIENT.md)" >&2
  exit 2
fi
DEPS=${CRYSIS_DEPS:-${CRYSIS_BAKE:-$CRYSIS_WORK/bakeoff}/deps}
SDL=$DEPS/sdl3/install-shared
DXVK=$DEPS/dxvk/install
mkdir -p "$S/logs" 2>/dev/null || true   # (read-only when a deps script runs with --rw "$DEPS")
