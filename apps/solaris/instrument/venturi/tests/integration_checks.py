"""Venturi's integration checks — run by apps/solaris/instrument/tests/integration.py, which gives them the DSP library's
measuring helpers (render, read_wav_channels, Failure, SR, math)."""
from helpers import *  # noqa: F401,F403


def check_venturi_curve(binpath):
    """REQ-venturi-1: a 1 kHz sine stepped from −40 to 0 dBFS through Venturi (threshold −24 dB, ratio 4, no knee, no
    makeup, peak, release 500 ms) — each step's settled peak measured HERE, against (V3): x under −24, else −24 + (x + 24)/4."""
    out = os.path.join(tempfile.gettempdir(), "arstro_venturi.wav")
    r = subprocess.run([binpath, "venturi", out, "4"], capture_output=True, text=True)
    if r.returncode != 0:
        raise Failure(f"render 'venturi' failed:\n{r.stderr}")
    L, _ = read_wav_channels(out)
    step, worst = SR // 2, 0.0
    for k in range(9):
        x = -40.0 + 5.0 * k
        seg = L[k * step + step - SR // 10:(k + 1) * step]
        got = 20 * math.log10(max(abs(v) for v in seg))
        want = x if x <= -24.0 else -24.0 + (x + 24.0) / 4.0
        worst = max(worst, abs(got - want))
        if abs(got - want) > 0.25:
            raise Failure(f"{x:+.0f} dB in came out at {got:+.2f} dB; the curve says {want:+.2f} dB")
    return f"nine steps from −40 to 0 dB on the curve, worst {worst:.3f} dB"


CHECKS = [("Venturi: a stepped sine comes out on the static curve (REQ-venturi-1)", check_venturi_curve)]
