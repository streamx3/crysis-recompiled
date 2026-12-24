#!/usr/bin/env python3
"""analyse.py RUN (port/client/sound2 tests/ds): checks one run of the DirectSound guest test from what SDL's disk
driver captured (RUN/sdl-disk.raw: f32 stereo at the device rate, 44.1 kHz) and what the guest printed (RUN/stdout.txt).
Our own code; reads the run's files, prints the findings and a last line "VERDICT PASS|FAIL ...".

The capture is cut into pieces at silence (5 ms blocks below -80 dBFS; gaps under 60 ms bridged); the k-th piece is the
guest's k-th SEG line. For each piece:
  fmt   every channel i carries a sine at freqs[i] (440 620 860 1180 1500 1840 2260 2700 Hz) of amplitude A = 0.25:
        - duration = the buffer's length (600 ms) within 10 ms;
        - the frequency found near freqs[0] within 0.2 % (a wrong rate would move it by 8.8 % or more);
        - the level of each channel's sine in L and in R (Hann window, middle of the piece) within 0.5 dB of A x the
          fold-down weight (dsound.c: FL/FLC 1 to their side; FC 0.7071 to both; BL/SL 0.7071 to their side; BC 0.5 to
          both; LFE 0; mono 1 to both; channels without a speaker in the mask 0); where the weight is 0, below
          A x 0.01 (-40 dB);
  sat   every channel the same full-scale 200 Hz sine: the folded sum (2.414 x) must saturate: peak >= 0.999 in L and R,
        the share of samples at full scale near the clipped sine's 0.73, and no wrap-around: no step between
        neighbouring samples above 0.2 (the clipped sine's largest is 0.069; a wrap is a step of about 2);
  vol   stereo: 440 Hz left, 620 Hz right, A = 0.25; volume / pan / frequency as printed: DirectSound's laws, left gain
        10^((vol - max(pan,0))/2000), right 10^((vol + min(pan,0))/2000); the frequencies x freq/48000; duration x
        48000/freq; levels within 0.5 dB (or below -40 dB where the law gives -100 dB);
  stop  a mono chirp 300 -> 3000 Hz over the buffer: piece 1 stops where Stop was called, piece 2 (Play after Stop)
        resumes there (its first 30 ms 81 Hz above piece 1's last 30 ms, within 40 Hz, and = the chirp at the byte
        the guest read, within 60 Hz), piece 3 starts at SetCurrentPosition's byte (1650 Hz); durations within 25 ms;
  loop  the cursor test's piece: its duration in the capture against the cursor's own advance (LOOPTOTAL): the play
        cursor must have advanced at the buffer's frequency against what the output consumed (within 1.5 %, one output
        chunk of 1024 frames over 3 s); the write cursor's lead constant (max - min under 2 ms) and between 10 and 40 ms;
  notify events in the order of the offsets (0 1 2 3 0 1 2 3 0, then the stop event; the guest stops at 2.25 passes
        by the play cursor), each read cursor at most 60 ms
        of bytes past its offset (pass/fail); the intervals in the guest's clock against 250 ms / (the output's pace)
        are printed for information (until 09:22 they were a pass/fail check within 40 ms: WORKLOG)."""
import sys, re
import numpy as np

R = sys.argv[1]
RATE = 44100
txt = open(R + '/stdout.txt', errors='replace').read().splitlines()
cap = np.fromfile(R + '/sdl-disk.raw', np.float32).reshape(-1, 2).astype(np.float64)
fails = []; notes = []
def bad(m): fails.append(m); print('FAIL', m)
def good(m): print('ok  ', m)

segs = []
for l in txt:
    if l.startswith('SEG '):
        p = l.split(); kv = dict(x.split('=', 1) for x in p[3:] if '=' in x); kv['kind'] = p[2]; segs.append(kv)
nseg_said = next((int(l.split()[1]) for l in txt if l.startswith('SEGMENTS')), None)

# ---- pieces
B = RATE // 200                                      # 5 ms
nb = len(cap) // B
lev = np.sqrt((cap[:nb * B] ** 2).reshape(nb, B, 2).mean(1).max(1))
on = lev > 1e-4
pieces = []; i = 0
while i < nb:
    if not on[i]: i += 1; continue
    j = i
    while True:
        while j < nb and on[j]: j += 1
        k = j
        while k < nb and not on[k] and k - j < 12: k += 1
        if k < nb and on[k] and k - j < 12: j = k; continue
        break
    if j - i >= 6: pieces.append((i * B, j * B))
    i = j
print('pieces found %d, SEG lines %d (guest says %s)' % (len(pieces), len(segs), nseg_said))
if len(pieces) != len(segs): bad('piece count %d != %d SEG lines' % (len(pieces), len(segs)))

FREQS = [440, 620, 860, 1180, 1500, 1840, 2260, 2700]
DEFMASK = [0, 0x4, 0x3, 0x7, 0x33, 0x37, 0x3f, 0x13f, 0x63f]
K = 0.70710678
def weights(ch, mask):
    if ch == 1: return [(1, 1)]
    m = mask if mask & 0x3ffff else DEFMASK[ch]; out = []
    for bit in range(18):
        if len(out) == ch: break
        if m >> bit & 1:
            b = 1 << bit
            out.append({0x1: (1, 0), 0x40: (1, 0), 0x2: (0, 1), 0x80: (0, 1), 0x4: (K, K), 0x800: (K, K), 0x2000: (K, K),
                        0x8: (0, 0), 0x10: (K, 0), 0x200: (K, 0), 0x1000: (K, 0), 0x8000: (K, 0), 0x20: (0, K),
                        0x400: (0, K), 0x4000: (0, K), 0x20000: (0, K), 0x100: (.5, .5), 0x10000: (.5, .5)}[b])
    while len(out) < ch: out.append((0, 0))
    return out

def amp_at(x, f):
    w = np.hanning(len(x)); n = np.arange(len(x))
    return 2 * abs(np.sum(x * w * np.exp(-2j * np.pi * f * n / RATE))) / w.sum()

def peak_freq(x, f0, span=0.06):
    n = len(x); N = 1 << int(np.ceil(np.log2(n * 16)))
    X = np.abs(np.fft.rfft(x * np.hanning(n), N)); fr = np.fft.rfftfreq(N, 1 / RATE)
    sel = (fr > f0 * (1 - span)) & (fr < f0 * (1 + span))
    return fr[sel][np.argmax(X[sel])]

def stft_freq(x):
    n = len(x); N = 1 << int(np.ceil(np.log2(n * 32)))
    X = np.abs(np.fft.rfft(x * np.hanning(n), N)); fr = np.fft.rfftfreq(N, 1 / RATE)
    sel = (fr > 200) & (fr < 3200); return fr[sel][np.argmax(X[sel])]

def db(x): return 20 * np.log10(max(x, 1e-12))
levels_checked = 0; worst_db = 0.0
stop_info = {}
for idx, (sg, (a, b)) in enumerate(zip(segs, pieces)):
    kind = sg['kind']; x = cap[a:b]; dur = (b - a) / RATE * 1000
    tag = 'seg %d %s %s' % (idx, kind, ' '.join('%s=%s' % (k_, v) for k_, v in sg.items() if k_ not in ('kind',)))
    if kind in ('fmt', 'vol'):
        ch = int(sg['ch']); mask = int(sg['mask'], 16); A = float(sg['amp'])
        fs = int(sg.get('freq', sg['rate'])) / int(sg['rate']) if kind == 'vol' else 1.0
        want_dur = float(sg['dur_ms'])
        if abs(dur - want_dur) > 10: bad('%s: duration %.1f ms, want %.0f' % (tag, dur, want_dur))
        mid = x[int(len(x) * 0.2):int(len(x) * 0.8)]
        wts = weights(ch, mask)
        gl = gr = 1.0
        if kind == 'vol':
            vol, pan = int(sg['vol']), int(sg['pan'])
            gl = 10 ** ((vol - max(pan, 0)) / 2000); gr = 10 ** ((vol + min(pan, 0)) / 2000)
            if vol - max(pan, 0) <= -10000: gl = 0
            if vol + min(pan, 0) <= -10000: gr = 0
        # the rate: the frequency of channel 0's sine where it is heard
        side = 0 if wts[0][0] * gl >= wts[0][1] * gr else 1
        f0 = FREQS[0] * fs
        if (wts[0][side] * (gl if side == 0 else gr)) > 0:
            fm = peak_freq(mid[:, side], f0)
            if abs(fm / f0 - 1) > 0.002: bad('%s: channel 1 heard at %.2f Hz, want %.2f' % (tag, fm, f0))
        msgs = []
        for c in range(ch):
            f = FREQS[c] * fs
            for s, gside in ((0, gl), (1, gr)):
                want = A * wts[c][s] * gside; got = amp_at(mid[:, s], f); levels_checked += 1
                if want > 1e-6:
                    d = db(got) - db(want); worst_db = max(worst_db, abs(d))
                    if abs(d) > 0.5: bad('%s: channel %d in %s %.2f dB from %.2f dBFS' % (tag, c + 1, 'LR'[s], d, db(want)))
                    msgs.append('%+.2f' % d)
                elif got > A * 0.01:
                    bad('%s: channel %d in %s at %.1f dBFS, want silence' % (tag, c + 1, 'LR'[s], db(got)))
                else: msgs.append('off')
        good('%s: %.1f ms; levels against the matrix (dB, L/R per channel): %s' % (tag, dur, ' '.join(msgs)))
    elif kind == 'sat':
        pk = np.abs(x).max(0); share = (np.abs(x) >= 0.999).mean(0); step = np.abs(np.diff(x, axis=0)).max()
        ok = all(pk >= 0.999) and all(abs(share - 0.728) < 0.03) and step < 0.2 and abs(dur - 500) <= 10
        (good if ok else bad)('%s: %.1f ms, peak L/R %.4f/%.4f, share at full scale %.3f/%.3f (clipped sine 0.728), '
                              'largest step %.3f' % (tag, dur, pk[0], pk[1], share[0], share[1], step))
    elif kind == 'stop':
        piece = int(sg['piece']); fb = int(sg['from_byte']) // 2; tb = int(sg['to_byte']) // 2; fr = int(sg['frames'])
        m = x.mean(1); w = int(0.03 * RATE)
        f_start, f_end = stft_freq(m[:w]), stft_freq(m[-w:])
        chirp = lambda fi: 300 + 2700 * fi / fr
        want_dur = (tb - fb) / 48000 * 1000
        stop_info[piece] = (f_start, f_end, dur)
        msg = '%s: %.1f ms, starts at %.0f Hz (chirp at its first byte %.0f Hz), ends at %.0f Hz' % (tag, dur, f_start, chirp(fb + 720), f_end)
        ok = abs(f_start - chirp(fb + 720)) < 60 and (piece == 1 or abs(dur - want_dur) <= 25)
        if piece == 2 and 1 in stop_info:
            # (each estimate is the mean over its 30 ms window: piece 2's first window lies 30 ms of chirp = 81 Hz
            # above piece 1's last when nothing is lost or repeated)
            ok = ok and abs(f_start - stop_info[1][1] - 81) < 40
            msg += '; piece 1 ended at %.0f Hz (difference %.0f Hz, 81 expected)' % (stop_info[1][1], f_start - stop_info[1][1])
        if piece == 1: ok = ok and abs(dur - want_dur) <= 25
        (good if ok else bad)(msg)
    elif kind == 'loop':
        lt = next((l for l in txt if l.startswith('LOOPTOTAL')), None); cl = next((l for l in txt if l.startswith('CURSOR')), None)
        if not lt or not cl: bad('%s: no LOOPTOTAL/CURSOR line' % tag); continue
        kv = dict(x_.split('=') for x_ in lt.split()[1:]); cv = dict(x_.split('=') for x_ in cl.split()[1:])
        adv = int(kv['frames']) / 48000; capd = dur / 1000
        ratio = adv / capd
        lead_spread = float(cv['lead_ms_max']) - float(cv['lead_ms_min'])
        ok = abs(ratio - 1) < 0.015 and lead_spread < 2 and 10 <= float(cv['lead_ms_mean']) <= 40
        pace_wall = capd / (float(kv['play_to_stop_ms']) / 1000)
        (good if ok else bad)('%s: piece %.1f ms; play cursor advanced %.1f ms of the buffer (x48000 Hz): ratio %.4f; '
                              'cursor speed against the guest\'s clock %s frames/s (the output consumed %.4f s per s of that '
                              'clock); write lead %s..%s ms (mean %s)' % (tag, dur, adv * 1000, ratio, cv['frames_per_s'],
                              pace_wall, cv['lead_ms_min'], cv['lead_ms_max'], cv['lead_ms_mean']))
        notes.append(('pace', pace_wall))
    elif kind == 'notify':
        ev = [l.split() for l in txt if l.startswith('NOTE event=')]
        seq = [int(e[1].split('=')[1]) for e in ev]
        ts = [float(e[3].split('=')[1]) for e in ev]; pl = [int(e[4].split('=')[1]) for e in ev]
        offs = [int(e[2].split('=')[1]) for e in ev]
        want_seq = [0, 1, 2, 3, 0, 1, 2, 3, 0, 4]
        ok = seq == want_seq
        pace = dict(notes).get('pace', 1.0)
        late = [((p_ - o) % 192000) / 192.0 for p_, o, s_ in zip(pl, offs, seq) if s_ != 4]
        ivals = np.diff([t for t, s_ in zip(ts, seq) if s_ != 4])
        want_iv = 250 / pace
        # pass/fail: the order and where the play cursor was when each event was seen (the position the event stands
        # for). The intervals in the guest's clock are printed only: they also carry the host's scheduling of SDL's
        # audio thread (a 50 ms late chunk moves the cursor and the events alike; run 5 of the first x20 series)
        ok = ok and max(late) <= 60
        (good if ok else bad)('%s: order %s; cursor past the offset at the event %s ms; intervals in the guest\'s clock %s ms '
                              '(250 / pace %.4f = %.1f; largest deviation %.1f ms, information only)' % (tag, seq,
                              ' '.join('%.1f' % v for v in late), ' '.join('%.1f' % v for v in ivals), pace, want_iv,
                              float(np.abs(ivals - want_iv).max())))
checks = [l for l in txt if l.startswith('CHECK ')]
cf = [l for l in checks if ' FAIL ' in l]
for l in cf: bad('guest ' + l)
print('guest checks: %d, failed %d; level comparisons: %d, worst |error| %.3f dB' % (len(checks), len(cf), levels_checked, worst_db))
print('VERDICT %s (%d failures)' % ('PASS' if not fails else 'FAIL', len(fails)))
