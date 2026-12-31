#!/usr/bin/env python3
"""synos.terminal — the real app in the real shell, on a stand-in for Arstro Remote (remote.py) that runs a
real bash. Fingers and keys go through the shell; what is shown is read from the app's own trace.

  live.py <build>/apps/synos <work-dir> [--shots <dir> [WxH]]"""
import os, re, shutil, subprocess, sys, tempfile, time
here = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, here + "/../../settings/tests")
from stand import Stand

shots = sys.argv[4] if "--shots" in sys.argv else None
s = Stand(sys.argv[1], sys.argv[2], sys.argv[5] if len(sys.argv) > 5 else "1280x800")
where = tempfile.mkdtemp(prefix="st")
trace = s.work + "/terminal.txt"
s.env.update(SYNOS_TERMINAL_DIR=where, SYNOS_TERMINAL_TRACE=trace)
remotes = []


def remote(slot):
    p = subprocess.Popen([sys.executable, here + "/remote.py", f"{where}/arstro-remote-{slot}.sock"])
    remotes.append(p)
    return p


def text():
    try:
        return open(trace, encoding="utf-8").read()
    except FileNotFoundError:
        return ""


def fail(what):
    raise SystemExit(f"FAIL: {what}\n{text()}\n--- shell ---\n" + open(s.work + "/shell.out").read()[-2000:])


def until(what, test, secs=10):
    end = time.time() + secs
    while time.time() < end:
        v = test()
        if v:
            return v
        time.sleep(0.02)
    fail(what)


def shot(name):
    if shots:
        time.sleep(0.5)
        os.makedirs(shots, exist_ok=True)
        s.say("shell", f"shot {shots}/{s.size}-{name}.png")
        time.sleep(0.2)


line = lambda t: lambda: re.search(r"^\|" + t + r"\s*$", text(), re.M)
tabs = lambda: re.findall(r"^tab (\w:\d+)( open)? x=(-?\d+) w=(\d+) title=(.*)$", text(), re.M)
opened = lambda: next((t[0] for t in tabs() if t[1]), None)
typed = lambda t: s.say("shell", "hardware type " + t)
key = lambda k: s.say("shell", "hardware key " + k)


def button(k):
    row = re.search(r"^keys y=(\d+)(.*)$", text(), re.M)
    x = dict(p.rsplit("=", 1) for p in row[2].split())[k]
    s.say("shell", f"tap {x} {row[1]}")


try:
    s.shell()
    s.say("shell", "app launch synos.terminal")
    until("it says what is missing", lambda: "notice Arstro Remote is not running" in text())
    shot("none")
    remote("a")
    until("it finds the remote and opens a shell", lambda: opened() == "A:0" and line(r"\$")())
    until("the keyboard is up", lambda: "focus 1" in text())
    small = until("the grid is known", lambda: re.search(r"^grid (\d+)x(\d+)$", text(), re.M))
    typed("stty size")
    key("enter")
    # A real keyboard sends the one on the screen away: there is more room, and bash knows.
    until("bash has a size", line(r"\d+ \d+"))
    time.sleep(1.0)
    grid = re.search(r"^grid (\d+)x(\d+)$", text(), re.M)
    typed("clear; stty size")
    key("enter")
    until("the program has the size of the screen", line(f"{grid[2]} {grid[1]}"))
    assert int(grid[2]) > int(small[2]) or s.size != "1280x800", (grid[0], small[0])

    # Keys that a text field would not take.
    typed("cat")
    key("enter")
    key("ctrl-c")
    until("Ctrl+C reaches it", lambda: "^C" in text())
    key("up")
    key("up")
    until("the arrow brings an old line back", line(r"\$ clear; stty size"))
    key("ctrl-u")
    button("ctrl")
    until("the key is held", lambda: "held ctrl" in text())
    typed("l")  # Ctrl and L on two keyboards: a cleared screen
    until("the key row holds Ctrl for one key", lambda: line(r"\$")() and "^C" not in text())
    typed("echo tiếng Việt")
    key("enter")
    until("letters of any language", line("tiếng Việt"))

    # The keyboard on the screen.
    s.say("shell", "tap 300 300")
    time.sleep(0.8)
    s.say("shell", "keyboard type echo touch")
    s.say("shell", "keyboard key enter")
    until("the keyboard on the screen types", line("touch"))
    shot("typing")

    # Old lines, with a finger, and it runs on after the finger has left.
    typed("clear; seq 300")
    key("enter")
    until("many lines", line("300"))
    s.say("shell", "swipe 300 200 300 420 90")
    a = until("they scroll", lambda: int(re.search(r"scrolled (\d+)", text())[1]))
    time.sleep(1.5)
    b = int(re.search(r"scrolled (\d+)", text())[1])
    assert b > 300, f"it stopped with the finger ({a}, {b})"
    shot("scrolled")
    typed("#")
    until("typing goes back to the end", lambda: "scrolled 0\n" in text())
    key("backspace")

    # A program with a screen of its own.
    typed("printf '\\033[?1049h\\033[2J\\033[5;5Hfull \\033[1;32mscreen\\033[0m \\033[44m blue \\033[0m \\033[7m inverse \\033[0m ┌─┐ ▁▂▃▄▅▆▇█'; read; printf '\\033[?1049l'")
    key("enter")
    until("it is there", lambda: "|    full screen" in text())
    shot("program")
    key("enter")
    until("and what was before comes back", line("300"))

    # A second one, and one of the other slot that somebody else began.
    other = remote("b")
    sys.path.insert(0, here)
    import socket, struct, json
    until("the second remote listens", lambda: os.path.exists(f"{where}/arstro-remote-b.sock"))
    c = socket.socket(socket.AF_UNIX)
    until("it answers", lambda: c.connect_ex(f"{where}/arstro-remote-b.sock") == 0)
    say = lambda k, p: c.sendall(struct.pack(">BI", k, len(p)) + p)
    say(1, json.dumps({"id": 1, "op": "term.open", "cols": 100, "rows": 30}).encode())
    time.sleep(0.5)
    say(2, b"\0echo begun elsewhere\r")
    until("it has a tab", lambda: [t[0] for t in tabs()] == ["A:0", "B:0"])
    t = tabs()[1]
    time.sleep(0.5)
    s.say("shell", f"tap {int(t[2]) + 30} 50")
    until("what was begun elsewhere goes on here", lambda: opened() == "B:0" and line("begun elsewhere")())
    typed("echo and goes on")
    key("enter")
    until("in both", line("and goes on"))
    shot("tabs")
    # Closing asks first.
    t = tabs()[1]
    s.say("shell", f"tap {int(t[2]) + int(t[3]) - 18} 50")
    d = until("it asks", lambda: re.search(r"^dialog id=(\d+)", s.say("shell", "state"), re.M))
    shot("close")
    s.say("shell", f"dialog answer {d[1]} ok")
    until("it is closed, and its neighbour is open", lambda: [t[0] for t in tabs()] == ["A:0"] and opened() == "A:0")
    # The remote breaks off and comes back: the page says so and goes on by itself.
    remotes[0].terminate()
    remotes[0].wait()
    os.unlink(f"{where}/arstro-remote-a.sock")
    remote("a")
    time.sleep(1.5)
    typed("exit")
    key("enter")
    until("a shell that is over has no tab", lambda: not tabs() and "notice No terminal is open" in text(), 15)
    assert "error" not in s.say("shell", "state") or "no terminal" not in s.say("shell", "state"), "a shell that is gone is not an error"
    shot("empty")
    assert "touch" not in open(s.work + "/shell.out").read(), "what was typed was written down"
    print("live: ok")
finally:
    s.end()
    for p in remotes:
        if p.poll() is None:
            p.kill()
        p.wait()
    shutil.rmtree(where, ignore_errors=True)
