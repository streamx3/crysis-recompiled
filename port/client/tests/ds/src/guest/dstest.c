/* dstest.c (port/client/sound2, finish line V1): a small 32-bit Windows program, built here with
   i686-w64-mingw32-gcc (no C runtime), translated by the toolkit and run as a guest of the runtime with
   SDL's disk audio driver. It exercises DirectSound as a game does and prints what it asked for and what it
   got; the capture SDL wrote is analysed afterwards by tests/ds/analyse.py, which finds the played pieces
   ("segments", separated by silence) in the order printed here.

   Printed lines (stdout):
     SEG n kind ...       one line per piece that will be heard, in order (kind fmt | sat | vol | stop | loop | notify)
     CHECK name PASS|FAIL detail     checks the guest itself can make (error codes, cursors, status, events)
     CURSOR ...            cursor speed measurement (frames per second of the performance counter)
     NOTE t_ms offset play status     position notifications as they fire
     RESULT PASS|FAIL      at the end */
#define WIN32_LEAN_AND_MEAN
#define INITGUID
#include <windows.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <ks.h>
#include <ksmedia.h>
#include <dsound.h>

/* ---------------------------------------------------------------- no C runtime: the few helpers needed */
void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
static HANDLE out;
static char obuf[8192];
static int olen;
static void flush(void) { DWORD w; if (olen) WriteFile(out, obuf, (DWORD)olen, &w, NULL); olen = 0; }
static void ps(const char *s) { while (*s) { if (olen == (int)sizeof obuf) flush(); obuf[olen++] = *s++; } }
static void pu(unsigned long long v) { char b[24]; int k = 0; do { b[k++] = (char)('0' + v % 10); v /= 10; } while (v); while (k) { char c[2] = {b[--k], 0}; ps(c); } }
static void pi(long long v) { if (v < 0) { ps("-"); v = -v; } pu((unsigned long long)v); }
static void px(unsigned v) { const char *h = "0123456789abcdef"; char b[9]; for (int i = 0; i < 8; i++) b[i] = h[(v >> (28 - 4 * i)) & 15]; b[8] = 0; ps(b); }
static void pf(double v, int dec) { if (v < 0) { ps("-"); v = -v; } long long ip = (long long)v; pu((unsigned long long)ip); ps("."); double f = v - (double)ip; for (int i = 0; i < dec; i++) { f *= 10; int d = (int)f; if (d > 9) d = 9; char c[2] = {(char)('0' + d), 0}; ps(c); f -= d; } }
static void nl(void) { ps("\n"); flush(); }

static int fails;
static void check(const char *name, int ok, const char *detail)
{
    ps("CHECK "); ps(name); ps(ok ? " PASS " : " FAIL "); ps(detail ? detail : ""); nl();
    if (!ok) fails++;
}

static double qpc_ms(void)
{
    LARGE_INTEGER c, f;
    QueryPerformanceCounter(&c);
    QueryPerformanceFrequency(&f);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}

/* sine by a reduced Taylor series (only for set-up: the signals use a recurrence) */
static double dsin(double x)
{
    const double pi2 = 6.283185307179586;
    while (x > 3.141592653589793) x -= pi2;
    while (x < -3.141592653589793) x += pi2;
    double x2 = x * x, t = x, s = x;
    for (int k = 1; k < 12; k++) { t *= -x2 / ((2 * k) * (2 * k + 1)); s += t; }
    return s;
}
static double dcos(double x) { return dsin(x + 1.5707963267948966); }

/* ---------------------------------------------------------------- formats */
enum { T_U8, T_S16, T_S24, T_S32, T_F32, NT };
static const char *const tname[NT] = {"u8", "s16", "s24", "s32", "f32"};
static const int tbits[NT] = {8, 16, 24, 32, 32};
static const DWORD defmask[9] = {0, 0x4, 0x3, 0x7, 0x33, 0x37, 0x3f, 0x13f, 0x63f};
static const double freqs[8] = {440, 620, 860, 1180, 1500, 1840, 2260, 2700};

static const GUID sub_pcm = {0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const GUID sub_float = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
typedef struct { WAVEFORMATEXTENSIBLE x; int ext, type; } Fmt;
static void mkfmt(Fmt *f, int type, int ch, DWORD rate, int ext, DWORD mask)
{
    memset(f, 0, sizeof *f);
    WAVEFORMATEX *w = &f->x.Format;
    w->wFormatTag = ext ? WAVE_FORMAT_EXTENSIBLE : type == T_F32 ? WAVE_FORMAT_IEEE_FLOAT : WAVE_FORMAT_PCM;
    w->nChannels = (WORD)ch;
    w->nSamplesPerSec = rate;
    w->wBitsPerSample = (WORD)tbits[type];
    w->nBlockAlign = (WORD)(ch * tbits[type] / 8);
    w->nAvgBytesPerSec = rate * w->nBlockAlign;
    w->cbSize = ext ? 22 : 0;
    if (ext) {
        f->x.Samples.wValidBitsPerSample = (WORD)tbits[type];
        f->x.dwChannelMask = mask;
        f->x.SubFormat = type == T_F32 ? sub_float : sub_pcm;
    }
    f->ext = ext;
    f->type = type;
}

static LPDIRECTSOUND8 ds;

static HRESULT mkbuf(const Fmt *f, DWORD bytes, DWORD flags, LPDIRECTSOUNDBUFFER *pb)
{
    DSBUFFERDESC d;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = flags | DSBCAPS_GETCURRENTPOSITION2;
    d.dwBufferBytes = bytes;
    d.lpwfxFormat = (WAVEFORMATEX *)&f->x;
    *pb = NULL;
    return IDirectSound8_CreateSoundBuffer(ds, &d, pb, NULL);
}

/* one sample of value v (-1..1, clamped to the type's range) at p */
static void put(unsigned char *p, int type, double v)
{
    if (type == T_F32) { float x = (float)v; memcpy(p, &x, 4); return; }
    double full = type == T_U8 ? 128.0 : type == T_S16 ? 32768.0 : type == T_S24 ? 8388608.0 : 2147483648.0;
    double s = v * full;
    long long q = (long long)(s < 0 ? s - 0.5 : s + 0.5);
    long long hi = (long long)full - 1, lo = -(long long)full;
    if (q > hi) q = hi;
    if (q < lo) q = lo;
    switch (type) {
    case T_U8: p[0] = (unsigned char)(q + 128); break;
    case T_S16: p[0] = (unsigned char)q; p[1] = (unsigned char)(q >> 8); break;
    case T_S24: p[0] = (unsigned char)q; p[1] = (unsigned char)(q >> 8); p[2] = (unsigned char)(q >> 16); break;
    default: { int x = (int)q; memcpy(p, &x, 4); } break;
    }
}

/* fills the whole buffer: channel i a sine of freq[i] * fscale at amplitude amp (a recurrence per channel);
   chirp: one channel sweeping 300 -> 3000 Hz linearly over the buffer (the position is readable from it) */
static int fill(LPDIRECTSOUNDBUFFER b, const Fmt *f, DWORD frames, double amp, double fscale, int chirp)
{
    void *p1, *p2;
    DWORD n1, n2;
    HRESULT hr = IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER);
    if (hr != DS_OK) return 0;
    int ch = f->x.Format.nChannels, bps = tbits[f->type] / 8;
    double rate = f->x.Format.nSamplesPerSec;
    double y1[8], y2[8], k2[8];
    for (int c = 0; c < ch; c++) {
        double w = 6.283185307179586 * freqs[c] * fscale / rate;
        y1[c] = 0;                   /* sin(0) */
        y2[c] = -dsin(w);            /* sin(-w) */
        k2[c] = 2 * dcos(w);
    }
    unsigned char *p = p1;
    double ph = 0;
    for (DWORD n = 0; n < frames; n++) {
        for (int c = 0; c < ch; c++) {
            double v;
            if (chirp) {
                v = c == 0 ? amp * dsin(ph) : 0;
            } else {
                v = amp * y1[c];
                double y = k2[c] * y1[c] - y2[c];
                y2[c] = y1[c];
                y1[c] = y;
            }
            put(p + (size_t)(n * ch + c) * bps, f->type, v);
        }
        if (chirp) ph += 6.283185307179586 * (300.0 + 2700.0 * n / frames) / rate;
    }
    IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
    return 1;
}

static void seg_line(int n, const char *kind)
{
    ps("SEG "); pi(n); ps(" "); ps(kind); ps(" ");
}

static int segs;
static const DWORD GAP_MS = 300;

/* plays b once to its end and waits for the gap */
static void play_once(LPDIRECTSOUNDBUFFER b, DWORD frames, DWORD rate)
{
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    IDirectSoundBuffer_Play(b, 0, 0, 0);
    Sleep((DWORD)((unsigned long long)frames * 1000 / rate) + GAP_MS);
    DWORD st = 0;
    IDirectSoundBuffer_GetStatus(b, &st);
    if (st & DSBSTATUS_PLAYING) { Sleep(500); IDirectSoundBuffer_GetStatus(b, &st); }
    check("once-stops-at-end", !(st & DSBSTATUS_PLAYING), "status after the buffer's length plus the gap");
}

static const char *hrname(HRESULT h, char *b)
{
    if (h == DS_OK) return "DS_OK";
    if (h == DSERR_BADFORMAT) return "DSERR_BADFORMAT";
    if (h == DSERR_INVALIDPARAM) return "DSERR_INVALIDPARAM";
    b[0] = 0; olen += 0; { char *q = b; unsigned v = (unsigned)h; const char *hx = "0123456789abcdef"; for (int i = 0; i < 8; i++) q[i] = hx[(v >> (28 - 4 * i)) & 15]; q[8] = 0; }
    return b;
}

/* ---------------------------------------------------------------- the tests */
static void refusals(void)
{
    struct { const char *name; int type, ch, ext; DWORD rate; int tweak; HRESULT want; } t[] = {
        {"adpcm-tag2", T_S16, 2, 0, 44100, 1, DSERR_BADFORMAT},
        {"pcm-12bit", T_S16, 2, 0, 44100, 2, DSERR_BADFORMAT},
        {"pcm-0ch", T_S16, 0, 0, 44100, 0, DSERR_INVALIDPARAM},
        {"pcm-9ch", T_S16, 9, 0, 44100, 0, DSERR_BADFORMAT},
        {"float-16bit", T_F32, 2, 0, 44100, 3, DSERR_BADFORMAT},
        {"pcm-bad-align", T_S16, 2, 0, 44100, 4, DSERR_INVALIDPARAM},
        {"ext-cbsize-0", T_S16, 6, 1, 48000, 5, DSERR_INVALIDPARAM},
        {"ext-unknown-subformat", T_S16, 6, 1, 48000, 6, DSERR_BADFORMAT},
        {"ext-valid-bits-above", T_S16, 6, 1, 48000, 7, DSERR_INVALIDPARAM},
        {"ext-float-24bit", T_F32, 2, 1, 48000, 8, DSERR_BADFORMAT},
        {"pcm-rate-50", T_S16, 2, 0, 50, 0, DSERR_INVALIDPARAM},
        {"ext-9ch", T_S16, 9, 1, 48000, 0, DSERR_BADFORMAT},
    };
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
        Fmt f;
        mkfmt(&f, t[i].type, t[i].ch, t[i].rate, t[i].ext, t[i].ch <= 8 ? defmask[t[i].ch] : 0x1ff);
        WAVEFORMATEX *w = &f.x.Format;
        switch (t[i].tweak) {
        case 1: w->wFormatTag = 2; break;
        case 2: w->wBitsPerSample = 12; w->nBlockAlign = 3; break;
        case 3: w->wBitsPerSample = 16; w->nBlockAlign = 4; break;
        case 4: w->nBlockAlign = 3; break;
        case 5: w->cbSize = 0; break;
        case 6: f.x.SubFormat.Data1 = 0x1234; break;
        case 7: f.x.Samples.wValidBitsPerSample = 20; break;
        case 8: w->wBitsPerSample = 24; w->nBlockAlign = 6; f.x.Samples.wValidBitsPerSample = 24; break;
        }
        LPDIRECTSOUNDBUFFER b;
        HRESULT hr = mkbuf(&f, 4800, DSBCAPS_CTRLVOLUME, &b);
        char d[128], x[12], y[12];
        const char *g = hrname(hr, x), *e = hrname(t[i].want, y);
        int k = 0;
        for (const char *s = "got "; *s; ) d[k++] = *s++;
        for (; *g; ) d[k++] = *g++;
        for (const char *s = ", expected "; *s; ) d[k++] = *s++;
        for (; *e; ) d[k++] = *e++;
        d[k] = 0;
        char name[64] = "refuse-";
        int m = 7;
        for (const char *s = t[i].name; *s; ) name[m++] = *s++;
        name[m] = 0;
        check(name, hr == t[i].want && !b, d);
        if (b) IDirectSoundBuffer_Release(b);
    }
}

static void capture(void)
{
    LPDIRECTSOUNDCAPTURE8 cap = (LPDIRECTSOUNDCAPTURE8)1;
    HRESULT hr = DirectSoundCaptureCreate8(NULL, &cap, NULL);
    check("capture-create-fails", hr != DS_OK && !cap, "DirectSoundCaptureCreate8 (no microphone on purpose)");
    cap = (LPDIRECTSOUNDCAPTURE8)1;
    hr = DirectSoundCaptureCreate(NULL, (LPDIRECTSOUNDCAPTURE *)&cap, NULL);
    check("capture-create-fails-dx7", hr != DS_OK && !cap, "DirectSoundCaptureCreate");
}

static int ncap;
static BOOL CALLBACK cap_enum(LPGUID g, LPCSTR d, LPCSTR m, LPVOID ctx) { (void)g; (void)d; (void)m; (void)ctx; ncap++; return TRUE; }

/* every accepted format: 5 sample types x plain/extensible x 1..8 channels, A = 0.25 per channel */
static void formats(void)
{
    static const DWORD rates[4] = {48000, 44100, 22050, 96000};
    for (int ext = 0; ext < 2; ext++)
        for (int type = 0; type < NT; type++)
            for (int ch = 1; ch <= 8; ch++) {
                DWORD rate = rates[(type + ch + ext) % 4];
                DWORD mask = defmask[ch];
                if (ext && ch == 6) mask = 0x60f;         /* 5.1 with side surrounds (the other 5.1) */
                Fmt f;
                mkfmt(&f, type, ch, rate, ext, mask);
                DWORD frames = rate * 6 / 10;
                LPDIRECTSOUNDBUFFER b;
                HRESULT hr = mkbuf(&f, frames * f.x.Format.nBlockAlign, DSBCAPS_CTRLVOLUME, &b);
                char x[12];
                if (hr != DS_OK) { check("create", 0, hrname(hr, x)); continue; }
                fill(b, &f, frames, 0.25, 1.0, 0);
                seg_line(segs++, "fmt");
                ps("type="); ps(tname[type]); ps(" ext="); pi(ext); ps(" ch="); pi(ch); ps(" rate="); pu(rate);
                ps(" mask="); px(ext ? mask : 0); ps(" amp=0.25 dur_ms="); pu(600); nl();
                play_once(b, frames, rate);
                IDirectSoundBuffer_Release(b);
            }
    /* a mask with fewer speakers than channels: 4 channels, mask FL|FR: channels 3 and 4 have no speaker */
    Fmt f;
    mkfmt(&f, T_S16, 4, 48000, 1, 0x3);
    LPDIRECTSOUNDBUFFER b;
    DWORD frames = 28800;
    if (mkbuf(&f, frames * 8, DSBCAPS_CTRLVOLUME, &b) == DS_OK) {
        fill(b, &f, frames, 0.25, 1.0, 0);
        seg_line(segs++, "fmt"); ps("type=s16 ext=1 ch=4 rate=48000 mask=00000003 amp=0.25 dur_ms=600"); nl();
        play_once(b, frames, 48000);
        IDirectSoundBuffer_Release(b);
    } else check("create-mask-short", 0, "");
}

/* full scale in every channel, in phase: the fold-down's sums exceed 1 and must saturate */
static void saturation(void)
{
    for (int type = 0; type < NT; type++) {
        Fmt f;
        mkfmt(&f, type, 6, 44100, 1, 0x3f);
        DWORD frames = 22050;
        LPDIRECTSOUNDBUFFER b;
        if (mkbuf(&f, frames * f.x.Format.nBlockAlign, 0, &b) != DS_OK) { check("create-sat", 0, tname[type]); continue; }
        /* all channels 200 Hz at full scale: fill with fscale so every channel's frequency is 200 Hz */
        void *p1, *p2;
        DWORD n1, n2;
        IDirectSoundBuffer_Lock(b, 0, 0, &p1, &n1, &p2, &n2, DSBLOCK_ENTIREBUFFER);
        unsigned char *p = p1;
        int bps = tbits[type] / 8;
        double w = 6.283185307179586 * 200.0 / 44100, y1 = 0, y2 = -dsin(w), k2 = 2 * dcos(w);
        for (DWORD n = 0; n < frames; n++) {
            for (int c = 0; c < 6; c++) put(p + (size_t)(n * 6 + c) * bps, type, y1);
            double y = k2 * y1 - y2; y2 = y1; y1 = y;
        }
        IDirectSoundBuffer_Unlock(b, p1, n1, p2, n2);
        seg_line(segs++, "sat"); ps("type="); ps(tname[type]); ps(" ext=1 ch=6 rate=44100 mask=0000003f amp=1 freq=200 dur_ms=500"); nl();
        play_once(b, frames, 44100);
        IDirectSoundBuffer_Release(b);
    }
}

/* SetVolume, SetPan, SetFrequency on a stereo 16-bit buffer (channel 1 440 Hz, channel 2 620 Hz, A = 0.25) */
static void controls(void)
{
    Fmt f;
    mkfmt(&f, T_S16, 2, 48000, 0, 0);
    DWORD frames = 28800;
    LPDIRECTSOUNDBUFFER b;
    if (mkbuf(&f, frames * 4, DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLPAN | DSBCAPS_CTRLFREQUENCY, &b) != DS_OK) { check("create-ctl", 0, ""); return; }
    fill(b, &f, frames, 0.25, 1.0, 0);
    struct { LONG vol, pan; DWORD freq; } s[] = {{0, 0, 48000}, {-600, 0, 48000}, {0, 600, 48000}, {0, -10000, 48000}, {0, 0, 96000}, {-1200, -300, 24000}};
    for (unsigned i = 0; i < sizeof s / sizeof *s; i++) {
        HRESULT h1 = IDirectSoundBuffer_SetVolume(b, s[i].vol), h2 = IDirectSoundBuffer_SetPan(b, s[i].pan);
        HRESULT h3 = IDirectSoundBuffer_SetFrequency(b, s[i].freq);
        LONG gv = 1, gp = 1;
        DWORD gf = 0;
        IDirectSoundBuffer_GetVolume(b, &gv);
        IDirectSoundBuffer_GetPan(b, &gp);
        IDirectSoundBuffer_GetFrequency(b, &gf);
        check("controls-set-get", h1 == DS_OK && h2 == DS_OK && h3 == DS_OK && gv == s[i].vol && gp == s[i].pan && gf == s[i].freq, "SetVolume/SetPan/SetFrequency then Get*");
        seg_line(segs++, "vol"); ps("type=s16 ext=0 ch=2 rate=48000 mask=00000000 amp=0.25 vol="); pi(s[i].vol); ps(" pan="); pi(s[i].pan);
        ps(" freq="); pu(s[i].freq); ps(" dur_ms="); pu(600ull * 48000 / s[i].freq); nl();
        play_once(b, frames, s[i].freq);
    }
    /* out of range is refused */
    char x[12];
    HRESULT h = IDirectSoundBuffer_SetVolume(b, 1);
    check("setvolume-above-0-refused", h == DSERR_INVALIDPARAM, hrname(h, x));
    h = IDirectSoundBuffer_SetPan(b, 10001);
    check("setpan-out-of-range-refused", h == DSERR_INVALIDPARAM, hrname(h, x));
    h = IDirectSoundBuffer_SetFrequency(b, 99);
    check("setfrequency-below-100-refused", h == DSERR_INVALIDPARAM, hrname(h, x));
    IDirectSoundBuffer_Release(b);
}

/* Play / Stop / Play resumes, SetCurrentPosition: a mono chirp 300 -> 3000 Hz over 1 s */
static void stopplay(void)
{
    Fmt f;
    mkfmt(&f, T_S16, 1, 48000, 0, 0);
    DWORD frames = 48000;
    LPDIRECTSOUNDBUFFER b;
    if (mkbuf(&f, frames * 2, DSBCAPS_CTRLVOLUME, &b) != DS_OK) { check("create-chirp", 0, ""); return; }
    fill(b, &f, frames, 0.25, 1.0, 1);
    DWORD p0, w0, p1, w1, st;
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    IDirectSoundBuffer_Play(b, 0, 0, 0);
    Sleep(300);
    IDirectSoundBuffer_Stop(b);
    IDirectSoundBuffer_GetCurrentPosition(b, &p0, &w0);
    Sleep(150);
    IDirectSoundBuffer_GetCurrentPosition(b, &p1, &w1);
    IDirectSoundBuffer_GetStatus(b, &st);
    check("stop-holds-position", p0 == p1 && p0 > 0 && !(st & DSBSTATUS_PLAYING), "two reads 150 ms apart after Stop");
    check("stop-write-equals-play", w1 == p1, "write cursor = play cursor while stopped");
    seg_line(segs++, "stop"); ps("piece=1 from_byte=0 to_byte="); pu(p0); ps(" frames="); pu(frames); nl();
    Sleep(GAP_MS);
    IDirectSoundBuffer_Play(b, 0, 0, 0);       /* resumes at p0 */
    seg_line(segs++, "stop"); ps("piece=2 from_byte="); pu(p0); ps(" to_byte="); pu(frames * 2); ps(" frames="); pu(frames); nl();
    Sleep((DWORD)((frames - p0 / 2) * 1000ull / 48000) + GAP_MS);
    IDirectSoundBuffer_GetStatus(b, &st);
    check("resumed-piece-ends", !(st & DSBSTATUS_PLAYING), "");
    HRESULT h = IDirectSoundBuffer_SetCurrentPosition(b, 48000);     /* half way: byte 48000 = frame 24000 */
    IDirectSoundBuffer_GetCurrentPosition(b, &p1, &w1);
    check("setcurrentposition-read-back", h == DS_OK && p1 == 48000, "");
    char x[12];
    h = IDirectSoundBuffer_SetCurrentPosition(b, frames * 2);
    check("setcurrentposition-beyond-refused", h == DSERR_INVALIDPARAM, hrname(h, x));
    IDirectSoundBuffer_SetCurrentPosition(b, 48000);
    IDirectSoundBuffer_Play(b, 0, 0, 0);
    seg_line(segs++, "stop"); ps("piece=3 from_byte=48000 to_byte="); pu(frames * 2); ps(" frames="); pu(frames); nl();
    Sleep(500 + GAP_MS);
    IDirectSoundBuffer_Release(b);
}

/* looping: the cursors' speed and lead over 3 s of a 0.5 s looping buffer, polled every 10 ms */
static void looping(void)
{
    Fmt f;
    mkfmt(&f, T_S16, 2, 48000, 0, 0);
    DWORD frames = 24000, bytes = frames * 4;
    LPDIRECTSOUNDBUFFER b;
    if (mkbuf(&f, bytes, DSBCAPS_CTRLVOLUME, &b) != DS_OK) { check("create-loop", 0, ""); return; }
    fill(b, &f, frames, 0.1, 1.0, 0);
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    seg_line(segs++, "loop"); ps("type=s16 ext=0 ch=2 rate=48000 amp=0.1 buffer_ms=500 dur_ms=3000"); nl();
    DWORD prev = 0, p, w, st = 0;
    unsigned long long total = 0;
    double lead_min = 1e9, lead_max = 0, lead_sum = 0;
    int n = 0, wraps = 0;
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    double t0 = qpc_ms(), t_first = 0;   /* (Play was just called) */
    unsigned long long first_total = 0;
    while (qpc_ms() - t0 < 3000) {
        Sleep(10);
        IDirectSoundBuffer_GetCurrentPosition(b, &p, &w);
        double t = qpc_ms();
        if (p < prev) wraps++;
        total += (p + bytes - prev) % bytes;
        prev = p;
        double lead = (double)((w + bytes - p) % bytes) / 4 / 48.0;  /* ms */
        if (lead < lead_min) lead_min = lead;
        if (lead > lead_max) lead_max = lead;
        lead_sum += lead;
        n++;
        if (t - t0 >= 500 && !t_first) { t_first = t; first_total = total; }
        if (t - t0 >= 2900) {
            ps("CURSOR frames_per_s="); pf((double)(total - first_total) / 4 / ((t - t_first) / 1000.0), 1);
            ps(" over_ms="); pf(t - t_first, 1); ps(" t_from_ms="); pf(t_first, 1); ps(" t_to_ms="); pf(t, 1);
            ps(" wraps="); pi(wraps); ps(" lead_ms_min="); pf(lead_min, 2); ps(" lead_ms_mean="); pf(lead_sum / n, 2);
            ps(" lead_ms_max="); pf(lead_max, 2); ps(" polls="); pi(n); nl();
            break;
        }
    }
    IDirectSoundBuffer_GetStatus(b, &st);
    check("looping-still-playing", (st & (DSBSTATUS_PLAYING | DSBSTATUS_LOOPING)) == (DSBSTATUS_PLAYING | DSBSTATUS_LOOPING) && wraps >= 4, "after 3 s of a 0.5 s looping buffer");
    IDirectSoundBuffer_GetCurrentPosition(b, &p, &w);
    IDirectSoundBuffer_Stop(b);
    double t_stop = qpc_ms();
    DWORD p2;
    IDirectSoundBuffer_GetCurrentPosition(b, &p2, &w);
    total += (p2 + bytes - prev) % bytes;
    ps("LOOPTOTAL frames="); pu(total / 4); ps(" play_to_stop_ms="); pf(t_stop - t0, 1); nl();
    Sleep(GAP_MS);
    IDirectSoundBuffer_Release(b);
}

/* IDirectSoundNotify: offsets at 1/8, 3/8, 5/8, 7/8 of a 1 s looping buffer, and DSBPN_OFFSETSTOP; Stop after 2.25
   passes by the play cursor */
static void notify(void)
{
    Fmt f;
    mkfmt(&f, T_S16, 2, 48000, 0, 0);
    DWORD frames = 48000, bytes = frames * 4;
    LPDIRECTSOUNDBUFFER b;
    if (mkbuf(&f, bytes, DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLPOSITIONNOTIFY, &b) != DS_OK) { check("create-notify", 0, ""); return; }
    fill(b, &f, frames, 0.1, 1.0, 0);
    LPDIRECTSOUNDNOTIFY nt = NULL;
    HRESULT hr = IDirectSoundBuffer_QueryInterface(b, &IID_IDirectSoundNotify, (void **)&nt);
    check("notify-interface", hr == DS_OK && nt, "");
    if (!nt) return;
    HANDLE ev[5];
    DSBPOSITIONNOTIFY pn[5];
    for (int i = 0; i < 5; i++) {
        ev[i] = CreateEventA(NULL, FALSE, FALSE, NULL);
        pn[i].dwOffset = i < 4 ? (DWORD)(bytes / 8 * (2 * i + 1)) : DSBPN_OFFSETSTOP;
        pn[i].hEventNotify = ev[i];
    }
    hr = IDirectSoundNotify_SetNotificationPositions(nt, 5, pn);
    check("notify-set", hr == DS_OK, "");
    IDirectSoundBuffer_SetCurrentPosition(b, 0);
    seg_line(segs++, "notify"); ps("type=s16 ext=0 ch=2 rate=48000 amp=0.1 buffer_ms=1000 dur_ms=2250"); nl();
    double t0 = qpc_ms();
    IDirectSoundBuffer_Play(b, 0, 0, DSBPLAY_LOOPING);
    ps("NOTE play t_ms=0.0"); nl();
    int stopped = 0, got_stop = 0, k = 0, wraps = 0;
    DWORD prevp = 0;
    while (k < 64) {
        DWORD r = WaitForMultipleObjects(5, ev, FALSE, 20);
        double t = qpc_ms() - t0;
        /* the stop point is in buffer time, by the play cursor (2.25 passes: half way between the 3rd pass's first
           and second offsets), not in the guest's clock: the device's pace varies (0.97-1.03 in the first runs) */
        DWORD pc, wc;
        IDirectSoundBuffer_GetCurrentPosition(b, &pc, &wc);
        if (pc < prevp) wraps++;
        prevp = pc;
        if (r < WAIT_OBJECT_0 + 5) {
            DWORD p, w;
            IDirectSoundBuffer_GetCurrentPosition(b, &p, &w);
            int i = (int)(r - WAIT_OBJECT_0);
            ps("NOTE event="); pi(i); ps(" offset="); pu(pn[i].dwOffset);
            ps(" t_ms="); pf(t, 1); ps(" play="); pu(p); nl();
            if (i == 4) { got_stop = 1; break; }
            k++;
        }
        if (!stopped && (unsigned long long)wraps * bytes + pc >= bytes * 9ull / 4) {
            IDirectSoundBuffer_Stop(b);
            stopped = 1;
            ps("NOTE stop t_ms="); pf(qpc_ms() - t0, 1); nl();
        }
        if (t > 4000) break;
    }
    check("notify-offsetstop-fired", got_stop, "");
    check("notify-count", k == 9, "events before Stop (2.25 passes: 4 + 4 + 1)");
    Sleep(GAP_MS);
    IDirectSoundNotify_Release(nt);
    IDirectSoundBuffer_Release(b);
}

void __stdcall start(void)
{
    out = GetStdHandle(STD_OUTPUT_HANDLE);
    HRESULT hr = DirectSoundCreate8(NULL, &ds, NULL);
    char x[12];
    check("create", hr == DS_OK && ds, hrname(hr, x));
    if (!ds) ExitProcess(2);
    hr = IDirectSound8_SetCooperativeLevel(ds, GetDesktopWindow(), DSSCL_PRIORITY);
    check("cooperative-level", hr == DS_OK, hrname(hr, x));
    hr = DirectSoundCaptureEnumerateA(cap_enum, NULL);
    check("capture-enumerate-none", hr == DS_OK && ncap == 0, "DirectSoundCaptureEnumerateA lists no device (no microphone on purpose)");
    capture();
    refusals();
    Sleep(1500);                         /* leading silence: the analysis starts after it */
    formats();
    saturation();
    controls();
    stopplay();
    looping();
    notify();
    ps("SEGMENTS "); pi(segs); nl();
    ps(fails ? "RESULT FAIL guest checks failed: " : "RESULT PASS guest checks"); if (fails) pi(fails); nl();
    IDirectSound8_Release(ds);
    ExitProcess(fails ? 1 : 0);
}
