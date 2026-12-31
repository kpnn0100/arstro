#!/usr/bin/env python3
"""synos-shell — L5, headless: real app processes, written into and woken, through the real shell.

  typing.py <synos-shell> <fields-app> <wake-app> <bundles-dir> <work-dir>

From a finger on a key to the text in an app's own memory, and back to the model. Each app tells on its
standard output what reached it. No display; every socket is in a private directory.
"""
import os, re, shutil, socket, struct, subprocess, sys, tempfile, time, zlib

shell, fields, wake, bundles, work = sys.argv[1:]
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work + "/apps")
run = tempfile.mkdtemp(prefix="sk")  # short: a socket path has 107 bytes
out = work + "/apps.txt"
proc = None


class Client:
    def __init__(self):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.settimeout(10)
        self.s.connect(run + "/shell.sock")
        self.f = self.s.makefile("r", encoding="utf-8")
        self.events = []

    def send(self, line):
        self.s.sendall((line + "\n").encode())
        got = []
        while True:
            l = self.f.readline().rstrip("\n")
            if l.startswith("[evt] "):
                self.events.append(l[6:])
                continue
            got.append(l)
            if l == "ok" or l.startswith("error: ") or l == "":
                return "\n".join(got)


def said():
    with open(out, encoding="utf-8") as f:
        return f.read().split("\n")[:-1]


def fail(what):
    raise SystemExit(f"FAIL: {what}\n--- state ---\n{c.send('state --full')}\n--- events ---\n" + "\n".join(c.events[-15:]) +
                     "\n--- the app ---\n" + "\n".join(said()[-15:]))


def until(what, test):
    end = time.time() + 15
    while time.time() < end:
        c.send("ping")
        if test():
            return
        time.sleep(0.01)
    fail(what)


def expect(what, ok):
    if not ok:
        fail(what)


def number(key, text=None):
    m = re.search(rf"\b{key}=\"?([-0-9.e]+)", text or c.send("state --full"))
    return float(m.group(1)) if m else None


def rect():
    return [float(v) for v in re.search(r'text\.rect="([^"]*)"', c.send("state --full")).group(1).split()]


def install(name, program):
    d = f"{work}/apps/test.{name}"
    os.makedirs(d + "/bin")
    shutil.copy(program, f"{d}/bin/{name}")
    with open(d + "/manifest.synos", "w") as f:
        f.write(f"id = test.{name}\nname = {name}\nexec = bin/{name}\n")


def start(size, config):
    global proc, c
    if proc:
        c.send("quit")
        proc.wait(10)
    open(out, "w").close()
    log = open(out, "a")
    proc = subprocess.Popen([shell, "--headless", "--size", size, "--script", work + "/idle.script", "--apps", work + "/apps",
                             "--control", run + "/shell.sock", "--config", config], stdout=log)
    log.close()
    for _ in range(500):
        try:
            c = Client()
            break
        except OSError:
            time.sleep(0.02)
    c.send("watch")


try:
    install("fields", fields)
    install("wake", wake)
    shutil.copytree(bundles + "/synos.clock", work + "/apps/synos.clock")
    with open(work + "/idle.script", "w") as f:
        f.write("wait 100000000\n")
    os.environ["SYNOS_RUNTIME_DIR"] = run
    os.environ["SYNOS_TEST_FIFO"] = run + "/fifo"
    os.mkfifo(run + "/fifo")

    for size in ("800x480", "480x800"):
        w, h = map(int, size.split("x"))
        covered = 224 if h <= 520 else 252
        start(size, work + "/shell.conf")
        c.send("app launch test.fields")
        until("the app runs", lambda: "state=running" in c.send("state"))
        # 1. A finger on the field. The app takes the focus, tells the shell, and the keyboard rises.
        def field_tapped():
            c.send(f"tap {w // 2} 80")
            time.sleep(0.15)
            return "focus Name" in said()
        until("the tap reaches the field", field_tapped)
        until("the keyboard is up", lambda: "keyboard=shown" in c.send("state"))
        expect("the shell knows what kind of field", "text.kind=plain" in c.send("state") and "text.enter=next" in c.send("state"))
        r = rect()
        expect("and where it is", abs(r[1] - (28 + 28)) < 1 and r[3] == 48)

        # 2. A finger on a key: the first letter of the middle row.
        c.send(f"tap 20 {h - covered + 10 + (48 if h <= 520 else 54) + 20}")
        until("the letter reaches the app", lambda: "change Name a" in said())
        until("and its text comes back to the model", lambda: "text.value=a\n" in c.send("state"))
        c.send('keyboard type "n\u1ebf  x"')
        until("UTF-8, both ways", lambda: "change Name an\u1ebf  x" in said() and 'text.value="an\u1ebf  x"' in c.send("state"))
        for _ in range(5):
            c.send("keyboard key backspace")
        until("backspace takes a whole letter", lambda: said()[-1] == "change Name a")

        # 3. The last field: the page scrolls, so it stands clear of the keyboard.
        for name in ("Email", "Tempo", "Password", "Address", "Search"):
            if name == "Password":
                c.send("keyboard type abc")  # letters: a number field takes none
                c.send("keyboard type 128")
                until("the number", lambda: "change Tempo 128" in said() and "keyboard.layer=number" in c.send("state"))
                expect("and no letter", "change Tempo a" not in said())
                c.send("keyboard key enter")
                until("Done lets go", lambda: said()[-2:] == ["blur Tempo", "enter Tempo"] and "text.task=0" in c.send("state"))
                until("and the keyboard goes", lambda: "keyboard=hidden" in c.send("state") and "keyboard.hidden" in c.events)
                # The page is as long as before: no hole where the keyboard was. Drag to its end.
                c.send(f"swipe {w // 2} {h - 60} {w // 2} 60 200")
                time.sleep(1.0)
                break
            c.send("keyboard key enter")
            until(f"Next goes to {name}", lambda: said()[-1] == f"focus {name}" or f"focus {name}" in said())
            until("the shell follows", lambda: {"Email": "text.kind=email", "Tempo": "text.kind=number"}[name] in c.send("state"))
        for y in range(h - 30, 40, -16):
            if "focus Search" in said() or "focus Address" in said():
                break
            c.send(f"tap {w // 2} {y}")
            time.sleep(0.15)
        until("a low field takes the focus", lambda: "text.task=1" in c.send("state") and "keyboard=shown" in c.send("state"))
        until("it is brought above the keyboard", lambda: rect()[1] >= 28 and rect()[1] + rect()[3] <= h - covered)

        # 4. Back: the keyboard, not the app. A tap on the field brings it again.
        c.send("nav back")
        until("Back takes the keyboard away", lambda: "keyboard=hidden" in c.send("state"))
        expect("and nothing else", "nav app" in c.send("state") and "text.task=1" in c.send("state"))
        r = rect()
        c.send(f"tap {r[0] + 60} {r[1] + 24}")
        until("a tap on the field brings it again", lambda: "keyboard=shown" in c.send("state"))
        # Home: the app is told to let go.
        blurs = sum(l.startswith("blur") for l in said())
        c.send("nav home")
        until("the field lets go", lambda: sum(l.startswith("blur") for l in said()) == blurs + 1 and "text.task=0" in c.send("state"))

        # 5. A password. It is in the app, and nowhere else.
        c.events.clear()
        c.send("app launch test.fields page=wifi")
        until("the shell asks", lambda: "style=text kind=password" in c.send("state") and "keyboard=shown" in c.send("state"))
        until("its field is told in place, above the keyboard", lambda: rect()[3] == 48 and rect()[1] + 48 <= h - covered)
        expect("an agent may not type in it", "reason=screen" in c.send("--origin agent keyboard type x"))
        c.send("keyboard type hunter2")
        until("dots", lambda: number("text.length") == 7)
        expect("the state has no password", "hunter2" not in c.send("state --full"))
        # The keys lie over the dialog, and OK is where it is drawn: found by its answer.
        c.send("keyboard key enter")
        until("the app has it", lambda: "text wifi hunter2" in said())
        expect("no event has it", not any("hunter" in e for e in c.events) and any("answer=ok length=7" in e for e in c.events))
        # Cancel is drawn above the keyboard too, and a finger finds it there.
        c.send("app launch test.fields page=wifi")
        until("asked again", lambda: "style=text" in c.send("state") and "keyboard=shown" in c.send("state") and rect()[3] == 48)
        time.sleep(0.6)
        r = rect()
        c.send(f"tap {r[0] + r[2] - 125} {r[1] + 48 + 16 + 24}")
        until("a finger on Cancel", lambda: "answer wifi cancel" in said())

        # 6. An app's own password field: only its length ever leaves the app.
        c.events.clear()
        time.sleep(0.5)
        for y in range(40, h - 30, 16):
            if "focus Password" in said():
                break
            c.send(f"tap {w // 2} {y}")
            time.sleep(0.12)
            if "focus Password" not in said():
                c.send("keyboard hide")
                time.sleep(0.4)
        until("the password field", lambda: "text.kind=password" in c.send("state"))
        c.send("keyboard type s3cret")
        until("the app has the text", lambda: "change Password s3cret" in said())
        until("the shell has its length", lambda: number("text.length") == 6)
        expect("and nothing more", not any("s3" in e for e in c.events) and "s3" not in c.send("state --full"))

        # 7. In Live mode a person still types.
        c.send("live on")
        c.send("keyboard type 9")
        until("typing in Live mode", lambda: "change Password s3cret9" in said())
        expect("an agent does not", "reason=live" in c.send("--origin agent keyboard type x"))
        c.send("live off")

        # 8. It rises as a motion, and what the live values say in between is neither end.
        c.send("keyboard hide")
        until("gone", lambda: number("keyboard-alpha", c.send("scene")) == 0)
        seen = set()
        c.send("keyboard show")
        for _ in range(200):
            seen.add(round(number("keyboard", c.send("scene")), 2))
        expect(f"the rise has steps between its ends {sorted(seen)}", len(seen) > 5 and max(seen) == 1)

        # 9. The layout outlives the shell.
        c.send("keyboard layout vi" if size == "800x480" else "keyboard layout en")
        if size == "480x800":
            break
        start("1024x600", work + "/shell.conf")
        expect("the layout is remembered", "keyboard.layout=vi" in c.send("state"))

    # 10. An app that is woken without drawing.
    start("800x480", work + "/wake.conf")
    c.send("app launch test.wake")
    ticks = lambda: [l.split(" ") for l in said() if l.startswith("tick ")]
    until("the beat", lambda: len(ticks()) > 3)
    time.sleep(1.5)  # the frames of its arrival are over
    a = ticks()[-1]
    time.sleep(1.0)
    b = ticks()[-1]
    n = int(b[1]) - int(a[1])
    expect(f"about twenty ticks a second, got {n}", 12 <= n <= 24)
    expect(f"and not one frame: {a[3]} -> {b[3]}", a[3] == b[3])
    pipe = os.open(run + "/fifo", os.O_WRONLY)
    os.write(pipe, b"slow")  # no beat from here on: only the pipe
    until("the pipe wakes it", lambda: ticks()[-1][5] == "slow")
    time.sleep(0.3)
    a = ticks()[-1]
    time.sleep(0.5)
    expect("no beat any more", ticks()[-1] == a)
    os.write(pipe, b"draw")
    until("the pipe alone wakes it", lambda: ticks()[-1][5] == "draw")
    time.sleep(0.4)
    os.write(pipe, b"look")
    until("again", lambda: ticks()[-1][5] == "look")
    expect("and it drew because it asked to", int(ticks()[-1][3]) > int(a[3]))
    # Behind the screen: once a second at most, however busy the pipe is.
    c.send("nav home")
    until("it is paused", lambda: "state=paused" in c.send("state"))
    time.sleep(0.2)
    a = int(ticks()[-1][1])
    for _ in range(100):
        os.write(pipe, b"x")
        time.sleep(0.02)
    n = int(ticks()[-1][1]) - a
    expect(f"paused, two seconds of a busy pipe: {n} ticks", 1 <= n <= 4)
    c.send("app launch test.wake")
    until("back in front", lambda: "state=running" in c.send("state"))
    time.sleep(0.3)
    os.write(pipe, b"deaf")
    until("it hears once more", lambda: ticks()[-1][5].endswith("deaf"))
    a = ticks()[-1]
    os.write(pipe, b"nobody")
    time.sleep(0.4)
    expect("and then no more", ticks()[-1] == a)

    # 11. An app that does not answer is left; one that works is not (R-NAV-8).
    c.send("nav home")
    c.send("app close 1")
    until("it is gone", lambda: "app=test.wake state=" not in c.send("state"))
    c.send("app launch test.wake")
    front = lambda: "nav app" in c.send("state")
    n = len(ticks())
    until("it is there again", lambda: len(ticks()) > n + 5 and front())
    time.sleep(2.5)  # it has answered once
    os.write(pipe, b"work")
    time.sleep(7)
    expect("a busy app stays in front", front())
    until("it is done", lambda: any(t[5] == "work" for t in ticks()))
    os.write(pipe, b"hang")
    t0 = time.time()
    while front() and time.time() - t0 < 10:
        time.sleep(0.05)
    waited = time.time() - t0
    expect(f"Home after five seconds or so, was {waited:.1f}", 4 < waited < 8.5)
    expect("and it is said", "is not responding" in c.send("state --full"))
    c.send("app launch test.wake")
    t0 = time.time()
    while front() and time.time() - t0 < 10:
        time.sleep(0.05)
    expect(f"opened while it hangs: Home sooner, was {time.time() - t0:.1f}", time.time() - t0 < 4)
    until("it comes to itself", lambda: any(t[5] == "hang" for t in ticks()))
    c.send("app launch test.wake")
    time.sleep(4)
    expect("and is an app like any other", front())
    os.close(pipe)

    c.send("quit")
    proc.wait(10)
    proc = None
    print("ok: typing and waking")
finally:
    if proc:
        proc.kill()
    shutil.rmtree(run, ignore_errors=True)
