/*
 *  synos.monitor — the model against lines the real services wrote (tests/dumps), with no window and no socket.
 *
 *    synos_monitor_model_tests <dumps dir>
 */
#include "MonitorModel.h"
#include <cstdio>
#include <fstream>
#include <map>

using namespace arstro;
using namespace arstro::monitor;

static int gFailed = 0, gChecks = 0;
#define CHECK(c) do { ++gChecks; if (!(c)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { ++gChecks; const std::string x_ = (a), y_ = (b); if (x_ != y_) { ++gFailed; \
    std::printf("FAIL %s:%d  %s\n  got  '%s'\n  want '%s'\n", __FILE__, __LINE__, #a, x_.c_str(), y_.c_str()); } } while (0)

static std::string gDumps;

static std::vector<std::string> dump(const std::string &name)
{
    std::ifstream in(gDumps + "/" + name);
    std::vector<std::string> out;
    for (std::string l; std::getline(in, l);) out.push_back(l);
    if (out.empty()) { std::printf("no dump %s\n", name.c_str()); std::exit(2); }
    return out;
}
/** The dump with some of its `key=value` lines said differently. */
static std::vector<std::string> with(std::vector<std::string> lines, const std::vector<std::string> &changes)
{
    for (const std::string &c : changes)
    {
        const std::string key = c.substr(0, c.find('=') + 1);
        bool found = false;
        for (std::string &l : lines)
            if (l.compare(0, key.size(), key) == 0) { l = c; found = true; }
        CHECK(found);
    }
    return lines;
}
static svc::Result ok(std::vector<std::string> lines = {}) { svc::Result r; r.ok = true; r.lines = std::move(lines); return r; }
static svc::Result no(const std::string &why) { svc::Result r; r.error = why; return r; }

struct Bench
{
    MonitorModel m;
    double now = 1000;
    std::string all;                 // every line it ever sent
    Bench()
    {
        m.clockText = [] { return std::string("13:04:22"); };
        m.tick(now);
    }
    std::string asked()
    {
        std::string s;
        for (const feed::Ask &a : m.take()) s += (s.empty() ? "" : " | ") + a.service + ": " + a.line;
        if (!s.empty()) all += s + " | ";
        return s;
    }
    void pass(double ms) { now += ms; m.tick(now); }
    void event(const std::string &service, const std::string &line)
    {
        svc::Event e;
        CHECK(svc::parseRecord(line, e));
        m.event(service, e);
    }
    void answer(const std::string &service, std::vector<std::string> lines) { m.reply(service, "state --full", ok(std::move(lines))); }
    void serve(const std::string &service, std::vector<std::string> lines)
    {
        m.opened(service);
        asked();
        answer(service, std::move(lines));
    }
    const MonitorModel::View &v() { return m.view(); }
};

int main(int argc, char **argv)
{
    gDumps = argc > 1 ? argv[1] : "dumps";
    const auto guard = dump("guard.txt"), audio = dump("audio.txt"), clock = dump("clock.txt"), check = dump("check.txt");

    // R-MON-2: not known is "—", a measured 0 is 0, and no number is ever "-0".
    CHECK_EQ(figure({}, 0, "%"), "—");
    CHECK_EQ(figure(0.0, 0, "%"), "0 %");
    CHECK_EQ(figure(-0.04, 1), "0.0");
    CHECK_EQ(figure(-12.0, 0, "°C"), "-12 °C");
    CHECK_EQ(word(""), "—");

    // The guard's own lines (R-MON-4, R-MON-7).
    {
        Bench b;
        b.m.opened("guard");
        CHECK_EQ(b.asked(), "guard: state --full | guard: check");
        CHECK(b.v().guard.life == Life::Reading);
        b.answer("guard", guard);
        const Guard &g = b.v().guard;
        CHECK(g.life == Life::Here && g.available && g.rtGranted && g.kernelRt);
        CHECK_EQ(figure(g.cpu, 0, "%"), "—");        // it said cpu_percent=""
        CHECK_EQ(figure(g.temp, 1, "°C"), "52.3 °C");
        CHECK_EQ(figure(g.tempLimit, 0), "85");
        CHECK_EQ(g.governor, "schedutil,ondemand");
        CHECK(g.cores.size() == 8);
        CHECK(g.cores[3].kind == "small" && !g.cores[3].audio && g.cores[6].audio && !g.cores[6].percent);
        CHECK(g.threads.size() == 7);
        CHECK(g.threads[0].role == "irq" && g.threads[1].role == "clock" && g.threads[6].role.empty());
        CHECK(!g.threads[0].asWanted && g.threads[0].scheduling == "fifo 50" && g.threads[0].wanted == "fifo 90" && g.threads[0].wantedCores == "6-7");

        // stats: a core it cannot read stays unknown, a short list leaves the rest unknown.
        b.pass(100);
        b.event("guard", "stats cpu_percent=41.5 temp_c=60 mem_used_mb=2100 disk_free_gb=20 load=2 throttled=false governor=performance cores=\"12,-,0,99.5\"");
        CHECK_EQ(figure(g.cpu, 1), "41.5");
        CHECK_EQ(figure(g.cores[0].percent, 0) + " " + figure(g.cores[1].percent, 0) + " " + figure(g.cores[2].percent, 0) + " " + figure(g.cores[3].percent, 1) + " " + figure(g.cores[4].percent, 0),
                 "12 — 0 99.5 —");
        CHECK_EQ(g.governor, "performance");
        CHECK(b.asked().empty());
        // Slowed down: the mark at once, the reason is fetched.
        b.event("guard", "stats cpu_percent=41 temp_c=\"\" throttled=true cores=1");
        CHECK(g.throttled);
        CHECK_EQ(figure(g.temp, 1), "—");
        CHECK_EQ(b.asked(), "guard: state --full");
        b.answer("guard", with(guard, {"throttled=true", "throttle_reason=\"too hot\""}));
        CHECK_EQ(g.throttleReason, "too hot");
        b.answer("guard", with(guard, {"rt_granted=false", "rt_reason=\"not permitted\""}));
        CHECK(!g.rtGranted && g.rtReason == "not permitted");
    }
    // R-MON-3: a fixed length, and a silence is a break.
    {
        Bench b;
        b.serve("guard", guard);
        for (int i = 0; i < 1000; ++i)
        {
            b.pass(1000);
            b.event("guard", "stats cpu_percent=" + std::to_string(i % 100));
        }
        CHECK(b.v().cpu.samples.size() == History::kLength);
        CHECK(b.v().cpu.samples.back().at == b.now && *b.v().cpu.samples.back().value == 99);
        b.m.missing("guard");
        CHECK(!b.v().cpu.samples.back().value);
        const size_t n = b.v().cpu.samples.size();
        b.m.missing("guard");                          // once, not one per try
        CHECK(b.v().cpu.samples.size() == n);
        CHECK(b.v().guard.life == Life::Missing && b.v().guard.cores.empty());
        CHECK_EQ(figure(b.v().guard.temp, 0), "—");
        b.asked();
        b.serve("guard", guard);                       // it comes back by itself, with its history
        CHECK(b.v().guard.life == Life::Here && b.v().cpu.samples.size() == n);
    }
    // A service that is connected and silent: its last numbers are not the present ones.
    {
        Bench b;
        b.serve("guard", guard);
        b.event("guard", "stats cpu_percent=40 temp_c=50 cores=\"1,2\"");
        b.asked();
        b.pass(MonitorModel::kStaleMs - 1);
        CHECK(b.v().guard.cpu && b.v().guard.temp);
        b.pass(2);
        CHECK(!b.v().guard.cpu && !b.v().guard.temp && !b.v().guard.cores[0].percent && !b.v().cpu.samples.back().value);
        CHECK(b.asked().find("guard: state --full") != std::string::npos);
    }
    // R-MON-5: a graph that does not run has no block time; 0 is not a measurement of it.
    {
        Bench b;
        b.serve("audio", audio);
        const Sound &s = b.v().sound;
        CHECK_EQ(figure(s.rate, 0) + " " + figure(s.quantum, 0) + " " + figure(s.latency, 2) + " " + figure(s.xruns, 0), "48000 1024 22.33 0");
        CHECK(!s.running && !s.load && !s.estimated && b.v().load.samples.empty());
        CHECK_EQ(s.output, "Scarlett 2i2 output");
        b.answer("audio", with(audio, {"clock_from=running", "load_percent=31.5"}));
        CHECK(s.load && *s.load == 31.5 && b.v().load.samples.size() == 1);
        b.answer("audio", with(audio, {"clock_from=running", "load_percent=31.5", "xruns_measured=false"}));
        CHECK(!s.counted && !s.xruns && !s.load);      // nobody counts: not 0
        CHECK(!b.v().load.samples.back().value);
        b.answer("audio", with(audio, {"rate_now=0", "latency_ms=0", "latency_from=estimate"}));
        CHECK(!s.rate && !s.latency && s.estimated);
        b.answer("audio", with(audio, {"available=false", "reason=\"no PipeWire\""}));
        CHECK(!s.available && !s.quantum && s.reason == "no PipeWire");
    }
    // A drop-out names who was late.
    {
        Bench b;
        b.serve("audio", audio);
        b.event("audio", "xrun node=fx driver=alsa_output.scarlett count=3 total=4");
        b.event("audio", "xrun node=\"\" driver=x count=1 total=5");
        const auto &d = b.v().dropouts;
        CHECK(d.size() == 2 && d[0].node == "fx" && d[0].count == 3 && d[0].clock == "13:04:22" && d[1].node.empty());
        CHECK(d[1].at > d[0].at);                      // in one tick, and still two
        CHECK_EQ(figure(b.v().sound.xruns, 0), "5");
        CHECK_EQ(b.asked(), "audio: state --full");    // two events, one question
        for (int i = 0; i < 200; ++i) b.event("audio", "xrun node=a count=1 total=9");
        CHECK(d.size() == MonitorModel::kDropouts);
        b.m.missing("audio");
        CHECK(!b.v().sound.xruns && d.size() == MonitorModel::kDropouts);   // they happened
    }
    // R-MON-6: the clock's 0 before its first wake-up, and without MIDI, is "—".
    {
        Bench b;
        b.serve("clock", clock);
        const Time &c = b.v().time;
        CHECK(c.playing && !c.midi && !c.late && !c.jitter && !c.jitterPeak && c.signature == "4/4");
        CHECK_EQ(figure(c.bpm, 1), "128.5");
        b.answer("clock", with(clock, {"wake_late_us=73", "setting source=midi", "midi_locked=true", "midi_jitter_ms=0.4", "midi_jitter_peak_ms=1.2"}));
        CHECK_EQ(figure(c.late, 0) + " " + figure(c.jitter, 1) + " " + figure(c.jitterPeak, 1), "73 0.4 1.2");
        CHECK(!c.rtGranted && c.rtReason.find("Operation not permitted") != std::string::npos);
    }
    // R-MON-8: the list as the guard wrote it, and again on request.
    {
        Bench b;
        b.serve("guard", guard);
        CHECK(b.v().guard.checking);
        b.m.reply("guard", "check", ok(check));
        const Guard &g = b.v().guard;
        CHECK(!g.checking && g.checks.size() == 10);
        CHECK(g.checks[7].name == "isolated_cores" && g.checks[7].result == "warn" && g.checks[7].fix == "add isolcpus=6-7 to the kernel's command line");
        b.m.checkAgain();
        b.m.checkAgain();
        CHECK_EQ(b.asked(), "guard: check");
        b.m.reply("guard", "check", no("busy"));
        CHECK(!g.checking && g.checks.size() == 10);
    }
    // R-MON-9: measured with priority, without it, refused, and never answered.
    {
        Bench b;
        b.m.measure();
        CHECK(b.asked().empty());                      // nobody to ask
        b.serve("guard", guard);
        const Guard &g = b.v().guard;
        b.m.measure();
        b.m.measure();
        CHECK_EQ(b.asked(), "guard: measure jitter seconds=5");
        CHECK(g.measuring && !g.jitter);
        b.m.reply("guard", "measure jitter seconds=5", ok());
        CHECK(g.measuring);                            // "ok" is not the result
        b.answer("guard", guard);                      // a state in the middle does not end it either
        CHECK(g.measuring);
        b.event("guard", "jitter.done min_us=1 avg_us=4.4 p99_us=20 max_us=51 missed=0 samples=5000 rt=true scheduling=\"fifo 80\" cores=6-7 reason=\"\"");
        CHECK(!g.measuring && g.jitter && g.jitter->rt && *g.jitter->max == 51 && g.jitter->scheduling == "fifo 80");
        b.m.measure();
        b.asked();
        b.event("guard", "jitter.done min_us=50 avg_us=60 p99_us=900 max_us=4100 missed=2 samples=5000 rt=false scheduling=normal cores=6-7 reason=\"not permitted\"");
        CHECK(!g.jitter->rt && g.jitter->reason == "not permitted" && *g.jitter->missed == 2);
        b.m.measure();
        b.asked();
        b.m.reply("guard", "measure jitter seconds=5", no("a measurement is already running"));
        CHECK(!g.measuring && g.jitterError == "a measurement is already running");
        b.m.measure();
        CHECK(g.measuring && g.jitterError.empty());
        b.asked();
        b.pass(10100);
        CHECK(!g.measuring && !g.jitterError.empty());
    }
    // R-MON-10, R-MON-11: only questions, at a low rate; behind another app only the history's.
    {
        Bench b;
        b.serve("guard", guard);
        b.serve("audio", audio);
        b.serve("clock", clock);
        const auto minute = [&] {
            std::map<std::string, int> n;
            for (int i = 0; i < 300; ++i)
            {
                b.pass(200);
                if (i % 10 == 0) b.event("guard", "stats cpu_percent=1");
                for (const feed::Ask &a : b.m.take())
                {
                    ++n[a.service + " " + a.line];
                    b.all += a.line + " | ";
                    b.m.reply(a.service, a.line, a.line == "threads" ? ok(guard) : ok(a.service == "audio" ? audio : a.service == "clock" ? clock : guard));
                }
            }
            return n;
        };
        minute();
        auto n = minute();
        CHECK(n["audio state --full"] == 30 && n["clock state --full"] == 30 && n["guard threads"] == 6 && n["guard state --full"] == 0);
        // With the guard's report, not between two of them: one stretch of drawing for all.
        b.pass(2600);
        b.asked();
        b.answer("audio", audio);
        b.answer("clock", clock);
        b.pass(1600);
        CHECK_EQ(b.asked(), "");
        b.event("guard", "stats cpu_percent=1");
        b.pass(1);
        CHECK_EQ(b.asked(), "audio: state --full | clock: state --full");
        b.answer("audio", audio);
        b.answer("clock", clock);
        b.m.setInFront(false);
        n = minute();
        CHECK(n["audio state --full"] >= 29 && n["clock state --full"] == 0 && n["guard threads"] == 0);
        const unsigned before = b.m.revision();
        b.pass(2600);
        for (const feed::Ask &a : b.m.take()) b.m.reply(a.service, a.line, ok(audio));
        CHECK(b.m.revision() == before);               // the same answer costs no frame
        b.m.measure();
        b.m.checkAgain();
        b.asked();
        std::string rest = b.all;
        for (const char *q : {"measure jitter seconds=5", "state --full", "threads", "check"})
            for (size_t at; (at = rest.find(q)) != std::string::npos;) rest.erase(at, std::string(q).size());
        for (const char *w : {"guard: ", "audio: ", "clock: ", " | "})
            for (size_t at; (at = rest.find(w)) != std::string::npos;) rest.erase(at, std::string(w).size());
        CHECK_EQ(rest, "");
    }
    // An answer the service never gave to the old connection does not block the new one.
    {
        Bench b;
        b.m.opened("audio");
        b.asked();
        b.m.missing("audio");
        b.m.opened("audio");
        CHECK_EQ(b.asked(), "audio: state --full");
    }
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
