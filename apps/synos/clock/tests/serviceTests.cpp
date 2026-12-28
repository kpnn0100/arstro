/* The service by its lines, with a time the test decides, and the page as another program sees it. */
#include "../../svc/tests/Check.h"
#include "ClockService.h"
#include "clock/Clock.h"
#include "svc/Client.h"
#include <memory>
#include <random>

using namespace arstro::clock;
using namespace arstro::svc;

struct Bench
{
    Service svc{{"clock", "1.0", ""}};
    std::unique_ptr<ClockService> c;
    std::vector<std::string> events;
    int64_t t = monotonicNs();
    std::string error;
    explicit Bench(const std::string &settings = "")
    {
        c = std::make_unique<ClockService>(svc, Options{});
        c->now = [this] { return t; };
        svc.subscribe([this](const Event &e) { events.push_back(formatRecord(e)); });
        if (!settings.empty()) CHECK(svc.settingsFile(settings, error));
        CHECK(svc.start(error));
    }
    ~Bench() { svc.finish(); }
    std::string run(const std::string &line)
    {
        const Result r = svc.run(line);
        return r.ok ? r.text() : "error: " + r.error;
    }
    std::string get(const std::string &k) { return State(svc.run("get " + k).lines).text(k); }
    int saw(const std::string &prefix) const
    {
        int n = 0;
        for (const std::string &e : events) n += e.compare(0, prefix.size(), prefix) == 0;
        return n;
    }
    /** The beat at the test's time, from what is on the page. (Clock::beatAt() would compare the test's
     *  time with the real heartbeat and call the service dead.) */
    double beat(arstro::clock::Clock &page, int64_t ahead = 0)
    {
        const Timeline l = page.timeline(monotonicNs());
        CHECK(l.anchorNs == c->timeline().anchorNs && l.playing == c->timeline().playing);
        return l.beatAt(t + ahead);
    }
    void pass(double ms) { t += (int64_t)(ms * 1e6); }
};

static void commands()
{
    Bench b;
    arstro::clock::Clock reader;
    CHECK(reader.open());
    CHECK_EQ(b.get("available"), "true");
    CHECK_EQ(b.get("reason"), "");
    CHECK_EQ(b.get("bpm") + " " + b.get("playing") + " " + b.get("bar") + " " + b.get("beat") + " " + b.get("signature") + " " + b.get("source"),
             "120 false 1 1 4/4 internal");
    CHECK_EQ(b.run("play"), "");
    CHECK(b.saw("transport.changed playing=true bar=1 beat=1 why=play") == 1);
    b.pass(2500);
    CHECK_EQ(b.get("bar") + "." + b.get("beat"), "2.2");
    CHECK(b.beat(reader) == 5);
    CHECK(reader.now().playing && reader.now().running);

    // A new tempo: the page gives the same beat before and after, and then the new slope.
    CHECK_EQ(b.run("set bpm=90"), "");
    CHECK(b.saw("tempo.changed bpm=90 source=internal") == 1);
    CHECK(b.beat(reader) == 5);
    CHECK(std::fabs(b.beat(reader, 2000000000) - 8) < 1e-12);
    CHECK_EQ(b.run("set signature=3/4"), "");
    CHECK(b.beat(reader) == 5);
    CHECK_EQ(b.get("bar") + "." + b.get("beat"), "2.2");

    CHECK_EQ(b.run("locate 5.2"), "");
    CHECK(b.saw("transport.changed playing=true bar=5 beat=2 why=locate") == 1);
    CHECK(b.beat(reader) == 13);
    CHECK_EQ(b.run("nudge 20"), "");
    CHECK(std::fabs(b.beat(reader) - 13.03) < 1e-9);
    CHECK_EQ(b.run("nudge -20"), "");
    CHECK_EQ(b.run("stop"), "");
    b.pass(1000);
    CHECK(std::fabs(b.beat(reader) - 13) < 1e-9);
    const int n = (int)b.events.size();
    CHECK_EQ(b.run("stop"), "");
    CHECK((int)b.events.size() == n);  // nothing happened, nothing said

    // The same thing twice.
    CHECK(b.svc.state() == b.svc.state());

    // Every refusal, by name, and nothing changed.
    const std::string before = b.svc.run("state").text();
    CHECK_EQ(b.run("set bpm=19"), "error: bpm: '19' is outside 20 to 300 bpm");
    CHECK_EQ(b.run("set bpm=fast"), "error: bpm: 'fast' is not a number");
    for (const char *s : {"4", "/4", "4/", "0/4", "33/4", "4/3", "4/32", "04/4", "4/04", "a/4", "4/4/4", "-1/4"})
        CHECK_EQ(b.run(std::string("set signature=") + s), std::string("error: signature: '") + s + "' is not 1 to 32 / 1, 2, 4, 8 or 16");
    CHECK_EQ(b.run("set source=link"), "error: source: 'link' is not one of internal|midi");
    CHECK_EQ(b.run("set signature=3/8 bpm=999"), "error: bpm: '999' is outside 20 to 300 bpm");
    for (const char *s : {"0", "1.0", "x", "1.", ".1", "1.2.3", "9999999", "-1"})
        CHECK_EQ(b.run(std::string("locate ") + s), std::string("error: position: '") + s + "' is not <bar> or <bar>.<beat>, both from 1");
    CHECK_EQ(b.run("locate 1.4"), "error: position: there is no beat 4 in a bar of 3/4");
    CHECK_EQ(b.run("nudge 5"), "error: nothing is playing; use locate");
    CHECK_EQ(b.run("nudge 501"), "error: ms: '501' is outside -500 to 500 ms");
    CHECK_EQ(b.run("midi tick 5"), "error: this clock leads (source=internal); set source=midi to follow");
    CHECK_EQ(b.run("midi start"), "error: this clock leads (source=internal); set source=midi to follow");
    CHECK_EQ(b.run("swing 60"), "error: unknown command 'swing' — see help");
    CHECK_EQ(b.run("tap at=5"), "error: at: more than a second away from now (it is CLOCK_MONOTONIC, in ns)");
    std::string after = b.svc.run("state").text();
    CHECK(after.substr(0, after.find("lastError")) == before.substr(0, before.find("lastError")));

    b.run("locate 1");
    b.run("play");
    b.pass(10);
    CHECK_EQ(b.run("nudge -200"), "error: ms: that is before the beginning");
    CHECK(b.saw("error ") == 0);
}

static void tapping()
{
    Bench b;
    CHECK_EQ(b.run("tap"), "taps=1 bpm=120\n");
    b.pass(400);
    CHECK_EQ(b.run("tap"), "taps=2 bpm=150\n");
    b.pass(400 + 35);                              // the line came 35 ms late; the finger did not
    CHECK_EQ(b.run("tap at=" + std::to_string(b.t - 35000000)), "taps=3 bpm=150\n");
    CHECK_EQ(b.get("bpm"), "150");
    b.pass(5000);
    CHECK_EQ(b.run("tap"), "taps=1 bpm=150\n");
    b.pass(100);
    CHECK_EQ(b.run("tap"), "error: tapped 600 bpm, which is outside 20 to 300");
    CHECK_EQ(b.get("bpm"), "150");
}

struct Sender
{
    Bench &b;
    double tick;                    // ns, when the next tick is meant
    double bpm = 125, jitter = 0;
    std::mt19937 rng{3};
    explicit Sender(Bench &x) : b(x), tick((double)x.t + 1e6) {}
    void ticks(int n, const std::function<void()> &after = {})
    {
        std::uniform_real_distribution<double> j(0, 2 * jitter);
        for (int i = 0; i < n; ++i)
        {
            const int64_t at = (int64_t)(tick + j(rng));
            b.t = at + 300000;      // the line takes 0.3 ms to get here
            CHECK_EQ(b.run("midi tick " + std::to_string(at)), "");
            if (after) after();
            tick += 6e10 / 24 / bpm;
        }
    }
};

static void following()
{
    Bench b;
    arstro::clock::Clock page;
    CHECK(page.open());
    CHECK_EQ(b.run("set source=midi"), "");
    CHECK_EQ(b.run("set bpm=100"), "error: bpm: the tempo follows the incoming MIDI clock; set source=internal first");
    CHECK_EQ(b.run("tap"), "error: the tempo follows the incoming MIDI clock; set source=internal first");
    CHECK_EQ(b.run("midi tick 5"), "error: at: more than a second away from now (it is CLOCK_MONOTONIC, in ns)");

    Sender s(b);
    s.jitter = 5e5;
    s.ticks(48);                                       // a clock while stopped: only the tempo follows
    CHECK_EQ(b.get("playing"), "false");
    CHECK_EQ(b.get("bpm"), "125");
    CHECK(b.saw("midi.locked") == 1);
    CHECK_EQ(b.get("midi_locked"), "true");
    CHECK_EQ(b.run("midi tick " + std::to_string(b.t - 900000000)), "error: at: not later than the tick before it");

    CHECK_EQ(b.run("midi start"), "");
    CHECK_EQ(b.get("playing"), "false");               // it begins with the first tick
    const double first = s.tick + s.jitter;            // the mean delay of the ticks counts as delay
    s.ticks(1);
    CHECK_EQ(b.get("playing"), "true");
    double worst = 0, step = 0, last = b.beat(page);
    int64_t lastT = b.t;
    s.ticks(24 * 32, [&] {
        const double beat = b.beat(page), meant = ((double)b.t - first) * 125 / 6e10;
        worst = std::max(worst, std::fabs(beat - meant));
        // Never a step: from tick to tick the beat moves by what the tempo says, within the steering.
        step = std::max(step, std::fabs((beat - last) / ((double)(b.t - lastT) * 125 / 6e10) - 1));
        last = beat;
        lastT = b.t;
    });
    std::printf("following 125 bpm with +-0.5 ms: position within %.2f ms, speed within %.1f %%\n", worst * 6e4 / 125, step * 100);
    CHECK(worst * 6e4 / 125 < 0.6);                    // ms
    CHECK(step < 0.105);
    CHECK_EQ(b.get("bar") + "." + b.get("beat"), "9.1");
    CHECK(b.saw("transport.changed") == 2);            // start, first tick; no jump after that
    CHECK(b.saw("tempo.changed") <= 2);

    // The sender goes to 140 while playing: still on its beat.
    const double from = s.tick, beats = 24 * 32 + 1;
    s.bpm = 140;
    s.ticks(24 * 8);
    CHECK_EQ(b.get("bpm"), "140");
    CHECK(std::fabs(b.beat(page) - (beats / 24 + ((double)b.t - from - s.jitter) * 140 / 6e10)) < 0.01);
    CHECK(b.saw("transport.changed") == 2);

    // Stop, continue: the next tick is the next tick.
    const double stood = (beats + 24 * 8) / 24;
    CHECK_EQ(b.run("midi stop"), "");
    CHECK(std::fabs(b.beat(page) - stood) < 1e-9);
    s.ticks(10);
    CHECK(std::fabs(b.beat(page) - stood) < 1e-9);
    CHECK_EQ(b.run("midi continue"), "");
    s.ticks(25);
    CHECK(std::fabs(b.beat(page) - (stood + 1)) < 0.01);
    CHECK_EQ(b.run("midi stop"), "");
    CHECK_EQ(b.run("midi position 32"), "");
    CHECK(b.beat(page) == 8);
    CHECK_EQ(b.get("bar") + "." + b.get("beat"), "3.1");

    // The cable is pulled: it plays on.
    b.run("midi continue");
    s.ticks(48);
    const double at = b.beat(page);
    b.pass(600);
    b.c->checkMidi();
    CHECK(b.saw("midi.lost bpm=140") == 1);
    CHECK_EQ(b.get("midi_locked") + " " + b.get("playing"), "false true");
    CHECK(std::fabs(b.beat(page) - at - 0.6 * 140 / 60) < 0.01);
    // It comes back, somewhere between two ticks: no jump.
    const int moves = b.saw("transport.changed");
    s.tick = (double)b.t + 7e6;
    s.ticks(48);
    CHECK_EQ(b.get("midi_locked"), "true");
    CHECK(b.saw("transport.changed") == moves);
    // The same when the first tick after the silence comes before anyone noticed the silence.
    s.tick = (double)b.t + 640e6;
    s.ticks(24);
    CHECK(b.saw("midi.lost") == 2);
    CHECK(b.saw("transport.changed") == moves);
    // Without a start from the sender, play works.
    b.run("stop");
    b.run("locate 1");
    b.run("play");
    s.ticks(24);
    CHECK(std::fabs(b.beat(page) - 1) < 0.06);

    // This clock leads again, from the tempo that is there.
    const double held = b.beat(page);
    CHECK_EQ(b.run("set source=internal"), "");
    CHECK(b.beat(page) == held);
    CHECK_EQ(b.get("bpm"), "140");
    CHECK_EQ(b.run("set bpm=90"), "");
    CHECK(b.saw("error ") == 0);
}

static void restart(const TempDir &dir)
{
    const std::string conf = dir.path + "/clock.conf";
    arstro::clock::Clock page;
    int64_t t = 0;
    {
        Bench b(conf);
        CHECK(page.open());
        b.run("set bpm=128 signature=7/8");
        b.run("play");
        b.pass(2000);
        b.t = t = monotonicNs();
        b.c->crash();
        b.svc.stop();
    }
    const double expected = page.beatAt(t + 2000000000);
    {
        // With a settings file that never got the last change.
        std::ofstream(conf) << "bpm=100\n";
        Bench b(conf);
        CHECK_EQ(b.get("playing") + " " + b.get("bpm") + " " + b.get("signature"), "true 128 7/8");
        CHECK(std::fabs(page.beatAt(t + 2000000000) - expected) < 1e-9);
        CHECK(b.saw("transport.changed playing=true") == 1);
    }
    CHECK(!page.now().playing);  // a clean end stops the transport
    {
        std::ofstream(conf) << "signature=9/9\nbpm=77\n";
        Bench b(conf);
        CHECK_EQ(b.get("signature") + " " + b.get("bpm") + " " + b.get("playing"), "4/4 77 false");
        CHECK(b.saw("error message=\"signature: '9/9' in the settings") == 1);
    }
}

static void withoutPage(const TempDir &dir)
{
    // The page cannot be made: the service still runs and says why (R-SYNOS-9).
    ::setenv("SYNOS_RUNTIME_DIR", (dir.path + "/nowhere").c_str(), 1);
    {
        Bench b;
        CHECK_EQ(b.get("available"), "false");
        CHECK(b.get("reason").find("cannot open " + dir.path + "/nowhere/clock.page") == 0);
        CHECK_EQ(b.run("play"), "");
        CHECK_EQ(b.get("playing"), "true");
    }
    ::setenv("SYNOS_RUNTIME_DIR", dir.path.c_str(), 1);
    Bench first;
    Bench second;
    CHECK_EQ(second.get("available"), "false");
    CHECK_EQ(second.get("reason"), "another synos-clock writes " + dir.path + "/clock.page");
}

int main()
{
    TempDir dir;
    ::setenv("SYNOS_RUNTIME_DIR", dir.path.c_str(), 1);
    commands();
    tapping();
    following();
    restart(dir);
    withoutPage(dir);
    return finish();
}
