/* keyboard_clipboard.c: ToUnicodeEx (CryInput's key-to-character at the first key press) and the
   clipboard set CrySystem's console imports (OpenClipboard, EmptyClipboard, SetClipboardData,
   GetClipboardData, CloseClipboard). Host code only; written for this port.

   Keyboard: the runtime has one layout, US (GetKeyboardLayout 0x04090409, MapVirtualKeyExA and
   ToUnicode/ToAsciiEx from keys.c). ToUnicodeEx answers exactly as the runtime's ToUnicode for any layout
   handle, so the two can never disagree; what that table lacks (dead keys, Ctrl+letter control
   characters, Caps Lock, other layouts) is the runtime's, not added here.

   Clipboard: kept in the process, as Windows keeps it for its owner: formats with global-memory handles
   the clipboard owns (freed by EmptyClipboard); CF_TEXT (1) and CF_UNICODETEXT (13) are made from each
   other on request (Windows-1252, the runtime's ANSI code page), CF_OEMTEXT (7) from either.
   Through SDL3 (the client links it): CloseClipboard after a change puts the text on the host's clipboard
   (SDL_SetClipboardText; no text left: SDL_ClearClipboardData), and OpenClipboard / IsClipboardFormatAvailable
   / CountClipboardFormats take the host's text when another program changed it. SDL is only called on the
   program's main thread (SDL's thread: win_init runs there); other threads use the process copy alone.
   Without SDL video (headless) the clipboard is the process copy alone.
   Rules kept: one opener at a time (another window or thread: FALSE, ERROR_ACCESS_DENIED; the same window
   and thread again: TRUE); Empty/Set/Get/Close without an open clipboard: ERROR_CLIPBOARD_NOT_OPEN (1418).
   SIMPLIFIED: CF_OEMTEXT is made with ASCII only (others '?'); delayed rendering (SetClipboardData with a
   NULL handle) is refused (NULL, ERROR_NOT_SUPPORTED); no clipboard-viewer messages; CF_LOCALE is not
   synthesised. IsClipboardFormatAvailable and CountClipboardFormats replace the runtime's "always empty"
   answers through --wrap. */
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "cw.h"

/* ------------------------------------------------------------------ ToUnicodeEx */
/* ToUnicodeEx(vk, scan, keystate[256], buf, cch, flags, hkl) = ToUnicode(vk, scan, keystate, buf, cch, flags) */
API(USER32, ToUnicodeEx, 7)
{
    return WA_CALL(c, w_USER32_ToUnicode, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5));
}

/* ------------------------------------------------------------------ clipboard */
#define CF_TEXT 1u
#define CF_OEMTEXT 7u
#define CF_UNICODETEXT 13u
typedef struct { uint32_t fmt, mem; int synth; } Clip;
static Clip clips[64];
static int nclips;
static int is_open, dirty;
static uint32_t open_tid, open_hwnd, owner;
static char *host_seen;                 /* the host's text as last seen or set (UTF-8), NULL: none */
static pthread_mutex_t clock_ = PTHREAD_MUTEX_INITIALIZER;

static int sdl_here(void) { return SDL_WasInit(SDL_INIT_VIDEO) && current_cpu() == main_cpu; }

static Clip *find(uint32_t fmt)
{
    for (int i = 0; i < nclips; i++)
        if (clips[i].fmt == fmt) return &clips[i];
    return NULL;
}
static void drop(int i)
{
    if (clips[i].mem) heap_free(process_heap, clips[i].mem);
    clips[i] = clips[--nclips];
}
static void drop_all(void)
{
    while (nclips) drop(nclips - 1);
}
static void drop_synth_text(void)
{
    for (int i = nclips - 1; i >= 0; i--)
        if (clips[i].synth) drop(i);
}

/* a text format's contents as UTF-8 (malloc'd), NULL if absent */
static char *text_of(const Clip *k)
{
    uint32_t sz = heap_size(process_heap, k->mem);
    if (!k->mem || sz == 0xffffffffu) return NULL;
    if (k->fmt == CF_UNICODETEXT) {
        uint32_t n = 0;
        while (2 * (n + 1) <= sz && R16(k->mem + 2 * n)) n++;
        uint32_t t = heap_alloc(process_heap, 2 * n + 2, 0);
        memcpy(gptr(t), gptr(k->mem), 2 * n);
        W16(t + 2 * n, 0);
        char *u = malloc(4 * n + 1);
        cw_w2u(t, u, 4 * n + 1);
        heap_free(process_heap, t);
        return u;
    }
    uint32_t n = 0;
    while (n < sz && R8(k->mem + n)) n++;
    char *a = malloc(n + 1);
    memcpy(a, gptr(k->mem), n);
    a[n] = 0;
    char *u = malloc(3 * n + 1);
    if (k->fmt == CF_OEMTEXT)
        for (uint32_t i = 0; i < n; i++) if ((unsigned char)a[i] >= 0x80) a[i] = '?';
    cw_acp2u(a, u, 3 * n + 1);
    free(a);
    return u;
}
/* the clipboard's text (UTF-8, malloc'd) from the best real format, NULL if none */
static char *clip_text(void)
{
    static const uint32_t order[] = {CF_UNICODETEXT, CF_TEXT, CF_OEMTEXT};
    for (int i = 0; i < 3; i++) {
        Clip *k = find(order[i]);
        if (k && !k->synth) return text_of(k);
    }
    return NULL;
}
/* a global-memory block holding text in a format */
static uint32_t make_text(uint32_t fmt, const char *u)
{
    if (fmt == CF_UNICODETEXT) {
        uint32_t n = cw_u2w_len(u);
        uint32_t m = heap_alloc(process_heap, 2 * n + 2, 0);
        cw_u2w(m, u, n + 1);
        return m;
    }
    size_t n = strlen(u) + 1;
    char *a = malloc(n);
    size_t k = cw_u2acp(u, a, n);
    if (fmt == CF_OEMTEXT)
        for (size_t i = 0; i < k; i++) if ((unsigned char)a[i] >= 0x80) a[i] = '?';
    uint32_t m = heap_alloc(process_heap, (uint32_t)k + 1, 0);
    memcpy(gptr(m), a, k + 1);
    free(a);
    return m;
}
static int text_fmt(uint32_t f) { return f == CF_TEXT || f == CF_UNICODETEXT || f == CF_OEMTEXT; }
static int has_text(void)
{
    for (int i = 0; i < nclips; i++)
        if (text_fmt(clips[i].fmt) && !clips[i].synth) return 1;
    return 0;
}

/* take the host's text if another program changed it since we last looked (lock held) */
static void sync_from_host(void)
{
    if (!sdl_here()) return;
    char *t = SDL_HasClipboardText() ? SDL_GetClipboardText() : NULL;
    const char *now = t && *t ? t : NULL;
    int same = (!now && !host_seen) || (now && host_seen && !strcmp(now, host_seen));
    if (!same) {
        for (int i = nclips - 1; i >= 0; i--)
            if (text_fmt(clips[i].fmt)) drop(i);
        if (now) {
            if (nclips < 64) clips[nclips++] = (Clip){CF_UNICODETEXT, make_text(CF_UNICODETEXT, now), 0};
            owner = 0;
        }
        free(host_seen);
        host_seen = now ? strdup(now) : NULL;
        LOG(LOG_WIN, "clipboard: the host's text taken (%zu bytes)", now ? strlen(now) : (size_t)0);
    }
    SDL_free(t);
}

/* OpenClipboard(hwnd) */
API(USER32, OpenClipboard, 1)
{
    uint32_t hwnd = ARG(0), tid = current_thread_id();
    if (hwnd && !WA_CALL(c, w_USER32_IsWindow, hwnd)) { set_last_error(1400); return 0; }
    pthread_mutex_lock(&clock_);
    if (is_open && (open_tid != tid || open_hwnd != hwnd)) {
        pthread_mutex_unlock(&clock_);
        set_last_error(5);              /* ERROR_ACCESS_DENIED */
        return 0;
    }
    if (!is_open) sync_from_host();
    is_open = 1;
    open_tid = tid;
    open_hwnd = hwnd;
    pthread_mutex_unlock(&clock_);
    return 1;
}

static int open_here(void) { return is_open && open_tid == current_thread_id(); }

API(USER32, EmptyClipboard, 0)
{
    pthread_mutex_lock(&clock_);
    if (!open_here()) { pthread_mutex_unlock(&clock_); set_last_error(1418); return 0; }
    drop_all();
    owner = open_hwnd;
    dirty = 1;
    pthread_mutex_unlock(&clock_);
    return 1;
}

/* SetClipboardData(format, hmem): the clipboard owns hmem from now on; returns it */
API(USER32, SetClipboardData, 2)
{
    uint32_t fmt = ARG(0), mem = ARG(1);
    pthread_mutex_lock(&clock_);
    if (!open_here()) { pthread_mutex_unlock(&clock_); set_last_error(1418); return 0; }
    if (!mem) {
        pthread_mutex_unlock(&clock_);
        LOG(LOG_ALWAYS, "SetClipboardData(%u, NULL): delayed rendering is not supported", fmt);
        set_last_error(50);
        return 0;
    }
    for (int i = 0; i < nclips; i++)
        if (clips[i].fmt == fmt) {
            if (clips[i].mem != mem) heap_free(process_heap, clips[i].mem);
            clips[i] = clips[--nclips];
            break;
        }
    if (text_fmt(fmt)) drop_synth_text();
    if (nclips >= 64) { pthread_mutex_unlock(&clock_); set_last_error(8); return 0; }
    clips[nclips++] = (Clip){fmt, mem, 0};
    dirty = 1;
    pthread_mutex_unlock(&clock_);
    return mem;
}

/* (lock held) a text format made from another one, kept as a synthesised entry */
static Clip *synth(uint32_t fmt)
{
    if (!text_fmt(fmt) || nclips >= 64) return NULL;
    char *u = clip_text();
    if (!u) return NULL;
    clips[nclips] = (Clip){fmt, make_text(fmt, u), 1};
    free(u);
    return &clips[nclips++];
}

API(USER32, GetClipboardData, 1)
{
    uint32_t fmt = ARG(0);
    pthread_mutex_lock(&clock_);
    if (!open_here()) { pthread_mutex_unlock(&clock_); set_last_error(1418); return 0; }
    Clip *k = find(fmt);
    if (!k) k = synth(fmt);
    uint32_t r = k ? k->mem : 0;
    pthread_mutex_unlock(&clock_);
    if (!r) set_last_error(1168);       /* ERROR_NOT_FOUND [inferred: Windows leaves an error of its own] */
    return r;
}

API(USER32, CloseClipboard, 0)
{
    pthread_mutex_lock(&clock_);
    if (!open_here()) { pthread_mutex_unlock(&clock_); set_last_error(1418); return 0; }
    if (dirty && sdl_here()) {
        char *u = clip_text();
        if (u) SDL_SetClipboardText(u);
        else if (!has_text()) SDL_ClearClipboardData();
        if (u && !*u) { free(u); u = NULL; }   /* (an empty text: the host then shows no text, which is what was set) */
        free(host_seen);
        host_seen = u;                  /* (now ours on the host too) */
    }
    dirty = 0;
    is_open = 0;
    open_tid = open_hwnd = 0;
    pthread_mutex_unlock(&clock_);
    return 1;
}

/* the runtime's IsClipboardFormatAvailable / CountClipboardFormats answer "empty": replaced (--wrap) */
static int available(uint32_t fmt)
{
    if (find(fmt)) return 1;
    return text_fmt(fmt) && has_text();
}
void __wrap_w_USER32_IsClipboardFormatAvailable(CPU *c)
{
    rt_enter();
    pthread_mutex_lock(&clock_);
    if (!is_open) sync_from_host();
    uint32_t r = (uint32_t)available(ARG(0));
    pthread_mutex_unlock(&clock_);
    api_return(c, r, 1);
    rt_leave();
}
void __wrap_w_USER32_CountClipboardFormats(CPU *c)
{
    rt_enter();
    pthread_mutex_lock(&clock_);
    if (!is_open) sync_from_host();
    uint32_t n = 0;
    for (int i = 0; i < nclips; i++) if (!clips[i].synth) n++;
    if (has_text()) {
        static const uint32_t t[] = {CF_TEXT, CF_OEMTEXT, CF_UNICODETEXT};
        for (int i = 0; i < 3; i++) { Clip *k = find(t[i]); if (!k || k->synth) n++; }
    }
    pthread_mutex_unlock(&clock_);
    api_return(c, n, 0);
    rt_leave();
}
