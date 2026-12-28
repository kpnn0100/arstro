#!/usr/bin/env python3
"""synos.patchbay, live and headless: the real app on the real shell beside the real synos-audio, synos-control
and synos-clock on their fake back ends. A finger makes the changes; the SERVICE is asked whether they happened.

  live.py <build>/apps/synos
"""
import os, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)) + "/../shared")
sys.dont_write_bytecode = True
from rig import Rig, pixel

r = Rig(sys.argv[1])
pic = r.run + "/p.png"

# 1280x800: names end at 256, five columns of 196.8 and a gap of 4; the first row begins at 212.
col = lambda i: round(256 + i * 200.8 + 98)
row = lambda i: 238 + i * 56


def orange(x, y):
    p = pixel(r.shot(pic), x, y)
    return p[0] > 180 and p[2] < 110


def expect(what, ok):
    if not ok:
        raise SystemExit("FAIL: " + what)


try:
    # 1. Nobody is there: a calm page, and it fills by itself.
    ui = r.shell("synos.patchbay")
    time.sleep(1)
    empty = pixel(r.shot(pic), col(0) - 60, row(0))
    audio = r.service("audio")
    audio.send("watch")
    r.until("the page fills when synos-audio starts, untouched", lambda: pixel(r.shot(pic), col(0) - 60, row(0)) != empty)

    # 2. A tap makes a connection in the service, and the square lights from the service's answer.
    expect("nothing is connected yet", audio.send("get links") == "ok")
    r.tap(col(2), row(2))                                  # synth -> fx
    r.until("the service has both channels", lambda: audio.send("get links").count("from=synth:output_") == 2)
    r.until("and the square is lit", lambda: orange(col(2), row(2)))

    # 3. fx -> verb, then verb -> fx: a loop. The service's own words, and no connection.
    r.tap(col(3), row(3))
    r.until("fx -> verb", lambda: "from=fx:output_FL to=verb:input_FL" in audio.send("get links"))
    r.tap(col(2), row(4))
    r.until("the loop is named in a toast", lambda: any("toast.shown" in e and "that would make a loop: verb -> fx -> verb" in e for e in ui.events))
    expect("and was not made", "from=verb" not in audio.send("get links"))
    # The diagonal of the crossed-out square, a quarter in from its corner; an empty one has nothing there.
    crossed = lambda c, i: max(sum(pixel(pic, col(c) - 49, row(i) - 13 + d)) for d in (-1, 0, 1))
    r.until("the square is crossed out", lambda: r.shot(pic) and crossed(2, 4) > crossed(1, 4) + 60)

    # 4. Somebody else disconnects: the square goes dark without a touch, and the mark with its reason.
    audio.send("unlink synth fx")
    r.until("a change made elsewhere arrives", lambda: not orange(col(2), row(2)))
    r.until("the mark is gone", lambda: r.shot(pic) and crossed(2, 4) < crossed(1, 4) + 30)

    # 5. A tap on a connection takes it away.
    r.tap(col(3), row(3))
    r.until("fx -> verb is gone", lambda: audio.send("get links") == "ok")

    # 6. A node opens; one channel alone.
    r.tap(100, row(2))                                     # synth: Left and Right appear under it
    time.sleep(1)
    r.tap(col(0), row(3))
    r.until("left alone", lambda: audio.send("get links").count("from=synth:output_FL") == 2)
    expect("not right", "synth:output_FR" not in audio.send("get links"))

    # 7. Save.
    r.tap(1112, 60)
    r.until("the routes are remembered", lambda: audio.send("get routes").count("status=connected") == 2)

    # 8. MIDI: a tab, a route, a loop, the clock.
    control = r.service("control")
    r.service("clock")
    for d in ("Keys both", "Synth both"):
        control.send("fake plug " + d)
    r.tap(181, 116)
    time.sleep(1.5)
    r.tap(col(1), row(0))                                  # three columns of 200: near enough to these places
    r.until("a MIDI route", lambda: "from=Keys to=Synth active=true" in control.send("get routes"))
    r.tap(col(0), row(1))
    r.until("a MIDI loop is refused by name", lambda: any("toast.shown" in e and "Synth -> Keys -> Synth" in e for e in ui.events))
    r.tap(col(1), row(2))
    r.until("the clock goes out", lambda: control.send("get clock_out") == "clock_out=Synth\nok")

    # 9. A service that ends leaves a calm page and an app that lives.
    r.stop("control")
    time.sleep(1.5)
    p = r.shot(pic)
    expect("the matrix is gone", pixel(p, col(1), row(0)) == pixel(p, 40, 700))
    expect("the app runs on", "state=running" in ui.send("state"))
    print("ok: patchbay live")
finally:
    r.close()
