/* ijl_test.c: decodes test JPEGs with the translated ijl15.dll (Intel JPEG Library 1.5) from
   guest memory buffers and writes raw BGR output, timings and the library's return codes.
   harness args: MANIFEST.tsv  JPEG_DIR  OUT_DIR  [ITERATIONS=20]
   Writes OUT_DIR/<name>.bgr (first decode) and OUT_DIR/harness.tsv; prints a summary to stdout.
   Struct offsets follow Intel's public ijl.h; the harness checks them against what the library
   fills in (dimensions vs the manifest) rather than trusting them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "runtime.h"
#include "dll_host.h"

/* JPEG_CORE_PROPERTIES offsets (ijl.h) */
enum {
    P_UseJPEGPROPERTIES = 0, P_DIBBytes = 4, P_DIBWidth = 8, P_DIBHeight = 12, P_DIBPadBytes = 16,
    P_DIBChannels = 20, P_DIBColor = 24, P_DIBSubsampling = 28, P_JPGFile = 32, P_JPGBytes = 36,
    P_JPGSizeBytes = 40, P_JPGWidth = 44, P_JPGHeight = 48, P_JPGChannels = 52, P_JPGColor = 56,
    P_JPGSubsampling = 60, P_JPGThumbWidth = 64, P_JPGThumbHeight = 68, P_cconversion_reqd = 72,
    P_upsampling_reqd = 76, P_jquality = 80
};
enum { IJL_JBUFF_READPARAMS = 1, IJL_JBUFF_READWHOLEIMAGE = 3 };
enum { IJL_RGB = 1, IJL_BGR = 2, IJL_YCBCR = 3, IJL_G = 4 };
#define PROPS_BYTES (256u * 1024u)

static uint32_t f_init, f_free, f_read, f_err, f_ver;

static double mono_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}
static int cmpd(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}
static const char *errstr(CPU *c, int32_t code)
{
    uint32_t s = guest_call(c, f_err, 1, (uint32_t)code);
    return s ? gptr(s) : "(null)";
}

static unsigned char *read_file(const char *path, long *n)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    *n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc(*n ? *n : 1);
    if (fread(b, 1, *n, f) != (size_t)*n) { fclose(f); free(b); return NULL; }
    fclose(f);
    return b;
}

typedef struct {
    int32_t ret_init, ret_params, ret_image, ret_free;
    uint32_t w, h, ch, color, sub, thumb_w, thumb_h;
} Decode;

/* one full decode: ijlInit, READPARAMS, (checks), READWHOLEIMAGE, ijlFree. Times the
   READWHOLEIMAGE call into *t_image and the whole sequence into *t_all. */
static void decode_once(CPU *c, uint32_t props, uint32_t jpg, uint32_t jpg_n, uint32_t out,
                        uint32_t want_w, uint32_t want_h, Decode *d, double *t_image, double *t_all, int verbose)
{
    double t0 = mono_ms();
    memset(gptr(props), 0, PROPS_BYTES);
    d->ret_init = (int32_t)guest_call(c, f_init, 1, props);
    W32(props + P_JPGBytes, jpg);
    W32(props + P_JPGSizeBytes, jpg_n);
    d->ret_params = (int32_t)guest_call(c, f_read, 2, props, (uint32_t)IJL_JBUFF_READPARAMS);
    d->w = R32(props + P_JPGWidth);
    d->h = R32(props + P_JPGHeight);
    d->ch = R32(props + P_JPGChannels);
    d->color = R32(props + P_JPGColor);
    d->sub = R32(props + P_JPGSubsampling);
    d->thumb_w = R32(props + P_JPGThumbWidth);
    d->thumb_h = R32(props + P_JPGThumbHeight);
    if (verbose)
        printf("  READPARAMS ret=%d JPGWidth=%u JPGHeight=%u JPGChannels=%u JPGColor=%u JPGSubsampling=%u thumb=%ux%u\n",
               d->ret_params, d->w, d->h, d->ch, d->color, d->sub, d->thumb_w, d->thumb_h);
    d->ret_image = -9999;
    if (d->ret_params == 0 && d->w == want_w && d->h == want_h) {
        if (d->ch == 1 && R32(props + P_JPGColor) != IJL_G)
            W32(props + P_JPGColor, IJL_G);
        W32(props + P_DIBWidth, want_w);
        W32(props + P_DIBHeight, want_h);
        W32(props + P_DIBChannels, 3);
        W32(props + P_DIBColor, IJL_BGR);
        W32(props + P_DIBPadBytes, 0);
        W32(props + P_DIBBytes, out);
        double t1 = mono_ms();
        d->ret_image = (int32_t)guest_call(c, f_read, 2, props, (uint32_t)IJL_JBUFF_READWHOLEIMAGE);
        *t_image = mono_ms() - t1;
    } else {
        *t_image = -1;
    }
    d->ret_free = (int32_t)guest_call(c, f_free, 1, props);
    *t_all = mono_ms() - t0;
}

int harness_main(CPU *c)
{
    if (harness_argc < 3) {
        fprintf(stderr, "harness: --harness-arg MANIFEST --harness-arg JPEG_DIR --harness-arg OUT_DIR [--harness-arg N]\n");
        return 2;
    }
    const char *manifest = harness_argv[0], *jdir = harness_argv[1], *odir = harness_argv[2];
    setvbuf(stdout, NULL, _IOLBF, 0);   /* (lines survive a fatal _exit) */
    int iters = harness_argc > 3 ? atoi(harness_argv[3]) : 20;
    if (iters < 1) iters = 1;
    printf("harness: ijl15.dll base %08x, DllMain(PROCESS_ATTACH) done (module_started=%d)\n",
           dll_base("ijl15.dll"), dll_started("ijl15.dll"));
    f_init = dll_export("ijl15.dll", "ijlInit");
    f_free = dll_export("ijl15.dll", "ijlFree");
    f_read = dll_export("ijl15.dll", "ijlRead");
    f_err = dll_export("ijl15.dll", "ijlErrorStr");
    f_ver = dll_export("ijl15.dll", "ijlGetLibVersion");
    printf("harness: exports ijlInit=%08x ijlFree=%08x ijlRead=%08x ijlErrorStr=%08x ijlGetLibVersion=%08x\n",
           f_init, f_free, f_read, f_err, f_ver);
    if (!f_init || !f_free || !f_read || !f_err || !f_ver)
        return 3;

    char path[2048];
    snprintf(path, sizeof path, "%s/harness.tsv", odir);
    FILE *res = fopen(path, "w");
    if (!res) { fprintf(stderr, "harness: cannot write %s\n", path); return 4; }

    /* ijlGetLibVersion: const IJLibVersion* {int major, minor, build; LPCSTR Name, Version,
       InternalVersion, BuildDate, CallConv} */
    uint32_t v = guest_call(c, f_ver, 0);
    fprintf(res, "version_ptr\t%08x\n", v);
    if (v) {
        int32_t maj = (int32_t)R32(v), min = (int32_t)R32(v + 4), build = (int32_t)R32(v + 8);
        const char *names[5] = {"Name", "Version", "InternalVersion", "BuildDate", "CallConv"};
        printf("ijlGetLibVersion -> %08x: major=%d minor=%d build=%d\n", v, maj, min, build);
        fprintf(res, "version_major\t%d\nversion_minor\t%d\nversion_build\t%d\n", maj, min, build);
        for (int k = 0; k < 5; k++) {
            uint32_t s = R32(v + 12 + 4 * k);
            const char *t = (s >= 0x10000 && s < 0x74000000u) ? gptr(s) : "(bad pointer)";
            printf("  %s = \"%s\"\n", names[k], t);
            fprintf(res, "version_%s\t%s\n", names[k], t);
        }
    }

    FILE *mf = fopen(manifest, "r");
    if (!mf) { fprintf(stderr, "harness: cannot read %s\n", manifest); return 4; }
    uint32_t props = galloc(PROPS_BYTES);
    char line[4096];
    int nfile = 0, nbad = 0;
    while (fgets(line, sizeof line, mf)) {
        char name[512];
        unsigned want_w, want_h;
        if (sscanf(line, "%511s %u %u", name, &want_w, &want_h) != 3)
            continue;                   /* (the header line) */
        nfile++;
        snprintf(path, sizeof path, "%s/%s", jdir, name);
        long n;
        unsigned char *host = read_file(path, &n);
        if (!host) { fprintf(stderr, "harness: cannot read %s\n", path); nbad++; continue; }
        uint32_t jpg = galloc((uint32_t)n);
        memcpy(gptr(jpg), host, n);
        uint32_t out_n = want_w * want_h * 3;
        uint32_t out = galloc(out_n);
        unsigned char *first = malloc(out_n);
        printf("%s (%ld bytes, manifest %ux%u)\n", name, n, want_w, want_h);
        double *ti = calloc(iters, sizeof *ti), *ta = calloc(iters, sizeof *ta);
        Decode d0 = {0}, d;
        int same = 1, ok_all = 1;
        for (int it = 0; it < iters; it++) {
            memset(gptr(out), 0xcd, out_n);     /* (a fresh fill each time: the decode must write it all) */
            decode_once(c, props, jpg, (uint32_t)n, out, want_w, want_h, &d, &ti[it], &ta[it], it == 0);
            if (d.ret_params || d.ret_image) ok_all = 0;
            if (it == 0) {
                d0 = d;
                memcpy(first, gptr(out), out_n);
                if (d.ret_params < 0) printf("  ijlRead(READPARAMS) error %d: %s\n", d.ret_params, errstr(c, d.ret_params));
                if (d.ret_image < 0 && d.ret_image != -9999) printf("  ijlRead(READWHOLEIMAGE) error %d: %s\n", d.ret_image, errstr(c, d.ret_image));
                if (!ok_all) break;     /* (no point timing a failing decode) */
            } else if (memcmp(first, gptr(out), out_n)) {
                same = 0;
            }
        }
        int done = ok_all ? iters : 1;
        qsort(ti, done, sizeof *ti, cmpd);
        qsort(ta, done, sizeof *ta, cmpd);
        double med_i = done % 2 ? ti[done / 2] : (ti[done / 2 - 1] + ti[done / 2]) / 2;
        double med_a = done % 2 ? ta[done / 2] : (ta[done / 2 - 1] + ta[done / 2]) / 2;
        printf("  ijlInit=%d READPARAMS=%d READWHOLEIMAGE=%d ijlFree=%d; %d decodes, all outputs identical: %s; "
               "median READWHOLEIMAGE %.3f ms (min %.3f, max %.3f), median Init..Free %.3f ms\n",
               d0.ret_init, d0.ret_params, d0.ret_image, d0.ret_free, done, same ? "yes" : "NO",
               med_i, ti[0], ti[done - 1], med_a);
        snprintf(path, sizeof path, "%s/%s.bgr", odir, name[0] ? name : "x");
        char *dot = strrchr(path, '.');
        /* <name without .jpg>.bgr, as the reference files are named */
        if (dot) {
            char *jp = dot - 4;
            if (jp > path && !strncmp(jp, ".jpg", 4)) memmove(jp, dot, strlen(dot) + 1);
        }
        FILE *o = fopen(path, "wb");
        if (o) { fwrite(first, 1, out_n, o); fclose(o); }
        fprintf(res, "file\t%s\t%u\t%u\t%d\t%d\t%d\t%d\t%u\t%u\t%u\t%u\t%.4f\t%.4f\t%d\t%d\t%s\n",
                name, d0.w, d0.h, d0.ret_init, d0.ret_params, d0.ret_image, d0.ret_free, d0.ch, d0.color, d0.sub,
                want_w * want_h * 3, med_i, med_a, done, same, path);
        if (!ok_all) nbad++;
        free(ti); free(ta); free(first); free(host);
        gfree(out); gfree(jpg);
    }
    fclose(mf);
    fclose(res);
    printf("harness: %d files, %d with errors\n", nfile, nbad);
    fflush(stdout);
    return nbad ? 1 : 0;
}
