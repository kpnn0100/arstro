"""The stand Settings is tested on: a private runtime directory, the real services on fake back ends, the
real shell without a display and the real app. Fingers go through the shell's `tap`; what is on the screen
is read from the app's own trace (R-SET-21). Nothing here reaches the real sound, MIDI, processor or shell."""
import os, re, shlex, shutil, signal, socket, subprocess, tempfile, time


class Client:
    def __init__(self, path):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.settimeout(10)
        self.s.connect(path)
        self.f = self.s.makefile("r", encoding="utf-8")

    def send(self, line):
        self.s.sendall((line + "\n").encode())
        out = []
        while True:
            l = self.f.readline().rstrip("\n")
            if l.startswith("[evt] "):
                continue
            out.append(l)
            if l == "ok" or l.startswith("error: ") or l == "":
                return "\n".join(out)

    def close(self):
        self.f.close()
        self.s.close()


class Stand:
    """`programs` is the build's apps/synos directory, `work` a directory of the test's own."""

    def __init__(self, programs, work, size="1280x800"):
        self.programs, self.work, self.size = programs, work, size
        shutil.rmtree(work, ignore_errors=True)
        os.makedirs(work)
        self.run = tempfile.mkdtemp(prefix="ss")  # short: a socket path has 107 bytes
        self.trace = work + "/screen.txt"
        self.procs, self.clients = {}, {}
        self.env = dict(os.environ, SYNOS_RUNTIME_DIR=self.run, SYNOS_SETTINGS_TRACE=self.trace, HOME=work, XDG_CONFIG_HOME=work + "/config",
                        XDG_STATE_HOME=work + "/state", XDG_DATA_HOME=work + "/data", XDG_CACHE_HOME=work + "/cache", SDL_VIDEODRIVER="dummy")
        for k in ("DISPLAY", "WAYLAND_DISPLAY"):
            self.env.pop(k, None)

    def start(self, name, *args):
        with open(f"{self.work}/{name}.out", "a") as out:
            self.procs[name] = subprocess.Popen(args, env=self.env, stdout=out, stderr=out)
        path = f"{self.run}/{name}.sock"
        end = time.time() + 15
        while time.time() < end:
            try:
                self.clients[name] = Client(path)
                return
            except OSError:
                time.sleep(0.02)
        raise SystemExit(f"FAIL: {name} did not open its socket\n" + open(f"{self.work}/{name}.out").read())

    def service(self, name, *more, tree="board"):
        root = f"{self.work}/{name}-root"
        if name == "guard" and not os.path.isdir(root):
            subprocess.run([self.programs + "/guard/synos_guard_make_tree", tree, root], check=True)
        os.makedirs(root, exist_ok=True)
        extra = ("--backend", "fake") if name in ("audio", "control", "net") else ()
        self.start(name, f"{self.programs}/{name}/synos-{name}", "--root", root, "--socket", f"{self.run}/{name}.sock", *extra, *more)
        if name == "control":
            for port in ('"Launchkey 49" both', '"Model D" out', '"Pad Box" in'):
                self.say("control", "fake plug " + port)

    def shell(self):
        idle = self.work + "/idle.script"
        with open(idle, "w") as f:
            f.write("wait 100000000\n")
        self.start("shell", self.programs + "/synos-shell", "--headless", "--size", self.size, "--script", idle, "--apps", self.programs + "/bundles",
                   "--config", self.work + "/shell.conf", "--control", self.run + "/shell.sock", "--services", self.run)

    def stop(self, name):
        """Only what this stand started, by its own handle."""
        c = self.clients.pop(name, None)
        if c:
            c.close()
        p = self.procs.pop(name)
        p.send_signal(signal.SIGTERM)
        try:
            p.wait(10)
        except subprocess.TimeoutExpired:
            p.kill()
            p.wait()

    def end(self):
        for name in list(self.procs)[::-1]:
            self.stop(name)
        shutil.rmtree(self.run, ignore_errors=True)

    def say(self, name, line):
        return self.clients[name].send(line)

    def setting(self, name, key):
        """What a service itself says about one of its settings or fields."""
        for l in self.say(name, "state --full").split("\n"):
            l = l[8:] if l.startswith("setting ") else l
            if l.startswith(key + "="):
                return shlex.split(l)[0][len(key) + 1:]
        return None

    # ── the screen ──────────────────────────────────────────────────────────────────────────
    def screen(self):
        page, rows, parts = "", {}, {}
        try:
            text = open(self.trace, encoding="utf-8").read()
        except FileNotFoundError:
            return page, rows, parts
        for l in text.split("\n"):
            if l.startswith("page "):
                page = l[5:]
            elif l.startswith(("row ", "part ")):
                r = {k: v.replace("\\n", "\n") for k, v in (w.split("=", 1) for w in shlex.split(l)[1:])}
                if l.startswith("row "):
                    rows[r["id"]] = r
                else:
                    parts[r["row"], r["value"]] = r
        return page, rows, parts

    def row(self, id):
        return self.screen()[1].get(id)

    def fail(self, what):
        page, rows, _ = self.screen()
        raise SystemExit(f"FAIL: {what}\n--- page {page} ---\n" + "\n".join(str(r) for r in rows.values()) + "\n--- app and shell ---\n" + open(self.work + "/shell.out").read()[-3000:])

    def until(self, what, test, seconds=15):
        end = time.time() + seconds
        while time.time() < end:
            v = test()
            if v:
                return v
            time.sleep(0.02)
        self.fail(what)

    def open(self, page, shows=None):
        self.say("shell", "app launch synos.settings page=" + page)
        self.until(f"page {page} is open", lambda: self.screen()[0] == (shows or page) and self.screen()[1])
        self.settle()

    def settle(self):
        """Until nothing on the screen has moved for a third of a second."""
        old, since = None, time.time()
        while time.time() - since < 0.33:
            now = open(self.trace, encoding="utf-8").read() if os.path.exists(self.trace) else ""
            now = re.sub(r'(title|value|sub|error)=("(\\.|[^"])*"|\S*)', "", now)
            if now != old:
                old, since = now, time.time()
            time.sleep(0.03)

    def tap(self, id, part=""):
        """Scrolls the row into the middle if it is not on the screen, and touches it."""
        w, h = map(int, self.size.split("x"))
        for _ in range(30):
            _, rows, parts = self.screen()
            r = parts.get((id, part)) or (rows.get(id) if part == "" else None)  # a switch is touched anywhere on its row
            if not r:
                self.fail(f"there is no {id} {part or ''} to touch")
            x, y = float(r["x"]) + float(r["w"]) / 2, float(r["y"]) + float(r["h"]) / 2
            if 100 < y < h - 50:
                self.say("shell", f"tap {x:.0f} {y:.0f}")
                return
            step = max(-h * 0.35, min(h * 0.35, y - h * 0.5))
            cx = w * 0.97
            self.say("shell", f"swipe {cx:.0f} {h * 0.5 + step / 2:.0f} {cx:.0f} {h * 0.5 - step / 2:.0f} 400")
            time.sleep(0.6)
            self.settle()
        self.fail(f"{id} cannot be scrolled to")

    def drag(self, id, x0, x1):
        """A finger along a slider that is on the screen."""
        r = self.screen()[2][id, ""]
        y = float(r["y"]) + float(r["h"]) / 2
        self.say("shell", f"swipe {x0} {y:.0f} {x1} {y:.0f} 400")
