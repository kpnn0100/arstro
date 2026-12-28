#!/usr/bin/env python3
"""synos.monitor, live and headless: the real app on the real shell beside the real synos-guard (on a made-up
machine whose processor this test moves) and synos-clock, with a stand-in for synos-audio that has a drop-out.

  live.py <build>/apps/synos
"""
import os, sys, time

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE + "/../../patchbay/shared")
from rig import Rig, StandIn, busy, pixel

r = Rig(sys.argv[1])
pic = r.run + "/p.png"


def expect(what, ok):
    if not ok:
        raise SystemExit("FAIL: " + what)


def seen(where, test):
    return lambda: test(pixel(r.shot(pic), *where))


blue = lambda p: p[2] > 200 and p[0] < 120
red = lambda p: p[0] > 180 and p[1] < 110
bar0 = (695, 480)                                          # the foot of core 0's bar at 1280x800
try:
    # 1. Nobody is there: calm cards.
    ui = r.shell("synos.monitor")
    time.sleep(1)
    expect("no bar without a guard", not blue(pixel(r.shot(pic), *bar0)))

    # 2. The guard comes; core 0 is half busy, and the bar rises by itself.
    guard = r.service("guard")
    expect("faster samples", guard.send("set sample_ms=250 stats_ms=250") == "ok")
    before = guard.send("get speed") + guard.send("get live")
    step = [0]
    def turn():
        step[0] += 1
        busy(r.run + "/tree", step[0], [[0.5] * 400] + [[0.02] * 400] * 7)
    def filled():
        turn()
        return seen(bar0, blue)()
    r.until("core 0's bar shows what the guard reports", filled)
    high = lambda x: blue(pixel(pic, x, 460))
    expect("and only core 0's is half full", high(695) and not high(768))

    # 3. A drop-out: a mark at the right end of its line of time.
    lines = open(HERE + "/dumps/audio.txt").read().splitlines()
    audio = StandIn(r.run + "/r/audio.sock", lines)
    r.until("the app listens to synos-audio", lambda: len(audio.watchers) >= 1 and "state --full" in audio.asked)
    mark = lambda: any(red(pixel(pic, x, 172)) for x in range(1236, 1246))
    r.shot(pic)
    expect("no mark yet", not mark())
    # the shell listens too; only the app draws this card
    audio.lines = [("xruns=2" if l.startswith("xruns=") else l) for l in lines]
    audio.say("xrun node=fx driver=alsa_output.scarlett count=2 total=2")
    r.until("the drop-out is on the page", lambda: r.shot(pic) and mark())

    # 4. The button measures, in the guard: its state holds the result, and Monitor asked for it once.
    guard.send("watch")
    expect("nothing was measured", "jitter min_us" not in guard.send("state --full"))
    ui.send("swipe 640 700 640 100 700")
    time.sleep(2.5)
    r.shot(pic)
    grey = lambda x, y: 38 < sum(pixel(pic, x, y)) / 3 < 60 and max(pixel(pic, x, y)) - min(pixel(pic, x, y)) < 8
    # The button is a pill at the right; its row is found, because how far a swipe goes on is the kit's.
    rows = [y for y in range(100, 780, 8) if grey(1160, y) and grey(1230, y)]
    expect("the Measure button is on the page: %s" % rows, rows)
    r.tap(1192, rows[len(rows[:6]) // 2])
    r.until("the guard measures", lambda: "measuring=true" in guard.send("get measuring"))
    r.until("and has a result", lambda: guard.send("ping") and any(e.startswith("jitter.done") for e in guard.events), 20)
    expect("measured once", sum(e.startswith("jitter.done") for e in guard.events) == 1)

    # 5. It read, and changed nothing (R-MON-10).
    expect("the machine is as it was", guard.send("get speed") + guard.send("get live") == before)
    expect("synos-audio was only asked",
           not [a for a in audio.asked if a.split()[0] not in ("watch", "state", "get", "ping", "hello", "api", "help")])

    # 6. The guard ends: the app lives and goes calm.
    r.stop("guard")
    ui.send("swipe 640 200 640 780 400")
    ui.send("swipe 640 200 640 780 400")
    r.until("the bars are gone", seen(bar0, lambda p: not blue(p)))
    expect("the app runs on", "state=running" in ui.send("state"))
    print("ok: monitor live")
finally:
    r.close()
