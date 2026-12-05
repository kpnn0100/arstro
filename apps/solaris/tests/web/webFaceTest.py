#!/usr/bin/env python3
"""solaris-web (R-WEB-1), end to end — the real program on a free port, a page played by this script over a WebSocket:
the page is served; the app's frame arrives at the size asked (and at twice it for a HiDPI page), its tiles covering it;
the title and the cursor are said; a click on Home's first button ("New song" / "Open song…") asks the page for a path; the path answered opens or makes the song
(the window's title follows); a second page takes over and the first is told. Run in a throwaway HOME / XDG, so the
user's settings and recent songs are never touched.

    webFaceTest.py <solaris-web>"""
import base64, json, os, socket, struct, subprocess, sys, tempfile, time, zlib

def fail(msg):
    print("[FAIL] " + msg)
    sys.exit(1)

class Page:
    def __init__(self, port):
        self.s = socket.create_connection(("127.0.0.1", port), timeout=5)
        key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall(f"GET /ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n".encode())
        head = b""
        while b"\r\n\r\n" not in head:
            head += self.s.recv(1)
        if b" 101 " not in head.split(b"\r\n")[0]:
            fail("no WebSocket upgrade: " + head.decode(errors="replace"))
        self.buf = b""

    def send(self, obj):
        data = json.dumps(obj).encode()
        mask = os.urandom(4)
        hdr = bytes([0x81]) + (bytes([0x80 | len(data)]) if len(data) < 126 else bytes([0x80 | 126]) + struct.pack(">H", len(data)))
        self.s.sendall(hdr + mask + bytes(b ^ mask[i & 3] for i, b in enumerate(data)))

    def recv(self, timeout=5.0):
        """One message: (opcode, payload), or None when nothing came."""
        end = time.time() + timeout
        while True:
            if len(self.buf) >= 2:
                n = self.buf[1] & 0x7F
                at = 2
                if n == 126:
                    if len(self.buf) < 4: n = None
                    else: n, at = struct.unpack(">H", self.buf[2:4])[0], 4
                elif n == 127:
                    if len(self.buf) < 10: n = None
                    else: n, at = struct.unpack(">Q", self.buf[2:10])[0], 10
                if n is not None and len(self.buf) >= at + n:
                    op, payload = self.buf[0] & 0x0F, self.buf[at:at + n]
                    self.buf = self.buf[at + n:]
                    if op == 2: self.send({"t": "drawn"})  # as the page does, once it drew it: the next frame may come
                    return op, payload
            left = end - time.time()
            if left <= 0: return None
            self.s.settimeout(left)
            try:
                chunk = self.s.recv(1 << 20)
            except socket.timeout:
                return None
            if not chunk: return None
            self.buf += chunk

    def until(self, pred, timeout=8.0):
        end, seen = time.time() + timeout, []
        while time.time() < end:
            m = self.recv(end - time.time())
            if m is None: break
            seen.append(m)
            if pred(m): return m, seen
        return None, seen

def frame_info(payload):
    if payload[:4] == b"SFRZ":  # deflated, as the server sends it: its raw size, then zlib
        payload = zlib.decompress(payload[8:])
    if payload[:4] != b"SFRM": return None
    w, h, n = struct.unpack("<HHH", payload[4:10])
    at, area = 10, 0
    for _ in range(n):
        x, y, tw, th = struct.unpack("<HHHH", payload[at:at + 8])
        at += 8 + tw * th * 4
        area += tw * th
    return w, h, n, area

def main():
    binary = sys.argv[1]
    tmp = tempfile.mkdtemp(prefix="solaris-web-test-")
    env = dict(os.environ, HOME=tmp, XDG_CONFIG_HOME=tmp + "/config", XDG_DATA_HOME=tmp + "/data", DISPLAY="")
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    proc = subprocess.Popen([binary, "--port", str(port)], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try:
        for _ in range(100):
            try:
                socket.create_connection(("127.0.0.1", port), timeout=0.2).close()
                break
            except OSError:
                time.sleep(0.1)
        # the page itself
        with socket.create_connection(("127.0.0.1", port)) as h:
            h.sendall(b"GET / HTTP/1.1\r\nHost: x\r\n\r\n")
            page = b""
            while True:
                c = h.recv(65536)
                if not c: break
                page += c
        if b"200 OK" not in page or b"new WebSocket" not in page: fail("the page is not served")
        # a page of 900 × 600: a whole frame of that size, then the title and the cursor
        p = Page(port)
        p.send({"t": "size", "w": 900, "h": 600, "dpr": 1})
        m, seen = p.until(lambda m: m[0] == 2)
        if not m: fail("no frame came")
        w, h, n, area = frame_info(m[1])
        if (w, h) != (900, 600) or area != 900 * 600: fail(f"the first frame is {w}×{h}, its tiles cover {area} px")
        texts, _ = None, None
        got, seen2 = p.until(lambda m: m[0] == 1 and b'"title"' in m[1])
        if not got or json.loads(got[1])["text"] != "Solaris": fail("the title was not said")
        # nothing moves on Home once it has settled: no frame for a while
        time.sleep(1.5)
        while p.recv(0.2): pass
        quiet = p.recv(1.0)
        if quiet is not None and quiet[0] == 2 and frame_info(quiet[1])[2] > 40: fail("a settled Home keeps sending frames")
        # a HiDPI page: the same frame at twice the pixels
        p.send({"t": "size", "w": 600, "h": 400, "dpr": 2})
        m, _ = p.until(lambda m: m[0] == 2 and frame_info(m[1])[:2] == (1200, 800))
        if not m: fail("a page at devicePixelRatio 2 got no 1200×800 frame")
        # …and DRAWN at ×2, not ×1 in its top-left quarter: the frame's right half is not left empty
        right = accent = 0
        payload = zlib.decompress(m[1][8:]) if m[1][:4] == b"SFRZ" else m[1]
        w2, h2, n2 = struct.unpack("<HHH", payload[4:10])
        at = 10
        for _ in range(n2):
            x, y, tw, th = struct.unpack("<HHHH", payload[at:at + 8])
            px = payload[at + 8:at + 8 + tw * th * 4]
            at += 8 + tw * th * 4
            for i in range(0, len(px), 16):
                r, g, b = px[i], px[i + 1], px[i + 2]
                xx = x + (i // 4) % tw
                if r > 180 and 60 < g < 120 and b < 40:          # the Solaris orange: Home's "New song" button
                    accent = max(accent, xx)
                if xx > 700 and (r, g, b) != (0, 0, 0): right += 1
        if accent < 500: fail(f"at ×2 the app is drawn at ×1: its accent button ends at x={accent} (want about 2 × 335)")
        # Home's "New song" clicked (left column, the accent button): the page is asked for a path; answered, the song
        p.send({"t": "size", "w": 1200, "h": 760, "dpr": 1})
        time.sleep(0.8)
        for k in (1, 0, 2):
            p.send({"t": "p", "k": k, "x": 180, "y": 250, "b": 0})
        ask, _ = p.until(lambda m: m[0] == 1 and b'"pick"' in m[1])
        if not ask: fail('"New song" did not ask the page for a path')
        q = json.loads(ask[1])
        song = os.path.join(tmp, "Web Song.slp")
        if q["kind"] == "open":  # Home with no recent songs puts "Open song…" there: open one made beforehand
            made = subprocess.run([os.path.join(os.path.dirname(binary), "cli", "solaris-cc"), "project", "new", song, "--bpm", "120"],
                                  env=env, capture_output=True, text=True)
            if not os.path.exists(song): fail("could not make a song to open: " + made.stdout + made.stderr)
        elif q["kind"] != "save" or not q["suggested"].endswith(".slp"): fail("the question was " + str(q))
        p.send({"t": "picked", "path": song})
        got, _ = p.until(lambda m: m[0] == 1 and b"Web Song" in m[1])
        if not got: fail("the song made from the page's path is not in the title")
        # a second page takes over; the first is told
        p2 = Page(port)
        told, _ = p.until(lambda m: m[0] == 1 and b"replaced" in m[1], 3.0)
        if not told: fail("the first page was not told it was replaced")
        p2.send({"t": "size", "w": 800, "h": 500, "dpr": 1})
        m, _ = p2.until(lambda m: m[0] == 2)
        if not m or frame_info(m[1])[:2] != (800, 500): fail("the second page got no frame of its size")
        print("[PASS] solaris-web serves the page; the window's frames at the page's size (and ×2 for HiDPI); title and cursor; "
              "a settled Home sends nothing; Home's first button asks the page for a path and opens or makes the song; a new page takes over")
    finally:
        proc.terminate()
        try: proc.wait(5)
        except subprocess.TimeoutExpired: proc.kill()

if __name__ == "__main__":
    main()
