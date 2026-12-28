/*
 *  The real ALSA sequencer, with ports this test makes itself. It is somebody's desktop: the test connects
 *  only "synos-test-*" ports, and reads the rest.
 */
#include "../../svc/tests/Check.h"
#include "ControlService.h"
#include "PageWriter.h"
#include "Transport.h"
#include <algorithm>
#include <alsa/asoundlib.h>
#include <cmath>
#include <memory>

using namespace arstro;
using namespace arstro::control;

/** One device: a client with a port that gives and one that takes. */
struct Device
{
    snd_seq_t *seq = nullptr;
    int out = -1, in = -1;
    explicit Device(const std::string &name)
    {
        CHECK(snd_seq_open(&seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) >= 0);
        snd_seq_set_client_name(seq, name.c_str());
        out = snd_seq_create_simple_port(seq, "out", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ, SND_SEQ_PORT_TYPE_APPLICATION);
        in = snd_seq_create_simple_port(seq, "in", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE, SND_SEQ_PORT_TYPE_APPLICATION);
        CHECK(out >= 0 && in >= 0);
    }
    ~Device() { snd_seq_close(seq); }
    void send(snd_seq_event_t &e)
    {
        snd_seq_ev_set_source(&e, out);
        snd_seq_ev_set_subs(&e);
        snd_seq_ev_set_direct(&e);
        CHECK(snd_seq_event_output_direct(seq, &e) >= 0);
    }
    void note(int n)
    {
        snd_seq_event_t e;
        snd_seq_ev_clear(&e);
        snd_seq_ev_set_noteon(&e, 0, n, 99);
        send(e);
    }
    void tick()
    {
        snd_seq_event_t e;
        snd_seq_ev_clear(&e);
        e.type = SND_SEQ_EVENT_CLOCK;
        send(e);
    }
    /** The type of the next event, or -1 after `ms`. */
    int next(int ms, int *noteNumber = nullptr)
    {
        pollfd p{};
        snd_seq_poll_descriptors(seq, &p, 1, POLLIN);
        snd_seq_event_t *e = nullptr;
        do  // the sequencer itself tells a port when it is connected: not a message
            if (snd_seq_event_input(seq, &e) < 0 && (::poll(&p, 1, ms) <= 0 || snd_seq_event_input(seq, &e) < 0)) return -1;
        while (e->source.client == SND_SEQ_CLIENT_SYSTEM);
        if (noteNumber) *noteNumber = e->data.note.note;
        return e->type;
    }
};

int main()
{
    TempDir dir;
    ::setenv("SYNOS_RUNTIME_DIR", dir.path.c_str(), 1);
    {
        auto probe = makeAlsaBackend();
        std::string error;
        if (!probe->open(error)) { std::printf("SKIPPED: %s\n", error.c_str()); return 77; }
    }
    const std::string tag = "synos-test-" + std::to_string(::getpid());
    auto a = std::make_unique<Device>(tag + "-a");
    Device b(tag + "-b");
    const std::string aOut = tag + "-a:out", aIn = tag + "-a:in", bOut = tag + "-b:out", bIn = tag + "-b:in";

    svc::Service s({"control", "1.0", ""});
    std::vector<std::string> events;
    s.subscribe([&](const svc::Event &e) { events.push_back(svc::formatRecord(e)); });
    svc::Options o;
    o.root = dir.path + "/root";
    ControlService c(s, o, Choice{"alsa"});
    std::string error;
    CHECK(s.start(error));
    const auto step = [&](int ms) { for (const double end = nowMs() + ms; nowMs() < end;) s.step(5); };
    const auto until = [&](const std::string &e) {
        for (const double end = nowMs() + 3000; nowMs() < end; s.step(5))
            for (const std::string &x : events) if (x.find(e) == 0) return true;
        return false;
    };
    const auto run = [&](const std::string &l) { const svc::Result r = s.run(l); return r.ok ? r.text() : "error: " + r.error; };
    // What others have connected, before and after: nothing of it may change.
    const auto foreign = [&] {
        std::string t;
        for (const std::string &l : s.run("get routes").lines) if (l.find("synos-test-") == std::string::npos) t += l + "\n";
        return t;
    };
    const std::string theirs = foreign();
    CHECK(run("get backend") == "backend=alsa\n");
    CHECK(run("get available") == "available=true\n");
    const std::string ports = run("get ports");
    CHECK(ports.find("name=" + aOut + " direction=in") != std::string::npos && ports.find("name=" + bIn + " direction=out") != std::string::npos);
    CHECK(ports.find("synos-control") == std::string::npos && ports.find("synos-clock-out") == std::string::npos && ports.find("Announce") == std::string::npos);

    // A route: the kernel carries the note.
    CHECK_EQ(run("route add " + aOut + " " + bIn), "");
    int note = 0;
    a->note(61);
    CHECK(b.next(1000, &note) == SND_SEQ_EVENT_NOTEON && note == 61);
    step(50);
    CHECK_EQ(run("fake plug x in"), "error: only with --backend fake; this is the alsa backend");

    // Another program connects b to a. It is seen, not changed, and counts for a loop... of ports, not of programs.
    CHECK(snd_seq_connect_to(b.seq, b.out, snd_seq_client_id(a->seq), a->in) >= 0);
    CHECK(until("routes.changed"));
    CHECK(run("get routes").find("from=" + bOut + " to=" + aIn + " active=true mine=false") != std::string::npos);
    CHECK(run("route remove " + bOut + " " + aIn).find("error: another program connected") == 0);

    // Unplugged, and back.
    a.reset();
    CHECK(until("route.down from=" + aOut + " to=" + bIn));
    a = std::make_unique<Device>(tag + "-a");
    CHECK(until("route.up from=" + aOut + " to=" + bIn));
    a->note(62);
    CHECK(b.next(1000, &note) == SND_SEQ_EVENT_NOTEON && note == 62);

    // Watching, and sending.
    CHECK_EQ(run("monitor on " + aOut), "");
    a->note(63);
    CHECK(until("monitor port=" + aOut + " type=note_on channel=1 number=63 value=99"));
    while (b.next(20) >= 0) {}
    CHECK_EQ(run("send note " + bIn + " 70 length=20"), "");
    CHECK(b.next(1000, &note) == SND_SEQ_EVENT_NOTEON && note == 70);
    step(60);
    CHECK(b.next(1000, &note) == SND_SEQ_EVENT_NOTEOFF && note == 70);
    CHECK_EQ(run("monitor off"), "");

    // Clock in: the kernel's time of arrival, put on CLOCK_MONOTONIC, however late this thread reads it.
    {
        auto backend = makeAlsaBackend();
        CHECK(backend->open(error));
        std::vector<int64_t> got, sent;
        backend->onMessage = [&](const std::string &, const Message &m, int64_t ns) { if (m.kind == Kind::Clock) got.push_back(ns); };
        std::string id;
        for (const Port &p : backend->ports()) if (p.name == aOut) id = p.id;
        CHECK(backend->listen(id, true, error));
        for (int i = 0; i < 200; ++i)
        {
            const int64_t before = clock::monotonicNs();
            a->tick();
            sent.push_back((before + clock::monotonicNs()) / 2);
            ::usleep(5000);
            if (i % 20 == 19) backend->pump();      // up to 100 ms late
            while (b.next(0) >= 0) {}               // the route is still there, and a full device refuses more
        }
        CHECK(got.size() == sent.size());
        double worst = 0, mean = 0;
        for (size_t i = 0; i < std::min(got.size(), sent.size()); ++i)
        {
            worst = std::max(worst, std::fabs((double)(got[i] - sent[i])) / 1e3);
            mean += (double)(got[i] - sent[i]) / 1e3 / (double)sent.size();
        }
        std::printf("alsa clock in: read up to 100 ms late, the time of arrival is right within %.0f us (mean %.1f us)\n", worst, mean);
        CHECK(worst < 5000);
        CHECK(backend->listen(id, false, error));
    }

    // Clock out, through the kernel, to a device.
    while (b.next(20) >= 0) {}
    clock::PageWriter page;
    clock::Transport tr;
    CHECK(page.open(clock::pagePath(), error));
    page.heartbeat(clock::monotonicNs());
    page.publish(tr.timeline());
    page.setRunning(true);
    CHECK_EQ(run("clock out add " + bIn), "");
    ::usleep(700000);                               // it looks for a synos-clock every half a second
    page.heartbeat(clock::monotonicNs());
    tr.setTempo(clock::monotonicNs(), 125);
    tr.play(clock::monotonicNs());
    page.publish(tr.timeline());
    std::vector<int64_t> at;
    bool started = false;
    for (const double end = nowMs() + 4000; nowMs() < end;)
    {
        const int e = b.next(50);
        if (e == SND_SEQ_EVENT_START) started = true;
        else if (e == SND_SEQ_EVENT_CLOCK && started) at.push_back(clock::monotonicNs());
        page.heartbeat(clock::monotonicNs());
    }
    CHECK(started && at.size() > 190);
    double sum = 0;
    std::vector<double> gaps{0};
    for (size_t i = 1; i < at.size(); ++i)
    {
        const double off = (double)(at[i] - at[i - 1]) / 1e3 - 20000;
        sum += off * off;
        gaps.push_back(std::fabs(off));
    }
    std::sort(gaps.begin(), gaps.end());
    std::printf("alsa clock out: %zu ticks at 125 bpm received by another client: spacing off by %.1f us (median), %.1f us rms, %.1f us at worst (its own wake-up included)\n",
                at.size(), gaps[gaps.size() / 2], std::sqrt(sum / (double)std::max<size_t>(1, at.size() - 1)), gaps.back());
    CHECK_EQ(run("clock out remove " + bIn), "");

    CHECK_EQ(run("route clear"), "");
    step(50);
    CHECK(foreign() == theirs);
    for (const std::string &e : events) if (e.find("error ") == 0) { ++gFailed; std::printf("FAIL %s\n", e.c_str()); }
    s.finish();
    return finish();
}
