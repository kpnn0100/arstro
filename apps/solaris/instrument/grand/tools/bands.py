#!/usr/bin/env python3
"""bands.py [params...] : octave-band levels of the attack (first 250 ms), reference minus model, per note and dynamic.
Band levels are relative to each sound's own total, so only the SHAPE of the spectrum is compared."""
import sys, subprocess, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import analyze
REF = os.environ.get('GRAND_REF', 'reference/48khz24bit') + '/'   # the Salamander Grand Piano V3 samples (docs/calibration.md)
RENDER = os.environ.get('GRAND_RENDER', 'build/apps/solaris/instrument/grand/grand_render')
TMP = os.environ.get('GRAND_TMP', '/tmp') + '/'
D = REF
EDGES = [0, 250, 500, 1000, 2000, 4000, 8000, 16000]
LAYERS = [(3, 20), (8, 60), (13, 100), (16, 124)]
NOTES = [('A0', 21), ('C1', 24), ('F#1', 30), ('C2', 36), ('F#2', 42), ('C3', 48), ('F#3', 54), ('C4', 60), ('F#4', 66), ('C5', 72), ('F#5', 78), ('C6', 84), ('F#6', 90), ('C7', 96), ('C8', 108)]
def bands(x, sr, t0=0.0, t1=0.25):
    m = x.mean(axis=1)
    s = analyze.onset(m, sr)
    seg = m[s + int(t0 * sr):s + int(t1 * sr)]
    sp = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    f = np.fft.rfftfreq(len(seg), 1 / sr)
    tot = sp.sum() + 1e-30
    return np.array([10 * np.log10(sp[(f >= a) & (f < b)].sum() / tot + 1e-12) for a, b in zip(EDGES[:-1], EDGES[1:])]), 10 * np.log10(tot)
def table(extra=(), notes=NOTES, layers=LAYERS, t0=0.0, t1=0.25, quiet=False):
    rows = {}
    for nm, midi in notes:
        for layer, vel in layers:
            try: x, sr = analyze.load(D + f'{nm}v{layer}.wav')
            except Exception: continue
            rb, rt = bands(x, sr, t0, t1)
            out = TMP + f'grand_b_{midi}_{vel}.wav'
            subprocess.run([RENDER, str(midi), str(vel), '1.0', out, '1.0'] + list(extra), capture_output=True)
            y, sr2 = analyze.load(out)
            mb, mt = bands(y, sr2, t0, t1)
            rows[(nm, vel)] = (rb, mb, rt, mt)
            if not quiet:
                d = ' '.join(f'{(b - a):+6.1f}' if a > -70 or b > -70 else '     .' for a, b in zip(rb, mb))
                print(f'{nm:4s} v{vel:3d} ref ' + ' '.join(f'{v:6.1f}' for v in rb) + f' | mod-ref {d} | lvl ref {rt:6.1f} mod {mt:6.1f}')
    return rows
if __name__ == '__main__':
    print('bands Hz:', EDGES)
    table(sys.argv[1:])
