"""Grand's integration checks — run by apps/solaris/instrument/tests/integration.py, which gives them the DSP library's
measuring helpers (render, read_wav_channels, Failure, SR, math)."""
from helpers import *  # noqa: F401,F403


def _render(binpath, note):
    out = os.path.join(tempfile.gettempdir(), f"arstro_grand_{note}.wav")
    r = subprocess.run([binpath, "grand", out, str(note)], capture_output=True, text=True)
    if r.returncode != 0:
        raise Failure(f"render 'grand' failed:\n{r.stderr}")
    L, _ = read_wav_channels(out)
    return L


def _peak(x, hz, span, a, b):
    """the frequency within ±span of hz where x[a:b] is strongest (three passes of a Goertzel comb)"""
    seg = x[a:b]
    best, at = 0.0, hz
    for _ in range(3):
        lo, step = at - span, span / 16.0
        for i in range(33):
            f = lo + i * step
            m = goertzel_mag(seg, f)
            if m > best:
                best, at = m, f
        span /= 8.0
    return at


def check_grand_inharmonicity(binpath):
    """REQ-grand-2 (G1): C3's partials, measured HERE from the rendered file, lie on f_n = n·f0·√(1 + B·n²) — a straight
    line of (f_n/n)² against n² whose slope over intercept is B, and B is a grand's at C3 (about 1.1e-4, measured)."""
    L = _render(binpath, 48)
    f0 = 130.81
    ns, ys = [], []
    for n in (1, 2, 3, 4, 6, 9, 12, 15, 18, 22):
        f = _peak(L, n * f0 * math.sqrt(1 + 1.1e-4 * n * n), 2.5, SR // 10, SR // 10 + SR)
        ns.append(n * n)
        ys.append((f / n) ** 2)
    mx, my = sum(ns) / len(ns), sum(ys) / len(ys)
    slope = sum((a - mx) * (b - my) for a, b in zip(ns, ys)) / sum((a - mx) ** 2 for a in ns)
    icept = my - slope * mx
    B = slope / icept
    cents = 1200 * math.log2(math.sqrt(icept) / f0)
    if not 0.8e-4 < B < 1.5e-4:
        raise Failure(f"C3's partials fit B = {B:.3e}; a grand's is about 1.1e-4")
    if not -9.0 < cents < -1.0:
        raise Failure(f"C3 is tuned {cents:+.1f} cents from equal temperament; the stretch table says about −5")
    return f"B = {B:.2e}, f0 {cents:+.1f} cents, from ten partials"


def check_grand_two_stage_decay(binpath):
    """REQ-grand-5 (G8): C4's level falls fast, then slowly — the first half second at least three times the rate of the
    fourth and fifth seconds, as a real unison's does."""
    L = _render(binpath, 60)

    def db(t0, t1):
        seg = L[int(t0 * SR):int(t1 * SR)]
        return 10 * math.log10(sum(v * v for v in seg) / len(seg) + 1e-30)
    early = (db(0.05, 0.15) - db(0.55, 0.65)) / 0.5
    late = (db(3.0, 3.2) - db(5.0, 5.2)) / 2.0
    if not (early > 3.0 * late and late > 0.3):
        raise Failure(f"C4 falls {early:.1f} dB/s at first and {late:.1f} dB/s later; a unison's prompt sound falls several times faster than its aftersound")
    return f"{early:.1f} dB/s, then {late:.1f} dB/s"


CHECKS = [("Grand: C3's partials are a stiff string's, tuned as a tuner leaves it (REQ-grand-2)", check_grand_inharmonicity),
          ("Grand: C4 decays in two stages (REQ-grand-5)", check_grand_two_stage_decay)]
