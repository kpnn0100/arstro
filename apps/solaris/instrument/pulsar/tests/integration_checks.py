"""Pulsar's integration checks — run by apps/solaris/instrument/tests/integration.py, which gives them the DSP library's
measuring helpers (render, read_wav_channels, goertzel_mag, _pitch, Failure, SR, math, os, subprocess, tempfile).
Moved 2026-12-04 from the DSP library's tests/run_integration.py with the instrument."""
from helpers import *  # noqa: F401,F403


def check_analog_supersaw_and_ladder(binpath):
    """The registry's analog synth: seven voices where Szabo's JP-8000 numbers put them (A6)–(A7), and a ladder that
    sings at its cutoff (A11) — REQ-analog-2, -3, -6."""
    y = render(binpath, "analog", 0)[9600:9600 + 65536]
    n = len(y)

    def level(hz):
        re = im = 0.0
        for i, v in enumerate(y):
            w = 0.5 - 0.5 * math.cos(2 * math.pi * i / n)
            a = 2 * math.pi * hz * i / SR
            re += w * v * math.cos(a)
            im += w * v * math.sin(a)
        return 4 * math.hypot(re, im) / n

    x = 0.9  # the detune knob the harness sets
    coeffs = [10028.7312891634, -50818.8652045924, 111363.4808729368, -138150.6761080548, 106649.6679158292,
              -53046.9642751875, 17019.9518580080, -3425.0836591318, 404.2703938388, -24.1878824391, 0.6717417634,
              0.0030115596]
    curve = 0.0
    for c in coeffs:
        curve = curve * x + c
    offsets = [-0.11002313, -0.06288439, -0.01952356, 0.0, 0.01991221, 0.06216538, 0.10745242]
    voices = [level(440.0 * (1 + o * curve)) for o in offsets]
    gap = level(440.0 * (1 + 0.5 * (offsets[5] + offsets[6]) * curve))
    over = 20 * math.log10(min(voices) / max(gap, 1e-12))
    if over < 30:
        raise Failure(f"the weakest of seven voices is only {over:.1f} dB over the gap between two")
    sing = _pitch(render(binpath, "analog", 1)[48000:])
    if abs(sing - 1000.0) > 10.0:
        raise Failure(f"the ladder sings at {sing:.1f} Hz, its cutoff is 1000 Hz")
    return f"seven voices {over:.1f} dB over the gap between two; the ladder sings at {sing:.1f} Hz"


CHECKS = [("analog_supersaw_and_ladder (REQ-analog-2, -3, -6)", check_analog_supersaw_and_ladder)]
