#!/usr/bin/env python3
"""synos-shell — L5, headless: the real shell beside stand-in services, over real sockets.

  services.py <synos-shell> <fake-service> <ask-app> <bundles-dir> <work-dir>

What only the host does: finding services that come, stop and come back, telling the guard about Live
mode, carrying the volume and the transport, counting agents by connection, and an app's own dialog.
It needs no display. Nothing here touches a real service: every socket is in a private directory.
"""
import os, shutil, socket, subprocess, sys, tempfile, time

shell, fake, ask, bundles, work = sys.argv[1:]
shutil.rmtree(work, ignore_errors=True)
os.makedirs(work)
run = tempfile.mkdtemp(prefix="sf")  # short: a socket path has 107 bytes
procs = {}


class Client:
    def __init__(self):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.settimeout(10)
        self.s.connect(run + "/shell.sock")
        self.f = self.s.makefile("r", encoding="utf-8")
        self.events = []

    def line(self):
        return self.f.readline().rstrip("\n")

    def send(self, line):
        self.s.sendall((line + "\n").encode())
        out = []
        while True:
            l = self.line()
            if l.startswith("[evt] "):
                self.events.append(l[6:])
                continue
            out.append(l)
            if l == "ok" or l.startswith("error: ") or l == "":
                return "\n".join(out)

    def close(self):
        self.f.close()
        self.s.close()


def service(name, *settings):
    procs[name] = subprocess.Popen([fake, name, run, *settings])


def stop(name):
    procs[name].terminate()
    procs.pop(name).wait()


def log(name):
    try:
        with open(f"{run}/{name}.log") as f:
            return f.read().split("\n")[:-1]
    except FileNotFoundError:
        return []


def until(what, test):
    end = time.time() + 15
    while time.time() < end:
        c.send("ping")  # events are read on the way to a reply
        if test():
            return
        time.sleep(0.02)
    raise SystemExit(f"FAIL: {what}\n--- state ---\n{c.send('state')}\n--- events ---\n{chr(10).join(c.events[-20:])}\nguard: {log('guard')} clock: {log('clock')} audio: {log('audio')}")


def expect(what, ok):
    if not ok:
        raise SystemExit(f"FAIL: {what}\n--- state ---\n{c.send('state')}\n--- events ---\n" + "\n".join(c.events[-20:]))


try:
    apps = work + "/apps"
    # Only these two: with Patchbay or Camera installed a card opens that instead of Settings (R-HOME-5).
    for name in ("synos.clock", "synos.settings"):
        shutil.copytree(f"{bundles}/{name}", f"{apps}/{name}")
    os.makedirs(apps + "/test.ask/bin")
    shutil.copy(ask, apps + "/test.ask/bin/ask")
    with open(apps + "/test.ask/manifest.synos", "w") as f:
        f.write("id = test.ask\nname = Ask\nexec = bin/ask\n")
    with open(work + "/idle.script", "w") as f:
        f.write("wait 100000000\n")
    os.environ["SYNOS_RUNTIME_DIR"] = run
    procs["shell"] = subprocess.Popen([shell, "--headless", "--size", "1280x800", "--script", work + "/idle.script", "--apps", apps,
                                       "--control", run + "/shell.sock", "--services", run])
    for _ in range(500):
        if os.path.exists(run + "/shell.sock"):
            break
        time.sleep(0.02)
    c = Client()
    state = lambda text: (lambda: text in c.send("state"))

    # 1. The words every service answers.
    expect("ping", c.send("ping") == "pong\nok")
    expect("get", c.send("get volume") == "volume=0.6\nok" and c.send("get nope").startswith("error: unknown key"))
    expect("version", c.send("version").startswith("synos-shell "))
    expect("watch", c.send("watch") == "ok")
    expect("no service is there yet", "name=audio running=false" in c.send("state"))

    # 2. Services arrive one by one, whenever they like.
    service("audio", "xruns=2")
    until("audio is seen", state("name=audio running=true"))
    until("the buffer in force is shown, not the setting `auto`", state("quantum=64"))
    until("the output has the name people know", state("USB audio interface"))
    service("video", "recording=true")
    until("a transient field is read too", lambda: "elapsed_s=247" in c.send("state --full"))
    service("guard")
    until("a new guard is told that Live mode is off", lambda: log("guard") == ["live off"])

    # 3. Live mode reaches the guard, and again after it restarts.
    c.send("live on")
    until("the guard is told", lambda: log("guard")[-1:] == ["live on"])
    stop("guard")
    until("the guard's end is seen", state("name=guard running=false"))
    expect("and is an event", "service.changed service=guard running=false" in c.events)
    service("guard")
    until("a restarted guard is told what is on", lambda: log("guard") == ["live off", "live on", "live on"])

    # 4. An agent: refused by name while Live mode is on, and gone with its connection.
    a = Client()
    expect("attach", a.send("--origin agent agent attach") == "ok")
    until("it is counted", state("agent=1"))
    expect("refused", a.send("--origin agent app launch synos.clock") ==
           "error: app launch refused reason=live (Live mode is on: an agent may read, not change)")
    expect("a scripted finger is refused", a.send("--origin agent tap 640 400").startswith("error: tap refused reason=live"))
    expect("reading is not", a.send("--origin agent state").endswith("\nok"))
    shots = run + "/look"
    os.mkdir(shots)
    expect("looking at the screen is not", a.send(f"--origin agent shot {shots}/one.png") == "ok")
    until("the picture is there", lambda: os.path.exists(shots + "/one.png"))
    for path in (shots + "/one.png", work + "/new.png", f"{run}/../new.png"):
        expect("a picture may not replace a file or land elsewhere", a.send("--origin agent shot " + path).startswith("error: shot refused reason=live"))
    a.close()
    until("its end is seen", state("agent=0"))
    expect("nobody can detach another's agent", c.send("agent detach").startswith("error:"))
    c.send("live off")
    until("the guard is told", lambda: log("guard")[-1:] == ["live off"])

    # 5. The volume goes to the main output; the newest value wins.
    for v in range(1, 40):
        c.send(f"set volume={v / 100}")
    until("the last volume arrives", lambda: log("audio")[-1:] == ["volume alsa_output.usb 0.39"])

    # 6. The transport, by a finger on the card's own button.
    expect("no clock, no transport", c.send("transport play") == "error: synos-clock is not running")
    service("clock")
    until("the clock is seen, with its beat", state("playing=true"))
    c.events.clear()
    c.send("tap 1210 118")
    until("the button stops it", lambda: log("clock") == ["stop"])
    until("and the model hears it from the clock", state("playing=false"))
    expect("the tap did not open the card", not any(e.startswith("task.spawn") for e in c.events))

    # 7. The card itself opens where its settings are.
    c.send("tap 400 100")
    until("a tap on the audio card opens Settings", lambda: any(e.startswith("app.page task=1 app=synos.settings page=audio") for e in c.events))
    c.send("nav home")

    # 8. An app without permissions: its dialog, its answer, its page.
    c.events.clear()
    c.send("app launch test.ask page=two")
    until("the dialog is up", state("Delete the take?"))
    expect("the shell says whose it is", "dialog id=1 task=2" in c.send("state"))
    until("the second question is refused, and the app told", lambda: any(e.startswith("toast.shown") and '"del refused' in e for e in c.events))
    c.send("dialog answer 1 ok")
    until("the answer reaches the app", lambda: any(e.startswith("toast.shown") and "del ok" in e for e in c.events))
    expect("and the page reached an app without permissions, and nothing else did",
           any("toast.shown" in e and "del ok; app.page task=2 app=test.ask page=two" in e for e in c.events))

    # 9. A service that goes takes its numbers with it.
    stop("audio")
    until("audio is gone", state("name=audio running=false"))
    c.send("quit")
    procs.pop("shell").wait(10)
    print("ok: shell and services")
finally:
    for p in procs.values():
        p.kill()
    shutil.rmtree(run, ignore_errors=True)
