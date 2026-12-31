#include "NetService.h"

namespace arstro
{
namespace net
{
    using namespace arstro::svc;

    NetService::NetService(Service &s, const Options &, const Choice &c) : svc(s), mChoice(c)
    {
        s.field(boolean("available").help("There is a Wi-Fi or a Bluetooth radio that can be used."), [this] { return mNow.wifiReason.empty() || mNow.btReason.empty(); });
        s.field(svc::text("reason").optional().help("Why not."), [this] { return mNow.wifiReason.empty() || mNow.btReason.empty() ? std::string() : mNow.wifiReason + " " + mNow.btReason; });
        s.field(boolean("wifi_available"), [this] { return mNow.wifiReason.empty(); });
        s.field(svc::text("wifi_reason").optional().help("Why there is no Wi-Fi."), [this] { return mNow.wifiReason; });
        s.field(boolean("wifi").help("The Wi-Fi radio is on."), [this] { return mNow.wifi; });
        s.field(boolean("wifi_scanning"), [this] { return mNow.wifiScanning; });
        s.field(svc::text("wifi_network").optional().help("The network it is connected to. Empty: none."), [this] { return !mNow.networks.empty() && mNow.networks[0].connected ? mNow.networks[0].name : ""; });
        s.field(svc::text("wifi_address").optional().help("This machine's IPv4 address there."), [this] { return mNow.address; });
        s.field(boolean("bluetooth_available"), [this] { return mNow.btReason.empty(); });
        s.field(svc::text("bluetooth_reason").optional().help("Why there is no Bluetooth."), [this] { return mNow.btReason; });
        s.field(boolean("bluetooth").help("The Bluetooth radio is on."), [this] { return mNow.bt; });
        s.field(boolean("bluetooth_scanning"), [this] { return mNow.btScanning; });
        s.field(svc::text("pairing").optional().help("The device that asks something before it pairs. Empty: none."), [this] { return mPrompt.id; });
        s.field(svc::text("pairing_name").optional(), [this] { return mPrompt.name; });
        s.field(choice("pairing_kind", {"none", "confirm", "type", "show"}).help("confirm: does it show the same code? type: it shows a code that is typed here. show: type the code on it."), [this] { return mPrompt.id.empty() ? "none" : mPrompt.kind; });
        s.field(svc::text("pairing_code").optional(), [this] { return mPrompt.code; });

        s.list("network", {svc::text("name"), integer("strength").unit("%").transient(), choice("signal", {"Strong", "Good", "Fair", "Weak"}), choice("security", {"none", "password", "enterprise"}),
                           boolean("saved").help("Its password is known here."), boolean("connected"), svc::text("doing").optional().help("connecting, disconnecting, forgetting, or empty."),
                           svc::text("error").optional().help("Why the last thing asked for did not happen."), boolean("retry").help("Another password may help.")},
               "A Wi-Fi network in reach: the connected one, then those that are known, then the strongest.", [this] {
                   std::vector<Pairs> rows;
                   for (const Network &n : mNow.networks)
                   {
                       const auto w = mWifiWork.find(n.name);
                       const Work work = w == mWifiWork.end() ? Work{} : w->second;
                       rows.push_back({{"name", n.name}, {"strength", n.strength}, {"signal", strengthWord(n.strength)}, {"security", n.security}, {"saved", n.saved}, {"connected", n.connected},
                                       {"doing", work.doing}, {"error", work.error}, {"retry", work.password}});
                   }
                   return rows;
               });
        s.list("device", {svc::text("id"), svc::text("name"), svc::text("kind").optional(), boolean("paired"), boolean("connected"), svc::text("doing").optional().help("pairing, connecting, disconnecting, removing, or empty."),
                          svc::text("error").optional()},
               "A Bluetooth device: the connected ones, the paired ones, then what was found.", [this] {
                   std::vector<Pairs> rows;
                   for (const Peer &p : mNow.peers)
                   {
                       const auto w = mPeerWork.find(p.id);
                       const Work work = w == mPeerWork.end() ? Work{} : w->second;
                       rows.push_back({{"id", p.id}, {"name", p.name}, {"kind", p.kind}, {"paired", p.paired}, {"connected", p.connected}, {"doing", work.doing}, {"error", work.error}});
                   }
                   return rows;
               });

        s.event("changed", {}, "Something in the model is different.");
        s.event("wifi.connected", {svc::text("network")}, "Connected, by whoever asked for it.");
        s.event("wifi.disconnected", {svc::text("network")}, "");
        s.event("bluetooth.connected", {svc::text("id"), svc::text("name"), svc::text("kind").optional()}, "A device connected, by itself or because it was asked for.");
        s.event("bluetooth.disconnected", {svc::text("id"), svc::text("name")}, "");
        s.event("failed", {svc::text("what"), svc::text("target").optional(), svc::text("reason")}, "Something that was asked for did not happen.");
        s.event("pairing.asked", {svc::text("id"), svc::text("name"), choice("kind", {"confirm", "type", "show"}), svc::text("code").optional()}, "A device wants to know something before it pairs: bluetooth answer.");
        s.event("pairing.over", {}, "The question is gone.");

        commands();
        s.onStart([this](std::string &) {
            mBackend = mChoice.backend == "fake" ? makeFakeBackend() : makeBusBackend();
            // The back end may speak from its own thread, also while this is being destroyed.
            mBackend->tell = [this, alive = std::weak_ptr<bool>(mAlive)](Tell t) { svc.post([this, alive, t] { if (alive.lock()) heard(t); }); };
            mBackend->start();
            if (mChoice.backend == "fake") svc.every(100, [this] { mBackend->tick(); });
            return true;
        });
        s.onStop([this] { if (mBackend) mBackend->stop(); });
        mNow.wifiReason = "Not looked yet.";
        mNow.btReason = "Not looked yet.";
    }
    NetService::~NetService()
    {
        if (mBackend) mBackend->stop();
        mAlive.reset();
    }

    const Network *NetService::network(const std::string &name) const
    {
        for (const Network &n : mNow.networks) if (n.name == name) return &n;
        return nullptr;
    }
    const Peer *NetService::peer(const std::string &idOrName) const
    {
        for (const Peer &p : mNow.peers) if (p.id == idOrName) return &p;
        for (const Peer &p : mNow.peers) if (p.name == idOrName) return &p;
        return nullptr;
    }

    bool NetService::ready(bool wifi, Reply &r) const
    {
        const std::string &why = wifi ? mNow.wifiReason : mNow.btReason;
        if (!why.empty()) { r.fail(why); return false; }
        if (!(wifi ? mNow.wifi : mNow.bt)) { r.fail(wifi ? "Wi-Fi is off" : "Bluetooth is off"); return false; }
        return true;
    }

    void NetService::ask(Ask a)
    {
        const bool wifi = a.op.compare(0, 5, "wifi.") == 0;
        if (!a.target.empty())
        {
            static const std::map<std::string, std::string> words{{"connect", "connecting"}, {"disconnect", "disconnecting"}, {"forget", "forgetting"}, {"pair", "pairing"}, {"remove", "removing"}};
            const auto w = words.find(a.op.substr(a.op.find('.') + 1));
            if (w != words.end()) (wifi ? mWifiWork : mPeerWork)[a.target] = {w->second, "", false};
        }
        mBackend->ask(a);
        svc.emit("changed");
    }

    void NetService::commands()
    {
        Service &s = svc;
        const Field on = boolean("on").help("on or off"), name = svc::text("network").help("The name of a network in reach."), device = svc::text("device").help("Its id or its name.");
        // `ok` means asked. What becomes of it is in the model and, when it is a no, in `failed`.
        s.command("wifi", {on}, "Switch the Wi-Fi radio.", [this](const Args &a, Reply &r) {
            if (!mNow.wifiReason.empty()) { r.fail(mNow.wifiReason); return; }
            ask({"wifi.power", "", "", a.flag("on")});
        });
        s.command("wifi scan", {}, "Look for networks. The list is up to date some seconds later.", [this](const Args &, Reply &r) { if (ready(true, r)) ask({"wifi.scan", "", "", true}); });
        s.command("wifi connect", {name, svc::text("password").key().optional().help("For one that is not known here, or whose password is another now. It is kept by the system, and neither shown nor logged.")},
                  "Connect to a network, now and whenever it is in reach.", [this](const Args &a, Reply &r) {
                      if (!ready(true, r)) return;
                      const Network *n = network(a.text("network"));
                      if (!n) { r.fail("network: there is no '" + a.text("network") + "' in reach"); return; }
                      const std::string secret = a.has("password") ? a.text("password") : "";
                      if (n->security == "enterprise" && !n->saved) { r.fail("this network wants a user name and certificates; synos cannot set that up yet"); return; }
                      if (n->security == "password" && secret.empty() && !n->saved) { r.fail("password: this network needs one"); return; }
                      if (n->security == "password" && !secret.empty() && (secret.size() < 8 || secret.size() > 64)) { r.fail("password: it has 8 to 63 characters"); return; }
                      ask({"wifi.connect", n->name, n->security == "password" ? secret : "", true});
                  });
        s.command("wifi join", {svc::text("network").help("The name, exactly."), svc::text("password").key().optional()}, "Connect to a network that hides its name.", [this](const Args &a, Reply &r) {
            if (!ready(true, r)) return;
            const std::string n = a.text("network"), secret = a.has("password") ? a.text("password") : "";
            if (n.empty() || n.size() > 32) { r.fail("network: a name has 1 to 32 bytes"); return; }
            if (!secret.empty() && (secret.size() < 8 || secret.size() > 64)) { r.fail("password: it has 8 to 63 characters"); return; }
            ask({"wifi.connect", n, secret, true, true});
        });
        s.command("wifi disconnect", {}, "Leave the network. It is still known.", [this](const Args &, Reply &r) {
            if (!ready(true, r)) return;
            if (mNow.networks.empty() || !mNow.networks[0].connected) { r.fail("Wi-Fi is not connected"); return; }
            ask({"wifi.disconnect", mNow.networks[0].name, "", false});
        });
        s.command("wifi forget", {name}, "Forget a network and its password.", [this](const Args &a, Reply &r) {
            if (!ready(true, r)) return;
            const Network *n = network(a.text("network"));
            if (!n || !n->saved) { r.fail("network: '" + a.text("network") + "' is not known here"); return; }
            ask({"wifi.forget", n->name, "", false});
        });

        s.command("bluetooth", {on}, "Switch the Bluetooth radio.", [this](const Args &a, Reply &r) {
            if (!mNow.btReason.empty()) { r.fail(mNow.btReason); return; }
            ask({"bt.power", "", "", a.flag("on")});
        });
        s.command("bluetooth scan", {on}, "Look for devices, for half a minute at most.", [this](const Args &a, Reply &r) { if (ready(false, r)) ask({"bt.scan", "", "", a.flag("on")}); });
        const auto each = [&](const char *word, const char *op, const char *help, std::function<std::string(const Peer &)> refuses) {
            s.command(std::string("bluetooth ") + word, {device}, help, [this, op, refuses](const Args &a, Reply &r) {
                if (!ready(false, r)) return;
                const Peer *p = peer(a.text("device"));
                if (!p) { r.fail("device: there is no '" + a.text("device") + "'"); return; }
                const std::string no = refuses(*p);
                if (!no.empty()) { r.fail("device: " + p->name + " " + no); return; }
                ask({op, p->id, "", true});
            });
        };
        each("pair", "bt.pair", "Pair with a device and connect it.", [](const Peer &p) { return p.paired ? "is paired already" : ""; });
        each("connect", "bt.connect", "Connect a paired device.", [](const Peer &p) { return !p.paired ? "is not paired" : p.connected ? "is connected already" : ""; });
        each("disconnect", "bt.disconnect", "Disconnect a device. It stays paired.", [](const Peer &p) { return p.connected ? "" : "is not connected"; });
        each("remove", "bt.remove", "Forget a paired device.", [](const Peer &p) { return p.paired ? "" : "is not paired"; });
        s.command("bluetooth answer", {boolean("yes").help("on: yes, pair. off: no."), svc::text("code").key().optional().help("What the device shows, when pairing_kind is type.")}, "Answer what a device asks before it pairs.",
                  [this](const Args &a, Reply &r) {
                      if (mPrompt.id.empty()) { r.fail("no device asks anything"); return; }
                      if (a.flag("yes") && mPrompt.kind == "type" && !a.has("code")) { r.fail("code: the device shows one"); return; }
                      mBackend->ask({"bt.answer", mPrompt.id, a.has("code") ? a.text("code") : "", a.flag("yes")});
                  });
    }

    void NetService::took(const Snapshot &now)
    {
        const Snapshot was = mNow;
        const bool first = !mKnown;
        mNow = now;
        mKnown = true;
        const auto on = [](const Snapshot &s) { return !s.networks.empty() && s.networks[0].connected ? s.networks[0].name : std::string(); };
        const bool same = was.wifiReason == now.wifiReason && was.btReason == now.btReason && was.wifi == now.wifi && was.wifiScanning == now.wifiScanning && was.bt == now.bt &&
                          was.btScanning == now.btScanning && was.address == now.address && was.networks == now.networks && was.peers == now.peers;
        if (same && !first) return;
        svc.emit("changed");
        if (first) return;  // how it was before this service looked is not news
        if (on(was) != on(now))
        {
            if (!on(was).empty()) svc.emit("wifi.disconnected", {{"network", on(was)}});
            if (!on(now).empty()) svc.emit("wifi.connected", {{"network", on(now)}});
        }
        for (const Peer &p : now.peers)
        {
            bool before = false;
            for (const Peer &o : was.peers) before = before || (o.id == p.id && o.connected);
            if (p.connected && !before) svc.emit("bluetooth.connected", {{"id", p.id}, {"name", p.name}, {"kind", p.kind}});
        }
        for (const Peer &o : was.peers)
        {
            bool still = false;
            for (const Peer &p : now.peers) still = still || (o.id == p.id && p.connected);
            if (o.connected && !still) svc.emit("bluetooth.disconnected", {{"id", o.id}, {"name", o.name}});
        }
    }

    void NetService::heard(const Tell &t)
    {
        switch (t.what)
        {
        case Tell::What::State: took(t.state); break;
        case Tell::What::Prompt:
            mPrompt = t;
            svc.emit("pairing.asked", {{"id", t.id}, {"name", t.name}, {"kind", t.kind}, {"code", t.code}});
            break;
        case Tell::What::PromptOver:
            if (mPrompt.id.empty()) break;
            mPrompt = Tell{};
            svc.emit("pairing.over");
            break;
        case Tell::What::Done:
        {
            const bool wifi = t.ask.op.compare(0, 5, "wifi.") == 0;
            auto &work = wifi ? mWifiWork : mPeerWork;
            if (!t.ask.target.empty())
            {
                if (t.error.empty()) work.erase(t.ask.target);
                else work[t.ask.target] = {"", t.error, t.password};
            }
            if (!t.error.empty())
            {
                const Peer *p = wifi ? nullptr : peer(t.ask.target);
                svc.emit("failed", {{"what", t.ask.op}, {"target", p ? p->name : t.ask.target}, {"reason", t.error}});
            }
            svc.emit("changed");
            break;
        }
        }
    }
}
}
