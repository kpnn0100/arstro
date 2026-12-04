"""True Position's integration checks — run by apps/solaris/instrument/tests/integration.py, which gives them the DSP library's
measuring helpers (render, read_wav_channels, goertzel_mag, _pitch, Failure, SR, math, os, subprocess, tempfile).
Moved 2026-12-04 from the DSP library's tests/run_integration.py with the instrument."""
from helpers import *  # noqa: F401,F403


def check_true_position_direct_path(binpath):
    """REQ-trueposition-1…5: an impulse heard from hard left in a 4 x 3 x 5 m room, the direct path alone. The geometry
    is worked out HERE, from src/space/README.md (T1)-(T5), not read from the library: each ear's arrival sample is
    floor(d / 343 * fs) and its sum (the DC gain) 0.5 * (2 - rho) / d."""
    out = os.path.join(tempfile.gettempdir(), "arstro_trueposition.wav")
    r = subprocess.run([binpath, "trueposition", out, "-1"], capture_output=True, text=True)
    if r.returncode != 0:
        raise Failure(f"render 'trueposition' failed:\n{r.stderr}")
    L, R = read_wav_channels(out)
    room = (4.0, 3.0, 5.0)
    listener = tuple(0.5 * a for a in room)
    source = (0.0, listener[1], listener[2])            # x = -1: the left wall; level with the ears, mid-depth
    ears = ((listener[0] - 0.1, listener[1], listener[2]), (listener[0] + 0.1, listener[1], listener[2]))
    want = []
    for e, ear in enumerate(ears):
        dx, dy, dz = (s - p for s, p in zip(source, ear))
        d = math.sqrt(dx * dx + dy * dy + dz * dz)
        deg = math.degrees(math.atan2(dz, dx)) % 360.0
        facing = 150.0 if e == 0 else 30.0
        off = (deg - facing + 180.0) % 360.0 - 180.0
        rho = 0.5 + 0.5 * (1.0 - abs(off) / 180.0)
        want.append((int(d / 343.0 * 48000), 0.5 * (2.0 - rho) / d))
    got = []
    for y in (L, R):
        first = next(i for i, v in enumerate(y) if abs(v) > 2.0 / 32767)
        got.append((first, sum(y)))
    for e in range(2):
        if abs(got[e][0] - want[e][0]) > 1:
            raise Failure(f"ear {e}: arrives at sample {got[e][0]}, the geometry says {want[e][0]}")
        if abs(got[e][1] - want[e][1]) > 0.01 * want[e][1] + 0.002:
            raise Failure(f"ear {e}: DC gain {got[e][1]:.4f}, the geometry says {want[e][1]:.4f}")
    itd = (got[1][0] - got[0][0]) / 48.0
    return f"left ear first by {itd:.2f} ms, levels {got[0][1]:.3f} / {got[1][1]:.3f} (want {want[0][1]:.3f} / {want[1][1]:.3f})"



CHECKS = [("TruePosition: the direct path arrives and is as loud as the geometry says (REQ-trueposition-1…5)", check_true_position_direct_path)]
