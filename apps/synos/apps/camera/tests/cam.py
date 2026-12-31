"""Shared by live.py and shots.py: the real synos-video on its TEST PATTERN (never a camera, never a microphone), the
real shell without a screen and the real Camera app. Everything is in a private folder under /dev/shm.

The app writes where its controls stand (SYNOS_CAMERA_TRACE), so a finger finds a control by its name.
"""
import os, shlex, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)) + "/../../patchbay/shared")
sys.dont_write_bytecode = True
from rig import Peer, Rig, pixel  # noqa: F401


def record(line):
    """`kind a=b c="d e"` as a dictionary."""
    words = shlex.split(line)
    out = {"kind": words[0]}
    for w in words[1:]:
        k, _, v = w.partition("=")
        out[k] = v
    return out


class Cam(Rig):
    def __init__(self, build, size="1280x800", frames="640x360", rate=25):
        super().__init__(build, size)
        self.width, self.height = (int(v) for v in size.split("x"))
        self.frames, self.rate = frames, rate
        self.tracefile = self.run + "/trace"
        self.env["SYNOS_CAMERA_TRACE"] = self.tracefile
        self.store = self.run + "/store"
        os.mkdir(self.store)

    def video_on(self):
        self.video = self.service("video")
        self.video.send("watch")
        r = self.video.send(f"set source=test storage={self.store} size={self.frames} rate={self.rate}")
        assert r.endswith("ok"), r
        self.video.send("set play_sound=false")  # a test is never heard
        return self.video

    def camera(self):
        return self.shell("synos.camera")

    # ── what the page says ──
    def trace(self):
        try:
            return [record(l) for l in open(self.tracefile, encoding="utf-8").read().splitlines() if l]
        except (OSError, ValueError):
            return []

    def find(self, kind, **want):
        scroll = None
        for r in self.trace():
            if r.get("id") == "scroll":
                scroll = r
            if r["kind"] == kind and all(r.get(k) == str(v) for k, v in want.items()):
                if "page" in r:  # inside the scroller places are the content's own
                    r["x"] = int(r["x"]) + int(scroll["x"])
                    r["y"] = int(r["y"]) + int(scroll["y"]) - int(scroll["value"])
                return r
        return None

    def page(self):
        t = self.trace()
        return list(t[0])[1] if t and len(t[0]) > 1 else ""

    # ── the finger ──
    def press(self, r):
        self.tap(int(r["x"]) + int(r["w"]) // 2, int(r["y"]) + int(r["h"]) // 2)

    def reach(self, kind, **want):
        """Scroll until the control can be touched, and wait until it stands still."""
        last, still = None, 0
        for _ in range(200):
            r, s = self.find(kind, **want), self.find("control", id="scroll")
            if not r or not s:
                time.sleep(0.05)
                continue
            top, high = int(s["y"]), int(s["h"])
            middle = int(r["y"]) + int(r["h"]) / 2
            still = still + 1 if (r["x"], r["y"], r["w"], r["h"]) == last else 0
            last = (r["x"], r["y"], r["w"], r["h"])
            if still < 5:
                time.sleep(0.05)
                continue
            if top + 24 <= middle <= top + high - 24:
                return r
            by = max(-high * 0.6, min(high * 0.6, top + high / 2 - middle))
            x = int(s["x"]) + int(s["w"]) - 4  # beside the controls, so that a slider is not moved
            y = top + high * (0.8 if by < 0 else 0.2)
            by = max(20, abs(by) / 2.1) * (1 if by > 0 else -1)  # it runs on about as far again (R-SDK-7)
            self.ui.send(f"swipe {x} {y:.0f} {x} {y + by:.0f} 350")
            still = 0
            time.sleep(0.6)
        raise SystemExit(f"FAIL: no {kind} {want} to touch\n" + open(self.tracefile).read())

    def pick(self, row, value=""):
        assert not value.startswith(("video", "alsa")), "a test never opens a real camera or microphone"
        self.press(self.reach("part", id=row, value=value))

    def button(self, take, what):
        self.press(self.reach("button", take=take, id=what))

    def control(self, name):
        self.until("the control " + name, lambda: (self.find("control", id=name) or {}).get("enabled") == "true")
        self.press(self.find("control", id=name))

    def held(self):
        self.until("the held jobs", lambda: self.find("held", id="held"))
        self.press(self.find("held", id="held"))

    def screen(self, key):
        return (self.find("screen") or {}).get(key, "")

    def alpha(self, name):
        return float((self.find("seen", id=name) or {"alpha": -1})["alpha"])

    def mode(self, name):
        self.control(name)
        self.until("the mode " + name, lambda: self.screen("mode") == name)

    def bare(self):
        """A tap on the picture where no control and no sheet is."""
        self.tap(self.width - 240, self.height // 2)

    def sheet(self, name):
        """Open one of look, monitor, settings, gallery; `none` closes the one that is open."""
        if self.screen("sheet") == name:
            return
        if self.screen("sheet") != "none":
            self.bare()
            self.until("the sheet closes", lambda: self.screen("sheet") == "none" and self.alpha("look") == 1.0)
        if name != "none":
            self.control(name)
            self.until("the sheet " + name, lambda: self.screen("sheet") == name and self.find("control", id="scroll"))
        time.sleep(0.5)

    def picture(self):
        """The live picture's place on the screen, once it shows."""
        self.until("a live picture", lambda: float((self.find("picture") or {"frames": 0})["frames"]) > 3)
        r = self.find("picture")
        return {k: float(r[k]) for k in ("x", "y", "w", "h", "frames", "tally")}

    def words(self):
        r = self.find("control", id="strip")
        return r["value"] if r else ""

    def value(self, key):
        return self.video.send("get " + key).split("\n")[0].partition("=")[2].strip('"')

    def takes(self):
        return [dict(record("x " + l.split(" ", 1)[1])) for l in self.video.send("state --full").split("\n") if l.startswith("takes ")]

    def event(self, start, seconds=30):
        """Wait for an event of the service that begins like this."""
        end = time.time() + seconds
        while time.time() < end:
            for e in self.video.events:
                if e.startswith(start):
                    return e
            self.video.send("get recording")
            time.sleep(0.05)
        raise SystemExit(f"FAIL: no event {start}\n" + "\n".join(self.video.events[-15:]))
