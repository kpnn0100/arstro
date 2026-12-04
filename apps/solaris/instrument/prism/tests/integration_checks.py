"""Prism's integration checks — run by apps/solaris/instrument/tests/integration.py, which gives them the DSP library's
measuring helpers (render, read_wav_channels, goertzel_mag, _pitch, Failure, SR, math, os, subprocess, tempfile).
Moved 2026-12-04 from the DSP library's tests/run_integration.py with the instrument."""
from helpers import *  # noqa: F401,F403


def _rbj_db(kind, f0, q, gain, f):
    """One RBJ biquad's |H| in dB at f — src/equalizer/README.md (B1)-(B9), written out HERE."""
    w0 = 2.0 * math.pi * f0 / SR
    cw, sw = math.cos(w0), math.sin(w0)
    al = sw / (2.0 * q)
    A = 10.0 ** (gain / 40.0)
    r = 2.0 * math.sqrt(A) * al
    if kind == "bell":
        b, a = (1 + al * A, -2 * cw, 1 - al * A), (1 + al / A, -2 * cw, 1 - al / A)
    elif kind == "highshelf":
        b = (A * ((A + 1) + (A - 1) * cw + r), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - r))
        a = ((A + 1) - (A - 1) * cw + r, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - r)
    else:  # lowcut: a high-pass
        b, a = ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2), (1 + al, -2 * cw, 1 - al)
    z = cmath.exp(-1j * 2.0 * math.pi * f / SR)
    return 20.0 * math.log10(abs((b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)))


def check_prism_curve(binpath):
    """REQ-prism-1…4: an impulse in the left channel alone through Prism — a stereo bell (1 kHz, +6 dB, Q 1), a high
    shelf on the MID (5 kHz, -6 dB) and a low cut on the SIDE (400 Hz). The mid's and the side's curves are measured
    from the two channels (P1) and held against the RBJ formulas worked out here; as IIR and as FIR, where the
    response must also be centred on the latency the README states (P10): N/2 + B = 2048 + 512."""
    notes = []
    for mode, name in ((0, "IIR"), (1, "FIR")):
        out = os.path.join(tempfile.gettempdir(), f"arstro_prism_{mode}.wav")
        r = subprocess.run([binpath, "prism", out, str(mode)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'prism' failed:\n{r.stderr}")
        L, R = read_wav_channels(out)
        mid = [(a + b) / 2.0 / 0.25 for a, b in zip(L, R)]     # the impulse was 0.5 in the left: 0.25 mid, 0.25 side
        side = [(a - b) / 2.0 / 0.25 for a, b in zip(L, R)]
        worst = 0.0
        for f in (250.0, 500.0, 1000.0, 2000.0, 5000.0, 9000.0):
            want_m = _rbj_db("bell", 1000, 1, 6, f) + _rbj_db("highshelf", 5000, 0.7071, -6, f)
            want_s = _rbj_db("bell", 1000, 1, 6, f) + _rbj_db("lowcut", 400, 0.7071, 0, f)
            for got, want, which in ((goertzel_mag(mid, f), want_m, "mid"), (goertzel_mag(side, f), want_s, "side")):
                db = 20.0 * math.log10(got)                    # an impulse's transform IS the response
                if abs(db - want) > 0.2:
                    raise Failure(f"{name} {which} at {f:.0f} Hz: {db:.2f} dB, the formula says {want:.2f}")
                worst = max(worst, abs(db - want))
        peak = max(range(len(mid)), key=lambda i: abs(mid[i]))
        if mode == 1:
            if peak != 2560:
                raise Failure(f"FIR: the response is centred on sample {peak}, the README says 2560")
            asym = max(abs(mid[2560 + k] - mid[2560 - k]) for k in range(1, 2000))
            if asym > 3.0 / 32767 / 0.25:
                raise Failure(f"FIR: the response is not symmetric about its centre (off by {asym:.5f})")
        elif peak != 0:
            raise Failure(f"IIR: the response starts at sample {peak}, not 0")
        notes.append(f"{name} within {worst:.3f} dB")
    return ", ".join(notes) + "; FIR centred on sample 2560"



CHECKS = [("Prism: the mid's and the side's curves are the RBJ formulas', IIR and FIR (REQ-prism-1…4)", check_prism_curve)]
