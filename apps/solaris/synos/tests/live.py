#!/usr/bin/env python3
"""solaris-synos — the real app in the real shell, with no screen and no sound server (R-SYNOS). Fingers go through
the shell; what is on the screen, and where, is read from the app's own trace; the song from its control socket.

  live.py <build>/apps/synos <bundle> <work-dir> [--shots <dir> [WxH]]"""
import os, re, shutil, socket, sys, time
here = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, here + "/../../../synos/apps/settings/tests")
from stand import Stand

shots = sys.argv[5] if "--shots" in sys.argv else None
s = Stand(sys.argv[1], sys.argv[3], sys.argv[6] if len(sys.argv) > 6 else "1920x1080")
trace, control = s.work + "/solaris.txt", s.run + "/song.sock"
s.env.update(SOLARIS_SYNOS_TRACE=trace, SOLARIS_SYNOS_CONTROL=control, PULSE_SERVER="unix:" + s.run + "/none", LANG="C.UTF-8")
s.env.pop("LANGUAGE", None)
s.env["PATH"] = "/usr/local/bin:/usr/bin:/bin"  # what a session started at boot has
os.makedirs(s.work + "/.local/bin")
with open(s.work + "/.local/bin/claude", "w") as f:
    f.write("#!/bin/sh\necho \"$@\" > '" + s.work + "/agent.args'\nexec sleep 60\n")
os.chmod(s.work + "/.local/bin/claude", 0o755)
shutil.copytree(sys.argv[2], s.work + "/apps/arstro.solaris")


def text():
    try:
        return open(trace, encoding="utf-8").read()
    except FileNotFoundError:
        return ""


def fail(what):
    raise SystemExit(f"FAIL: {what}\n{text()}\n--- shell ---\n" + open(s.work + "/shell.out").read()[-2000:])


def until(what, test, secs=8):
    end = time.time() + secs
    while time.time() < end:
        v = test()
        if v:
            return v
        time.sleep(0.02)
    fail(what)


def shot(name):
    if shots:
        time.sleep(0.8)
        os.makedirs(shots, exist_ok=True)
        s.say("shell", f"shot {shots}/{s.size}-{name}.png")
        time.sleep(0.3)


class Song:
    """`solaris --control`'s channel: what one line printed, or the refusal."""
    def __init__(self):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.settimeout(15)
        self.s.connect(control)
        self.f = self.s.makefile("r", encoding="utf-8")

    def send(self, line):
        self.s.sendall((line + "\n").encode())
        out = []
        for l in self.f:
            if l.startswith("[out] "):
                out.append(l[6:].rstrip("\n"))
            if l.startswith("[ok]"):
                return "\n".join(out)
            if l.startswith("[refused]"):
                fail(line + ": " + l)


say = lambda line: s.say("shell", line)
has = lambda line: lambda: re.search("^" + line + "$", text(), re.M)


def where(key):
    m = re.search(r"^at (-?\d+) (-?\d+) " + key + r" \|", text(), re.M)
    return m and (int(m[1]), int(m[2]))


def tap(key, how="tap", more=""):
    x, y = until(key + " is on the screen", lambda: where(key))
    say(f"{how} {x} {y}{more}")


try:
    idle = s.work + "/idle.script"
    open(idle, "w").write("wait 100000000\n")
    s.start("shell", s.programs + "/synos-shell", "--headless", "--size", s.size, "--script", idle, "--apps", s.work + "/apps", "--config", s.work + "/shell.conf",
            "--control", s.run + "/shell.sock", "--services", s.run)
    say("app launch arstro.solaris")
    until("Home", has("screen home"))
    shot("home")

    # 1. A new song: the picker, a name typed on the shell's keyboard, a file where songs are kept.
    until("the socket", lambda: os.path.exists(control))
    song = Song()
    tap("home.action.0")
    until("where to write it", lambda: "picker " + s.work + "/Music/Solaris" in text())
    shot("picker")
    say("nav back")
    until("Back closes it", has("picker "))
    song.send("project new " + s.work + "/Music/Solaris/one.slp")
    until("the song", has("screen project"))
    shot("song")
    song.send("strip add --kind instrument --name Piano --instrument grand")
    song.send("project save")

    # 2. Two fingers over the lanes zoom; a finger that rests opens a menu; Back closes it.
    w, h = (float(v) for v in re.search(r"^screen (\S+) (\S+)", say("state"), re.M).groups())
    zoom = lambda: int(re.search(r"^zoom (-?\d+)$", text(), re.M)[1])
    was = zoom()
    say(f"fingers {w * .6} {h * .4} {w * .6} {h * .4} 60 260 300")
    until("apart: closer", lambda: zoom() > was)
    was = zoom()
    say(f"fingers {w * .6} {h * .4} {w * .6} {h * .4} 260 60 300")
    until("together: further", lambda: zoom() < was)

    tap(r"dock\.ch_\d+\.fader", "hold", " 9000")  # the headless shell's clock runs ahead of the app's
    until("a finger that rests opens the menu", lambda: "menu.item." in text())
    shot("menu")
    say("nav back")
    until("Back closes it", lambda: "menu.item." not in text())

    # 3. Typing: the tempo's field raises the keyboard, what is typed reaches the song, the keyboard goes.
    tap("bar.tempo")
    tap("bar.tempo")
    until("a field", has("typing 1"))
    until("the keyboard is up", lambda: "keyboard=shown" in say("state"))
    kb = until("the app knows", lambda: re.search(r"^keyboard ([1-9]\d+)$", text(), re.M))
    time.sleep(0.5)
    shot("typing")
    field = int(re.search(r"^field (-?\d+)$", text(), re.M)[1])
    if field > h - int(re.search(r"^keyboard (\d+)$", text(), re.M)[1]):
        fail("the field is under the keyboard")
    for _ in range(8):
        say("keyboard key backspace")
    say("keyboard type 97")
    say("keyboard key enter")
    until("the field is done", has("typing 0"))
    until("the keyboard goes", lambda: "keyboard=hidden" in say("state"))
    if "97" not in song.send("get project.bpm"):
        fail("the tempo that was typed: " + song.send("get project.bpm"))

    # 4. Leaving the screen writes what is not saved; a song nobody saved is offered again.
    if os.path.exists(s.work + "/Music/Solaris/one.slp.autosave"):
        fail("written too early to prove anything")
    say("nav home")
    until("the unsaved song is kept", lambda: os.path.exists(s.work + "/Music/Solaris/one.slp.autosave"))
    say("app launch arstro.solaris")
    until("the song is still there", has("screen project"))
    time.sleep(0.8)

    # 5. The show's screen, by its menu.
    tap("menu.View")
    item = until("the View menu", lambda: re.search(r"^at (\d+) (\d+) \S+ \| Live Acoustic", text(), re.M))
    say(f"tap {item[1]} {item[2]}")
    until("Live", has("screen project live"))
    shot("live")

    # 6. The agent: found where it installs itself, with its way to this song (R-SYNOS-6).
    song.send("settings set agent=claude")
    song.send("assist start")
    args = until("the agent is started", lambda: os.path.exists(s.work + "/agent.args") and open(s.work + "/agent.args").read())
    song.send("assist stop")
    print("ok: solaris on synos")
finally:
    s.end()
