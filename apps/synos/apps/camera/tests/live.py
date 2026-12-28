#!/usr/bin/env python3
"""synos.camera, live and headless: the real app on the real shell with the real synos-video on its test pattern. A
finger works the app; the SERVICE and the DISK are asked whether it happened. No camera and no microphone is opened.

  live.py <build>/apps/synos
"""
import os, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
from cam import Cam, pixel

r = Cam(sys.argv[1], frames="320x180", rate=30)
pic = r.run + "/p.png"


def expect(what, ok, more=""):
    if not ok:
        raise SystemExit(f"FAIL: {what} {more}")


def files(take):
    return sorted(os.listdir(f"{r.store}/{take}"))


try:
    # 1. The service is not there: a calm page, and it fills by itself (R-CAM-15).
    ui = r.camera()
    r.until("the page says so", lambda: r.page() == "absent")
    v = r.video_on()
    r.until("the page fills untouched", lambda: r.page() == "live")

    # 2. The picture is the test pattern, whole and unstretched (R-CAM-3).
    p = r.picture()
    time.sleep(0.8)  # the veil has gone
    expect("the picture keeps its proportions", abs(p["w"] / p["h"] - 16 / 9) < 0.01, p)
    r.shot(pic)
    bar = lambda i: pixel(pic, int(p["x"] + p["w"] * (i + 0.5) / 8), int(p["y"] + p["h"] * 0.25))
    got = [tuple(int(c > 128) for c in bar(i)) for i in range(8)]
    want = [(1, 1, 1), (1, 1, 0), (0, 1, 1), (0, 1, 0), (1, 0, 1), (1, 0, 0), (0, 0, 1), (0, 0, 0)]
    expect("eight bars, in order", got == want, got)

    # 3. It draws once for each picture of the source, not for each of the screen (R-CAM-4).
    time.sleep(3)
    r.until("a whole count", lambda: float((r.find("cost") or {"frames": 0})["frames"]) > 40)
    c = r.find("cost")
    share = float(c["frames"]) / (float(c["frames"]) + float(c["skipped"]))
    expect("only new pictures are drawn", share < 0.75, c)

    # 4. A photo is a file.
    r.mode(0)
    r.control("record")
    photo = r.event("take.saved").split("take=")[1].split(" ")[0]
    expect("the photo is on the disk", any(f.endswith(".png") for f in files(photo)), files(photo))

    # 5. A short raw take: the copy is compared with the raw, and only then the raw goes.
    r.mode(2)
    r.until("the service is in raw", lambda: r.value("mode") == "raw")
    r.video.events.clear()
    r.control("record")
    r.event("recording.started")
    r.until("the red frame", lambda: float(r.find("picture")["tally"]) == 1.0)
    expect("the button stops", r.find("control", id="record")["value"] == "Stop recording")
    r.control("marker")
    marker = r.event("marker.added")
    r.until("the page says it, not a toast", lambda: r.words().startswith("Marker at "))
    ui.events.clear()
    time.sleep(0.6)
    r.control("record")
    raw = r.event("take.saved").split("take=")[1].split(" ")[0]
    expect("the copy is the same as the raw", "ok=true" in r.event("job.verified"))
    r.event("variant.removed")
    r.until("the raw is gone, the copy is there", lambda: [f for f in files(raw) if f.upper().endswith("MAGICYUV.MKV")] and not any(f.endswith(".arh") or "RAW" in f.upper() for f in files(raw)))
    expect("the marker is in the take", "marker" in v.send("take show " + raw))
    expect("no question came up in the take", not any(e.startswith("dialog.opened") for e in ui.events), ui.events)

    # 6. The gallery says it: this version, compared, and no raw (R-CAM-12). In there the source rests (R-CAM-4).
    r.tab(1)
    r.until("the gallery shows the checked copy", lambda: "MagicYUV" in (r.find("take", take=raw) or {"value": ""})["value"] and "checked" in r.find("take", take=raw)["value"])
    expect("and no raw", "RAW" not in r.find("take", take=raw)["value"], r.find("take", take=raw))
    r.until("the source closes when nobody looks", lambda: r.value("capturing") == "false", 20)

    # 7. A version is made from the gallery, and the page hears that it is ready.
    r.press(r.reach("take", take=raw))
    r.button(raw, "convert")
    r.until("the question", lambda: any(e.startswith("dialog.opened") and "name=convert" in e for e in ui.events))
    number = [e for e in ui.events if e.startswith("dialog.opened")][-1].split("id=")[1].split(" ")[0]
    ui.send(f"dialog answer {number} 1")
    r.until("the new version stands there", lambda: "H.264" in r.find("take", take=raw)["value"], 30)

    # 8. A refusal, in the service's own words (R-CAM-11): the photo's raw has no checked copy.
    asked = lambda name: [e for e in ui.events if e.startswith("dialog.opened") and "name=" + name in e]
    r.press(r.reach("take", take=photo))
    r.button(photo, "remove")
    r.until("which one", lambda: asked("remove "))
    ui.send("dialog answer {} 3".format(asked("remove ")[-1].split("id=")[1].split(" ")[0]))
    r.until("sure?", lambda: asked("removing"))
    expect("nothing is gone before the answer", any(f.endswith(".png") for f in files(photo)))
    before = files(photo)
    ui.send("dialog answer {} ok".format(asked("removing")[-1].split("id=")[1].split(" ")[0]))
    r.until("the service's words", lambda: r.words() == "variant: the raw has no checked lossless copy; add --force to remove it all the same")
    expect("nothing was removed", files(photo) == before)

    # 9. Rename, by the shell's own text field.
    r.button(photo, "rename")
    r.until("the text question", lambda: asked("rename"))
    ui.send("dialog answer {} cancel".format(asked("rename")[-1].split("id=")[1].split(" ")[0]))
    expect("cancel renames nothing", os.path.isdir(f"{r.store}/{photo}"))

    # 10. Back in Live the picture comes back, and the Settings tab changes the service.
    r.tab(0)
    r.until("the source runs again", lambda: r.value("capturing") == "true")
    r.pick("lossless", "ffv1")
    r.until("lossless is FFV1", lambda: r.value("lossless") == "ffv1")
    r.until("the page shows the answer", lambda: r.find("row", id="lossless")["value"] == "ffv1")

    # 11. The service ends in the middle, and comes back with everything.
    r.stop("video")
    r.until("the calm page", lambda: r.page() == "absent")
    r.video_on()
    r.until("it fills again", lambda: r.page() == "live")
    print("ok")
finally:
    r.close()
