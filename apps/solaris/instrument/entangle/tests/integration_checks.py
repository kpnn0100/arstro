"""Entangle's integration checks — run by apps/solaris/instrument/tests/integration.py, which gives them the DSP library's
measuring helpers (render, read_wav_channels, Failure, SR, math)."""
from helpers import *  # noqa: F401,F403


def check_entangle_rt60(binpath):
    """REQ-entangle-3: an impulse through Entangle at decay 2 s, wet only, bass 1, damping 20 kHz — its broadband RT60
    worked out HERE by Schroeder's backward integration (T20 × 3), against the setting (E6)."""
    out = os.path.join(tempfile.gettempdir(), "arstro_entangle.wav")
    r = subprocess.run([binpath, "entangle", out, "2"], capture_output=True, text=True)
    if r.returncode != 0:
        raise Failure(f"render 'entangle' failed:\n{r.stderr}")
    L, R = read_wav_channels(out)
    start = int(0.2 * SR)
    energy, acc = [0.0] * len(L), 0.0
    for i in range(len(L) - 1, start - 1, -1):
        acc += L[i] * L[i] + R[i] * R[i]
        energy[i] = acc
    t5 = t25 = None
    for i in range(start, len(L)):
        db = 10 * math.log10(max(energy[i] / energy[start], 1e-30))
        if t5 is None and db <= -5:
            t5 = i / SR
        if db <= -25:
            t25 = i / SR
            break
    if t5 is None or t25 is None:
        raise Failure("the tail never fell 25 dB")
    rt = 3 * (t25 - t5)
    if abs(rt / 2.0 - 1) > 0.2:
        raise Failure(f"RT60 {rt:.2f} s, the setting is 2.00 s")
    return f"RT60 {rt:.2f} s for a setting of 2.00 s"


CHECKS = [("Entangle: the tail's RT60 is the decay set (REQ-entangle-3)", check_entangle_rt60)]
