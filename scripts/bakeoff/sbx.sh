#!/usr/bin/env bash
# sbx.sh [--rw <dir>] [--gpu] -- <command...>
# Runs a command in a bubblewrap sandbox, as used for the runtime bake-off
# (docs/experiments/2026-12-runtime-bakeoff.md):
#   - no network (own network namespace: loopback only, isolated from the host)
#   - own PID/IPC/UTS namespaces, new session, dies with the parent
#   - the file system is read-only; /home, /media, /mnt, /root and /run are hidden (other drives
#     and home folders cannot be seen)
#   - the work folder ($CRYSIS_WORK) is visible read-only; only <dir> is writable
#     (default: the bake-off folder, $CRYSIS_BAKE or $CRYSIS_WORK/bakeoff)
#   - a private /tmp, a cleared environment, HOME=/tmp, USER=player
# The rw dir must be inside the bake-off folder.
# --gpu: also expose the graphics card's device nodes (/dev/dri), so Vulkan and OpenGL can render (the native
#   client's runs). Still no network, no access to the desktop session (no X11 or Wayland socket: /run and /tmp
#   are private), read-only files.
#
# Environment:
#   CRYSIS_WORK     required: the work folder (see scripts/env.example.sh)
#   CRYSIS_BAKE     optional: the bake-off folder (default $CRYSIS_WORK/bakeoff)
#   SBX_PYTHONPATH  optional: PYTHONPATH inside the sandbox (default $CRYSIS_WORK/pylib, where the
#                   bake-off kept capstone, pefile and unicorn)
# Inside the sandbox CRYSIS_WORK and CRYSIS_BAKE are set to the same values, and ANTISTATIC and
# PCRECOMP (toolkit checkouts) are passed through when set; they must lie inside $CRYSIS_WORK to be
# visible. Nothing else is passed through. Pass other variables with env:
#   sbx.sh -- env OPT=-O2 bash build.sh
# Needs: bwrap (bubblewrap).
set -eu
WORK=$(realpath "${CRYSIS_WORK:?set CRYSIS_WORK to the work folder (see scripts/env.example.sh)}")
BAKE=$(realpath -m "${CRYSIS_BAKE:-$WORK/bakeoff}")
PYP=${SBX_PYTHONPATH:-$WORK/pylib}
command -v bwrap >/dev/null || { echo "sbx: bwrap (bubblewrap) is not installed" >&2; exit 2; }
case "$BAKE/" in "$WORK"/*) ;; *) echo "sbx: CRYSIS_BAKE must be inside CRYSIS_WORK" >&2; exit 2;; esac
RW=$BAKE
GPU=()
while [ $# -gt 0 ]; do
  case "$1" in
    --rw) RW=$(realpath "$2"); shift 2 ;;
    --gpu) GPU=(--dev-bind /dev/dri /dev/dri); shift ;;
    --) shift; break ;;
    *) break ;;
  esac
done
[ $# -ge 1 ] || { echo "usage: sbx.sh [--rw <dir>] [--gpu] -- <command...>" >&2; exit 2; }
case "$RW/" in "$BAKE"/*) ;; *) echo "sbx: rw dir must be inside $BAKE" >&2; exit 2;; esac
[ -d "$RW" ] || { echo "sbx: $RW is not a directory" >&2; exit 2; }
CWD=$PWD
case "$CWD/" in "$WORK"/*) ;; *) CWD=$RW;; esac
PASS=()
for v in ANTISTATIC PCRECOMP; do
  if [ -n "${!v:-}" ]; then PASS+=(--setenv "$v" "$(realpath -m "${!v}")"); fi
done
exec bwrap \
  --unshare-net --unshare-pid --unshare-ipc --unshare-uts --die-with-parent --new-session \
  --ro-bind / / --dev /dev ${GPU[@]+"${GPU[@]}"} --proc /proc \
  --tmpfs /tmp --tmpfs /home --tmpfs /media --tmpfs /mnt --tmpfs /root --tmpfs /run --tmpfs /var/tmp \
  --ro-bind "$WORK" "$WORK" \
  --bind "$RW" "$RW" \
  --clearenv \
  --setenv PATH /usr/bin:/bin \
  --setenv HOME /tmp --setenv USER player --setenv LOGNAME player --setenv LANG C.UTF-8 \
  --setenv PYTHONPATH "$PYP" --setenv PYTHONDONTWRITEBYTECODE 1 \
  --setenv TMPDIR /tmp \
  --setenv CRYSIS_WORK "$WORK" --setenv CRYSIS_BAKE "$BAKE" \
  ${PASS[@]+"${PASS[@]}"} \
  --chdir "$CWD" \
  -- "$@"
