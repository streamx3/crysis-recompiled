/* gdi_escape.c (port/client/gfx, g0002): GDI32!ExtEscape. Host code only; written for this port.

   Who calls it: atimgpud.dll (AMD's CrossFire query library, shipped with the game), AtiQueryMgpuCount at
   0x119011e0, called by CryRenderD3D9 after its device is made when the adapter's vendor is AMD (0x1002, the
   identity the game is told, as under Proton: port_gfx.c). It sends the display driver AMD's private escape
   0x7306 with 0x50 bytes in and 0x140 bytes out (measured: run r01-first, the stopping call's arguments).

   What it answers: what Windows' GDI answers when the display driver does not implement an escape: 0 ("the
   escape is not implemented" in ExtEscape's documented results), output untouched. That is the answer of every
   driver that is not AMD's own (an AMD card under Linux has no AMD Windows driver behind GDI, and Wine's display
   drivers also return 0 for escapes they do not know). The runtime's GDI32!Escape (gdi32.c) answers 0 the same way.
   The caller then counts one GPU (no CrossFire). */
#include "cw.h"

/* ExtEscape(HDC, int iEscape, int cjInput, LPCSTR lpInData, int cjOutput, LPSTR lpOutData) */
API(GDI32, ExtEscape, 6)
{
    LOG(LOG_API, "ExtEscape(hdc %x, escape %x, in %u bytes, out %u bytes) -> 0 (no display driver escape)",
        ARG(0), ARG(1), ARG(2), ARG(4));
    return 0;
}
