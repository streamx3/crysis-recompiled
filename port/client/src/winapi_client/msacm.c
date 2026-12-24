/* msacm.c: the six MSACM32 functions fmodex imports (acmFormatSuggest, acmStreamOpen, acmStreamSize,
   acmStreamPrepareHeader, acmStreamConvert, acmStreamUnprepareHeader) plus acmStreamClose. Host code
   only; written for this port from the documented ACM interface.

   What fmodex asks (measured, fmodex 0x10074dc0..0x10074e1f): only for a WAV file whose format tag is
   not PCM (1), IEEE float (3), IMA ADPCM (0x11) or 0x69, it calls acmFormatSuggest(NULL, src, dst, 18,
   ACM_FORMATSUGGESTF_WFORMATTAG) and acmStreamOpen(..., ACM_STREAMOPENF_NONREALTIME); a failure makes it
   reject the file. Crysis ships no WAV files (sound-video study), so the path is not reached by the game.

   Answers: those of a Windows with no ACM codec installed beyond the built-in PCM converter:
   - any compressed source (tag != PCM) or target: ACMERR_NOTPOSSIBLE (512), "no driver can do this",
     which is what fmodex gets for a codec the machine lacks;
   - PCM to PCM is converted for real: 8 <-> 16 bits, mono <-> stereo (stereo to mono averages the two).
   SIMPLIFIED (refused, not faked): a change of sample rate, filters (pwfltr), and ACM_STREAMOPENF_ASYNC
   give ACMERR_NOTPOSSIBLE; acmFormatSuggest only takes had = NULL. */
#include <pthread.h>
#include <string.h>
#include "cw.h"

#define MMSYSERR_INVALHANDLE 5u
#define MMSYSERR_INVALFLAG 10u
#define MMSYSERR_INVALPARAM 11u
#define ACMERR_NOTPOSSIBLE 512u
#define ACMERR_BUSY 513u
#define ACMERR_UNPREPARED 514u
#define STATUS_DONE 0x00010000u
#define STATUS_PREPARED 0x00020000u
#define STATUS_INQUEUE 0x00100000u

typedef struct { unsigned tag, ch, rate, bits, align; } Fmt;
typedef struct { uint32_t handle; Fmt src, dst; } Stream;
static Stream streams[64];
static pthread_mutex_t alock = PTHREAD_MUTEX_INITIALIZER;

static void read_fmt(uint32_t p, Fmt *f)
{
    f->tag = R16(p); f->ch = R16(p + 2); f->rate = R32(p + 4); f->align = R16(p + 12); f->bits = R16(p + 14);
}
/* a PCM format this converter handles: 8/16 bits, 1/2 channels, a rate, block align = channels * bytes */
static int pcm_ok(const Fmt *f)
{
    return f->tag == 1 && (f->ch == 1 || f->ch == 2) && (f->bits == 8 || f->bits == 16) && f->rate &&
           f->align == f->ch * f->bits / 8;
}
static uint32_t can_convert(const Fmt *s, const Fmt *d)
{
    if (!pcm_ok(s) || !pcm_ok(d)) return ACMERR_NOTPOSSIBLE;   /* a compressed format: no codec here */
    if (s->rate != d->rate) return ACMERR_NOTPOSSIBLE;          /* SIMPLIFIED: no rate conversion */
    return 0;
}

/* acmFormatSuggest(had, WAVEFORMATEX *src, WAVEFORMATEX *dst, cbDst, flags) */
API(MSACM32, acmFormatSuggest, 5)
{
    uint32_t had = ARG(0), ps = ARG(1), pd = ARG(2), cb = ARG(3), fl = ARG(4);
    if (had) return MMSYSERR_INVALHANDLE;
    if (fl & ~0x000f0000u) return MMSYSERR_INVALFLAG;
    if (!ps || !pd || cb < 16) return MMSYSERR_INVALPARAM;
    Fmt s, d;
    read_fmt(ps, &s);
    read_fmt(pd, &d);
    if (!pcm_ok(&s)) return ACMERR_NOTPOSSIBLE;
    Fmt r = s;
    if ((fl & 0x10000u) && d.tag != 1) return ACMERR_NOTPOSSIBLE;   /* WFORMATTAG */
    if (fl & 0x20000u) r.ch = d.ch;                                 /* NCHANNELS */
    if (fl & 0x40000u) r.rate = d.rate;                             /* NSAMPLESPERSEC */
    if (fl & 0x80000u) r.bits = d.bits;                             /* WBITSPERSAMPLE */
    r.align = r.ch * r.bits / 8;
    if (can_convert(&s, &r)) return ACMERR_NOTPOSSIBLE;
    W16(pd, 1); W16(pd + 2, (uint16_t)r.ch); W32(pd + 4, r.rate); W32(pd + 8, r.rate * r.align);
    W16(pd + 12, (uint16_t)r.align); W16(pd + 14, (uint16_t)r.bits);
    if (cb >= 18) W16(pd + 16, 0);
    return 0;
}

static Stream *stream_of(uint32_t h)
{
    for (int i = 0; i < 64; i++)
        if (h && streams[i].handle == h) return &streams[i];
    return NULL;
}

/* acmStreamOpen(HACMSTREAM *, had, src, dst, WAVEFILTER *, callback, instance, flags) */
API(MSACM32, acmStreamOpen, 8)
{
    uint32_t phas = ARG(0), had = ARG(1), ps = ARG(2), pd = ARG(3), filt = ARG(4), fl = ARG(7);
    if (fl & ~(0x7u | 0x70000u)) return MMSYSERR_INVALFLAG;
    if (had) return MMSYSERR_INVALHANDLE;
    if (!ps || !pd) return MMSYSERR_INVALPARAM;
    if (!(fl & 1) && !phas) return MMSYSERR_INVALPARAM;
    if (phas) W32(phas, 0);
    Fmt s, d;
    read_fmt(ps, &s);
    read_fmt(pd, &d);
    if (filt || (fl & 2)) return ACMERR_NOTPOSSIBLE;          /* SIMPLIFIED: no filters, no asynchronous streams */
    uint32_t r = can_convert(&s, &d);
    if (r || (fl & 1)) return r;                               /* ACM_STREAMOPENF_QUERY: the answer only */
    pthread_mutex_lock(&alock);
    for (int i = 0; i < 64; i++)
        if (!streams[i].handle) {
            streams[i].handle = galloc(16);
            streams[i].src = s;
            streams[i].dst = d;
            W32(phas, streams[i].handle);
            pthread_mutex_unlock(&alock);
            return 0;
        }
    pthread_mutex_unlock(&alock);
    return 7;                                                  /* MMSYSERR_NOMEM */
}

API(MSACM32, acmStreamClose, 2)
{
    pthread_mutex_lock(&alock);
    Stream *s = stream_of(ARG(0));
    if (s) { gfree(s->handle); s->handle = 0; }
    pthread_mutex_unlock(&alock);
    return s ? 0 : MMSYSERR_INVALHANDLE;
}

/* acmStreamSize(has, cbInput, DWORD *out, flags): ACM_STREAMSIZEF_SOURCE (0): destination bytes for that
   much source; DESTINATION (1): source bytes for that much destination; whole blocks only; a result of
   0 for a non-zero input: ACMERR_NOTPOSSIBLE [inferred] */
API(MSACM32, acmStreamSize, 4)
{
    Stream *s = stream_of(ARG(0));
    if (!s) return MMSYSERR_INVALHANDLE;
    if (ARG(3) & ~1u) return MMSYSERR_INVALFLAG;
    if (!ARG(2)) return MMSYSERR_INVALPARAM;
    uint32_t in = ARG(1), out;
    if (ARG(3) == 0) out = in / s->src.align * s->dst.align;
    else out = in / s->dst.align * s->src.align;
    if (in && !out) return ACMERR_NOTPOSSIBLE;
    W32(ARG(2), out);
    return 0;
}

/* ACMSTREAMHEADER (84 bytes): cbStruct 0, fdwStatus 4, dwUser 8, pbSrc 12, cbSrcLength 16,
   cbSrcLengthUsed 20, dwSrcUser 24, pbDst 28, cbDstLength 32, cbDstLengthUsed 36, dwDstUser 40,
   dwReservedDriver[10] 44: here [0..3] = pbSrc, cbSrcLength, pbDst, cbDstLength at prepare time */
static uint32_t header_check(uint32_t has, uint32_t ash, Stream **s)
{
    *s = stream_of(has);
    if (!*s) return MMSYSERR_INVALHANDLE;
    if (!ash || R32(ash) < 84) return MMSYSERR_INVALPARAM;
    return 0;
}
API(MSACM32, acmStreamPrepareHeader, 3)
{
    Stream *s;
    uint32_t ash = ARG(1), e = header_check(ARG(0), ash, &s);
    if (e) return e;
    if (ARG(2)) return MMSYSERR_INVALFLAG;
    if (!R32(ash + 12) || !R32(ash + 28)) return MMSYSERR_INVALPARAM;
    W32(ash + 44, R32(ash + 12)); W32(ash + 48, R32(ash + 16)); W32(ash + 52, R32(ash + 28)); W32(ash + 56, R32(ash + 32));
    W32(ash + 4, (R32(ash + 4) | STATUS_PREPARED) & ~STATUS_INQUEUE);
    return 0;
}
API(MSACM32, acmStreamUnprepareHeader, 3)
{
    Stream *s;
    uint32_t ash = ARG(1), e = header_check(ARG(0), ash, &s);
    if (e) return e;
    if (ARG(2)) return MMSYSERR_INVALFLAG;
    uint32_t st = R32(ash + 4);
    if (!(st & STATUS_PREPARED)) return ACMERR_UNPREPARED;
    if (st & STATUS_INQUEUE) return ACMERR_BUSY;
    /* the buffers and lengths must be those it was prepared with */
    if (R32(ash + 12) != R32(ash + 44) || R32(ash + 16) != R32(ash + 48) ||
        R32(ash + 28) != R32(ash + 52) || R32(ash + 32) != R32(ash + 56)) return MMSYSERR_INVALPARAM;
    W32(ash + 4, st & ~STATUS_PREPARED);
    return 0;
}

static int sample_in(uint32_t p, unsigned bits) { return bits == 8 ? ((int)R8(p) - 128) * 256 : (int)(int16_t)R16(p); }
static void sample_out(uint32_t p, unsigned bits, int v)
{
    if (bits == 8) W8(p, (uint8_t)((v >> 8) + 128));
    else W16(p, (uint16_t)(int16_t)v);
}

/* acmStreamConvert(has, ACMSTREAMHEADER *, flags BLOCKALIGN 4 | START 0x10 | END 0x20): converts as many
   whole sample frames as both buffers hold; sets the used lengths and STATUS_DONE */
API(MSACM32, acmStreamConvert, 3)
{
    Stream *s;
    uint32_t ash = ARG(1), e = header_check(ARG(0), ash, &s);
    if (e) return e;
    if (ARG(2) & ~(0x4u | 0x10u | 0x20u)) return MMSYSERR_INVALFLAG;
    uint32_t st = R32(ash + 4);
    if (!(st & STATUS_PREPARED)) return ACMERR_UNPREPARED;
    if (st & STATUS_INQUEUE) return ACMERR_BUSY;
    W32(ash + 4, st & ~STATUS_DONE);
    uint32_t src = R32(ash + 12), dst = R32(ash + 28);
    uint32_t n = R32(ash + 16) / s->src.align, nd = R32(ash + 32) / s->dst.align;
    if (nd < n) n = nd;
    unsigned sb = s->src.bits / 8, db = s->dst.bits / 8;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t ps = src + i * s->src.align, pd = dst + i * s->dst.align;
        int l = sample_in(ps, s->src.bits), r = s->src.ch == 2 ? sample_in(ps + sb, s->src.bits) : l;
        if (s->dst.ch == 1) sample_out(pd, s->dst.bits, s->src.ch == 2 ? (l + r) / 2 : l);
        else { sample_out(pd, s->dst.bits, l); sample_out(pd + db, s->dst.bits, r); }
    }
    W32(ash + 20, n * s->src.align);
    W32(ash + 36, n * s->dst.align);
    W32(ash + 4, R32(ash + 4) | STATUS_DONE);
    return 0;
}
