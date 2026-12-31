#!/usr/bin/env python3
"""synos.camera, live and headless: the real app on the real shell with the real synos-video on its test pattern. A
finger works the app; the SERVICE and the DISK are asked whether it happened. No camera and no microphone is opened.

  live.py <build>/apps/synos
"""
import os, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
from cam import Cam, pixel

r = Cam(sys.argv[1], "800x480", frames="320x180", rate=30)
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

    # 2. The picture is the test pattern, unstretched, and it covers the 5 inch screen (R-CAM-3, R-CAM-24).
    WIDE, HIGH = 800, 480
    p = r.picture()
    time.sleep(0.8)  # the veil has gone
    expect("the picture keeps its proportions", abs(p["w"] / p["h"] - 16 / 9) < 0.01, p)
    expect("and covers the screen", p["x"] <= 0 and p["y"] <= 0 and p["x"] + p["w"] >= WIDE and p["y"] + p["h"] >= HIGH and p["h"] <= HIGH + 1, p)
    r.shot(pic)
    bar = lambda i: pixel(pic, min(WIDE - 1, max(0, int(p["x"] + p["w"] * (i + 0.5) / 8))), int(p["y"] + p["h"] * 0.19))
    got = [tuple(int(c > 128) for c in bar(i)) for i in range(7)]  # over the eighth, black, stand the modes
    want = [(1, 1, 1), (1, 1, 0), (0, 1, 1), (0, 1, 0), (1, 0, 1), (1, 0, 0), (0, 0, 1)]
    expect("the bars, in order", got == want, got)

    # 2b. A tap on the picture hides the controls, another brings them back; the large button stays (R-CAM-25).
    hidden = ("look", "monitor", "settings", "fit", "photo", "gallery", "source", "room")
    r.bare()
    r.until("the controls go", lambda: all(r.alpha(n) == 0.0 for n in hidden))
    expect("the button stays", r.alpha("record") == 1.0 and r.find("control", id="record")["enabled"] == "true")
    r.bare()
    r.until("the controls come back", lambda: all(r.alpha(n) == 1.0 for n in hidden))
    # A tap with a sheet open closes the sheet and hides nothing (R-CAM-26); Back closes it too.
    r.sheet("monitor")
    r.bare()
    r.until("the sheet closes", lambda: r.screen("sheet") == "none")
    expect("and nothing is hidden", r.screen("clean") == "false")
    r.sheet("look")
    ui.send("nav back")
    r.until("Back closes the sheet", lambda: r.screen("sheet") == "none")
    expect("and the app stays", r.page() == "live")
    # Raw shows the whole frame; leaving it brings back what there was; a choice in Raw is Raw's (R-CAM-24).
    r.mode("raw")
    r.until("the whole frame", lambda: float(r.find("picture")["whole"]) == 1.0)
    p = r.picture()
    expect("all of it is on the screen", p["x"] >= 0 and p["y"] >= 0 and p["w"] == WIDE and abs(p["h"] - 450) <= 1, p)
    r.control("fit")
    r.until("filled by hand", lambda: r.screen("fit") == "fill")
    r.mode("video")
    r.mode("raw")
    r.until("Raw begins whole again", lambda: r.screen("fit") == "whole")
    r.mode("video")
    r.until("and Video still fills", lambda: float(r.find("picture")["whole"]) == 0.0)

    # 3. It draws once for each picture of the source, not for each of the screen (R-CAM-4).
    time.sleep(3)
    r.until("a whole count", lambda: float((r.find("cost") or {"frames": 0})["frames"]) > 40)
    c = r.find("cost")
    share = float(c["frames"]) / (float(c["frames"]) + float(c["skipped"]))
    expect("only new pictures are drawn", share < 0.75, c)

    # 4. A photo is a file.
    r.mode("photo")
    r.control("record")
    photo = r.event("take.saved").split("take=")[1].split(" ")[0]
    expect("the photo is on the disk", any(f.endswith(".png") for f in files(photo)), files(photo))

    # 5. A short raw take: the copy is compared with the raw, and only then the raw goes.
    # It is started and stopped with the controls hidden (R-CAM-25).
    r.mode("raw")
    r.until("the service is in raw", lambda: r.value("mode") == "raw")
    r.until("the page is ready", lambda: r.screen("fit") == "whole" and r.alpha("look") == 1.0)
    r.bare()
    r.until("the controls go", lambda: r.alpha("look") == 0.0)
    r.video.events.clear()
    r.control("record")
    r.event("recording.started")
    r.until("the red frame", lambda: float(r.find("picture")["tally"]) == 1.0)
    r.shot(pic)
    edges = [pixel(pic, *at) for at in ((WIDE // 2, 1), (WIDE // 2, HIGH - 2), (1, HIGH // 2), (WIDE - 2, HIGH // 2))]
    expect("red on all four sides", all(c[0] > 180 and c[1] < 120 and c[2] < 120 for c in edges), edges)
    expect("the button stops", r.find("control", id="record")["value"] == "Stop recording")
    r.until("the time and the timecode are seen", lambda: r.alpha("take") == 1.0 and len(r.find("control", id="take")["value"].split()) == 2)
    expect("the rest is hidden", r.alpha("room") == 0.0 and r.alpha("marker") == 0.0)
    r.bare()
    r.control("marker")
    marker = r.event("marker.added")
    r.until("the page says it, not a toast", lambda: r.words().startswith("Marker at "))
    ui.events.clear()
    r.tap(int(r.find("control", id="photo")["x"]) + 30, int(r.find("control", id="photo")["y"]) + 28)
    time.sleep(0.6)
    expect("the modes are locked, and still a control", r.screen("mode") == "raw" and r.screen("clean") == "false")
    r.sheet("settings")
    expect("a locked row says why", r.find("row", id="size")["enabled"] == "false")
    r.sheet("none")
    r.bare()
    r.until("hidden again", lambda: r.alpha("look") == 0.0)
    r.control("record")
    raw = r.event("take.saved").split("take=")[1].split(" ")[0]
    expect("the copy is the same as the raw", "ok=true" in r.event("job.verified"))
    r.event("variant.removed")
    r.until("the raw is gone, the copy is there", lambda: [f for f in files(raw) if f.upper().endswith("MAGICYUV.MKV")] and not any(f.endswith(".arh") or "RAW" in f.upper() for f in files(raw)))
    expect("the marker is in the take", "marker" in v.send("take show " + raw))
    expect("no question came up in the take", not any(e.startswith("dialog.opened") for e in ui.events), ui.events)

    # 6. The gallery says it: this version, compared, and no raw (R-CAM-12). The picture stays live behind it.
    r.bare()
    r.sheet("gallery")
    r.until("the gallery shows the checked copy", lambda: "MagicYUV" in (r.find("take", take=raw) or {"value": ""})["value"] and "checked" in r.find("take", take=raw)["value"])
    expect("and no raw", "RAW" not in r.find("take", take=raw)["value"], r.find("take", take=raw))
    n = r.picture()["frames"]
    r.until("the picture goes on behind the sheet", lambda: r.picture()["frames"] > n + 10)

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

    # 8b. A take is played from its little picture (R-CAM-29…33): the recorded pictures, on the screen and in the service.
    def number():
        """What is burned into the picture on show, as the service reads it from its own page."""
        return int(r.value("play_frame"))
    def player(key):
        return r.find("player").get(key)
    r.press(r.reach("thumb", take=raw))
    r.until("the player", lambda: player("on") == "true" and player("take") == raw)
    r.until("it runs to its end", lambda: player("state") == "ended", 15)
    last = int(player("frames")) - 1
    r.until("the last picture is on show", lambda: int(player("frame")) == last == number())
    expect("nothing of the live page", all(r.find("control", id=n)["enabled"] == "false" for n in ("record", "look", "gallery", "photo")))
    r.until("the whole frame", lambda: float(r.find("picture")["whole"]) == 1.0)
    r.control("stepback")
    r.until("one back", lambda: int(player("frame")) == last - 1 and player("state") == "paused")
    t, bar = r.find("track"), r.find("control", id="bar")
    y = int(bar["y"]) + 28
    ui.send(f"swipe {int(t['x']) + int(t['w']) * 0.9:.0f} {y} {int(t['x']) + int(t['w']) * 0.5:.0f} {y} 400")
    r.until("the finger's place", lambda: abs(int(player("frame")) - last / 2) <= 2)
    r.until("and the service's", lambda: number() == int(player("frame")))
    r.control("play")
    r.until("it runs", lambda: int(player("frame")) > last / 2 + 5)
    r.bare()
    r.until("the player's controls go too", lambda: r.alpha("play") == 0.0 and r.alpha("back") == 0.0)
    r.bare()
    r.until("and come", lambda: r.alpha("back") == 1.0)
    # another version, at the same place
    r.control("version")
    r.until("which one", lambda: asked("version"))
    ui.send("dialog answer {} 2".format(asked("version")[-1].split("id=")[1].split(" ")[0]))
    r.until("the coded one", lambda: "H.264" in player("version") and r.value("play_variant").startswith("h264"))
    r.until("it is there", lambda: r.value("play_state") in ("playing", "paused", "ended"))
    ui.send("nav back")
    r.until("back in the gallery", lambda: player("on") == "false" and r.screen("sheet") == "gallery" and r.find("control", id="scroll"))
    r.until("the source is live again", lambda: r.value("signal") == "true" and r.value("play_state") == "off")
    # a photo is only shown; leaving the app does not leave it playing
    r.press(r.reach("thumb", take=photo))
    r.until("the photo", lambda: player("take") == photo and player("state") == "paused")
    expect("with no bar", r.find("control", id="bar")["enabled"] == "false")
    ui.send("nav home")
    r.until("the player ends when nobody looks", lambda: r.value("play_state") == "off", 20)
    ui.send("app launch synos.camera")
    r.until("the gallery is there again", lambda: r.screen("sheet") == "gallery" and player("on") == "false" and r.find("control", id="scroll"))
    if r.find("button", take=photo, id="rename") is None:
        r.press(r.reach("take", take=photo))

    # 9. Rename, by the shell's own text field.
    r.button(photo, "rename")
    r.until("the text question", lambda: asked("rename"))
    ui.send("dialog answer {} cancel".format(asked("rename")[-1].split("id=")[1].split(" ")[0]))
    expect("cancel renames nothing", os.path.isdir(f"{r.store}/{photo}"))

    # 10. The Settings sheet changes the service.
    r.sheet("settings")
    r.pick("lossless", "ffv1")
    r.until("lossless is FFV1", lambda: r.value("lossless") == "ffv1")
    r.until("the page shows the answer", lambda: r.find("row", id="lossless")["value"] == "ffv1")
    r.sheet("none")

    # 10b. Behind another app nobody looks: the source closes (R-CAM-4), and comes back with the app.
    ui.send("nav home")
    r.until("the source closes when nobody looks", lambda: r.value("capturing") == "false", 20)
    ui.send("app launch synos.camera")
    r.until("the source runs again", lambda: r.value("capturing") == "true")

    # 11. The service ends in the middle, and comes back with everything.
    r.stop("video")
    r.until("the calm page", lambda: r.page() == "absent")
    r.video_on()
    r.until("it fills again", lambda: r.page() == "live")
    print("ok")
finally:
    r.close()
