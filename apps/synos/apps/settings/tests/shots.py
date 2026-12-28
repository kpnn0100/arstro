#!/usr/bin/env python3
"""Every page of Settings as pictures, in the sizes of the design, with the services and without.

  shots.py <build>/apps/synos <out-dir> [WxH ...]

A page longer than the screen gets a second picture, name-2.png, and so on. No display is needed."""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stand import Stand

programs, out, *sizes = sys.argv[1:]
os.makedirs(out, exist_ok=True)
pages = "audio video live midi display network storage apps agent system".split()
for size in sizes or ["1280x800", "1024x600", "800x480"]:
    for mode in ("on", "off"):
        s = Stand(programs, f"{out}/.work", size)
        try:
            if mode == "on":
                for name in ("audio", "clock", "control", "guard", "video"):
                    s.service(name)
                s.say("control", 'route add "Launchkey 49" "Model D"')
                s.say("guard", "check")
                os.makedirs(s.work + "/state/synos/agent")
                with open(s.work + "/state/synos/agent/agent.log", "w") as f:
                    f.write('2026-12-28T13:05:09+0700 agent.command service=audio line="set quantum=128" result=ok\n'
                            '2026-12-28T13:05:10+0700 agent.refused service=clock line=play result="live mode is on: an agent may read, not change"\n')
            s.shell()
            h = int(size.split("x")[1])
            for page in pages:
                s.open(page)
                time.sleep(1.2 if mode == "on" else 0.5)
                for n in range(1, 9):
                    s.settle()
                    s.say("shell", f"shot {out}/{size}-{mode}-{page}{'' if n == 1 else '-%d' % n}.png")
                    time.sleep(0.15)
                    rows = s.screen()[1].values()
                    if max(float(r["y"]) + float(r["h"]) for r in rows) < h - 20:
                        break
                    w = int(size.split("x")[0])
                    s.say("shell", f"swipe {w * 0.97:.0f} {h * 0.85:.0f} {w * 0.97:.0f} {h * 0.25:.0f} 500")
                    time.sleep(0.8)
        finally:
            s.end()
