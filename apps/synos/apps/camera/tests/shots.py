#!/usr/bin/env python3
"""Every state of the Camera app as a PNG, for a person to look at. The test pattern only.

  shots.py <build>/apps/synos <folder> [1280x800 1024x600 800x480]
"""
import os, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
from cam import Cam

build, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
for size in sys.argv[3:] or ["1280x800", "1024x600", "800x480"]:
    r = Cam(build, size)
    n = [0]

    def shot(name, rest=0.8):
        time.sleep(rest)
        n[0] += 1
        r.shot(f"{out}/{size}-{n[0]:02d}-{name}.png")

    try:
        ui = r.camera()
        shot("service-absent", 1.5)
        v = r.video_on()
        r.picture()
        r.tab(1)
        shot("gallery-empty")
        r.tab(0)
        r.picture()
        shot("video-settings", 1.5)
        r.mode(0)
        shot("photo-settings", 1.2)
        r.control("record")
        r.event("take.saved")
        shot("photo-saved", 0.4)
        r.mode(2)
        shot("raw-settings", 3.5)
        r.reach("row", id="lossless_when")
        shot("raw-lossless")
        r.pick("audio", "test")
        v.send("set scene=12A shot=3")
        r.control("record")
        r.event("recording.started")
        shot("recording-raw", 2.2)
        r.control("marker")
        shot("recording-marker", 0.5)
        time.sleep(1.5)
        r.control("record")
        r.event("job.verified")
        r.panel(1)
        with open(r.run + "/Warm evening.cube", "w") as f:
            f.write("LUT_3D_SIZE 2\n" + "".join(f"{min(1, a * 1.0 + 0.1)} {b * 0.9} {c * 0.7}\n" for c in (0, 1) for b in (0, 1) for a in (0, 1)))
        lut = v.send(f'lut add "{r.run}/Warm evening.cube"')
        print(lut)
        r.panel(2)
        r.panel(1)
        shot("look")
        r.pick("lut", "cube:Warm evening")
        r.reach("row", id="reset")
        shot("look-lut", 1.2)
        r.press(r.reach("row", id="reset"))
        r.panel(2)
        shot("monitor")
        r.pick("guide", "2.39")
        for own in ("safe", "grid"):
            r.press(r.reach("row", id=own))
        r.pick("overlay", "false_color")
        for own in ("histogram", "waveform", "sound"):
            r.press(r.reach("row", id=own))
        shot("monitor-false-colour", 1.5)
        r.pick("overlay", "zebra")
        shot("monitor-zebra", 1.5)
        r.pick("overlay", "off")
        r.mode(1)
        time.sleep(0.5)
        r.control("record")
        time.sleep(2.0)
        r.control("record")
        time.sleep(1.5)
        r.tab(1)
        shot("gallery", 1.5)
        names = [t["name"] for t in r.takes()]
        raw = next(t["name"] for t in r.takes() if "_T01_" in t["name"])
        r.press(r.reach("take", take=raw))
        shot("gallery-open", 1.0)
        r.button(raw, "convert")
        shot("convert-question", 1.0)
        ui.send("nav back")
        time.sleep(0.5)
        r.button(raw, "rename")
        shot("rename-keyboard", 1.5)
        while "dialog.closed" not in " ".join(ui.events[-3:]):   # the first Back puts the keyboard away
            ui.send("nav back")
            time.sleep(0.5)
        r.button(raw, "remove")
        shot("remove-question", 1.0)
        ui.send("nav back")
        time.sleep(0.5)
        r.press(r.reach("take", take=raw))
        # Large frames, so that a job takes a while.
        v.send("set size=1920x1080 rate=25 audio=off scene= shot=")
        v.send("record start mode=raw")
        time.sleep(3)
        v.send("record stop")
        v.events.clear()
        r.event("job.done")
        big = r.takes()[-1]["name"]
        r.press(r.reach("take", take=big))
        v.send("jobs hold true")
        v.send(f"take convert {big} to=h265")
        r.until("the held job", lambda: r.find("job", take=big))
        shot("gallery-job-held", 1.0)
        v.events.clear()
        r.control("held")
        r.event("job.progress")
        shot("gallery-job-running", 0.3)
        v.send("jobs hold true")
        v.send(f"take convert {big} to=h264 height=540")
        for f in os.listdir(f"{r.store}/{big}"):
            if "MAGICYUV" in f.upper():
                os.rename(f"{r.store}/{big}/{f}", r.run + "/away")
        v.send("jobs hold false")
        r.event("job.retry", 60)
        shot("gallery-job-retry", 1.0)
        photo = next(t["name"] for t in r.takes() if t["kind"] == "photo")
        r.press(r.reach("take", take=photo))
        r.button(photo, "remove")
        for name, answer in (("remove ", "3"), ("removing", "ok")):
            is_it = lambda: [e for e in ui.events if e.startswith("dialog.opened") and "name=" + name in e and photo in e + photo]
            r.until("the question " + name, is_it)
            time.sleep(0.3)
            ui.send("dialog answer {} {}".format(is_it()[-1].split("id=")[1].split(" ")[0], answer))
        r.until("the refusal", r.words)
        shot("refused", 0.8)
        print(size, r.find("cost"))
        open(f"{out}/{size}-trace.txt", "w").write(open(r.tracefile).read())
    except BaseException:
        shot("FAILED", 0)
        print(open(r.tracefile).read()[:3000], r.words())
        raise
    finally:
        r.close()
