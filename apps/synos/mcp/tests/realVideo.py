#!/usr/bin/env python3
"""synos_camera_frame against the REAL synos-video on its test pattern (no camera is opened): a whole PNG with the
pattern in it comes back as an image, although no source was running.

  realVideo.py <synos-video> <synos-cc>
"""
import base64, json, os, shutil, socket, struct, subprocess, sys, tempfile, time, zlib

video, cc = sys.argv[1:3]
work = tempfile.mkdtemp(prefix="synos-mcprv-", dir="/dev/shm")
env = dict(os.environ, SYNOS_RUNTIME_DIR=work + "/r", XDG_STATE_HOME=work + "/s", XDG_CONFIG_HOME=work + "/c", XDG_DATA_HOME=work + "/d", HOME=work, DISPLAY="")
os.mkdir(work + "/r", 0o700)
service = subprocess.Popen([video, "--root", work + "/video"], env=env, stdout=subprocess.DEVNULL)
agent = None


def fail(what):
    raise SystemExit("FAIL: " + what)


def call(n, name, **arguments):
    agent.stdin.write(json.dumps({"jsonrpc": "2.0", "id": n, "method": "tools/call", "params": {"name": name, "arguments": arguments}}) + "\n")
    agent.stdin.flush()
    return json.loads(agent.stdout.readline())["result"]


def picture(png):
    """Width, height and the rows of an 8-bit RGB(A) PNG."""
    if png[:8] != b"\x89PNG\r\n\x1a\n":
        fail("not a PNG")
    at, data = 8, b""
    while at < len(png):
        n, kind = struct.unpack(">I4s", png[at:at + 8])
        body = png[at + 8:at + 8 + n]
        if zlib.crc32(kind + body) != struct.unpack(">I", png[at + 8 + n:at + 12 + n])[0]:
            fail("a broken PNG")
        if kind == b"IHDR":
            w, h, depth, colour = struct.unpack(">IIBB", body[:10])
        if kind == b"IDAT":
            data += body
        at += 12 + n
    size, raw = {2: 3, 6: 4}[colour], zlib.decompress(data)
    if depth != 8 or len(raw) != h * (w * size + 1):
        fail("a PNG with rows missing")
    return w, h


try:
    for _ in range(200):
        try:
            socket.socket(socket.AF_UNIX).connect(work + "/r/video.sock")
            break
        except OSError:
            time.sleep(0.05)
    agent = subprocess.Popen([cc, "mcp"], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    r = call(1, "synos_run", service="video", lines=f"set source=test storage={work}/takes size=640x360 rate=25\nget capturing")
    if r.get("isError") or "capturing=false" not in r["content"][0]["text"]:
        fail("the start: " + str(r))
    r = call(2, "synos_camera_frame", source="test")
    if r.get("isError"):
        fail(str(r))
    images = [c for c in r["content"] if c["type"] == "image"]
    if len(images) != 1 or images[0]["mimeType"] != "image/png":
        fail("no image in the answer")
    w, h = picture(base64.b64decode(images[0]["data"]))
    if w * 9 != h * 16 or f"{w}x{h} px" not in r["content"][0]["text"]:
        fail(f"the size: {w}x{h}, {r['content'][0]['text']}")
    r = call(3, "synos_camera_frame", source="nothing")
    if not r.get("isError") or "nothing" not in r["content"][0]["text"]:
        fail("an unknown source is refused in the service's words: " + str(r))
    if [n for n in os.listdir(work + "/r") if n.startswith("agent-")]:
        fail("the picture's folder was left behind")
    print("ok")
finally:
    for p in (agent, service):
        if p:
            p.terminate()
            p.wait(10)
    shutil.rmtree(work, ignore_errors=True)
