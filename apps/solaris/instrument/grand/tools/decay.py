#!/usr/bin/env python3
"""decay.py [params] : level over time relative to the first 100 ms, reference and model, held notes at v100."""
import sys, os, subprocess
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import analyze, bands
RENDER = bands.RENDER
TMP = bands.TMP
T = [0.25, 0.5, 1, 2, 3, 5, 8]
def curve(x, sr):
    m = x.mean(axis=1); s = analyze.onset(m, sr); m = m[s:]
    r = lambda a, b: 10 * np.log10(np.mean(m[int(a * sr):int(b * sr)] ** 2) + 1e-14) if len(m) > b * sr else np.nan
    r0 = r(0, 0.1)
    return [r(t, t + 0.1) - r0 for t in T], r0
print('t =', T)
for nm, midi in bands.NOTES:
    x, sr = analyze.load(bands.D + f'{nm}v13.wav')
    out = TMP + f'grand_d_{midi}.wav'
    subprocess.run([RENDER, str(midi), '100', '9', out, '9'] + sys.argv[1:], capture_output=True)
    y, sr2 = analyze.load(out)
    a, a0 = curve(x, sr); b, b0 = curve(y, sr2)
    print(f'{nm:4s} ref ' + ' '.join(f'{v:6.1f}' for v in a) + '  | mod ' + ' '.join(f'{v:6.1f}' for v in b) + f' | peak mod {20*np.log10(np.abs(y).max()):.1f}')
