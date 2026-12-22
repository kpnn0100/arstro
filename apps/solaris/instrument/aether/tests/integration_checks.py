"""Aether's integration checks — run by apps/solaris/instrument/tests/integration.py, which gives them the DSP library's
measuring helpers (render, read_wav_channels, Failure, SR, math)."""
from helpers import *  # noqa: F401,F403


def _peak_db(seg):
    return 20 * math.log10(max(max(abs(v) for v in seg), 1e-9))


def check_aether_gate(binpath):
    """REQ-aether-15, (AE-1b, c) and (AE-0b): silence, a 1 kHz sine at −20 dBFS, at −60, at −20 again through Aether's
    defaults (threshold −45 dB, range −24 dB, amount 0.6). Measured HERE: the loud parts pass; the quiet one settles
    range x amount = 14.4 dB lower; Realtime comes out 10 ms late (AE-0b: Tune's delay) and Full 120 ms."""
    got = {}
    for mode in (0, 1):
        out = os.path.join(tempfile.gettempdir(), f"arstro_aether_{mode}.wav")
        r = subprocess.run([binpath, "aether", out, str(mode)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'aether' failed:\n{r.stderr}")
        got[mode], _ = read_wav_channels(out)
    q, late = SR // 4, int(round(0.120 * SR))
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


def check_aether_eq(binpath):
    """REQ-aether-20, (AE-4a, b): the EQ's response from its impulse, against the RBJ sections worked out HERE: low cut
    100 Hz (24 dB: Q 0.541 and 1.307), +6 at 300 Hz (Q 0.9), -4 at 3 kHz (Q 0.8), a +5 shelf at 10 kHz. Realtime and linear."""
    import cmath
    def rbj(kind, f0, q, g):
        w = 2 * math.pi * f0 / SR
        c, al, A = math.cos(w), math.sin(w) / (2 * q), 10 ** (g / 40)
        if kind == "hp":
            return ((1 + c) / 2, -(1 + c), (1 + c) / 2), (1 + al, -2 * c, 1 - al)
        if kind == "bell":
            return (1 + al * A, -2 * c, 1 - al * A), (1 + al / A, -2 * c, 1 - al / A)
        s = 2 * math.sqrt(A) * al
        return ((A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s)),
                ((A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s))
    secs = [rbj("hp", 100, 0.5411961, 0), rbj("hp", 100, 1.3065630, 0), rbj("bell", 300, 0.9, 6), rbj("bell", 3000, 0.8, -4), rbj("shelf", 10000, 0.70710678, 5)]
    def want(f):
        z = cmath.exp(-2j * math.pi * f / SR)
        h = 1
        for b, a in secs:
            h *= (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)
        return 20 * math.log10(abs(h))
    notes = []
    for arg in (0, 1):
        out = os.path.join(tempfile.gettempdir(), f"arstro_aether_eq_{arg}.wav")
        r = subprocess.run([binpath, "aether-eq", out, str(arg)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'aether-eq' failed:\n{r.stderr}")
        L, _ = read_wav_channels(out)
        at = SR // 2
        h = [v / 0.25 for v in L[at:at + 12000]]
        worst = 0.0
        for f in (100, 300, 1000, 3000, 10000, 16000):
            z = cmath.exp(-2j * math.pi * f / SR)
            acc, p = 0, 1
            for v in h:
                acc += v * p
                p *= z
            off = 20 * math.log10(abs(acc)) - want(f)
            if abs(off) > (0.2 if arg == 0 or f > 100 else 0.5):
                raise Failure(f"arg {arg}: {f} Hz is {off:+.2f} dB off (AE-4b)")
            worst = max(worst, abs(off))
        notes.append(f"{('Realtime', 'linear')[arg]}: within {worst:.2f} dB of the curve")
    return "; ".join(notes)


def check_aether_comp(binpath):
    """REQ-aether-21, (AE-5a, e): a stepped sine against the curve worked out HERE: T -20, W 6, R = 1 + 4*0.75 = 4,
    makeup 8*0.75 = 6 dB. The last 0.2 s of each half second, moved by the mode's delay."""
    notes = []
    for arg, late in ((0, 0.010), (1, 0.120)):
        out = os.path.join(tempfile.gettempdir(), f"arstro_aether_comp_{arg}.wav")
        r = subprocess.run([binpath, "aether-comp", out, str(arg)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'aether-comp' failed:\n{r.stderr}")
        L, _ = read_wav_channels(out)
        worst = 0.0
        for k, x in enumerate((-30.0, -20.0, -14.0, -6.0)):
            d = x + 20.0
            y = x if d < -3 else x + (1 / 4 - 1) * (d + 3) ** 2 / 12 if d <= 3 else -20 + d / 4
            a = int((0.5 * k + 0.29 + late) * SR)
            part = L[a:a + int(0.2 * SR)]
            got = 10 * math.log10(2 * sum(v * v for v in part) / len(part))
            if abs(got - (y + 6)) > 0.3:
                raise Failure(f"arg {arg}: {x} dB in gives {got:.2f}, the curve {y + 6:.2f} (AE-5a)")
            worst = max(worst, abs(got - (y + 6)))
        notes.append(f"{('Realtime', 'Full')[arg]}: within {worst:.2f} dB of the curve")
    return "; ".join(notes)


def check_aether_warm(binpath):
    """REQ-aether-22, (AE-6a, b): the 1st, 2nd and 3rd harmonics of a sine (peak 0.25) against the curve worked out HERE:
    s = 2*0.5*10^(12/20); tape tanh leaning 0.03, tube 0.6, soft clip v - v^3/3; back by s, and by M (level kept at -18 dBFS)."""
    def shape(kind, u):
        if kind == 2:
            v = max(-1.0, min(1.0, u))
            return v - v ** 3 / 3
        b = (0.03, 0.6)[kind]
        t = math.tanh(b)
        return (math.tanh(u + b) - t) / (1 - t * t)
    s, N, ref = 10 ** 0.6, 2048, math.sqrt(2) * 10 ** (-18 / 20)
    notes = []
    for arg, kind in ((0, 0), (1, 1), (2, 2), (3, 1)):
        out = os.path.join(tempfile.gettempdir(), f"arstro_aether_warm_{arg}.wav")
        r = subprocess.run([binpath, "aether-warm", out, str(arg)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'aether-warm' failed:\n{r.stderr}")
        L, _ = read_wav_channels(out)
        turn = [shape(kind, s * ref * math.sin(2 * math.pi * i / N)) / s for i in range(N)]
        mean = sum(turn) / N
        M = 10 ** (-18 / 20) / math.sqrt(sum((v - mean) ** 2 for v in turn) / N)
        turn = [M * shape(kind, s * 0.25 * math.sin(2 * math.pi * i / N)) / s for i in range(N)]
        def of(x, k, per):
            return 2 * math.hypot(sum(v * math.cos(2 * math.pi * k * i / per) for i, v in enumerate(x)),
                                  sum(v * math.sin(2 * math.pi * k * i / per) for i, v in enumerate(x))) / len(x)
        part = L[SR // 2:SR // 2 + SR // 5]
        worst = 0.0
        for k in (1, 2, 3):
            want, got = of(turn, k, N), of(part, k, SR / 1000)
            if want < 1e-3 and got < 1e-3:
                continue
            off = 20 * math.log10(got / want)
            if abs(off) > 0.4:  # tape's softened top takes 0.1 … 0.2 dB off the 3rd
                raise Failure(f"arg {arg}: harmonic {k} is {off:+.2f} dB off the curve (AE-6a)")
            worst = max(worst, abs(off))
        notes.append(f"{('tape', 'tube', 'soft clip', 'tube in Full')[arg]} within {worst:.2f} dB")
    return "; ".join(notes)



def check_aether_harmony(binpath):
    """REQ-aether-24, (AE-8b, c): A4 sung 20 cents flat in C major, a voice on each side alone: a 3rd above is C5 and a 5th below
    is D4 (the scale's steps, counted HERE), each at its own note though the singer is flat; the pitch from the phase's turning."""
    major = [0, 2, 4, 5, 7, 9, 11]
    notes = [n for n in range(128) if n % 12 in major]
    at = notes.index(69)
    said = []
    for arg in (0, 1):
        out = os.path.join(tempfile.gettempdir(), f"arstro_aether_harmony_{arg}.wav")
        r = subprocess.run([binpath, "aether-harmony", out, str(arg)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'aether-harmony' failed:\n{r.stderr}")
        for side, x in enumerate(read_wav_channels(out)):
            want = 440.0 * 2 ** ((notes[at + (2, -4)[side]] - 69) / 12.0)
            turns, n = [], SR // 4
            for start in (SR, SR + SR // 4):
                c = s = 0.0
                for i in range(start, start + n):
                    w = 0.5 - 0.5 * math.cos(2 * math.pi * (i - start) / n)
                    c += w * x[i] * math.cos(2 * math.pi * want * i / SR)
                    s -= w * x[i] * math.sin(2 * math.pi * want * i / SR)
                turns.append(math.atan2(s, c))
                if math.hypot(c, s) < 0.01 * n:
                    raise Failure(f"side {side}: nothing at {want:.1f} Hz")
            d = (turns[1] - turns[0] + math.pi) % (2 * math.pi) - math.pi
            off = 1200 * math.log2(1 + d / (2 * math.pi) / 0.25 / want)
            if abs(off) > 2.0:
                raise Failure(f"side {side}: {off:+.1f} cents from {want:.1f} Hz")
            said.append(f"{want:.1f} Hz {off:+.2f} ct")
    return ", ".join(said)


def _render(binpath, scenario, arg):
    out = os.path.join(tempfile.gettempdir(), f"arstro_{scenario}_{arg}.wav")
    r = subprocess.run([binpath, scenario, out, str(arg)], capture_output=True, text=True)
    if r.returncode != 0:
        raise Failure(f"render '{scenario}' failed:\n{r.stderr}")
    return read_wav_channels(out)


def check_aether_delay(binpath):
    """REQ-aether-25, (AE-9a, b): echo k of the burst stands k * 0.75 beats of 0.5 s on, at 0.5^(k-1), odd at the left, even at the
    right, and nothing on the other side."""
    worst = 0.0
    for arg, late in ((0, SR // 100), (1, SR * 12 // 100)):
        ch = _render(binpath, "aether-delay", arg)
        gap, n = SR * 375 // 1000, SR // 20
        tone = [0.8 * math.sin(2 * math.pi * 1000 * i / SR) * math.sin(math.pi * i / n) for i in range(n)]
        power = sum(v * v for v in tone)
        for k in range(1, 6):
            at = late + k * gap
            x, other = ch[(k + 1) % 2], ch[k % 2]
            g = sum(x[at + i] * tone[i] for i in range(n)) / power
            leak = max(abs(v) for v in other[at:at + n])
            want = 0.5 ** (k - 1)
            if abs(g / want - 1) > 0.01 or leak > 0.002:
                raise Failure(f"echo {k}: {g:.4f}, {want:.4f} wanted; {leak:.4f} on the other side")
            worst = max(worst, abs(g / want - 1))
    return f"five echoes in both modes within {100 * worst:.2f} %"


def check_aether_reverb(binpath):
    """REQ-aether-26: the energy still to come after the noise stops (Schroeder), -5 to -25 dB, times three: 1 s asked. Broadband,
    so between the lows' longer and the highs' shorter time: within 20 %."""
    said = []
    for arg in (0, 1, 2, 3, 10, 12):
        x = _render(binpath, "aether-reverb", arg)[0]
        stop = SR // 2 + (SR * 12 // 100 if arg >= 10 else SR // 100)
        left, e = [], 0.0
        for v in reversed(x[stop:]):
            e += v * v
            left.append(e)
        left.reverse()
        t5 = next(i for i, v in enumerate(left) if v < left[0] * 10 ** -0.5)
        t25 = next(i for i, v in enumerate(left) if v < left[0] * 10 ** -2.5)
        rt = 3.0 * (t25 - t5) / SR
        if abs(rt - 1.0) > 0.2:
            raise Failure(f"type {arg}: rings {rt:.2f} s, 1 s asked")
        said.append(f"{rt:.2f}")
    return "plate, room, hall, chamber, plate high, hall high: " + ", ".join(said) + " s"


def check_aether_chorus(binpath):
    """REQ-aether-23, (AE-7a, b): how late each side's copy of a 1 kHz tone is, read from its phase, against the swing worked
    out HERE: 0.6 * min(4 ms, 0.03/(2 pi 1 Hz), 0.72 * 14 ms), one turn a second, the right half a turn on; 14 ms -/+ 20 %."""
    swing = 0.6 * min(4.0, 1000 * 0.03 / (2 * math.pi), 0.72 * 14)
    notes = []
    for arg, late in ((0, SR // 100), (1, SR * 12 // 100)):
        out = os.path.join(tempfile.gettempdir(), f"arstro_aether_chorus_{arg}.wav")
        r = subprocess.run([binpath, "aether-chorus", out, str(arg)], capture_output=True, text=True)
        if r.returncode != 0:
            raise Failure(f"render 'aether-chorus' failed:\n{r.stderr}")
        worst = 0.0
        for side, x in enumerate(read_wav_channels(out)):
            for at in range(SR, 4 * SR, SR // 16):
                c = s = 0.0
                for i in range(at - 48, at + 48):
                    wet = x[i] - 0.25 * math.sin(2 * math.pi * 1000 * (i - late) / SR)
                    c += wet * math.cos(2 * math.pi * 1000 * (i - late) / SR)
                    s += wet * math.sin(2 * math.pi * 1000 * (i - late) / SR)
                got = -math.atan2(c, s) / (2 * math.pi)  # turns of 1 kHz = ms, but for whole ones
                want = 14 * (0.8, 1.2)[side] + swing * math.sin(2 * math.pi * (at / SR + 0.5 * side))
                off = (got - want + 0.5) % 1.0 - 0.5
                if abs(off) > 0.03:  # the 20 Hz low cut turns the tone by 0.005
                    raise Failure(f"{('Realtime', 'Full')[arg]}, side {side}, {at / SR:.2f} s: {off:+.3f} ms off the swing (AE-7b)")
                worst = max(worst, abs(off))
        notes.append(f"{('Realtime', 'Full')[arg]}: within {worst:.3f} ms of the swing")
    return "; ".join(notes)


CHECKS = [("Aether: the gate passes the loud, lowers the quiet by range x amount; 10 ms / 120 ms late (REQ-aether-15)", check_aether_gate),
          ("Aether: Tune pulls a flat A4 onto 440 Hz in both modes, and leaves it alone when off (REQ-aether-18)", check_aether_tune),
          ("Aether: De-ess takes its range off 7 kHz and nothing off 300 Hz (REQ-aether-19)", check_aether_deess),
          ("Aether: the EQ plays its curve, in Realtime and with linear phase (REQ-aether-20)", check_aether_eq),
          ("Aether: Compress plays its curve, amount and makeup, in both modes (REQ-aether-21)", check_aether_comp),
          ("Aether: Warmth's harmonics are its curve's, its level kept (REQ-aether-22)", check_aether_warm),
          ("Aether: Chorus's copies swing as they say, one a side (REQ-aether-23)", check_aether_chorus),
          ("Aether: Harmony's voices are the scale's notes above and below (REQ-aether-24)", check_aether_harmony),
          ("Aether: Delay's echoes are a note apart, each as loud as it says, a side each (REQ-aether-25)", check_aether_delay),
          ("Aether: Reverb's four rooms ring as long as Decay says (REQ-aether-26)", check_aether_reverb)]
