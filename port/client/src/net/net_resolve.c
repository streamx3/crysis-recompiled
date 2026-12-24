/* net_resolve.c: Winsock names and byte order, iphlpapi, and the DLLs a program loads by name
   (ws2_32, wsock32, mswsock, iphlpapi) for AntiStatic's runtime.

   Name resolution. SIMPLIFIED (default build): no DNS query is ever made. Answered are numeric
   addresses, "localhost" and this computer's name (the runtime's computer_name(), also what
   gethostname and GetComputerName return), which resolves to 127.0.0.1; any other name fails with
   WSAHOST_NOT_FOUND. Build with -DNET_REAL_DNS=1 to pass other names to the host resolver
   (getaddrinfo), which may query the network. Service names come from a small built-in table
   (SIMPLIFIED), not from the system's services file.
   iphlpapi: SIMPLIFIED: reports no network adapters, consistently (GetAdaptersInfo and
   GetInterfaceInfo: ERROR_NO_DATA; GetIfEntry: ERROR_INVALID_DATA), as Windows does on a computer
   with no adapters; Windows never lists the loopback interface in GetAdaptersInfo anyway.
   Results that Windows keeps per thread (hostent, servent, inet_ntoa's string) live in guest memory,
   one buffer per host thread.
   Written for this port; no code taken from other projects. */
#define _GNU_SOURCE
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include "net_internal.h"

#ifndef NET_REAL_DNS
#define NET_REAL_DNS 0
#endif

extern const char *computer_name(void);   /* kernel32.c */

#define WSAPI(name, n) \
    static uint32_t ws_##name(CPU *c); \
    API(WSOCK32, name, n) { return ws_##name(c); } \
    API(WS2_32, name, n) { return ws_##name(c); } \
    static uint32_t ws_##name(CPU *c)

/* ------------------------------------------------------------------ byte order */
static uint32_t bswap32(uint32_t v) { return __builtin_bswap32(v); }
static uint32_t bswap16(uint32_t v) { return (uint32_t)__builtin_bswap16((uint16_t)v); }
WSAPI(htonl, 1) { return bswap32(ARG(0)); }
WSAPI(ntohl, 1) { return bswap32(ARG(0)); }
WSAPI(htons, 1) { return bswap16(ARG(0)); }
WSAPI(ntohs, 1) { return bswap16(ARG(0)); }

/* ------------------------------------------------------------------ per-thread guest buffers */
typedef struct { uint32_t host, serv, ntoa; } TBuf;
static __thread TBuf tb;
static uint32_t tbuf(uint32_t *slot, uint32_t size)
{
    if (!*slot) *slot = galloc(size);
    memset(gptr(*slot), 0, size);
    return *slot;
}

/* ------------------------------------------------------------------ resolution */
static int is_own_name(const char *n)
{
    const char *me = computer_name();
    if (!strcasecmp(n, me)) return 1;
    size_t k = strlen(me);                      /* "PLAYER-PC.local" style: the first label */
    return !strncasecmp(n, me, k) && n[k] == '.';
}

/* IPv4 addresses (network order) of a name: count, or -WSA error */
static int resolve4(const char *name, uint32_t *out, int max)
{
    struct in_addr a;
    if (!name || !*name || is_own_name(name) || !strcasecmp(name, "localhost")) {
        out[0] = htonl(INADDR_LOOPBACK);
        return 1;
    }
    if (inet_aton(name, &a)) { out[0] = a.s_addr; return 1; }
#if NET_REAL_DNS
    struct addrinfo h = {0}, *r = NULL;
    h.ai_family = AF_INET;
    if (getaddrinfo(name, NULL, &h, &r) == 0) {
        int n = 0;
        for (struct addrinfo *p = r; p && n < max; p = p->ai_next)
            out[n++] = ((struct sockaddr_in *)p->ai_addr)->sin_addr.s_addr;
        freeaddrinfo(r);
        if (n) return n;
    }
#else
    (void)max;
#endif
    LOG(LOG_ALWAYS, "net: \"%s\" not resolved (%s)", name, NET_REAL_DNS ? "host resolver" : "no DNS in this build");
    return -WSAHOST_NOT_FOUND;
}

WSAPI(gethostname, 2)
{
    const char *me = computer_name();
    if (!net_started()) { wsa_set(WSANOTINITIALISED); return SOCKET_ERROR; }
    if (!ARG(0) || (int32_t)ARG(1) <= (int32_t)strlen(me)) { wsa_set(WSAEFAULT); return SOCKET_ERROR; }
    gstrncpy(ARG(0), me, ARG(1));
    return 0;
}

/* hostent: char *h_name; char **h_aliases; short h_addrtype, h_length; char **h_addr_list */
static uint32_t make_hostent(const char *name, const uint32_t *addrs, int n)
{
    if (n > 8) n = 8;
    uint32_t he = tbuf(&tb.host, 512);
    uint32_t nm = he + 16, alias = he + 280, list = he + 288, data = he + 328;
    gstrncpy(nm, name, 256);
    W32(alias, 0);
    for (int i = 0; i < n; i++) { W32(data + 4 * i, addrs[i]); W32(list + 4 * i, data + 4 * i); }
    W32(list + 4 * n, 0);
    W32(he, nm); W32(he + 4, alias); W16(he + 8, 2); W16(he + 10, 4); W32(he + 12, list);
    return he;
}

WSAPI(gethostbyname, 1)
{
    if (!net_started()) { wsa_set(WSANOTINITIALISED); return 0; }
    const char *n = gstr(ARG(0));
    uint32_t a[8];
    int k = resolve4(n, a, 8);
    if (k < 0) { wsa_set(-k); return 0; }
    const char *nm = !n || !*n || is_own_name(n) ? computer_name() : n;
    LOG(LOG_API, "gethostbyname(\"%s\") -> %d address(es), first %u.%u.%u.%u", n ? n : "(null)", k,
        a[0] & 255, a[0] >> 8 & 255, a[0] >> 16 & 255, a[0] >> 24);
    return make_hostent(nm, a, k);
}

/* gethostbyaddr(addr, len, type): SIMPLIFIED: only 127.0.0.0/8 is answered ("localhost") */
WSAPI(gethostbyaddr, 3)
{
    if (!net_started()) { wsa_set(WSANOTINITIALISED); return 0; }
    if (!ARG(0) || ARG(1) < 4 || ARG(2) != 2) { wsa_set(ARG(0) ? WSAEAFNOSUPPORT : WSAEFAULT); return 0; }
    uint32_t a = R32(ARG(0));
    if ((a & 0xff) != 127) { wsa_set(WSAHOST_NOT_FOUND); return 0; }
    return make_hostent("localhost", &a, 1);
}

/* ------------------------------------------------------------------ services (built-in table, SIMPLIFIED) */
static const struct { const char *name; int port; const char *proto; } services[] = {
    {"ftp", 21, "tcp"}, {"ssh", 22, "tcp"}, {"telnet", 23, "tcp"}, {"smtp", 25, "tcp"}, {"domain", 53, "udp"},
    {"domain", 53, "tcp"}, {"http", 80, "tcp"}, {"www", 80, "tcp"}, {"pop3", 110, "tcp"}, {"ntp", 123, "udp"},
    {"https", 443, "tcp"},
};
static uint32_t make_servent(int i)
{
    uint32_t se = tbuf(&tb.serv, 64);
    gstrncpy(se + 16, services[i].name, 16);
    gstrncpy(se + 32, services[i].proto, 8);
    W32(se, se + 16); W32(se + 4, se + 40); W16(se + 8, bswap16((uint32_t)services[i].port)); W32(se + 12, se + 32);
    return se;
}
WSAPI(getservbyname, 2)
{
    const char *n = gstr(ARG(0)), *p = gstr(ARG(1));
    for (size_t i = 0; n && i < sizeof services / sizeof *services; i++)
        if (!strcasecmp(n, services[i].name) && (!p || !strcasecmp(p, services[i].proto))) return make_servent((int)i);
    wsa_set(WSANO_DATA);
    return 0;
}
WSAPI(getservbyport, 2)
{
    int port = (int)bswap16(ARG(0));
    const char *p = gstr(ARG(1));
    for (size_t i = 0; i < sizeof services / sizeof *services; i++)
        if (services[i].port == port && (!p || !strcasecmp(p, services[i].proto))) return make_servent((int)i);
    wsa_set(WSANO_DATA);
    return 0;
}

/* ------------------------------------------------------------------ inet_addr / inet_ntoa */
WSAPI(inet_addr, 1)
{
    const char *s = gstr(ARG(0));
    struct in_addr a;
    if (!s) return 0xffffffffu;
    while (*s == ' ') s++;
    if (!*s) return 0;                  /* (Windows: an empty or blank string gives INADDR_ANY) */
    return inet_aton(s, &a) ? a.s_addr : 0xffffffffu;
}
WSAPI(inet_ntoa, 1)
{
    uint32_t a = ARG(0), b = tbuf(&tb.ntoa, 32);
    char t[32];
    snprintf(t, sizeof t, "%u.%u.%u.%u", a & 255, a >> 8 & 255, a >> 16 & 255, a >> 24);
    gstrncpy(b, t, 32);
    return b;
}

/* ------------------------------------------------------------------ getaddrinfo / freeaddrinfo (ws2_32)
   struct addrinfo (32-bit Windows): int ai_flags, ai_family, ai_socktype, ai_protocol; size_t ai_addrlen;
   char *ai_canonname; struct sockaddr *ai_addr; struct addrinfo *ai_next. Each node is one guest block:
   [addrinfo 32][sockaddr 32][canonical name]. */
static int service_port(const char *svc, int socktype, int *port)
{
    *port = 0;
    if (!svc || !*svc) return 0;
    char *end;
    long v = strtol(svc, &end, 10);
    if (!*end && v >= 0 && v <= 65535) { *port = (int)v; return 0; }
    for (size_t i = 0; i < sizeof services / sizeof *services; i++)
        if (!strcasecmp(svc, services[i].name) &&
            (socktype == 0 || !strcmp(services[i].proto, socktype == 2 ? "udp" : "tcp"))) {
            *port = services[i].port;
            return 0;
        }
    return WSATYPE_NOT_FOUND;
}

static uint32_t ai_node(int flags, int fam, int st, int proto, const uint8_t *addr, int port, const char *canon)
{
    size_t cl = canon ? strlen(canon) + 1 : 0;
    uint32_t n = galloc((uint32_t)(64 + cl));
    memset(gptr(n), 0, 64 + cl);
    uint32_t sa = n + 32;
    W32(n, (uint32_t)flags); W32(n + 4, (uint32_t)fam); W32(n + 8, (uint32_t)st); W32(n + 12, (uint32_t)proto);
    if (fam == 2) {
        W16(sa, 2); W16(sa + 2, bswap16((uint32_t)port)); memcpy(gptr(sa + 4), addr, 4);
        W32(n + 16, 16);
    } else {
        W16(sa, 23); W16(sa + 2, bswap16((uint32_t)port)); memcpy(gptr(sa + 8), addr, 16);
        W32(n + 16, 28);
    }
    if (canon) { gstrncpy(n + 64, canon, (uint32_t)cl); W32(n + 20, n + 64); }
    W32(n + 24, sa);
    return n;
}

API(WS2_32, getaddrinfo, 4)
{
    const char *node = gstr(ARG(0)), *svc = gstr(ARG(1));
    uint32_t hints = ARG(2), resp = ARG(3);
    int flags = 0, fam = 0, st = 0, proto = 0;
    if (hints) { flags = (int)R32(hints); fam = (int)R32(hints + 4); st = (int)R32(hints + 8); proto = (int)R32(hints + 12); }
    int e = 0;
    if (!resp) e = WSAEINVAL;
    else if (!node && !svc) e = WSAHOST_NOT_FOUND;
    else if (fam != 0 && fam != 2 && fam != 23) e = WSAEAFNOSUPPORT;
    int port = 0;
    if (!e) e = service_port(svc, st, &port);
    uint8_t a4[4], a6[16];
    int have4 = 0, have6 = 0;
    if (!e) {
        if (!node) {                    /* the guest asked: AI_PASSIVE -> the wildcard, else loopback */
            uint32_t v = (flags & 1) ? 0 : htonl(INADDR_LOOPBACK);
            memcpy(a4, &v, 4);
            memset(a6, 0, 16);
            if (!(flags & 1)) a6[15] = 1;
            have4 = fam != 23;
            have6 = fam == 23;
        } else if (inet_pton(AF_INET, node, a4) == 1) have4 = fam != 23;
        else if (inet_pton(AF_INET6, node, a6) == 1) have6 = fam != 2;
        else if (flags & 4) e = WSAHOST_NOT_FOUND;             /* AI_NUMERICHOST */
        else if (!strcasecmp(node, "localhost") || is_own_name(node)) {
            /* SIMPLIFIED: the local names give 127.0.0.1 (::1 only when IPv6 is asked for) */
            uint32_t v = htonl(INADDR_LOOPBACK);
            memcpy(a4, &v, 4);
            memset(a6, 0, 16); a6[15] = 1;
            have4 = fam != 23;
            have6 = fam == 23;
        } else {
            uint32_t v[1];
            int k = resolve4(node, v, 1);
            if (k < 0) e = -k;
            else { memcpy(a4, v, 4); have4 = fam != 23; }
        }
        if (!e && !have4 && !have6) e = WSAHOST_NOT_FOUND;
    }
    if (e) {
        LOG(LOG_API, "getaddrinfo(\"%s\", \"%s\") -> %d", node ? node : "(null)", svc ? svc : "(null)", e);
        wsa_set(e);
        if (resp) W32(resp, 0);
        return (uint32_t)e;
    }
    const char *canon = (flags & 2) ? (node ? node : "localhost") : NULL;
    uint32_t first = 0, last = 0;
    if (have6) first = last = ai_node(0, 23, st, proto, a6, port, canon);
    if (have4) {
        uint32_t n4 = ai_node(0, 2, st, proto, a4, port, first ? NULL : canon);
        if (last) W32(last + 28, n4); else first = n4;
    }
    W32(resp, first);
    LOG(LOG_API, "getaddrinfo(\"%s\", \"%s\", family %d) -> %s%s", node ? node : "(null)", svc ? svc : "(null)", fam,
        have4 ? "IPv4 " : "", have6 ? "IPv6" : "");
    return 0;
}

API(WS2_32, freeaddrinfo, 1)
{
    uint32_t n = ARG(0);
    while (n) {
        uint32_t next = R32(n + 28);
        gfree(n);
        n = next;
    }
    return 0;
}

/* getnameinfo(sa, salen, host, hostlen, serv, servlen, flags) (ws2_32; the wspiapi.h pattern looks up
   getaddrinfo, getnameinfo and freeaddrinfo together). SIMPLIFIED: no reverse DNS: 127.0.0.0/8 and ::1
   give "localhost" (unless NI_NUMERICHOST), any other address its numeric form (NI_NAMEREQD: fails
   WSAHOST_NOT_FOUND); services: the built-in table unless NI_NUMERICSERV, else the number. */
API(WS2_32, getnameinfo, 7)
{
    uint32_t sa = ARG(0), salen = ARG(1), host = ARG(2), hl = ARG(3), serv = ARG(4), sl = ARG(5), fl = ARG(6);
    struct sockaddr_storage ss;
    socklen_t l;
    int e = sa_from_guest(sa, salen, &ss, &l);
    if (e) { wsa_set(e); return (uint32_t)e; }
    char h[64], sv[16];
    int port, loop;
    if (ss.ss_family == AF_INET) {
        struct sockaddr_in *a = (struct sockaddr_in *)&ss;
        inet_ntop(AF_INET, &a->sin_addr, h, sizeof h);
        port = ntohs(a->sin_port);
        loop = (ntohl(a->sin_addr.s_addr) >> 24) == 127;
    } else {
        struct sockaddr_in6 *a = (struct sockaddr_in6 *)&ss;
        inet_ntop(AF_INET6, &a->sin6_addr, h, sizeof h);
        port = ntohs(a->sin6_port);
        loop = IN6_IS_ADDR_LOOPBACK(&a->sin6_addr);
    }
    if (!(fl & 2) && loop) snprintf(h, sizeof h, "localhost");
    else if (!(fl & 2) && (fl & 4)) { wsa_set(WSAHOST_NOT_FOUND); return WSAHOST_NOT_FOUND; }
    snprintf(sv, sizeof sv, "%d", port);
    if (!(fl & 8))
        for (size_t i = 0; i < sizeof services / sizeof *services; i++)
            if (services[i].port == port && !strcmp(services[i].proto, (fl & 16) ? "udp" : "tcp")) { snprintf(sv, sizeof sv, "%s", services[i].name); break; }
    if (host && hl) { if (strlen(h) >= hl) { wsa_set(WSAEFAULT); return WSAEFAULT; } gstrncpy(host, h, hl); }
    if (serv && sl) { if (strlen(sv) >= sl) { wsa_set(WSAEFAULT); return WSAEFAULT; } gstrncpy(serv, sv, sl); }
    return 0;
}

/* ------------------------------------------------------------------ iphlpapi (no adapters, SIMPLIFIED) */
API(IPHLPAPI, GetAdaptersInfo, 2)
{
    if (!ARG(1)) return 87;             /* ERROR_INVALID_PARAMETER */
    LOG(LOG_API, "GetAdaptersInfo -> ERROR_NO_DATA (no adapters reported)");
    return 232;                         /* ERROR_NO_DATA */
}
API(IPHLPAPI, GetInterfaceInfo, 2)
{
    if (!ARG(1)) return 87;
    LOG(LOG_API, "GetInterfaceInfo -> ERROR_NO_DATA (no adapters reported)");
    return 232;
}
API(IPHLPAPI, GetIfEntry, 1)
{
    if (!ARG(0)) return 87;
    return 13;                          /* ERROR_INVALID_DATA: no interface has that index */
}

/* ------------------------------------------------------------------ the DLLs, by name */
#define F(dll, name) {#name, w_##dll##_##name}
#define WS_COMMON(dll) \
    F(dll, WSAStartup), F(dll, WSACleanup), F(dll, WSAGetLastError), F(dll, WSASetLastError), F(dll, socket), \
    F(dll, closesocket), F(dll, bind), F(dll, listen), F(dll, accept), F(dll, connect), F(dll, shutdown), \
    F(dll, recv), F(dll, recvfrom), F(dll, send), F(dll, sendto), F(dll, select), F(dll, __WSAFDIsSet), \
    F(dll, ioctlsocket), F(dll, setsockopt), F(dll, getsockopt), F(dll, getsockname), F(dll, getpeername), \
    F(dll, gethostname), F(dll, gethostbyname), F(dll, gethostbyaddr), F(dll, getservbyname), \
    F(dll, getservbyport), F(dll, inet_addr), F(dll, inet_ntoa), F(dll, htonl), F(dll, htons), F(dll, ntohl), \
    F(dll, ntohs)
#define DECL(dll, name) void w_##dll##_##name(CPU *c);
#define DECL_COMMON(dll) \
    DECL(dll, WSAStartup) DECL(dll, WSACleanup) DECL(dll, WSAGetLastError) DECL(dll, WSASetLastError) DECL(dll, socket) \
    DECL(dll, closesocket) DECL(dll, bind) DECL(dll, listen) DECL(dll, accept) DECL(dll, connect) DECL(dll, shutdown) \
    DECL(dll, recv) DECL(dll, recvfrom) DECL(dll, send) DECL(dll, sendto) DECL(dll, select) DECL(dll, __WSAFDIsSet) \
    DECL(dll, ioctlsocket) DECL(dll, setsockopt) DECL(dll, getsockopt) DECL(dll, getsockname) DECL(dll, getpeername)
DECL_COMMON(WSOCK32)
DECL_COMMON(WS2_32)
DECL(WSOCK32, AcceptEx) DECL(WSOCK32, GetAcceptExSockaddrs) DECL(MSWSOCK, AcceptEx) DECL(MSWSOCK, GetAcceptExSockaddrs)
DECL(WS2_32, WSARecv) DECL(WS2_32, WSARecvFrom) DECL(WS2_32, WSASend) DECL(WS2_32, WSASendTo) DECL(WS2_32, WSAIoctl)
DECL(WS2_32, WSAGetOverlappedResult) DECL(WS2_32, WSASocketA) DECL(WS2_32, WSASocketW) DECL(WS2_32, getnameinfo)

static const HostExport wsock32_exports[] = {
    WS_COMMON(WSOCK32), F(WSOCK32, AcceptEx), F(WSOCK32, GetAcceptExSockaddrs),
};
static const HostExport ws2_32_exports[] = {
    WS_COMMON(WS2_32), F(WS2_32, WSARecv), F(WS2_32, WSARecvFrom), F(WS2_32, WSASend), F(WS2_32, WSASendTo),
    F(WS2_32, WSAIoctl), F(WS2_32, WSAGetOverlappedResult), F(WS2_32, WSASocketA), F(WS2_32, WSASocketW),
    F(WS2_32, getaddrinfo), F(WS2_32, freeaddrinfo), F(WS2_32, getnameinfo),
};
static const HostExport mswsock_exports[] = { F(MSWSOCK, AcceptEx), F(MSWSOCK, GetAcceptExSockaddrs) };
static const HostExport iphlpapi_exports[] = { F(IPHLPAPI, GetAdaptersInfo), F(IPHLPAPI, GetInterfaceInfo), F(IPHLPAPI, GetIfEntry) };

/* Registers ws2_32, wsock32, mswsock and iphlpapi as port-supplied DLLs, so that LoadLibrary,
   GetModuleHandle and GetProcAddress find them (kernel32.c's own stand-in list has none of them).
   Call once from the port's game_init or port_runtime_ready (after the runtime's memory is set up). */
void net_init(void)
{
    static int done;
    if (done++) return;
    loader_add_host_module("ws2_32.dll", ws2_32_exports, (int)(sizeof ws2_32_exports / sizeof *ws2_32_exports));
    loader_add_host_module("wsock32.dll", wsock32_exports, (int)(sizeof wsock32_exports / sizeof *wsock32_exports));
    loader_add_host_module("mswsock.dll", mswsock_exports, (int)(sizeof mswsock_exports / sizeof *mswsock_exports));
    loader_add_host_module("iphlpapi.dll", iphlpapi_exports, (int)(sizeof iphlpapi_exports / sizeof *iphlpapi_exports));
}
