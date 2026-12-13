#!/usr/bin/env python3
"""Measure a piano note: f0, inharmonicity B, per-partial attack level and decay (early / late), centroid.
usage: analyze.py file midi [--json]   (aiff 16-bit BE or wav 16-bit)"""
import sys, json, struct, wave
import numpy as np


def load(path):
    with wave.open(path, 'rb') as w:
        n, ch, sr, sw = w.getnframes(), w.getnchannels(), w.getframerate(), w.getsampwidth()
        raw = w.readframes(n)
    if sw == 2:
        x = np.frombuffer(raw, '<i2').astype(np.float64) / 32768
    elif sw == 3:
        b = np.frombuffer(raw, np.uint8).reshape(-1, 3)
        x = ((b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int8).astype(np.int32) << 16))) / 8388608.0
    else:
        x = np.frombuffer(raw, '<f4').astype(np.float64)
    return x.reshape(-1, ch), sr


def onset(m, sr):
    env = np.abs(m)
    k = max(1, int(sr * 0.002))
    e = np.convolve(env, np.ones(k) / k, 'same')
    pk = e.max()
    i = int(np.argmax(e > 0.1 * pk))
    return max(0, i - int(0.003 * sr))


def peak_near(spec, freqs, f, tol):
    lo, hi = np.searchsorted(freqs, [f - tol, f + tol])
    if hi <= lo + 1:
        return None
    i = lo + int(np.argmax(spec[lo:hi]))
    if 0 < i < len(spec) - 1:
        a, b, c = np.log(spec[i - 1] + 1e-30), np.log(spec[i] + 1e-30), np.log(spec[i + 1] + 1e-30)
        d = 0.5 * (a - c) / (a - 2 * b + c + 1e-30)
    else:
        d = 0
    return freqs[i] + d * (freqs[1] - freqs[0]), spec[i]


def analyze(x, sr, midi, nmax=60):
    m = x.mean(axis=1)
    s = onset(m, sr)
    m = m[s:]
    fet = 440.0 * 2 ** ((midi - 69) / 12)
    # long window for frequencies
    N = min(len(m), int(sr * (2.0 if midi < 72 else 0.6)))
    seg = m[int(0.02 * sr):int(0.02 * sr) + N]
    N = len(seg)
    pad = 1 << int(np.ceil(np.log2(N * 4)))
    spec = np.abs(np.fft.rfft(seg * np.hanning(N), pad))
    freqs = np.fft.rfftfreq(pad, 1 / sr)
    # f0 from the first partial, then walk up predicting with running B
    p = peak_near(spec, freqs, fet, fet * 0.03)
    f1 = p[0]
    found = {1: f1}
    B = 0.0
    f0 = f1
    for n in range(2, nmax + 1):
        pred = n * f0 * np.sqrt(1 + B * n * n)
        if pred > min(sr / 2 - 500, 16000):
            break
        p = peak_near(spec, freqs, pred, f0 * 0.35)
        if p is None or p[1] < spec.max() * 1e-4:
            continue
        found[n] = p[0]
        if len(found) >= 4:
            ns = np.array(sorted(found))
            y = (np.array([found[k] for k in ns]) / ns) ** 2
            A = np.vstack([np.ones(len(ns)), ns ** 2.0]).T
            c, *_ = np.linalg.lstsq(A, y, rcond=None)
            if c[0] > 0 and c[1] >= 0:
                f0 = np.sqrt(c[0]); B = c[1] / c[0]
    # per-partial envelopes by STFT bins
    win = int(sr * (0.08 if midi < 60 else 0.04))
    win = max(win, int(sr * 6 / f0))
    hop = win // 4
    frames = (len(m) - win) // hop
    w = np.hanning(win)
    t = (np.arange(frames) * hop + win / 2) / sr
    S = np.empty((frames, win // 2 + 1))
    for i in range(frames):
        S[i] = np.abs(np.fft.rfft(m[i * hop:i * hop + win] * w)) * 2 / w.sum()
    fb = np.fft.rfftfreq(win, 1 / sr)
    partials = []
    noise = np.median(S[-max(3, frames // 20):], axis=0).mean() + 1e-9
    for n in sorted(found):
        k = int(round(found[n] / (fb[1])))
        if k + 2 >= S.shape[1]:
            break
        env = np.sqrt((S[:, k - 1:k + 2] ** 2).sum(axis=1))
        db = 20 * np.log10(env + 1e-12)
        a0 = db[:max(2, int(0.1 * sr / hop))].max()
        floor = 20 * np.log10(noise) + 12

        def slope(t0, t1):
            sel = (t >= t0) & (t <= t1) & (db > floor)
            if sel.sum() < 4:
                return None
            c = np.polyfit(t[sel], db[sel], 1)
            return float(-c[0])  # dB/s
        dur = t[-1]
        e = slope(0.05, min(1.0, dur * 0.3) if midi < 84 else min(0.4, dur * 0.3))
        l = slope(min(2.0, dur * 0.4), min(8.0, dur * 0.9))
        partials.append(dict(n=n, f=round(found[n], 3), dB=round(a0, 1), early=None if e is None else round(e, 2), late=None if l is None else round(l, 2)))
    # centroid over time
    def cent(t0):
        i = min(frames - 1, int(t0 * sr / hop))
        p = S[i] ** 2
        return float((fb * p).sum() / (p.sum() + 1e-30))
    rms = lambda a, b: float(20 * np.log10(np.sqrt(np.mean(m[int(a * sr):int(b * sr)] ** 2)) + 1e-12))
    return dict(midi=midi, f0=round(float(f0), 4), cents=round(1200 * np.log2(f0 / fet), 2), B=float(B), peak_dB=round(20 * np.log10(np.abs(m).max()), 1),
                rms_0_100ms=round(rms(0, 0.1), 1), rms_1s=round(rms(1.0, 1.2), 1) if len(m) > 1.3 * sr else None,
                rms_3s=round(rms(3.0, 3.2), 1) if len(m) > 3.3 * sr else None,
                centroid={k: round(cent(v)) for k, v in dict(t20ms=0.02, t200ms=0.2, t1s=1.0).items() if v < t[-1]}, partials=partials)


if __name__ == '__main__':
    import os
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    x, sr = load(sys.argv[1])
    r = analyze(x, sr, int(sys.argv[2]))
    if '--json' in sys.argv:
        print(json.dumps(r))
    else:
        print({k: v for k, v in r.items() if k != 'partials'})
        for p in r['partials']:
            print(p)
