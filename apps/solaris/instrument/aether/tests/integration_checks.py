"""Aether's integration checks — run by apps/solaris/instrument/tests/integration.py, which gives them the DSP library's
measuring helpers (render, read_wav_channels, Failure, SR, math)."""
from helpers import *  # noqa: F401,F403


def _peak_db(seg):
    return 20 * math.log10(max(max(abs(v) for v in seg), 1e-9))


def check_aether_gate(binpath):
    """REQ-aether-15, (AE-1b, c) and (AE-0b): silence, a 1 kHz sine at −20 dBFS, at −60, at −20 again through Aether's
    defaults (threshold −45 dB, range −24 dB, amount 0.6). Measured HERE: the loud parts pass; the quiet one settles
    range x amount = 14.4 dB lower; and Full comes out 48 ms after Realtime, the same otherwise."""
    got = {}
    for mode in (0, 1):
        out = os.path.join(tempfile.gettempdir(), f"arstro_aether_{mode}.wav")
        r = subprocess.run([binpath, "aether", out, str(mode)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'aether' failed:\n{r.stderr}")
        got[mode], _ = read_wav_channels(out)
    q, late = SR // 4, int(round(0.048 * SR))
    notes = []
    for mode, d in ((0, 0), (1, late)):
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


CHECKS = [("Aether: the gate passes the loud, lowers the quiet by range x amount; Full is 48 ms late (REQ-aether-15)", check_aether_gate)]
