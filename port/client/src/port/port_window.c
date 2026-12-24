/* port_window.c (port/client/input): the host pointer in the game's pixels. Host code only.

   The runtime's window layer (win.c) asks port_window_to_game for every mouse message it posts (WM_MOUSEMOVE,
   button messages: their lParam is a point of the game's client area) and for the cursor position GetCursorPos
   answers. The game's client area is its back buffer; the window shows it scaled, and with the keep-aspect
   presenter centred with black bars (d3d9_present_area in the bridge gives the rectangle). A window pixel
   (x, y) is therefore the back-buffer pixel ((x - left) * bw / w, (y - top) * bh / h); in a bar it lies outside
   the back buffer (win.c clamps it to the edge, as a pointer outside a Windows client area reads).
   Relative motion (DirectInput's mouse) is NOT scaled (port_game_per_pixel keeps the runtime's 1.0): on Windows
   DirectInput reports the device's own counts, whatever the game's resolution. */
int d3d9_present_area(int *x, int *y, int *w, int *h, int *bw, int *bh);

int port_window_to_game(float x, float y, float *gx, float *gy)
{
    int ax, ay, aw, ah, bw, bh;
    if (!d3d9_present_area(&ax, &ay, &aw, &ah, &bw, &bh))
        return 0;
    *gx = (x - (float)ax) * (float)bw / (float)aw;
    *gy = (y - (float)ay) * (float)bh / (float)ah;
    return 1;
}

/* the other way (ClipCursor's rectangle, win.c): a back-buffer pixel to window pixels */
int port_game_to_window(float gx, float gy, float *wx, float *wy)
{
    int ax, ay, aw, ah, bw, bh;
    if (!d3d9_present_area(&ax, &ay, &aw, &ah, &bw, &bh)) {
        *wx = gx;
        *wy = gy;
        return 0;
    }
    *wx = (float)ax + gx * (float)aw / (float)bw;
    *wy = (float)ay + gy * (float)ah / (float)bh;
    return 1;
}
