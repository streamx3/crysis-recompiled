# common.sh: sourced by the scripts in this folder. Sets:
#   S     the port folder these scripts belong to (the staged copy, see port/stage.sh); every output goes here:
#         toolkit/, build/modules, build/gen, build/gen.new, build/obj, bin/, logs/, evidence/
#   GAME  the game folder the server reads (contains Bin32 and Game): $SERVER_GAME, else $CRYSIS_WORK/game.
#         Only read, never written.
#   CFG   the build config (config/server17.py)
# No personal defaults: CRYSIS_WORK (or SERVER_GAME) must be set. The sandbox (sbx.sh) passes CRYSIS_WORK through.
S=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
CFG=$S/config/server17.py
if [ -n "${SERVER_GAME:-}" ]; then
  GAME=$SERVER_GAME
elif [ -n "${CRYSIS_WORK:-}" ]; then
  GAME=$CRYSIS_WORK/game
else
  echo "set CRYSIS_WORK (game copy in \$CRYSIS_WORK/game) or SERVER_GAME (see port/README.md)" >&2
  exit 2
fi
mkdir -p "$S/logs"
