#include "Audio.h"
#include <algorithm>
#include <cmath>
#include <ctime>

namespace arstro
{
namespace audio
{
    using svc::Args;
    using svc::Pairs;
    using svc::Reply;

    static constexpr auto kFresh = std::chrono::milliseconds(1000);      // a driver silent for longer has stopped
    static constexpr auto kXrunGap = std::chrono::milliseconds(100);     // at most ten xrun events a second

    static int64_t nanoseconds(std::chrono::steady_clock::time_point t) { return t.time_since_epoch() / std::chrono::nanoseconds(1); }
    static double rounded(double v) { return std::round(v * 100) / 100; }
    static std::string joined(const std::vector<std::string> &v, const char *with)
    {
        std::string o;
        for (const std::string &s : v) o += (o.empty() ? "" : with) + s;
        return o;
    }
    static bool startsWith(const std::string &s, const char *with) { return s.rfind(with, 0) == 0; }
    /** Is this very thing in there, and not only another one with its id? */
    template <class T> static bool has(const std::map<uint32_t, T> &in, const T &x)
    {
        const auto i = in.find(x.id);
        return i != in.end() && i->second.birth == x.birth;
    }
    static std::string kind(const Node &n)
    {
        const std::string &c = n.mediaClass;
        return startsWith(c, "Audio/Sink") ? "sink" : startsWith(c, "Audio/Source") ? "source" : startsWith(c, "Audio/Duplex") ? "duplex"
             : startsWith(c, "Stream/Output") ? "playback" : startsWith(c, "Stream/Input") ? "recording" : "filter";
    }
    static const Node *nodeNamed(const Graph &g, const std::string &name)
    {
        for (const auto &n : g.nodes)
            if (n.second.name == name) return &n.second;
        return nullptr;
    }

    Audio::Audio(svc::Service &s, const svc::Options &options, std::unique_ptr<Backend> backend)
        : svc(s), mOptions(options), mBackend(std::move(backend))
    {
        declareModel();
        declareCommands();
        mBackend->onChanged = [this] { changed(); };
        mBackend->onBlock = [this](const BlockReport &b) { block(b); };
        mBackend->onFailed = [this](const std::string &what, const std::string &why) {
            const auto p = std::find_if(mPending.begin(), mPending.end(), [&](const Pending &x) { return x.what == what; });
            if (p == mPending.end()) return;  // it was replaced or has already run out of time
            mPending.erase(p);
            svc.emit("request.failed", {{"what", what}, {"reason", why}});
        };

        s.onSet([this](const Args &changes, std::string &error) {
            for (const char *key : {"rate", "quantum"})
                if (changes.has(key) && !applyClock(key, changes.text(key), error)) return false;
            if (changes.has("watch_xruns"))
            {
                mDrivers.clear();  // a count that went on unseen is not news
                mBackend->watchBlocks(changes.flag("watch_xruns"));
            }
            return true;
        });
        s.onStart([this](std::string &) {
            // --once without --root touches no file (R-SVC-20).
            if (!mOptions.once || !mOptions.root.empty()) mRoutesFile = routesPath(mOptions.root);
            std::vector<std::string> bad;
            std::string error;
            if (!mRoutesFile.empty() && !loadRoutes(mRoutesFile, mRoutes, bad, error))
            {
                svc.fault(error + "; routes cannot be saved");
                mRoutesFile.clear();  // do not write over what could not be read
            }
            for (const std::string &b : bad) svc.fault(mRoutesFile + ": " + b);
            mBackend->watchBlocks(svc.flag("watch_xruns"));
            mBackend->start(svc);
            changed();
            svc.every(250, [this] { tick(); });
            return true;
        });
        s.onStop([this] { mBackend->stop(); });
    }

    Pairs Audio::fields(const Figure &f)
    {
        Pairs p{{"name", f.name}, {"kind", f.kind}, {"unit", f.unit}, {"how", f.how}};
        if (!f.value.empty()) p.insert(p.begin() + 2, {"value", f.value});
        return p;
    }

    // ── tables ───────────────────────────────────────────────────────────────────────────────

    void Audio::declareModel()
    {
        using namespace arstro::svc;
        const std::vector<std::string> rates{"auto", "44100", "48000", "88200", "96000", "192000"};
        const std::vector<std::string> quanta{"auto", "32", "64", "128", "256", "512", "1024", "2048"};
        svc.setting(choice("rate", rates).unit("Hz").def("auto").help("The sample rate asked of the whole graph. auto leaves it to PipeWire; rate_now is the one in force."));
        svc.setting(choice("quantum", quanta).unit("frames").def("auto").help("The buffer asked of the whole graph. auto leaves it to PipeWire; quantum_now is the one in force."));
        svc.setting(boolean("watch_xruns").def(true).help("Follow every block to count drop-outs and load. PipeWire then writes one small record for each block."));
        svc.setting(boolean("routes_auto").def(true).help("Connect remembered routes again when their device or program returns, and at start."));

        svc.field(choice("backend", {"pipewire", "pulseaudio", "fake", "none"}).help("What carries the sound."), [this] { return mBackend->name(); });
        svc.field(boolean("available").help("A sound graph is there and has been listed."), [this] { return mSeen.available; });
        svc.field(text("reason").optional().help("Why it is not available."), [this] { return mSeen.available ? std::string() : mSeen.reason; });
        svc.field(text("notice").optional().help("What is missing although the graph is there."), [this] { return notice(); });
        svc.field(boolean("read_only").help("Started with --read-only: every change is refused."), [this] { return mBackend->readOnly; });
        svc.field(integer("rate_now").unit("Hz").help("The sample rate in force."), [this] { return mClock.rate; });
        svc.field(integer("quantum_now").unit("frames").help("The buffer in force."), [this] { return mClock.quantum; });
        svc.field(choice("clock_from", {"running", "settings"}).help("running: read from blocks as they pass. settings: nothing runs (or nobody looks), so this is what PipeWire's settings say."),
                  [this] { return mClock.running ? "running" : "settings"; });
        svc.field(number("block_ms").unit("ms").help("One block: quantum_now / rate_now."),
                  [this] { return mClock.rate ? rounded(1000.0 * mClock.quantum / mClock.rate) : 0; });
        svc.field(number("latency_ms").unit("ms").help("Delay of the main output, computed, never heard. See latency_from."), [this] { return mClock.latency; });
        svc.field(choice("latency_from", {"device", "estimate"}).help("device: the output's driver reports it. estimate: it does not, so this is one block, the least it can be."),
                  [this] { return mClock.reported ? "device" : "estimate"; });
        svc.field(number("round_trip_ms").unit("ms").help("Main input plus main output, computed the same way. Converters and air are not in it."),
                  [this] { return mClock.roundTrip(); });
        svc.field(integer("xruns").help("Blocks that broke since the service started: the device ran dry, or a node had not finished in time."), [this] { return mXruns; });
        svc.field(boolean("xruns_measured").help("Whether anybody is counting. When false, xruns says nothing."),
                  [this] { return mSeen.available && mSeen.countsXruns && svc.flag("watch_xruns"); });
        svc.field(text("last_xrun").optional().help("Local time of the last one."), [this] { return mLastXrun; });
        svc.field(text("last_xrun_node").optional().help("Who had not finished when the block ended; the driver when everybody had."), [this] { return mLastXrunNode; });
        svc.field(number("load_percent").unit("%").transient().help("How much of a block's time the graph needs."),
                  [this] { const Driver *d = mainDriver(); return d ? rounded(100 * d->last.load) : 0; });
        svc.field(text("output").optional().help("The main output, by node name."), [this] { return mSeen.output; });
        svc.field(text("input").optional().help("The main input, by node name."), [this] { return mSeen.input; });
        svc.field(boolean("measuring").help("A measure is running."), [this] { return mMeasuring; });

        svc.list("devices", {integer("id"), text("name"), text("description"), text("profile").optional()}, "A sound card.", [this] {
            std::vector<Pairs> rows;
            for (const auto &d : mSeen.devices)
            {
                std::string active;
                for (const Profile &p : d.second.profiles)
                    if (p.index == d.second.profile) active = p.name;
                rows.push_back({{"id", d.first}, {"name", d.second.name}, {"description", d.second.description}, {"profile", active}});
            }
            return rows;
        });
        svc.list("profiles", {text("device"), text("name"), text("description"), boolean("active"), boolean("available")}, "A way a card can be used.", [this] {
            std::vector<Pairs> rows;
            for (const auto &d : mSeen.devices)
                for (const Profile &p : d.second.profiles)
                    rows.push_back({{"device", d.second.name}, {"name", p.name}, {"description", p.description}, {"active", p.index == d.second.profile}, {"available", p.available}});
            return rows;
        });
        svc.list("nodes", {integer("id"), text("name"), text("description"), choice("kind", {"sink", "source", "duplex", "playback", "recording", "filter"}),
                           text("class").optional().help("PipeWire's media.class."), text("device").optional(), integer("inputs"), integer("outputs").help("Without a sink's monitor ports."),
                           number("volume").optional().help("0 to 1, the slider's scale. Left out: it has none."), boolean("mute").optional(),
                           text("state").optional().transient(), text("error").optional()},
                 "Something that plays, records or passes sound.", [this] {
            std::vector<Pairs> rows;
            for (const auto &n : mSeen.nodes)
            {
                int in = 0, out = 0;
                for (const auto &p : mSeen.ports)
                    if (p.second.node == n.first && !p.second.monitor) ++(p.second.output ? out : in);
                const auto d = mSeen.devices.find(n.second.device);
                rows.push_back({{"id", n.first}, {"name", n.second.name}, {"description", n.second.description}, {"kind", kind(n.second)}, {"class", n.second.mediaClass},
                                {"device", d == mSeen.devices.end() ? std::string() : d->second.name}, {"inputs", in}, {"outputs", out},
                                {"state", n.second.state}, {"error", n.second.error}});
                if (!n.second.hasVolume) continue;
                rows.back().push_back({"volume", rounded(n.second.volume)});
                rows.back().push_back({"mute", n.second.mute});
            }
            return rows;
        });
        svc.list("ports", {integer("id"), text("name").help("node:port"), choice("direction", {"in", "out"}), text("channel").optional(), boolean("monitor")}, "One channel of a node.", [this] {
            std::vector<Pairs> rows;
            for (const auto &p : mSeen.ports)
                rows.push_back({{"id", p.first}, {"name", portName(mSeen, p.first)}, {"direction", p.second.output ? "out" : "in"}, {"channel", p.second.channel}, {"monitor", p.second.monitor}});
            return rows;
        });
        svc.list("links", {integer("id"), text("from"), text("to"), text("state").optional().transient()}, "A connection from an output port to an input port.", [this] {
            std::vector<Pairs> rows;
            for (const auto &l : mSeen.links)
                rows.push_back({{"id", l.first}, {"from", portName(mSeen, l.second.output)}, {"to", portName(mSeen, l.second.input)}, {"state", l.second.state}});
            return rows;
        });
        svc.list("routes", {text("from"), text("to"), choice("status", {"connected", "ready", "absent"}).help("ready: both ends are here but not connected.")}, "A remembered connection.", [this] {
            std::vector<Pairs> rows;
            for (const Route &r : mRoutes)
            {
                const uint32_t a = findPort(mSeen, r.from, true), b = findPort(mSeen, r.to, false);
                rows.push_back({{"from", r.from}, {"to", r.to}, {"status", !a || !b ? "absent" : linked(a, b) ? "connected" : "ready"}});
            }
            return rows;
        });
        svc.list("measurements", {text("name"), choice("kind", {"measured", "reported", "estimate", "unknown"}), number("value").optional().help("Left out when unknown."), text("unit").optional().help("Empty: a count."), text("how")},
                 "What the last measure found. measured: seen happening. reported: the device's driver says so. estimate: arithmetic.", [this] {
            std::vector<Pairs> rows;
            for (const Figure &f : mFigures) rows.push_back(fields(f));
            return rows;
        });

        svc.event("available.changed", {boolean("available"), text("reason").optional()}, "The sound graph came or went. Read the state again.");
        svc.event("device.added", {integer("id"), text("name")}, "A sound card was plugged in.");
        svc.event("device.removed", {integer("id"), text("name")}, "A sound card is gone.");
        svc.event("profile.changed", {text("device"), text("profile").optional()}, "A card is used in another way.");
        svc.event("node.added", {integer("id"), text("name")}, "A node appeared. Its ports may follow.");
        svc.event("node.removed", {integer("id"), text("name")}, "A node is gone.");
        svc.event("link.added", {integer("id"), text("from"), text("to")}, "Two ports are connected, by whoever did it.");
        svc.event("link.removed", {integer("id"), text("from"), text("to")}, "A connection is gone.");
        svc.event("output.changed", {text("node").optional()}, "Another main output.");
        svc.event("input.changed", {text("node").optional()}, "Another main input.");
        svc.event("volume.changed", {text("node"), number("volume"), boolean("mute")}, "Volume or mute of a node.");
        svc.event("clock.changed", {integer("rate"), integer("quantum"), number("latency_ms"), choice("from", {"running", "settings"})}, "The rate, the buffer or the delay in force.");
        svc.event("xrun", {text("node"), text("driver"), integer("count"), integer("total")}, "Drop-outs. Several within 100 ms are one event with their count.");
        svc.event("route.restored", {text("from"), text("to")}, "A remembered route is connected again.");
        svc.event("route.skipped", {text("from"), text("to"), text("reason")}, "A remembered route could not be connected.");
        svc.event("request.failed", {text("what"), text("reason")}, "Something that was asked for did not happen.");
        svc.event("measure.done", {number("seconds"), integer("blocks"), integer("xruns").optional(), number("busy_max_ms").optional()}, "A measure ended; the list measurements has it all. No xruns: nothing was running or nobody counted.");
    }

    void Audio::declareCommands()
    {
        using namespace arstro::svc;
        const std::string asked = " The answer ok means asked: the event says that it happened, or request.failed.";
        svc.command("output", {text("node").help("A node's name or id.")}, "Choose the main output." + asked, [this](const Args &a, Reply &r) { setDefault(true, a, r); });
        svc.command("input", {text("node").help("A node's name or id.")}, "Choose the main input." + asked, [this](const Args &a, Reply &r) { setDefault(false, a, r); });
        svc.command("link", {text("from").help("node or node:port; a node by name or id."), text("to")},
                    "Connect an output to an input; node to node goes channel to channel, one channel goes to all. A loop is refused. An input to an output monitors it." + asked,
                    [this](const Args &a, Reply &r) { link(a, r); });
        svc.command("unlink", {text("from").help("As in link."), text("to")}, "Take the connections between them away." + asked, [this](const Args &a, Reply &r) { unlink(a, r); });
        svc.command("volume", {text("node"), number("volume").range(0, 1)}, "Volume of a node on the slider's scale." + asked, [this](const Args &a, Reply &r) {
            const Node *n = findNode(a.text("node"), r);
            if (!n) return;
            if (!n->hasVolume) { r.fail("'" + n->name + "' has no volume of its own"); return; }
            std::string e;
            const uint32_t id = n->id;
            const double v = a.number("volume");
            const std::string what = "volume " + n->name;
            if (!request({what, [id, v](const Graph &g) { const auto x = g.nodes.find(id); return x != g.nodes.end() && std::fabs(x->second.volume - v) < 0.01; }, {}},
                         [&](std::string &err) { return mBackend->setVolume(what, id, v, err); }, e)) r.fail(e);
        });
        svc.command("mute", {text("node"), boolean("on")}, "Silence a node, or not." + asked, [this](const Args &a, Reply &r) {
            const Node *n = findNode(a.text("node"), r);
            if (!n) return;
            if (!n->hasVolume) { r.fail("'" + n->name + "' has no volume of its own"); return; }
            std::string e;
            const uint32_t id = n->id;
            const bool on = a.flag("on");
            const std::string what = "mute " + n->name;
            if (!request({what, [id, on](const Graph &g) { const auto x = g.nodes.find(id); return x != g.nodes.end() && x->second.mute == on; }, {}},
                         [&](std::string &err) { return mBackend->setMute(what, id, on, err); }, e)) r.fail(e);
        });
        svc.command("profile", {text("device").help("A card's name or id."), text("name").help("One from the list profiles.")}, "Use a card in another way." + asked, [this](const Args &a, Reply &r) {
            if (!present(r)) return;
            const std::string want = a.text("device"), name = a.text("name");
            const Device *d = nullptr;
            for (const auto &x : mSeen.devices)
                if (x.second.name == want || std::to_string(x.first) == want) { d = &x.second; break; }
            if (!d) { r.fail("there is no device '" + want + "'"); return; }
            std::vector<std::string> legal;
            const Profile *p = nullptr;
            for (const Profile &x : d->profiles)
            {
                legal.push_back(x.name);
                if (x.name == name) p = &x;
            }
            if (!p) { r.fail("'" + d->name + "' has no profile '" + name + "'; it has " + (legal.empty() ? "none" : joined(legal, ", "))); return; }
            if (!p->available) { r.fail("the profile '" + name + "' of '" + d->name + "' is not available now"); return; }
            std::string e;
            const uint32_t id = d->id;
            const int index = p->index;
            const std::string what = "profile " + d->name;
            if (!request({what, [id, index](const Graph &g) { const auto x = g.devices.find(id); return x != g.devices.end() && x->second.profile == index; }, {}},
                         [&](std::string &err) { return mBackend->setProfile(what, id, index, err); }, e)) r.fail(e);
        });
        svc.command("routes save", {}, "Remember the connections there are now, by name. Routes whose device or program is away are kept.", [this](const Args &, Reply &r) { routesSave(r); });
        svc.command("routes restore", {}, "Connect every remembered route whose two ends are here.", [this](const Args &, Reply &r) {
            if (!present(r)) return;
            if (mBackend->readOnly) { r.fail("synos-audio runs with --read-only"); return; }
            for (const std::string &l : reconnect(mSeen.ports)) r.line(l);
        });
        svc.command("routes clear", {}, "Forget every remembered route. No connection is taken away.", [this](const Args &, Reply &r) {
            std::string e;
            if (!mRoutesFile.empty() && !saveRoutes(mRoutesFile, {}, e)) { r.fail(e); return; }
            mRoutes.clear();
        });
        // A query: it only watches, so an agent may still measure when Live mode lets it change nothing.
        svc.query("measure", {integer("seconds").key().unit("s").range(0, 60).def(2).help("How long to watch; 0 gives the figures that need no watching.")},
                    "What can be known about delay and drop-outs, each figure with its kind. The answer has what is known at once; measure.done and the list measurements have the rest.",
                    [this](const Args &a, Reply &r) { measure(a, r); });
    }

    // ── the graph changed ────────────────────────────────────────────────────────────────────

    void Audio::changed()
    {
        // Restoring a route changes the graph from in here: go round again instead of deeper.
        if (mComparing) { mAgain = true; return; }
        mComparing = true;
        do
        {
            mAgain = false;
            const Graph was = std::move(mSeen);
            mSeen = mBackend->graph();
            compare(was, mSeen);
            settle();
        } while (mAgain);
        mComparing = false;
    }

    void Audio::compare(const Graph &was, const Graph &now)
    {
        if (was.available != now.available)
        {
            mPending.clear();
            mDrivers.clear();
            mClock = clockNow();
            svc.emit("available.changed", {{"available", now.available}, {"reason", now.available ? std::string() : now.reason}});
            if (!now.available || mBackend->readOnly) return;
            // A new PipeWire has forgotten what was asked. `auto` asks nothing (R-AUDIO-4).
            for (const char *key : {"rate", "quantum"})
            {
                std::string error;
                if (svc.text(key) != "auto" && !applyClock(key, svc.text(key), error)) svc.fault(std::string(key) + " is not applied: " + error);
            }
            if (svc.flag("routes_auto")) reconnect(now.ports);
            return;
        }
        if (!now.available) return;

        for (const auto &l : was.links)
            if (!has(now.links, l.second)) svc.emit("link.removed", {{"id", l.first}, {"from", portName(was, l.second.output)}, {"to", portName(was, l.second.input)}});
        for (const auto &n : was.nodes)
            if (!has(now.nodes, n.second)) svc.emit("node.removed", {{"id", n.first}, {"name", n.second.name}});
        for (const auto &d : was.devices)
            if (!has(now.devices, d.second)) svc.emit("device.removed", {{"id", d.first}, {"name", d.second.name}});
        for (const auto &d : now.devices)
        {
            const auto old = was.devices.find(d.first);
            if (!has(was.devices, d.second)) svc.emit("device.added", {{"id", d.first}, {"name", d.second.name}});
            else if (old->second.profile != d.second.profile)
                for (const Profile &p : d.second.profiles)
                    if (p.index == d.second.profile) svc.emit("profile.changed", {{"device", d.second.name}, {"profile", p.name}});
        }
        for (const auto &n : now.nodes)
        {
            const auto old = was.nodes.find(n.first);
            if (!has(was.nodes, n.second)) svc.emit("node.added", {{"id", n.first}, {"name", n.second.name}});
            else if (n.second.hasVolume && old->second.hasVolume && (old->second.volume != n.second.volume || old->second.mute != n.second.mute))
                svc.emit("volume.changed", {{"node", n.second.name}, {"volume", rounded(n.second.volume)}, {"mute", n.second.mute}});
        }
        for (const auto &l : now.links)
            if (!has(was.links, l.second)) svc.emit("link.added", {{"id", l.first}, {"from", portName(now, l.second.output)}, {"to", portName(now, l.second.input)}});
        if (was.output != now.output) svc.emit("output.changed", {{"node", now.output}});
        if (was.input != now.input) svc.emit("input.changed", {{"node", now.input}});
        refreshClock();

        std::map<uint32_t, Port> fresh;
        for (const auto &p : now.ports)
            if (!has(was.ports, p.second)) fresh.insert(p);
        if (!fresh.empty() && svc.flag("routes_auto") && !mBackend->readOnly) reconnect(fresh);
    }

    void Audio::settle()
    {
        std::vector<Pending> done;
        for (auto p = mPending.begin(); p != mPending.end();)
        {
            if (!p->done(mSeen)) { ++p; continue; }
            done.push_back(std::move(*p));
            p = mPending.erase(p);
        }
        for (const Pending &p : done)
            if (p.route) svc.emit("route.restored", {{"from", portName(mSeen, p.output)}, {"to", portName(mSeen, p.input)}});
    }

    std::vector<std::string> Audio::reconnect(const std::map<uint32_t, Port> &ports)
    {
        std::vector<std::string> said;
        for (const Route &r : mRoutes)
        {
            const uint32_t a = findPort(mSeen, r.from, true), b = findPort(mSeen, r.to, false);
            if (!a || !b || (!ports.count(a) && !ports.count(b)) || linked(a, b)) continue;
            std::string error;
            if (connect(a, b, true, error)) said.push_back("asked " + r.from + " -> " + r.to);
            else
            {
                said.push_back("skipped " + r.from + " -> " + r.to + ": " + error);
                svc.emit("route.skipped", {{"from", r.from}, {"to", r.to}, {"reason", error}});
            }
        }
        return said;
    }

    // ── rate, buffer, delay ──────────────────────────────────────────────────────────────────

    const Audio::Driver *Audio::mainDriver() const
    {
        const Node *out = nodeNamed(mSeen, mSeen.output);
        const auto now = Time::now();
        const Driver *best = nullptr;
        for (const auto &d : mDrivers)
        {
            const auto &f = d.second.last.followers;
            if (now - d.second.at > kFresh + mBackend->blockDelay()) continue;
            if (out && (d.first == out->id || std::find(f.begin(), f.end(), out->id) != f.end())) return &d.second;
            if (!best || f.size() > best->last.followers.size()) best = &d.second;
        }
        return best;
    }

    Audio::ClockNow Audio::clockNow() const
    {
        ClockNow c;
        if (!mSeen.available) return c;
        const Clock &s = mSeen.clock;
        c.rate = s.forcedRate ? s.forcedRate : s.rate;
        c.quantum = s.forcedQuantum ? s.forcedQuantum : s.quantum;
        if (const Driver *d = mainDriver())
        {
            c.running = true;
            c.rate = d->last.rate;
            c.quantum = d->last.quantum;
        }
        const auto delay = [&](const std::string &name, bool output, bool &reported) {
            double ms = 0;
            const Node *n = nodeNamed(mSeen, name);
            for (const auto &p : mSeen.ports)
                if (n && p.second.node == n->id && p.second.output != output && !p.second.monitor && p.second.latency.known())
                {
                    reported = true;
                    ms = std::max(ms, p.second.latency.ms(c.rate, c.quantum));
                }
            return rounded(reported ? ms : c.rate ? 1000.0 * c.quantum / c.rate : 0);
        };
        c.latency = delay(mSeen.output, true, c.reported);
        c.input = delay(mSeen.input, false, c.inputReported);
        return c;
    }

    void Audio::refreshClock()
    {
        const ClockNow c = clockNow();
        if (c == mClock) return;
        mClock = c;
        svc.emit("clock.changed", {{"rate", c.rate}, {"quantum", c.quantum}, {"latency_ms", c.latency}, {"from", c.running ? "running" : "settings"}});
    }

    bool Audio::applyClock(const char *key, const std::string &value, std::string &error)
    {
        if (!mSeen.available) { error = "there is no sound graph: " + mSeen.reason; return false; }
        const bool rate = std::string(key) == "rate";
        const int v = value == "auto" ? 0 : std::stoi(value);
        const std::string what = std::string("set ") + key;
        return request({what, [rate, v](const Graph &g) { return (rate ? g.clock.forcedRate : g.clock.forcedQuantum) == v; }, {}},
                       [&](std::string &e) { return mBackend->setClock(what, rate ? v : -1, rate ? -1 : v, e); }, error);
    }

    std::string Audio::notice() const
    {
        if (!mSeen.available) return "";
        std::vector<std::string> n;
        bool hardware = !mSeen.devices.empty();
        for (const auto &x : mSeen.nodes) hardware = hardware || startsWith(x.second.mediaClass, "Audio/");
        const bool pulse = std::string(mBackend->name()) == "pulseaudio";
        if (!hardware) n.push_back((pulse ? std::string("PulseAudio") : std::string("PipeWire")) + " has no sound card or sink; another sound server may hold the card, or the session manager has sound switched off");
        if (!mSeen.hasDefaults) n.push_back("nobody keeps a main output and input; that is the work of a session manager such as wireplumber");
        if (pulse) n.push_back("PulseAudio carries the sound: it chooses the rate and the buffer by itself and counts no drop-outs");
        else if (!mSeen.countsXruns) n.push_back("PipeWire offers no profiler, so drop-outs are not counted");
        return joined(n, ". ");
    }

    // ── blocks and drop-outs ─────────────────────────────────────────────────────────────────

    void Audio::block(const BlockReport &b)
    {
        const auto old = mDrivers.find(b.driver);
        const bool known = old != mDrivers.end();
        // Two ways to break a block: the device ran dry (its driver counts those since it exists, so the first
        // count is only where ours starts), or a node had not finished in time (no count, only its status).
        const int64_t more = known ? std::max<int64_t>(b.xruns - old->second.last.xruns, b.unfinished.empty() ? 0 : 1) : 0;
        const bool clock = !known || old->second.last.rate != b.rate || old->second.last.quantum != b.quantum || !mClock.running;
        if (more > 0)
        {
            mXruns += more;
            mUnreported += more;
            mLastXrunNode = b.unfinished.empty() ? b.driverName : joined(b.unfinished, ",");
            mLastXrunDriver = b.driverName;
            // The report may be a second old; the drop-out was when its block began.
            const std::time_t t = std::time(nullptr) - (nanoseconds(Time::now()) - b.at) / 1000000000;
            std::tm tm{};
            char when[32];
            std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", localtime_r(&t, &tm));
            mLastXrun = when;
        }
        mDrivers[b.driver] = {b, Time::now()};
        if (clock) refreshClock();
        if (mMeasuring && b.at > mMeasureUntil) mWindowOver = true;
        else if (mMeasuring && b.at >= mMeasureFrom && mainDriver() == &mDrivers[b.driver])
        {
            ++mBlocks;
            mBlockXruns += more;
            mBusySum += b.busyMs;
            mBusyMax = std::max(mBusyMax, b.busyMs);
        }
        reportXruns();
    }
    void Audio::reportXruns()
    {
        if (!mUnreported || Time::now() - mReportedAt < kXrunGap) return;
        mReportedAt = Time::now();
        const int64_t n = mUnreported;
        mUnreported = 0;
        svc.emit("xrun", {{"node", mLastXrunNode}, {"driver", mLastXrunDriver}, {"count", n}, {"total", mXruns}});
    }

    void Audio::tick()
    {
        const auto now = Time::now();
        std::vector<std::string> late;
        for (auto p = mPending.begin(); p != mPending.end();)
        {
            if (p->until > now) { ++p; continue; }
            late.push_back(p->what);
            p = mPending.erase(p);
        }
        for (const std::string &what : late) svc.emit("request.failed", {{"what", what}, {"reason", "not confirmed in " + std::to_string(confirmMs) + " ms"}});
        for (auto d = mDrivers.begin(); d != mDrivers.end();)
            d = mSeen.available && now - d->second.at < std::chrono::seconds(60) ? std::next(d) : mDrivers.erase(d);
        reportXruns();
        if (mSeen.available) refreshClock();
        if (mMeasuring && nanoseconds(now) >= mMeasureUntil + (mWindowOver ? 0 : mBackend->blockDelay() / std::chrono::nanoseconds(1))) measured();
    }

    // ── commands ─────────────────────────────────────────────────────────────────────────────

    bool Audio::present(Reply &r) const
    {
        if (!mSeen.available) r.fail("there is no sound graph: " + mSeen.reason);
        return mSeen.available;
    }

    bool Audio::request(Pending p, const std::function<bool(std::string &)> &run, std::string &error)
    {
        const std::string what = p.what;
        const auto forget = [&] {
            mPending.erase(std::remove_if(mPending.begin(), mPending.end(), [&](const Pending &x) { return x.what == what; }), mPending.end());
        };
        forget();
        p.until = Time::now() + std::chrono::milliseconds(confirmMs);
        mPending.push_back(std::move(p));
        if (!run(error)) { forget(); return false; }
        if (!mComparing) settle();  // it may have been so already
        return true;
    }

    const Node *Audio::findNode(const std::string &t, Reply &r) const
    {
        if (!present(r)) return nullptr;
        std::vector<const Node *> found;
        for (const auto &n : mSeen.nodes)
            if (n.second.name == t) found.push_back(&n.second);
        if (found.empty())
            for (const auto &n : mSeen.nodes)
                if (std::to_string(n.first) == t) found.push_back(&n.second);
        if (found.size() == 1) return found[0];
        std::string ids;
        for (const Node *n : found) ids += (ids.empty() ? "" : ", ") + std::to_string(n->id);
        r.fail(found.empty() ? "there is no node '" + t + "'" : "'" + t + "' is " + std::to_string(found.size()) + " nodes; use an id: " + ids);
        return nullptr;
    }

    bool Audio::ends(const std::string &t, bool output, std::vector<uint32_t> &ports, std::string &error) const
    {
        const char *direction = output ? "output" : "input";
        const auto portsOf = [&](uint32_t node) {
            std::vector<uint32_t> own, monitor;
            for (const auto &p : mSeen.ports)
                if (p.second.node == node && p.second.output == output) (p.second.monitor ? monitor : own).push_back(p.first);
            return own.empty() ? monitor : own;
        };
        const auto nodes = [&](const std::string &name) {
            std::vector<uint32_t> found;
            for (const auto &n : mSeen.nodes)
                if (n.second.name == name) found.push_back(n.first);
            if (found.empty())
                for (const auto &n : mSeen.nodes)
                    if (std::to_string(n.first) == name) found.push_back(n.first);
            // Two programs may share a name; often only one of them has this side.
            if (found.size() > 1)
            {
                std::vector<uint32_t> fit;
                for (const uint32_t id : found)
                    if (!portsOf(id).empty()) fit.push_back(id);
                if (!fit.empty()) found = fit;
            }
            return found;
        };
        const auto single = [&](const std::vector<uint32_t> &found, const std::string &name) {
            if (found.size() < 2) return true;
            error = "'" + name + "' is " + std::to_string(found.size()) + " nodes; use an id:";
            for (const uint32_t id : found) error += " " + std::to_string(id);
            return false;
        };

        std::vector<uint32_t> found = nodes(t);
        if (!found.empty())
        {
            if (!single(found, t)) return false;
            ports = portsOf(found[0]);
            if (ports.empty()) error = "'" + t + "' has no " + direction + "s";
            return !ports.empty();
        }
        const size_t colon = t.rfind(':');
        if (colon != std::string::npos) found = nodes(t.substr(0, colon));
        if (found.empty()) { error = "there is no node or port '" + t + "'"; return false; }
        if (!single(found, t.substr(0, colon))) return false;
        const std::string name = t.substr(colon + 1);
        bool other = false;
        for (const auto &p : mSeen.ports)
            if (p.second.node == found[0] && p.second.name == name)
            {
                if (p.second.output == output) { ports = {p.first}; return true; }
                other = true;
            }
        error = other ? "'" + t + "' is not an " + direction : "there is no port '" + name + "' on '" + t.substr(0, colon) + "'";
        return false;
    }

    bool Audio::linked(uint32_t output, uint32_t input) const
    {
        for (const auto &l : mSeen.links)
            if (l.second.output == output && l.second.input == input) return true;
        for (const Pending &p : mPending)
            if (p.output == output && p.input == input) return true;
        return false;
    }

    std::string Audio::loop(uint32_t outputNode, uint32_t inputNode) const
    {
        std::vector<Edge> coming;
        for (const Pending &p : mPending)
        {
            const auto a = mSeen.ports.find(p.output), b = mSeen.ports.find(p.input);
            if (a != mSeen.ports.end() && b != mSeen.ports.end()) coming.push_back({a->second.node, b->second.node});
        }
        std::vector<std::string> names;
        for (const uint32_t id : loopBy(mSeen, coming, outputNode, inputNode)) names.push_back(mSeen.nodes.at(id).name);
        return names.empty() ? "" : "that would make a loop: " + joined(names, " -> ");
    }

    bool Audio::connect(uint32_t output, uint32_t input, bool route, std::string &error)
    {
        error = loop(mSeen.ports.at(output).node, mSeen.ports.at(input).node);
        if (!error.empty()) return false;
        const std::string what = "link " + portName(mSeen, output) + " " + portName(mSeen, input);
        Pending p{what, [output, input](const Graph &g) {
                      for (const auto &l : g.links)
                          if (l.second.output == output && l.second.input == input) return true;
                      return false;
                  }, {}, output, input, route};
        return request(std::move(p), [&](std::string &e) { return mBackend->link(what, output, input, e); }, error);
    }

    void Audio::link(const Args &a, Reply &r)
    {
        if (!present(r)) return;
        std::vector<uint32_t> from, to;
        std::string error;
        if (!ends(a.text("from"), true, from, error) || !ends(a.text("to"), false, to, error)) { r.fail(error); return; }
        error = loop(mSeen.ports.at(from[0]).node, mSeen.ports.at(to[0]).node);
        if (!error.empty()) { r.fail(error); return; }

        std::vector<std::pair<uint32_t, uint32_t>> pairs;
        const auto sameChannel = [&](uint32_t out) {
            for (const uint32_t in : to)
                if (!mSeen.ports.at(out).channel.empty() && mSeen.ports.at(in).channel == mSeen.ports.at(out).channel) return in;
            return 0u;
        };
        if (from.size() == 1 || to.size() == 1)
        {
            for (const uint32_t o : from)
                for (const uint32_t i : to) pairs.emplace_back(o, i);
        }
        else
        {
            const size_t n = std::min(from.size(), to.size());
            bool named = true;
            for (size_t i = 0; i < n; ++i) named = named && sameChannel(from[i]);
            for (size_t i = 0; i < n; ++i) pairs.emplace_back(from[i], named ? sameChannel(from[i]) : to[i]);
        }
        pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [&](const auto &p) { return linked(p.first, p.second); }), pairs.end());
        if (pairs.empty()) { r.fail("'" + a.text("from") + "' and '" + a.text("to") + "' are already linked"); return; }
        for (const auto &p : pairs)
            if (!connect(p.first, p.second, false, error)) { r.fail(error); return; }
    }

    void Audio::unlink(const Args &a, Reply &r)
    {
        if (!present(r)) return;
        std::vector<uint32_t> from, to, found;
        std::string error;
        if (!ends(a.text("from"), true, from, error) || !ends(a.text("to"), false, to, error)) { r.fail(error); return; }
        for (const auto &l : mSeen.links)
            if (std::count(from.begin(), from.end(), l.second.output) && std::count(to.begin(), to.end(), l.second.input)) found.push_back(l.first);
        if (found.empty()) { r.fail("'" + a.text("from") + "' and '" + a.text("to") + "' are not linked"); return; }
        for (const uint32_t id : found)
        {
            const Link l = mSeen.links.at(id);
            const std::string what = "unlink " + portName(mSeen, l.output) + " " + portName(mSeen, l.input);
            if (!request({what, [id](const Graph &g) { return !g.links.count(id); }, {}}, [&](std::string &e) { return mBackend->unlink(what, id, e); }, error))
            { r.fail(error); return; }
        }
    }

    void Audio::setDefault(bool output, const Args &a, Reply &r)
    {
        const Node *n = findNode(a.text("node"), r);
        if (!n) return;
        const std::string k = kind(*n), name = n->name;
        if (k != "duplex" && k != (output ? "sink" : "source")) { r.fail("'" + name + "' is a " + k + ", not " + (output ? "an output" : "an input")); return; }
        if (!mSeen.hasDefaults) { r.fail("nobody keeps a main output and input here; that is the work of a session manager such as wireplumber"); return; }
        std::string error;
        const std::string what = output ? "output" : "input";
        if (!request({what, [output, name](const Graph &g) { return (output ? g.output : g.input) == name; }, {}},
                     [&](std::string &e) { return mBackend->setDefault(what, output, name, e); }, error)) r.fail(error);
    }

    void Audio::routesSave(Reply &r)
    {
        if (!present(r)) return;
        if (mRoutesFile.empty()) { r.fail("there is no file to keep routes in (--once without --root, or it could not be read)"); return; }
        std::vector<Route> keep;
        for (const Route &x : mRoutes)
            if (!findPort(mSeen, x.from, true) || !findPort(mSeen, x.to, false)) keep.push_back(x);
        const size_t away = keep.size();
        for (const auto &l : mSeen.links)
        {
            const Route x{portName(mSeen, l.second.output), portName(mSeen, l.second.input)};
            if (std::find(keep.begin(), keep.end(), x) == keep.end()) keep.push_back(x);
        }
        std::string error;
        if (!saveRoutes(mRoutesFile, keep, error)) { r.fail(error); return; }
        r.line("saved=" + std::to_string(keep.size() - away) + " kept_absent=" + std::to_string(away));
        mRoutes = std::move(keep);
    }

    // ── measure ──────────────────────────────────────────────────────────────────────────────

    void Audio::measure(const Args &a, Reply &r)
    {
        if (!present(r)) return;
        if (mMeasuring) { r.fail("a measure is already running"); return; }
        const ClockNow &c = mClock;
        const std::string from = c.running ? "read from the running graph" : "from PipeWire's settings; nothing runs";
        const auto ms = [](double v) { return svc::Value(rounded(v)).text; };
        mFigures = {{"block", "estimate", ms(c.rate ? 1000.0 * c.quantum / c.rate : 0), "ms", std::to_string(c.quantum) + " frames / " + std::to_string(c.rate) + " Hz, " + from},
                    {"output", c.reported ? "reported" : "estimate", ms(c.latency), "ms", c.reported ? "the main output's driver" : "one block; no output device reports its delay"},
                    {"input", c.inputReported ? "reported" : "estimate", ms(c.input), "ms", c.inputReported ? "the main input's driver" : "one block; no input device reports its delay"},
                    {"round_trip", "estimate", ms(c.roundTrip()), "ms", "input + output; without converters and air"},
                    {"cable", "unknown", "", "ms", "only a cable from an output to an input shows the real delay: synos-tone --ping"}};
        for (const Figure &f : mFigures) r.record("measurements", fields(f));
        const int64_t seconds = a.integer("seconds");
        if (!seconds) return;
        mMeasuring = true;
        mWindowOver = false;
        mMeasureFrom = nanoseconds(Time::now());
        mMeasureUntil = mMeasureFrom + seconds * 1000000000;
        mBlocks = mBlockXruns = 0;
        mBusySum = mBusyMax = 0;
    }

    void Audio::measured()
    {
        mMeasuring = false;
        const double seconds = (double)(mMeasureUntil - mMeasureFrom) / 1e9;
        const bool counted = mSeen.countsXruns && svc.flag("watch_xruns");
        const std::string over = "over " + svc::Value(seconds).text + " s";
        const auto add = [&](const char *name, const std::string &value, const char *unit) {
            if (mBlocks) mFigures.push_back({name, "measured", value, unit, over});
            else mFigures.push_back({name, "unknown", "", unit, counted ? "nothing was running " + over : "blocks are not watched: set watch_xruns=true"});
        };
        add("blocks", std::to_string(mBlocks), "");
        add("xruns", std::to_string(mBlockXruns), "");
        add("busy_mean", svc::Value(mBlocks ? std::round(mBusySum / mBlocks * 1000) / 1000 : 0).text, "ms");
        add("busy_max", svc::Value(std::round(mBusyMax * 1000) / 1000).text, "ms");
        Pairs e{{"seconds", seconds}, {"blocks", mBlocks}};
        if (mBlocks) { e.push_back({"xruns", mBlockXruns}); e.push_back({"busy_max_ms", std::round(mBusyMax * 1000) / 1000}); }
        svc.emit("measure.done", e);
    }
}
}
