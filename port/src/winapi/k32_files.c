/* k32_files.c: file-system functions the server path (and Wine's msvcr80/msvcp80) imports that AntiStatic's
   runtime lacks. Paths go through the runtime's mapping (files.c path_to_host: reads look in the user folder
   then the game folder; writes go to the user folder); handle functions use the runtime's file objects.
   Host code only. Simplifications are marked SIMPLIFIED. */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include "winapi.h"

/* a guest copy of a wide string, narrowed (Latin-1, as the runtime's own W functions); free with gfree */
static uint32_t narrow(uint32_t w)
{
    if (!w) return 0;
    char b[1024];
    return gstrdup(gwstr(w, b, sizeof b));
}

/* GetFileAttributesExW(name, GetFileExInfoStandard, WIN32_FILE_ATTRIBUTE_DATA *): the runtime's
   GetFileAttributesExA (winmore.c) on the narrowed name */
API(KERNEL32, GetFileAttributesExW, 3)
{
    uint32_t n = narrow(ARG(0));
    uint32_t r = WA_CALL(c, w_KERNEL32_GetFileAttributesExA, n, ARG(1), ARG(2));
    if (n) gfree(n);
    return r;
}

API(KERNEL32, GetFileSizeEx, 2)
{
    WaFile *f = wa_file(ARG(0));
    struct stat st;
    if (!f) { set_last_error(6); return 0; }
    if (f->is_std || fstat(f->fd, &st) != 0) { set_last_error(f->is_std ? 1 : wa_win_error(errno)); return 0; }
    W64(ARG(1), (uint64_t)st.st_size);
    return 1;
}

/* (handle, distance low, distance high, LARGE_INTEGER *new position, method) */
API(KERNEL32, SetFilePointerEx, 5)
{
    WaFile *f = wa_file(ARG(0));
    if (!f) { set_last_error(6); return 0; }
    int64_t dist = (int64_t)(((uint64_t)ARG(2) << 32) | ARG(1));
    uint32_t m = ARG(4);
    if (m > 2) { set_last_error(87); return 0; }
    off_t r = lseek(f->fd, dist, m == 0 ? SEEK_SET : m == 1 ? SEEK_CUR : SEEK_END);
    if (r < 0) { set_last_error(errno == EINVAL ? 131 : 6); return 0; }   /* ERROR_NEGATIVE_SEEK */
    if (ARG(3)) W64(ARG(3), (uint64_t)r);
    return 1;
}

/* (path, prefix, unique, buffer[MAX_PATH]): the runtime's GetTempFileNameA, widened */
API(KERNEL32, GetTempFileNameW, 4)
{
    uint32_t p = narrow(ARG(0)), x = narrow(ARG(1)), buf = galloc(260);
    uint32_t r = WA_CALL(c, w_KERNEL32_GetTempFileNameA, p, x, ARG(2), buf);
    if (r) gwput(ARG(3), gptr(buf), 260);
    if (p) gfree(p);
    if (x) gfree(x);
    gfree(buf);
    return r;
}

/* MoveFileEx(src, dst, flags): MOVEFILE_REPLACE_EXISTING 1 (else an existing target fails with
   ERROR_ALREADY_EXISTS), MOVEFILE_COPY_ALLOWED 2 (the runtime's MoveFileA copies across folders anyway),
   MOVEFILE_DELAY_UNTIL_REBOOT 4 (needs administrator rights: ERROR_ACCESS_DENIED for this unelevated user),
   MOVEFILE_WRITE_THROUGH 8 (fsync of the target). The move itself is the runtime's MoveFileA. */
static uint32_t move_ex(CPU *c, uint32_t src, uint32_t dst, uint32_t flags)
{
    if (flags & 4) { set_last_error(5); return 0; }
    if (!dst) { set_last_error(87); return 0; }
    char hs[2048], hd[2048];
    if (!path_to_host(gstr(src), hs, sizeof hs, 0)) { set_last_error(2); return 0; }
    struct stat st;
    int dst_there = path_to_host(gstr(dst), hd, sizeof hd, 0) && stat(hd, &st) == 0;
    if (dst_there) {
        struct stat ss;
        if (stat(hs, &ss) == 0 && ss.st_dev == st.st_dev && ss.st_ino == st.st_ino) return 1;   /* the same file:
                                           Windows succeeds and changes nothing (the unlink below would delete it) */
        if (!(flags & 1)) { set_last_error(183); return 0; }
        if (S_ISDIR(st.st_mode)) { set_last_error(5); return 0; }
        path_to_host(gstr(dst), hd, sizeof hd, 1);
        if (access(hd, F_OK) == 0 && unlink(hd) != 0) { set_last_error(wa_win_error(errno)); return 0; }
        /* (a target only in the read-only game folder stays there: the user folder's copy shadows it) */
    }
    uint32_t r = WA_CALL(c, w_KERNEL32_MoveFileA, src, dst);
    if (r && (flags & 8) && path_to_host(gstr(dst), hd, sizeof hd, 0)) {
        int fd = open(hd, O_RDONLY | O_CLOEXEC);
        if (fd >= 0) { fsync(fd); close(fd); }
    }
    return r;
}
API(KERNEL32, MoveFileExA, 3) { return move_ex(c, ARG(0), ARG(1), ARG(2)); }
API(KERNEL32, MoveFileExW, 3)
{
    uint32_t s = narrow(ARG(0)), d = narrow(ARG(1));
    uint32_t r = move_ex(c, s, d, ARG(2));
    if (s) gfree(s);
    if (d) gfree(d);
    return r;
}

/* disk space of the user folder's file system (where every write goes), from statvfs; 512-byte sectors */
static int disk_space(uint64_t *bsize, uint64_t *total, uint64_t *avail, uint64_t *free_)
{
    struct statvfs v;
    if (statvfs(user_dir, &v) != 0) return 0;
    *bsize = v.f_frsize ? v.f_frsize : v.f_bsize;
    *total = (uint64_t)v.f_blocks; *avail = (uint64_t)v.f_bavail; *free_ = (uint64_t)v.f_bfree;
    return 1;
}
/* (root, sectors per cluster, bytes per sector, free clusters, total clusters): cluster counts capped at
   0xffffffff, as Windows does for volumes this API cannot describe */
API(KERNEL32, GetDiskFreeSpaceW, 5)
{
    uint64_t bs, t, a, f;
    if (!disk_space(&bs, &t, &a, &f)) { set_last_error(3); return 0; }
    if (ARG(1)) W32(ARG(1), (uint32_t)(bs / 512 ? bs / 512 : 1));
    if (ARG(2)) W32(ARG(2), 512);
    if (ARG(3)) W32(ARG(3), (uint32_t)(a > 0xffffffffull ? 0xffffffffull : a));
    if (ARG(4)) W32(ARG(4), (uint32_t)(t > 0xffffffffull ? 0xffffffffull : t));
    return 1;
}
/* (dir, free bytes available to the caller, total bytes, total free bytes) */
API(KERNEL32, GetDiskFreeSpaceExW, 4)
{
    uint64_t bs, t, a, f;
    if (!disk_space(&bs, &t, &a, &f)) { set_last_error(3); return 0; }
    if (ARG(1)) W64(ARG(1), a * bs);
    if (ARG(2)) W64(ARG(2), t * bs);
    if (ARG(3)) W64(ARG(3), f * bs);
    return 1;
}

/* the runtime's GetTempPathA, widened: (length, buffer) -> length without the terminator, or the size
   needed (with it) when the buffer is too small */
API(KERNEL32, GetTempPathW, 2)
{
    uint32_t tmp = galloc(600);
    uint32_t n = WA_CALL(c, w_KERNEL32_GetTempPathA, 600, tmp);
    uint32_t r = n;
    if (n + 1 <= ARG(0)) gwput(ARG(1), gptr(tmp), ARG(0));
    else r = n + 1;
    gfree(tmp);
    return r;
}

/* CreateHardLink(new, existing, sa): link(2) between the mapped paths. A file system without hard links
   (FAT/exFAT) answers ERROR_INVALID_FUNCTION, as Windows on FAT; across folders on different file systems
   ERROR_NOT_SAME_DEVICE. */
static uint32_t hard_link(const char *nw, const char *ex)
{
    char he[2048], hn[2048];
    if (!ex || !nw || !path_to_host(ex, he, sizeof he, 0)) { set_last_error(2); return 0; }
    if (path_to_host(nw, hn, sizeof hn, 0)) { set_last_error(183); return 0; }
    path_to_host(nw, hn, sizeof hn, 1);
    if (link(he, hn) != 0) {
        int e = errno;
        set_last_error(e == EPERM || e == EOPNOTSUPP ? 1 : wa_win_error(e));
        return 0;
    }
    return 1;
}
API(KERNEL32, CreateHardLinkA, 3) { return hard_link(gstr(ARG(0)), gstr(ARG(1))); }
API(KERNEL32, CreateHardLinkW, 3)
{
    char a[1024], b[1024];
    return hard_link(ARG(0) ? gwstr(ARG(0), a, sizeof a) : NULL, ARG(1) ? gwstr(ARG(1), b, sizeof b) : NULL);
}
/* creating a symbolic link needs SeCreateSymbolicLinkPrivilege, which an unelevated user does not hold:
   ERROR_PRIVILEGE_NOT_HELD, as Windows answers such a user (BOOLEAN FALSE) */
API(KERNEL32, CreateSymbolicLinkA, 3) { set_last_error(1314); return 0; }
API(KERNEL32, CreateSymbolicLinkW, 3) { set_last_error(1314); return 0; }

/* NtQueryInformationFile(handle, IO_STATUS_BLOCK *, buffer, length, class): the classes a CRT asks for.
   FileBasicInformation 4 (times, attributes), FileStandardInformation 5 (sizes, links, directory),
   FilePositionInformation 14, FileModeInformation 16 (FILE_SYNCHRONOUS_IO_NONALERT 0x20: every runtime file
   is synchronous), FileAccessInformation 8 (SIMPLIFIED: the open mode is not kept by the runtime: read/write
   from the fd's flags). Others: STATUS_INVALID_INFO_CLASS. */
#define STATUS_SUCCESS 0
#define STATUS_INVALID_HANDLE 0xc0000008u
#define STATUS_INFO_LENGTH_MISMATCH 0xc0000004u
#define STATUS_INVALID_INFO_CLASS 0xc0000003u
static uint32_t attrs_of(const struct stat *st, const char *path)
{
    uint32_t a = S_ISDIR(st->st_mode) ? 0x10 : 0;
    if (!S_ISDIR(st->st_mode) && access(path, W_OK) != 0 && strncmp(path, game_dir, strlen(game_dir)))
        a |= 1;                         /* read-only (a game-folder file is writable through the user folder) */
    return a ? a : 0x80;                /* FILE_ATTRIBUTE_NORMAL */
}
API(NTDLL, NtQueryInformationFile, 5)
{
    uint32_t h = ARG(0), iosb = ARG(1), buf = ARG(2), len = ARG(3), cls = ARG(4);
    WaFile *f = wa_file(h);
    if (!f) return STATUS_INVALID_HANDLE;
    struct stat st;
    if (fstat(f->fd, &st) != 0) return STATUS_INVALID_HANDLE;
    uint32_t need;
    switch (cls) {
    case 4: need = 40; break;
    case 5: need = 24; break;
    case 8: need = 4; break;
    case 14: need = 8; break;
    case 16: need = 4; break;
    default: return STATUS_INVALID_INFO_CLASS;
    }
    if (len < need) return STATUS_INFO_LENGTH_MISMATCH;
    memset(gptr(buf), 0, need);
    switch (cls) {
    case 4: {
        uint64_t mt = wa_filetime(st.st_mtim.tv_sec, st.st_mtim.tv_nsec);
        W64(buf, mt);                   /* CreationTime: SIMPLIFIED: the host keeps no birth time here: = last write */
        W64(buf + 8, wa_filetime(st.st_atim.tv_sec, st.st_atim.tv_nsec));
        W64(buf + 16, mt);
        W64(buf + 24, wa_filetime(st.st_ctim.tv_sec, st.st_ctim.tv_nsec));
        W32(buf + 32, f->is_std ? 0x80 : attrs_of(&st, f->path));
        break;
    }
    case 5:
        W64(buf, f->is_std ? 0 : ((uint64_t)st.st_blocks * 512));   /* AllocationSize */
        W64(buf + 8, f->is_std ? 0 : (uint64_t)st.st_size);         /* EndOfFile */
        W32(buf + 16, (uint32_t)st.st_nlink);
        W8(buf + 20, 0);                                            /* DeletePending */
        W8(buf + 21, S_ISDIR(st.st_mode) ? 1 : 0);
        break;
    case 8: {
        int fl = fcntl(f->fd, F_GETFL);
        uint32_t m = 0x00120089u;                                   /* FILE_GENERIC_READ */
        if ((fl & O_ACCMODE) == O_WRONLY) m = 0x00120116u;
        else if ((fl & O_ACCMODE) == O_RDWR) m |= 0x00120116u;
        W32(buf, m);
        break;
    }
    case 14: {
        off_t p = f->is_std ? 0 : lseek(f->fd, 0, SEEK_CUR);
        W64(buf, (uint64_t)(p < 0 ? 0 : p));
        break;
    }
    case 16: W32(buf, 0x20); break;
    }
    if (iosb) { W32(iosb, STATUS_SUCCESS); W32(iosb + 4, need); }
    return STATUS_SUCCESS;
}

/* GetFinalPathNameByHandleA(handle, buffer, length, flags): the Windows path the program sees for the
   file's host path (wa_host_to_win). flags: VOLUME_NAME_DOS 0 -> "\\?\C:\...", VOLUME_NAME_NONE 4 ->
   "\..." without the drive; VOLUME_NAME_GUID 1 / NT 2: SIMPLIFIED: GUID answers ERROR_PATH_NOT_FOUND (no
   volume GUIDs), NT answers "\Device\HarddiskVolume1\...". FILE_NAME_OPENED 8 = normalized here.
   Returns the length without the terminator, or the size needed with it when the buffer is too small. */
API(KERNEL32, GetFinalPathNameByHandleA, 4)
{
    WaFile *f = wa_file(ARG(0));
    if (!f || f->is_std) { set_last_error(6); return 0; }
    char win[1100], out[1200];
    if (!wa_host_to_win(f->path, win, sizeof win)) { set_last_error(3); return 0; }
    uint32_t vol = ARG(3) & 7;
    if (vol == 1) { set_last_error(3); return 0; }
    if (vol == 4) snprintf(out, sizeof out, "%s", win + 2);
    else if (vol == 2) snprintf(out, sizeof out, "\\Device\\HarddiskVolume1%s", win + 2);
    else snprintf(out, sizeof out, "\\\\?\\%s", win);
    uint32_t n = (uint32_t)strlen(out);
    if (n + 1 > ARG(2)) return n + 1;
    memcpy(gptr(ARG(1)), out, n + 1);
    return n;
}
API(KERNEL32, GetFinalPathNameByHandleW, 4)
{
    uint32_t tmp = galloc(1200);
    uint32_t n = WA_CALL(c, w_KERNEL32_GetFinalPathNameByHandleA, ARG(0), tmp, 1200, ARG(3));
    uint32_t r = n;
    if (n && n < 1200) {
        if (n + 1 > ARG(2)) r = n + 1;
        else gwput(ARG(1), gptr(tmp), ARG(2));
    }
    gfree(tmp);
    return r;
}
