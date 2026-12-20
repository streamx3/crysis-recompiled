#!/usr/bin/env python3
"""Ask the window manager to activate (focus/raise) one X window via _NET_ACTIVE_WINDOW.
Usage: python3 -I activate_window.py 0xWINDOWID
Used only on our own game window (WM_CLASS steam_app_*); run-bench.sh calls it as a
workaround for the DirectInput focus hang. Requires python-xlib. Environment: an X11
DISPLAY."""
import sys
from Xlib import X, display, protocol

d = display.Display()
root = d.screen().root
wid = int(sys.argv[1], 16)
win = d.create_resource_object('window', wid)
cls = win.get_wm_class() or ('', '')
if not cls[0].startswith('steam_app_'):
    raise SystemExit(f'refusing: WM_CLASS {cls!r} is not a Proton game window')
# obtain a real X server timestamp (window managers ignore CurrentTime activation requests)
tmp = root.create_window(0, 0, 1, 1, 0, X.CopyFromParent, event_mask=X.PropertyChangeMask)
tmp.change_property(d.intern_atom('_CRYSIS_TS'), d.intern_atom('STRING'), 8, b'x')
d.flush()
ts = X.CurrentTime
while True:
    e = d.next_event()
    if e.type == X.PropertyNotify:
        ts = e.time
        break
tmp.destroy()
atom = d.intern_atom('_NET_ACTIVE_WINDOW')
ev = protocol.event.ClientMessage(window=win, client_type=atom,
                                  data=(32, [2, ts, 0, 0, 0]))
root.send_event(ev, event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
d.flush()
print('activation requested for', hex(wid), cls, 'ts', ts)
