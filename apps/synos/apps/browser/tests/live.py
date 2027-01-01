#!/usr/bin/env python3
"""synos.browser — the real app in the real shell with the real engine, on pages that this test serves itself.
Fingers and keys go through the shell; what is shown is read from the app's own trace. Skipped (77) without an engine.

  live.py <build>/apps/synos <work-dir> [--shots <dir> [WxH]]"""
import glob, http.server, os, re, sys, threading, time
here = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, here + "/../../settings/tests")
from stand import Stand

home = os.environ.get("XDG_DATA_HOME") or os.path.expanduser("~/.local/share")
engine = next((p for p in (os.environ.get("SYNOS_BROWSER_ENGINE"), home + "/synos/browser/engine/current/usr/lib/chromium/chromium", "/usr/lib/chromium/chromium", "/opt/google/chrome/chrome") if p and os.access(p, os.X_OK)), None)
if not engine:
    print("live: skipped, there is no engine (synos-browser-engine install)")
    sys.exit(77)
shots = sys.argv[4] if "--shots" in sys.argv else None
s = Stand(sys.argv[1], sys.argv[2], sys.argv[5] if len(sys.argv) > 5 else "1280x800")
W, H = map(int, s.size.split("x"))
trace = s.work + "/browser.txt"
s.env.update(SYNOS_BROWSER_TRACE=trace, SYNOS_BROWSER_ENGINE=engine)
got = []

HEAD = "<!doctype html><meta name=viewport content='width=device-width'><style>body{margin:0;font:18px sans-serif}a,input,select,button,textarea{position:absolute;height:44px;font-size:18px;left:20px;width:200px;box-sizing:border-box}</style>"
PAGES = {
    "/": HEAD + "<title>First page</title><body style='background:#c02040;height:4000px'><a style='top:20px;background:#fff' href='/second'>second</a><a style='top:80px;background:#fff' target=_blank href='/second?tab'>tab</a>"
         "<a style='top:140px;background:#fff' href='/file.bin'>file</a><script>onscroll=()=>{document.title='y'+Math.round(scrollY)}</script>",
    "/second": HEAD + "<title>Second page</title><body style='background:#2040c0'>",
    "/form": HEAD + "<title>Form</title><body style='background:#fff'><form action='/found'><input name=q type=search style='top:20px'></form><input id=p type=password style='top:80px'><textarea id=m style='top:140px'></textarea>"
         "<select id=s style='top:200px'><option>One<option disabled>Two<option>Three</select><button style='top:20px;left:260px' onclick=\"document.title='said '+confirm('Really go on?')\">ask</button>"
         "<button style='top:80px;left:260px' onclick='document.documentElement.requestFullscreen()'>full</button><button style='top:140px;left:260px' onclick='setTimeout(()=>p.focus(),1700)'>later</button>"
         "<script>p.oninput=()=>{document.title='p'+p.value.length};m.oninput=()=>{document.title='m:'+m.value.replace(/\\n/g,'|')};s.onchange=()=>{document.title='chose '+s.value}</script>",
}


class Server(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        got.append((self.path, self.headers.get("User-Agent", "")))
        path = self.path.split("?")[0]
        if path == "/file.bin":
            body, kind = b"x" * 1000, "application/octet-stream"
        elif path == "/found":
            body, kind = (HEAD + "<title>Found</title><body style='background:#20a040'>").encode(), "text/html; charset=utf-8"
        else:
            body, kind = PAGES.get(path, "").encode(), "text/html; charset=utf-8"
        self.send_response(200 if body else 404)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        if path == "/file.bin":
            self.send_header("Content-Disposition", "attachment; filename=thing.bin")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *a):
        pass


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Server)
threading.Thread(target=server.serve_forever, daemon=True).start()
base = f"http://127.0.0.1:{server.server_port}"


def text():
    try:
        return open(trace, encoding="utf-8").read()
    except FileNotFoundError:
        return ""


def fail(what):
    raise SystemExit(f"FAIL: {what}\n{text()}\n{got[-6:]}\n--- shell ---\n" + open(s.work + "/shell.out").read()[-1500:])


def until(what, test, secs=12):
    end = time.time() + secs
    while time.time() < end:
        v = test()
        if v:
            return v
        time.sleep(0.02)
    fail(what)


def still(what, get, secs=0.3):
    """What is there when it has stood for a moment, as somebody looks before they touch."""
    last, since = None, time.time()

    def stands():
        nonlocal last, since
        v = get()
        if v != last:
            last, since = v, time.time()
        return v if v and time.time() - since > secs else None

    return until(what, stands)


def shot(name):
    if shots:
        time.sleep(0.6)
        os.makedirs(shots, exist_ok=True)
        s.say("shell", f"shot {shots}/{s.size}-{name}.png")
        time.sleep(0.2)


line = lambda p: re.search("^" + p, text(), re.M)
tabs = lambda: re.findall(r"^tab (\d+)( open)?( asleep)?( loading)? url=(\S*) title=(.*)$", text(), re.M)
now = lambda: next(((t[4], t[5]) for t in tabs() if t[1]), ("", ""))
title = lambda: now()[1]
focus = lambda: line(r"focus (.*)$")[1]
tap = lambda x, y: s.say("shell", f"tap {x} {y}")
seen = lambda colour: lambda: line(f"picture \\d+x\\d+ middle={colour} seen=1")
near = lambda want: lambda: (m := line(r"picture \d+x\d+ middle=(\w+) seen=1")) and all(abs(int(m[1][i:i + 2], 16) - int(want[i:i + 2], 16)) < 12 for i in (0, 2, 4))


def button(name):
    m = line(f"at {name} (\\d+) (\\d+)$")
    tap(m[1], m[2])


def page(x, y):
    """A touch at a place of the page."""
    tap(x, int(line(r"page (\d+) ")[1]) + y)


def go(words):
    button("address")
    until("the address has the keyboard", lambda: focus() == "address")
    s.say("shell", "hardware type " + words)
    s.say("shell", "hardware key enter")
    keys_gone()


def keys_gone():
    """A keyboard on its way out still takes the finger (DR-KEYB-3)."""
    until("the keyboard has left", lambda: re.search(r"^keyboard=hidden$", s.say("shell", "state"), re.M))


dialog = lambda: re.search(r"^dialog id=(\d+)", s.say("shell", "state"), re.M)
rows = lambda: re.findall(r"^row (\S+) (\d+) (\d+) (\d+) (.*)$", text(), re.M)

try:
    s.shell()
    s.say("shell", "app launch synos.browser")
    until("the engine runs", lambda: line(r"engine running \d"))
    until("it begins with the places", lambda: line("places 1"))
    shot("empty")
    go(base + "/")
    until("a page is there", near("c02040"))
    until("with its name", lambda: title() == "First page")
    shot("page")
    assert "Headless" not in got[0][1], got[0]

    # A finger scrolls, and the page runs on when it has left (R-SDK-7).
    x, y = W // 2, int(H * 0.8)
    s.say("shell", f"swipe {x} {y} {x} {y - 250} 120")
    until("it scrolls", lambda: title().startswith("y"))
    time.sleep(1.6)
    assert int(title()[1:]) > 300, "it stopped with the finger: " + title()
    for _ in range(12):
        if title() == "y0":
            break
        s.say("shell", f"swipe {x} {H // 3} {x} {H - 60} 100")
        time.sleep(0.9)
    until("and back", lambda: title() == "y0")

    # A link, back, forward.
    page(60, 40)
    until("a link goes on", near("2040c0"))
    until("there is a way back", lambda: line("can back"))
    button("back")
    until("back", near("c02040"))
    until("there is a way forward", lambda: line("can( back)? forward"))
    button("forward")
    until("forward", near("2040c0"))
    button("back")
    until("back again", lambda: near("c02040")() and now()[0] == base + "/" and title() != "Second page")

    # A link that wants a tab, the list of tabs, closing one.
    page(60, 100)
    until("a tab of its own", lambda: len(tabs()) == 2 and now()[0].endswith("?tab"))
    until("with its picture", near("2040c0"))
    button("tabs")
    until("the tabs", lambda: line("sheet Tabs") and [r[4] for r in rows()].count("Second page") == 1 and len(rows()) == 2)
    shot("tabs")
    r = next(r for r in still("the list stands", rows) if r[4] == "Second page")
    tap(r[3], r[2])
    until("one is closed and the other is shown", lambda: len(tabs()) == 1 and now()[0] == base + "/")
    button("done")
    until("the page again", near("c02040"))

    # Held: a question, and a tab behind.
    top = int(line(r"page (\d+) ")[1])
    s.say("shell", f"hold 60 {top + 40} 2500")
    d = until("a held link asks", dialog)
    shot("link")
    s.say("shell", f"dialog answer {d[1]} 2")
    until("it is opened behind", lambda: len(tabs()) == 2 and now()[0] == base + "/")

    # A file.
    time.sleep(0.6)
    page(60, 160)
    until("a file is got", lambda: os.path.exists(s.work + "/Downloads/thing.bin") and os.path.getsize(s.work + "/Downloads/thing.bin") == 1000)
    until("and the page stays", lambda: title() and not line(r"tab \d+ open.* loading"))

    # The keyboard, for what a page wants typed.
    go(base + "/form")
    until("the form", lambda: title() == "Form" and near("ffffff")())
    time.sleep(0.3)
    page(60, 40)
    until("a field brings the keyboard", lambda: focus() == "page plain search")
    until("it is on the screen", lambda: re.search("^keyboard=shown", s.say("shell", "state"), re.M))
    until("the page is as high as what is left", lambda: int(line(r"page \d+ \d+x(\d+)")[1]) < H - 300 if H > 600 else True)
    shot("typing")
    s.say("shell", "keyboard type xin, chao")
    s.say("shell", "keyboard key enter")
    until("it was sent", lambda: any(p == "/found?q=xin%2C+chao" or p == "/found?q=Xin%2C+chao" for p, _ in got))
    until("the answer", near("20a040"))
    until("the keyboard has gone", lambda: focus() == "none")
    go(base + "/form")
    until("the form again", lambda: title() == "Form")
    until("its picture", near("ffffff"))
    time.sleep(0.3)
    page(60, 100)
    until("a password", lambda: focus() == "page password go")
    s.say("shell", "hardware type hemmelig")
    until("has come", lambda: title() == "p8")
    s.say("shell", "hardware key backspace")
    until("and one less", lambda: title() == "p7")
    page(60, 160)
    until("many lines", lambda: focus() == "page plain done")
    s.say("shell", "hardware type tiếng Việt")
    s.say("shell", "hardware key enter")
    s.say("shell", "hardware type b")
    until("letters of any language and a new line", lambda: title() == "m:tiếng Việt|b")
    page(W - 15, 72)
    until("a touch beside it lets go", lambda: focus() == "none")
    time.sleep(0.5)

    # What an engine without a window cannot show.
    page(60, 220)
    until("a list to choose from", lambda: len(rows()) == 3)
    still("the choices stand", rows)
    shot("choice")
    r = rows()[1]
    tap(r[1], r[2])
    time.sleep(0.2)
    assert line("sheet Choose"), "one that is off was taken"
    r = rows()[2]
    tap(r[1], r[2])
    until("it is chosen", lambda: title() == "chose Three")
    time.sleep(0.4)
    page(300, 40)
    d = until("the page asks", dialog)
    shot("ask")
    s.say("shell", f"dialog answer {d[1]} ok")
    until("and hears it", lambda: title() == "said true")
    page(300, 160)
    time.sleep(2.2)
    assert focus() == "none", "a page raised the keyboard by itself"
    page(300, 100)
    until("the whole screen", lambda: line("can.* full"))
    time.sleep(0.4)
    s.say("shell", "nav back")
    until("and back from it", lambda: line("can") and not line("can.* full"))

    # An address that is not there; words; the places.
    go("127.0.0.1:9/x")
    until("it says so", lambda: line("notice This page cannot be opened"))
    shot("error")
    button("address")
    until("the address is asked for", lambda: focus() == "address")
    s.say("shell", "hardware type second pa")
    until("what fits is offered", lambda: line("address second pa$") and re.search(r"^place \d+ \d+ http\S+/second Second page", text(), re.M))
    shot("places")
    m = still("the offers stand", lambda: re.findall(r"^place (\d+) (\d+) http\S+/second Second page", text(), re.M))[0]
    tap(m[0], m[1])
    until("and opened", near("2040c0"))

    # Behind the screen it draws nothing.
    s.say("shell", "nav home")
    time.sleep(1.0)
    a = open(trace).read()
    time.sleep(0.7)
    assert a == open(trace).read()
    # It ends, and so does the engine; then it goes on where it was.
    task = re.search(r"^task (\d+) app=synos.browser", s.say("shell", "state"), re.M)[1]
    s.say("shell", "app close " + task)
    gone = lambda: not [p for p in glob.glob("/proc/[0-9]*/cmdline") if (s.work + "/data").encode() in (open(p, "rb").read() if os.access(p, os.R_OK) else b"")]

    def ended():
        try:
            return gone()
        except OSError:
            return False

    until("no engine is left", ended)
    os.unlink(trace)
    got.clear()
    s.say("shell", "app launch synos.browser page=" + base + "/form")
    until("somebody else opens a page, and the tabs of the last time are there", lambda: len(tabs()) == 3 and title() == "Form")
    assert sum(1 for t in tabs() if t[2]) >= 1 and not any(p == "/second" for p, _ in got[1:]), (tabs(), got)
    out = open(s.work + "/shell.out").read()
    assert "hemmelig" not in out and "Việt" not in out, "what was typed was written down"
    print("live: ok")
finally:
    s.end()
    server.shutdown()
