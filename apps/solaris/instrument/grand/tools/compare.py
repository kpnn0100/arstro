#!/usr/bin/env python3
"""compare.py NOTE(name) midi layer vel [params...] : reference (Salamander layer) against the model at MIDI velocity."""
import sys, subprocess, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import analyze
REF = os.environ.get('GRAND_REF', 'reference/48khz24bit') + '/'   # the Salamander Grand Piano V3 samples (docs/calibration.md)
RENDER = os.environ.get('GRAND_RENDER', 'build/apps/solaris/instrument/grand/grand_render')
TMP = os.environ.get('GRAND_TMP', '/tmp') + '/'
D = REF
def run(nm, midi, layer, vel, extra=(), secs=None, quiet=False):
    x, sr = analyze.load(D + f'{nm}v{layer}.wav')
    ref = analyze.analyze(x, sr, midi)
    secs = secs or min(12.0, len(x) / sr)
    out = TMP + f'grand_cmp_{nm}_{vel}.wav'
    r = subprocess.run([RENDER, str(midi), str(vel), str(secs), out, str(secs)] + list(extra), capture_output=True, text=True)
    y, sr2 = analyze.load(out)
    mod = analyze.analyze(y, sr2, midi)
    if not quiet:
        print(r.stderr.strip().split('\n')[0])
        for tag, a in (('REF', ref), ('MOD', mod)):
            print(f"{tag} f0 {a['f0']:.2f} ({a['cents']:+.1f}c) B {a['B']:.2e} peak {a['peak_dB']} rms100 {a['rms_0_100ms']} 1s {a['rms_1s']} 3s {a['rms_3s']} cent {a['centroid']} N {len(a['partials'])}")
        rp = {p['n']: p for p in ref['partials']}; mp = {p['n']: p for p in mod['partials']}
        r0 = ref['peak_dB']; m0 = mod['peak_dB']
        print('  n   ref dB(rel peak) early late |  mod dB early late')
        ns = sorted(set(rp) | set(mp))
        show = [n for n in ns if n <= 12 or n % 4 == 0][:28]
        for n in show:
            a, b = rp.get(n), mp.get(n)
            fa = f"{a['dB']-r0:7.1f} {str(a['early']):>6} {str(a['late']):>6}" if a else ' ' * 21
            fb = f"{b['dB']-m0:7.1f} {str(b['early']):>6} {str(b['late']):>6}" if b else ''
            print(f'  {n:3d} {fa} | {fb}')
    return ref, mod
if __name__ == '__main__':
    run(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]), sys.argv[5:])
