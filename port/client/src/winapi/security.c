/* security.c: the advapi32 security calls of the server path, answering as an unelevated user (one SID,
   member of Users) who has full access to its own files.

   The caller (CrySystem.dll, read with scripts/callers.py; the function around 0x365612a3) checks whether the
   current folder is writable:
     GetNamedSecurityInfoA(".", SE_FILE_OBJECT, OWNER|GROUP|DACL, NULL, NULL, &dacl, NULL, &sd)
     ImpersonateSelf(SecurityImpersonation); OpenThreadToken(GetCurrentThread(), TOKEN_QUERY, TRUE, &tok)
     MapGenericMask(&want = FILE_GENERIC_WRITE, {R 0x120089, W 0x120116, X 0x1200a0, ALL 0x1f01ff})
     AccessCheck(sd, tok, want, &map, &privs, &privlen = 20, &granted, &status); RevertToSelf ...
   so these are real (small) implementations: a self-relative security descriptor with owner, group and a
   DACL, an impersonation token per thread, and an AccessCheck that evaluates the DACL against the token's
   SIDs. Host code only. */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/random.h>
#include "winapi.h"

/* ---------------------------------------------------------------- SIDs */
/* the user: S-1-5-21-1004336348-1177238915-682003330-1000 (a typical local account; fixed so saved
   descriptors compare equal across runs); its primary group S-1-5-21-...-513 */
static const uint32_t DOM[3] = {1004336348u, 1177238915u, 682003330u};
static int sid_put(uint32_t p, uint8_t auth, int n, const uint32_t *sub)
{
    W8(p, 1); W8(p + 1, (uint8_t)n);
    for (int i = 0; i < 5; i++) W8(p + 2 + i, 0);
    W8(p + 7, auth);
    for (int i = 0; i < n; i++) W32(p + 8 + 4 * i, sub[i]);
    return 8 + 4 * n;
}
static int put_user_sid(uint32_t p, uint32_t rid) { uint32_t s[5] = {21, DOM[0], DOM[1], DOM[2], rid}; return sid_put(p, 5, 5, s); }
static int sid_len(uint32_t p) { return 8 + 4 * R8(p + 1); }
static int sid_eq(uint32_t a, uint32_t b) { return sid_len(a) == sid_len(b) && !memcmp(gptr(a), gptr(b), (size_t)sid_len(a)); }
/* the token's SIDs: the user, Everyone (S-1-1-0), Users (S-1-5-32-545), Authenticated Users (S-1-5-11),
   Interactive (S-1-5-4) */
static int token_has_sid(uint32_t s)
{
    uint8_t auth = R8(s + 7);
    int n = R8(s + 1);
    if (R8(s) != 1 || R32(s + 2) != 0 || R8(s + 6) != 0) return 0;
    if (auth == 1 && n == 1 && R32(s + 8) == 0) return 1;
    if (auth == 5 && n == 1 && (R32(s + 8) == 11 || R32(s + 8) == 4)) return 1;
    if (auth == 5 && n == 2 && R32(s + 8) == 32 && R32(s + 12) == 545) return 1;
    if (auth == 5 && n == 5 && R32(s + 8) == 21 && R32(s + 12) == DOM[0] && R32(s + 16) == DOM[1] &&
        R32(s + 20) == DOM[2] && (R32(s + 24) == 1000 || R32(s + 24) == 513)) return 1;
    return 0;
}

/* ---------------------------------------------------------------- tokens
   A token is a handle of the runtime's H_MISC kind (CloseHandle closes it). Impersonation: ImpersonateSelf
   gives the calling thread an impersonation token until RevertToSelf; OpenThreadToken without one fails with
   ERROR_NO_TOKEN, as Windows. (Replaces the runtime's weak ImpersonateSelf/RevertToSelf, which did nothing.) */
typedef struct { uint32_t magic; int impersonation; } Token;
#define TOKEN_MAGIC 0x4e4b4f54u
static __thread int impersonating;
static uint32_t token_new(int imp)
{
    static Token tk[2] = {{TOKEN_MAGIC, 0}, {TOKEN_MAGIC, 1}};
    return handle_new(H_MISC, &tk[imp ? 1 : 0]);
}
static Token *token_of(uint32_t h)
{
    Token *t = handle_type(h) == H_MISC ? handle_get(h, H_MISC) : NULL;
    return t && t->magic == TOKEN_MAGIC ? t : NULL;
}
API(ADVAPI32, ImpersonateSelf, 1)
{
    if (ARG(0) > 3) { set_last_error(87); return 0; }
    impersonating = 1;
    return 1;
}
API(ADVAPI32, RevertToSelf, 0) { impersonating = 0; return 1; }
/* (thread, access, open as self, &token): only the calling thread's (pseudo handle or its own id) */
API(ADVAPI32, OpenThreadToken, 4)
{
    if (ARG(3)) W32(ARG(3), 0);
    if (ARG(0) != 0xfffffffeu && handle_type(ARG(0)) != H_THREAD) { set_last_error(6); return 0; }
    if (!impersonating) { set_last_error(1008); return 0; }          /* ERROR_NO_TOKEN */
    if (!ARG(3)) { set_last_error(998); return 0; }
    W32(ARG(3), token_new(1));
    return 1;
}
API(ADVAPI32, OpenProcessToken, 3)
{
    if (ARG(0) != 0xffffffffu) { set_last_error(6); return 0; }
    if (!ARG(2)) { set_last_error(998); return 0; }
    W32(ARG(2), token_new(0));
    return 1;
}

/* ---------------------------------------------------------------- generic mapping */
static uint32_t map_generic(uint32_t m, uint32_t gm)
{
    if (m & 0x80000000u) m |= R32(gm);
    if (m & 0x40000000u) m |= R32(gm + 4);
    if (m & 0x20000000u) m |= R32(gm + 8);
    if (m & 0x10000000u) m |= R32(gm + 12);
    return m & 0x0fffffffu;
}
API(ADVAPI32, MapGenericMask, 2)
{
    W32(ARG(0), map_generic(R32(ARG(0)), ARG(1)));
    return 0;
}

/* ---------------------------------------------------------------- security descriptors */
#define SE_FILE_OBJECT 1
#define OWNER_SECURITY_INFORMATION 1
#define GROUP_SECURITY_INFORMATION 2
#define DACL_SECURITY_INFORMATION 4
#define FILE_ALL_ACCESS 0x001f01ffu
#define FILE_READ_EXEC 0x001200a9u          /* FILE_GENERIC_READ | FILE_GENERIC_EXECUTE */
/* GetNamedSecurityInfoA(name, type, info, &owner, &group, &dacl, &sacl, &sd) -> a Windows error code.
   Files only (SE_FILE_OBJECT); a file that is not there: ERROR_FILE_NOT_FOUND. The descriptor (LocalAlloc'd,
   self-relative, freed by the program with LocalFree) gives the owner (this user) FILE_ALL_ACCESS when the
   file can be written through the runtime's mapping (always for game-folder files: writes go to the user
   folder; for user-folder files when the host allows writing) and read/execute otherwise, plus read/execute
   for Everyone. SACL requests: ERROR_PRIVILEGE_NOT_HELD (SeSecurityPrivilege), as for an unelevated user. */
API(ADVAPI32, GetNamedSecurityInfoA, 8)
{
    uint32_t name = ARG(0), type = ARG(1), info = ARG(2);
    for (int i = 3; i <= 7; i++) if (ARG(i)) W32(ARG(i), 0);
    if (type != SE_FILE_OBJECT || !name) return 87;
    if (info & 8) return 1314;
    char host[2048];
    if (!path_to_host(gstr(name), host, sizeof host, 0)) return 2;
    struct stat st;
    if (stat(host, &st) != 0) return wa_win_error(errno);
    int in_game = !strncmp(host, game_dir, strlen(game_dir));
    uint32_t owner_mask = in_game || access(host, W_OK) == 0 ? FILE_ALL_ACCESS : FILE_READ_EXEC;
    uint32_t sd = WA_CALL(c, w_KERNEL32_LocalAlloc, 0x40, 256);       /* LPTR */
    if (!sd) return 8;
    uint32_t p = sd + 20;
    uint32_t o_owner = p - sd; p += put_user_sid(p, 1000);
    uint32_t o_group = p - sd; p += put_user_sid(p, 513);
    uint32_t o_dacl = p - sd, acl = p;
    p += 8;
    uint32_t ace = p;                   /* ACCESS_ALLOWED_ACE: type 0, flags, size, mask, SID */
    int n = put_user_sid(ace + 8, 1000);
    W8(ace, 0); W8(ace + 1, 0); W16(ace + 2, (uint16_t)(8 + n)); W32(ace + 4, owner_mask);
    p += 8 + n;
    ace = p;
    uint32_t every[1] = {0};
    n = sid_put(ace + 8, 1, 1, every);
    W8(ace, 0); W8(ace + 1, 0); W16(ace + 2, (uint16_t)(8 + n)); W32(ace + 4, FILE_READ_EXEC);
    p += 8 + n;
    W8(acl, 2); W8(acl + 1, 0); W16(acl + 2, (uint16_t)(p - acl)); W16(acl + 4, 2); W16(acl + 6, 0);
    W8(sd, 1); W8(sd + 1, 0);
    W16(sd + 2, 0x8000 | 0x0004);       /* SE_SELF_RELATIVE | SE_DACL_PRESENT */
    W32(sd + 4, o_owner); W32(sd + 8, o_group); W32(sd + 12, 0); W32(sd + 16, o_dacl);
    if ((info & OWNER_SECURITY_INFORMATION) && ARG(3)) W32(ARG(3), sd + o_owner);
    if ((info & GROUP_SECURITY_INFORMATION) && ARG(4)) W32(ARG(4), sd + o_group);
    if ((info & DACL_SECURITY_INFORMATION) && ARG(5)) W32(ARG(5), sd + o_dacl);
    if (ARG(7)) W32(ARG(7), sd);
    else WA_CALL(c, w_KERNEL32_LocalFree, sd);
    return 0;
}

/* a descriptor's owner and DACL, self-relative (offsets) or absolute (pointers) */
static void sd_parts(uint32_t sd, uint32_t *owner, uint32_t *dacl, int *dacl_present)
{
    uint16_t ctl = R16(sd + 2);
    int rel = (ctl & 0x8000) != 0;
    uint32_t o = R32(sd + 4), d = R32(sd + 16);
    *owner = o ? (rel ? sd + o : o) : 0;
    *dacl_present = (ctl & 0x0004) != 0;
    *dacl = *dacl_present && d ? (rel ? sd + d : d) : 0;
}

/* AccessCheck(sd, client token, desired, mapping, privilege set, &privilege set length, &granted,
   &status) -> BOOL (whether the check ran; the answer is in status). Windows' rules used: the token must be
   an impersonation token (ERROR_NO_IMPERSONATION_TOKEN); desired must hold no generic bits
   (ERROR_GENERIC_NOT_MAPPED); the privilege set needs 20 bytes (ERROR_INSUFFICIENT_BUFFER, length set);
   no DACL = everything granted; else ACEs in order: deny ACEs (type 1) for one of the token's SIDs refuse
   bits not yet granted, allow ACEs (type 0) grant theirs; the owner always gets READ_CONTROL | WRITE_DAC;
   MAXIMUM_ALLOWED (0x02000000) asks for all that is granted. SIMPLIFIED: no object/callback ACE types (they
   are skipped), no privileges (SeBackup etc.) are used. */
API(ADVAPI32, AccessCheck, 8)
{
    uint32_t sd = ARG(0), tok = ARG(1), want = ARG(2), gm = ARG(3), ps = ARG(4), pslen = ARG(5);
    Token *t = token_of(tok);
    if (!t) { set_last_error(6); return 0; }
    if (!t->impersonation) { set_last_error(1309); return 0; }      /* ERROR_NO_IMPERSONATION_TOKEN */
    if (want & 0xf0000000u) { set_last_error(1360); return 0; }    /* ERROR_GENERIC_NOT_MAPPED */
    if (!sd || R8(sd) != 1) { set_last_error(1338); return 0; }    /* ERROR_INVALID_SECURITY_DESCR */
    if (!pslen || R32(pslen) < 20) { if (pslen) W32(pslen, 20); set_last_error(122); return 0; }
    if (ps) { W32(ps, 0); W32(ps + 4, 0); }                         /* PrivilegeCount 0, Control 0 */
    int maxallowed = (want & 0x02000000u) != 0;
    want &= ~0x02000000u;
    uint32_t owner, dacl;
    int present;
    sd_parts(sd, &owner, &dacl, &present);
    uint32_t granted = 0, denied = 0;
    if (!present || !dacl) {
        granted = 0x001f01ffu | 0x000f0000u | (want & 0x00ffffffu);  /* everything */
    } else {
        if (owner && token_has_sid(owner)) granted |= 0x00020000u | 0x00040000u;   /* READ_CONTROL | WRITE_DAC */
        uint32_t n = R16(dacl + 4), a = dacl + 8;
        for (uint32_t i = 0; i < n; i++) {
            uint8_t type = R8(a), flags = R8(a + 1);
            uint16_t size = R16(a + 2);
            if (size < 8) break;
            if (!(flags & 0x08) && (type == 0 || type == 1) && token_has_sid(a + 8)) {   /* not INHERIT_ONLY */
                uint32_t m = gm ? map_generic(R32(a + 4), gm) : R32(a + 4);
                if (type == 1) denied |= m & ~granted;
                else granted |= m & ~denied;
            }
            a += size;
        }
    }
    uint32_t give;
    int ok;
    if (maxallowed) { give = granted | (want & granted); ok = give != 0 && (want & ~granted) == 0; }
    else { ok = (want & ~granted) == 0 && want != 0; give = ok ? want : 0; }
    if (!want && !maxallowed) ok = 0;
    W32(ARG(6), ok ? give : 0);
    W32(ARG(7), (uint32_t)ok);
    if (!ok) set_last_error(5);
    return 1;
}

/* RtlGenRandom (advapi32 SystemFunction036, Wine msvcr80's delay import for rand_s): getrandom(2) */
API(ADVAPI32, SystemFunction036, 2)
{
    uint32_t p = ARG(0), n = ARG(1), done = 0;
    while (done < n) {
        ssize_t r = getrandom(gptr(p + done), n - done, 0);
        if (r <= 0) { if (r < 0 && errno == EINTR) continue; return 0; }
        done += (uint32_t)r;
    }
    return 1;
}
