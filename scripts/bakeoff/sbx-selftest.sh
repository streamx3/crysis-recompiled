#!/usr/bin/env bash
# sbx-selftest.sh [path that must be hidden]: run it INSIDE the sandbox and read what it prints:
#   bash "$CRYSIS_BAKE/sbx.sh" -- bash "$CRYSIS_BAKE/sbx-selftest.sh" "$CRYSIS_GAME"
# (experiments/runtime-bakeoff/stage.sh copies both scripts to $CRYSIS_BAKE; the script must lie under a
# visible path, because /home is hidden inside the sandbox). The optional argument is a path outside the work folder that the sandbox
# must hide, for example your original game install.
# It writes two probe files into $CRYSIS_BAKE/shared/ and nothing else.
W=${CRYSIS_WORK:?run this through sbx.sh, which sets CRYSIS_WORK}
B=${CRYSIS_BAKE:-$W/bakeoff}
mkdir -p "$B/shared" 2>/dev/null
echo "user=$USER home=$HOME cwd=$PWD"
echo "net ifaces: $(ls /sys/class/net | tr '\n' ' ')"
echo "entries under /home: $(ls -A /home | wc -l)"
echo "entries under /media: $(ls -A /media | wc -l)"
echo "entries under /mnt: $(ls -A /mnt | wc -l)"
if [ -n "${1:-}" ]; then
  if [ -e "$1" ]; then echo "hidden path visible: YES ($1)"; else echo "hidden path visible: no"; fi
fi
if touch "$W/probe-outside" 2>/dev/null; then echo "write outside bakeoff: WROTE"; rm -f "$W/probe-outside"; else echo "write outside bakeoff: refused"; fi
if [ -d "$W/tools" ]; then
  if touch "$W/tools/probe-tools" 2>/dev/null; then echo "write to tools: WROTE"; rm -f "$W/tools/probe-tools"; else echo "write to tools: refused"; fi
fi
if touch "$B/shared/probe-inside" 2>/dev/null; then echo "write inside bakeoff: ok"; else echo "write inside bakeoff: REFUSED"; fi
echo "outbound connection: $(timeout 5 python3 -c 'import socket
try:
    socket.create_connection(("1.1.1.1",53),2); print("CONNECTED")
except Exception as e: print("blocked:", e)' 2>&1 | tail -1)"
echo 'int main(){return 0;}' > /tmp/a.c
if gcc /tmp/a.c -o /tmp/a && /tmp/a; then echo "gcc + run from /tmp: ok"; else echo "gcc + run from /tmp: FAILED"; fi
if cp /tmp/a "$B/shared/probe-exe" && "$B/shared/probe-exe"; then echo "exec from the bakeoff folder: ok"; else echo "exec from the bakeoff folder: FAILED"; fi
echo "python libs: $(python3 -c 'import capstone,unicorn,pefile; print(capstone.__version__, unicorn.__version__)' 2>&1 | tail -1)"
echo "x11 sockets visible: $(ls /tmp/.X11-unix 2>/dev/null | wc -l)"
echo "env var count: $(env | wc -l)"
echo "processes visible: $(ls /proc | grep -c '^[0-9]')"
