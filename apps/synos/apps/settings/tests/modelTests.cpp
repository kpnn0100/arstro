/*
 *  synos.settings — what the pages say and send, against recorded dumps of the real services
 *  (tests/data). No window, no socket, no clock (R-SET-20).
 *
 *      synos_settings_model_tests <apps/synos> <page|row|pending|...>
 */
#include "model/Pages.h"
#include "model/Pending.h"
#include <cstdio>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>

using namespace arstro;
using namespace arstro::settings;

namespace
{
    int failures = 0;
    std::string root;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)
#define SAME(a, b) do { const std::string x_ = (a), y_ = (b); if (x_ != y_) { ++failures; std::printf("FAIL %s:%d  %s\n  got  '%s'\n  want '%s'\n", __FILE__, __LINE__, #a, x_.c_str(), y_.c_str()); } } while (0)

    std::string slurp(const std::string &path)
    {
        std::ifstream f(path);
        if (!f) { ++failures; std::printf("FAIL cannot read %s\n", path.c_str()); }
        std::ostringstream s;
        s << f.rdbuf();
        return s.str();
    }
    std::vector<std::string> linesOf(const std::string &text)
    {
        std::vector<std::string> v;
        std::istringstream in(text);
        for (std::string l; std::getline(in, l);) v.push_back(l);
        return v;
    }
    std::string data(const std::string &name) { return root + "/apps/settings/tests/data/" + name; }

    void load(Service &s, const std::string &name, const std::string &api, const std::string &state)
    {
        CHECK(s.api.read(slurp(api)));
        s.state = svc::State(linesOf(slurp(data(state))));
        s.running = true;
        CHECK(s.trouble().empty());
        (void)name;
    }
    void loadChecks(Service &s, const std::string &file)
    {
        s.checks.clear();
        for (const std::string &l : linesOf(slurp(data(file))))
        {
            svc::Record r;
            if (svc::parseRecord(l, r)) s.checks.push_back(r);
        }
    }
    World full()
    {
        World w;
        load(w.audio, "audio", root + "/audio/docs/api.json", "audio.state");
        load(w.clock, "clock", root + "/clock/docs/api.json", "clock.state");
        load(w.control, "control", root + "/control/docs/api.json", "control.state");
        load(w.guard, "guard", root + "/guard/docs/api.json", "guard.state");
        load(w.net, "net", root + "/net/docs/api.json", "net.state");
        load(w.video, "video", data("video.api.json"), "video.state");
        loadChecks(w.guard, "guard.check");
        w.shell = {{"brightness", "0.8"}, {"accent", "#4F7EF7"}, {"scale", "1"}, {"device-name", "synos"}, {"wifi", "true"}};
        w.shellSocket = true;
        w.readShell({"live=false", "agent=2", "app synos.settings name=Settings version=1.0.0 category=system system", "app a.b name=\"My app\" version=2.1 category=sound"});
        return w;
    }
    /** The same dump with one line replaced: `key=...` or a whole list row. */
    void patch(Service &s, const std::string &file, const std::string &begins, const std::string &line)
    {
        std::vector<std::string> v = linesOf(slurp(data(file)));
        bool hit = false;
        for (std::string &l : v)
            if (l.compare(0, begins.size(), begins) == 0) { l = line; hit = true; }
        CHECK(hit);
        s.state = svc::State(v);
    }
    const Row &row(const Page &p, const std::string &id)
    {
        static const Row none;
        const Row *r = p.find(id);
        if (!r) { ++failures; std::printf("FAIL page '%s' has no row '%s'\n", p.id.c_str(), id.c_str()); }
        return r ? *r : none;
    }
    std::string valuesOf(const Row &r)
    {
        std::string s;
        for (const Option &o : r.options) s += (s.empty() ? "" : " ") + o.value + (o.enabled ? "" : "!");
        return s;
    }

    // ── every page ──────────────────────────────────────────────────────────────────────────
    void pages()
    {
        std::string rail;
        for (const PageInfo &p : pageList()) rail += std::string(p.title) + "|";
        SAME(rail, "Audio|Video|Live and real time|MIDI and control|MIDI devices|Display|Network|Storage|Apps|Agent|System|");
        SAME(pageNamed("audio"), "audio");
        SAME(pageNamed("clock"), "midi");
        SAME(pageNamed("performance"), "live");
        SAME(pageNamed("about"), "system");
        SAME(pageNamed("nonsense"), "");

        World w = full(), nothing;
        w.linkFrom = "Pad Box";
        w.linkTo = "Model D";
        for (const World *x : {&w, &nothing})
            for (const PageInfo &info : pageList())
            {
                const Page p = makePage(info.id, *x);
                SAME(p.id, info.id);
                CHECK(!p.groups.empty());
                std::set<std::string> ids, groups;
                for (const Group &g : p.groups)
                {
                    CHECK(groups.insert(g.id).second);
                    CHECK(!g.rows.empty());
                    for (const Row &r : g.rows)
                    {
                        if (!ids.insert(r.id).second) { ++failures; std::printf("FAIL %s: two rows '%s'\n", info.id, r.id.c_str()); }
                        // R-SET-10: a row that cannot be used says why.
                        if (!r.enabled && r.sub.empty()) { ++failures; std::printf("FAIL %s/%s is disabled without a reason\n", info.id, r.id.c_str()); }
                        // ... and one that looks as if it can be used really sends something.
                        const bool control = r.kind != Row::Kind::Value && r.kind != Row::Kind::Check && r.kind != Row::Kind::Stats && r.kind != Row::Kind::Bar && r.kind != Row::Kind::Text && r.kind != Row::Kind::Keys && r.kind != Row::Kind::Code;
                        if (control && r.enabled && commandFor(r, "true").empty()) { ++failures; std::printf("FAIL %s/%s does nothing\n", info.id, r.id.c_str()); }
                        if (!r.enabled) CHECK(commandFor(r, "true").empty());
                        // The text face has no arrows; only the fixed-width one (Kind::Code) does.
                        for (const std::string *t : {&r.title, &r.sub, &r.value}) CHECK(t->find("\xE2\x86") == std::string::npos);
                    }
                }
            }
    }

    // ── a service that is not there ─────────────────────────────────────────────────────────
    void absent()
    {
        World w;
        const struct { const char *page, *service, *title; } expected[] = {{"audio", "audio", "The sound service is not running"}, {"video", "video", "The video service is not running"},
            {"live", "guard", "The real-time guard is not running"}, {"midi", "control", "The MIDI service is not running"}, {"midi", "clock", "The clock is not running"}, {"devices", "control", "The MIDI service is not running"},
            {"network", "net", "The network service is not running"}};
        for (const auto &e : expected) SAME(row(makePage(e.page, w), std::string("absent.") + e.service).title, e.title);
        // One missing service does not take the other's rows away (R-SET-11).
        const World all = full();
        w.clock = all.clock;
        CHECK(makePage("midi", w).find("absent.control") && makePage("midi", w).find("bpm"));
        CHECK(!makePage("midi", w).find("absent.clock"));
        CHECK(makePage("live", w).find("live"));
        // Running and useless: its own reason.
        w.audio = all.audio;
        std::vector<std::string> l = linesOf(slurp(data("audio.state")));
        for (std::string &s : l) { if (s == "available=true") s = "available=false"; if (s == "reason=\"\"") s = "reason=\"PipeWire is not running\""; }
        w.audio.state = svc::State(l);
        SAME(row(makePage("audio", w), "absent.audio").sub, "PipeWire is not running");
        CHECK(!makePage("audio", w).find("rate"));
    }

    // ── audio ───────────────────────────────────────────────────────────────────────────────
    void audio()
    {
        World w = full();
        Page p = makePage("audio", w);
        const Row rate = row(p, "rate"), buffer = row(p, "buffer");
        SAME(valuesOf(rate), "auto 44100 48000 88200 96000 192000");
        SAME(valuesOf(buffer), "auto 32 64 128 256 512 1024 2048");
        SAME(rate.options[1].label, "44.1 kHz");
        SAME(rate.current, "auto");
        SAME(rate.value, "48 kHz");
        SAME(buffer.value, "1024 frames");
        SAME(commandFor(rate, "96000"), "set rate=96000");
        SAME(commandFor(buffer, "64"), "set quantum=64");
        CHECK(rate.asks && buffer.asks);
        // The list is the service's: another service, another list (R-SET-9).
        World other = w;
        other.audio.api.settings["quantum"].values = {"auto", "48"};
        SAME(valuesOf(row(makePage("audio", other), "buffer")), "auto 48");
        other.audio.api.settings.erase("quantum");
        CHECK(!row(makePage("audio", other), "buffer").enabled);

        // Asked is not in force: both are to be read (R-SET-6).
        patch(w.audio, "audio.state", "setting rate=", "setting rate=96000");
        SAME(row(makePage("audio", w), "rate").current, "96000");
        SAME(row(makePage("audio", w), "rate").value, "48 kHz");
        SAME(row(makePage("audio", w), "rate").sub, "Asked for 96 kHz. The value at the right is in force.");

        SAME(row(p, "engine.stats").stats[0].first, "22.3 ms");
        SAME(row(p, "engine.stats").stats[1].first, "43.7 ms");
        SAME(commandFor(row(p, "output.alsa_output.codec"), "true"), "output alsa_output.codec");
        CHECK(row(p, "output.alsa_output.scarlett").on && !row(p, "output.alsa_output.codec").on);
        SAME(row(p, "output.alsa_output.scarlett").sub, "Scarlett 2i2 \xC2\xB7 2 channels out");
        CHECK(!p.find("output.synth") && !p.find("output.alsa_input.codec"));  // a program is not a device
        SAME(commandFor(row(p, "input.alsa_input.codec"), "true"), "input alsa_input.codec");
        SAME(valuesOf(row(p, "card.alsa_card.scarlett")), "off duplex surround!");
        SAME(commandFor(row(p, "card.alsa_card.scarlett"), "off"), "profile alsa_card.scarlett off");
        SAME(commandFor(row(p, "volume"), "0.40"), "set volume=0.40");
        SAME(row(p, "volume").value, "100 %");
        SAME(commandFor(row(p, "mute"), "true"), "mute alsa_output.scarlett true");

        // Drop-outs: counted from the mark, and all of them said too.
        patch(w.audio, "audio.state", "xruns=", "xruns=7");
        w.xrunMark = 5;
        p = makePage("audio", w);
        SAME(row(p, "engine.stats").stats[3].first, "2");
        SAME(commandFor(row(p, "xruns"), ""), "xruns mark");
        CHECK(row(p, "xruns").sub.find("7 in all") != std::string::npos);
        w.xrunMark = 50;  // the service started again and counts from nothing: the old mark means nothing
        SAME(row(makePage("audio", w), "engine.stats").stats[3].first, "7");
        patch(w.audio, "audio.state", "xruns_measured=", "xruns_measured=false");
        SAME(row(makePage("audio", w), "engine.stats").stats[3].first, "\xE2\x80\x94");

        CHECK(!row(p, "open.patchbay").enabled);
        w.apps.push_back({"synos.patchbay", "Patchbay", "1.0", true});
        SAME(commandFor(row(makePage("audio", w), "open.patchbay"), ""), "app launch synos.patchbay");
    }

    // ── video ───────────────────────────────────────────────────────────────────────────────
    void video()
    {
        World w = full();
        Page p = makePage("video", w);
        CHECK(row(p, "source.test").on);
        SAME(row(p, "source.test").sub, "1280 \xC3\x97 720 \xC2\xB7 30 fps \xC2\xB7 NV12");
        SAME(commandFor(row(p, "source.video0"), "true"), "source video0");
        SAME(valuesOf(row(p, "size")), "auto 3840x2160 1920x1080 1280x720 640x360 320x180");
        SAME(commandFor(row(p, "size"), "1920x1080"), "set size=1920x1080");
        SAME(valuesOf(row(p, "rate")), "auto 60 59.94 50 30 29.97 25 24 23.976");
        SAME(valuesOf(row(p, "codec")), "auto h264 h265");
        SAME(valuesOf(row(p, "coder")), "auto rockchip! software");  // no video chip here, and the service says so
        CHECK(row(p, "coder").sub.find("/dev/mpp_service") != std::string::npos);
        SAME(commandFor(row(p, "bitrate"), "80"), "set bitrate=80");
        CHECK(row(p, "bitrate").min == 1 && row(p, "bitrate").max == 400);
        SAME(valuesOf(row(p, "lossless")), "off magicyuv ffv1");
        SAME(commandFor(row(p, "lossless_when"), "after"), "set lossless_when=after");
        SAME(commandFor(row(p, "raw_remove"), "false"), "set raw_remove=false");
        SAME(valuesOf(row(p, "lut")), "none slog3 vlog hlg");
        SAME(commandFor(row(p, "exposure"), "-0.5"), "set exposure=-0.5");
        patch(w.video, "video.state", "setting lossless=", "setting lossless=off");
        CHECK(!row(makePage("video", w), "lossless_when").enabled && !row(makePage("video", w), "raw_remove").enabled);
        SAME(commandFor(row(makePage("video", w), "lossless_when"), "after"), "");  // R-SET-10
        SAME(row(makePage("storage", w), "takes.stats").stats[1].first, "64 min");
        SAME(commandFor(row(makePage("storage", w), "disktest"), ""), "disk test");
    }

    // ── live and real time ──────────────────────────────────────────────────────────────────
    void live()
    {
        World w = full();
        Page p = makePage("live", w);
        SAME(commandFor(row(p, "live"), "true"), "live on");
        SAME(commandFor(row(p, "live"), "false"), "live off");
        SAME(row(p, "live").to, "shell");  // the shell owns Live mode
        {
            World f = w;
            std::vector<std::string> v = linesOf(slurp(data("guard.state")));
            for (const char *l : {"focus=auto", "doing=audio+video", "ui_cores=4", "sound_cores=6-7", "camera_cores=0-3,5"}) v.push_back(l);
            f.guard.state = svc::State(v);
            const Page q = makePage("live", f);
            SAME(row(q, "focus").sub, "Now for both: sound 6-7, camera 0-3,5. The screen keeps core 4.");
            SAME(commandFor(row(q, "focus"), "off"), "set focus=off");
        }
        SAME(valuesOf(row(p, "speed")), "system balanced full");
        SAME(row(p, "speed").value, "schedutil, ondemand");
        SAME(commandFor(row(p, "speed"), "full"), "set speed=full");
        SAME(row(p, "cores").sub, "Cores 6, 7. Nothing else of synos runs on them.");
        SAME(commandFor(row(p, "cores"), "false"), "set audio_cores=none");
        CHECK(row(p, "rt").tone == Tone::Good);
        SAME(row(p, "cpu.stats").stats[1].first, "52 \xC2\xB0" "C");
        SAME(row(p, "cpu.stats").stats[2].first, "\xE2\x80\x94");  // not measured yet is not 0
        SAME(row(p, "check").sub, "9 good, 1 could be better, 0 wrong.");
        SAME(commandFor(row(p, "check"), ""), "check");
        CHECK(row(p, "check.isolated_cores").tone == Tone::Warn && row(p, "check.kernel_rt").tone == Tone::Good);
        CHECK(row(p, "check.isolated_cores").sub.find("\nTo mend it: add isolcpus=6-7") != std::string::npos);
        CHECK(!p.find("step.done"));

        // Refused: the reason AND the way to mend it (R-SET-16).
        load(w.guard, "guard", root + "/guard/docs/api.json", "guard-desktop.state");
        loadChecks(w.guard, "guard-desktop.check");
        p = makePage("live", w);
        CHECK(row(p, "rt").tone == Tone::Bad);
        CHECK(row(p, "rt").sub.find("RLIMIT_RTPRIO") != std::string::npos && row(p, "rt").sub.find("\nTo mend it: add yourself to the group synos") != std::string::npos);
        CHECK(row(p, "check.thermal").tone == Tone::Unknown && row(p, "check.kernel_rt").tone == Tone::Bad);
        SAME(row(p, "cores").sub, "This machine has no cores that stand out, so none is kept.");

        // After Live mode: only what could not be done is spelled out.
        load(w.guard, "guard", root + "/guard/docs/api.json", "guard-live.state");
        p = makePage("live", w);
        SAME(row(p, "step.done").title, "4 steps done");
        SAME(row(p, "step.threads").title, "Raising threads");
        CHECK(row(p, "step.threads").tone == Tone::Warn && !p.find("step.governor"));
    }

    // ── MIDI and the clock ──────────────────────────────────────────────────────────────────
    void midi()
    {
        World w = full();
        Page p = makePage("midi", w);
        SAME(row(p, "port.Launchkey 49").sub, "Gives and takes MIDI");
        SAME(commandFor(row(p, "route.Launchkey 49 > Model D"), ""), "route remove \"Launchkey 49\" \"Model D\"");
        CHECK(row(p, "clockout.Model D").on && !row(p, "clockout.Launchkey 49").on && !p.find("clockout.Pad Box"));
        SAME(commandFor(row(p, "clockout.Launchkey 49"), "true"), "clock out add \"Launchkey 49\"");
        SAME(commandFor(row(p, "clockout.Model D"), "false"), "clock out remove \"Model D\"");
        CHECK(row(p, "clockin.Pad Box").on && !row(p, "clockin").on);
        SAME(row(p, "clockin.Pad Box").sub, "'Pad Box' sends no MIDI clock");
        SAME(commandFor(row(p, "clockin.Launchkey 49"), "true"), "clock in set \"Launchkey 49\"");
        SAME(commandFor(row(p, "clockin"), "true"), "clock in clear");
        CHECK(!row(p, "link.add").enabled);
        w.linkFrom = "Pad Box";
        w.linkTo = "Model D";
        SAME(commandFor(row(makePage("midi", w), "link.add"), ""), "route add \"Pad Box\" \"Model D\"");

        SAME(valuesOf(row(p, "source")), "internal midi");
        SAME(commandFor(row(p, "bpm"), "121.0"), "set bpm=121.0");
        CHECK(row(p, "bpm").min == 20 && row(p, "bpm").max == 300);
        SAME(row(p, "signature").current, "4/4");
        SAME(commandFor(row(p, "signature"), "7/8"), "set signature=7/8");
        SAME(commandFor(row(p, "transport"), ""), "play");
        patch(w.clock, "clock.state", "playing=", "playing=true");
        SAME(commandFor(row(makePage("midi", w), "transport"), ""), "stop");
        // A bar nobody listed is still shown as the one in use.
        patch(w.clock, "clock.state", "setting signature=", "setting signature=11/16");
        CHECK(valuesOf(row(makePage("midi", w), "signature")).find("11/16") != std::string::npos);
        patch(w.clock, "clock.state", "setting source=", "setting source=midi");
        CHECK(!row(makePage("midi", w), "bpm").enabled);
    }

    // ── the pages about this machine, the apps and the agent ────────────────────────────────
    void rest()
    {
        World w = full();
        SAME(commandFor(row(makePage("display", w), "scale"), "1.15"), "set scale=1.15");
        SAME(row(makePage("display", w), "scale").current, "1");
        SAME(commandFor(row(makePage("display", w), "accent"), "#E5679B"), "set accent=#E5679B");
        SAME(commandFor(row(makePage("display", w), "motion"), "true"), "set reduced-motion=true");
        // R-SET-24: the screen synos covers is chosen from what the shell tells, by name.
        {
            World v = w;
            CHECK(row(makePage("display", v), "screen").options.size() == 1);
            v.shell["displays"] = "0:DP-1 2560x1440|1:HDMI-A-1 1920x1080";
            v.shell["display"] = "HDMI-A-1";
            const Row r = row(makePage("display", v), "screen");
            CHECK(r.options.size() == 3);
            SAME(r.options[2].value, "HDMI-A-1");
            SAME(r.current, "HDMI-A-1");
            SAME(commandFor(r, "HDMI-A-1"), "set display=HDMI-A-1");
            SAME(commandFor(r, "auto"), "set display=auto");
            v.shell["display"] = "Projector";
            CHECK(row(makePage("display", v), "screen").current.empty());
            CHECK(row(makePage("display", v), "screen").sub.find("not connected") != std::string::npos);
            v.shell["displays"] = "0:Dell U27 2560x1440|1:Dell U27 2560x1440";
            SAME(row(makePage("display", v), "screen").options[2].value, "1");
            SAME(commandFor(row(makePage("display", v), "screen"), "Dell U27"), "set display=\"Dell U27\"");
            SAME(commandFor(row(makePage("display", v), "autostart"), "true"), "set autostart=true");
        }
        w.shell["scale"] = "1.07";
        SAME(row(makePage("display", w), "scale").current, "");
        const Row name = row(makePage("network", w), "devicename");
        CHECK(name.typed);
        SAME(name.text, "synos");
        SAME(commandFor(name, "stage left"), "set device-name=\"stage left\"");
        SAME(commandFor(row(makePage("storage", w), "storage"), "/mnt/takes"), "set storage=/mnt/takes");
        SAME(row(makePage("storage", w), "storage").text, "");

        // The same page is not drawn twice; any word on it makes it another one (R-SET-23).
        SAME(textOf(makePage("audio", w)), textOf(makePage("audio", w)));
        const std::string before = textOf(makePage("audio", w));
        patch(w.audio, "audio.state", "xruns=", "xruns=1");
        CHECK(textOf(makePage("audio", w)) != before);
        SAME(row(makePage("apps", w), "app.a.b").title, "My app");
        SAME(row(makePage("apps", w), "app.a.b").sub, "app \xC2\xB7 2.1");
        SAME(row(makePage("apps", w), "app.synos.settings").sub, "system \xC2\xB7 1.0.0");
        SAME(row(makePage("agent", w), "attached").title, "2 agents are attached");
        SAME(row(makePage("agent", World()), "attached").title, "Attached agents are not known");
        SAME(commandFor(row(makePage("system", w), "lock"), ""), "lock");

        const std::string log = "2026-12-28T13:05:09+0700 agent.command service=audio line=\"set quantum=128\" result=ok\nnot a line\n"
                                "2026-12-28T13:05:10+0700 agent.refused service=clock line=play result=\"live mode\"\n";
        const std::vector<std::string> l = agentLogLines(log, 8);
        CHECK(l.size() == 2);
        if (l.size() == 2) { SAME(l[0], "13:05:09  audio set quantum=128"); SAME(l[1], "13:05:10  clock play  \xE2\x86\x92 live mode"); }
        CHECK(agentLogLines(log, 1).size() == 1);

        // What the page tells somebody to type is what mcp/README.md says.
        const std::string readme = slurp(root + "/mcp/README.md");
        for (const auto *lines : {&connectOnDevice(), &connectOverSsh()})
            for (const std::string &s : *lines) CHECK(readme.find(s) != std::string::npos);
    }

    // ── one MIDI device ─────────────────────────────────────────────────────────────────────
    void devices()
    {
        World w = full();
        SAME(watchedPort(w), "Launchkey 49");
        Page p = makePage("devices", w);
        CHECK(row(p, "dev.Launchkey 49").on && !row(p, "dev.Model D").on);
        const Row keys = row(p, "keys");
        CHECK(keys.kind == Row::Kind::Keys && keys.notes.size() == 2 && keys.notes[0].first == 60 && keys.notes[0].second == 100);
        SAME(keys.title, "C4  E4");
        SAME(keys.value, "2 keys");
        SAME(row(p, "ctl.1.cc.1").title, "Modulation \xC2\xB7 CC 1");
        SAME(row(p, "ctl.1.cc.1").value, "64");
        SAME(row(p, "ctl.1.cc.21").title, "Controller 21");
        CHECK(row(p, "ctl.1.cc.21").number == 1.0 && row(p, "ctl.1.bend.0").number == 0.0 && row(p, "ctl.1.bend.0").centred);
        CHECK(row(p, "to.Model D").on && !p.find("to.Launchkey 49") && !p.find("to.Pad Box"));
        SAME(commandFor(row(p, "to.Model D"), "false"), "route remove \"Launchkey 49\" \"Model D\"");
        SAME(commandFor(row(p, "test"), ""), "send note \"Launchkey 49\" 60 length=300");
        SAME(commandFor(row(p, "dev.Pad Box"), "true"), "midi device \"Pad Box\"");

        w.midiPort = "Pad Box";  // it only gives, and has said nothing
        p = makePage("devices", w);
        SAME(watchedPort(w), "Pad Box");
        SAME(row(p, "keys").title, "No key is down");
        CHECK(p.find("ctl.none") && !p.find("test") && row(p, "clockfrom").on);
        w.midiPort = "Model D";  // it only takes: there is nothing to watch
        p = makePage("devices", w);
        SAME(watchedPort(w), "");
        CHECK(!p.find("keys") && p.find("test") && row(p, "clockto").on);
        w.midiPort = "unplugged";
        SAME(watchedPort(w), "Launchkey 49");
        SAME(watchedPort(World()), "");
    }

    // ── Wi-Fi and Bluetooth ─────────────────────────────────────────────────────────────────
    void network()
    {
        World w = full();
        Page p = makePage("network", w);
        CHECK(row(p, "wifi").on && row(p, "wifi").asks);
        SAME(row(p, "wifi").sub, "Connected to Studio \xC2\xB7 192.168.1.20");
        SAME(commandFor(row(p, "wifi"), "false"), "wifi false");
        SAME(commandFor(row(p, "net.Studio"), ""), "wifi disconnect");
        SAME(row(p, "net.Studio").moreLine, "wifi forget Studio");
        SAME(commandFor(row(p, "net.Cafe"), ""), "wifi connect Cafe");
        CHECK(!row(p, "net.Cafe").typed && row(p, "net.Cafe").moreLine.empty() && !row(p, "net.Office").enabled);
        const Row room = row(p, "net.Rehearsal Room");
        CHECK(room.typed && room.secret);
        SAME(room.error, "The password is wrong.");
        SAME(commandFor(room, "my \"secret\" words"), "wifi connect \"Rehearsal Room\" password=\"my \\\"secret\\\" words\"");
        CHECK(p.find("hidden") && !p.find("hidden.password"));
        w.hiddenNetwork = "Backstage";
        SAME(commandFor(row(makePage("network", w), "hidden.password"), "12345678"), "wifi join Backstage password=12345678");

        SAME(commandFor(row(p, "bt.00:11:22:33:44:02"), ""), "bluetooth disconnect 00:11:22:33:44:02");
        SAME(commandFor(row(p, "bt.00:11:22:33:44:01"), ""), "bluetooth connect 00:11:22:33:44:01");
        SAME(commandFor(row(p, "bt.00:11:22:33:44:04"), ""), "bluetooth pair 00:11:22:33:44:04");
        CHECK(!row(p, "bt.00:11:22:33:44:03").enabled);  // it is being paired
        // What it asks stands right under it.
        const Group *bt = nullptr;
        for (const Group &g : p.groups) if (g.id == "bluetooth") bt = &g;
        for (size_t i = 0; bt && i + 1 < bt->rows.size(); ++i) if (bt->rows[i].id == "bt.00:11:22:33:44:03") SAME(bt->rows[i + 1].id, "pair.code");
        SAME(row(p, "pair.code").value, "482913");
        SAME(commandFor(row(p, "pair.yes"), ""), "bluetooth answer on");
        SAME(commandFor(row(p, "pair.no"), ""), "bluetooth answer off");
        patch(w.net, "net.state", "pairing_kind=", "pairing_kind=type");
        CHECK(row(makePage("network", w), "pair.type").typed && !makePage("network", w).find("pair.yes"));

        // A password is written down nowhere: not in the page's text, not in what waits.
        Pending q;
        q.ask("network", room, "hunter22", commandFor(room, "hunter22"), 0);
        q.apply(p, 1);
        CHECK(row(p, "net.Rehearsal Room").pending && textOf(p).find("hunter22") == std::string::npos && row(p, "net.Rehearsal Room").wanted.empty());

        patch(w.net, "net.state", "wifi=", "wifi=false");
        p = makePage("network", w);
        CHECK(!row(p, "wifi").on && !p.find("net.Studio") && !p.find("wifi.scan"));
        patch(w.net, "net.state", "bluetooth_available=", "bluetooth_available=false");
        CHECK(!row(makePage("network", w), "bluetooth").enabled || row(makePage("network", w), "bluetooth").sub.empty());
        // The switch: `ok` means asked, and `failed` ends it with its words.
        w = full();
        const Row sw = row(makePage("network", w), "wifi");
        const unsigned t = q.ask("network", sw, "false", commandFor(sw, "false"), 10);
        q.answered(t, true, "");
        q.stateRead("net", 20);
        p = makePage("network", w);
        q.apply(p, 30);
        CHECK(row(p, "wifi").pending);
        q.event("net", {"failed", {{"what", "wifi.power"}, {"reason", "This user may not change it."}}});
        p = makePage("network", w);
        q.apply(p, 40);
        SAME(row(p, "wifi").error, "This user may not change it.");
    }

    // ── a change on its way ─────────────────────────────────────────────────────────────────
    void pending()
    {
        World w = full();
        Pending q;
        const auto shown = [&](const char *page, const char *id, double now) { Page p = makePage(page, w); q.apply(p, now); return row(p, id); };
        const auto ask = [&](const char *page, const char *id, const std::string &value, double now) {
            const Row r = row(makePage(page, w), id);
            q.now(now);
            return q.ask(page, r, value, commandFor(r, value), now);
        };

        // Audio's ok only means asked: the row waits until the state has the value (R-SET-8).
        unsigned t = ask("audio", "buffer", "128", 0);
        CHECK(shown("audio", "buffer", 1).pending);
        q.answered(t, true, "");
        q.stateRead("audio", 100);
        Row r = shown("audio", "buffer", 100);
        CHECK(r.pending && r.wanted == "128" && r.current == "auto");
        patch(w.audio, "audio.state", "setting quantum=", "setting quantum=128");
        r = shown("audio", "buffer", 200);
        CHECK(!r.pending && r.error.empty() && r.current == "128" && !q.waiting());

        // ... or until request.failed, whose words are shown, and the service's value stands.
        t = ask("audio", "rate", "96000", 300);
        q.answered(t, true, "");
        q.event("audio", {"request.failed", {{"what", "output"}, {"reason", "another one"}}});
        CHECK(shown("audio", "rate", 310).pending);
        q.event("audio", {"request.failed", {{"what", "set rate"}, {"reason", "the device refused 96000"}}});
        r = shown("audio", "rate", 320);
        CHECK(!r.pending && r.current == "auto");
        SAME(r.error, "the device refused 96000");
        SAME(shown("audio", "rate", 9999).error, "the device refused 96000");  // it stays to be read
        t = ask("audio", "rate", "44100", 10000);
        SAME(shown("audio", "rate", 10001).error, "");                          // until the next try
        SAME(shown("audio", "rate", 10000 + Pending::kPatienceMs + 1).error, "No answer from synos-audio.");
        q.forget("audio");
        SAME(shown("audio", "rate", 20000).error, "");

        // A refusal at once.
        t = ask("midi", "signature", "7/8", 0);
        q.answered(t, false, "signature: no");
        SAME(shown("midi", "signature", 1).error, "signature: no");
        // A service that made something else of it: its value stands, without an error.
        t = ask("midi", "bpm", "121.0", 0);
        q.answered(t, true, "");
        CHECK(shown("midi", "bpm", 1).pending);
        q.stateRead("clock", 5);
        r = shown("midi", "bpm", 6);
        CHECK(!r.pending && r.error.empty() && currentValue(r) == "120.0");
        // The second tap makes the first one void: its late answer changes nothing.
        const unsigned old = ask("midi", "bpm", "122.0", 10);
        ask("midi", "bpm", "123.0", 11);
        q.answered(old, false, "too late");
        r = shown("midi", "bpm", 12);
        CHECK(r.pending && r.wanted == "123.0" && r.error.empty());
        q.gone("clock", "synos-clock stopped before it answered.");
        SAME(shown("midi", "bpm", 13).error, "synos-clock stopped before it answered.");

        // The shell says `setting.changed`, or `error`.
        ask("display", "motion", "true", 0);
        CHECK(shown("display", "motion", 1).pending);
        w.shell["reduced-motion"] = "true";
        CHECK(!shown("display", "motion", 2).pending);
        ask("display", "scale", "1.3", 3);
        q.event("shell", {"error", {{"message", "scale: no"}}});
        SAME(shown("display", "scale", 4).error, "scale: no");

        // A connection that was removed: the row goes, and nothing waits for ever.
        t = ask("midi", "route.Launchkey 49 > Model D", "", 0);
        q.answered(t, true, "");
        w.control = Service();
        Page p = makePage("midi", w);
        q.apply(p, 1);
        q.forget("display");
        CHECK(!q.waiting());
    }
}

int main(int argc, char **argv)
{
    const std::pair<const char *, std::function<void()>> all[] = {{"pages", pages}, {"absent", absent}, {"audio", audio}, {"video", video}, {"live", live}, {"midi", midi}, {"devices", devices}, {"network", network}, {"rest", rest}, {"pending", pending}};
    if (argc != 3) return 2;
    root = argv[1];
    bool ran = false;
    for (const auto &t : all)
        if (argv[2] == std::string(t.first)) { t.second(); ran = true; }
    if (!ran) { std::printf("no test '%s'\n", argv[2]); return 2; }
    std::printf("%s: %d failed\n", argv[2], failures);
    return failures ? 1 : 0;
}
