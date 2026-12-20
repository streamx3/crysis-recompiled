/* common.c: helpers shared by src/winapi/*.c (see winapi.h) */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "winapi.h"

uint32_t wa_call(CPU *c, void (*fn)(CPU *), int n, const uint32_t *a)
{
    uint32_t keep_esp = c->esp, keep_ret = c->ret, keep_eax = c->eax;
    uint32_t e = (c->esp - 512) & ~3u;
    for (int i = n - 1; i >= 0; i--) { e -= 4; W32(e, a[i]); }
    e -= 4;
    W32(e, 0);                          /* return address slot (the stand-in pops it and its arguments) */
    c->esp = e;
    fn(c);
    uint32_t r = c->eax;
    c->esp = keep_esp; c->ret = keep_ret; c->eax = keep_eax;
    return r;
}

WaFile *wa_file(uint32_t h)
{
    return handle_get(h, H_FILE);
}

int wa_host_to_win(const char *host, char *out, size_t n)
{
    const char *roots[2] = {user_dir, game_dir};
    for (int i = 0; i < 2; i++) {
        size_t k = strlen(roots[i]);
        if (k && !strncmp(host, roots[i], k) && (host[k] == '/' || host[k] == 0)) {
            const char *rel = host + k + (host[k] == '/');
            /* the user folder's drive_X/... holds the files of other drives (files.c) */
            if (i == 0 && !strncmp(rel, "drive_", 6) && rel[6] && (rel[7] == '/' || !rel[7])) {
                snprintf(out, n, "%c:\\%s", rel[6] - 32, rel[7] ? rel + 8 : "");
            } else
                snprintf(out, n, "%s%s%s", virtual_game_root(), *rel ? "\\" : "", rel);
            for (char *p = out; *p; p++)
                if (*p == '/') *p = '\\';
            return 1;
        }
    }
    return 0;
}

uint32_t wa_win_error(int e)
{
    switch (e) {
    case ENOENT: return 2;              /* ERROR_FILE_NOT_FOUND */
    case ENOTDIR: return 3;             /* ERROR_PATH_NOT_FOUND */
    case EACCES: case EPERM: case EROFS: return 5;   /* ERROR_ACCESS_DENIED */
    case EEXIST: case ENOTEMPTY: return 183;          /* ERROR_ALREADY_EXISTS */
    case EXDEV: return 17;              /* ERROR_NOT_SAME_DEVICE */
    case ENOSPC: return 112;            /* ERROR_DISK_FULL */
    case EMFILE: case ENFILE: return 4; /* ERROR_TOO_MANY_OPEN_FILES */
    case EBADF: return 6;               /* ERROR_INVALID_HANDLE */
    case EINVAL: return 87;             /* ERROR_INVALID_PARAMETER */
    case ENAMETOOLONG: return 206;      /* ERROR_FILENAME_EXCED_RANGE */
    default: return 31;                 /* ERROR_GEN_FAILURE */
    }
}

uint64_t wa_filetime(int64_t sec, long nsec)
{
    return (uint64_t)(sec + 11644473600ll) * 10000000ull + (uint64_t)nsec / 100u;
}
