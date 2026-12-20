/* winapi_test.c: checks every Windows function src/winapi adds, called from host C with guest memory on a
   live guest CPU (inside the hooked placeholder entry; Wine's msvcr80 is attached, load='start').
   Each check compares with the host's own answer where there is one (stat, statvfs, sysinfo, getrusage,
   localtime_r, isatty, /proc/self/status). Prints "NAME: detail PASS|FAIL" lines and "TOTAL: n pass, m fail".
   harness args: USERDIR (the runtime's --user folder, host path) EXPECT_ARGV1 ... (what "--" passed) */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdarg.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/resource.h>
#include "runtime.h"
#include "dll_host.h"
#include "../winapi/winapi.h"

static CPU *C;
static int npass, nfail;
static const char *userdir;
#define K(fn, ...) WA_CALL(C, fn, __VA_ARGS__)
#define K0(fn) WA_CALL0(C, fn)

static void check(const char *name, int ok, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void check(const char *name, int ok, const char *fmt, ...)
{
    char d[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(d, sizeof d, fmt, ap);
    va_end(ap);
    printf("%s: %s %s\n", name, d, ok ? "PASS" : "FAIL");
    fflush(stdout);
    ok ? npass++ : nfail++;
}
static uint32_t gs(const char *s) { return gstrdup(s); }
static uint32_t gw(const char *s) { uint32_t n = (uint32_t)strlen(s) + 1, w = galloc(2 * n); gwput(w, s, n); return w; }
static uint32_t buf(uint32_t n) { uint32_t b = galloc(n); memset(gptr(b), 0, n); return b; }
static char *W2A(uint32_t w) { static char b[4][1024]; static int i; i = (i + 1) & 3; return (char *)gwstr(w, b[i], sizeof b[i]); }
static int64_t llabs64(int64_t v) { return v < 0 ? -v : v; }
static uint64_t ft_of(struct timespec t) { return wa_filetime(t.tv_sec, t.tv_nsec); }

static uint32_t mkfile(const char *win, uint32_t n)
{
    uint32_t h = K(w_KERNEL32_CreateFileA, gs(win), 0xc0000000u, 0, 0, 2, 0x80, 0);
    uint32_t data = buf(n), wr = buf(4);
    for (uint32_t i = 0; i < n; i++) W8(data + i, (uint8_t)i);
    K(w_KERNEL32_WriteFile, h, data, n, wr, 0);
    return h;
}

static void t_files(void)
{
    char host[2048];
    /* GetFileSizeEx */
    uint32_t h = mkfile("C:\\CRYSIS\\wa_t1.bin", 70001);
    snprintf(host, sizeof host, "%s/wa_t1.bin", userdir);
    struct stat st;
    stat(host, &st);
    uint32_t li = buf(8);
    uint32_t r = K(w_KERNEL32_GetFileSizeEx, h, li);
    check("GetFileSizeEx", r && R64(li) == (uint64_t)st.st_size, "guest %llu host %lld", (unsigned long long)R64(li), (long long)st.st_size);
    /* SetFilePointerEx + NtQueryInformationFile(FilePositionInformation) */
    uint32_t np = buf(8), iosb = buf(8), info = buf(64);
    r = K(w_KERNEL32_SetFilePointerEx, h, 12345, 0, np, 0);
    WaFile *f = wa_file(h);
    off_t hp = lseek(f->fd, 0, SEEK_CUR);
    check("SetFilePointerEx", r && R64(np) == 12345 && hp == 12345, "new %llu host lseek %lld", (unsigned long long)R64(np), (long long)hp);
    uint32_t s1 = K(w_NTDLL_NtQueryInformationFile, h, iosb, info, 8, 14);
    uint32_t s2 = K(w_NTDLL_NtQueryInformationFile, h, iosb, info + 8, 24, 5);
    uint32_t s3 = K(w_NTDLL_NtQueryInformationFile, h, iosb, info + 32, 40, 4);
    uint32_t s4 = K(w_NTDLL_NtQueryInformationFile, h, iosb, info, 4, 5);
    check("NtQueryInformationFile", s1 == 0 && R64(info) == 12345 && s2 == 0 && R64(info + 16) == (uint64_t)st.st_size &&
          s3 == 0 && R64(info + 32 + 16) == ft_of(st.st_mtim) && s4 == 0xc0000004u,
          "pos %llu eof %llu (host %lld) mtime match %d short buffer %x",
          (unsigned long long)R64(info), (unsigned long long)R64(info + 16), (long long)st.st_size, R64(info + 48) == ft_of(st.st_mtim), s4);
    /* GetFinalPathNameByHandleA */
    uint32_t pb = buf(300);
    r = K(w_KERNEL32_GetFinalPathNameByHandleA, h, pb, 300, 0);
    uint32_t need = K(w_KERNEL32_GetFinalPathNameByHandleA, h, pb + 200, 5, 0);
    check("GetFinalPathNameByHandleA", r == strlen("\\\\?\\C:\\CRYSIS\\wa_t1.bin") && !strcasecmp(gptr(pb), "\\\\?\\C:\\CRYSIS\\wa_t1.bin") && need == r + 1,
          "\"%s\" len %u, small buffer -> %u", gptr(pb), r, need);
    r = K(w_KERNEL32_GetFinalPathNameByHandleW, h, pb, 150, 0);
    check("GetFinalPathNameByHandleW", r && !strcasecmp(W2A(pb), "\\\\?\\C:\\CRYSIS\\wa_t1.bin"), "\"%s\"", W2A(pb));
    K(w_KERNEL32_CloseHandle, h);
    /* GetFileAttributesExW against stat */
    uint32_t fad = buf(36);
    r = K(w_KERNEL32_GetFileAttributesExW, gw("C:\\CRYSIS\\wa_t1.bin"), 0, fad);
    stat(host, &st);
    uint64_t sz = ((uint64_t)R32(fad + 28) << 32) | R32(fad + 32);
    uint64_t wt = R64(fad + 20);
    check("GetFileAttributesExW", r && sz == (uint64_t)st.st_size && llabs64((int64_t)(wt - ft_of(st.st_mtim))) < 20000000 && !(R32(fad) & 0x10),
          "size %llu host %lld, attrs %x, write time diff %lld00ns", (unsigned long long)sz, (long long)st.st_size, R32(fad), (long long)(wt - ft_of(st.st_mtim)));
    r = K(w_KERNEL32_GetFileAttributesExW, gw("C:\\CRYSIS\\no_such_file"), 0, fad);
    check("GetFileAttributesExW(missing)", !r && get_last_error() == 2, "r %u err %u", r, get_last_error());
    /* MoveFileExW */
    mkfile("C:\\CRYSIS\\wa_t2.bin", 10);
    K(w_KERNEL32_CloseHandle, K(w_KERNEL32_CreateFileA, gs("C:\\CRYSIS\\wa_t3.bin"), 0x40000000u, 0, 0, 2, 0x80, 0));
    uint32_t r1 = K(w_KERNEL32_MoveFileExW, gw("C:\\CRYSIS\\wa_t2.bin"), gw("C:\\CRYSIS\\wa_t3.bin"), 0);
    uint32_t e1 = get_last_error();
    uint32_t r2 = K(w_KERNEL32_MoveFileExW, gw("C:\\CRYSIS\\wa_t2.bin"), gw("C:\\CRYSIS\\wa_t3.bin"), 1 | 8);
    char h2[2048], h3[2048];
    snprintf(h2, sizeof h2, "%s/wa_t2.bin", userdir);
    snprintf(h3, sizeof h3, "%s/wa_t3.bin", userdir);
    struct stat s3b;
    int gone = stat(h2, &st) != 0, there = stat(h3, &s3b) == 0 && s3b.st_size == 10;
    uint32_t r3 = K(w_KERNEL32_MoveFileExA, gs("C:\\CRYSIS\\wa_t3.bin"), gs("C:\\CRYSIS\\wa_t4.bin"), 4);
    check("MoveFileExW", !r1 && e1 == 183 && r2 && gone && there && !r3 && get_last_error() == 5,
          "no-replace %u/err %u, replace %u (src gone %d, dst 10 bytes %d), delay-until-reboot %u", r1, e1, r2, gone, there, r3);
    uint32_t r4 = K(w_KERNEL32_MoveFileExA, gs("C:\\CRYSIS\\wa_t3.bin"), gs("C:\\CRYSIS\\wa_t5.bin"), 0);
    char h5[2048];
    snprintf(h5, sizeof h5, "%s/wa_t5.bin", userdir);
    check("MoveFileExA", r4 && stat(h5, &st) == 0 && stat(h3, &st) != 0, "r %u", r4);
    /* GetTempPathW / GetTempFileNameW */
    uint32_t ta = buf(600), tw = buf(1200);
    uint32_t na = K(w_KERNEL32_GetTempPathA, 600, ta), nw = K(w_KERNEL32_GetTempPathW, 600, tw);
    uint32_t small = K(w_KERNEL32_GetTempPathW, 3, tw + 800);
    check("GetTempPathW", na == nw && !strcmp(gptr(ta), W2A(tw)) && small == na + 1, "\"%s\" %u, small -> %u", W2A(tw), nw, small);
    K(w_KERNEL32_CreateDirectoryA, gs("C:\\CRYSIS\\TEMP"), 0);
    uint32_t tf = buf(600);
    uint32_t u = K(w_KERNEL32_GetTempFileNameW, tw, gw("wa"), 0, tf);
    char th[2048];
    int made = path_to_host(W2A(tf), th, sizeof th, 0);
    check("GetTempFileNameW", u && made && strstr(W2A(tf), "\\wa"), "\"%s\" -> unique %x, host file %s", W2A(tf), u, made ? "exists" : "missing");
    /* disk space against statvfs of the user folder */
    struct statvfs v;
    statvfs(userdir, &v);
    uint32_t fa = buf(8), ft = buf(8), ff = buf(8);
    r = K(w_KERNEL32_GetDiskFreeSpaceExW, 0, fa, ft, ff);
    uint64_t htot = (uint64_t)v.f_blocks * v.f_frsize, hav = (uint64_t)v.f_bavail * v.f_frsize;
    check("GetDiskFreeSpaceExW", r && R64(ft) == htot && llabs64((int64_t)(R64(fa) - hav)) < (64ll << 20),
          "total %llu (host %llu) avail %llu (host %llu)", (unsigned long long)R64(ft), (unsigned long long)htot, (unsigned long long)R64(fa), (unsigned long long)hav);
    uint32_t spc = buf(4), bps = buf(4), fc = buf(4), tc = buf(4);
    r = K(w_KERNEL32_GetDiskFreeSpaceW, 0, spc, bps, fc, tc);
    uint64_t t2 = (uint64_t)R32(spc) * R32(bps) * R32(tc);
    check("GetDiskFreeSpaceW", r && R32(bps) == 512 && (t2 == htot || R32(tc) == 0xffffffffu), "spc %u bps %u total clusters %u -> %llu bytes", R32(spc), R32(bps), R32(tc), (unsigned long long)t2);
    /* hard link: the host decides (exFAT has none) */
    char hl[2048], hl2[2048];
    snprintf(hl, sizeof hl, "%s/wa_probe_a", userdir);
    snprintf(hl2, sizeof hl2, "%s/wa_probe_b", userdir);
    FILE *pf = fopen(hl, "w"); if (pf) fclose(pf);
    int host_links = link(hl, hl2) == 0;
    unlink(hl2); unlink(hl);
    r = K(w_KERNEL32_CreateHardLinkA, gs("C:\\CRYSIS\\wa_link.bin"), gs("C:\\CRYSIS\\wa_t1.bin"), 0);
    uint32_t le = get_last_error();
    char hlk[2048];
    snprintf(hlk, sizeof hlk, "%s/wa_link.bin", userdir);
    check("CreateHardLinkA", host_links ? (r && stat(hlk, &st) == 0 && st.st_nlink == 2) : (!r && le == 1),
          "host supports links %d: r %u err %u", host_links, r, le);
    r = K(w_KERNEL32_CreateHardLinkW, gw("C:\\CRYSIS\\wa_link2.bin"), gw("C:\\CRYSIS\\nothere"), 0);
    check("CreateHardLinkW", !r && get_last_error() == 2, "missing source: r %u err %u", r, get_last_error());
    r = K(w_KERNEL32_CreateSymbolicLinkW, gw("C:\\CRYSIS\\sym"), gw("C:\\CRYSIS\\wa_t1.bin"), 0);
    check("CreateSymbolicLinkA/W", !r && get_last_error() == 1314, "r %u err %u (unelevated user)", r, get_last_error());
}

static void t_memory_process(void)
{
    struct sysinfo si;
    sysinfo(&si);
    uint64_t tot = (uint64_t)si.totalram * si.mem_unit;
    if (tot > 0x100000000ull) tot = 0x100000000ull - 0x100000ull;   /* (server: the cap is 1 MB below 4 GB, src-patches/winapi-0002) */
    uint32_t m = buf(64);
    W32(m, 64);
    uint32_t r = K(w_KERNEL32_GlobalMemoryStatusEx, m);
    uint64_t hostt = (uint64_t)si.totalram * si.mem_unit, hostf = ((uint64_t)si.freeram + si.bufferram) * si.mem_unit;
    uint32_t load_min = (uint32_t)((hostt - (hostf < hostt ? hostf : hostt)) * 100 / hostt);   /* MemAvailable >= free+buffers */
    check("GlobalMemoryStatusEx", r && R32(m + 4) <= load_min + 1 && R64(m + 8) == tot && R64(m + 16) <= tot && R64(m + 40) == 0x7ffe0000ull && R64(m + 48) < R64(m + 40) && R32(m + 4) <= 100,
          "phys %llu (host capped %llu) avail %llu load %u%% virt %llx avail %llx", (unsigned long long)R64(m + 8), (unsigned long long)tot,
          (unsigned long long)R64(m + 16), R32(m + 4), (unsigned long long)R64(m + 40), (unsigned long long)R64(m + 48));
    W32(m, 32);
    r = K(w_KERNEL32_GlobalMemoryStatusEx, m);
    check("GlobalMemoryStatusEx(bad length)", !r && get_last_error() == 87, "r %u err %u", r, get_last_error());
    uint32_t ms = buf(32);
    K(w_KERNEL32_GlobalMemoryStatus, ms);
    uint64_t t2 = tot > 0x7fffffffull ? 0x7fffffffull : tot;
    check("GlobalMemoryStatus", R32(ms + 8) == t2, "phys %u (expected %llu)", R32(ms + 8), (unsigned long long)t2);
    /* GetProcessTimes vs getrusage */
    struct rusage a, b;
    getrusage(RUSAGE_SELF, &a);
    uint32_t t = buf(32);
    r = K(w_KERNEL32_GetProcessTimes, 0xffffffffu, t, t + 8, t + 16, t + 24);
    getrusage(RUSAGE_SELF, &b);
    uint64_t ua = a.ru_utime.tv_sec * 10000000ull + a.ru_utime.tv_usec * 10ull, ub = b.ru_utime.tv_sec * 10000000ull + b.ru_utime.tv_usec * 10ull;
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    int64_t age = (int64_t)(ft_of(now) - R64(t));
    check("GetProcessTimes", r && R64(t + 24) >= ua && R64(t + 24) <= ub && age >= 0 && age < 600ll * 10000000ll && R64(t + 8) == 0,
          "user %llu in [%llu,%llu], created %.3f s ago", (unsigned long long)R64(t + 24), (unsigned long long)ua, (unsigned long long)ub, age / 1e7);
    /* GetProcessMemoryInfo vs /proc/self/status, through LoadLibraryA("psapi.dll") + GetProcAddress too */
    uint32_t pmc = buf(44);
    r = K(w_PSAPI_GetProcessMemoryInfo, 0xffffffffu, pmc, 44);
    FILE *f = fopen("/proc/self/status", "r");
    char line[256];
    unsigned long long rss = 0;
    while (f && fgets(line, sizeof line, f)) if (sscanf(line, "VmRSS: %llu kB", &rss) == 1) break;
    if (f) fclose(f);
    rss *= 1024;
    int64_t diff = (int64_t)R32(pmc + 12) - (int64_t)rss;
    uint32_t hm = K(w_KERNEL32_LoadLibraryA, gs("psapi.dll"));
    uint32_t pa = hm ? K(w_KERNEL32_GetProcAddress, hm, gs("GetProcessMemoryInfo")) : 0;
    check("GetProcessMemoryInfo", r && R32(pmc) == 44 && llabs64(diff) < (int64_t)(rss / 5 + (8 << 20)) && R32(pmc + 32) > 0 && hm && pa,
          "working set %u (host VmRSS %llu), private %u, psapi.dll %x GetProcAddress %x", R32(pmc + 12), rss, R32(pmc + 32), hm, pa);
    /* power, wow64 */
    uint32_t ps = buf(12);
    r = K(w_KERNEL32_GetSystemPowerStatus, ps);
    check("GetSystemPowerStatus", r && R8(ps) == 1 && R8(ps + 1) == 128, "AC %u battery flag %u", R8(ps), R8(ps + 1));
    uint32_t wb = buf(260);
    r = K(w_KERNEL32_GetSystemWow64DirectoryA, wb, 260);
    check("GetSystemWow64DirectoryA", !r && get_last_error() == 120, "r %u err %u (32-bit XP: no WOW64)", r, get_last_error());
    /* tick count, processor number, write buffers */
    uint32_t t32 = K0(w_KERNEL32_GetTickCount);
    uint32_t lo64 = K0(w_KERNEL32_GetTickCount64);
    check("GetTickCount64", llabs64((int64_t)lo64 - (int64_t)t32) < 50, "%u vs GetTickCount %u", lo64, t32);
    uint32_t sib = buf(36);
    K(w_KERNEL32_GetSystemInfo, sib);
    uint32_t cpu = K0(w_KERNEL32_GetCurrentProcessorNumber);
    check("GetCurrentProcessorNumber", cpu < R32(sib + 20), "%u of %u (host cpu %d)", cpu, R32(sib + 20), sched_getcpu());
    K0(w_KERNEL32_FlushProcessWriteBuffers);
    check("FlushProcessWriteBuffers", 1, "returned");
}

static void t_sync(void)
{
    /* FLS: alloc/set/get, FlsFree calls the (lifted) callback once for this thread's value */
    uint32_t ctr = buf(4);
    uint32_t i = K(w_KERNEL32_FlsAlloc, 0x401060u);
    uint32_t s = K(w_KERNEL32_FlsSetValue, i, ctr);
    uint32_t g = K(w_KERNEL32_FlsGetValue, i);
    uint32_t f = K(w_KERNEL32_FlsFree, i);
    uint32_t g2 = K(w_KERNEL32_FlsGetValue, i);
    uint32_t e2 = get_last_error();
    check("FlsAlloc/FlsSetValue/FlsGetValue/FlsFree", i != 0xffffffffu && s && g == ctr && f && R32(ctr) == 1 && !g2 && e2 == 87,
          "index %u get %x callback ran %u time(s), get after free -> err %u", i, g, R32(ctr), e2);
    uint32_t hk = K(w_KERNEL32_GetModuleHandleA, gs("kernel32.dll"));
    uint32_t pf = K(w_KERNEL32_GetProcAddress, hk, gs("FlsAlloc"));
    check("GetProcAddress(kernel32, FlsAlloc)", pf != 0, "%x", pf);
    /* Encode/DecodePointer */
    uint32_t e = K(w_KERNEL32_EncodePointer, 0x12345678u), d = K(w_KERNEL32_DecodePointer, e);
    uint32_t re = K(w_NTDLL_RtlEncodePointer, 0x12345678u);
    check("EncodePointer/DecodePointer", e != 0x12345678u && d == 0x12345678u && re == e, "enc %x dec %x rtl %x", e, d, re);
    /* SignalObjectAndWait */
    uint32_t e1 = K(w_KERNEL32_CreateEventA, 0, 1, 0, 0), e2h = K(w_KERNEL32_CreateEventA, 0, 1, 1, 0);
    uint32_t r = K(w_KERNEL32_SignalObjectAndWait, e1, e2h, 0, 0);
    uint32_t w1 = K(w_KERNEL32_WaitForSingleObject, e1, 0);
    uint32_t e3 = K(w_KERNEL32_CreateEventA, 0, 1, 0, 0);
    uint32_t r2 = K(w_KERNEL32_SignalObjectAndWait, e1, e3, 20, 0);
    uint32_t mx = K(w_KERNEL32_CreateMutexA, 0, 0, 0);
    uint32_t r3 = K(w_KERNEL32_SignalObjectAndWait, mx, e2h, 0, 0);
    uint32_t le3 = get_last_error();
    check("SignalObjectAndWait", r == 0 && w1 == 0 && r2 == 0x102 && r3 == 0xffffffffu && le3 == 288,
          "signal+wait set %x, signalled %x, timeout %x, unowned mutex %x/err %u", r, w1, r2, r3, le3);
    /* CreateEventExW / CreateSemaphoreExW */
    uint32_t ev = K(w_KERNEL32_CreateEventExW, 0, gw("name"), 3, 0x1f0003);
    uint32_t a1 = K(w_KERNEL32_WaitForSingleObject, ev, 0), a2 = K(w_KERNEL32_WaitForSingleObject, ev, 0);
    uint32_t ev2 = K(w_KERNEL32_CreateEventExW, 0, 0, 2, 0x1f0003);
    uint32_t b1 = K(w_KERNEL32_WaitForSingleObject, ev2, 0), b2 = K(w_KERNEL32_WaitForSingleObject, ev2, 0);
    check("CreateEventExW", ev && a1 == 0 && a2 == 0 && b1 == 0 && b2 == 0x102, "manual %x %x, auto %x %x", a1, a2, b1, b2);
    uint32_t sm = K(w_KERNEL32_CreateSemaphoreExW, 0, 1, 2, 0, 0, 0x1f0003);
    uint32_t c1 = K(w_KERNEL32_WaitForSingleObject, sm, 0), c2 = K(w_KERNEL32_WaitForSingleObject, sm, 0);
    check("CreateSemaphoreExW", sm && c1 == 0 && c2 == 0x102, "%x %x", c1, c2);
    /* InitOnceExecuteOnce: the lifted once_fn runs once; context comes back */
    uint32_t once = buf(4), cnt = buf(4), ctx = buf(4), ctx2 = buf(4);
    uint32_t o1 = K(w_KERNEL32_InitOnceExecuteOnce, once, 0x401040u, cnt, ctx);
    uint32_t o2 = K(w_KERNEL32_InitOnceExecuteOnce, once, 0x401040u, cnt, ctx2);
    check("InitOnceExecuteOnce", o1 && o2 && R32(cnt) == 1 && R32(ctx) == 0x1234 && R32(ctx2) == 0x1234,
          "calls %u ctx %x/%x", R32(cnt), R32(ctx), R32(ctx2));
    /* threadpool: not implemented, fails cleanly */
    uint32_t tp = K(w_KERNEL32_CreateThreadpoolTimer, 0x401060u, 0, 0);
    check("CreateThreadpoolTimer(not implemented)", tp == 0 && get_last_error() == 50, "NULL, err %u (fails cleanly; NOT an implementation)", get_last_error());
}

static void t_time(void)
{
    /* NULL zone: host localtime_r */
    uint32_t u = buf(16), l = buf(16);
    W16(u, 2026); W16(u + 2, 7); W16(u + 6, 1); W16(u + 8, 12); W16(u + 10, 30); W16(u + 12, 15); W16(u + 14, 250);
    uint32_t r = K(w_KERNEL32_SystemTimeToTzSpecificLocalTime, 0, u, l);
    struct tm tm = {0};
    tm.tm_year = 126; tm.tm_mon = 6; tm.tm_mday = 1; tm.tm_hour = 12; tm.tm_min = 30; tm.tm_sec = 15;
    time_t tt = timegm(&tm);
    struct tm lt;
    localtime_r(&tt, &lt);
    check("SystemTimeToTzSpecificLocalTime(host zone)", r && R16(l) == lt.tm_year + 1900 && R16(l + 6) == lt.tm_mday && R16(l + 8) == lt.tm_hour &&
          R16(l + 10) == lt.tm_min && R16(l + 14) == 250, "%04u-%02u-%02u %02u:%02u (host %02d:%02d)", R16(l), R16(l + 2), R16(l + 6), R16(l + 8), R16(l + 10), lt.tm_hour, lt.tm_min);
    /* a zone with rules: Central European (Bias -60, DST last Sunday of March 02:00 .. last Sunday of October 03:00) */
    uint32_t z = buf(172);
    W32(z, (uint32_t)-60);
    W16(z + 68 + 2, 10); W16(z + 68 + 4, 0); W16(z + 68 + 6, 5); W16(z + 68 + 8, 3);
    W16(z + 152 + 2, 3); W16(z + 152 + 4, 0); W16(z + 152 + 6, 5); W16(z + 152 + 8, 2);
    W32(z + 168, (uint32_t)-60);
    uint32_t r1 = K(w_KERNEL32_SystemTimeToTzSpecificLocalTime, z, u, l);
    int summer = R16(l + 8);
    W16(u + 2, 1); W16(u + 6, 15);
    uint32_t r2 = K(w_KERNEL32_SystemTimeToTzSpecificLocalTime, z, u, l);
    int winter = R16(l + 8);
    /* 2026-03-29 00:59 UTC = 01:59 CET (before), 01:00 UTC = 03:00 CEST (after) */
    W16(u + 2, 3); W16(u + 6, 29); W16(u + 8, 0); W16(u + 10, 59);
    K(w_KERNEL32_SystemTimeToTzSpecificLocalTime, z, u, l);
    int before = R16(l + 8) * 100 + R16(l + 10);
    W16(u + 8, 1); W16(u + 10, 0);
    K(w_KERNEL32_SystemTimeToTzSpecificLocalTime, z, u, l);
    int after = R16(l + 8) * 100 + R16(l + 10);
    check("SystemTimeToTzSpecificLocalTime(CET rules)", r1 && r2 && summer == 14 && winter == 13 && before == 159 && after == 300,
          "July 12:30Z -> %d h, January -> %d h, 2026-03-29 00:59Z -> %04d, 01:00Z -> %04d", summer, winter, before, after);
    /* NtQuerySystemTime / RtlTimeToSecondsSince1970 (taken over shims) */
    uint32_t ft = buf(8), sec = buf(4);
    K(w_NTDLL_NtQuerySystemTime, ft);
    K(w_NTDLL_RtlTimeToSecondsSince1970, ft, sec);
    time_t now = time(NULL);
    check("NtQuerySystemTime/RtlTimeToSecondsSince1970", llabs64((int64_t)R32(sec) - (int64_t)now) <= 1, "%u vs host %lld", R32(sec), (long long)now);
    /* wide date/time formats = the runtime's A ones */
    uint32_t st = buf(16);
    W16(st, 2026); W16(st + 2, 12); W16(st + 4, 0); W16(st + 6, 20); W16(st + 8, 14); W16(st + 10, 5); W16(st + 12, 9);
    uint32_t a = buf(128), w = buf(256);
    uint32_t na = K(w_KERNEL32_GetDateFormatA, 0x409, 0, st, 0, a, 128), nw = K(w_KERNEL32_GetDateFormatW, 0x409, 0, st, 0, w, 128);
    check("GetDateFormatW", na && na == nw && !strcmp(gptr(a), W2A(w)), "\"%s\" %u = A \"%s\" %u", W2A(w), nw, gptr(a), na);
    na = K(w_KERNEL32_GetTimeFormatA, 0x409, 0, st, 0, a, 128); nw = K(w_KERNEL32_GetTimeFormatW, 0x409, 0, st, 0, w, 128);
    check("GetTimeFormatW", na && na == nw && !strcmp(gptr(a), W2A(w)), "\"%s\" %u = A \"%s\" %u", W2A(w), nw, gptr(a), na);
}

static void t_security(void)
{
    /* CrySystem's sequence (security.c header) */
    uint32_t dacl = buf(4), sd = buf(4), tok = buf(4), want = buf(4), map = buf(16), ps = buf(20), pl = buf(4), gr = buf(4), stt = buf(4);
    uint32_t e = K(w_ADVAPI32_GetNamedSecurityInfoA, gs("."), 1, 7, 0, 0, dacl, 0, sd);
    uint32_t t0 = K(w_ADVAPI32_OpenThreadToken, 0xfffffffeu, 8, 1, tok);
    uint32_t le0 = get_last_error();
    uint32_t i1 = K(w_ADVAPI32_ImpersonateSelf, 2);
    uint32_t t1 = K(w_ADVAPI32_OpenThreadToken, 0xfffffffeu, 8, 1, tok);
    W32(want, 0x40000000u);             /* GENERIC_WRITE, mapped below */
    W32(map, 0x120089); W32(map + 4, 0x120116); W32(map + 8, 0x1200a0); W32(map + 12, 0x1f01ff);
    K(w_ADVAPI32_MapGenericMask, want, map);
    uint32_t mapped = R32(want);
    W32(pl, 20);
    uint32_t ac = K(w_ADVAPI32_AccessCheck, R32(sd), R32(tok), mapped, map, ps, pl, gr, stt);
    K0(w_ADVAPI32_RevertToSelf);
    uint32_t t2 = K(w_ADVAPI32_OpenThreadToken, 0xfffffffeu, 8, 1, buf(4));
    check("GetNamedSecurityInfoA", e == 0 && R32(sd) && R32(dacl) == R32(sd) + R32(R32(sd) + 16), "err %u sd %x dacl %x", e, R32(sd), R32(dacl));
    check("OpenThreadToken", !t0 && le0 == 1008 && i1 && t1 && R32(tok) && !t2, "no impersonation -> err %u; after ImpersonateSelf %u token %x; after RevertToSelf %u", le0, t1, R32(tok), t2);
    check("MapGenericMask", mapped == 0x120116, "GENERIC_WRITE -> %x", mapped);
    check("AccessCheck", ac && R32(stt) == 1 && R32(gr) == 0x120116, "r %u status %u granted %x (FILE_GENERIC_WRITE on \".\")", ac, R32(stt), R32(gr));
    /* a descriptor whose DACL only allows reading: write is refused */
    uint32_t sd2 = R32(sd), d = sd2 + R32(sd2 + 16);
    W32(d + 8 + 4, 0x1200a9);           /* the owner ACE: read/execute only */
    uint32_t a2 = K(w_ADVAPI32_AccessCheck, sd2, R32(tok), 0x120116, map, ps, pl, gr, stt);
    uint32_t a3 = K(w_ADVAPI32_AccessCheck, sd2, R32(tok), 0x40000000u, map, ps, pl, gr, stt);
    check("AccessCheck(read-only DACL, unmapped generic)", a2 && R32(stt) == 0 && R32(gr) == 0 && !a3 && get_last_error() == 1360,
          "status %u granted %x; generic bits -> r %u err %u", R32(stt), R32(gr), a3, get_last_error());
    uint32_t e2 = K(w_ADVAPI32_GetNamedSecurityInfoA, gs("C:\\CRYSIS\\nothere.txt"), 1, 4, 0, 0, dacl, 0, sd);
    check("GetNamedSecurityInfoA(missing)", e2 == 2, "err %u", e2);
    K(w_KERNEL32_LocalFree, sd2);
    uint32_t rb = buf(32);
    uint32_t r = K(w_ADVAPI32_SystemFunction036, rb, 32);
    int nz = 0;
    for (int i = 0; i < 32; i++) nz += R8(rb + i) != 0;
    check("SystemFunction036", r && nz > 16, "%d of 32 bytes nonzero", nz);
}

static void t_user_shell(void)
{
    uint32_t dm = buf(156);
    W16(dm + 36, 156);
    uint32_t r = K(w_USER32_EnumDisplaySettingsA, 0, 0xffffffffu, dm);
    uint32_t r2 = K(w_USER32_EnumDisplaySettingsA, 0, 1, dm + 0);
    check("EnumDisplaySettingsA", r && R32(dm + 108) == 1920 && R32(dm + 112) == 1200 && R32(dm + 104) == 32 && R32(dm + 120) == 60 && !r2,
          "%ux%u %u bpp %u Hz; index 1 -> %u", R32(dm + 108), R32(dm + 112), R32(dm + 104), R32(dm + 120), r2);
    check("GetKeyboardType", K(w_USER32_GetKeyboardType, 0) == 4 && K(w_USER32_GetKeyboardType, 2) == 12, "type 4, 12 function keys");
    uint32_t mp = buf(40);
    W32(mp, 40); W32(mp + 12, gw("text")); W32(mp + 16, gw("caption")); W32(mp + 20, 4);
    uint32_t mb = K(w_USER32_MessageBoxIndirectW, mp);
    check("MessageBoxIndirectW", mb == K(w_USER32_MessageBoxW, 0, gw("text"), gw("caption"), 4), "-> %u (= MessageBoxW)", mb);
    uint32_t pa = buf(260), pw = buf(520);
    uint32_t h1 = K(w_SHELL32_SHGetFolderPathA, 0, 5, 0, 0, pa), h2 = K(w_SHELL32_SHGetFolderPathW, 0, 5, 0, 0, pw);
    check("SHGetFolderPathA", h1 == 0 && h2 == 0 && !strcmp(gptr(pa), W2A(pw)), "\"%s\"", gptr(pa));
    uint32_t hay = gw("Hello World"), q = K(w_SHLWAPI_StrStrIW, hay, gw("wORLD")), q2 = K(w_SHLWAPI_StrStrIW, hay, gw("")), q3 = K(w_SHLWAPI_StrStrIW, hay, gw("xyz"));
    check("StrStrIW", q == hay + 12 && !q2 && !q3, "offset %d, empty -> %x, none -> %x", q ? (int)(q - hay) / 2 : -1, q2, q3);
    static const char *const cases[][3] = {
        {"C:\\a\\b.txt", "C:\\a", "1"}, {"C:\\a.txt", "C:\\", "1"}, {"C:\\", "C:\\", "0"}, {"\\\\srv\\share", "\\\\srv", "1"}, {"file", "", "1"}, {"C:", "C:", "0"}};
    int ok = 1;
    char det[512] = "";
    for (int i = 0; i < 6; i++) {
        uint32_t p = gw(cases[i][0]);
        uint32_t rr = K(w_SHLWAPI_PathRemoveFileSpecW, p);
        int good = !strcmp(W2A(p), cases[i][1]) && rr == (uint32_t)atoi(cases[i][2]);
        ok &= good;
        snprintf(det + strlen(det), sizeof det - strlen(det), "%s->%s(%u)%s ", cases[i][0], W2A(p), rr, good ? "" : "!");
    }
    check("PathRemoveFileSpecW", ok, "%s", det);
}

static void t_console_dbghelp(void)
{
    uint32_t out = K(w_KERNEL32_GetStdHandle, (uint32_t)-11);
    uint32_t v = K(w_KERNEL32_VerifyConsoleIoHandle, out);
    check("VerifyConsoleIoHandle", v == (uint32_t)(isatty(1) != 0), "%u (host isatty(1) %d)", v, isatty(1));
    const char *m1 = "WA-MARK-WRITECONSOLEA\n";
    uint32_t n = buf(4);
    fflush(stdout);
    uint32_t r = K(w_KERNEL32_WriteConsoleA, out, gs(m1), (uint32_t)strlen(m1), n, 0);
    uint32_t r2 = K(w_KERNEL32_WriteConsoleW, out, gw("WA-MARK-WRITECONSOLEW\n"), 22, n + 0, 0);
    uint32_t r3 = K(w_KERNEL32_WriteFile, out, gs("WA-MARK-WRITEFILE\n"), 18, n, 0);
    check("WriteConsoleA/W, WriteFile(std)", r && r2 && r3, "wrote (run_tests.sh checks the 3 markers on stdout)");
    check("SetConsoleTitleA", K(w_KERNEL32_SetConsoleTitleA, gs("Crysis server")) == 1, "1");
    uint32_t si = K(w_DBGHELP_SymInitialize, 0xffffffffu, 0, 1);
    uint32_t hd = K(w_KERNEL32_LoadLibraryA, gs("dbghelp.dll"));
    uint32_t pa = hd ? K(w_KERNEL32_GetProcAddress, hd, gs("StackWalk")) : 0;
    check("dbghelp (SymInitialize etc.)", si == 0 && get_last_error() == 50 && K(w_DBGHELP_SymSetOptions, 0x16) == 0x16 && hd && pa,
          "SymInitialize FALSE (clean failure), dbghelp.dll %x StackWalk %x", hd, pa);
}

static void t_crt_paths(void)
{
    /* the command line: GetCommandLineA/W and Wine msvcr80's __getmainargs see the "--" arguments */
    char *ca = gptr(K0(w_KERNEL32_GetCommandLineA));
    char *cw = W2A(K0(w_KERNEL32_GetCommandLineW));
    uint32_t pargc = buf(4), pargv = buf(4), penv = buf(4), psi = buf(4);
    uint32_t gm = dll_export("msvcr80.dll", "__getmainargs");
    guest_call(C, gm, 5, pargc, pargv, penv, 0, psi);
    int argc = (int)R32(pargc);
    uint32_t argv = R32(pargv);
    int ok = argc == harness_argc - 1 + 2;   /* exe, -dedicated, then the expected ones */
    char det[1024];
    snprintf(det, sizeof det, "argc %d:", argc);
    for (int i = 0; i < argc && i < 12; i++) snprintf(det + strlen(det), sizeof det - strlen(det), " [%s]", gptr(R32(argv + 4 * i)));
    for (int i = 1; ok && i < harness_argc; i++)
        ok = !strcmp(gptr(R32(argv + 4 * (i + 1))), harness_argv[i]);
    check("command line: __getmainargs (Wine msvcr80)", ok && argc >= 2 && !strcmp(gptr(R32(argv + 4)), "-dedicated"), "%s", det);
    check("command line: GetCommandLineA/W", !strcmp(ca, cw) && strstr(ca, "-dedicated") && (harness_argc < 2 || strstr(ca, harness_argv[1])), "A [%s] W [%s]", ca, cw);
    /* delay load: msvcr80's rand_s reaches advapi32!SystemFunction036 through its hidden delay import */
    uint32_t rv = buf(4);
    uint32_t rs = guest_call(C, dll_export("msvcr80.dll", "rand_s"), 1, rv);
    uint32_t rv2 = buf(4);
    uint32_t rs2 = guest_call(C, dll_export("msvcr80.dll", "rand_s"), 1, rv2);
    check("ResolveDelayLoadedAPI (msvcr80 rand_s -> advapi32!SystemFunction036)", rs == 0 && rs2 == 0 && R32(rv) != R32(rv2), "rand_s %u %u values %08x %08x", rs, rs2, R32(rv), R32(rv2));
    check("DelayLoadFailureHook", K(w_KERNEL32_DelayLoadFailureHook, gs("x.dll"), gs("f")) == 0, "NULL (as Windows/Wine for unknown names)");
    /* taken-over shims: a few direct checks */
    uint32_t ln = buf(170);
    uint32_t r = K(w_KERNEL32_GetUserDefaultLocaleName, ln, 85);
    check("GetUserDefaultLocaleName/LocaleNameToLCID", r == 6 && !strcmp(W2A(ln), "en-US") && K(w_KERNEL32_LocaleNameToLCID, ln, 0) == 0x409, "\"%s\"", W2A(ln));
    uint32_t good = gs("abc");
    check("IsBadStringPtrA", K(w_KERNEL32_IsBadStringPtrA, good, 100) == 0 && K(w_KERNEL32_IsBadStringPtrA, 0x7f000000u, 4) == 1 && K(w_KERNEL32_IsBadStringPtrA, 0, 1) == 1 &&
          K(w_KERNEL32_IsBadStringPtrA, 0, 0) == 0, "valid 0, unmapped 1, NULL 1, max 0 -> 0");
    check("IsBadStringPtrW", K(w_KERNEL32_IsBadStringPtrW, gw("abc"), 100) == 0 && K(w_KERNEL32_IsBadStringPtrW, 0x7f000000u, 4) == 1, "valid 0, unmapped 1");
}


static void t_shims(void)
{
    /* taken-over shims (shim_win.c) not covered above */
    uint32_t ea = K0(w_KERNEL32_GetEnvironmentStringsA), e = K0(w_KERNEL32_GetEnvironmentStrings);
    check("GetEnvironmentStringsA", ea == e && ea && !strncmp(gptr(ea), "WINDIR=", 7), "= GetEnvironmentStrings \"%s\"", gptr(ea));
    uint32_t b = buf(64);
    uint32_t n = K(w_KERNEL32_GetLocaleInfoEx, gw("en-US"), 0x5c, b, 32);
    uint32_t b2 = buf(8);
    uint32_t n2 = K(w_KERNEL32_GetLocaleInfoEx, gw("en-US"), 0x20000000u | 0x1004 /* LOCALE_IDEFAULTANSICODEPAGE */, b2, 2);
    uint32_t n3 = K(w_KERNEL32_GetLocaleInfoEx, gw("en-US"), 0x20000000u | 0x1001 /* LOCALE_SENGLANGUAGE: a string */, b2 + 4, 2);
    uint32_t e3 = get_last_error();
    uint32_t bad = K(w_KERNEL32_GetLocaleInfoEx, gw("xx-YY"), 0x5c, b, 32);
    check("GetLocaleInfoEx", n == 6 && !strcmp(W2A(b), "en-US") && n2 == 2 && R32(b2) == 1252 && !n3 && e3 == 1004 && !bad,
          "SNAME \"%s\", ANSI code page %u, string as number -> %u/err %u, unknown locale %u", W2A(b), R32(b2), n3, e3, bad);
    check("IsValidLocaleName", K(w_KERNEL32_IsValidLocaleName, gw("en-US")) == 1 && K(w_KERNEL32_IsValidLocaleName, gw("xx-YY")) == 0, "en-US 1, xx-YY 0");
    n = K(w_KERNEL32_LCIDToLocaleName, 0x409, b, 32, 0);
    check("LCIDToLocaleName", n == 6 && !strcmp(W2A(b), "en-US"), "\"%s\"", W2A(b));
    uint32_t ctr = buf(4), lp = buf(4);
    uint32_t r = K(w_KERNEL32_EnumSystemLocalesEx, 0x401040u, ctr, lp, 0);   /* once_fn: ++*flags, *lparam = 0x1234 */
    check("EnumSystemLocalesEx", r == 1 && R32(ctr) == 1 && R32(lp) == 0x1234, "callback ran %u time(s)", R32(ctr));
    uint32_t bm = buf(8), bits = buf(8);
    K(w_NTDLL_RtlInitializeBitMap, bm, bits, 64);
    K(w_NTDLL_RtlSetBits, bm, 3, 10);
    check("RtlInitializeBitMap/RtlSetBits/RtlAreBitsSet/RtlAreBitsClear",
          R32(bm) == 64 && R64(bits) == (0x3ffull << 3) && K(w_NTDLL_RtlAreBitsSet, bm, 3, 10) == 1 && K(w_NTDLL_RtlAreBitsSet, bm, 2, 10) == 0 &&
          K(w_NTDLL_RtlAreBitsClear, bm, 13, 51) == 1 && K(w_NTDLL_RtlAreBitsClear, bm, 12, 2) == 0, "bits %llx", (unsigned long long)R64(bits));
    uint32_t cs = buf(24);
    K(w_KERNEL32_InitializeCriticalSectionEx, cs, 4000, 0x10000000u);
    uint32_t dbg = R32(cs);
    K(w_KERNEL32_EnterCriticalSection, cs);
    uint32_t te = K(w_KERNEL32_TryEnterCriticalSection, cs);
    K(w_KERNEL32_LeaveCriticalSection, cs);
    K(w_KERNEL32_LeaveCriticalSection, cs);
    check("InitializeCriticalSectionEx", dbg && R32(dbg + 4) == cs && te == 1, "DebugInfo %x back-pointer ok, recursive TryEnter %u", dbg, te);
    uint32_t sp = K(w_KERNEL32_EncodeSystemPointer, 0x401000u);
    check("EncodeSystemPointer/DecodeSystemPointer", K(w_KERNEL32_DecodeSystemPointer, sp) == 0x401000u, "%x", sp);
    uint32_t ch = buf(16);
    W8(ch, 0x80); memcpy(gptr(ch + 1), "msvcrt", 7);
    uint32_t fl = K(w_NTDLL___wine_dbg_get_channel_flags, ch);
    uint32_t hd = K(w_NTDLL___wine_dbg_header, 0, ch, gs("fn"));      /* fixme: on */
    uint32_t hd2 = K(w_NTDLL___wine_dbg_header, 3, ch, gs("fn"));     /* trace: off */
    uint32_t ou = K(w_NTDLL___wine_dbg_output, gs("hello\n"));
    uint32_t sd = K(w_NTDLL___wine_dbg_strdup, gs("copy"));
    check("__wine_dbg_* (Wine debug channels)", fl == 3 && hd == 1 && hd2 == 0xffffffffu && ou == 6 && sd && !strcmp(gptr(sd), "copy"),
          "flags %u header fixme %u trace %x output %u strdup \"%s\"", fl, hd, hd2, ou, sd ? gptr(sd) : "");
    /* RtlUnwind (ntdll name -> the runtime's eh.c RtlUnwind): with no frame list entry to unwind to it would
       walk fs:[0]; not called here (needs EH frames): reported NOT TESTED in REPORT.md */
}

int harness_main(CPU *c)
{
    C = c;
    userdir = harness_argc > 0 ? harness_argv[0] : ".";
    winapi_init();
    t_files();
    t_memory_process();
    t_sync();
    t_time();
    t_security();
    t_user_shell();
    t_console_dbghelp();
    t_crt_paths();
    t_shims();
    printf("TOTAL: %d pass, %d fail\n", npass, nfail);
    fflush(stdout);
    return nfail ? 1 : 0;
}
