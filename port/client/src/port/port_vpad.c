/* port_vpad.c (port/client/textpad): a VIRTUAL gamepad for tests, made with SDL's own virtual joystick facility
   (SDL_AttachVirtualJoystick, an Xbox 360 layout: SDL_JOYSTICK_TYPE_GAMEPAD, every SDL gamepad button and axis).
   Host code only; inert unless CRYCLI_VPAD names a script file. No real device is touched: SDL makes the joystick in
   memory, and from there the path is the one a real pad takes (SDL_EVENT_GAMEPAD_ADDED / _BUTTON / _AXIS in the
   runtime's host_pump, pad.c, XInput and DirectInput). The pad's rumble callback logs what reaches it, so a game's
   XInputSetState can be followed to the device.

   Script: one action per line, '#' starts a comment.
     wait SECONDS | until_frames N    as port_input.c
     attach                           the pad is plugged in (SDL_EVENT_GAMEPAD_ADDED follows)
     detach                           unplugged
     press BUTTON [MS]                down, MS milliseconds (default 120), up
     button BUTTON 0|1                BUTTON: A B X Y BACK GUIDE START LS RS LB RB UP DOWN LEFT RIGHT
     axis AXIS VALUE                  AXIS: LX LY RX RY (-32768..32767) LT RT (0 released .. 32767 full; given to
                                      SDL as the joystick axis -32768..32767 its gamepad mapping reads a trigger from)
     log TEXT
   Every action is logged ("vpad: ...") with the time and the frame count. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <pthread.h>
#include <time.h>
#include <SDL3/SDL.h>
#include "runtime.h"

void *host_sdl_window(void);

static SDL_JoystickID vid;
static SDL_Joystick *vjoy;

static void msleep(int ms) { struct timespec t = {ms / 1000, (ms % 1000) * 1000000L}; nanosleep(&t, NULL); }

static bool SDLCALL vpad_rumble(void *u, Uint16 lo, Uint16 hi)
{
    (void)u;
    static Uint16 last_lo = 1, last_hi = 1;
    static unsigned long n;
    n++;
    if (lo != last_lo || hi != last_hi || n <= 3)
        LOG(LOG_ALWAYS, "vpad: rumble reached the device: low %u high %u (frame %lu, call %lu)", lo, hi, frame_count, n);
    last_lo = lo; last_hi = hi;
    return true;
}

static int button_of(const char *s)
{
    static const char *n[] = {"A", "B", "X", "Y", "BACK", "GUIDE", "START", "LS", "RS", "LB", "RB", "UP", "DOWN", "LEFT", "RIGHT"};
    for (int i = 0; i < (int)(sizeof n / sizeof *n); i++)
        if (!strcasecmp(s, n[i])) return i;       /* (SDL_GamepadButton order) */
    return -1;
}
static int axis_of(const char *s)
{
    static const char *n[] = {"LX", "LY", "RX", "RY", "LT", "RT"};
    for (int i = 0; i < 6; i++)
        if (!strcasecmp(s, n[i])) return i;       /* (SDL_GamepadAxis order) */
    return -1;
}

static void attach(void)
{
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.vendor_id = 0x045e;                        /* (Microsoft Xbox 360 controller's ids) */
    d.product_id = 0x028e;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = 15;                             /* A B X Y BACK GUIDE START LS RS LB RB UP DOWN LEFT RIGHT */
    d.button_mask = (1u << 15) - 1;              /* (SDL's mapping for a virtual gamepad is made from these masks) */
    d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    d.name = "textpad virtual gamepad";
    d.Rumble = vpad_rumble;
    vid = SDL_AttachVirtualJoystick(&d);
    vjoy = vid ? SDL_OpenJoystick(vid) : NULL;
    char *map = vid ? SDL_GetGamepadMappingForID(vid) : NULL;
    LOG(LOG_ALWAYS, "vpad: attached: id %u, %s, is gamepad %d%s%s; mapping %s", (unsigned)vid, vjoy ? "opened" : "NOT opened",
        vid ? SDL_IsGamepad(vid) : 0, vjoy ? "" : ": ", vjoy ? "" : SDL_GetError(), map ? map : "none");
    SDL_free(map);
}

static void *vpad_thread(void *arg)
{
    const char *path = arg;
    FILE *f = fopen(path, "r");
    if (!f) { LOG(LOG_ALWAYS, "vpad: cannot open script %s", path); return NULL; }
    while (!host_sdl_window()) msleep(50);       /* (SDL is initialised with the window) */
    LOG(LOG_ALWAYS, "vpad: script %s starts at frame %lu", path, frame_count);
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char *h = strchr(line, '#');
        if (h) *h = 0;
        line[strcspn(line, "\r\n")] = 0;
        char cmd[32] = "", a1[64] = "", a2[64] = "";
        int n = sscanf(line, "%31s %63s %63s", cmd, a1, a2);
        if (n <= 0) continue;
        LOG(LOG_ALWAYS, "vpad: frame %lu: %s", frame_count, line);
        if (!strcmp(cmd, "wait")) msleep((int)(atof(a1) * 1000));
        else if (!strcmp(cmd, "until_frames")) { unsigned long t = strtoul(a1, NULL, 10); while (frame_count < t) msleep(5); }
        else if (!strcmp(cmd, "attach")) attach();
        else if (!strcmp(cmd, "detach")) {
            if (vjoy) SDL_CloseJoystick(vjoy);
            vjoy = NULL;
            if (vid) SDL_DetachVirtualJoystick(vid);
            vid = 0;
        } else if (!strcmp(cmd, "press") || !strcmp(cmd, "button")) {
            int b = button_of(a1);
            if (b < 0 || !vjoy) { LOG(LOG_ALWAYS, "vpad: no pad or no button %s", a1); continue; }
            if (cmd[0] == 'p') {
                SDL_SetJoystickVirtualButton(vjoy, b, true);
                msleep(n >= 3 ? atoi(a2) : 120);
                SDL_SetJoystickVirtualButton(vjoy, b, false);
            } else SDL_SetJoystickVirtualButton(vjoy, b, atoi(a2) != 0);
        } else if (!strcmp(cmd, "axis")) {
            int a = axis_of(a1);
            if (a < 0 || !vjoy) { LOG(LOG_ALWAYS, "vpad: no pad or no axis %s", a1); continue; }
            int v = atoi(a2);
            if (a >= 4) v = v * 2 - 32768;         /* (a trigger: 0..32767 -> -32768..32766) */
            SDL_SetJoystickVirtualAxis(vjoy, a, (Sint16)(v < -32768 ? -32768 : v > 32767 ? 32767 : v));
        } else if (!strcmp(cmd, "log")) {}
        else LOG(LOG_ALWAYS, "vpad: unknown action \"%s\"", cmd);
    }
    fclose(f);
    LOG(LOG_ALWAYS, "vpad: script done at frame %lu", frame_count);
    return NULL;
}

__attribute__((constructor)) static void vpad_start(void)
{
    const char *p = getenv("CRYCLI_VPAD");
    if (!p || !*p) return;
    static char path[1024];
    snprintf(path, sizeof path, "%s", p);
    pthread_t t;
    if (!pthread_create(&t, NULL, vpad_thread, path)) pthread_detach(t);
}
