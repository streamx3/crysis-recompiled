/* port_input.c (port/client/input): scripted input for tests, injected as SDL events. Host code only; inert unless
   CRYCLI_INPUT names a script file.

   WHERE THE EVENTS ENTER. Each scripted action becomes the SDL3 event a real device would produce
   (SDL_EVENT_MOUSE_MOTION, _MOUSE_BUTTON_DOWN/UP, _KEY_DOWN/UP, _WINDOW_FOCUS_LOST/GAINED) and is put in SDL's event
   queue with SDL_PushEvent. From there the path is the one real input takes: the runtime's host_pump (win.c), on
   the program's main thread when the game pumps its messages, turns it into DirectInput data (dinput.c) and window
   messages (WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_KEYDOWN, WM_SYSKEYDOWN, ...; TranslateMessage makes WM_CHAR) for the
   game's window procedure. NOT covered: the physical device, the compositor (weston) and SDL's own Wayland input
   code (wl_pointer / wl_keyboard to SDL events, SDL's keymap and its internal mouse state).

   Script: one action per line; '#' starts a comment. Coordinates are the GAME's back-buffer pixels; they are turned
   into window points through the bridge's present area (d3d9_present_area: where the back buffer shows in the
   window), the inverse of what win.c does with the pointer.
     wait SECONDS              sleep
     frames N                  until N more frames are presented
     until_frames N            until frame N
     move X Y [STEPS]          pointer to (X, Y) in STEPS motion events 15 ms apart (default 10)
     click [left|right|middle] press and release at the pointer (60 ms apart)
     down / up [button]
     wheel N                   N notches of the wheel (+ away from the user)
     key NAME [MS]             press and release a key (SDL scancode name: Return, Escape, Grave, F1, A, ...),
                               held MS milliseconds (default 80); NAME may carry modifiers: Alt+Return, Shift+A
     type TEXT                 the rest of the line typed key by key (US layout; capitals and symbols with Shift)
     focus lost|gained         the window loses / gains the keyboard focus (SDL's window focus events)
     shot NAME                 ("%n" in NAME: the running picture number) a weston picture (CRYCLI_SHOTDIR/NAME.png) and the bridge's back buffer
                               (CRYCLI_SHOTDIR/NAME-bb.png) of the next frame
     log TEXT                  a line in the runtime log
   (port/client/gameplay) for play in a level:
     look DX DY [STEPS] [MS]   relative mouse motion of DX, DY window points in STEPS motion events MS apart (default
                               10 steps, 15 ms). As a real pointer behaves: while SDL's relative mouse mode is on for the
                               window, every step carries its full xrel/yrel (the pointer itself stays where it is);
                               while it is off, the pointer moves and stops at the edge of the window (or of SDL's
                               confinement rectangle), and xrel/yrel carry only the motion that happened. The log line
                               "input: look ... sent ... delivered ..." gives both.
     press NAME / release NAME a key held down / let up (chords: several presses, then the releases)
     hold NAME MS              = key NAME MS
     until_log SECS TEXT       until a line of the game's Game.log (in the user folder) contains TEXT, at most SECS
                               seconds; the search continues after the line found by the previous until_log
     console TEXT              the console key, TEXT typed, Return, the console key again (each 3 frames apart)
     loop N ... endloop        the lines between repeated N times (nesting 8 deep)
   Every press (click, key, hold, typed character) is held for at least 3 presented frames, so that a game that polls
   the device state once a frame sees it even when frames are slow.
   Every action is logged ("input: ...") with the time and the frame count. */
#include <math.h>
#include <pthread.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <SDL3/SDL.h>
#include "runtime.h"

extern char **environ;
void *host_sdl_window(void);
int d3d9_present_area(int *x, int *y, int *w, int *h, int *bw, int *bh);
void d3d9_shot_request(const char *path);

static SDL_Window *win;
static float px, py;                     /* the pointer, window points */
static SDL_MouseButtonFlags bstate;
static SDL_Keymod mods;
static double t0;

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}
static void msleep(int ms) { struct timespec t = {ms / 1000, (ms % 1000) * 1000000L}; nanosleep(&t, NULL); }

/* (port/client/gameplay) hold a press for MS milliseconds and at least 3 presented frames */
#define MIN_FRAMES 3
static void hold_for(int ms, unsigned long f0)
{
    msleep(ms);
    double t1 = now();
    while (frame_count < f0 + MIN_FRAMES && now() - t1 < 30.0) msleep(5);
}

static void push(SDL_Event *e)
{
    e->common.timestamp = SDL_GetTicksNS();
    if (!SDL_PushEvent(e))
        LOG(LOG_ALWAYS, "input: SDL_PushEvent failed: %s", SDL_GetError());
}

/* a game pixel to window points */
static int to_window(float gx, float gy, float *wx, float *wy)
{
    int ax, ay, aw, ah, bw, bh;
    if (!d3d9_present_area(&ax, &ay, &aw, &ah, &bw, &bh))
        return 0;
    float d = SDL_GetWindowPixelDensity(win);
    if (d <= 0) d = 1;
    /* the centre of the game pixel */
    *wx = (ax + (gx + 0.5f) * aw / bw) / d;
    *wy = (ay + (gy + 0.5f) * ah / bh) / d;
    return 1;
}

static void motion_to(float x, float y)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = SDL_GetWindowID(win);
    e.motion.which = 1;
    e.motion.state = bstate;
    e.motion.x = x;
    e.motion.y = y;
    e.motion.xrel = x - px;
    e.motion.yrel = y - py;
    px = x;
    py = y;
    push(&e);
}

/* (port/client/gameplay) relative motion as a real pointer delivers it (see "look" above) */
static void look(float dx, float dy, int steps, int ms)
{
    if (steps < 1) steps = 1;
    int rel = SDL_GetWindowRelativeMouseMode(win);
    int ww = 0, wh = 0;
    SDL_GetWindowSize(win, &ww, &wh);
    float lx = 0, ly = 0, hx = (float)ww - 1, hy = (float)wh - 1;
    const SDL_Rect *r = SDL_GetWindowMouseRect(win);
    if (r && r->w > 0 && r->h > 0) { lx = (float)r->x; ly = (float)r->y; hx = (float)(r->x + r->w - 1); hy = (float)(r->y + r->h - 1); }
    float sx = 0, sy = 0, gx = 0, gy = 0;
    for (int i = 1; i <= steps; i++) {
        float ex = dx * i / steps - sx, ey = dy * i / steps - sy;     /* this step's share, without drift */
        sx += ex; sy += ey;
        SDL_Event e;
        memset(&e, 0, sizeof e);
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.windowID = SDL_GetWindowID(win);
        e.motion.which = 1;
        e.motion.state = bstate;
        if (rel) {
            e.motion.x = px; e.motion.y = py;
            e.motion.xrel = ex; e.motion.yrel = ey;
        } else {
            float nx = px + ex, ny = py + ey;
            nx = nx < lx ? lx : nx > hx ? hx : nx;
            ny = ny < ly ? ly : ny > hy ? hy : ny;
            e.motion.x = nx; e.motion.y = ny;
            e.motion.xrel = nx - px; e.motion.yrel = ny - py;
            px = nx; py = ny;
            if (e.motion.xrel == 0 && e.motion.yrel == 0) { msleep(ms); continue; }    /* no motion: no event */
        }
        gx += e.motion.xrel; gy += e.motion.yrel;
        push(&e);
        msleep(ms);
    }
    LOG(LOG_ALWAYS, "input: look sent %.1f,%.1f delivered %.1f,%.1f (relative mouse %s, pointer %.0f,%.0f)",
        dx, dy, gx, gy, rel ? "on" : "off", px, py);
}

static int button_of(const char *s)
{
    if (!s || !*s || !strcasecmp(s, "left")) return SDL_BUTTON_LEFT;
    if (!strcasecmp(s, "right")) return SDL_BUTTON_RIGHT;
    if (!strcasecmp(s, "middle")) return SDL_BUTTON_MIDDLE;
    return SDL_BUTTON_LEFT;
}

static void button(int b, int down)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.windowID = SDL_GetWindowID(win);
    e.button.which = 1;
    e.button.button = (Uint8)b;
    e.button.down = down != 0;
    e.button.clicks = 1;
    e.button.x = px;
    e.button.y = py;
    if (down) bstate |= SDL_BUTTON_MASK(b); else bstate &= ~SDL_BUTTON_MASK(b);
    push(&e);
}

static void key(SDL_Scancode sc, int down)
{
    SDL_Keymod m = 0;
    if (sc == SDL_SCANCODE_LSHIFT) m = SDL_KMOD_LSHIFT;
    if (sc == SDL_SCANCODE_LALT) m = SDL_KMOD_LALT;
    if (sc == SDL_SCANCODE_LCTRL) m = SDL_KMOD_LCTRL;
    if (m) { if (down) mods |= m; else mods &= ~m; }
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.windowID = SDL_GetWindowID(win);
    e.key.which = 1;
    e.key.scancode = sc;
    e.key.key = SDL_GetKeyFromScancode(sc, mods, true);
    e.key.mod = mods;
    e.key.down = down != 0;
    push(&e);
}

/* "Alt+Return": modifiers held around the key */
static void key_combo(const char *spec, int hold)
{
    char tmp[128];
    snprintf(tmp, sizeof tmp, "%s", spec);
    SDL_Scancode held[4];
    int nh = 0;
    char *p = tmp, *plus;
    while ((plus = strchr(p, '+')) && plus[1] && nh < 4) {
        *plus = 0;
        SDL_Scancode m = !strcasecmp(p, "Alt") ? SDL_SCANCODE_LALT : !strcasecmp(p, "Shift") ? SDL_SCANCODE_LSHIFT :
                         !strcasecmp(p, "Ctrl") ? SDL_SCANCODE_LCTRL : SDL_GetScancodeFromName(p);
        held[nh++] = m;
        p = plus + 1;
    }
    /* (SDL names the key left of 1 "`"; "Grave" is accepted too) */
    SDL_Scancode sc = !strcasecmp(p, "Grave") ? SDL_SCANCODE_GRAVE : SDL_GetScancodeFromName(p);
    if (sc == SDL_SCANCODE_UNKNOWN) { LOG(LOG_ALWAYS, "input: unknown key \"%s\"", p); return; }
    for (int i = 0; i < nh; i++) { key(held[i], 1); msleep(30); }
    unsigned long f0 = frame_count;
    key(sc, 1);
    hold_for(hold, f0);
    key(sc, 0);
    for (int i = nh - 1; i >= 0; i--) { msleep(30); key(held[i], 0); }
}

/* (port/client/gameplay) one key by name, for press / release */
static SDL_Scancode scancode_of(const char *p)
{
    if (!strcasecmp(p, "Alt")) return SDL_SCANCODE_LALT;
    if (!strcasecmp(p, "Shift")) return SDL_SCANCODE_LSHIFT;
    if (!strcasecmp(p, "Ctrl")) return SDL_SCANCODE_LCTRL;
    if (!strcasecmp(p, "Grave")) return SDL_SCANCODE_GRAVE;
    return SDL_GetScancodeFromName(p);
}

/* (port/client/gameplay) until_log: the game's Game.log in the user folder, read from where the last match ended */
static long log_pos;
static int until_log(const char *text, double secs)
{
    char path[1300];
    snprintf(path, sizeof path, "%s/Game.log", user_dir);
    double t1 = now();
    char line[4096];
    for (;;) {
        FILE *f = fopen(path, "r");
        if (f) {
            if (fseek(f, log_pos, SEEK_SET) == 0) {
                long at = log_pos;
                while (fgets(line, sizeof line, f)) {
                    size_t n = strlen(line);
                    if (n && line[n - 1] != '\n') break;         /* a line still being written: read it again later */
                    at += (long)n;
                    if (strstr(line, text)) {
                        log_pos = at;
                        fclose(f);
                        line[strcspn(line, "\r\n")] = 0;
                        LOG(LOG_ALWAYS, "input: until_log found after %.2f s, frame %lu: %s", now() - t1, frame_count, line);
                        return 1;
                    }
                }
            }
            fclose(f);
        }
        if (now() - t1 > secs) {
            LOG(LOG_ALWAYS, "input: until_log \"%s\": not found in %.0f s (frame %lu)", text, secs, frame_count);
            return 0;
        }
        msleep(100);
    }
}

/* US layout: a character to its key and whether Shift is needed */
static SDL_Scancode char_key(char ch, int *shift)
{
    static const char *plain = "`1234567890-=[]\\;',./", *shifted = "~!@#$%^&*()_+{}|:\"<>?";
    static const SDL_Scancode keys[] = {SDL_SCANCODE_GRAVE, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3,
        SDL_SCANCODE_4, SDL_SCANCODE_5, SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0,
        SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS, SDL_SCANCODE_LEFTBRACKET, SDL_SCANCODE_RIGHTBRACKET,
        SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_SEMICOLON, SDL_SCANCODE_APOSTROPHE, SDL_SCANCODE_COMMA,
        SDL_SCANCODE_PERIOD, SDL_SCANCODE_SLASH};
    *shift = 0;
    if (ch >= 'a' && ch <= 'z') return (SDL_Scancode)(SDL_SCANCODE_A + (ch - 'a'));
    if (ch >= 'A' && ch <= 'Z') { *shift = 1; return (SDL_Scancode)(SDL_SCANCODE_A + (ch - 'A')); }
    if (ch == ' ') return SDL_SCANCODE_SPACE;
    const char *k = strchr(plain, ch);
    if (k && ch) return keys[k - plain];
    k = strchr(shifted, ch);
    if (k && ch) { *shift = 1; return keys[k - shifted]; }
    return SDL_SCANCODE_UNKNOWN;
}

static void type_text(const char *t)
{
    for (; *t; t++) {
        int sh;
        SDL_Scancode sc = char_key(*t, &sh);
        if (sc == SDL_SCANCODE_UNKNOWN) { LOG(LOG_ALWAYS, "input: cannot type '%c'", *t); continue; }
        if (sh) { key(SDL_SCANCODE_LSHIFT, 1); msleep(20); }
        unsigned long f0 = frame_count;
        key(sc, 1);
        hold_for(40, f0);
        key(sc, 0);
        if (sh) { msleep(20); key(SDL_SCANCODE_LSHIFT, 0); }
        msleep(40);
    }
}

static void focus(int gained)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = gained ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
    e.window.windowID = SDL_GetWindowID(win);
    push(&e);
}

/* a picture of the weston screen (weston-screenshooter, a separate process in the same sandbox) and of the
   next frame's back buffer */
void host_mouse_where(int *x, int *y);
int input_mouse_captured(void);
static void shot(const char *name)
{
    int cx, cy;
    host_mouse_where(&cx, &cy);
    LOG(LOG_ALWAYS, "input: at shot %s: GetCursorPos %d,%d, SDL cursor %s, relative mouse %s, DirectInput mouse exclusive %d",
        name, cx, cy, SDL_CursorVisible() ? "shown" : "hidden", SDL_GetWindowRelativeMouseMode(win) ? "on" : "off",
        input_mouse_captured());
    const char *dir = getenv("CRYCLI_SHOTDIR");
    if (!dir || !*dir) dir = user_dir;
    char bb[1200], cmd[3000];
    snprintf(bb, sizeof bb, "%s/%s-bb.png", dir, name);
    d3d9_shot_request(bb);
    snprintf(cmd, sizeof cmd, "d=/tmp/inshot.$$; mkdir -p $d && cd $d && timeout 10 weston-screenshooter >/dev/null 2>&1; "
             "f=$(ls $d/wayland-screenshot*.png 2>/dev/null | head -1); [ -n \"$f\" ] && mv \"$f\" '%s/%s.png'; rm -rf $d",
             dir, name);
    char *argv[] = {"/bin/sh", "-c", cmd, NULL};
    pid_t pid;
    if (posix_spawn(&pid, "/bin/sh", NULL, NULL, argv, environ) == 0) {
        int st;
        waitpid(pid, &st, 0);
    }
}

/* the rest of a line after K words */
static const char *rest_after(const char *l, int k)
{
    l += strspn(l, " \t");
    for (int i = 0; i < k; i++) { l += strcspn(l, " \t"); l += strspn(l, " \t"); }
    return l;
}

static void *script_thread(void *arg)
{
    struct { long pos; int left; } loops[8];
    int depth = 0;
    const char *path = arg;
    FILE *f = fopen(path, "r");
    if (!f) { LOG(LOG_ALWAYS, "input: cannot open script %s", path); return NULL; }
    /* the window and a device first */
    for (;;) {
        win = host_sdl_window();
        int a, b, c, d, e, g;
        if (win && d3d9_present_area(&a, &b, &c, &d, &e, &g) && frame_count > 10) break;
        msleep(50);
    }
    t0 = now();
    LOG(LOG_ALWAYS, "input: script %s starts at frame %lu", path, frame_count);
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        char *h = strchr(line, '#');
        if (h) *h = 0;
        line[strcspn(line, "\r\n")] = 0;
        char cmd[32] = "", a1[256] = "", a2[256] = "", a3[64] = "";
        int n = sscanf(line, "%31s %255s %255s %63s", cmd, a1, a2, a3);
        if (n <= 0) continue;
        LOG(LOG_ALWAYS, "input: t %.2f s frame %lu: %s", now() - t0, frame_count, line);
        if (!strcmp(cmd, "wait")) msleep((int)(atof(a1) * 1000));
        else if (!strcmp(cmd, "frames") || !strcmp(cmd, "until_frames")) {
            unsigned long target = strtoul(a1, NULL, 10) + (cmd[0] == 'f' ? frame_count : 0);
            while (frame_count < target) msleep(5);
        } else if (!strcmp(cmd, "move")) {
            float wx, wy;
            if (!to_window((float)atof(a1), (float)atof(a2), &wx, &wy)) { LOG(LOG_ALWAYS, "input: no picture yet"); continue; }
            int steps = n >= 4 ? atoi(a3) : 10;
            if (steps < 1) steps = 1;
            float sx = px, sy = py;
            for (int i = 1; i <= steps; i++) {
                motion_to(sx + (wx - sx) * i / steps, sy + (wy - sy) * i / steps);
                msleep(15);
            }
        } else if (!strcmp(cmd, "click")) {
            int b = button_of(a1);
            unsigned long f0 = frame_count;
            button(b, 1);
            hold_for(60, f0);
            button(b, 0);
        } else if (!strcmp(cmd, "down")) button(button_of(a1), 1);
        else if (!strcmp(cmd, "up")) button(button_of(a1), 0);
        else if (!strcmp(cmd, "key")) key_combo(a1, n >= 3 ? atoi(a2) : 80);
        else if (!strcmp(cmd, "type")) type_text(line + strspn(line, " \t") + 4 + strspn(line + strspn(line, " \t") + 4, " \t"));
        else if (!strcmp(cmd, "wheel")) {           /* wheel N: N notches, + away from the user */
            SDL_Event e;
            memset(&e, 0, sizeof e);
            e.type = SDL_EVENT_MOUSE_WHEEL;
            e.wheel.windowID = SDL_GetWindowID(win);
            e.wheel.which = 1;
            e.wheel.y = (float)atof(a1);
            e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
            e.wheel.mouse_x = px;
            e.wheel.mouse_y = py;
            push(&e);
        }
        else if (!strcmp(cmd, "focus")) focus(!strcasecmp(a1, "gained"));
        else if (!strcmp(cmd, "shot")) {
            /* (port/client/gameplay) "%n" in the name: the running number of the picture (pictures in loops) */
            static int shots;
            char nm[300];
            const char *pc = strstr(a1, "%n");
            shots++;
            if (pc) snprintf(nm, sizeof nm, "%.*s%03d%s", (int)(pc - a1), a1, shots, pc + 2);
            else snprintf(nm, sizeof nm, "%s", a1);
            shot(nm);
        }
        else if (!strcmp(cmd, "log")) {}
        /* (port/client/gameplay) */
        else if (!strcmp(cmd, "look")) look((float)atof(a1), (float)atof(a2), n >= 4 ? atoi(a3) : 10,
                                            n >= 4 ? (int)strtol(rest_after(line, 4), NULL, 10) ?: 15 : 15);
        else if (!strcmp(cmd, "press") || !strcmp(cmd, "release")) {
            SDL_Scancode sc = scancode_of(a1);
            if (sc == SDL_SCANCODE_UNKNOWN) LOG(LOG_ALWAYS, "input: unknown key \"%s\"", a1);
            else {
                unsigned long f0 = frame_count;
                key(sc, cmd[0] == 'p');
                if (cmd[0] == 'p') hold_for(0, f0);                    /* seen down before anything else follows */
            }
        } else if (!strcmp(cmd, "hold")) key_combo(a1, atoi(a2));
        else if (!strcmp(cmd, "until_log")) until_log(rest_after(line, 2), atof(a1));
        else if (!strcmp(cmd, "console")) {
            unsigned long f0 = frame_count;
            key_combo("Grave", 80);
            hold_for(0, f0 + MIN_FRAMES);
            type_text(rest_after(line, 1));
            f0 = frame_count;
            hold_for(0, f0);
            key_combo("Return", 80);
            f0 = frame_count;
            hold_for(0, f0);
            key_combo("Grave", 80);
        } else if (!strcmp(cmd, "loop")) {
            if (depth < 8) { loops[depth].pos = ftell(f); loops[depth].left = atoi(a1); depth++; }
            else LOG(LOG_ALWAYS, "input: loops nested too deep");
        } else if (!strcmp(cmd, "endloop")) {
            if (depth > 0 && --loops[depth - 1].left > 0) fseek(f, loops[depth - 1].pos, SEEK_SET);
            else if (depth > 0) depth--;
        }
        else LOG(LOG_ALWAYS, "input: unknown action \"%s\"", cmd);
    }
    fclose(f);
    LOG(LOG_ALWAYS, "input: script done at t %.2f s frame %lu", now() - t0, frame_count);
    return NULL;
}

__attribute__((constructor)) static void input_start(void)
{
    const char *p = getenv("CRYCLI_INPUT");
    if (!p || !*p) return;
    static char path[1024];
    snprintf(path, sizeof path, "%s", p);
    pthread_t t;
    if (!pthread_create(&t, NULL, script_thread, path)) pthread_detach(t);
}
