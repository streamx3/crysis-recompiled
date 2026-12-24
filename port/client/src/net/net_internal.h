/* net_internal.h: shared declarations of the network stand-ins for AntiStatic's runtime
   (Winsock 1.1 wsock32 + Winsock 2 ws2_32 by name, mswsock AcceptEx, iphlpapi, kernel32 I/O
   completion ports). Host-side code only: no game code. See net_sock.c for the design notes. */
#pragma once
#include <stdint.h>
#include <pthread.h>
#include <sys/socket.h>
#include "runtime.h"

/* handle-table types of our own (runtime.h's enum ends at H_MISC = 7; handle_new takes any int) */
#define H_SOCKET 0x534bu
#define H_IOCP   0x4950u

/* Winsock error codes */
enum {
    WSA_IO_PENDING = 997, WSA_IO_INCOMPLETE = 996, WSA_OPERATION_ABORTED = 995, WSA_INVALID_HANDLE = 6,
    WSA_NOT_ENOUGH_MEMORY = 8, WSA_INVALID_PARAMETER = 87,
    WSAEINTR = 10004, WSAEBADF = 10009, WSAEACCES = 10013, WSAEFAULT = 10014, WSAEINVAL = 10022,
    WSAEMFILE = 10024, WSAEWOULDBLOCK = 10035, WSAEINPROGRESS = 10036, WSAEALREADY = 10037,
    WSAENOTSOCK = 10038, WSAEDESTADDRREQ = 10039, WSAEMSGSIZE = 10040, WSAEPROTOTYPE = 10041,
    WSAENOPROTOOPT = 10042, WSAEPROTONOSUPPORT = 10043, WSAESOCKTNOSUPPORT = 10044,
    WSAEOPNOTSUPP = 10045, WSAEPFNOSUPPORT = 10046, WSAEAFNOSUPPORT = 10047, WSAEADDRINUSE = 10048,
    WSAEADDRNOTAVAIL = 10049, WSAENETDOWN = 10050, WSAENETUNREACH = 10051, WSAENETRESET = 10052,
    WSAECONNABORTED = 10053, WSAECONNRESET = 10054, WSAENOBUFS = 10055, WSAEISCONN = 10056,
    WSAENOTCONN = 10057, WSAESHUTDOWN = 10058, WSAETIMEDOUT = 10060, WSAECONNREFUSED = 10061,
    WSAEHOSTDOWN = 10064, WSAEHOSTUNREACH = 10065, WSASYSNOTREADY = 10091, WSAVERNOTSUPPORTED = 10092,
    WSANOTINITIALISED = 10093, WSATYPE_NOT_FOUND = 10109, WSAHOST_NOT_FOUND = 11001,
    WSATRY_AGAIN = 11002, WSANO_RECOVERY = 11003, WSANO_DATA = 11004,
};
#define SOCKET_ERROR 0xffffffffu
#define INVALID_SOCKET 0xffffffffu
#define STATUS_PENDING 0x103u

typedef struct Port Port;
typedef struct Op Op;
typedef struct Sock {
    int fd;                     /* host socket, always O_NONBLOCK on the host */
    int af, type, proto;        /* host values */
    uint32_t handle;            /* the guest's SOCKET */
    int nonblock;               /* the guest's FIONBIO mode */
    int connecting;             /* a non-blocking connect is in progress */
    int conn_err;               /* its result (WSA code) once select/connect saw it */
    uint32_t rcvtimeo, sndtimeo;/* SO_RCVTIMEO / SO_SNDTIMEO in ms (0 = none) */
    pthread_mutex_t mu;         /* guards everything below and the op queues */
    int closed;
    int refs;                   /* the handle's own reference + blocking calls in flight */
    Port *port;                 /* associated completion port, or NULL */
    uint32_t key;               /* its completion key */
    Op *rq, *wq;                /* pending overlapped receives (and AcceptEx) / sends, FIFO */
    uint32_t ep_events;         /* what the reactor waits for now (0 = not registered) */
    struct Sock *all_next;      /* every socket ever made (net_process_exit) */
} Sock;

/* sockets (net_sock.c) */
Sock *sock_get(uint32_t h);             /* +1 ref, NULL (WSAENOTSOCK set) if not an open socket */
void sock_put(Sock *s);
Sock *sock_peek(uint32_t h);            /* no ref: the object stays allocated forever */
int wsa_from_errno(int e);
void wsa_set(int e);                    /* WSASetLastError */
int net_started(void);
/* guest sockaddr <-> host; return 0 or a WSA error */
int sa_from_guest(uint32_t g, uint32_t len, struct sockaddr_storage *ss, socklen_t *sl);
int sa_to_guest(const struct sockaddr *sa, socklen_t sl, uint32_t g, uint32_t lenp);
const char *sa_str(const struct sockaddr *sa, char *buf, size_t n);
/* wait until the fd is ready (poll events) or the timeout (ms, 0xffffffff = none) passes:
   1 ready, 0 timeout, -1 the socket was closed meanwhile; holds no lock while waiting */
int sock_wait(Sock *s, short events, uint32_t ms);
int sock_close(uint32_t h);             /* closesocket / CloseHandle on a socket */

/* overlapped I/O and completion ports (net_iocp.c) */
uint32_t ntstatus_from_wsa(int wsa);
int wsa_from_ntstatus(uint32_t st);
uint32_t win32_from_ntstatus(uint32_t st);
void ops_cancel_all(Sock *s, int wsa);  /* s->mu held */
int ops_cancel_others(Sock *s, CPU *keep, int wsa);    /* s->mu held: every request not issued by `keep`; how many */
/* ExitProcess, after the other threads of the program have stopped and before the first
   DLL_PROCESS_DETACH (the runtime's port_process_exit): the stopped threads' pending overlapped
   requests are cancelled, as Windows cancels a terminated thread's I/O, so the reactor thread has
   nothing left to complete for them */
void net_process_exit(void);
void reactor_update(Sock *s);           /* s->mu held: (re)register interest for its queues */
/* immediate completion of an overlapped request (also used by WSAIoctl) */
void ov_complete(Sock *s, uint32_t ov, int wsa, uint32_t bytes);

/* the det (--test) scheduler: a blocked thread gives its turn away (sync.c) */
extern int deterministic;
void det_yield(void);

/* host modules (net_resolve.c) */
void net_init(void);
