/* net_test.c: tests of the network stand-ins (src/net) on AntiStatic's runtime. Each test calls the
   API functions as guest code would: arguments pushed on the guest stack of a live guest CPU, buffers,
   OVERLAPPED records, WSABUFs and addresses in guest memory (galloc), results read back from there.
   harness args: TEST (T1..T15, or ALL)
   Output: one line "Tn name: detail ... PASS|FAIL". Extra guest threads (T2, T8) are host threads with
   a CPU record of their own (cpu_new), as the runtime's CreateThread makes them. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#include "runtime.h"
extern int deterministic;

#define D(a) void w_##a(CPU *c);
D(WSOCK32_WSAStartup) D(WSOCK32_WSACleanup) D(WSOCK32_WSAGetLastError) D(WSOCK32_socket) D(WSOCK32_closesocket)
D(WSOCK32_bind) D(WSOCK32_getsockname) D(WSOCK32_sendto) D(WSOCK32_recvfrom) D(WSOCK32_ioctlsocket)
D(WSOCK32_select) D(WSOCK32___WSAFDIsSet) D(WSOCK32_listen) D(WSOCK32_accept) D(WSOCK32_connect)
D(WSOCK32_send) D(WSOCK32_recv) D(WSOCK32_shutdown) D(WSOCK32_setsockopt) D(WSOCK32_gethostname)
D(WSOCK32_gethostbyname) D(WSOCK32_inet_addr) D(WSOCK32_inet_ntoa) D(WSOCK32_htons) D(WSOCK32_htonl)
D(WSOCK32_ntohs) D(WSOCK32_ntohl) D(WSOCK32_getpeername)
D(WS2_32_WSARecvFrom) D(WS2_32_WSASendTo) D(WS2_32_WSAGetOverlappedResult) D(WS2_32_getaddrinfo)
D(WS2_32_freeaddrinfo) D(WS2_32_getnameinfo) D(WS2_32_gethostbyname) D(WS2_32_ioctlsocket)
D(WSOCK32_115) D(WSOCK32_23) D(WSOCK32_2) D(WSOCK32_3) D(WSOCK32_10) D(WSOCK32_11) D(WSOCK32_12) D(WSOCK32_111)
D(WS2_32_10) D(WS2_32_11) D(WS2_32_12) D(WS2_32_115) D(WS2_32_57) D(WS2_32_WSARecv) D(WS2_32_WSASend) D(WS2_32_WSAIoctl)
D(WSOCK32_AcceptEx) D(WSOCK32_GetAcceptExSockaddrs)
D(IPHLPAPI_GetAdaptersInfo) D(IPHLPAPI_GetInterfaceInfo) D(IPHLPAPI_GetIfEntry)
D(KERNEL32_CreateIoCompletionPort) D(KERNEL32_GetQueuedCompletionStatus) D(KERNEL32_PostQueuedCompletionStatus)
D(KERNEL32_CloseHandle) D(KERNEL32_GetOverlappedResult) D(KERNEL32_GetLastError) D(KERNEL32_CreateEventA)
D(KERNEL32_WaitForSingleObject) D(KERNEL32_LoadLibraryA) D(KERNEL32_GetProcAddress) D(KERNEL32_GetModuleHandleA)

extern int harness_argc;
extern const char *harness_argv[32];
static char detail[4096];
#define DT(...) do { size_t _l = strlen(detail); snprintf(detail + _l, sizeof detail - _l, __VA_ARGS__); } while (0)
#define CHECK(cond, ...) do { if (!(cond)) { DT("[fail: %s] ", #cond); DT(__VA_ARGS__); return 0; } } while (0)

/* call a stdcall stand-in with n dword arguments on the current thread's guest stack */
static uint32_t callv(void (*fn)(CPU *), int n, const uint32_t *a)
{
    CPU *c = current_cpu();
    uint32_t keep_esp = c->esp, keep_ret = c->ret;
    uint32_t e = (c->esp - 64) & ~15u;
    for (int i = n - 1; i >= 0; i--) { e -= 4; W32(e, a[i]); }
    e -= 4;
    W32(e, 0);
    c->esp = e;
    fn(c);
    uint32_t r = c->eax;
    if (c->esp != e + 4 + 4u * (uint32_t)n) fatal("harness: wrong stack pop (%d args)", n);
    c->esp = keep_esp; c->ret = keep_ret;
    return r;
}
#define CALL(fn, ...) ({ uint32_t _a[] = {0, ##__VA_ARGS__}; callv(w_##fn, (int)(sizeof _a / 4) - 1, _a + 1); })
/* a call through a thunk address (what GetProcAddress returned) */
static uint32_t callp(uint32_t fnaddr, int n, const uint32_t *a)
{
    CPU *c = current_cpu();
    uint32_t keep_esp = c->esp, keep_ret = c->ret;
    uint32_t e = (c->esp - 64) & ~15u;
    for (int i = n - 1; i >= 0; i--) { e -= 4; W32(e, a[i]); }
    e -= 4;
    W32(e, 0);
    c->esp = e;
    if (!call_thunk(c, fnaddr)) fatal("harness: %08x is not a thunk", fnaddr);
    uint32_t r = c->eax;
    c->esp = keep_esp; c->ret = keep_ret;
    return r;
}
static uint32_t lasterr(void) { return CALL(WSOCK32_WSAGetLastError); }
static uint32_t gz(uint32_t n) { uint32_t p = galloc(n); memset(gptr(p), 0, n); return p; }
static double ms_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }

/* a sockaddr_in in guest memory: 127.0.0.1:port */
static uint32_t lo_addr(uint16_t port)
{
    uint32_t a = gz(16);
    W16(a, 2);
    W16(a + 2, (uint16_t)CALL(WSOCK32_htons, port));
    W32(a + 4, 0x0100007fu);
    return a;
}
static int startup(void)
{
    uint32_t d = gz(400);
    return CALL(WSOCK32_WSAStartup, 0x0202, d) == 0;
}
/* a UDP socket bound to 127.0.0.1:0; its port in *port */
static uint32_t udp_bound(uint16_t *port)
{
    uint32_t s = CALL(WSOCK32_socket, 2, 2, 17);
    if (s == 0xffffffffu) return s;
    if (CALL(WSOCK32_bind, s, lo_addr(0), 16) != 0) return 0xffffffffu;
    uint32_t sa = gz(16), len = gz(4);
    W32(len, 16);
    CALL(WSOCK32_getsockname, s, sa, len);
    *port = (uint16_t)CALL(WSOCK32_ntohs, R16(sa + 2));
    return s;
}
static uint32_t put(const char *s) { return gstrdup(s); }

/* a guest thread: a host thread with its own CPU record */
typedef struct { void *(*fn)(void *); void *arg; } Tstart;
static void *tramp(void *p)
{
    Tstart t = *(Tstart *)p;
    free(p);
    CPU *c = cpu_new(0x40000);
    set_current_cpu(c);
    return t.fn(t.arg);
}
static pthread_t spawn(void *(*fn)(void *), void *arg)
{
    Tstart *t = malloc(sizeof *t);
    t->fn = fn; t->arg = arg;
    pthread_t th;
    pthread_create(&th, NULL, tramp, t);
    return th;
}

/* ---------------------------------------------------------------- T1 */
static int t1(void)
{
    uint32_t d = gz(400);
    CHECK(CALL(WSOCK32_socket, 2, 2, 17) == 0xffffffffu && lasterr() == 10093, "socket before WSAStartup must fail WSANOTINITIALISED");
    CHECK(CALL(WSOCK32_WSAStartup, 0x0202, d) == 0, "WSAStartup");
    DT("wVersion=%04x desc=\"%s\" ", R16(d), gptr(d + 4));
    CHECK(R16(d) == 0x0202, "version");
    uint32_t s = CALL(WSOCK32_socket, 2, 2, 17);
    CHECK(s != 0xffffffffu && (s & 3) == 0, "socket -> %x", s);
    CHECK(CALL(WSOCK32_bind, s, lo_addr(0), 16) == 0, "bind err %u", lasterr());
    uint32_t sa = gz(16), len = gz(4);
    W32(len, 16);
    CHECK(CALL(WSOCK32_getsockname, s, sa, len) == 0, "getsockname err %u", lasterr());
    uint16_t port = (uint16_t)CALL(WSOCK32_ntohs, R16(sa + 2));
    DT("socket=%x name family=%u addr=%08x port=%u len=%u ", s, R16(sa), R32(sa + 4), port, R32(len));
    CHECK(R16(sa) == 2 && R32(sa + 4) == 0x0100007fu && port != 0 && R32(len) == 16, "name");
    CHECK(CALL(WSOCK32_closesocket, s) == 0, "closesocket");
    CHECK(CALL(WSOCK32_closesocket, s) == 0xffffffffu && lasterr() == 10038, "second closesocket must fail WSAENOTSOCK (%u)", lasterr());
    CHECK(CALL(WSOCK32_WSACleanup) == 0, "WSACleanup");
    return 1;
}

/* ---------------------------------------------------------------- T2 */
typedef struct { uint32_t s; uint16_t to; int delay_ms; } Sender;
static void *late_sender(void *p)
{
    Sender *a = p;
    usleep((useconds_t)a->delay_ms * 1000);
    uint32_t b = put("late datagram");
    CALL(WSOCK32_sendto, a->s, b, 13, 0, lo_addr(a->to), 16);
    return NULL;
}
static int t2(void)
{
    CHECK(startup(), "startup");
    uint16_t pa, pb;
    uint32_t a = udp_bound(&pa), b = udp_bound(&pb);
    CHECK(a != 0xffffffffu && b != 0xffffffffu, "sockets");
    CHECK(CALL(WSOCK32_sendto, b, put("hello"), 5, 0, lo_addr(pa), 16) == 5, "sendto err %u", lasterr());
    uint32_t buf = gz(64), from = gz(16), fl = gz(4);
    W32(fl, 16);
    uint32_t n = CALL(WSOCK32_recvfrom, a, buf, 64, 0, from, fl);
    CHECK(n == 5 && !memcmp(gptr(buf), "hello", 5), "recvfrom -> %d err %u", (int)n, lasterr());
    uint16_t fp = (uint16_t)CALL(WSOCK32_ntohs, R16(from + 2));
    CHECK(fp == pb && R32(from + 4) == 0x0100007fu, "sender %u vs %u", fp, pb);
    DT("got \"hello\" from 127.0.0.1:%u; ", fp);
    /* a blocking receive that has to wait for a datagram sent 150 ms later by another thread */
    Sender sd = {b, pa, 150};
    double t0 = ms_now();
    pthread_t th = spawn(late_sender, &sd);
    memset(gptr(buf), 0, 64);
    W32(fl, 16);
    n = CALL(WSOCK32_recvfrom, a, buf, 64, 0, from, fl);
    double el = ms_now() - t0;
    pthread_join(th, NULL);
    DT("blocking recvfrom waited %.0f ms -> %d ", el, (int)n);
    CHECK(n == 13 && !memcmp(gptr(buf), "late datagram", 13) && el >= 120, "blocking wait");
    CALL(WSOCK32_closesocket, a);
    CALL(WSOCK32_closesocket, b);
    return 1;
}

/* ---------------------------------------------------------------- T3 */
static int t3(void)
{
    CHECK(startup(), "startup");
    uint16_t pa, pb;
    uint32_t a = udp_bound(&pa), b = udp_bound(&pb);
    uint32_t one = gz(4);
    W32(one, 1);
    CHECK(CALL(WSOCK32_ioctlsocket, a, 0x8004667Eu, one) == 0, "FIONBIO");
    uint32_t buf = gz(64), from = gz(16), fl = gz(4);
    W32(fl, 16);
    uint32_t r = CALL(WSOCK32_recvfrom, a, buf, 64, 0, from, fl);
    uint32_t e = lasterr();
    DT("empty: ret=%d err=%u; ", (int)r, e);
    CHECK(r == 0xffffffffu && e == 10035, "must be WSAEWOULDBLOCK");
    CHECK(CALL(WSOCK32_sendto, b, put("nb-data"), 7, 0, lo_addr(pa), 16) == 7, "sendto");
    uint32_t avail = gz(4);
    int tries = 0;
    for (; tries < 1000; tries++) {
        W32(fl, 16);
        r = CALL(WSOCK32_recvfrom, a, buf, 64, 0, from, fl);
        if (r != 0xffffffffu || lasterr() != 10035) break;
        usleep(1000);
    }
    DT("after send: ret=%d after %d retries; ", (int)r, tries);
    CHECK(r == 7 && !memcmp(gptr(buf), "nb-data", 7), "data");
    CALL(WSOCK32_ioctlsocket, a, 0x4004667Fu, avail);
    CHECK(R32(avail) == 0, "FIONREAD after reading = %u", R32(avail));
    return 1;
}

/* ---------------------------------------------------------------- T4 */
static int t4(void)
{
    CHECK(startup(), "startup");
    uint16_t pa, pb;
    uint32_t a = udp_bound(&pa), b = udp_bound(&pb);
    uint32_t set = gz(4 + 4 * 64), tv = gz(8);
    W32(set, 1); W32(set + 4, a);
    W32(tv, 0); W32(tv + 4, 200000);
    double t0 = ms_now();
    uint32_t r = CALL(WSOCK32_select, 0, set, 0, 0, tv);
    double el = ms_now() - t0;
    DT("idle: select=%d in %.0f ms, count=%u; ", (int)r, el, R32(set));
    CHECK(r == 0 && el >= 180 && el < 1000 && R32(set) == 0, "timeout");
    CALL(WSOCK32_sendto, b, put("sel"), 3, 0, lo_addr(pa), 16);
    W32(set, 1); W32(set + 4, a);
    W32(tv, 1); W32(tv + 4, 0);
    t0 = ms_now();
    r = CALL(WSOCK32_select, 0, set, 0, 0, tv);
    el = ms_now() - t0;
    DT("ready: select=%d in %.1f ms, FD_ISSET=%u; ", (int)r, el, CALL(WSOCK32___WSAFDIsSet, a, set));
    CHECK(r == 1 && R32(set) == 1 && CALL(WSOCK32___WSAFDIsSet, a, set), "readable");
    /* writable + readable in one call: counted per set */
    uint32_t wset = gz(4 + 4 * 64);
    W32(set, 1); W32(set + 4, a);
    W32(wset, 2); W32(wset + 4, a); W32(wset + 8, b);
    r = CALL(WSOCK32_select, 0, set, wset, 0, tv);
    DT("read+write: select=%d", (int)r);
    CHECK(r == 3 && R32(wset) == 2, "3 expected");
    /* a closed socket in a set */
    W32(set, 1); W32(set + 4, 0x7ff0);
    CHECK(CALL(WSOCK32_select, 0, set, 0, 0, tv) == 0xffffffffu && lasterr() == 10038, "WSAENOTSOCK");
    return 1;
}

/* ---------------------------------------------------------------- IOCP helpers */
static uint32_t new_port(void) { return CALL(KERNEL32_CreateIoCompletionPort, 0xffffffffu, 0, 0, 0); }
typedef struct { uint32_t ov, wsabuf, buf, from, fromlen, flags, bytes; } Recv;
static Recv *recv_new(uint32_t len)
{
    Recv *r = calloc(1, sizeof *r);
    r->ov = gz(20); r->buf = gz(len); r->wsabuf = gz(8); r->from = gz(16); r->fromlen = gz(4); r->flags = gz(4); r->bytes = gz(4);
    W32(r->wsabuf, len); W32(r->wsabuf + 4, r->buf);
    return r;
}
static uint32_t recv_issue(uint32_t s, Recv *r)
{
    W32(r->fromlen, 16); W32(r->flags, 0);
    return CALL(WS2_32_WSARecvFrom, s, r->wsabuf, 1, r->bytes, r->flags, r->from, r->fromlen, r->ov, 0);
}

/* ---------------------------------------------------------------- T5 */
static int t5(void)
{
    CHECK(startup(), "startup");
    uint16_t pa, pb;
    uint32_t a = udp_bound(&pa), b = udp_bound(&pb);
    uint32_t port = new_port();
    CHECK(port, "port");
    CHECK(CALL(KERNEL32_CreateIoCompletionPort, a, port, 0x1234, 0) == port, "associate");
    CHECK(CALL(KERNEL32_CreateIoCompletionPort, a, port, 0x9999, 0) == 0, "second association must fail");
    Recv *r = recv_new(256);
    uint32_t rv = recv_issue(a, r), e = lasterr();
    DT("WSARecvFrom=%d err=%u Internal=%x; ", (int)rv, e, R32(r->ov));
    CHECK(rv == 0xffffffffu && e == 997 && R32(r->ov) == 0x103, "must be pending");
    CHECK(CALL(WSOCK32_sendto, b, put("iocp datagram"), 13, 0, lo_addr(pa), 16) == 13, "sendto");
    uint32_t n = gz(4), key = gz(4), pov = gz(4);
    uint32_t ok = CALL(KERNEL32_GetQueuedCompletionStatus, port, n, key, pov, 2000);
    uint16_t fp = (uint16_t)CALL(WSOCK32_ntohs, R16(r->from + 2));
    DT("GQCS=%u bytes=%u key=%x ov=%s data=\"%.13s\" from=%08x:%u Internal=%x InternalHigh=%u",
       ok, R32(n), R32(key), R32(pov) == r->ov ? "ours" : "OTHER", gptr(r->buf), R32(r->from + 4), fp, R32(r->ov), R32(r->ov + 4));
    CHECK(ok == 1 && R32(n) == 13 && R32(key) == 0x1234 && R32(pov) == r->ov, "packet");
    CHECK(!memcmp(gptr(r->buf), "iocp datagram", 13) && fp == pb && R32(r->from + 4) == 0x0100007fu && R32(r->fromlen) == 16, "data/sender");
    CHECK(R32(r->ov) == 0 && R32(r->ov + 4) == 13, "OVERLAPPED fields");
    uint32_t got = gz(4), fl = gz(4);
    CHECK(CALL(WS2_32_WSAGetOverlappedResult, a, r->ov, got, 0, fl) == 1 && R32(got) == 13, "WSAGetOverlappedResult");
    return 1;
}

/* ---------------------------------------------------------------- T6 */
static int t6(void)
{
    CHECK(startup(), "startup");
    uint16_t pa, pb;
    uint32_t a = udp_bound(&pa), b = udp_bound(&pb);
    uint32_t port = new_port();
    CALL(KERNEL32_CreateIoCompletionPort, a, port, 0x66, 0);
    CHECK(CALL(WSOCK32_sendto, b, put("already here"), 12, 0, lo_addr(pa), 16) == 12, "sendto");
    uint32_t avail = gz(4);
    for (int i = 0; i < 1000 && !R32(avail); i++) { CALL(WSOCK32_ioctlsocket, a, 0x4004667Fu, avail); if (!R32(avail)) usleep(1000); }
    CHECK(R32(avail) == 12, "datagram arrived (FIONREAD %u)", R32(avail));
    Recv *r = recv_new(256);
    uint32_t rv = recv_issue(a, r);
    DT("WSARecvFrom=%d bytes=%u; ", (int)rv, R32(r->bytes));
    CHECK(rv == 0 && R32(r->bytes) == 12, "immediate completion");
    uint32_t n = gz(4), key = gz(4), pov = gz(4);
    uint32_t ok = CALL(KERNEL32_GetQueuedCompletionStatus, port, n, key, pov, 1000);
    DT("GQCS=%u bytes=%u key=%x ov=%s", ok, R32(n), R32(key), R32(pov) == r->ov ? "ours" : "OTHER");
    CHECK(ok == 1 && R32(n) == 12 && R32(key) == 0x66 && R32(pov) == r->ov && !memcmp(gptr(r->buf), "already here", 12), "packet queued");
    /* and exactly one: nothing else is queued */
    CHECK(CALL(KERNEL32_GetQueuedCompletionStatus, port, n, key, pov, 50) == 0 && CALL(KERNEL32_GetLastError) == 258, "no second packet");
    return 1;
}

/* ---------------------------------------------------------------- T7 */
static int t7(void)
{
    uint32_t port = new_port();
    CHECK(port, "port");
    CHECK(CALL(KERNEL32_PostQueuedCompletionStatus, port, 77, 0xBEEF, 0x12345678) == 1, "post");
    uint32_t n = gz(4), key = gz(4), pov = gz(4);
    uint32_t ok = CALL(KERNEL32_GetQueuedCompletionStatus, port, n, key, pov, 1000);
    DT("posted: GQCS=%u bytes=%u key=%x ov=%x; ", ok, R32(n), R32(key), R32(pov));
    CHECK(ok == 1 && R32(n) == 77 && R32(key) == 0xBEEF && R32(pov) == 0x12345678, "round trip");
    W32(pov, 0xdeadbeef);
    double t0 = ms_now();
    ok = CALL(KERNEL32_GetQueuedCompletionStatus, port, n, key, pov, 150);
    double el = ms_now() - t0;
    uint32_t e = CALL(KERNEL32_GetLastError);
    DT("empty: GQCS=%u err=%u ov=%x after %.0f ms; ", ok, e, R32(pov), el);
    CHECK(ok == 0 && e == 258 && R32(pov) == 0 && el >= 140 && el < 1000, "timeout");
    ok = CALL(KERNEL32_GetQueuedCompletionStatus, port, n, key, pov, 0);
    CHECK(ok == 0 && CALL(KERNEL32_GetLastError) == 258, "zero timeout");
    CHECK(CALL(KERNEL32_GetQueuedCompletionStatus, 0x7ff0, n, key, pov, 0) == 0 && CALL(KERNEL32_GetLastError) == 6, "bad handle");
    CHECK(CALL(KERNEL32_CloseHandle, port) == 1, "CloseHandle(port)");
    return 1;
}

/* ---------------------------------------------------------------- T8 */
#define T8_N 1000
#define T8_OUT 16
static uint32_t t8_port, t8_sock;
static int t8_seen[T8_N], t8_by[2], t8_bad, t8_received;
static Recv *t8_recv[T8_OUT];
static void *t8_worker(void *arg)
{
    int me = (int)(intptr_t)arg;
    uint32_t n = gz(4), key = gz(4), pov = gz(4);
    for (;;) {
        uint32_t ok = CALL(KERNEL32_GetQueuedCompletionStatus, t8_port, n, key, pov, 0xffffffffu);
        if (ok && R32(key) == 0xDEAD) break;
        if (!ok) { __atomic_add_fetch(&t8_bad, 1, __ATOMIC_SEQ_CST); continue; }
        Recv *r = NULL;
        for (int i = 0; i < T8_OUT; i++) if (t8_recv[i]->ov == R32(pov)) r = t8_recv[i];
        if (!r || R32(n) != 4) { __atomic_add_fetch(&t8_bad, 1, __ATOMIC_SEQ_CST); continue; }
        uint32_t seq = R32(r->buf);
        if (seq < T8_N) __atomic_add_fetch(&t8_seen[seq], 1, __ATOMIC_SEQ_CST);
        else __atomic_add_fetch(&t8_bad, 1, __ATOMIC_SEQ_CST);
        __atomic_add_fetch(&t8_by[me], 1, __ATOMIC_SEQ_CST);
        __atomic_add_fetch(&t8_received, 1, __ATOMIC_SEQ_CST);
        uint32_t rv = recv_issue(t8_sock, r);           /* re-arm from the worker thread */
        if (rv != 0 && lasterr() != 997) __atomic_add_fetch(&t8_bad, 1, __ATOMIC_SEQ_CST);
    }
    return NULL;
}
static int t8(void)
{
    CHECK(startup(), "startup");
    uint16_t pa, pb;
    uint32_t a = udp_bound(&pa), b = udp_bound(&pb);
    uint32_t big = gz(4);
    W32(big, 1 << 20);
    CALL(WSOCK32_setsockopt, a, 0xffff, 0x1002, big, 4);     /* SO_RCVBUF */
    t8_sock = a;
    t8_port = new_port();
    CALL(KERNEL32_CreateIoCompletionPort, a, t8_port, 7, 0);
    for (int i = 0; i < T8_OUT; i++) {
        t8_recv[i] = recv_new(64);
        uint32_t rv = recv_issue(a, t8_recv[i]);
        CHECK(rv == 0xffffffffu && lasterr() == 997, "initial receive %d", i);
    }
    pthread_t th[2] = {spawn(t8_worker, (void *)0), spawn(t8_worker, (void *)1)};
    usleep(50000);                      /* both blocked in GQCS before the first datagram */
    uint32_t msg = gz(4), to = lo_addr(pa);
    double t0 = ms_now();
    for (int i = 0; i < T8_N; i++) {
        while (i - __atomic_load_n(&t8_received, __ATOMIC_SEQ_CST) > 64) usleep(100);   /* no loss to a full buffer */
        W32(msg, (uint32_t)i);
        if (CALL(WSOCK32_sendto, b, msg, 4, 0, to, 16) != 4) { DT("sendto %d failed %u ", i, lasterr()); return 0; }
    }
    while (__atomic_load_n(&t8_received, __ATOMIC_SEQ_CST) < T8_N && ms_now() - t0 < 20000) usleep(1000);
    double el = ms_now() - t0;
    CALL(KERNEL32_PostQueuedCompletionStatus, t8_port, 0, 0xDEAD, 0);
    CALL(KERNEL32_PostQueuedCompletionStatus, t8_port, 0, 0xDEAD, 0);
    pthread_join(th[0], NULL);
    pthread_join(th[1], NULL);
    int once = 0, dup = 0, miss = 0;
    for (int i = 0; i < T8_N; i++) { if (t8_seen[i] == 1) once++; else if (t8_seen[i] == 0) miss++; else dup++; }
    DT("%d datagrams in %.0f ms: exactly once %d, missing %d, duplicated %d, errors %d; thread 0 took %d, thread 1 took %d",
       T8_N, el, once, miss, dup, t8_bad, t8_by[0], t8_by[1]);
    CHECK(once == T8_N && !t8_bad, "every packet exactly once");
    return 1;
}

/* ---------------------------------------------------------------- T9 */
static int t9(void)
{
    CHECK(startup(), "startup");
    uint16_t pa, pc;
    uint32_t a = udp_bound(&pa), cs = udp_bound(&pc);
    uint32_t port = new_port();
    CALL(KERNEL32_CreateIoCompletionPort, a, port, 0x99, 0);
    Recv *r = recv_new(64);
    CHECK(recv_issue(a, r) == 0xffffffffu && lasterr() == 997, "pending");
    CHECK(CALL(WSOCK32_closesocket, a) == 0, "closesocket");
    uint32_t n = gz(4), key = gz(4), pov = gz(4);
    uint32_t ok = CALL(KERNEL32_GetQueuedCompletionStatus, port, n, key, pov, 1000);
    uint32_t e = CALL(KERNEL32_GetLastError);
    DT("GQCS=%u err=%u key=%x ov=%s Internal=%x; ", ok, e, R32(key), R32(pov) == r->ov ? "ours" : "OTHER", R32(r->ov));
    CHECK(ok == 0 && e == 995 && R32(pov) == r->ov && R32(key) == 0x99 && R32(r->ov) == 0xC0000120u, "aborted packet");
    uint32_t got = gz(4), fl = gz(4);
    ok = CALL(WS2_32_WSAGetOverlappedResult, a, r->ov, got, 1, fl);
    e = lasterr();
    DT("WSAGetOverlappedResult=%u err=%u; ", ok, e);
    CHECK(ok == 0 && e == 995, "WSA_OPERATION_ABORTED");
    /* an event-signalled request (no port) on another socket, waited for with GetOverlappedResult */
    Recv *q = recv_new(64);
    uint32_t ev = CALL(KERNEL32_CreateEventA, 0, 1, 0, 0);
    W32(q->ov + 16, ev);
    CHECK(recv_issue(cs, q) == 0xffffffffu && lasterr() == 997, "pending 2");
    /* (not under --test: the runtime's timed WaitForSingleObject times out there only at a frame end,
       and this harness presents no frames: the runtime's deterministic scheduler, not the net code) */
    if (!deterministic) CHECK(CALL(KERNEL32_WaitForSingleObject, ev, 50) == 0x102, "event not yet set");
    CHECK(CALL(KERNEL32_CloseHandle, cs) == 1, "CloseHandle(socket)");
    uint32_t w = CALL(KERNEL32_WaitForSingleObject, ev, 1000);
    ok = CALL(KERNEL32_GetOverlappedResult, cs, q->ov, got, 1);
    e = CALL(KERNEL32_GetLastError);
    DT("event wait=%u GetOverlappedResult=%u err=%u", w, ok, e);
    CHECK(w == 0 && ok == 0 && e == 995, "event + GetOverlappedResult");
    return 1;
}

/* ---------------------------------------------------------------- T10 */
static int t10(void)
{
    CHECK(startup(), "startup");
    uint32_t l = CALL(WSOCK32_socket, 2, 1, 6);
    CHECK(CALL(WSOCK32_bind, l, lo_addr(0), 16) == 0, "bind");
    CHECK(CALL(WSOCK32_listen, l, 5) == 0, "listen");
    uint32_t sa = gz(16), len = gz(4);
    W32(len, 16);
    CALL(WSOCK32_getsockname, l, sa, len);
    uint16_t port = (uint16_t)CALL(WSOCK32_ntohs, R16(sa + 2));
    uint32_t c = CALL(WSOCK32_socket, 2, 1, 6);
    CHECK(CALL(WSOCK32_connect, c, lo_addr(port), 16) == 0, "connect err %u", lasterr());
    uint32_t peer = gz(16), pl = gz(4);
    W32(pl, 16);
    uint32_t a = CALL(WSOCK32_accept, l, peer, pl);
    CHECK(a != 0xffffffffu, "accept err %u", lasterr());
    DT("listen port %u, accepted %x from port %u; ", port, a, CALL(WSOCK32_ntohs, R16(peer + 2)));
    CHECK(CALL(WSOCK32_send, c, put("ping"), 4, 0) == 4, "send");
    uint32_t buf = gz(64);
    CHECK(CALL(WSOCK32_recv, a, buf, 64, 0) == 4 && !memcmp(gptr(buf), "ping", 4), "recv ping");
    CHECK(CALL(WSOCK32_send, a, put("pong!"), 5, 0) == 5, "send back");
    memset(gptr(buf), 0, 64);
    CHECK(CALL(WSOCK32_recv, c, buf, 64, 0) == 5 && !memcmp(gptr(buf), "pong!", 5), "recv pong");
    W32(pl, 16);
    CHECK(CALL(WSOCK32_getpeername, c, peer, pl) == 0 && CALL(WSOCK32_ntohs, R16(peer + 2)) == port, "getpeername");
    CHECK(CALL(WSOCK32_shutdown, c, 1) == 0, "shutdown(SD_SEND)");
    uint32_t r = CALL(WSOCK32_recv, a, buf, 64, 0);
    DT("after shutdown recv=%d; ", (int)r);
    CHECK(r == 0, "EOF");
    /* a non-blocking connect to a closed port: WSAEWOULDBLOCK, then select reports it in exceptfds */
    uint32_t d = CALL(WSOCK32_socket, 2, 1, 6), one = gz(4);
    W32(one, 1);
    CALL(WSOCK32_ioctlsocket, d, 0x8004667Eu, one);
    CALL(WSOCK32_closesocket, l);
    uint32_t cr = CALL(WSOCK32_connect, d, lo_addr(port), 16), ce = lasterr();
    uint32_t ws = gz(260), es = gz(260), tv = gz(8);
    W32(ws, 1); W32(ws + 4, d); W32(es, 1); W32(es + 4, d); W32(tv, 1);
    uint32_t sr = CALL(WSOCK32_select, 0, 0, ws, es, tv);
    DT("refused connect: connect=%d err=%u select=%d write=%u except=%u", (int)cr, ce, (int)sr, R32(ws), R32(es));
    CHECK(cr == 0xffffffffu && ce == 10035 && sr == 1 && R32(ws) == 0 && R32(es) == 1, "refused");
    CALL(WSOCK32_closesocket, a);
    CALL(WSOCK32_closesocket, c);
    CALL(WSOCK32_closesocket, d);
    return 1;
}

/* ---------------------------------------------------------------- T11 */
static int t11(void)
{
    CHECK(startup(), "startup");
    uint32_t hints = gz(32), res = gz(4);
    W32(hints + 4, 2); W32(hints + 8, 2); W32(hints + 12, 17);
    uint32_t r = CALL(WS2_32_getaddrinfo, put("127.0.0.1"), put("64087"), hints, res);
    CHECK(r == 0 && R32(res), "getaddrinfo -> %u", r);
    uint32_t ai = R32(res), sa = R32(ai + 24);
    DT("getaddrinfo: family=%u socktype=%u proto=%u addrlen=%u addr=%08x port=%u next=%x; ", R32(ai + 4), R32(ai + 8),
       R32(ai + 12), R32(ai + 16), R32(sa + 4), CALL(WSOCK32_ntohs, R16(sa + 2)), R32(ai + 28));
    CHECK(R32(ai + 4) == 2 && R32(ai + 8) == 2 && R32(ai + 16) == 16 && R16(sa) == 2 && R32(sa + 4) == 0x0100007fu &&
          CALL(WSOCK32_ntohs, R16(sa + 2)) == 64087 && R32(ai + 28) == 0, "addrinfo");
    uint32_t hb = gz(64), sb = gz(16);
    uint32_t gn = CALL(WS2_32_getnameinfo, sa, 16, hb, 64, sb, 16, 0x10);
    DT("getnameinfo=%u \"%s\" \"%s\"; ", gn, gptr(hb), gptr(sb));
    CHECK(gn == 0 && !strcmp(gptr(hb), "localhost") && !strcmp(gptr(sb), "64087"), "getnameinfo");
    CALL(WS2_32_freeaddrinfo, ai);
    CHECK(CALL(WS2_32_getaddrinfo, put("no-such-host.invalid"), 0, hints, res) == 11001, "unknown name: WSAHOST_NOT_FOUND, no DNS");
    uint32_t nm = gz(256);
    CHECK(CALL(WSOCK32_gethostname, nm, 256) == 0, "gethostname");
    uint32_t he = CALL(WSOCK32_gethostbyname, nm);
    CHECK(he, "gethostbyname(own) err %u", lasterr());
    uint32_t a0 = R32(R32(R32(he + 12)));
    DT("gethostname=\"%s\" gethostbyname: name=\"%s\" type=%u len=%u addr=%08x; ", gptr(nm), gptr(R32(he)), R16(he + 8), R16(he + 10), a0);
    CHECK(R16(he + 8) == 2 && R16(he + 10) == 4 && a0 == 0x0100007fu && R32(R32(he + 12) + 4) == 0, "hostent");
    uint32_t lh = CALL(WS2_32_gethostbyname, put("localhost"));
    CHECK(lh && R32(R32(R32(lh + 12))) == 0x0100007fu, "localhost");
    CHECK(CALL(WSOCK32_gethostbyname, put("www.example.com")) == 0 && lasterr() == 11001, "no DNS");
    uint32_t ia = CALL(WSOCK32_inet_addr, put("10.1.2.3"));
    uint32_t s = CALL(WSOCK32_inet_ntoa, ia);
    DT("inet_addr=%08x inet_ntoa=\"%s\" htons=%04x htonl=%08x ntohs=%04x ntohl=%08x; ", ia, gptr(s), CALL(WSOCK32_htons, 0x1234),
       CALL(WSOCK32_htonl, 0x11223344), CALL(WSOCK32_ntohs, 0x3412), CALL(WSOCK32_ntohl, 0x44332211));
    CHECK(ia == 0x0302010au && !strcmp(gptr(s), "10.1.2.3") && CALL(WSOCK32_inet_addr, put("1.2.3.256")) == 0xffffffffu, "inet");
    CHECK(CALL(WSOCK32_htons, 0x1234) == 0x3412 && CALL(WSOCK32_htonl, 0x11223344) == 0x44332211 &&
          CALL(WSOCK32_ntohs, 0x3412) == 0x1234 && CALL(WSOCK32_ntohl, 0x44332211) == 0x11223344, "byte order");
    /* the dynamic path CryNetwork uses: GetModuleHandle/LoadLibrary("ws2_32") + GetProcAddress */
    uint32_t m = CALL(KERNEL32_LoadLibraryA, put("ws2_32.dll"));
    uint32_t mh = CALL(KERNEL32_GetModuleHandleA, put("WS2_32"));
    uint32_t pga = CALL(KERNEL32_GetProcAddress, m, put("getaddrinfo")), pfa = CALL(KERNEL32_GetProcAddress, m, put("freeaddrinfo"));
    CHECK(CALL(KERNEL32_GetProcAddress, m, put("getnameinfo")), "getnameinfo by GetProcAddress (wspiapi.h wants all three)");
    DT("LoadLibrary(ws2_32)=%x GetModuleHandle=%x getaddrinfo=%x freeaddrinfo=%x wsock32=%x; ", m, mh, pga, pfa,
       CALL(KERNEL32_GetModuleHandleA, put("wsock32.dll")));
    CHECK(m && m == mh && pga && pfa && CALL(KERNEL32_GetModuleHandleA, put("wsock32.dll")), "dynamic load");
    uint32_t args[4] = {put("localhost"), 0, 0, res};
    r = callp(pga, 4, args);
    CHECK(r == 0 && R32(R32(R32(res) + 24) + 4) == 0x0100007fu, "getaddrinfo through GetProcAddress -> %u", r);
    uint32_t fa[1] = {R32(res)};
    callp(pfa, 1, fa);
    DT("called through the pointers: ok");
    return 1;
}

/* ---------------------------------------------------------------- T12 */
static int t12(void)
{
    uint32_t buf = gz(4096), sz = gz(4);
    W32(sz, 4096);
    uint32_t r1 = CALL(IPHLPAPI_GetAdaptersInfo, buf, sz);
    W32(sz, 0);
    uint32_t r2 = CALL(IPHLPAPI_GetAdaptersInfo, 0, sz);
    uint32_t r3 = CALL(IPHLPAPI_GetInterfaceInfo, buf, sz);
    uint32_t row = gz(860);
    W32(row + 512, 1);                  /* MIB_IFROW.dwIndex */
    uint32_t r4 = CALL(IPHLPAPI_GetIfEntry, row);
    uint32_t m = CALL(KERNEL32_LoadLibraryA, put("iphlpapi.dll"));
    uint32_t p = CALL(KERNEL32_GetProcAddress, m, put("GetAdaptersInfo"));
    W32(sz, 4096);
    uint32_t a[2] = {buf, sz};
    uint32_t r5 = p ? callp(p, 2, a) : 0xffffffffu;
    DT("GetAdaptersInfo=%u, again with NULL=%u, GetInterfaceInfo=%u, GetIfEntry(1)=%u, through GetProcAddress=%u (no adapters, consistently)",
       r1, r2, r3, r4, r5);
    CHECK(r1 == 232 && r2 == 232 && r3 == 232 && r4 == 13 && r5 == 232, "consistent empty list");
    return 1;
}

/* ---------------------------------------------------------------- T13 */
/* CryNetwork imports all 35 wsock32 functions BY ORDINAL and IntelLaptopGaming its 5 ws2_32 ones too
   (pefile: import_by_ordinal); the translator binds them to w_WSOCK32_<n> / w_WS2_32_<n>. These must be the
   real implementations, not the runtime's weak "no network" ordinal stand-ins (winmisc.c), and ws2_32's
   numbering (10 ioctlsocket, 11 inet_addr, 12 inet_ntoa) differs from wsock32's (10 inet_addr, 11 inet_ntoa,
   12 ioctlsocket). */
static int t13(void)
{
    uint32_t d = gz(400);
    uint32_t r = CALL(WSOCK32_115, 0x0101, d);
    DT("wsock32 #115 WSAStartup=%u (old stand-in: 10091); ", r);
    CHECK(r == 0, "WSAStartup by ordinal");
    uint32_t s = CALL(WSOCK32_23, 2, 2, 17);
    CHECK(s != 0xffffffffu, "#23 socket err %u", CALL(WSOCK32_111));
    CHECK(CALL(WSOCK32_2, s, lo_addr(0), 16) == 0, "#2 bind");
    /* (inet_ntoa's buffer is per thread and reused by the next call, as on Windows: copy each result) */
    char nt[32], nt2[32];
    uint32_t ia = CALL(WSOCK32_10, put("192.168.7.9"));
    snprintf(nt, sizeof nt, "%s", gptr(CALL(WSOCK32_11, ia)));
    uint32_t ia2 = CALL(WS2_32_11, put("10.0.0.1"));
    snprintf(nt2, sizeof nt2, "%s", gptr(CALL(WS2_32_12, ia2)));
    uint32_t one = gz(4), avail = gz(4);
    W32(one, 1);
    uint32_t i1 = CALL(WSOCK32_12, s, 0x8004667Eu, one), i2 = CALL(WS2_32_10, s, 0x4004667Fu, avail);
    uint32_t nm = gz(64);
    uint32_t gh = CALL(WS2_32_57, nm, 64);
    DT("wsock32 #10/#11 -> %08x \"%s\"; ws2_32 #11/#12 -> %08x \"%s\"; wsock32 #12 ioctlsocket=%u ws2_32 #10 ioctlsocket=%u; ws2_32 #57 gethostname=%u \"%s\"",
       ia, nt, ia2, nt2, i1, i2, gh, gptr(nm));
    CHECK(ia == 0x0907a8c0u && !strcmp(nt, "192.168.7.9") && ia2 == 0x0100000au && !strcmp(nt2, "10.0.0.1"), "inet by ordinal");
    CHECK(i1 == 0 && i2 == 0 && gh == 0, "ioctlsocket/gethostname by ordinal");
    CHECK(CALL(WSOCK32_3, s) == 0, "#3 closesocket");
    return 1;
}

/* ---------------------------------------------------------------- T14 */
/* overlapped TCP through a port: AcceptEx (via WSAIoctl's extension pointer too), WSASend, WSARecv */
static int t14(void)
{
    CHECK(startup(), "startup");
    uint32_t l = CALL(WSOCK32_socket, 2, 1, 6), as = CALL(WSOCK32_socket, 2, 1, 6);
    CHECK(CALL(WSOCK32_bind, l, lo_addr(0), 16) == 0 && CALL(WSOCK32_listen, l, 5) == 0, "listen");
    uint32_t sa = gz(16), len = gz(4);
    W32(len, 16);
    CALL(WSOCK32_getsockname, l, sa, len);
    uint16_t port = (uint16_t)CALL(WSOCK32_ntohs, R16(sa + 2));
    uint32_t iocp = new_port();
    CALL(KERNEL32_CreateIoCompletionPort, l, iocp, 0x11, 0);
    /* the extension function pointer, as Winsock 2 programs get AcceptEx */
    uint32_t guid = gz(16), fp = gz(4), ret = gz(4);
    static const uint8_t g[16] = {0xf1, 0x7d, 0x36, 0xb5, 0xac, 0xcb, 0xcf, 0x11, 0x95, 0xca, 0x00, 0x80, 0x5f, 0x48, 0xa1, 0x92};
    memcpy(gptr(guid), g, 16);
    CHECK(CALL(WS2_32_WSAIoctl, l, 0xC8000006u, guid, 16, fp, 4, ret, 0, 0) == 0 && R32(fp), "extension pointer");
    uint32_t ov = gz(20), buf = gz(256), got = gz(4);
    uint32_t aa[8] = {l, as, buf, 0, 32, 32, got, ov};
    uint32_t r = callp(R32(fp), 8, aa), e = lasterr();
    DT("AcceptEx (via pointer)=%u err=%u; ", r, e);
    CHECK(r == 0 && e == 997, "AcceptEx pending");
    uint32_t c = CALL(WSOCK32_socket, 2, 1, 6);
    CHECK(CALL(WSOCK32_connect, c, lo_addr(port), 16) == 0, "connect");
    uint32_t n = gz(4), key = gz(4), pov = gz(4);
    uint32_t ok = CALL(KERNEL32_GetQueuedCompletionStatus, iocp, n, key, pov, 2000);
    CHECK(ok == 1 && R32(key) == 0x11 && R32(pov) == ov, "accept completion ok=%u key=%x", ok, R32(key));
    uint32_t lp = gz(4), ll = gz(4), rp = gz(4), rl = gz(4);
    CALL(WSOCK32_GetAcceptExSockaddrs, buf, 0, 32, 32, lp, ll, rp, rl);
    uint32_t cn = gz(16), cl = gz(4);
    W32(cl, 16);
    CALL(WSOCK32_getsockname, c, cn, cl);
    DT("accepted: local port %u, remote port %u (client's %u); ", CALL(WSOCK32_ntohs, R16(R32(lp) + 2)), CALL(WSOCK32_ntohs, R16(R32(rp) + 2)),
       CALL(WSOCK32_ntohs, R16(cn + 2)));
    CHECK(CALL(WSOCK32_ntohs, R16(R32(lp) + 2)) == port && R16(R32(rp) + 2) == R16(cn + 2), "AcceptEx addresses");
    /* the accepted socket on its own port key: overlapped WSARecv pending, client sends, then WSASend back */
    CHECK(CALL(KERNEL32_CreateIoCompletionPort, as, iocp, 0x22, 0) == iocp, "associate accepted");
    uint32_t rov = gz(20), rbuf = gz(64), wb = gz(8), fl = gz(4), bytes = gz(4);
    W32(wb, 64); W32(wb + 4, rbuf);
    r = CALL(WS2_32_WSARecv, as, wb, 1, bytes, fl, rov, 0);
    CHECK(r == 0xffffffffu && lasterr() == 997, "WSARecv pending");
    CHECK(CALL(WSOCK32_send, c, put("over tcp"), 8, 0) == 8, "client send");
    ok = CALL(KERNEL32_GetQueuedCompletionStatus, iocp, n, key, pov, 2000);
    DT("WSARecv completion ok=%u key=%x bytes=%u \"%.8s\"; ", ok, R32(key), R32(n), gptr(rbuf));
    CHECK(ok == 1 && R32(key) == 0x22 && R32(pov) == rov && R32(n) == 8 && !memcmp(gptr(rbuf), "over tcp", 8), "WSARecv");
    uint32_t sov = gz(20), sb = gz(8);
    W32(sb, 5); W32(sb + 4, put("reply"));
    r = CALL(WS2_32_WSASend, as, sb, 1, bytes, 0, sov, 0);
    ok = CALL(KERNEL32_GetQueuedCompletionStatus, iocp, n, key, pov, 2000);
    uint32_t cb = gz(16);
    uint32_t cr = CALL(WSOCK32_recv, c, cb, 16, 0);
    DT("WSASend=%u completion ok=%u bytes=%u; client got %d \"%.5s\"", r, ok, R32(n), (int)cr, gptr(cb));
    CHECK((r == 0 || lasterr() == 997) && ok == 1 && R32(pov) == sov && R32(n) == 5 && cr == 5 && !memcmp(gptr(cb), "reply", 5), "WSASend");
    return 1;
}

/* ---------------------------------------------------------------- T15 */
/* an overlapped stream send far larger than the socket buffers: it stays pending and completes once,
   with every byte sent, while another thread reads (Windows completes stream sends in full) */
#define T15_LEN (8u << 20)
static uint32_t t15_c, t15_buf;
static uint32_t t15_got, t15_bad;
static void *t15_reader(void *arg)
{
    (void)arg;
    uint32_t b = gz(65536);
    while (t15_got < T15_LEN) {
        uint32_t n = CALL(WSOCK32_recv, t15_c, b, 65536, 0);
        if (n == 0 || n == 0xffffffffu) break;
        for (uint32_t i = 0; i < n; i++) if ((uint8_t)gptr(b)[i] != (uint8_t)((t15_got + i) * 7)) { t15_bad++; break; }
        t15_got += n;
    }
    return NULL;
}
static int t15(void)
{
    CHECK(startup(), "startup");
    uint32_t l = CALL(WSOCK32_socket, 2, 1, 6);
    CHECK(CALL(WSOCK32_bind, l, lo_addr(0), 16) == 0 && CALL(WSOCK32_listen, l, 5) == 0, "listen");
    uint32_t sa = gz(16), len = gz(4);
    W32(len, 16);
    CALL(WSOCK32_getsockname, l, sa, len);
    t15_c = CALL(WSOCK32_socket, 2, 1, 6);
    uint32_t to = lo_addr((uint16_t)CALL(WSOCK32_ntohs, R16(sa + 2)));
    CHECK(CALL(WSOCK32_connect, t15_c, to, 16) == 0, "connect");
    uint32_t a = CALL(WSOCK32_accept, l, 0, 0);
    uint32_t iocp = new_port();
    CALL(KERNEL32_CreateIoCompletionPort, a, iocp, 0x15, 0);
    t15_buf = galloc(T15_LEN);
    for (uint32_t i = 0; i < T15_LEN; i++) gptr(t15_buf)[i] = (char)(i * 7);
    uint32_t wb = gz(16), ov = gz(20), bytes = gz(4);
    W32(wb, T15_LEN / 2); W32(wb + 4, t15_buf); W32(wb + 8, T15_LEN / 2); W32(wb + 12, t15_buf + T15_LEN / 2);
    uint32_t r = CALL(WS2_32_WSASend, a, wb, 2, bytes, 0, ov, 0), e = lasterr();
    DT("WSASend(8 MB in 2 WSABUFs)=%d err=%u Internal=%x; ", (int)r, e, R32(ov));
    CHECK(r == 0xffffffffu && e == 997, "must pend (8 MB exceeds the loopback buffers)");
    pthread_t th = spawn(t15_reader, NULL);
    uint32_t n = gz(4), key = gz(4), pov = gz(4);
    uint32_t ok = CALL(KERNEL32_GetQueuedCompletionStatus, iocp, n, key, pov, 20000);
    pthread_join(th, NULL);
    uint32_t again = CALL(KERNEL32_GetQueuedCompletionStatus, iocp, n + 0, key, pov, 50);
    DT("GQCS=%u bytes=%u key=%x; reader got %u bytes, %u mismatches; extra packet=%u", ok, R32(n), R32(key), t15_got, t15_bad, again);
    CHECK(ok == 1 && R32(n) == T15_LEN && R32(key) == 0x15 && t15_got == T15_LEN && !t15_bad && !again, "complete in full, once");
    return 1;
}

/* ---------------------------------------------------------------- T16 */
/* ConnectEx through WSAIoctl's extension pointer (CryNetwork's TCP connect path 0x395a13ad): rules
   (unbound socket -> WSAEINVAL), a connect with first data completing on a port with the byte count,
   the peer receiving that data, and a refused connect completing with ERROR_CONNECTION_REFUSED */
static int t16(void)
{
    CHECK(startup(), "startup");
    uint32_t l = CALL(WSOCK32_socket, 2, 1, 6);
    CHECK(CALL(WSOCK32_bind, l, lo_addr(0), 16) == 0 && CALL(WSOCK32_listen, l, 5) == 0, "listen");
    uint32_t sa = gz(16), len = gz(4);
    W32(len, 16);
    CALL(WSOCK32_getsockname, l, sa, len);
    uint16_t port = (uint16_t)CALL(WSOCK32_ntohs, R16(sa + 2));
    uint32_t c = CALL(WSOCK32_socket, 2, 1, 6);
    uint32_t guid = gz(16), fp = gz(4), ret = gz(4);
    static const uint8_t g[16] = {0xb9, 0x07, 0xa2, 0x25, 0xf3, 0xdd, 0x60, 0x46, 0x8e, 0xe9, 0x76, 0xe5, 0x8c, 0x74, 0x06, 0x3e};
    memcpy(gptr(guid), g, 16);
    CHECK(CALL(WS2_32_WSAIoctl, c, 0xC8000006u, guid, 16, fp, 4, ret, 0, 0) == 0 && R32(fp) && R32(ret) == 4, "extension pointer");
    uint32_t ov = gz(20), sent = gz(4), data = put("hello-cx");
    uint32_t a1[7] = {c, lo_addr(port), 16, data, 8, sent, ov};
    uint32_t r = callp(R32(fp), 7, a1), e = lasterr();
    DT("unbound: ConnectEx=%u err=%u; ", r, e);
    CHECK(r == 0 && e == 10022, "unbound socket must fail with WSAEINVAL");
    CHECK(CALL(WSOCK32_bind, c, lo_addr(0), 16) == 0, "bind client");
    uint32_t iocp = new_port();
    CHECK(CALL(KERNEL32_CreateIoCompletionPort, c, iocp, 0x16, 0) == iocp, "associate");
    r = callp(R32(fp), 7, a1); e = lasterr();
    DT("ConnectEx=%u err=%u; ", r, e);
    CHECK(r == 1 || e == 997, "pending or immediate");
    uint32_t n = gz(4), key = gz(4), pov = gz(4);
    uint32_t ok = CALL(KERNEL32_GetQueuedCompletionStatus, iocp, n, key, pov, 2000);
    DT("completion ok=%u key=%x bytes=%u Internal=%x; ", ok, R32(key), R32(n), R32(ov));
    CHECK(ok == 1 && R32(key) == 0x16 && R32(pov) == ov && R32(n) == 8 && R32(ov) == 0 && R32(ov + 4) == 8, "connect completion");
    uint32_t a = CALL(WSOCK32_accept, l, 0, 0), rb = gz(16);
    uint32_t got = CALL(WSOCK32_recv, a, rb, 16, 0);
    DT("peer got %d \"%.8s\"; ", (int)got, gptr(rb));
    CHECK(got == 8 && !memcmp(gptr(rb), "hello-cx", 8), "first data");
    uint32_t a2[7] = {c, lo_addr(port), 16, 0, 0, sent, gz(20)};
    r = callp(R32(fp), 7, a2); e = lasterr();
    DT("again on the connected socket: %u err=%u; ", r, e);
    CHECK(r == 0 && e == 10056, "connected socket must fail with WSAEISCONN");
    /* refused: a port nobody listens on (the listener's, after closing it) */
    CHECK(CALL(WSOCK32_closesocket, l) == 0, "close listener");
    uint32_t c2 = CALL(WSOCK32_socket, 2, 1, 6), ov2 = gz(20);
    CHECK(CALL(WSOCK32_bind, c2, lo_addr(0), 16) == 0, "bind c2");
    CALL(KERNEL32_CreateIoCompletionPort, c2, iocp, 0x17, 0);
    uint32_t a3[7] = {c2, lo_addr(port), 16, 0, 0, sent, ov2};
    r = callp(R32(fp), 7, a3); e = lasterr();
    ok = r ? 1 : e == 997 ? CALL(KERNEL32_GetQueuedCompletionStatus, iocp, n, key, pov, 2000) : 0;
    uint32_t le = CALL(KERNEL32_GetLastError);
    DT("refused: ConnectEx=%u err=%u, completion ok=%u key=%x lasterror=%u", r, e, ok, R32(key), le);
    CHECK(r == 0 && (e == 10061 || (e == 997 && ok == 0 && R32(key) == 0x17 && R32(pov) == ov2 && le == 1225)), "refused");
    return 1;
}

static const struct { const char *id, *name; int (*fn)(void); } tests[] = {
    {"T1", "WSAStartup/socket/bind/getsockname/closesocket", t1},
    {"T2", "blocking sendto/recvfrom", t2},
    {"T3", "non-blocking recvfrom", t3},
    {"T4", "select with timeout", t4},
    {"T5", "IOCP overlapped WSARecvFrom (pending)", t5},
    {"T6", "IOCP receive after arrival (immediate completion)", t6},
    {"T7", "PostQueuedCompletionStatus and GQCS timeout", t7},
    {"T8", "two GQCS threads, 1000 datagrams", t8},
    {"T9", "closesocket with a pending overlapped receive", t9},
    {"T10", "TCP listen/accept/connect/send/recv/shutdown", t10},
    {"T11", "names, addresses, byte order, dynamic ws2_32", t11},
    {"T12", "GetAdaptersInfo consistency", t12},
    {"T13", "wsock32/ws2_32 imports by ordinal", t13},
    {"T14", "overlapped TCP: AcceptEx, WSARecv, WSASend via a port", t14},
    {"T15", "overlapped 8 MB stream send completes in full", t15},
    {"T16", "ConnectEx (extension pointer): rules, connect + first data via a port, refused", t16},
};

int harness_main(CPU *c)
{
    (void)c;
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *want = harness_argc > 0 ? harness_argv[0] : "ALL";
    int fails = 0;
    for (size_t i = 0; i < sizeof tests / sizeof *tests; i++) {
        if (strcmp(want, "ALL") && strcmp(want, tests[i].id)) continue;
        detail[0] = 0;
        int r = tests[i].fn();
        printf("%s %s: %s %s\n", tests[i].id, tests[i].name, detail, r ? "PASS" : "FAIL");
        fails += !r;
    }
    fflush(stdout);
    return fails;
}
