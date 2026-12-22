"""Aether's integration checks — run by apps/solaris/instrument/tests/integration.py, which gives them the DSP library's
measuring helpers (render, read_wav_channels, Failure, SR, math)."""
from helpers import *  # noqa: F401,F403


def _peak_db(seg):
    return 20 * math.log10(max(max(abs(v) for v in seg), 1e-9))


def check_aether_gate(binpath):
    """REQ-aether-15, (AE-1b, c) and (AE-0b): silence, a 1 kHz sine at −20 dBFS, at −60, at −20 again through Aether's
    defaults (threshold −45 dB, range −24 dB, amount 0.6). Measured HERE: the loud parts pass; the quiet one settles
    range x amount = 14.4 dB lower; Realtime comes out 10 ms late (AE-0b: Tune's delay) and Full 48 ms."""
    got = {}
    for mode in (0, 1):
        out = os.path.join(tempfile.gettempdir(), f"arstro_aether_{mode}.wav")
        r = subprocess.run([binpath, "aether", out, str(mode)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'aether' failed:\n{r.stderr}")
        got[mode], _ = read_wav_channels(out)
    q, late = SR // 4, int(round(0.048 * SR))
    notes = []
    for mode, d in ((0, int(round(0.010 * SR))), (1, late)):
        L = got[mode]
        loud = _peak_db(L[d + 2 * q:d + 3 * q - 100])
        quiet = _peak_db(L[d + 6 * q:d + 7 * q - 480])  # not its last 10 ms: in Full the gate opens 3 ms before the next phrase
        again = _peak_db(L[d + 8 * q:d + 9 * q - 100 - d])
        if abs(loud + 20.0) > 0.1 or abs(again + 20.0) > 0.1:
            raise Failure(f"mode {mode}: the loud parts came out at {loud:+.2f} and {again:+.2f} dB; they went in at −20")
        if abs(quiet - (-60.0 - 14.4)) > 0.5:
            raise Failure(f"mode {mode}: the quiet part settled at {quiet:+.2f} dB; (AE-1c) says {-74.4:+.1f}")
        first = next(i for i, v in enumerate(L) if abs(v) > 0.01)
        if abs(first - (q + d)) > 12:
            raise Failure(f"mode {mode}: the sine arrives at sample {first}; expected {q + d}")
        notes.append(f"{'Full' if mode else 'Realtime'}: loud {loud:+.2f} dB, quiet {quiet:+.2f} dB, arrives at {first}")
    return "; ".join(notes)


def check_aether_tune(binpath):
    """REQ-aether-18, (AE-2b, d, e): a voice-like A4 sung 45 cents flat through Aether (Tune's amount 1, the gate off),
    its pitch read HERE by autocorrelation over the last second: on 440 Hz within 5 cents, in both modes; and with Tune
    off it stays where it was sung."""
    want = {0: 440.0 * 2 ** (-45 / 1200), 1: 440.0, 2: 440.0}
    notes = []
    for arg, f in want.items():
        out = os.path.join(tempfile.gettempdir(), f"arstro_aether_tune_{arg}.wav")
        r = subprocess.run([binpath, "aether-tune", out, str(arg)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'aether-tune' failed:\n{r.stderr}")
        L, _ = read_wav_channels(out)
        x = L[-SR:]
        # the period by autocorrelation near the expected one, refined by a parabola
        def ac(lag):
            return sum(x[i] * x[i + lag] for i in range(0, 16384))
        base = int(round(SR / f))
        best = max(range(base - 6, base + 7), key=ac)
        a, b, c = ac(best - 1), ac(best), ac(best + 1)
        period = best + 0.5 * (a - c) / (a - 2 * b + c)
        got = SR / period
        off = 1200 * math.log2(got / f)
        if abs(off) > 5.0:
            raise Failure(f"arg {arg}: the note came out at {got:.2f} Hz, {off:+.1f} cents from {f:.2f}")
        notes.append(f"{('off', 'Realtime', 'Full')[arg]}: {got:.2f} Hz ({off:+.1f} ct)")
    return "; ".join(notes)


def check_aether_deess(binpath):
    """REQ-aether-19, (AE-3b, c): 300 Hz then 7 kHz, both at -10 dBFS, De-ess's amount 1, threshold -28, range 8. RMS read
    HERE: the 300 Hz passes; the 7 kHz loses the whole range, 8 dB, split and wide; off, it passes."""
    notes = []
    def rms(seg):
        return 20 * math.log10(math.sqrt(2 * sum(v * v for v in seg) / len(seg)))
    for arg, cut in ((0, 0.0), (1, 8.0), (2, 8.0)):
        out = os.path.join(tempfile.gettempdir(), f"arstro_aether_deess_{arg}.wav")
        r = subprocess.run([binpath, "aether-deess", out, str(arg)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'aether-deess' failed:\n{r.stderr}")
        L, _ = read_wav_channels(out)
        low, high = rms(L[SR // 2:SR // 2 + SR // 4]), rms(L[SR + SR // 2:SR + SR // 2 + SR // 4])
        if abs(low + 10.0) > 0.1 or abs(high + 10.0 + cut) > 0.2:
            raise Failure(f"arg {arg}: 300 Hz at {low:+.2f} dB, 7 kHz at {high:+.2f}; expected -10 and {-10 - cut}")
        notes.append(f"{('off', 'split', 'wide')[arg]}: 300 Hz {low:+.2f}, 7 kHz {high:+.2f} dB")
    return "; ".join(notes)


CHECKS = [("Aether: the gate passes the loud, lowers the quiet by range x amount; 10 ms / 48 ms late (REQ-aether-15)", check_aether_gate),
          ("Aether: Tune pulls a flat A4 onto 440 Hz in both modes, and leaves it alone when off (REQ-aether-18)", check_aether_tune),
          ("Aether: De-ess takes its range off 7 kHz and nothing off 300 Hz (REQ-aether-19)", check_aether_deess)]
