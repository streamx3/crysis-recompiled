/*
 * headless_stubs.c - definitions for the symbols that pcrecomp's win32hle core
 * files (user32.c, gdi32.c, ddraw.c, winmm.c) take from its four SDL2 files
 * (gdidc.c, dsound.c, screen.c, present.c). Those files are left out of a
 * headless build because SDL2/SDL2_ttf development files are not available.
 *
 * Every stub answers "nothing there" the way the real API documents it for a
 * missing device (win32hle.h): no audio stream (-1), no window DC (0), no
 * desktop (0 = headless). Each prints one line the first time it is reached,
 * so a run that touches a display or audio path says so.
 * Reusable for any headless win32hle host. No game code.
 */
#include <stdint.h>
#include <stdio.h>

#define ONCE(name) do { static int said; if (!said) { said = 1; fprintf(stderr, "[headless] %s called: no display/audio in this build\n", name); } } while (0)

uint32_t hle_gdi_window_dc(void)                         { ONCE("hle_gdi_window_dc"); return 0; }
void     hle_gdi_release_dc(uint32_t hdc)                { (void)hdc; ONCE("hle_gdi_release_dc"); }
uint32_t hle_gdi_surface_dc(uint8_t *px, int w, int h, int pitch, int bpp) {
    (void)px; (void)w; (void)h; (void)pitch; (void)bpp; ONCE("hle_gdi_surface_dc"); return 0;
}
uint32_t hle_gdi_make_dib(int w, int h, int bpp, uint8_t *bits, int topdown, const uint32_t *ctab, int ncolors, int is555) {
    (void)w; (void)h; (void)bpp; (void)bits; (void)topdown; (void)ctab; (void)ncolors; (void)is555;
    ONCE("hle_gdi_make_dib"); return 0;
}
int  hle_screen_desktop(int *w, int *h)                  { ONCE("hle_screen_desktop"); if (w) *w = 0; if (h) *h = 0; return 0; }
int  hle_audio_stream_open(int rate, int channels)       { (void)rate; (void)channels; ONCE("hle_audio_stream_open"); return -1; }
void hle_audio_stream_push(int id, const int16_t *pcm, int frames) { (void)id; (void)pcm; (void)frames; }
int  hle_audio_stream_queued(int id)                     { (void)id; return 0; }
void hle_audio_stream_gain(int id, float gain)           { (void)id; (void)gain; }
void hle_audio_stream_close(int id)                      { (void)id; }
