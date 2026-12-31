#!/usr/bin/env python3
"""synos.settings — the real app in the real shell beside the real services (fake back ends), over real
sockets, with a finger. A row is right when the SERVICE says so, not when the row does.

  live.py <build>/apps/synos <work-dir>"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stand import Stand

s = Stand(sys.argv[1], sys.argv[2])


def asked(name, key, value):
    s.until(f"synos-{name} has {key}={value} (it has {s.setting(name, key)})", lambda: s.setting(name, key) == value)


def confirmed(id, value=None):
    s.until(f"{id} is confirmed {value or ''}", lambda: (r := s.row(id)) and r["pending"] == "false" and not r["error"] and value in (None, r["value"]))


try:
    # 1. Nothing runs: the page says so, and fills by itself when the service comes.
    s.shell()
    s.open("audio")
    assert list(s.screen()[1]) == ["absent.audio"], s.screen()
    for name in ("audio", "clock", "control", "guard", "net", "video"):
        s.service(name)
    s.until("the page fills by itself", lambda: s.row("rate"))
    s.settle()

    # 2. Audio: the setting, and what is in force.
    s.tap("buffer", "128")
    asked("audio", "quantum", "128")
    s.until("what is in force is read back", lambda: s.setting("audio", "quantum_now") == "128" and s.row("buffer")["shows"] == "128 frames")
    confirmed("buffer")
    s.tap("rate", "96000")
    asked("audio", "rate", "96000")
    s.tap("output.alsa_output.codec")
    asked("audio", "output", "alsa_output.codec")
    s.tap("mute")
    s.until("the service mutes the output in use", lambda: 'mute=true' in next(l for l in s.say("audio", "state --full").split("\n") if "alsa_output.codec" in l and l.startswith("node")))
    s.drag("volume", 960, 960 - 322)  # the shell owns the volume and hands it to the service
    volume = lambda: float(s.say("shell", "get volume").split("\n")[0].split("=")[1])
    s.until("the output is near half, where the shell's slider is", lambda: 0.4 < volume() < 0.6 and s.row("volume")["shows"] == f"{volume() * 100:.0f} %" and s.row("volume")["pending"] == "false")
    # Somebody else changes it: the page follows.
    for frames in (512, 256, 1024, 512):
        s.say("audio", f"set quantum={frames}")
        s.until("another program's change is shown at once", lambda: s.row("buffer")["shows"] == f"{frames} frames", seconds=0.8)

    # 3. MIDI and the clock, through the name an older caller uses.
    s.open("clock", shows="midi")
    s.tap("link.from", "Pad Box")
    s.tap("link.to", "Model D")
    s.until("both ends are chosen", lambda: s.row("link.add")["enabled"] == "true")
    s.settle()
    s.tap("link.add")
    route = "route.Pad Box > Model D"
    s.until("the connection is made", lambda: s.row(route))
    assert '"Pad Box"' in s.say("control", "state --full")
    s.settle()
    s.tap(route)
    s.until("and removed", lambda: not s.row(route))
    s.settle()
    s.tap("clockout.Model D")
    s.until("the synthesizer gets the clock", lambda: "Model D" in (s.setting("control", "clock_out") or ""))
    s.tap("signature", "7/8")
    asked("clock", "signature", "7/8")
    s.tap("bpm", "+")
    s.until("one step up", lambda: float(s.setting("clock", "bpm")) == 121)
    s.tap("transport")
    asked("clock", "playing", "true")

    # 3b. One MIDI device: what is played and moved is on the page at once.
    s.open("devices")
    s.until("the first keyboard is watched", lambda: s.setting("control", "monitor_port") == "Launchkey 49")
    s.say("control", 'fake play "Launchkey 49" note_on number=60 value=100')
    s.until("the key is down", lambda: s.row("keys")["title"] == "C4", seconds=1)
    s.say("control", 'fake play "Launchkey 49" note_off number=60')
    s.until("and up", lambda: s.row("keys")["title"] == "No key is down", seconds=1)
    for v in range(0, 128):
        s.say("control", f'fake play "Launchkey 49" cc number=1 value={v}')
    s.until("the wheel stands where it was left", lambda: s.row("ctl.1.cc.1") and s.row("ctl.1.cc.1")["shows"] == "127", seconds=2)
    s.settle()
    s.tap("dev.Pad Box")
    s.until("another one is watched", lambda: s.setting("control", "monitor_port") == "Pad Box")

    # 4. Live mode: the shell's switch, the guard's work.
    s.open("live")
    s.until("nothing is watched any more", lambda: s.setting("control", "monitor_port") == "")
    s.tap("speed", "full")
    asked("guard", "speed", "full")
    s.tap("live")
    asked("guard", "live", "true")
    assert "live=true" in s.say("shell", "state")
    s.tap("live")
    asked("guard", "live", "false")

    # 5. Video.
    s.open("video")
    s.tap("codec", "h265")
    asked("video", "codec", "h265")
    s.tap("lossless", "ffv1")
    asked("video", "lossless", "ffv1")
    s.tap("raw_remove")
    asked("video", "raw_remove", "false")

    # 6. The shell's own settings.
    s.open("display")
    s.tap("motion")
    s.until("the shell has it", lambda: "reduced-motion=true" in s.say("shell", "get reduced-motion"))
    s.open("network")
    dialog_open = lambda: next((l.split()[1][3:] for l in s.say("shell", "state").split("\n") if l.startswith("dialog id=")), None)

    def answer(text, how="ok"):
        d = s.until("the shell asks", dialog_open)
        if text:
            s.say("shell", "keyboard type " + text)
        s.say("shell", f"dialog answer {d} {how}")
        s.until("the question is gone", lambda: dialog_open() != d)

    s.until("a search begins by itself", lambda: s.setting("net", "wifi_scanning") == "true")
    s.until("and ends", lambda: s.setting("net", "wifi_scanning") == "false")
    s.settle()
    s.tap("net.Rehearsal Room")
    answer("wrong horse")
    s.until("a wrong password is told", lambda: "password is wrong" in s.row("net.Rehearsal Room")["error"])
    s.settle()
    s.tap("net.Rehearsal Room")
    answer("correct horse")
    asked("net", "wifi_network", "Rehearsal Room")
    s.until("the page has it", lambda: s.row("net.Rehearsal Room")["shows"] == "Disconnect")
    assert "horse" not in open(s.trace).read() + open(s.work + "/shell.out").read(), "a password was written down"
    s.settle()
    s.tap("net.Studio", "more")
    answer("", "cancel")
    assert "network name=Studio" in s.say("net", "state") and s.row("net.Studio")["sub"].startswith("Known")
    s.tap("net.Studio", "more")
    answer("")
    s.until("it is forgotten", lambda: s.row("net.Studio")["sub"].startswith("Wants a password"))
    s.settle()
    s.tap("bluetooth")
    asked("net", "bluetooth", "true")
    s.until("the shell's own switch follows", lambda: "bluetooth=true" in s.say("shell", "get bluetooth"))
    s.say("shell", "set bluetooth=false")
    asked("net", "bluetooth", "false")   # and the other way
    s.say("shell", "set bluetooth=true")
    asked("net", "bluetooth", "true")
    s.until("devices can be looked for", lambda: s.row("bt.scan"))
    s.settle()
    s.tap("bt.scan")
    keys = "bt.00:11:22:33:44:03"
    s.until("one is found", lambda: s.row(keys))
    s.settle()
    s.tap(keys)
    s.until("it asks", lambda: s.row("pair.yes") and s.row("pair.code")["shows"] == "482913")
    s.settle()
    s.tap("pair.yes")
    s.until("it is paired", lambda: s.row(keys)["shows"] == "Disconnect" and not s.row("pair.yes"))
    s.until("the shell tells that it is there", lambda: 'title="Keys Air connected"' in s.say("shell", "state") or "Keys Air connected" in s.say("shell", "state"))
    s.settle()
    s.tap("devicename")
    s.until("the shell asks for a text", lambda: "dialog id=" in s.say("shell", "state"))
    s.say("shell", "keyboard type  two")
    dialog = next(l for l in s.say("shell", "state").split("\n") if l.startswith("dialog id=")).split()[1][3:]
    s.say("shell", f"dialog answer {dialog} ok")
    s.until("the device has its new name", lambda: s.row("devicename")["sub"] not in ("", "synos") and s.row("devicename")["sub"] in s.say("shell", "get device-name"))
    s.open("storage")
    s.tap("storage")
    s.until("the shell asks for the folder", lambda: "dialog id=" in s.say("shell", "state"))
    s.say("shell", "keyboard type takes")  # not an absolute path: the service refuses it
    dialog = next(l for l in s.say("shell", "state").split("\n") if l.startswith("dialog id=")).split()[1][3:]
    s.say("shell", f"dialog answer {dialog} ok")
    s.until("its refusal is shown", lambda: "absolute path" in s.row("storage")["error"])

    # 7. A service that stops, and comes back refusing every change: its words, and its value.
    s.open("audio")
    s.stop("audio")
    s.until("its end is shown", lambda: s.row("absent.audio"))
    s.service("audio", "--read-only")
    s.until("it is found again", lambda: s.row("buffer"))
    s.settle()
    old = s.setting("audio", "quantum")
    s.tap("buffer", "64")
    s.until("the refusal is shown in the service's words", lambda: "--read-only" in s.row("buffer")["error"])
    assert s.row("buffer")["pending"] == "false" and s.setting("audio", "quantum") == old != "64"

    # 8. The rail, by finger.
    s.say("shell", "tap 100 680")
    s.until("the rail opens System", lambda: s.screen()[0] == "system")
    s.open("nonsense", shows="system")
    print("live: ok")
finally:
    s.end()
