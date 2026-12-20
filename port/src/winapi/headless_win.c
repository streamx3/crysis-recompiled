/* headless_win.c (taken over from bakeoff/antistatic/crt/src/port; desktop size changed to 1920x1200): stands in for AntiStatic's runtime/win32/win.c (the only runtime file that needs
   SDL3) in a build with no window, no sound output and no controllers. It defines every symbol
   win.c exports to the rest of the runtime (gdi32.c, main.c, options.c, user32.c, user32x.c) with
   the answers win.c itself gives when it runs headless (win_init returns at once then, so SDL is
   never called). Reusable as is for any headless AntiStatic build. */
#include <stdint.h>
#include <stdio.h>

int start_fullscreen;                    /* --fullscreen (refused below: no window here) */

void win_rumble_set(int on) { (void)on; }
void win_init(void)
{
    if (start_fullscreen)
        fprintf(stderr, "headless build: --fullscreen/--window/--hidden have no effect (no SDL)\n");
}
void win_pump(void) {}
void win_options(void) {}
int host_screen_choices(const char **values, const char **labels, int max)
{
    if (max < 1)
        return 0;
    values[0] = "auto";
    labels[0] = "Desktop's choice";
    return 1;
}
static int game_w, game_h;
void host_window_create(const char *title, int w, int h) { (void)title; game_w = w; game_h = h; }
void host_window_show(int visible) { (void)visible; }
void host_game_size(int *w, int *h) { *w = game_w; *h = game_h; }
void host_window_resize(int w, int h) { game_w = w; game_h = h; }
void host_window_title(const char *title) { (void)title; }
int host_no_screen(void) { return 0; }
void host_desktop_size(int *w, int *h) { *w = 1920; *h = 1200; }   /* the one display mode the port reports (user_shell.c EnumDisplaySettings) */
void host_window_pixels(int *w, int *h) { *w = *h = 0; }           /* as win.c with no window */
int host_refresh_hz(void) { return 60; }                            /* as win.c without SDL */
void *host_sdl_window(void) { return 0; }
int host_fullscreen(void) { return start_fullscreen; }
void host_display_mode(int w, int h) { game_w = w; game_h = h; }
void host_cursor_visible(int visible) { (void)visible; }
void host_message_box(const char *caption, const char *text)
{
    fprintf(stderr, "[message box] %s: %s\n", caption ? caption : "", text ? text : "");
}
void host_show_bitmap(uint32_t dib, int x, int y, int w, int h) { (void)dib; (void)x; (void)y; (void)w; (void)h; }
int host_vk_down(int vk) { (void)vk; return 0; }
int host_shift_down(void) { return 0; }
void host_pump(void) {}
__attribute__((weak)) int port_window_to_game(float x, float y, float *gx, float *gy) { (void)x; (void)y; (void)gx; (void)gy; return 0; }   /* as win.c */
__attribute__((weak)) float port_game_per_pixel(void) { return 1.0f; }
