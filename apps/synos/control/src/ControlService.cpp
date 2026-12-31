#include "ControlService.h"
#include "svc/Paths.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <unistd.h>

namespace arstro
{
namespace control
{
    using namespace arstro::svc;
    using clock::monotonicNs;

    static const char *const kClockNode = "synos-clock";     // stands for the machine's clock in a loop
    static const char *const kTakenAway = "another program disconnected it";
    static std::string noteName(int n)
    {
        static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        return names[n % 12] + std::to_string(n / 12 - 1);
    }
    /** The names every keyboard's manual uses; the others go by their number. */
    static std::string controlName(Kind k, int n)
    {
        if (k == Kind::Program) return "Program";
        if (k == Kind::Pressure) return "Pressure";
        if (k == Kind::Bend) return "Pitch bend";
        static const std::map<int, const char *> names{{0, "Bank"}, {1, "Modulation"}, {2, "Breath"}, {4, "Foot pedal"}, {5, "Glide time"}, {6, "Data entry"}, {7, "Volume"}, {8, "Balance"}, {10, "Pan"}, {11, "Expression"},
            {32, "Bank, fine"}, {64, "Sustain pedal"}, {65, "Glide"}, {66, "Sostenuto pedal"}, {67, "Soft pedal"}, {71, "Resonance"}, {72, "Release"}, {73, "Attack"}, {74, "Cutoff"}, {75, "Decay"}, {91, "Reverb"}, {93, "Chorus"},
            {120, "All sound off"}, {121, "Reset controllers"}, {123, "All notes off"}};
        const auto i = names.find(n);
        return i == names.end() ? "Controller " + std::to_string(n) : i->second;
    }

    static constexpr int kMonitorBurst = 20, kMonitorMs = 200;  // 100 messages a second

    ControlService::ControlService(Service &s, const Options &o, const Choice &c) : svc(s), mOptions(o), mChoice(c)
    {
        s.field(boolean("available").help("MIDI devices can be used."), [this] { return mReason.empty(); });
        s.field(svc::text("reason").optional().help("Why not."), [this] { return mReason; });
        s.field(choice("backend", {"alsa", "fake", "none"}), [this] { return mBackend ? mBackend->name() : "none"; });
        s.field(svc::text("clock_out").optional().help("The ports that get MIDI clock, with ', ' between them. Empty: none."), [this] { return clockOutText(); });
        s.field(svc::text("clock_in").optional().help("The port whose MIDI clock goes to synos-clock. Empty: none."), [this] { return mClockIn; });
        s.field(svc::text("clock_in_reason").optional().transient().help("Why no tempo comes from it now."), [this] { return clockInReason(); });
        s.field(boolean("clock_running").transient().help("There is a synos-clock to follow. Looked for only while clock_out has a port."), [this] { return mOut.following(); });
        s.field(integer("clock_ticks").transient().help("Ticks sent since the start."), [this] { return mOut.ticks(); });
        const auto late = [this](bool most) { double rms, max; mOut.lateness(rms, max); return std::round((most ? max : rms) * 10) / 10; };
        s.field(number("clock_late_us").unit("us").transient().help("How late the last 256 ticks left (RMS)."), [late] { return late(false); });
        s.field(number("clock_late_max_us").unit("us").transient().help("The same, the worst one."), [late] { return late(true); });
        s.field(boolean("rt_granted").help("The clock-out thread has real-time scheduling."), [this] { return mOut.rt().granted; });
        s.field(svc::text("rt_reason").optional().help("Why not. Everything works, but a tick may be later."), [this] { return mOptions.once ? "a --once run has no clock thread" : mOut.rt().reason; });
        s.field(svc::text("monitor_port").optional().help("What is being watched: a port, or all. Empty: nothing."), [this] { return !mMonitor ? "" : mMonitorPort.empty() ? "all" : mMonitorPort; });

        s.list("ports", {svc::text("id"), svc::text("name"), choice("direction", {"in", "out", "both"}).help("in gives MIDI to this machine, out takes it.")},
               "A MIDI port that can be connected. A second one with the same name is called 'name #2'.", [this] {
                   std::vector<Pairs> rows;
                   for (const NamedPort &p : mPorts) rows.push_back({{"id", p.id}, {"name", p.name}, {"direction", p.direction()}});
                   return rows;
               });
        s.list("routes", {svc::text("from"), svc::text("to"), boolean("active").help("Connected now."), boolean("mine").help("Made here. false: by another program, and never changed."), svc::text("reason").optional().help("Why it is not active.")},
               "A connection, by the names of its ports.", [this] { return routeRows(); });

        s.list("playing", {svc::text("port"), integer("channel"), integer("note"), svc::text("name").help("C4 is note 60."), integer("velocity")}, "A key that is down, on a port that is watched (monitor on). Lowest first.", [this] {
            std::vector<Pairs> rows;
            for (const auto &h : mHeld) rows.push_back({{"port", h.first.port}, {"channel", h.first.channel}, {"note", h.first.number}, {"name", noteName(h.first.number)}, {"velocity", h.second}});
            return rows;
        });
        s.list("controls", {svc::text("port"), integer("channel"), choice("type", {"cc", "program", "pressure", "bend"}), integer("number").help("The controller; 0 for the others."), svc::text("name"), integer("value").transient(), integer("min"), integer("max")},
               "The last value of everything that was moved on a port that is watched, since `monitor on`.", [this] {
                   std::vector<Pairs> rows;
                   for (const auto &v : mValues)
                   {
                       const Kind k = (Kind)v.first.kind;
                       rows.push_back({{"port", v.first.port}, {"channel", v.first.channel}, {"type", nameOf(k)}, {"number", v.first.number}, {"name", controlName(k, v.first.number)}, {"value", v.second},
                                       {"min", k == Kind::Bend ? -8192 : 0}, {"max", k == Kind::Bend ? 8191 : 127}});
                   }
                   return rows;
               });

        s.event("port.added", {svc::text("id"), svc::text("name"), choice("direction", {"in", "out", "both"})}, "A port appeared.");
        s.event("port.removed", {svc::text("id"), svc::text("name")}, "A port went away.");
        s.event("route.added", {svc::text("from"), svc::text("to")}, "A route was made.");
        s.event("route.removed", {svc::text("from"), svc::text("to")}, "A route was taken away and forgotten.");
        s.event("route.up", {svc::text("from"), svc::text("to")}, "A remembered route is connected again.");
        s.event("route.down", {svc::text("from"), svc::text("to"), svc::text("reason")}, "A route is not connected any more. It is still remembered.");
        s.event("routes.changed", {}, "Another program connected or disconnected something.");
        s.event("clock.changed", {svc::text("clock_out"), svc::text("clock_in")}, "Other ports for MIDI clock.");
        s.event("monitor", {svc::text("port"), choice("type", kindNames()), integer("channel").optional(), integer("number").optional().help("Note, controller or program."),
                            integer("value").optional().help("Velocity, value, bend, or sixteenths of a song position.")},
                "A message that came in, after `monitor on`. Clock ticks are left out.");
        s.event("monitor.skipped", {integer("count")}, "So many messages were not shown, because there were more than 100 in a second.");

        commands();
        s.onStart([this](std::string &) { return start(); });
        s.onStop([this] { stop(); });
    }
    ControlService::~ControlService()
    {
        mOut.stop();
        if (mTimer >= 0) ::close(mTimer);
    }

    void ControlService::commands()
    {
        Service &s = svc;
        const Field from = svc::text("from").help("A port that gives MIDI: its name or its id."), to = svc::text("to").help("A port that takes MIDI: its name or its id.");
        const Field port = svc::text("port").help("A port that takes MIDI: its name or its id.");
        s.command("route add", {from, to}, "Connect two ports, now and whenever both are there. A loop is refused.", [this](const Args &a, Reply &r) { routeAdd(a, r); });
        s.command("route remove", {from, to}, "Take a route away and forget it.", [this](const Args &a, Reply &r) { routeRemove(a, r); });
        s.command("route clear", {}, "Take away every route that was made here.", [this](const Args &, Reply &) {
            while (!mRoutes.empty())
            {
                const Route x = mRoutes.back();
                mRoutes.pop_back();
                std::string error;
                if (x.up() && !mBackend->disconnect(x.fromId, x.toId, error)) svc.fault("route " + x.from + " -> " + x.to + ": " + error);
                svc.emit("route.removed", {{"from", x.from}, {"to", x.to}});
            }
            mLinks = mBackend->links();
            save();
        });

        s.command("clock out add", {port}, "Send MIDI clock to this port, now and whenever it is there.", [this](const Args &a, Reply &r) { clockOutAdd(a, r); });
        s.command("clock out remove", {port}, "Stop sending MIDI clock to this port.", [this](const Args &a, Reply &r) {
            const NamedPort *p = byId(a.text("port"));
            const std::string name = p ? p->name : a.text("port");
            const auto at = std::find(mClockOut.begin(), mClockOut.end(), name);
            if (at == mClockOut.end()) { r.fail("port: '" + a.text("port") + "' does not get MIDI clock" + (mClockOut.empty() ? "" : " — these do: " + clockOutText())); return; }
            mClockOut.erase(at);
            makeClock();
            save();
            svc.emit("clock.changed", {{"clock_out", clockOutText()}, {"clock_in", mClockIn}});
        });
        s.command("clock in set", {svc::text("port").help("A port that gives MIDI: its name or its id.")}, "Take MIDI clock from this port, for synos-clock when its source is midi.", [this](const Args &a, Reply &r) {
            const NamedPort *p = find(a.text("port"), "port", true, r);
            if (!p) return;
            const std::string was = mClockIn;
            mClockIn.clear();
            const std::string l = loop(p->name, kClockNode);
            if (!l.empty()) { mClockIn = was; r.fail("port: that would make a loop: " + l); return; }
            mClockIn = p->name;
            mLastTick = 0;
            syncListen();
            save();
            svc.emit("clock.changed", {{"clock_out", clockOutText()}, {"clock_in", mClockIn}});
        });
        s.command("clock in clear", {}, "Take MIDI clock from no port.", [this](const Args &, Reply &) {
            if (mClockIn.empty()) return;
            mClockIn.clear();
            syncListen();
            save();
            svc.emit("clock.changed", {{"clock_out", clockOutText()}, {"clock_in", mClockIn}});
        });

        s.command("monitor on", {svc::text("port").optional().help("A port that gives MIDI. Left out: all of them.")}, "Send a `monitor` event for each message that comes in.", [this](const Args &a, Reply &r) {
            std::string name;
            if (a.has("port"))
            {
                const NamedPort *p = find(a.text("port"), "port", true, r);
                if (!p) return;
                name = p->name;
            }
            mHeld.clear();
            mValues.clear();
            mMonitor = true;
            mMonitorPort = name;
            syncListen();
        });
        s.command("monitor off", {}, "Stop that.", [this](const Args &, Reply &) { mMonitor = false; mMonitorPort.clear(); mHeld.clear(); mValues.clear(); syncListen(); });

        const Field channel = integer("channel").key().range(1, 16).def(1);
        s.command("send note", {port, integer("note").range(0, 127), integer("velocity").key().range(1, 127).def(100), channel,
                                integer("length").key().range(1, 10000).unit("ms").def(200).help("The note ends after this.")},
                  "Play one note on a port, to test it.", [this](const Args &a, Reply &r) { sendNote(a, r); });
        s.command("send cc", {port, integer("controller").range(0, 127), integer("value").range(0, 127), channel}, "Send one controller value to a port, to test it.", [this](const Args &a, Reply &r) {
            const NamedPort *p = find(a.text("port"), "port", false, r);
            std::string error;
            if (p && !mBackend->send(p->id, {Kind::Cc, (int)a.integer("channel"), (int)a.integer("controller"), (int)a.integer("value")}, error)) r.fail("port: " + error);
        });

        // ── the fake world ──────────────────────────────────────────────────────────────────
        const auto needFake = [this](Reply &r) {
            if (mFake) return true;
            r.fail("only with --backend fake; this is the " + std::string(mBackend ? mBackend->name() : "none") + " backend");
            return false;
        };
        s.command("fake plug", {svc::text("name"), choice("direction", {"in", "out", "both"})}, "With --backend fake: a device appears.", [this, needFake](const Args &a, Reply &r) {
            if (!needFake(r)) return;
            const std::string d = a.text("direction");
            r.record("", {{"id", mFake->plug(a.text("name"), d != "out", d != "in")}});
            mFake->pump();
        });
        s.command("fake unplug", {svc::text("port")}, "With --backend fake: a device goes away.", [this, needFake](const Args &a, Reply &r) {
            if (!needFake(r)) return;
            const NamedPort *p = byId(a.text("port"));
            if (!p) p = byName(a.text("port"));
            if (!p) { r.fail("port: there is no port '" + a.text("port") + "'"); return; }
            mFake->unplug(p->id);
            mFake->pump();
        });
        s.command("fake play", {svc::text("port"), choice("type", kindNames()), integer("number").key().range(0, 127).def(0), integer("value").key().range(-8192, 16383).def(0), channel,
                                integer("at").key().optional().unit("ns").help("When, on CLOCK_MONOTONIC. Left out: now.")},
                  "With --backend fake: a device sends a message.", [this, needFake](const Args &a, Reply &r) {
                      if (!needFake(r)) return;
                      const NamedPort *p = find(a.text("port"), "port", true, r);
                      if (!p) return;
                      const auto &names = kindNames();
                      Message m;
                      m.kind = (Kind)(std::find(names.begin(), names.end(), a.text("type")) - names.begin());
                      if (m.kind < Kind::Start) m.channel = (int)a.integer("channel");
                      if (m.kind <= Kind::Program) m.number = (int)a.integer("number");
                      if (m.hasValue()) m.value = (int)a.integer("value");
                      mFake->play(p->id, m, a.has("at") ? a.integer("at") : monotonicNs());
                  });
        s.query("fake heard", {svc::text("port"), integer("last").key().range(1, 4096).def(32)}, "With --backend fake: what arrived at a port, oldest first.", [this, needFake](const Args &a, Reply &r) {
            if (!needFake(r)) return;
            const NamedPort *p = find(a.text("port"), "port", false, r);
            if (!p) return;
            const auto all = mFake->heard(p->id);
            for (size_t i = all.size() - std::min(all.size(), (size_t)a.integer("last")); i < all.size(); ++i)
            {
                Pairs f{{"at", all[i].ns}, {"type", nameOf(all[i].message.kind)}};
                if (all[i].message.channel) f.push_back({"channel", all[i].message.channel});
                if (all[i].message.number >= 0) f.push_back({"number", all[i].message.number});
                if (all[i].message.hasValue()) f.push_back({"value", all[i].message.value});
                r.record("heard", f);
            }
        });
    }

    // ── start and stop ───────────────────────────────────────────────────────────────────────
    bool ControlService::start()
    {
        std::string error;
        if (mChoice.backend != "fake")
        {
            mBackend = makeAlsaBackend();
            if (!mBackend->open(error))
            {
                mBackend.reset();
                mReason = error;
                svc.fault(mReason);
            }
        }
        if (!mBackend && mChoice.backend != "alsa")
        {
            auto f = std::make_unique<FakeBackend>();
            mFake = f.get();
            mBackend = std::move(f);
        }
        if (!mBackend)
        {
            // ALSA was asked for by name and is not there. The commands still need something to talk to: no ports.
            struct None : FakeBackend { std::string name() const override { return "none"; } };
            mBackend = std::make_unique<None>();
        }
        mBackend->onChange = [this](const std::vector<std::string> &gone) { refresh(gone); };
        mBackend->onMessage = [this](const std::string &from, const Message &m, int64_t ns) { message(from, m, ns); };

        if (!mOptions.root.empty()) mFile = mOptions.root + "/state/synos/control/routes";
        else if (!mOptions.once)
        {
            const char *x = std::getenv("XDG_STATE_HOME"), *h = std::getenv("HOME");
            mFile = (x && *x ? std::string(x) : std::string(h ? h : "") + "/.local/state") + "/synos/control/routes";
        }
        load();
        if (!mOptions.once) mOut.start([this](const Message &m) { mBackend->sendClock(m); });
        refresh({});

        for (int fd : mBackend->fds()) svc.addFd(fd, POLLIN, [this](short) { mBackend->pump(); });
        mTimer = ::timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        if (mTimer >= 0) svc.addFd(mTimer, POLLIN, [this](short) { endNotes(false); });
        svc.every(kMonitorMs, [this] {
            if (mSkipped) svc.emit("monitor.skipped", {{"count", mSkipped}});
            mShown = mSkipped = 0;
        });
        svc.every(100, [this] {
            if (mClockIn.empty()) return;
            if (!mPage.now().running) mPage.open();
            mClockClient.poll();
        });
        return true;
    }
    void ControlService::stop()
    {
        endNotes(true);
        mOut.stop();
        // The routes stay: the system carries them, and a restart is then not heard (R-CONTROL-3).
    }

    // ── ports ────────────────────────────────────────────────────────────────────────────────
    const ControlService::NamedPort *ControlService::byId(const std::string &id) const
    {
        for (const NamedPort &p : mPorts)
            if (p.id == id) return &p;
        return nullptr;
    }
    const ControlService::NamedPort *ControlService::byName(const std::string &name) const
    {
        for (const NamedPort &p : mPorts)
            if (p.name == name) return &p;
        return nullptr;
    }
    const ControlService::NamedPort *ControlService::find(const std::string &arg, const std::string &what, bool gives, Reply &r) const
    {
        const NamedPort *p = byName(arg);
        if (!p) p = byId(arg);
        if (!p) { r.fail(what + ": there is no port '" + arg + "' — see get ports"); return nullptr; }
        if (gives ? !p->gives : !p->takes) { r.fail(what + ": '" + p->name + "' does not " + (gives ? "give" : "take") + " MIDI"); return nullptr; }
        return p;
    }

    void ControlService::readPorts(const std::vector<std::string> &gone)
    {
        const std::vector<Port> now = mBackend->ports();
        std::vector<NamedPort> next;
        // Who stays keeps the name it has, so pulling out one of two equal devices does not rename the other.
        for (const NamedPort &p : mPorts)
        {
            const auto same = std::find_if(now.begin(), now.end(), [&](const Port &x) {
                return x.id == p.id && x.gives == p.gives && x.takes == p.takes && (p.name == x.name || p.name.compare(0, x.name.size() + 2, x.name + " #") == 0);
            });
            if (same != now.end() && std::find(gone.begin(), gone.end(), p.id) == gone.end()) next.push_back(p);
            else { forgetPort(p.name); svc.emit("port.removed", {{"id", p.id}, {"name", p.name}}); }
        }
        mPorts = next;
        for (const Port &x : now)
        {
            if (byId(x.id)) continue;
            NamedPort p;
            static_cast<Port &>(p) = x;
            for (int n = 2; byName(p.name); ++n) p.name = x.name + " #" + std::to_string(n);
            mPorts.push_back(p);
            svc.emit("port.added", {{"id", p.id}, {"name", p.name}, {"direction", p.direction()}});
        }
    }

    void ControlService::refresh(const std::vector<std::string> &gone)
    {
        readPorts(gone);
        const auto wentAway = [&](const std::string &id) { return std::find(gone.begin(), gone.end(), id) != gone.end(); };
        for (const std::string &id : gone)  // with the device went every connection it had
        {
            mListening.erase(id);
            mClockOutUp.erase(id);
        }
        const auto others = [&] {
            std::set<std::pair<std::string, std::string>> s;
            for (const Link &l : mLinks)
                if (!ours(l) && !wentAway(l.from) && !wentAway(l.to)) s.insert({l.from, l.to});
            return s;
        };
        const auto before = others();
        mLinks = mBackend->links();
        if (mStarted && others() != before) svc.emit("routes.changed");
        mStarted = true;
        for (Route &x : mRoutes)
        {
            if (!x.up()) continue;
            const NamedPort *f = byName(x.from), *t = byName(x.to);
            const bool replugged = wentAway(x.fromId) || wentAway(x.toId) || (f && f->id != x.fromId) || (t && t->id != x.toId);
            const bool linked = std::any_of(mLinks.begin(), mLinks.end(), [&](const Link &l) { return l.from == x.fromId && l.to == x.toId; });
            if (f && t && !replugged && linked) continue;
            // When somebody else took it away it stays so, until a device comes back or it is asked for again.
            x.reason = !f ? "'" + x.from + "' is not there" : !t ? "'" + x.to + "' is not there" : replugged ? "a device was replugged" : kTakenAway;
            x.fromId.clear();
            x.toId.clear();
            svc.emit("route.down", {{"from", x.from}, {"to", x.to}, {"reason", x.reason}});
        }
        for (Route &x : mRoutes)
        {
            if (x.reason != kTakenAway) continue;
            const NamedPort *f = byName(x.from), *t = byName(x.to);
            if (!f || !t || wentAway(f->id) || wentAway(t->id)) x.reason.clear();
        }
        makeRoutes();
        makeClock();
        syncListen();
    }

    // ── routes ───────────────────────────────────────────────────────────────────────────────
    bool ControlService::ours(const Link &l) const
    {
        return std::any_of(mRoutes.begin(), mRoutes.end(), [&](const Route &x) { return x.fromId == l.from && x.toId == l.to; });
    }
    ControlService::Route *ControlService::route(const std::string &from, const std::string &to)
    {
        for (Route &x : mRoutes)
            if (x.from == from && x.to == to) return &x;
        return nullptr;
    }
    std::vector<Pairs> ControlService::routeRows()
    {
        std::vector<Pairs> rows;
        for (const Route &x : mRoutes)
        {
            rows.push_back({{"from", x.from}, {"to", x.to}, {"active", x.up()}, {"mine", true}});
            if (!x.up()) rows.back().push_back({"reason", x.reason});
        }
        for (const Link &l : mLinks)
        {
            const NamedPort *f = byId(l.from), *t = byId(l.to);
            if (!ours(l) && f && t) rows.push_back({{"from", f->name}, {"to", t->name}, {"active", true}, {"mine", false}});
        }
        return rows;
    }

    std::string ControlService::loop(const std::string &from, const std::string &to) const
    {
        // What a port takes may come out of the same port again (a synth's THRU, "Midi Through", a program), so
        // a way back from `to` to `from` is a loop.
        std::multimap<std::string, std::string> next;
        for (const Route &x : mRoutes) next.insert({x.from, x.to});
        for (const Link &l : mLinks)
        {
            const NamedPort *f = byId(l.from), *t = byId(l.to);
            if (f && t) next.insert({f->name, t->name});
        }
        for (const std::string &p : mClockOut) next.insert({kClockNode, p});
        if (!mClockIn.empty()) next.insert({mClockIn, kClockNode});

        std::map<std::string, std::string> cameFrom{{to, ""}};
        std::vector<std::string> todo{to};
        for (size_t i = 0; i < todo.size(); ++i)
        {
            const std::string at = todo[i];
            if (at == from)
            {
                std::string way = from;
                for (std::string b = cameFrom[from]; !b.empty(); b = cameFrom[b]) way = b + " -> " + way;
                return from + " -> " + way;
            }
            const auto range = next.equal_range(at);
            for (auto k = range.first; k != range.second; ++k)
                if (cameFrom.emplace(k->second, at).second) todo.push_back(k->second);
        }
        return "";
    }

    /** Connect what is remembered, not connected, and possible. */
    void ControlService::makeRoutes()
    {
        for (size_t i = 0; i < mRoutes.size(); ++i)
        {
            Route &x = mRoutes[i];
            if (x.up() || x.reason == kTakenAway) continue;
            const NamedPort *f = byName(x.from), *t = byName(x.to);
            if (!f || !t) { x.reason = "'" + (f ? x.to : x.from) + "' is not there"; continue; }
            if (!f->gives || !t->takes) { x.reason = "'" + (f->gives ? x.to : x.from) + "' does not " + (f->gives ? "take" : "give") + " MIDI any more"; continue; }
            // It was there before we were: from our last run.
            const bool linked = std::any_of(mLinks.begin(), mLinks.end(), [&](const Link &l) { return l.from == f->id && l.to == t->id; });
            std::string error;
            if (!linked)
            {
                const Route me = x;
                mRoutes.erase(mRoutes.begin() + (long)i);   // it is not its own way back
                const std::string l = loop(me.from, me.to);
                mRoutes.insert(mRoutes.begin() + (long)i, me);
                if (!l.empty()) { mRoutes[i].reason = "it would make a loop: " + l; continue; }
                if (!mBackend->connect(f->id, t->id, error)) { mRoutes[i].reason = error; continue; }
                mLinks.push_back({f->id, t->id});
            }
            mRoutes[i].fromId = f->id;
            mRoutes[i].toId = t->id;
            mRoutes[i].reason.clear();
            svc.emit("route.up", {{"from", mRoutes[i].from}, {"to", mRoutes[i].to}});
        }
    }

    void ControlService::routeAdd(const Args &a, Reply &r)
    {
        const NamedPort *f = find(a.text("from"), "from", true, r);
        if (!f) return;
        const NamedPort *t = find(a.text("to"), "to", false, r);
        if (!t) return;
        const std::string way = f->name + " -> " + t->name;
        Route *old = route(f->name, t->name);
        if (old && old->up()) { r.fail("there is already a route " + way); return; }
        for (const Link &l : mLinks)
            if (l.from == f->id && l.to == t->id) { r.fail("another program has connected " + way + " already"); return; }
        if (!old)
        {
            const std::string l = loop(f->name, t->name);
            if (!l.empty()) { r.fail("that would make a loop: " + l); return; }
        }
        std::string error;
        if (!mBackend->connect(f->id, t->id, error)) { r.fail(way + ": " + error); return; }
        const Route made{f->name, t->name, f->id, t->id, ""};
        if (old) *old = made;
        else mRoutes.push_back(made);
        mLinks.push_back({f->id, t->id});
        svc.emit(old ? "route.up" : "route.added", {{"from", made.from}, {"to", made.to}});
        save();
    }
    void ControlService::routeRemove(const Args &a, Reply &r)
    {
        const auto named = [&](const std::string &s) { const NamedPort *p = byName(s) ? nullptr : byId(s); return p ? p->name : s; };
        const std::string from = named(a.text("from")), to = named(a.text("to"));
        Route *x = route(from, to);
        if (!x)
        {
            const NamedPort *f = byName(from), *t = byName(to);
            const bool theirs = f && t && std::any_of(mLinks.begin(), mLinks.end(), [&](const Link &l) { return l.from == f->id && l.to == t->id; });
            r.fail(theirs ? "another program connected " + from + " -> " + to + "; synos-control does not change it" : "there is no route " + from + " -> " + to);
            return;
        }
        std::string error;
        if (x->up() && !mBackend->disconnect(x->fromId, x->toId, error)) { r.fail(from + " -> " + to + ": " + error); return; }
        mLinks.erase(std::remove_if(mLinks.begin(), mLinks.end(), [&](const Link &l) { return x->up() && l.from == x->fromId && l.to == x->toId; }), mLinks.end());
        mRoutes.erase(mRoutes.begin() + (x - mRoutes.data()));
        svc.emit("route.removed", {{"from", from}, {"to", to}});
        save();
    }

    // ── MIDI clock ───────────────────────────────────────────────────────────────────────────
    std::string ControlService::clockOutText() const
    {
        std::string t;
        for (const std::string &p : mClockOut) t += (t.empty() ? "" : ", ") + p;
        return t;
    }
    void ControlService::clockOutAdd(const Args &a, Reply &r)
    {
        const NamedPort *p = find(a.text("port"), "port", false, r);
        if (!p) return;
        if (std::find(mClockOut.begin(), mClockOut.end(), p->name) != mClockOut.end()) { r.fail("port: '" + p->name + "' gets MIDI clock already"); return; }
        const std::string l = loop(kClockNode, p->name);
        if (!l.empty()) { r.fail("port: that would make a loop: " + l); return; }
        std::string error;
        if (!mBackend->clockTo(p->id, true, error)) { r.fail("port: " + error); return; }
        mClockOutUp.insert(p->id);
        mClockOut.push_back(p->name);
        mOut.setPorts((int)mClockOutUp.size(), true);
        save();
        svc.emit("clock.changed", {{"clock_out", clockOutText()}, {"clock_in", mClockIn}});
    }
    /** Connect the clock to the ports that are wanted and there, and to no other. */
    void ControlService::makeClock()
    {
        std::set<std::string> want;
        for (const std::string &name : mClockOut)
            if (const NamedPort *p = byName(name))
                if (p->takes) want.insert(p->id);
        std::string error;
        for (const std::string &id : mClockOutUp)
            if (!want.count(id) && byId(id) && !mBackend->clockTo(id, false, error)) svc.fault("clock out: " + error);
        std::set<std::string> up;
        bool newOne = false;
        for (const std::string &id : want)
        {
            if (mClockOutUp.count(id)) up.insert(id);
            else if (mBackend->clockTo(id, true, error)) { up.insert(id); newOne = true; }
            else svc.fault("clock out to " + byId(id)->name + ": " + error);
        }
        mClockOutUp = up;
        mOut.setPorts((int)up.size(), newOne);
    }

    /** Receive from the ports that are watched or give the clock, and from no other. */
    void ControlService::syncListen()
    {
        std::set<std::string> want;
        for (const NamedPort &p : mPorts)
            if (p.gives && (p.name == mClockIn || (mMonitor && (mMonitorPort.empty() || p.name == mMonitorPort)))) want.insert(p.id);
        std::set<std::string> have;
        std::string error;
        for (const std::string &id : mListening)
        {
            if (want.count(id)) have.insert(id);
            else if (byId(id)) (void)mBackend->listen(id, false, error);
        }
        for (const std::string &id : want)
        {
            if (have.count(id)) continue;
            if (mBackend->listen(id, true, error)) have.insert(id);
            else svc.fault("cannot listen to " + byId(id)->name + ": " + error);
        }
        mListening = have;
    }

    std::string ControlService::clockInReason()
    {
        if (mClockIn.empty()) return "no port is chosen (clock in set)";
        if (!byName(mClockIn)) return "'" + mClockIn + "' is not there";
        if (!mLastTick || monotonicNs() - mLastTick > 1000000000) return "'" + mClockIn + "' sends no MIDI clock";
        const clock::Now n = mPage.now();
        if (!n.running) return n.reason;
        if (!n.midi) return "synos-clock leads (its source is internal)";
        return mClockRefused;
    }

    void ControlService::message(const std::string &from, const Message &m, int64_t ns)
    {
        const NamedPort *p = byId(from);
        if (!p) return;
        if (p->name == mClockIn) toClock(m, ns);
        if (mMonitor && m.kind != Kind::Clock && (mMonitorPort.empty() || mMonitorPort == p->name)) { remember(p->name, m); monitor(p->name, m); }
    }
    void ControlService::toClock(const Message &m, int64_t ns)
    {
        std::string line;
        switch (m.kind)
        {
        case Kind::Clock: mLastTick = ns; line = "midi tick " + std::to_string(ns); break;
        case Kind::Start: line = "midi start"; break;
        case Kind::Stop: line = "midi stop"; break;
        case Kind::Continue: line = "midi continue"; break;
        case Kind::Position: line = "midi position " + std::to_string(m.value); break;
        default: return;
        }
        const clock::Now n = mPage.now();
        if (!n.running || !n.midi) return;  // nobody wants it
        mClockClient.send(line, [this](const Result &r) { mClockRefused = r.ok ? "" : r.error; });
        mClockClient.poll();
    }

    // ── looking and testing ──────────────────────────────────────────────────────────────────
    /** Every message counts here, also those that `monitor` skips. */
    void ControlService::remember(const std::string &port, const Message &m)
    {
        const Place key{port, m.channel, 0, m.number};
        switch (m.kind)
        {
        case Kind::NoteOn:
            if (m.value > 0) { mHeld[key] = m.value; break; }
            [[fallthrough]];  // velocity 0 is the end of a note
        case Kind::NoteOff: mHeld.erase(key); break;
        case Kind::Cc:
            mValues[{port, m.channel, (int)m.kind, m.number}] = m.value;
            if (m.number == 120 || m.number == 123)  // all sound off, all notes off
                for (auto i = mHeld.begin(); i != mHeld.end();) i = i->first.port == port && i->first.channel == m.channel ? mHeld.erase(i) : std::next(i);
            break;
        case Kind::Program: mValues[{port, m.channel, (int)m.kind, 0}] = m.number; break;
        case Kind::Pressure:
        case Kind::Bend: mValues[{port, m.channel, (int)m.kind, 0}] = m.value; break;
        default: break;
        }
    }
    void ControlService::forgetPort(const std::string &port)
    {
        for (auto *all : {&mHeld, &mValues})
            for (auto i = all->begin(); i != all->end();) i = i->first.port == port ? all->erase(i) : std::next(i);
    }

    void ControlService::monitor(const std::string &port, const Message &m)
    {
        if (mShown >= kMonitorBurst) { ++mSkipped; return; }
        ++mShown;
        Pairs f{{"port", port}, {"type", nameOf(m.kind)}};
        if (m.channel) f.push_back({"channel", m.channel});
        if (m.number >= 0) f.push_back({"number", m.number});
        if (m.hasValue()) f.push_back({"value", m.value});
        svc.emit("monitor", f);
    }

    void ControlService::sendNote(const Args &a, Reply &r)
    {
        const NamedPort *p = find(a.text("port"), "port", false, r);
        if (!p) return;
        const Message on{Kind::NoteOn, (int)a.integer("channel"), (int)a.integer("note"), (int)a.integer("velocity")};
        std::string error;
        if (!mBackend->send(p->id, on, error)) { r.fail("port: " + error); return; }
        // The same note again: the new end counts.
        mOffs.erase(std::remove_if(mOffs.begin(), mOffs.end(), [&](const Off &o) { return o.id == p->id && o.m.number == on.number && o.m.channel == on.channel; }), mOffs.end());
        mOffs.push_back({p->id, {Kind::NoteOff, on.channel, on.number, 0}, monotonicNs() + a.integer("length") * 1000000});
        endNotes(false);
    }
    /** End the notes that are due, and set the timer for the next one. */
    void ControlService::endNotes(bool all)
    {
        uint64_t n;
        if (mTimer >= 0) (void)!::read(mTimer, &n, sizeof n);
        const int64_t now = monotonicNs();
        int64_t next = 0;
        std::vector<Off> later;
        for (const Off &o : mOffs)
        {
            std::string error;
            if (all || o.at <= now) { if (byId(o.id)) (void)mBackend->send(o.id, o.m, error); }
            else { later.push_back(o); next = next ? std::min(next, o.at) : o.at; }
        }
        mOffs = later;
        itimerspec t{};
        t.it_value.tv_sec = (time_t)(next / 1000000000);
        t.it_value.tv_nsec = (long)(next % 1000000000);
        if (mTimer >= 0) ::timerfd_settime(mTimer, TFD_TIMER_ABSTIME, &t, nullptr);
    }

    // ── the state file ───────────────────────────────────────────────────────────────────────
    void ControlService::load()
    {
        if (mFile.empty()) return;
        std::ifstream in(mFile);
        if (!in)
        {
            struct stat st{};
            if (::stat(mFile.c_str(), &st) != 0) return;  // none yet
            svc.fault("cannot read " + mFile + "; routes are not kept until that is fixed");
            mFile.clear();
            return;
        }
        std::string line;
        for (int n = 1; std::getline(in, line); ++n)
        {
            if (line.empty() || line[0] == '#') continue;
            Record x;
            const bool good = parseRecord(line, x);
            if (good && x.name == "route" && x.has("from") && x.has("to")) { if (!route(x.text("from"), x.text("to"))) mRoutes.push_back({x.text("from"), x.text("to"), "", "", ""}); }
            else if (good && x.name == "clock_out" && x.has("port")) mClockOut.push_back(x.text("port"));
            else if (good && x.name == "clock_in" && x.has("port")) mClockIn = x.text("port");
            else svc.fault(mFile + " line " + std::to_string(n) + " is not understood and was left out: " + line);
        }
    }
    void ControlService::save()
    {
        if (mFile.empty()) return;
        std::string all = "# synos-control: what is connected again when the ports are there\n", error;
        for (const Route &x : mRoutes) all += formatRecord({"route", {{"from", x.from}, {"to", x.to}}}) + "\n";
        for (const std::string &p : mClockOut) all += formatRecord({"clock_out", {{"port", p}}}) + "\n";
        if (!mClockIn.empty()) all += formatRecord({"clock_in", {{"port", mClockIn}}}) + "\n";

        // Beside it, on the disk, then in its place: never half a file.
        const std::string beside = mFile + ".new";
        const auto failed = [&](const std::string &why) { svc.fault("the routes are not saved: " + why); };
        if (!makeDirs(mFile.substr(0, mFile.rfind('/')), error)) return failed(error);
        const int fd = ::open(beside.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        bool good = fd >= 0;
        for (size_t at = 0; good && at < all.size();)
        {
            const ssize_t n = ::write(fd, all.data() + at, all.size() - at);
            good = n > 0 || (n < 0 && errno == EINTR);
            if (n > 0) at += (size_t)n;
        }
        good = good && ::fsync(fd) == 0;
        const int why = errno;
        if (fd >= 0) ::close(fd);
        if (!good) { ::unlink(beside.c_str()); return failed(beside + ": " + std::strerror(why)); }
        if (::rename(beside.c_str(), mFile.c_str()) != 0) failed(mFile + ": " + std::strerror(errno));
    }
}
}
