"""Shared by the live tests of Patchbay and Monitor: real services on fake back ends, the real shell without a
screen, the real app, and a finger. Everything is in a private directory; the machine's own PipeWire, its
sequencer, its governor and its display are out of reach.
"""
import os, shutil, socket, subprocess, sys, tempfile, time


def quoted(v):
    return '"' + v.replace("\\", "\\\\").replace('"', '\\"') + '"' if any(c in v for c in ' ="') or not v else v


class Peer:
    """One connection to a service or to the shell."""

    def __init__(self, path):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.settimeout(15)
        for _ in range(500):
            try:
                self.s.connect(path)
                break
            except OSError:
                time.sleep(0.02)
        else:
            raise SystemExit("FAIL: nobody listens on " + path)
        self.f = self.s.makefile("r", encoding="utf-8")
        self.events = []

    def send(self, line):
        self.s.sendall((line + "\n").encode())
        out = []
        while True:
            l = self.f.readline().rstrip("\n")
            if l.startswith("[evt] "):
                self.events.append(l[6:])
                continue
            out.append(l)
            if l == "ok" or l.startswith("error: ") or l == "":
                return "\n".join(out)


class Rig:
    def __init__(self, build, size="1280x800"):
        self.build = build            # <build>/apps/synos
        self.size = size
        self.run = tempfile.mkdtemp(prefix="syn", dir="/dev/shm" if os.path.isdir("/dev/shm") else None)
        self.procs = {}
        env = dict(os.environ)
        for k in ("DISPLAY", "WAYLAND_DISPLAY"):
            env.pop(k, None)
        env.update(SYNOS_RUNTIME_DIR=self.run + "/r", XDG_CONFIG_HOME=self.run + "/c", XDG_STATE_HOME=self.run + "/s", XDG_DATA_HOME=self.run + "/d",
                   PIPEWIRE_RUNTIME_DIR=self.run, PIPEWIRE_REMOTE="synos-test-nobody", SDL_VIDEODRIVER="dummy")
        self.env = env
        os.mkdir(self.run + "/r", 0o700)

    def service(self, name, *args):
        """audio and control on their fakes, the guard on a made-up machine. Never anything else."""
        if name in ("audio", "control"):
            args = ("--backend", "fake", "--root", self.run + "/" + name) + args
        elif name == "guard":
            tree = self.run + "/tree"
            if not os.path.isdir(tree):
                subprocess.check_call([self.build + "/guard/synos_guard_make_tree", "board", tree])
            args = ("--root", tree) + args
        else:
            args = ("--root", self.run + "/" + name) + args
        self.procs[name] = subprocess.Popen([f"{self.build}/{name}/synos-{name}", *args], env=self.env, stdout=subprocess.DEVNULL)
        return Peer(f"{self.run}/r/{name}.sock")

    def stop(self, name):
        p = self.procs.pop(name)
        p.terminate()
        p.wait(10)

    def shell(self, app):
        apps = self.run + "/apps"
        os.mkdir(apps)
        shutil.copytree(f"{self.build}/bundles/{app}", f"{apps}/{app}")   # this app alone
        with open(self.run + "/idle", "w") as f:
            f.write("wait 100000000\n")
        self.procs["shell"] = subprocess.Popen([self.build + "/synos-shell", "--headless", "--size", self.size, "--script", self.run + "/idle",
                                                "--apps", apps, "--control", self.run + "/r/shell.sock", "--services", self.run + "/r"], env=self.env)
        self.ui = Peer(self.run + "/r/shell.sock")
        self.ui.send("watch")
        self.ui.send("app launch " + app)
        self.until("the app runs", lambda: "state=running" in self.ui.send("state"))
        return self.ui

    def tap(self, x, y):
        r = self.ui.send(f"tap {x} {y}")
        if r != "ok":
            raise SystemExit("FAIL: tap: " + r)

    def shot(self, path):
        """The shell copies the app's last frame; the picture is taken after it has settled."""
        if os.path.exists(path):
            os.remove(path)
        self.ui.send("shot " + path)
        self.until("the picture " + path, lambda: os.path.exists(path) and os.path.getsize(path) > 0)
        time.sleep(0.15)
        return path

    def until(self, what, test, seconds=15):
        end = time.time() + seconds
        while time.time() < end:
            if hasattr(self, "ui"):
                self.ui.send("ping")          # events are read on the way to a reply
            if test():
                return
            time.sleep(0.03)
        raise SystemExit("FAIL: " + what + ("\nshell events:\n" + "\n".join(self.ui.events[-15:]) if hasattr(self, "ui") else ""))

    def close(self):
        for p in self.procs.values():
            p.kill()
            p.wait()
        shutil.rmtree(self.run, ignore_errors=True)


def pixel(path, x, y):
    """One pixel of a PNG the shell wrote, as (r, g, b)."""
    import struct, zlib
    data = open(path, "rb").read()
    at, idat = 8, b""
    while at < len(data):
        n, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + n]
        if kind == b"IHDR":
            w, h, depth, colour = struct.unpack(">IIBB", body[:10])
        elif kind == b"IDAT":
            idat += body
        at += 12 + n
    bpp = {2: 3, 6: 4}[colour]
    raw, stride, prev = zlib.decompress(idat), w * bpp, bytearray(w * bpp)
    for row in range(y + 1):
        f, line = raw[row * (stride + 1)], bytearray(raw[row * (stride + 1) + 1:(row + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b, c = prev[i], prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        prev = line
    return tuple(prev[x * bpp:x * bpp + 3])


class StandIn:
    """A service's socket that answers `state` with given lines and says the events it is told to. For what a
    fake back end cannot be made to do from outside: a running graph and its drop-outs."""

    def __init__(self, path, lines):
        import threading
        self.lines, self.asked, self.watchers = lines, [], []
        self.s = socket.socket(socket.AF_UNIX)
        self.s.bind(path)
        self.s.listen(8)
        threading.Thread(target=self._accept, daemon=True).start()

    def _accept(self):
        import threading
        while True:
            try:
                c, _ = self.s.accept()
            except OSError:
                return
            threading.Thread(target=self._serve, args=(c,), daemon=True).start()

    def _serve(self, c):
        try:
            for line in c.makefile("r", encoding="utf-8"):
                line = line.strip()
                self.asked.append(line)
                if line == "watch":
                    self.watchers.append(c)
                body = "\n".join(self.lines) + "\n" if line.startswith("state") else ""
                c.sendall((body + "ok\n").encode())
        except OSError:
            pass

    def say(self, event):
        for c in self.watchers:
            try:
                c.sendall(("[evt] " + event + "\n").encode())
            except OSError:
                pass


def busy(tree, step, shares):
    """Move the made-up machine's processor on: each core's busy share since the last step."""
    cores = [(1000 + int(100 * sum(s[:step])), 9000 + int(100 * (step - sum(s[:step])))) for s in shares]
    text = "cpu  %d 0 0 %d 0 0 0 0 0 0\n" % (sum(b for b, _ in cores), sum(i for _, i in cores))
    for n, (b, i) in enumerate(cores):
        text += "cpu%d %d 0 0 %d 0 0 0 0 0 0\n" % (n, b, i)
    with open(tree + "/proc/stat.new", "w") as f:
        f.write(text + "intr 1 2 3\nctxt 9\n")
    os.replace(tree + "/proc/stat.new", tree + "/proc/stat")
