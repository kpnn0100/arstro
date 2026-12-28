"""The .arh files of synos-video and of the OrangePi5PlusController open in each other (R-VIDEO-1).

    compat.py <arhTests program>

reference/arh.py is the controller's own file, unchanged, from its origin/main dbacf8b.
"""
import os
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "reference"))
import arh  # noqa: E402

tool = sys.argv[1]
failed = 0


def check(what, got, want):
    global failed
    if got != want:
        failed += 1
        print("FAIL %s\n  got  %r\n  want %r" % (what, got, want))


def ours(*args):
    r = subprocess.run([tool, *args], capture_output=True, text=True)
    check("%s exit code" % args[0], r.returncode, 0)
    return r.stdout.strip()


def total(parts):
    c = 0
    for p in parts:
        for b in p:
            c = (c * 31 + b) & 0xFFFFFFFF
    return c


def theirs(path):
    r = arh.ArhReader(path)
    f = [bytes(d) for t, _p, _s, d in r.chunks((arh.VFRM,))]
    a = [bytes(d) for t, _p, _s, d in r.chunks((arh.AUDS,))]
    return "frames=%d sounds=%d sum=%u,%u finalized=%d repaired=%d count=%d audio=%d duration=%d damaged=%d" % (
        len(f), len(a), total(f), total(a), r.finalized, r.repaired is not None, r.frame_count, r.audio_bytes, r.duration, len(r.damaged))


META = {"format": "ARH", "version": 1, "created": "2026-12-28T10:00:00+07:00", "software": "arstro-remote recorder 2.1",
        "source": {"device": "/dev/video20", "signal": "64x32p59.94"},
        "video": {"format": "NV24", "width": 64, "height": 32, "fps_n": 60000, "fps_d": 1001, "frame_size": 6144,
                  "plane_offsets": [0, 2048], "plane_strides": [64, 128], "colorimetry": "bt709", "caps": "video/x-raw"},
        "audio": {"format": "S16LE", "rate": 48000, "channels": 2}}


def controller_writes(path, frames, cut=0):
    """As the controller does it: the bytes go through a sink, finalize() closes the file."""
    w = arh.ArhWriter(path, dict(META))
    with open(path, "wb") as f:
        f.write(w.header())
        for i in range(frames):
            d = bytes((i * 7 + k * 13) & 255 for k in range(6144))
            f.write(w.video_chunk(len(d), i * 16683333, i) + d)
            s = bytes((i + k) & 255 for k in range(320))
            f.write(w.audio_chunk(len(s), i * 16683333, i * 80) + s)
    if cut:
        os.truncate(path, os.path.getsize(path) - cut)
    else:
        w.finalize()


with tempfile.TemporaryDirectory(prefix="synos-video-compat-", dir="/dev/shm") as d:
    p = os.path.join(d, "a.arh")
    ours("--write", p)
    check("ours, read by the controller", theirs(p), ours("--read", p))
    check("its frame index", len(arh.chunk_index(p)[0]), 6)
    os.remove(p)

    ours("--write-cut", p)
    check("ours cut off, read by the controller", theirs(p), ours("--read", p))
    note = arh.repair(p)
    check("ours, repaired by the controller", note["frames"], 5)
    check("and read again", ours("--read", p), theirs(p))
    os.remove(p)

    controller_writes(p, 5)
    check("the controller's, read by us", ours("--read", p), theirs(p))
    controller_writes(p, 5, cut=1000)
    check("the controller's cut off, read by us", ours("--read", p), theirs(p))
    # the same repair from both programs, byte for byte, but for the time in the note
    q = os.path.join(d, "b.arh")
    with open(p, "rb") as f, open(q, "wb") as g:
        g.write(f.read())
    ours("--repair", p)
    arh.repair(q)
    with open(p, "rb") as f, open(q, "rb") as g:
        a, b = f.read(), g.read()
    check("repaired size", len(a), len(b))
    check("repaired chunks", a[4096:] == b[4096:], True)
    check("repaired header fields", a[:12] + a[16:64], b[:12] + b[16:64])
    check("the controller reads our repair", theirs(p), theirs(q))

print("compat: %s" % ("FAILED" if failed else "all good"))
sys.exit(1 if failed else 0)
