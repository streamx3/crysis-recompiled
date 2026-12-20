/* net_iocp.c: overlapped socket I/O and Windows I/O completion ports for AntiStatic's runtime.

   How completion is driven
   - An overlapped request (WSARecv, WSARecvFrom, WSASend, WSASendTo, AcceptEx) is first tried at once
     on the (host non-blocking) socket, if no earlier request of the same direction is still queued.
     If it completes, it completes as Windows does when a request finishes synchronously: the call
     returns 0 (TRUE), the OVERLAPPED record is updated, its event is set and a completion packet is
     queued to the socket's port. An immediate failure returns SOCKET_ERROR and queues nothing.
   - Otherwise the request is queued on the socket (rq: receives and AcceptEx, wq: sends, FIFO), its
     OVERLAPPED gets Internal = STATUS_PENDING and the call fails with WSA_IO_PENDING. One process-wide
     reactor thread (a host pthread, no guest CPU) waits in epoll (level-triggered) on every socket
     that has queued requests, and completes them in order when the socket becomes ready.
   - Completing writes the guest's buffers, sender address and length, then OVERLAPPED.InternalHigh
     (bytes) and Internal (NTSTATUS, last, with a release store); sets hEvent if set (low bit = do not
     queue a packet, as Windows); posts {bytes, key, OVERLAPPED*, status} to the socket's port; and
     wakes GetOverlappedResult/WSAGetOverlappedResult waiters. All of it under the socket's lock, so
     packets of one socket are queued in completion order.
   - A completion port is a handle (type H_IOCP) to a FIFO of packets with its own mutex and condition
     variable. GetQueuedCompletionStatus waits on that condition variable only: no runtime lock is held
     while blocked. In --test runs it polls and gives its turn away (det_yield) instead.
   - Locks: socket mu -> port mu, socket mu -> the runtime's klock (event_set). Never the reverse.
   - closesocket / CancelIo complete every queued request of the socket with STATUS_CANCELLED
     (GetQueuedCompletionStatus: FALSE, ERROR_OPERATION_ABORTED; WSAGetOverlappedResult:
     WSA_OPERATION_ABORTED), and the packets are still queued to the port, as on Windows.
   - kernel32 CloseHandle, CancelIo, GetOverlappedResult and DeviceIoControl exist in the runtime; they
     are extended without changing the toolkit by link-time wrapping (-Wl,--wrap=w_KERNEL32_<name>):
     socket and port handles are handled here, everything else goes to the runtime's own function.
   Written for this port; no code taken from other projects. */
#define _GNU_SOURCE
#include <errno.h>
#include <poll.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include "net_internal.h"

int sock_ioctl(Sock *s, uint32_t cmd, uint32_t argp);
extern int event_set(uint32_t h);       /* sync.c */
extern int event_reset(uint32_t h);     /* sync.c */

/* ------------------------------------------------------------------ status codes */
static const struct { int wsa; uint32_t st, win32; } stmap[] = {
    {WSA_OPERATION_ABORTED, 0xC0000120u, 995},   /* STATUS_CANCELLED -> ERROR_OPERATION_ABORTED */
    {WSAECONNRESET, 0xC000020Du, 64},            /* STATUS_CONNECTION_RESET -> ERROR_NETNAME_DELETED */
    {WSAEMSGSIZE, 0x80000005u, 234},             /* STATUS_BUFFER_OVERFLOW -> ERROR_MORE_DATA */
    {WSAECONNREFUSED, 0xC0000236u, 1225},
    {WSAENETUNREACH, 0xC000023Cu, 1231},
    {WSAEHOSTUNREACH, 0xC000023Du, 1232},
    {WSAECONNABORTED, 0xC0000241u, 1236},
};
/* other WSA codes travel as a customer-defined NTSTATUS 0xE0000000 | code (reversible) */
uint32_t ntstatus_from_wsa(int wsa)
{
    if (!wsa) return 0;
    for (size_t i = 0; i < sizeof stmap / sizeof *stmap; i++)
        if (stmap[i].wsa == wsa) return stmap[i].st;
    return 0xE0000000u | (uint32_t)wsa;
}
int wsa_from_ntstatus(uint32_t st)
{
    if (!st) return 0;
    for (size_t i = 0; i < sizeof stmap / sizeof *stmap; i++)
        if (stmap[i].st == st) return stmap[i].wsa;
    if ((st & 0xFFFF0000u) == 0xE0000000u) return (int)(st & 0xffff);
    return WSAEINVAL;
}
/* 0 if the status is not one of ours */
uint32_t win32_from_ntstatus(uint32_t st)
{
    for (size_t i = 0; i < sizeof stmap / sizeof *stmap; i++)
        if (stmap[i].st == st) return stmap[i].win32;
    if ((st & 0xFFFF0000u) == 0xE0000000u) return st & 0xffff;
    return 0;
}

/* ------------------------------------------------------------------ completion ports */
typedef struct Pkt { struct Pkt *next; uint32_t bytes, key, ov, status; } Pkt;
struct Port {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    Pkt *head, *tail;
    int closed;
    uint32_t handle;
};

static Port *port_new(void)
{
    Port *p = calloc(1, sizeof *p);
    pthread_mutex_init(&p->mu, NULL);
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&p->cv, &a);
    p->handle = handle_new(H_IOCP, p);
    return p;
}

static void port_post(Port *p, uint32_t bytes, uint32_t key, uint32_t ov, uint32_t status)
{
    Pkt *k = malloc(sizeof *k);
    k->next = NULL; k->bytes = bytes; k->key = key; k->ov = ov; k->status = status;
    pthread_mutex_lock(&p->mu);
    if (p->tail) p->tail->next = k; else p->head = k;
    p->tail = k;
    /* every waiter wakes, not one: a thread taken by a process stop while it waits here still counts as a
       waiter of the condition variable (rt_cond_wait: it parks when it wakes), and a single wake-up could
       go to it instead of the exiting thread, whose packet then stayed unseen until its time-out */
    pthread_cond_broadcast(&p->cv);
    pthread_mutex_unlock(&p->mu);
}

/* ------------------------------------------------------------------ overlapped requests */
enum { OP_RECV, OP_SEND, OP_ACCEPT, OP_CONNECT };
#define MAXBUF 16
struct Op {
    Op *next;
    int kind;
    CPU *owner;                                    /* the thread that issued it (net_process_exit) */
    uint32_t ov;
    struct iovec iov[MAXBUF];
    int niov;
    int hflags;
    uint32_t from, fromlenp, flagsp;               /* OP_RECV */
    struct sockaddr_storage to;                    /* OP_SEND */
    socklen_t tolen;
    uint32_t acc, abuf, alen, llen, rlen;          /* OP_ACCEPT */
    int connect_started;                           /* OP_CONNECT: connect() issued, waiting for writable */
    int wsa;                                       /* result */
    uint32_t bytes;
};

static pthread_mutex_t ov_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ov_cv = PTHREAD_COND_INITIALIZER;

/* s->mu held (s may be NULL for a request with no socket) */
static void complete_locked(Sock *s, uint32_t ov, int wsa, uint32_t bytes)
{
    uint32_t st = ntstatus_from_wsa(wsa);
    W32(ov + 4, bytes);
    __atomic_store_n((uint32_t *)gptr(ov), st, __ATOMIC_RELEASE);
    uint32_t ev = R32(ov + 16);
    if (ev & ~1u) event_set(ev & ~1u);
    if (s && s->port && !(ev & 1)) port_post(s->port, bytes, s->key, ov, st);
    pthread_mutex_lock(&ov_mu);
    pthread_cond_broadcast(&ov_cv);
    pthread_mutex_unlock(&ov_mu);
}

void ov_complete(Sock *s, uint32_t ov, int wsa, uint32_t bytes)
{
    pthread_mutex_lock(&s->mu);
    complete_locked(s, ov, wsa, bytes);
    pthread_mutex_unlock(&s->mu);
}

/* AcceptEx's address slots: [u32 length][the Windows sockaddr], one of llen bytes then one of rlen */
static void put_slot(uint32_t at, uint32_t cap, const struct sockaddr *sa, socklen_t sl)
{
    if (cap < 8) return;
    uint32_t lenp = at;
    W32(lenp, cap - 4);
    if (sa_to_guest(sa, sl, at + 4, lenp)) W32(lenp, 0);
}

/* one try on the non-blocking host socket: 1 done (op->wsa/bytes set), 0 would block. s->mu held */
static int op_try(Sock *s, Op *op)
{
    if (op->kind == OP_RECV) {
        struct sockaddr_storage from;
        struct msghdr m = {0};
        m.msg_iov = op->iov; m.msg_iovlen = op->niov;
        m.msg_name = &from; m.msg_namelen = sizeof from;
        ssize_t r = recvmsg(s->fd, &m, op->hflags);
        if (r < 0) {
            if (errno == EAGAIN || errno == EINTR) return 0;
            op->wsa = wsa_from_errno(errno);
            op->bytes = 0;
            return 1;
        }
        op->bytes = (uint32_t)r;
        op->wsa = (m.msg_flags & MSG_TRUNC) && s->type == SOCK_DGRAM ? WSAEMSGSIZE : 0;
        if (op->from && m.msg_namelen) {
            int e = sa_to_guest((struct sockaddr *)&from, m.msg_namelen, op->from, op->fromlenp);
            if (e && !op->wsa) op->wsa = e;
        }
        if (op->flagsp) W32(op->flagsp, op->wsa == WSAEMSGSIZE ? 0x8000u : 0);   /* MSG_PARTIAL */
        return 1;
    }
    if (op->kind == OP_CONNECT) {
        /* ConnectEx: a non-blocking connect to op->to; once connected, the optional first data is sent
           as an OP_SEND (the request completes when all of it is sent, with that byte count) */
        if (!op->connect_started) {
            op->connect_started = 1;
            if (connect(s->fd, (struct sockaddr *)&op->to, op->tolen) < 0) {
                if (errno != EINPROGRESS && errno != EINTR) {
                    op->wsa = wsa_from_errno(errno);
                    op->bytes = 0;
                    return 1;
                }
                return 0;               /* (the reactor waits for writable) */
            }
        } else {
            struct pollfd pf = {s->fd, POLLOUT, 0};
            if (poll(&pf, 1, 0) <= 0)
                return 0;               /* (woken for another queue: not connected yet) */
            int err = 0;
            socklen_t el = sizeof err;
            getsockopt(s->fd, SOL_SOCKET, SO_ERROR, &err, &el);
            if (err) {
                op->wsa = wsa_from_errno(err);
                op->bytes = 0;
                return 1;
            }
        }
        char b[80];
        LOG(LOG_API, "ConnectEx(%x): connected to %s", s->handle, sa_str((struct sockaddr *)&op->to, b, sizeof b));
        op->tolen = 0;
        op->bytes = 0;
        if (op->niov == 0 || op->iov[0].iov_len == 0) {
            op->wsa = 0;
            return 1;
        }
        op->kind = OP_SEND;             /* (then the first data, as a stream send) */
    }
    if (op->kind == OP_SEND) {
        /* a stream send completes only when everything is sent, as on Windows: what was sent so far is
           kept in op->bytes and the iovecs are advanced past it; the request stays queued meanwhile */
        for (;;) {
            struct msghdr m = {0};
            int first = 0;
            while (first < op->niov && op->iov[first].iov_len == 0) first++;
            if (first == op->niov && op->bytes) { op->wsa = 0; return 1; }
            m.msg_iov = op->iov + first; m.msg_iovlen = op->niov - first;
            if (op->tolen) { m.msg_name = &op->to; m.msg_namelen = op->tolen; }
            ssize_t r = sendmsg(s->fd, &m, op->hflags | MSG_NOSIGNAL);
            if (r < 0) {
                if (errno == EINTR) continue;
                if (errno == EAGAIN) return 0;
                op->wsa = op->bytes ? 0 : wsa_from_errno(errno);   /* (part was sent: report that part) */
                return 1;
            }
            op->bytes += (uint32_t)r;
            if (s->type != SOCK_STREAM) { op->wsa = 0; return 1; }
            size_t left = (size_t)r;
            for (int i = first; i < op->niov && left; i++) {
                size_t k = left < op->iov[i].iov_len ? left : op->iov[i].iov_len;
                op->iov[i].iov_base = (char *)op->iov[i].iov_base + k;
                op->iov[i].iov_len -= k;
                left -= k;
            }
            int done = 1;
            for (int i = 0; i < op->niov; i++) if (op->iov[i].iov_len) done = 0;
            if (done) { op->wsa = 0; return 1; }
        }
    }
    /* OP_ACCEPT */
    struct sockaddr_storage peer, me;
    socklen_t pl = sizeof peer, ml = sizeof me;
    int fd = accept4(s->fd, (struct sockaddr *)&peer, &pl, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (fd < 0) {
        if (errno == EAGAIN || errno == EINTR) return 0;
        op->wsa = wsa_from_errno(errno);
        return 1;
    }
    Sock *a = sock_peek(op->acc);
    if (!a) { close(fd); op->wsa = WSAENOTSOCK; return 1; }
    pthread_mutex_lock(&a->mu);
    int old = a->fd;
    a->fd = fd;
    pthread_mutex_unlock(&a->mu);
    if (old >= 0) close(old);
    getsockname(fd, (struct sockaddr *)&me, &ml);
    put_slot(op->abuf + op->alen, op->llen, (struct sockaddr *)&me, ml);
    put_slot(op->abuf + op->alen + op->llen, op->rlen, (struct sockaddr *)&peer, pl);
    op->bytes = 0;                      /* SIMPLIFIED: no first-data receive (dwReceiveDataLength ignored) */
    op->wsa = 0;
    char b[80];
    LOG(LOG_API, "AcceptEx(%x): %x accepted from %s", s->handle, op->acc, sa_str((struct sockaddr *)&peer, b, sizeof b));
    return 1;
}

void ops_cancel_all(Sock *s, int wsa)
{
    for (int q = 0; q < 2; q++) {
        Op **pp = q ? &s->wq : &s->rq;
        while (*pp) {
            Op *op = *pp;
            *pp = op->next;
            complete_locked(s, op->ov, wsa, 0);
            free(op);
        }
    }
}

/* PROCESS EXIT (net_process_exit): every queued request that a thread other than `keep` issued is
   completed with `wsa` (STATUS_CANCELLED: OVERLAPPED updated, event set, packet queued, as any
   cancelled request). Called by the exiting thread under the socket's lock, so a completion the
   reactor has in hand for this socket is finished first and none can start after. */
int ops_cancel_others(Sock *s, CPU *keep, int wsa)
{
    int n = 0;
    for (int q = 0; q < 2; q++) {
        Op **pp = q ? &s->wq : &s->rq;
        while (*pp) {
            Op *op = *pp;
            if (op->owner == keep) { pp = &op->next; continue; }
            *pp = op->next;
            complete_locked(s, op->ov, wsa, 0);
            free(op);
            n++;
        }
    }
    return n;
}

/* ------------------------------------------------------------------ the reactor */
static int ep = -1, wake_fd = -1;
static pthread_once_t reactor_once = PTHREAD_ONCE_INIT;

static void run_queue(Sock *s, Op **q)
{
    while (*q) {
        Op *op = *q;
        if (!op_try(s, op)) break;
        *q = op->next;
        complete_locked(s, op->ov, op->wsa, op->bytes);
        free(op);
    }
}

static void *reactor_main(void *arg)
{
    (void)arg;
    struct epoll_event ev[64];
    for (;;) {
        int n = epoll_wait(ep, ev, 64, -1);
        for (int i = 0; i < n; i++) {
            Sock *s = ev[i].data.ptr;
            if (!s) { uint64_t v; if (read(wake_fd, &v, 8) < 0) {} continue; }
            pthread_mutex_lock(&s->mu);
            if (!s->closed) {
                run_queue(s, &s->rq);
                run_queue(s, &s->wq);
            }
            reactor_update(s);
            pthread_mutex_unlock(&s->mu);
        }
    }
    return NULL;
}

static void reactor_start(void)
{
    ep = epoll_create1(EPOLL_CLOEXEC);
    wake_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    struct epoll_event e = {EPOLLIN, {.ptr = NULL}};
    epoll_ctl(ep, EPOLL_CTL_ADD, wake_fd, &e);
    pthread_t t;
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&t, &at, reactor_main, NULL))
        fatal("net: cannot start the completion thread");
    LOG(LOG_THREAD, "net: completion thread started (epoll)");
}

void reactor_update(Sock *s)
{
    uint32_t want = 0;
    if (!s->closed) want = (s->rq ? EPOLLIN : 0) | (s->wq ? EPOLLOUT : 0);
    if (want == s->ep_events) return;
    pthread_once(&reactor_once, reactor_start);
    struct epoll_event e = {want, {.ptr = s}};
    int r = epoll_ctl(ep, !s->ep_events ? EPOLL_CTL_ADD : want ? EPOLL_CTL_MOD : EPOLL_CTL_DEL, s->fd, &e);
    if (r < 0 && want) LOG(LOG_ALWAYS, "net: epoll_ctl(socket %x) failed: %s", s->handle, strerror(errno));
    s->ep_events = want;
}

/* issue: try at once if nothing of the same direction is queued, else queue. Returns 0 (done; *done
   set, result in op->wsa/bytes, packet queued) or WSA_IO_PENDING. Takes ownership of op. */
static int issue(Sock *s, Op *op, int *done_wsa, uint32_t *done_bytes)
{
    /* Windows resets the request's event when the request is issued (it is set again at completion) */
    uint32_t ev = R32(op->ov + 16);
    if (ev & ~1u) event_reset(ev & ~1u);
    op->owner = current_cpu();
    pthread_mutex_lock(&s->mu);
    Op **q = op->kind == OP_SEND || op->kind == OP_CONNECT ? &s->wq : &s->rq;
    if (!*q && op_try(s, op)) {
        int wsa = op->wsa;
        *done_wsa = wsa;
        *done_bytes = op->bytes;
        if (!wsa) complete_locked(s, op->ov, 0, op->bytes);   /* (an immediate failure queues nothing) */
        pthread_mutex_unlock(&s->mu);
        free(op);
        return 0;
    }
    W32(op->ov + 4, 0);
    __atomic_store_n((uint32_t *)gptr(op->ov), STATUS_PENDING, __ATOMIC_RELEASE);
    op->next = NULL;
    while (*q) q = &(*q)->next;
    *q = op;
    reactor_update(s);
    pthread_mutex_unlock(&s->mu);
    return WSA_IO_PENDING;
}

/* the guest's WSABUF array (u_long len; char *buf) */
static int read_bufs(uint32_t arr, uint32_t n, struct iovec *iov)
{
    if (n > MAXBUF || (n && !arr)) return -1;
    for (uint32_t i = 0; i < n; i++) {
        iov[i].iov_len = R32(arr + 8 * i);
        iov[i].iov_base = gptr(R32(arr + 8 * i + 4));
    }
    return (int)n;
}

int sock_recv_sync(Sock *s, struct iovec *iov, int niov, uint32_t wflags, struct sockaddr_storage *from,
                   socklen_t *fl, int *trunc);
int sock_send_sync(Sock *s, struct iovec *iov, int niov, uint32_t wflags, const struct sockaddr_storage *to,
                   socklen_t tl);

static int msg_flags(uint32_t f, int *h)
{
    *h = 0;
    if (f & 1) *h |= MSG_OOB;
    if (f & 2) *h |= MSG_PEEK;
    if (f & 4) *h |= MSG_DONTROUTE;
    if (f & 8) *h |= MSG_WAITALL;
    return (f & ~0xfu) ? WSAEOPNOTSUPP : 0;
}

/* WSARecv / WSARecvFrom (s, bufs, nbufs, lpBytes, lpFlags, [from, lpFromlen,] ov, completion) */
static uint32_t do_recv(CPU *c, uint32_t h, uint32_t bufs, uint32_t nbufs, uint32_t lpbytes, uint32_t lpflags,
                        uint32_t from, uint32_t fromlenp, uint32_t ov, uint32_t routine)
{
    Sock *s = sock_get(h);
    if (!s) return SOCKET_ERROR;
    int e = 0;
    uint32_t r = SOCKET_ERROR;
    Op *op = calloc(1, sizeof *op);
    op->niov = read_bufs(bufs, nbufs, op->iov);
    uint32_t wflags = lpflags ? R32(lpflags) : 0;
    if (!lpflags) e = WSAEFAULT;
    else if (op->niov < 0) e = WSAEINVAL;
    else if (from && (!fromlenp || (int32_t)R32(fromlenp) < 16)) e = WSAEFAULT;
    else if (routine) {                 /* fails: completion routines (APCs) are not supported */
        LOG(LOG_ALWAYS, "WSARecv*(%x) with a completion routine: not supported", h);
        e = WSAEOPNOTSUPP;
    } else e = msg_flags(wflags, &op->hflags);
    if (!e && ov) {
        op->kind = OP_RECV; op->ov = ov; op->from = from; op->fromlenp = fromlenp; op->flagsp = lpflags;
        int wsa = 0;
        uint32_t bytes = 0;
        int pend = issue(s, op, &wsa, &bytes);
        op = NULL;
        if (pend) e = pend;
        else if (wsa) e = wsa;
        else { if (lpbytes) W32(lpbytes, bytes); r = 0; }
    } else if (!e) {
        struct sockaddr_storage fs;
        socklen_t fl = 0;
        int trunc = 0;
        int n = sock_recv_sync(s, op->iov, op->niov, wflags, from ? &fs : NULL, &fl, &trunc);
        if (n < 0) e = -n;
        else {
            if (from && fl) e = sa_to_guest((struct sockaddr *)&fs, fl, from, fromlenp);
            if (lpbytes) W32(lpbytes, (uint32_t)n);
            W32(lpflags, trunc ? 0x8000u : 0);
            if (!e && trunc && s->type == SOCK_DGRAM) e = WSAEMSGSIZE;
            if (!e) r = 0;
        }
    }
    free(op);
    sock_put(s);
    if (e) wsa_set(e);
    return e ? SOCKET_ERROR : r;
}

/* WSASend / WSASendTo (s, bufs, nbufs, lpBytes, flags, [to, tolen,] ov, completion) */
static uint32_t do_send(CPU *c, uint32_t h, uint32_t bufs, uint32_t nbufs, uint32_t lpbytes, uint32_t flags,
                        uint32_t to, uint32_t tolen, uint32_t ov, uint32_t routine)
{
    (void)c;
    Sock *s = sock_get(h);
    if (!s) return SOCKET_ERROR;
    int e = 0;
    uint32_t r = SOCKET_ERROR;
    Op *op = calloc(1, sizeof *op);
    op->niov = read_bufs(bufs, nbufs, op->iov);
    if (op->niov < 0) e = WSAEINVAL;
    else if (routine) {
        LOG(LOG_ALWAYS, "WSASend*(%x) with a completion routine: not supported", h);
        e = WSAEOPNOTSUPP;
    } else e = msg_flags(flags, &op->hflags);
    if (!e && to) e = sa_from_guest(to, tolen, &op->to, &op->tolen);
    if (!e && ov) {
        op->kind = OP_SEND; op->ov = ov;
        int wsa = 0;
        uint32_t bytes = 0;
        int pend = issue(s, op, &wsa, &bytes);
        op = NULL;
        if (pend) e = pend;
        else if (wsa) e = wsa;
        else { if (lpbytes) W32(lpbytes, bytes); r = 0; }
    } else if (!e) {
        int n = sock_send_sync(s, op->iov, op->niov, flags, to ? &op->to : NULL, to ? op->tolen : 0);
        if (n < 0) e = -n;
        else { if (lpbytes) W32(lpbytes, (uint32_t)n); r = 0; }
    }
    free(op);
    sock_put(s);
    if (e) wsa_set(e);
    return e ? SOCKET_ERROR : r;
}

API(WS2_32, WSARecv, 7) { return do_recv(c, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), 0, 0, ARG(5), ARG(6)); }
API(WS2_32, WSARecvFrom, 9) { return do_recv(c, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8)); }
API(WS2_32, WSASend, 7) { return do_send(c, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), 0, 0, ARG(5), ARG(6)); }
API(WS2_32, WSASendTo, 9) { return do_send(c, ARG(0), ARG(1), ARG(2), ARG(3), ARG(4), ARG(5), ARG(6), ARG(7), ARG(8)); }

/* wait until an OVERLAPPED is no longer pending (no runtime lock held) */
static void ov_wait(uint32_t ov)
{
    pthread_mutex_lock(&ov_mu);
    while (__atomic_load_n((uint32_t *)gptr(ov), __ATOMIC_ACQUIRE) == STATUS_PENDING) {
        if (deterministic) {
            pthread_mutex_unlock(&ov_mu);
            det_yield();
            pthread_mutex_lock(&ov_mu);
            continue;
        }
        struct timespec t;
        clock_gettime(CLOCK_REALTIME, &t);
        t.tv_nsec += 200000000L;
        if (t.tv_nsec >= 1000000000L) { t.tv_sec++; t.tv_nsec -= 1000000000L; }
        rt_cond_timedwait(&ov_cv, &ov_mu, &t);  /* (a process stop: the thread ends its wait here) */
    }
    pthread_mutex_unlock(&ov_mu);
}

/* WSAGetOverlappedResult(s, ov, lpcbTransfer, fWait, lpdwFlags) */
API(WS2_32, WSAGetOverlappedResult, 5)
{
    uint32_t ov = ARG(1);
    if (!ov) { wsa_set(WSAEFAULT); return 0; }
    if (ARG(3)) ov_wait(ov);
    uint32_t st = __atomic_load_n((uint32_t *)gptr(ov), __ATOMIC_ACQUIRE);
    if (st == STATUS_PENDING) { wsa_set(WSA_IO_INCOMPLETE); return 0; }
    if (ARG(2)) W32(ARG(2), R32(ov + 4));
    if (ARG(4)) W32(ARG(4), st == 0x80000005u ? 0x8000u : 0);
    if (st) { wsa_set(wsa_from_ntstatus(st)); return 0; }
    return 1;
}

/* ------------------------------------------------------------------ AcceptEx (mswsock; wsock32 forwards it) */
static uint32_t do_acceptex(CPU *c)
{
    uint32_t ls = ARG(0), as = ARG(1), buf = ARG(2), rlen = ARG(3), lalen = ARG(4), ralen = ARG(5),
             lpbytes = ARG(6), ov = ARG(7);
    if (!ov) { wsa_set(WSA_INVALID_PARAMETER); return 0; }
    if (lalen < 16 + 16 || ralen < 16 + 16 || !buf) { wsa_set(WSAEFAULT); return 0; }
    Sock *s = sock_get(ls);
    if (!s) return 0;
    if (!sock_peek(as)) { sock_put(s); wsa_set(WSAENOTSOCK); return 0; }
    if (rlen) LOG(LOG_ALWAYS, "AcceptEx(%x): dwReceiveDataLength %u ignored (SIMPLIFIED: completes on accept)", ls, rlen);
    Op *op = calloc(1, sizeof *op);
    op->kind = OP_ACCEPT; op->ov = ov; op->acc = as; op->abuf = buf; op->alen = rlen; op->llen = lalen; op->rlen = ralen;
    int wsa = 0;
    uint32_t bytes = 0;
    int pend = issue(s, op, &wsa, &bytes);
    sock_put(s);
    if (pend) { wsa_set(WSA_IO_PENDING); return 0; }
    if (wsa) { wsa_set(wsa); return 0; }
    if (lpbytes) W32(lpbytes, bytes);
    return 1;
}
/* GetAcceptExSockaddrs(buf, rlen, llen, rlen2, &local, &locallen, &remote, &remotelen): void */
static uint32_t do_getacceptexsockaddrs(CPU *c)
{
    uint32_t buf = ARG(0), dl = ARG(1), ll = ARG(2);
    uint32_t l = buf + dl, r = buf + dl + ll;
    if (ARG(4)) W32(ARG(4), l + 4);
    if (ARG(5)) W32(ARG(5), R32(l));
    if (ARG(6)) W32(ARG(6), r + 4);
    if (ARG(7)) W32(ARG(7), R32(r));
    return 0;
}
API(WSOCK32, AcceptEx, 8) { return do_acceptex(c); }
API(MSWSOCK, AcceptEx, 8) { return do_acceptex(c); }
API(WSOCK32, GetAcceptExSockaddrs, 8) { return do_getacceptexsockaddrs(c); }
API(MSWSOCK, GetAcceptExSockaddrs, 8) { return do_getacceptexsockaddrs(c); }

/* ------------------------------------------------------------------ ConnectEx (only through WSAIoctl) */
/* ConnectEx(s, name, namelen, lpSendBuffer, dwSendDataLength, lpdwBytesSent, lpOverlapped): BOOL.
   As Windows: the socket must be a bound, unconnected stream socket (else WSAEINVAL; connected:
   WSAEISCONN), the OVERLAPPED is required; it completes (event, port) when connected and, if
   dwSendDataLength > 0, that data is sent, with the byte count sent. Immediate completion: TRUE and
   *lpdwBytesSent; else FALSE with ERROR_IO_PENDING. A failed connect completes with its error
   (WSAECONNREFUSED, WSAETIMEDOUT, ...). */
static uint32_t do_connectex(CPU *c)
{
    uint32_t h = ARG(0), name = ARG(1), namelen = ARG(2), sbuf = ARG(3), slen = ARG(4), lpsent = ARG(5),
             ov = ARG(6);
    if (!ov) { wsa_set(WSA_INVALID_PARAMETER); return 0; }
    Sock *s = sock_get(h);
    if (!s) return 0;
    int e = 0;
    struct sockaddr_storage me, peer;
    socklen_t ml = sizeof me, pl = sizeof peer;
    Op *op = calloc(1, sizeof *op);
    if (s->type != SOCK_STREAM) e = WSAEINVAL;
    else if (getsockname(s->fd, (struct sockaddr *)&me, &ml) < 0 ||
             (me.ss_family == AF_INET && ((struct sockaddr_in *)&me)->sin_port == 0) ||
             (me.ss_family == AF_INET6 && ((struct sockaddr_in6 *)&me)->sin6_port == 0))
        e = WSAEINVAL;                  /* (not bound: Windows requires the bind first) */
    else if (getpeername(s->fd, (struct sockaddr *)&peer, &pl) == 0) e = WSAEISCONN;
    else e = sa_from_guest(name, namelen, &op->to, &op->tolen);
    if (!e && slen) {
        if (!sbuf) e = WSAEFAULT;
        else { op->iov[0].iov_base = gptr(sbuf); op->iov[0].iov_len = slen; op->niov = 1; }
    }
    if (e) {
        free(op);
        sock_put(s);
        wsa_set(e);
        return 0;
    }
    char b[80];
    LOG(LOG_API, "ConnectEx(%x, %s, %u bytes)", h, sa_str((struct sockaddr *)&op->to, b, sizeof b), slen);
    op->kind = OP_CONNECT; op->ov = ov;
    int wsa = 0;
    uint32_t bytes = 0;
    int pend = issue(s, op, &wsa, &bytes);
    sock_put(s);
    if (pend) { wsa_set(WSA_IO_PENDING); return 0; }
    if (wsa) { wsa_set(wsa); return 0; }
    if (lpsent) W32(lpsent, bytes);
    return 1;
}
API(MSWSOCK, ConnectEx, 7) { return do_connectex(c); }

/* ------------------------------------------------------------------ WSAIoctl */
void w_MSWSOCK_ConnectEx(CPU *c);
void w_MSWSOCK_AcceptEx(CPU *c);
void w_MSWSOCK_GetAcceptExSockaddrs(CPU *c);
API(WS2_32, WSAIoctl, 9)
{
    uint32_t code = ARG(1), in = ARG(2), inlen = ARG(3), out = ARG(4), outlen = ARG(5), lpret = ARG(6),
             ov = ARG(7);
    if (ARG(8)) { wsa_set(WSAEOPNOTSUPP); return SOCKET_ERROR; }
    Sock *s = sock_get(ARG(0));
    if (!s) return SOCKET_ERROR;
    int e = 0;
    uint32_t ret = 0;
    switch (code) {
    case 0x8004667Eu:                   /* FIONBIO */
        e = inlen < 4 ? WSAEFAULT : sock_ioctl(s, code, in);
        break;
    case 0x4004667Fu: case 0x40047307u: /* FIONREAD, SIOCATMARK */
        e = outlen < 4 ? WSAEFAULT : sock_ioctl(s, code, out);
        ret = 4;
        break;
    case 0x9800000Cu:                   /* SIO_UDP_CONNRESET: Linux never reports ICMP errors on an
                                           unconnected UDP socket, so either setting already holds */
        LOG(LOG_API, "WSAIoctl(%x, SIO_UDP_CONNRESET, %u)", ARG(0), inlen >= 4 ? R32(in) : 0);
        break;
    case 0x98000004u:                   /* SIO_KEEPALIVE_VALS {onoff, time, interval}: on/off only (SIMPLIFIED) */
        if (inlen < 12) e = WSAEFAULT;
        else {
            int on = R32(in) != 0;
            if (setsockopt(s->fd, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof on) < 0) e = wsa_from_errno(errno);
        }
        break;
    case 0xC8000006u: {                 /* SIO_GET_EXTENSION_FUNCTION_POINTER */
        static const uint8_t g_acceptex[16] = {0xf1, 0x7d, 0x36, 0xb5, 0xac, 0xcb, 0xcf, 0x11, 0x95, 0xca, 0x00, 0x80, 0x5f, 0x48, 0xa1, 0x92};
        static const uint8_t g_getaddrs[16] = {0xf2, 0x7d, 0x36, 0xb5, 0xac, 0xcb, 0xcf, 0x11, 0x95, 0xca, 0x00, 0x80, 0x5f, 0x48, 0xa1, 0x92};
        /* WSAID_CONNECTEX {25a207b9-ddf3-4660-8ee9-76e58c74063e} */
        static const uint8_t g_connectex[16] = {0xb9, 0x07, 0xa2, 0x25, 0xf3, 0xdd, 0x60, 0x46, 0x8e, 0xe9, 0x76, 0xe5, 0x8c, 0x74, 0x06, 0x3e};
        if (inlen < 16 || outlen < 4) { e = WSAEFAULT; break; }
        if (!memcmp(gptr(in), g_acceptex, 16)) W32(out, thunk_addr(w_MSWSOCK_AcceptEx, "mswsock.dll!AcceptEx"));
        else if (!memcmp(gptr(in), g_getaddrs, 16)) W32(out, thunk_addr(w_MSWSOCK_GetAcceptExSockaddrs, "mswsock.dll!GetAcceptExSockaddrs"));
        else if (!memcmp(gptr(in), g_connectex, 16)) W32(out, thunk_addr(w_MSWSOCK_ConnectEx, "mswsock.dll!ConnectEx"));
        else { LOG(LOG_ALWAYS, "WSAIoctl: extension function " GUID_FMT " not supported", GUID_ARGS(in)); e = WSAEINVAL; }
        ret = 4;
        break;
    }
    default:
        LOG(LOG_ALWAYS, "WSAIoctl(%x, %#x): not supported", ARG(0), code);
        e = WSAEOPNOTSUPP;
    }
    if (!e && lpret) W32(lpret, ret);
    if (!e && ov) ov_complete(s, ov, 0, ret);
    sock_put(s);
    if (e) { wsa_set(e); return SOCKET_ERROR; }
    return 0;
}

/* ------------------------------------------------------------------ kernel32: completion ports */
/* CreateIoCompletionPort(FileHandle, ExistingCompletionPort, CompletionKey, NumberOfConcurrentThreads)
   SIMPLIFIED: NumberOfConcurrentThreads is ignored (no concurrency limit: every waiter may run). */
API(KERNEL32, CreateIoCompletionPort, 4)
{
    uint32_t fh = ARG(0), ex = ARG(1), key = ARG(2);
    Port *p = NULL;
    if (ex) {
        p = handle_get(ex, H_IOCP);
        if (!p) { set_last_error(6); return 0; }
    }
    if (fh == 0xffffffffu) {
        if (ex) { set_last_error(87); return 0; }
        p = port_new();
        LOG(LOG_API, "CreateIoCompletionPort(new, %u threads) -> %x", ARG(3), p->handle);
        return p->handle;
    }
    Sock *s = sock_peek(fh);
    if (s) {
        pthread_mutex_lock(&s->mu);
        if (s->closed || s->port) {
            pthread_mutex_unlock(&s->mu);
            set_last_error(s->closed ? 6 : 87);
            return 0;
        }
        if (!p) p = port_new();
        s->port = p;
        s->key = key;
        pthread_mutex_unlock(&s->mu);
        LOG(LOG_API, "CreateIoCompletionPort(socket %x, key %x) -> %x", fh, key, p->handle);
        return p->handle;
    }
    if (handle_type(fh) == H_FILE) {
        if (!p) p = port_new();
        LOG(LOG_ALWAYS, "CreateIoCompletionPort(file %x) -> %x: SIMPLIFIED: the file's overlapped requests "
            "complete at once (files.c) and queue no packets", fh, p->handle);
        return p->handle;
    }
    set_last_error(6);
    return 0;
}

static int port_wait(Port *p, uint32_t ms, Pkt **out)
{
    struct timespec until;
    clock_gettime(CLOCK_MONOTONIC, &until);
    if (ms != 0xffffffffu) {
        until.tv_sec += ms / 1000;
        until.tv_nsec += (long)(ms % 1000) * 1000000L;
        if (until.tv_nsec >= 1000000000L) { until.tv_sec++; until.tv_nsec -= 1000000000L; }
    }
    pthread_mutex_lock(&p->mu);
    for (;;) {
        if (p->head) {
            Pkt *k = p->head;
            p->head = k->next;
            if (!p->head) p->tail = NULL;
            pthread_mutex_unlock(&p->mu);
            *out = k;
            return 0;
        }
        if (p->closed) { pthread_mutex_unlock(&p->mu); return 735; }    /* ERROR_ABANDONED_WAIT_0 */
        if (ms == 0) break;
        if (deterministic) {            /* SIMPLIFIED: --test runs poll and give the turn away; real clock */
            pthread_mutex_unlock(&p->mu);
            det_yield();
            struct timespec t;
            clock_gettime(CLOCK_MONOTONIC, &t);
            pthread_mutex_lock(&p->mu);
            if (ms != 0xffffffffu && (t.tv_sec > until.tv_sec || (t.tv_sec == until.tv_sec && t.tv_nsec >= until.tv_nsec))) break;
            continue;
        }
        int r = ms == 0xffffffffu ? rt_cond_wait(&p->cv, &p->mu) : rt_cond_timedwait(&p->cv, &p->mu, &until);
        if (r == ETIMEDOUT && !p->head) break;
    }
    pthread_mutex_unlock(&p->mu);
    return 258;                         /* WAIT_TIMEOUT */
}

/* GetQueuedCompletionStatus(port, lpNumberOfBytes, lpCompletionKey, lpOverlapped, dwMilliseconds) */
API(KERNEL32, GetQueuedCompletionStatus, 5)
{
    Port *p = handle_get(ARG(0), H_IOCP);
    if (!p) { set_last_error(6); if (ARG(3)) W32(ARG(3), 0); return 0; }
    Pkt *k = NULL;
    int e = port_wait(p, ARG(4), &k);
    if (e) {
        if (ARG(3)) W32(ARG(3), 0);
        set_last_error((uint32_t)e);
        return 0;
    }
    if (ARG(1)) W32(ARG(1), k->bytes);
    if (ARG(2)) W32(ARG(2), k->key);
    if (ARG(3)) W32(ARG(3), k->ov);
    uint32_t st = k->status;
    free(k);
    if (st) {
        uint32_t w = win32_from_ntstatus(st);
        set_last_error(w ? w : 31);
        return 0;
    }
    return 1;
}

/* PostQueuedCompletionStatus(port, dwNumberOfBytesTransferred, dwCompletionKey, lpOverlapped) */
API(KERNEL32, PostQueuedCompletionStatus, 4)
{
    Port *p = handle_get(ARG(0), H_IOCP);
    if (!p) { set_last_error(6); return 0; }
    port_post(p, ARG(1), ARG(2), ARG(3), 0);
    return 1;
}

/* ------------------------------------------------------------------ kernel32 functions the runtime has:
   extended through -Wl,--wrap (the runtime's own function handles every other handle) */
void __real_w_KERNEL32_CloseHandle(CPU *c);
void __real_w_KERNEL32_CancelIo(CPU *c);
void __real_w_KERNEL32_GetOverlappedResult(CPU *c);
void __real_w_KERNEL32_DeviceIoControl(CPU *c);

/* (these wrappers are host code outside the runtime's API macro: they count themselves into the
   runtime, rt_enter / rt_leave, so a process stop never takes a thread holding a lock taken here) */
void __wrap_w_KERNEL32_CloseHandle(CPU *c)
{
    uint32_t h = ARG(0);
    if (sock_peek(h)) {
        rt_enter();
        int e = sock_close(h);
        if (e) set_last_error(6);
        api_return(c, !e, 1);
        rt_leave();
        return;
    }
    Port *p = handle_get(h, H_IOCP);
    if (p) {
        rt_enter();
        handle_close(h);
        pthread_mutex_lock(&p->mu);
        p->closed = 1;                  /* SIMPLIFIED: the record and its queued packets are never freed */
        pthread_cond_broadcast(&p->cv);
        pthread_mutex_unlock(&p->mu);
        LOG(LOG_API, "CloseHandle(port %x)", h);
        api_return(c, 1, 1);
        rt_leave();
        return;
    }
    __real_w_KERNEL32_CloseHandle(c);
}

/* CancelIo(handle). SIMPLIFIED: cancels every queued request of the socket, not only the calling
   thread's (CancelIoEx(h, NULL) semantics) */
void __wrap_w_KERNEL32_CancelIo(CPU *c)
{
    rt_enter();
    Sock *s = sock_peek(ARG(0)) ? sock_get(ARG(0)) : NULL;
    if (!s) { rt_leave(); __real_w_KERNEL32_CancelIo(c); return; }
    pthread_mutex_lock(&s->mu);
    ops_cancel_all(s, WSA_OPERATION_ABORTED);
    reactor_update(s);
    pthread_mutex_unlock(&s->mu);
    sock_put(s);
    api_return(c, 1, 1);
    rt_leave();
}

/* GetOverlappedResult(h, ov, lpBytes, bWait): waits for a pending socket request; statuses of ours
   are mapped here, any other goes to the runtime's function (files complete at once there) */
void __wrap_w_KERNEL32_GetOverlappedResult(CPU *c)
{
    uint32_t ov = ARG(1);
    if (!ov) { __real_w_KERNEL32_GetOverlappedResult(c); return; }
    rt_enter();
    uint32_t st = __atomic_load_n((uint32_t *)gptr(ov), __ATOMIC_ACQUIRE);
    if (st == STATUS_PENDING && ARG(3)) {
        ov_wait(ov);
        st = __atomic_load_n((uint32_t *)gptr(ov), __ATOMIC_ACQUIRE);
    }
    uint32_t w = win32_from_ntstatus(st);
    if (st == STATUS_PENDING) { set_last_error(996); api_return(c, 0, 4); rt_leave(); return; }
    if (st == 0 || w) {
        if (ARG(2)) W32(ARG(2), R32(ov + 4));
        if (w) set_last_error(w);
        api_return(c, st == 0, 4);
        rt_leave();
        return;
    }
    rt_leave();
    __real_w_KERNEL32_GetOverlappedResult(c);
}

/* DeviceIoControl on a socket: fails (ERROR_NOT_SUPPORTED); other handles: the runtime's */
void __wrap_w_KERNEL32_DeviceIoControl(CPU *c)
{
    if (sock_peek(ARG(0))) {
        rt_enter();
        LOG(LOG_ALWAYS, "DeviceIoControl(socket %x, %#x): not supported", ARG(0), ARG(1));
        set_last_error(50);
        api_return(c, 0, 8);
        rt_leave();
        return;
    }
    __real_w_KERNEL32_DeviceIoControl(c);
}
