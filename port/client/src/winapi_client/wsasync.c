/* wsasync.c: wsock32 WSAAsyncGetHostByName and WSACancelAsyncRequest (imported by the three FMOD DLLs
   for net streams). Host code only; written for this port.

   The name is resolved by the port's socket layer (port/server/src/net: gethostbyname, so the answers
   are the same: numeric addresses, "localhost" and the computer's name; other names only in a
   NET_REAL_DNS build). The result is copied into the caller's buffer as a self-contained hostent and the
   reply posted to the window as Windows does: PostMessage(hwnd, msg, task handle,
   WSAMAKEASYNCREPLY(buflen, error)) with error 0, WSAHOST_NOT_FOUND..., or WSAENOBUFS with the size
   needed in the low word. Without WSAStartup: NULL at once, WSANOTINITIALISED.
   SIMPLIFIED: the look-up runs inside the call (instant in the default build, which makes no DNS query;
   a NET_REAL_DNS build would block the caller for the query) and the reply is posted before the call
   returns; so WSACancelAsyncRequest always finds the task finished (WSAEALREADY), as Windows answers for
   a task that has completed. */
#include <pthread.h>
#include <string.h>
#include "cw.h"

#define SOCKET_ERROR 0xffffffffu
#define WSAEINVAL 10022u
#define WSAEALREADY 10037u
#define WSAENOBUFS 10055u
#define WSANOTINITIALISED 10093u

static uint32_t done_tasks[256];
static int ndone;
static uint32_t next_task = 0x0000a510u;
static pthread_mutex_t tlock = PTHREAD_MUTEX_INITIALIZER;

static uint32_t al4(uint32_t v) { return (v + 3) & ~3u; }

/* copies hostent he into buf (len bytes): needed size; written only if it fits */
static uint32_t copy_hostent(uint32_t he, uint32_t buf, uint32_t len)
{
    uint32_t name = R32(he), aliases = R32(he + 4), list = R32(he + 12);
    uint16_t alen = (uint16_t)R16(he + 10);
    uint32_t na = 0, nl = 0, need = 16;
    while (aliases && R32(aliases + 4 * na)) na++;
    while (list && R32(list + 4 * nl)) nl++;
    uint32_t o_alias = need; need += 4 * (na + 1);
    uint32_t o_list = need; need += 4 * (nl + 1);
    uint32_t o_addr = need; need += al4(alen * nl);
    uint32_t o_name = need; need += (uint32_t)strlen(gstr(name)) + 1;
    uint32_t o_astr = need;
    for (uint32_t i = 0; i < na; i++) need += (uint32_t)strlen(gstr(R32(aliases + 4 * i))) + 1;
    if (need > len) return need;
    W32(buf, buf + o_name); W32(buf + 4, buf + o_alias); W16(buf + 8, (uint16_t)R16(he + 8)); W16(buf + 10, alen);
    W32(buf + 12, buf + o_list);
    strcpy(gptr(buf + o_name), gstr(name));
    uint32_t p = buf + o_astr;
    for (uint32_t i = 0; i < na; i++) {
        const char *a = gstr(R32(aliases + 4 * i));
        strcpy(gptr(p), a);
        W32(buf + o_alias + 4 * i, p);
        p += (uint32_t)strlen(a) + 1;
    }
    W32(buf + o_alias + 4 * na, 0);
    for (uint32_t i = 0; i < nl; i++) {
        memcpy(gptr(buf + o_addr + alen * i), gptr(R32(list + 4 * i)), alen);
        W32(buf + o_list + 4 * i, buf + o_addr + alen * i);
    }
    W32(buf + o_list + 4 * nl, 0);
    return need;
}

/* WSAAsyncGetHostByName(hwnd, msg, name, buf, buflen) */
API(WSOCK32, WSAAsyncGetHostByName, 5)
{
    uint32_t hwnd = ARG(0), msg = ARG(1), name = ARG(2), buf = ARG(3), len = ARG(4);
    uint32_t he = WA_CALL(c, w_WSOCK32_gethostbyname, name);
    uint32_t err = he ? 0 : WA_CALL0(c, w_WSOCK32_WSAGetLastError);
    if (err == WSANOTINITIALISED) return 0;            /* (the error is set already) */
    if (!buf && len) { WA_CALL(c, w_WSOCK32_WSASetLastError, WSAEINVAL); return 0; }
    uint32_t lparam = err << 16;
    if (he) {
        uint32_t need = copy_hostent(he, buf, buf ? len : 0);
        if (need > len) lparam = (WSAENOBUFS << 16) | (need & 0xffff);
    }
    pthread_mutex_lock(&tlock);
    uint32_t task = next_task;
    next_task += 4;
    if (ndone == 256) memmove(done_tasks, done_tasks + 1, sizeof done_tasks - sizeof *done_tasks), ndone--;
    done_tasks[ndone++] = task;
    pthread_mutex_unlock(&tlock);
    WA_CALL(c, w_USER32_PostMessageA, hwnd, msg, task, lparam);
    LOG(LOG_API, "WSAAsyncGetHostByName(\"%s\") -> task %x, reply error %u", name ? gstr(name) : "", task, lparam >> 16);
    return task;
}

/* WSACancelAsyncRequest(task) */
API(WSOCK32, WSACancelAsyncRequest, 1)
{
    uint32_t b = galloc(256);
    uint32_t started = WA_CALL(c, w_WSOCK32_gethostname, b, 256) == 0;   /* (WSANOTINITIALISED left set if not) */
    gfree(b);
    if (!started) return SOCKET_ERROR;
    int known = 0;
    pthread_mutex_lock(&tlock);
    for (int i = 0; i < ndone; i++) if (done_tasks[i] == ARG(0)) known = 1;
    pthread_mutex_unlock(&tlock);
    WA_CALL(c, w_WSOCK32_WSASetLastError, known ? WSAEALREADY : WSAEINVAL);
    return SOCKET_ERROR;
}

/* The three FMOD DLLs import these two by ORDINAL (wsock32 #103 and #108), and the generated code calls
   w_WSOCK32_103 / w_WSOCK32_108; src/net/net_ordinals.c maps only the server's ordinals. Forwarders as there. */
void w_WSOCK32_103(CPU *c) { w_WSOCK32_WSAAsyncGetHostByName(c); }   /* WSAAsyncGetHostByName */
void w_WSOCK32_108(CPU *c) { w_WSOCK32_WSACancelAsyncRequest(c); }   /* WSACancelAsyncRequest */
