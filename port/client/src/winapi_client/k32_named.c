/* k32_named.c: named events and file mappings, and SetThreadExecutionState, for the client (FMOD's
   MeteredSection opens "DMS_Event_<name>" / "DMS_FileMap_<name>" with OpenEventA / OpenFileMappingA and
   creates them when that fails; the renderer calls SetThreadExecutionState). Host code only; written
   for this port.

   The runtime's CreateEventA/W and CreateFileMappingA ignore names, and its views of a mapping are
   private copies (files.c). To give names their Windows meaning without editing the runtime, the port
   links with --wrap for: w_KERNEL32_CreateEventA, w_KERNEL32_OpenEventW, w_KERNEL32_CreateFileMappingA,
   w_KERNEL32_MapViewOfFile, w_KERNEL32_UnmapViewOfFile (see the build). CreateEventW is the runtime's
   API_WEAK default and is replaced here.

   Windows behaviour reproduced (one session, one process):
   - one namespace for events and file mappings; "Local\" names are the same as the bare name,
     "Global\" names are separate; any other backslash: ERROR_PATH_NOT_FOUND; names are case sensitive
   - Create* of an existing name: a new handle to the existing object, GetLastError ERROR_ALREADY_EXISTS
     (183), the creation arguments ignored; of a name held by the other type: NULL, ERROR_INVALID_HANDLE;
     a new object: GetLastError 0 (the runtime's CreateFileMappingA left the old value)
   - Open*: NULL name ERROR_INVALID_PARAMETER, unknown ERROR_FILE_NOT_FOUND, other type
     ERROR_INVALID_HANDLE
   - a name lives while a handle to its object is open (or, for a mapping, a view is mapped)
   - every view of a mapping backed by the paging file (no file) shows the same memory, zeroed at
     creation; a paging-file mapping of size 0 fails with ERROR_INVALID_PARAMETER
   SIMPLIFIED: all views of one paging-file mapping get the same address (Windows maps each view at its
   own address; the contents are shared either way). Views of file-backed mappings stay the runtime's
   private copies. Mutexes and semaphores stay unnamed (the runtime's own; not wrapped here).
   GetProcAddress("CreateEventA") of a module that does not import it finds the runtime's unwrapped
   function (api_names table); every client module imports these statically. */
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include "cw.h"

enum { NK_EVENT = 1, NK_MAPPING = 2 };
typedef struct Named {
    struct Named *next;
    char *name;                         /* UTF-8, "Local\" removed */
    int kind;
    void *obj;                          /* the runtime's Event / Mapping object */
} Named;
typedef struct Shared {                 /* the memory of a paging-file mapping */
    struct Shared *next;
    void *obj;
    uint32_t addr, size;
    int views;
} Shared;
static Named *names;
static Shared *shared;
static pthread_mutex_t nlock = PTHREAD_MUTEX_INITIALIZER;

static int type_of(int kind) { return kind == NK_EVENT ? H_EVENT : H_MISC; }

static Shared *shared_of(const void *obj)
{
    for (Shared *s = shared; s; s = s->next)
        if (s->obj == obj) return s;
    return NULL;
}

static int alive(const Named *n)
{
    if (cw_handles_of(type_of(n->kind), n->obj)) return 1;
    if (n->kind == NK_MAPPING) {
        Shared *s = shared_of(n->obj);
        if (s && s->views) return 1;
    }
    return 0;
}

/* the live entry of a name; dead entries are dropped on the way (nlock held) */
static Named *lookup(const char *name)
{
    for (Named **pp = &names; *pp;) {
        Named *n = *pp;
        if (!alive(n)) {
            *pp = n->next;
            free(n->name);
            free(n);
            continue;
        }
        if (!strcmp(n->name, name)) return n;
        pp = &n->next;
    }
    return NULL;
}

/* a guest name (A: Windows-1252, W: UTF-16) as the namespace key; 0 = no name; -1 = bad path (error set) */
static int key_of(uint32_t g, int wide, char *out, size_t n)
{
    if (!g) return 0;
    if (wide) cw_w2u(g, out, n);
    else cw_acp2u(gstr(g), out, n);
    if (!out[0]) return 0;              /* "" creates an unnamed object */
    if (!strncmp(out, "Local\\", 6)) memmove(out, out + 6, strlen(out + 6) + 1);
    const char *rest = !strncmp(out, "Global\\", 7) ? out + 7 : out;
    if (strchr(rest, '\\')) { set_last_error(3); return -1; }   /* ERROR_PATH_NOT_FOUND */
    return 1;
}

static void remember(const char *key, int kind, void *obj)
{
    Named *n = calloc(1, sizeof *n);
    n->name = strdup(key);
    n->kind = kind;
    n->obj = obj;
    n->next = names;
    names = n;
}

/* ------------------------------------------------------------------ events */
void __real_w_KERNEL32_CreateEventA(CPU *c);
uint32_t event_create(int manual, int initial);     /* sync.c */

/* Create with a name: returns 1 and the handle in *h when this function answered (existing or error),
   0 when the caller creates the object (nlock is then held, released by create_done) */
static int create_named(int kind, const char *key, uint32_t *h)
{
    pthread_mutex_lock(&nlock);
    Named *n = lookup(key);
    if (!n) return 0;
    if (n->kind != kind) {
        *h = 0;
        set_last_error(6);              /* ERROR_INVALID_HANDLE: the name belongs to another type */
    } else {
        *h = handle_new(type_of(kind), n->obj);
        set_last_error(183);            /* ERROR_ALREADY_EXISTS */
    }
    pthread_mutex_unlock(&nlock);
    LOG(LOG_THREAD, "named %s \"%s\": %s -> %x", kind == NK_EVENT ? "event" : "mapping", key,
        *h ? "exists" : "held by another type", *h);
    return 1;
}
static void create_done(int kind, const char *key, uint32_t h)
{
    if (h) remember(key, kind, handle_get(h, type_of(kind)));
    pthread_mutex_unlock(&nlock);
}

void __wrap_w_KERNEL32_CreateEventA(CPU *c)
{
    char key[1024];
    rt_enter();
    int k = key_of(ARG(3), 0, key, sizeof key);
    if (k <= 0) {
        if (k < 0) { api_return(c, 0, 4); rt_leave(); return; }
        rt_leave();
        __real_w_KERNEL32_CreateEventA(c);
        return;
    }
    uint32_t h;
    if (create_named(NK_EVENT, key, &h)) { api_return(c, h, 4); rt_leave(); return; }
    __real_w_KERNEL32_CreateEventA(c);  /* (pops the arguments, sets error 0) */
    create_done(NK_EVENT, key, c->eax);
    rt_leave();
}

/* CreateEventW(security, manual, initial, name): replaces the runtime's API_WEAK default (no names) */
API(KERNEL32, CreateEventW, 4)
{
    char key[1024];
    int k = key_of(ARG(3), 1, key, sizeof key);
    if (k < 0) return 0;
    uint32_t h;
    if (k && create_named(NK_EVENT, key, &h)) return h;
    h = event_create(ARG(1) != 0, ARG(2) != 0);
    if (k) create_done(NK_EVENT, key, h);
    set_last_error(0);
    return h;
}

static uint32_t open_named(int kind, uint32_t g, int wide, const char *fn)
{
    char key[1024];
    if (!g) { set_last_error(87); return 0; }
    int k = key_of(g, wide, key, sizeof key);
    if (k < 0) return 0;
    if (!k) { set_last_error(2); return 0; }
    pthread_mutex_lock(&nlock);
    Named *n = lookup(key);
    uint32_t h = 0;
    if (!n) set_last_error(2);                          /* ERROR_FILE_NOT_FOUND */
    else if (n->kind != kind) set_last_error(6);        /* ERROR_INVALID_HANDLE */
    else h = handle_new(type_of(kind), n->obj);
    pthread_mutex_unlock(&nlock);
    LOG(LOG_THREAD, "%s(\"%s\") -> %x", fn, key, h);
    return h;
}

/* OpenEventA(access, inherit, name) */
API(KERNEL32, OpenEventA, 3) { return open_named(NK_EVENT, ARG(2), 0, "OpenEventA"); }
/* OpenEventW: the runtime's (always "not found") replaced through --wrap */
void __wrap_w_KERNEL32_OpenEventW(CPU *c)
{
    rt_enter();
    uint32_t h = open_named(NK_EVENT, ARG(2), 1, "OpenEventW");
    api_return(c, h, 3);
    rt_leave();
}

/* ------------------------------------------------------------------ file mappings */
void __real_w_KERNEL32_CreateFileMappingA(CPU *c);
void __real_w_KERNEL32_MapViewOfFile(CPU *c);
void __real_w_KERNEL32_UnmapViewOfFile(CPU *c);

/* CreateFileMappingA(file, security, protect, size high, size low, name) */
void __wrap_w_KERNEL32_CreateFileMappingA(CPU *c)
{
    char key[1024];
    rt_enter();
    if (ARG(0) == 0xffffffffu && !ARG(3) && !ARG(4)) {  /* paging file, size 0 */
        set_last_error(87);
        api_return(c, 0, 6);
        rt_leave();
        return;
    }
    int k = key_of(ARG(5), 0, key, sizeof key);
    if (k < 0) { api_return(c, 0, 6); rt_leave(); return; }
    uint32_t h;
    if (k && create_named(NK_MAPPING, key, &h)) { api_return(c, h, 6); rt_leave(); return; }
    __real_w_KERNEL32_CreateFileMappingA(c);
    if (c->eax) set_last_error(0);      /* (a new object: Windows clears the error; the runtime did not) */
    if (k) create_done(NK_MAPPING, key, c->eax);
    rt_leave();
}

static uint32_t open_mapping(uint32_t name, int wide)
{
    return open_named(NK_MAPPING, name, wide, wide ? "OpenFileMappingW" : "OpenFileMappingA");
}
/* OpenFileMappingA/W(access, inherit, name) */
API(KERNEL32, OpenFileMappingA, 3) { return open_mapping(ARG(2), 0); }
API(KERNEL32, OpenFileMappingW, 3) { return open_mapping(ARG(2), 1); }

/* MapViewOfFile(mapping, access, offset high, offset low, bytes) */
void __wrap_w_KERNEL32_MapViewOfFile(CPU *c)
{
    rt_enter();
    CwMapping *m = handle_get(ARG(0), H_MISC);
    if (!m || m->fd >= 0) {             /* a file's mapping (or no mapping): the runtime's copy */
        rt_leave();
        __real_w_KERNEL32_MapViewOfFile(c);
        return;
    }
    uint32_t off = ARG(3), n = ARG(4), r = 0;
    if (ARG(2) || (off & 0xffffu)) set_last_error(1132);            /* ERROR_MAPPED_ALIGNMENT */
    else if (off > m->size || (n && n > m->size - off)) set_last_error(5);   /* ERROR_ACCESS_DENIED */
    else {
        pthread_mutex_lock(&nlock);
        Shared *s = shared_of(m);
        if (!s) {
            s = calloc(1, sizeof *s);
            s->obj = m;
            s->size = m->size;
            s->addr = galloc(m->size ? m->size : 1);
            memset(gptr(s->addr), 0, m->size);
            s->next = shared;
            shared = s;
        }
        s->views++;
        r = s->addr + off;
        pthread_mutex_unlock(&nlock);
        LOG(LOG_FILE, "MapViewOfFile(%x, at %u, %u bytes): shared view %08x (%d view(s))", ARG(0), off, n, r, s->views);
    }
    api_return(c, r, 5);
    rt_leave();
}

void __wrap_w_KERNEL32_UnmapViewOfFile(CPU *c)
{
    rt_enter();
    uint32_t a = ARG(0);
    pthread_mutex_lock(&nlock);
    for (Shared **pp = &shared; *pp; pp = &(*pp)->next) {
        Shared *s = *pp;
        if (a >= s->addr && a < s->addr + (s->size ? s->size : 1)) {
            if (s->views > 0) s->views--;
            if (!s->views && !cw_handles_of(H_MISC, s->obj)) {   /* nothing refers to it any more */
                *pp = s->next;
                gfree(s->addr);
                free(s);
            }
            pthread_mutex_unlock(&nlock);
            api_return(c, 1, 1);
            rt_leave();
            return;
        }
    }
    pthread_mutex_unlock(&nlock);
    rt_leave();
    __real_w_KERNEL32_UnmapViewOfFile(c);
}

/* ------------------------------------------------------------------ SetThreadExecutionState */
/* SetThreadExecutionState(flags): the calling thread's continuous state. ES_CONTINUOUS (0x80000000) with
   ES_SYSTEM_REQUIRED 1, ES_DISPLAY_REQUIRED 2, ES_AWAYMODE_REQUIRED 0x40 replaces it; without
   ES_CONTINUOUS the call only resets the idle timers once and the state stays. Returns the previous
   state; unknown bits (ES_USER_PRESENT 4 is no longer supported either): NULL, ERROR_INVALID_PARAMETER.
   A thread starts with ES_CONTINUOUS alone (nothing required) [inferred: the value programs restore].
   SIMPLIFIED: nothing is asked of the host. SDL3, which the client's window layer runs, already keeps the
   screen saver off while its video subsystem is up (its default), which covers ES_DISPLAY_REQUIRED; a
   system-sleep request (ES_SYSTEM_REQUIRED) is not passed on. */
static __thread uint32_t exec_state = 0x80000000u;
API(KERNEL32, SetThreadExecutionState, 1)
{
    uint32_t f = ARG(0);
    if (f & ~(0x80000000u | 0x40u | 0x2u | 0x1u)) { set_last_error(87); return 0; }
    uint32_t old = exec_state;
    if (f & 0x80000000u) exec_state = f;
    LOG(LOG_API, "SetThreadExecutionState(%x) -> %x", f, old);
    return old;
}
