#!/usr/bin/env python3
"""fit.py [params] : mean and spread of (model − reference) attack band levels over notes, per dynamic."""
import sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bands
N = [n for n in bands.NOTES if n[0] not in ('C8',)]
rows = bands.table(sys.argv[1:], notes=N, quiet=True)
print('bands', bands.EDGES)
for layer, vel in bands.LAYERS:
    d = np.array([rows[(nm, vel)][1] - rows[(nm, vel)][0] for nm, _ in N if (nm, vel) in rows])
    ref = np.array([rows[(nm, vel)][0] for nm, _ in N if (nm, vel) in rows])
    d = np.where(ref > -75, d, np.nan)
    print(f'v{vel:3d} mean ' + ' '.join(f'{v:+6.1f}' for v in np.nanmean(d, 0)) + '   sd ' + ' '.join(f'{v:5.1f}' for v in np.nanstd(d, 0)))
for grp, sel in (('bass', N[:5]), ('mid', N[5:10]), ('treble', N[10:])):
    for layer, vel in bands.LAYERS:
        d = np.array([rows[(nm, vel)][1] - rows[(nm, vel)][0] for nm, _ in sel if (nm, vel) in rows])
        print(f'{grp:6s} v{vel:3d} ' + ' '.join(f'{v:+6.1f}' for v in d.mean(0)))
lv = {vel: np.mean([rows[(nm, vel)][3] for nm, _ in N if (nm, vel) in rows]) for _, vel in bands.LAYERS}
print('model level by velocity', {k: round(v, 1) for k, v in lv.items()}, ' per note v100:', ' '.join(f'{rows[(nm,100)][3]-rows[(nm,100)][2]:+.0f}' for nm, _ in N))
