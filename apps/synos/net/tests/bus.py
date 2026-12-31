#!/usr/bin/env python3
"""synos-net — the real back end against stand-ins of NetworkManager and BlueZ, on a bus of the test's own.

  bus.py <synos-net>

Nothing here can reach the machine's own radios: the service is given another system bus.
"""
import os, shutil, socket, subprocess, sys, tempfile, time

try:
    import gi
    from gi.repository import Gio, GLib
except Exception as e:
    print("skipped: no Python GObject:", e)
    sys.exit(77)
if not shutil.which("dbus-daemon"):
    print("skipped: no dbus-daemon")
    sys.exit(77)

NM, BZ = "org.freedesktop.NetworkManager", "org.bluez"
P = "/org/freedesktop/NetworkManager"
V = GLib.Variant


def world(address):
    """The stand-ins, in a process of their own."""
    bus = Gio.DBusConnection.new_for_address_sync(address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
    loop = GLib.MainLoop()
    ay = lambda s: V("ay", s.encode())
    dev, ap = P + "/Devices/1", lambda n: f"{P}/AccessPoint/{n}"
    prof = lambda n: f"{P}/Settings/{n}"
    psk = 0x100
    nm = {
        P: {NM: {"WirelessEnabled": V("b", True)}},
        dev: {NM + ".Device": {"Managed": V("b", True), "State": V("u", 100), "ActiveConnection": V("o", P + "/Active/1"), "Ip4Config": V("o", P + "/IP4/1")},
              NM + ".Device.Wireless": {"ActiveAccessPoint": V("o", ap(1)), "LastScan": V("x", 5)}},
        P + "/IP4/1": {NM + ".IP4Config": {"AddressData": V("aa{sv}", [{"address": V("s", "10.0.0.7"), "prefix": V("u", 24)}])}},
        P + "/Active/1": {NM + ".Connection.Active": {"Connection": V("o", prof(1))}},
        prof(1): {NM + ".Settings.Connection": {"Unsaved": V("b", False)}},
        prof(2): {NM + ".Settings.Connection": {"Unsaved": V("b", False)}},
    }
    for n, ssid, strength, flags, rsn in ((1, "Home", 80, 1, psk), (2, "Home", 40, 1, psk), (3, "Gäste", 60, 1, psk), (4, "Open", 55, 0, 0), (5, "Corp", 50, 1, 0x200), (6, "New SAE", 35, 1, 0x400), (7, "", 90, 1, psk)):
        nm[ap(n)] = {NM + ".AccessPoint": {"Ssid": ay(ssid), "Strength": V("y", strength), "Flags": V("u", flags), "WpaFlags": V("u", 0), "RsnFlags": V("u", rsn)}}
    known = {prof(1): "Home", prof(2): "Wired only"}
    counter = [10]
    a1 = "/org/bluez/hci0"
    d1, d2 = a1 + "/dev_1", a1 + "/dev_2"
    bz = {a1: {BZ + ".Adapter1": {"Powered": V("b", False), "Address": V("s", "00:00:00:00:00:01")}},
          d2: {BZ + ".Device1": {"Address": V("s", "AA:00:00:00:00:02"), "Name": V("s", "Seen before"), "Alias": V("s", "Seen before"), "Adapter": V("o", a1), "Paired": V("b", False), "Connected": V("b", False)}}}
    agent = {}

    def say(line):
        print(line, flush=True)

    def tree(objects):
        return V("(a{oa{sa{sv}}})", (objects,))

    def poke(path, iface="org.freedesktop.DBus.Properties"):
        bus.emit_signal(None, path, iface, "PropertiesChanged", V("(sa{sv}as)", ("x", {}, [])))

    def state(now, why=0):
        d = nm[dev][NM + ".Device"]
        old = d["State"].unpack()
        d["State"] = V("u", now)
        bus.emit_signal(None, dev, NM + ".Device", "StateChanged", V("(uuu)", (now, old, why)))
        poke(dev)

    def activate(profile, where, good):
        nm[dev][NM + ".Device.Wireless"]["ActiveAccessPoint"] = V("o", "/")
        steps = [(110, 60), (30, 60), (40, 0), (50, 0), (60, 0), (40, 0), (50, 0)] + ([(70, 0), (100, 0)] if good else [(60, 8)])

        def step():
            s = steps.pop(0)
            if s[0] == 100:
                nm[dev][NM + ".Device.Wireless"]["ActiveAccessPoint"] = V("o", where)
                nm[P + "/Active/1"][NM + ".Connection.Active"]["Connection"] = V("o", profile)
            state(*s)
            return bool(steps)
        GLib.timeout_add(15, step)

    def nm_call(conn, sender, path, iface, method, args, call):
        a = args.unpack() if args else ()
        ok = lambda v=None: call.return_value(v)
        if method == "GetManagedObjects": return ok(tree(nm))
        if method == "Set":
            nm[P][NM][a[1]] = V("b", a[2]); say(f"set {a[1]} {a[2]}"); poke(P); return ok()
        if method == "GetSettings": return ok(V("(a{sa{sv}})", ({"802-11-wireless": {"ssid": ay(known[path])}} if path != prof(2) else {"connection": {"id": V("s", "x")}},)))
        if method == "RequestScan":
            def ended():
                nm[dev][NM + ".Device.Wireless"]["LastScan"] = V("x", 99); poke(dev)
            GLib.timeout_add(700, ended); say("scan"); return ok()
        if method == "Disconnect":
            nm[dev][NM + ".Device.Wireless"]["ActiveAccessPoint"] = V("o", "/"); state(30, 39); say("disconnect"); return ok()
        if method == "Delete":
            say("delete " + known[path]); del nm[path]; del known[path]; poke(P); return ok()
        if method == "ActivateConnection":
            here = [k for k, o in nm.items() if NM + ".AccessPoint" in o and bytes(o[NM + ".AccessPoint"]["Ssid"].unpack()).decode() == known[a[0]]][0]
            say("activate " + known[a[0]]); activate(a[0], here, True); return ok(V("(o)", (P + "/Active/1",)))
        if method == "AddAndActivateConnection":
            counter[0] += 1
            name = bytes(a[0]["802-11-wireless"]["ssid"]).decode()
            sec = a[0].get("802-11-wireless-security", {})
            say(f"add {name} {sec.get('key-mgmt', 'open')} {sec.get('psk', '')}{' hidden' if a[0]['802-11-wireless'].get('hidden') else ''}")
            known[prof(counter[0])] = name
            nm[prof(counter[0])] = {NM + ".Settings.Connection": {"Unsaved": V("b", False)}}
            publish(prof(counter[0]))
            activate(prof(counter[0]), a[2], sec.get("psk", "right password") == "right password")
            return ok(V("(oo)", (prof(counter[0]), P + "/Active/1")))
        call.return_dbus_error("org.x.Unknown", method)

    def bz_call(conn, sender, path, iface, method, args, call):
        a = args.unpack() if args else ()
        ok = lambda v=None: call.return_value(v)
        me = bz.get(path, {}).get(BZ + ".Device1")
        if method == "GetManagedObjects": return ok(tree(bz))
        if method == "RegisterAgent": agent.update(name=sender, path=a[0]); say("agent " + a[1]); return ok()
        if method == "RequestDefaultAgent": say("DEFAULT AGENT"); return ok()
        if method == "Set":
            if path == a1: bz[a1][BZ + ".Adapter1"][a[1]] = V("b", a[2])
            say(f"set {a[1]} {a[2]}"); poke(path); return ok()
        if method == "Get": return ok(V("(v)", (me[a[1]],)))
        if method == "StartDiscovery":
            bz[d1] = {BZ + ".Device1": {"Address": V("s", "AA:00:00:00:00:01"), "Name": V("s", "Keys"), "Alias": V("s", "Keys"), "Adapter": V("o", a1), "Paired": V("b", False), "Connected": V("b", False),
                                        "RSSI": V("n", -50), "UUIDs": V("as", ["03B80E5A-EDE8-4B33-A751-6CE34EC4C700"])}}
            poke(a1); return ok()
        if method == "StopDiscovery": say("stop discovery"); return ok()
        if method == "Pair":
            def answered(c, res):
                try:
                    c.call_finish(res)
                    me["Paired"] = V("b", True); poke(path); ok()
                except GLib.Error as e:
                    call.return_dbus_error("org.bluez.Error.AuthenticationRejected", "Authentication Rejected")
            bus.call(agent["name"], agent["path"], BZ + ".Agent1", "RequestConfirmation", V("(ou)", (path, 1234)), None, 0, 20000, None, answered)
            return
        if method in ("Connect", "Disconnect"): me["Connected"] = V("b", method == "Connect"); poke(path); return ok()
        if method == "RemoveDevice": del bz[a[0]]; poke(a1); return ok()
        call.return_dbus_error("org.x.Unknown", method)

    m = lambda name, ins="", outs="": f"<method name='{name}'>" + "".join(f"<arg type='{t}' direction='in'/>" for t in ins.split()) + "".join(f"<arg type='{t}' direction='out'/>" for t in outs.split()) + "</method>"
    OM = ("org.freedesktop.DBus.ObjectManager", m("GetManagedObjects", "", "a{oa{sa{sv}}}"))
    PR = ("org.freedesktop.DBus.Properties", m("Set", "s s v") + m("Get", "s s", "v"))

    def export(path, handler, *ifaces):
        for name, body in ifaces:
            info = Gio.DBusNodeInfo.new_for_xml(f"<node><interface name='{name}'>{body}</interface></node>").interfaces[0]
            bus.register_object(path, info, handler, None, None)
    publish = lambda path: export(path, nm_call, (NM + ".Settings.Connection", m("GetSettings", "", "a{sa{sv}}") + m("Delete")))
    export("/org/freedesktop", nm_call, OM)
    export(P, nm_call, PR, (NM, m("ActivateConnection", "o o o", "o") + m("AddAndActivateConnection", "a{sa{sv}} o o", "o o")))
    export(dev, nm_call, (NM + ".Device", m("Disconnect")), (NM + ".Device.Wireless", m("RequestScan", "a{sv}")))
    publish(prof(1)); publish(prof(2))
    export("/", bz_call, OM)
    export("/org/bluez", bz_call, (BZ + ".AgentManager1", m("RegisterAgent", "o s") + m("RequestDefaultAgent", "o")))
    export(a1, bz_call, PR, (BZ + ".Adapter1", m("StartDiscovery") + m("StopDiscovery") + m("RemoveDevice", "o")))
    export(d1, bz_call, PR, (BZ + ".Device1", m("Pair") + m("Connect") + m("Disconnect") + m("CancelPairing")))
    for name in (NM, BZ):
        bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName", V("(su)", (name, 0)), None, 0, 3000, None)
    say("ready")
    loop.run()


if sys.argv[1] == "--world":
    world(sys.argv[2])
    sys.exit(0)

work = tempfile.mkdtemp(prefix="sn")
procs = []
try:
    with open(work + "/bus.conf", "w") as f:
        f.write(f"""<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>system</type><listen>unix:path={work}/bus</listen><auth>EXTERNAL</auth>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>""")
    procs.append(subprocess.Popen(["dbus-daemon", "--config-file", work + "/bus.conf", "--nofork"], stderr=subprocess.DEVNULL))
    for _ in range(200):
        if os.path.exists(work + "/bus"): break
        time.sleep(0.02)
    address = f"unix:path={work}/bus"
    env = dict(os.environ, DBUS_SYSTEM_BUS_ADDRESS=address, SYNOS_RUNTIME_DIR=work, XDG_CONFIG_HOME=work + "/c")
    done = open(work + "/done", "w+")
    # The service first: the system services may come later than it.
    procs.append(subprocess.Popen([sys.argv[1]], env=env))
    for _ in range(200):
        if os.path.exists(work + "/net.sock"): break
        time.sleep(0.02)
    s = socket.socket(socket.AF_UNIX); s.settimeout(10); s.connect(work + "/net.sock")
    f = s.makefile("r", encoding="utf-8")
    events = []

    def send(line):
        s.sendall((line + "\n").encode())
        out = []
        while True:
            l = f.readline().rstrip("\n")
            if l.startswith("[evt] "): events.append(l[6:]); continue
            out.append(l)
            if l == "ok" or l.startswith("error: ") or not l: return "\n".join(out)

    seen = lambda: open(work + "/done").read()

    def until(what, test, secs=10):
        end = time.time() + secs
        while time.time() < end:
            if test(): return
            time.sleep(0.03)
        raise SystemExit(f"FAIL: {what}\n{send('state --full')}\n--- events\n" + "\n".join(events[-20:]) + "\n--- world\n" + seen())

    has = lambda t: (lambda: t in send("state --full"))
    send("watch")
    until("nothing there is said in words", has('wifi_reason="NetworkManager is not running'))
    procs.append(subprocess.Popen([sys.executable, os.path.abspath(__file__), "--world", address], stdout=done))
    until("both are found when they come", has("wifi_network=Home\nwifi_address=10.0.0.7\nbluetooth_available=true"))
    st = send("state --full")
    for line in ("network name=Home strength=80 signal=Strong security=password saved=true connected=true", "network name=Gäste strength=60 signal=Good security=password saved=false",
                 "network name=Open strength=55 signal=Good security=none", "network name=Corp strength=50 signal=Good security=enterprise", 'network name="New SAE" strength=35 signal=Fair security=password'):
        if line not in st: raise SystemExit(f"FAIL: missing {line}\n{st}")
    if st.count("network name=") != 5: raise SystemExit("FAIL: one row for each name, none for a hidden one\n" + st)

    assert send("wifi scan").endswith("ok")
    until("it scans", has("wifi_scanning=true")); until("and ends", has("wifi_scanning=false"))
    # A wrong password: said so, the new profile is gone, and the old network is back.
    assert send("wifi connect Gäste password=wrong-password").endswith("ok")
    until("the password is refused", has('error="The password is wrong." retry=true'))
    until("the profile that never worked is deleted", lambda: "delete Gäste" in seen())
    until("the network from before comes back", lambda: "activate Home" in seen() and "wifi_network=Home" in send("state"))
    assert send('wifi connect Gäste password="right password"').endswith("ok")
    until("connected", has("wifi_network=Gäste")); until("told", lambda: "wifi.connected network=Gäste" in events)
    if "retry=true" in send("state"): raise SystemExit("FAIL: the old error stays")
    if any("password" in e and "wrong." not in e for e in events): raise SystemExit("FAIL: a password in an event\n" + "\n".join(events))
    send('wifi connect "New SAE" password="right password"')
    until("WPA3", lambda: "add New SAE sae right password" in seen() and 'wifi_network="New SAE"' in send("state"))
    send("wifi connect Open"); until("an open one", lambda: "add Open open" in seen() and "wifi_network=Open" in send("state"))
    send('wifi join Backstage password="right password"'); until("a hidden one", lambda: "add Backstage wpa-psk right password hidden" in seen())
    until("and it is over", has("doing=\"\"")); time.sleep(0.4)
    send("wifi connect Home"); until("a known one by its profile", lambda: seen().count("activate Home") == 2 and "wifi_network=Home" in send("state"))
    send("wifi forget Gäste"); until("forgotten", lambda: seen().count("delete Gäste") == 2)
    send("wifi disconnect"); until("disconnected", has('wifi_network=""'))
    send("wifi off"); until("off", lambda: "set WirelessEnabled False" in seen() and "\nwifi=false\n" in send("state"))
    send("wifi on"); until("on", has("\nwifi=true\n"))

    send("bluetooth on"); until("on", has("bluetooth=true"))
    if "Seen before" in send("state"): raise SystemExit("FAIL: a device that is not here is listed")
    send("bluetooth scan on"); until("found", has("name=Keys kind=MIDI paired=false"))
    send("bluetooth pair Keys"); until("it asks", has("pairing_name=Keys\npairing_kind=confirm\npairing_code=001234"))
    send("bluetooth answer off"); until("no is no", has('error="The device refused'))
    send("bluetooth pair Keys"); until("it asks again", has("pairing_kind=confirm")); send("bluetooth answer on")
    until("paired, trusted and connected", lambda: "name=Keys kind=MIDI paired=true connected=true" in send("state") and "set Trusted True" in seen())
    until("told", lambda: any(e.startswith("bluetooth.connected id=AA:00:00:00:00:01 name=Keys kind=MIDI") for e in events))
    send("bluetooth disconnect Keys"); until("disconnected", has("paired=true connected=false"))
    send("bluetooth remove Keys"); until("removed", lambda: "name=Keys" not in send("state"))
    send("bluetooth scan off"); until("the search ends", lambda: "stop discovery" in seen())
    if "DEFAULT AGENT" in seen(): raise SystemExit("FAIL: it took the pairing of the whole machine")
    if any(e.startswith("error ") for e in events): raise SystemExit("FAIL: " + "\n".join(events))
    procs[2].terminate()
    until("gone again", has('bluetooth_reason="BlueZ'))
    procs[1].terminate()
    if procs[1].wait(5) != 0: raise SystemExit("FAIL: it did not end well")
    print("ok")
finally:
    for p in reversed(procs):
        if p.poll() is None: p.kill()
        p.wait()
    shutil.rmtree(work, ignore_errors=True)
