/* port_gfx.c: the Crysis client's settings for the toolkit's Direct3D 9 bridge (port/client/gfx). Host code only.

   The card the game is told it has. The Proton reference run of the original 32-bit Direct3D 9 game on this PC
   (baseline/runs/B_bin32_dx9: Game.log lines 34-35, DXVK's lines in steam-0.log 3816-3819) was told
   "AMD Radeon RX 6700 XT", PCI 1002:73df, because DXVK hides Intel cards (d3d9.hideIntelGpu, default True) and
   reports that AMD card in their place. DXVK 3.1.1 native gives the same answer by default; it is written out here
   so the identity is a recorded setting of the port and not a default that could move with another DXVK:
   DXVK_CONFIG gets d3d9.customVendorId, d3d9.customDeviceId and d3d9.customDeviceDesc (the bridge appends this text
   to its own settings, port_d3d9_dxvk_config in runtime/d3d9/d3d9.c).
   Not settable in DXVK: the driver name. Native 64-bit DXVK reports "aticfx64.dll", the 32-bit DXVK under Proton
   reported (INFERRED from DXVK's source) "aticfx32.dll"; the game's Game.log prints neither. */
#include <stddef.h>

const char *port_d3d9_dxvk_config(void)
{
    return "d3d9.customVendorId = 1002; d3d9.customDeviceId = 73df; d3d9.customDeviceDesc = \"AMD Radeon RX 6700 XT\";";
}

/* Measurement only (port/client/gfx, finish line F4): every 10 s one log line "stats:" with the frames presented,
   the program's memory (the guest address space in use: the translated modules' images and every region the
   runtime handed out, VirtualAlloc'ed and heap segments alike; the highest address in use), the host process's
   resident memory and its processor time. Reads only; changes nothing the program sees. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#include "runtime.h"
int mem_ranges(uint32_t *base, uint32_t *size, int max);
static long host_rss_kb(void)
{
    FILE *f = fopen("/proc/self/status", "r");
    char l[256];
    long v = -1;
    if (!f) return -1;
    while (fgets(l, sizeof l, f))
        if (!strncmp(l, "VmRSS:", 6)) { v = atol(l + 6); break; }
    fclose(f);
    return v;
}
/* the bridge's lock traffic (runtime/d3d9/d3d9.c, port/client/level l0003): totals and per frame since the last line */
__attribute__((weak)) void d3d9_lock_stats(uint64_t *out, int n);
static void lock_line(double wall)
{
    static uint64_t last[11];
    static unsigned long last_frames;
    uint64_t v[11] = {0};
    if (!d3d9_lock_stats) return;
    d3d9_lock_stats(v, 11);
    unsigned long fr = frame_count - last_frames;
    double pf = fr ? 1.0 / fr : 0;
    LOG(LOG_ALWAYS, "stats: t %.0f s, locks over %lu frames, per frame: texture locks %.2f (discard %.2f, read-only %.2f), "
        "texture bytes asked %.0f, read back %.0f, written %.0f; buffer locks %.2f, bytes read back %.0f, written %.0f; "
        "totals: texture locks %llu, texture MB read back %.1f, written %.1f; buffer MB written %.1f; buffer copies %llu = %.1f MB",
        wall, fr, (v[0] - last[0]) * pf, (v[1] - last[1]) * pf, (v[2] - last[2]) * pf, (v[5] - last[5]) * pf,
        (v[3] - last[3]) * pf, (v[4] - last[4]) * pf, (v[6] - last[6]) * pf, (v[7] - last[7]) * pf, (v[8] - last[8]) * pf,
        (unsigned long long)v[0], v[3] / 1048576.0, v[4] / 1048576.0, v[8] / 1048576.0, (unsigned long long)v[10],
        (double)(int64_t)v[9] / 1048576.0);
    memcpy(last, v, sizeof last);
    last_frames = frame_count;
}
static void *stats_thread(void *a)
{
    (void)a;
    static uint32_t rb[65536], rs[65536];
    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    struct timespec next = t0;
    for (;;) {
        next.tv_sec += 10;              /* (absolute: a signal, e.g. the runtime's SIGPROF sampler, does not shorten it) */
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL) != 0) {}
        int n = mem_ranges(rb, rs, 65536);
        uint64_t sum = 0, top = 0;
        for (int i = 0; i < n; i++) { sum += rs[i]; if (rb[i] + (uint64_t)rs[i] > top) top = rb[i] + (uint64_t)rs[i]; }
        uint64_t img = 0;
        for (int i = 0; i < module_count; i++) img += (module_table[i].size + 0xfffu) & ~0xfffu;
        struct rusage ru;
        getrusage(RUSAGE_SELF, &ru);
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        double wall = (t.tv_sec - t0.tv_sec) + (t.tv_nsec - t0.tv_nsec) / 1e9;
        LOG(LOG_ALWAYS, "stats: t %.0f s, frames %lu, guest regions %d = %.1f MB (top %08llx), module images %.1f MB, "
            "host RSS %ld MB, CPU user %.1f s sys %.1f s", wall, frame_count, n, sum / 1048576.0,
            (unsigned long long)top, img / 1048576.0, host_rss_kb() / 1024,
            ru.ru_utime.tv_sec + ru.ru_utime.tv_usec / 1e6, ru.ru_stime.tv_sec + ru.ru_stime.tv_usec / 1e6);
        lock_line(wall);
    }
    return NULL;
}
__attribute__((constructor)) static void stats_start(void)
{
    pthread_t t;
    if (!pthread_create(&t, NULL, stats_thread, NULL)) pthread_detach(t);
}

/* Measurement only: CRYCLI_CALLCOUNT=1 counts every call the program makes into the runtime by thunk (COM methods,
   functions found by GetProcAddress; with the runtime's --trace-calls also every import, which then goes through
   its thunk) and writes <user>/call-counts.txt at exit: count and name, most called first. Reads only. */
#include <stdatomic.h>
extern void (*port_thunk_hook)(CPU *c, uint32_t index, const char *name, int after);
static _Atomic uint64_t call_n[THUNK_MAX];
static const char *call_name[THUNK_MAX];
/* (port/client/sound) the same counts for calls whose return address lies in one of the sound modules (fmodex
   0x11400000, fmod_event 0x11600000, fmod_event_net 0x11700000, CrySoundSystem 0x36000000; 1 MB each, more than
   their images) and for IDirectSound* calls made from CryRenderD3D9 (0x38000000, the CRI video player): written to
   <user>/call-counts-sound.txt, by group. */
static _Atomic uint64_t snd_n[5][THUNK_MAX];
static const char *const snd_group[5] = {"fmodex", "fmod_event", "fmod_event_net", "CrySoundSystem", "CryRenderD3D9 (IDirectSound*)"};
static int snd_of(uint32_t ra, const char *name)
{
    if (ra >= 0x11400000u && ra < 0x11600000u) return 0;
    if (ra >= 0x11600000u && ra < 0x11700000u) return 1;
    if (ra >= 0x11700000u && ra < 0x11800000u) return 2;
    if (ra >= 0x36000000u && ra < 0x36100000u) return 3;
    if (ra >= 0x38000000u && ra < 0x38400000u && name && !strncmp(name, "IDirectSound", 12)) return 4;
    return -1;
}
static void count_hook(CPU *c, uint32_t index, const char *name, int after)
{
    if (after || index >= THUNK_MAX) return;
    atomic_fetch_add_explicit(&call_n[index], 1, memory_order_relaxed);
    if (!call_name[index]) call_name[index] = name;
    int g = snd_of(R32(c->esp), name);
    if (g >= 0) atomic_fetch_add_explicit(&snd_n[g][index], 1, memory_order_relaxed);
}
static int cmp_idx(const void *a, const void *b)
{
    uint64_t x = call_n[*(const uint32_t *)a], y = call_n[*(const uint32_t *)b];
    return x < y ? 1 : x > y ? -1 : 0;
}
static void count_write(void)
{
    static uint32_t idx[THUNK_MAX];
    uint32_t n = 0;
    for (uint32_t i = 0; i < THUNK_MAX; i++) if (call_n[i]) idx[n++] = i;
    qsort(idx, n, sizeof *idx, cmp_idx);
    char path[1200];
    snprintf(path, sizeof path, "%s/call-counts.txt", user_dir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "# calls into the runtime by name (port_gfx.c, CRYCLI_CALLCOUNT), frames %lu\n", frame_count);
    for (uint32_t k = 0; k < n; k++) fprintf(f, "%12llu  %s\n", (unsigned long long)call_n[idx[k]], call_name[idx[k]] ? call_name[idx[k]] : "?");
    fclose(f);
    snprintf(path, sizeof path, "%s/call-counts-sound.txt", user_dir);
    if (!(f = fopen(path, "w"))) return;
    fprintf(f, "# calls into the runtime by caller module (port_gfx.c, CRYCLI_CALLCOUNT; return address ranges), frames %lu\n", frame_count);
    for (int g = 0; g < 5; g++) {
        fprintf(f, "## %s\n", snd_group[g]);
        for (uint32_t i = 0; i < THUNK_MAX; i++)
            if (snd_n[g][i]) fprintf(f, "%12llu  %s\n", (unsigned long long)snd_n[g][i], call_name[i] ? call_name[i] : "?");
    }
    fclose(f);
}
__attribute__((constructor)) static void count_start(void)
{
    const char *e = getenv("CRYCLI_CALLCOUNT");
    if (!e || !*e || *e == '0') return;
    port_thunk_hook = count_hook;
    runtime_at_exit(count_write);
}
