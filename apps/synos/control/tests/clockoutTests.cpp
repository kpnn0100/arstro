/* MIDI clock out against a page this test writes: what is said, in which order, and how evenly. */
#include "../../svc/tests/Check.h"
#include "ClockOut.h"
#include "PageWriter.h"
#include "Transport.h"
#include <algorithm>

using namespace arstro;
using namespace arstro::control;
using clock::monotonicNs;

struct Rig2
{
    clock::PageWriter page;
    clock::Transport tr;
    ClockOut out;
    std::mutex lock;
    struct Said { Kind kind; int value; int64_t ns; };
    std::vector<Said> said;
    std::atomic<bool> stop{false};
    std::atomic<int> slow{0};          // us that sending takes
    std::thread heart;

    explicit Rig2(const std::string &path)
    {
        std::string error;
        CHECK(page.open(path, error));
        page.heartbeat(monotonicNs());
        page.publish(tr.timeline());
        page.setRunning(true);
        heart = std::thread([this] { while (!stop) { page.heartbeat(monotonicNs()); ::usleep(50000); } });
        out.start([this](const Message &m) {
            const int64_t t = monotonicNs();
            std::lock_guard<std::mutex> l(lock);
            said.push_back({m.kind, m.value, t});
            if (slow) ::usleep((useconds_t)slow);
        });
    }
    ~Rig2() { out.stop(); stop = true; heart.join(); }
    void now(const std::function<void(int64_t)> &change) { change(monotonicNs()); page.publish(tr.timeline()); }
    std::vector<Said> take()
    {
        std::lock_guard<std::mutex> l(lock);
        std::vector<Said> s;
        s.swap(said);
        return s;
    }
};
static int count(const std::vector<Rig2::Said> &s, Kind k) { return (int)std::count_if(s.begin(), s.end(), [&](const auto &x) { return x.kind == k; }); }
static std::string words(const std::vector<Rig2::Said> &s)
{
    std::string w;
    for (const auto &x : s)
        if (x.kind != Kind::Clock) w += (w.empty() ? "" : " ") + nameOf(x.kind) + (x.value >= 0 ? "=" + std::to_string(x.value) : "");
    return w;
}

int main()
{
    TempDir dir;
    ::setenv("SYNOS_RUNTIME_DIR", dir.path.c_str(), 1);
    Rig2 r(dir.path + "/clock.page");
    std::printf("rt_granted=%d %s\n", r.out.rt().granted, r.out.rt().reason.c_str());
    ::usleep(100000);
    CHECK(r.take().empty());           // nobody listens: nothing is sent

    // Standing still: the ticks go on at the tempo.
    r.out.setPorts(1, true);
    ::usleep(1000000);
    std::vector<Rig2::Said> s = r.take();
    CHECK_EQ(words(s), "");
    CHECK(s.size() >= 45 && s.size() <= 50);
    CHECK(r.out.following());
    // A slow device does not slow the tempo: the next tick is counted from where this one belonged.
    r.slow = 4000;
    ::usleep(1000000);
    r.slow = 0;
    CHECK(r.take().size() >= 45);

    // From the beginning: start, then the first tick at once, and 24 for each quarter note.
    int64_t t0 = 0;
    r.now([&](int64_t n) { r.tr.setTempo(n, 125); });
    r.take();
    r.now([&](int64_t n) { r.tr.play(n); t0 = n; });
    ::usleep(5000000);
    double rms, most;
    r.out.lateness(rms, most);
    s = r.take();
    CHECK_EQ(words(s), "start");
    const auto start = std::find_if(s.begin(), s.end(), [](const auto &x) { return x.kind == Kind::Start; });
    std::vector<int64_t> ticks;
    for (auto i = start; i != s.end(); ++i) if (i->kind == Kind::Clock) ticks.push_back(i->ns);
    CHECK(ticks.size() >= 250 && ticks.size() <= 252);
    if (ticks.size() > 100)
    {
        CHECK(ticks[0] - t0 < 20000000);
        double sum = 0, off = 0;
        std::vector<double> gaps;
        for (size_t i = 1; i < ticks.size(); ++i)
        {
            const double gap = (double)(ticks[i] - ticks[i - 1]) / 1e6 - 20;
            sum += gap * gap;
            gaps.push_back(std::fabs(gap) * 1e3);
            off = std::max(off, std::fabs((double)(ticks[i] - t0) / 1e6 - 20.0 * (double)i));
        }
        std::sort(gaps.begin(), gaps.end());
        std::printf("clock out: %zu ticks at 125 bpm, 20 ms apart: spacing off by %.1f us (median), %.1f us rms, %.1f us at worst; no tick over %.1f us from its place; "
                    "own measure: late %.1f us rms, %.1f worst\n", ticks.size(), gaps[gaps.size() / 2], std::sqrt(sum / (double)(ticks.size() - 1)) * 1e3, gaps.back(), off * 1e3, rms, most);
        // Only what a loaded machine cannot break: most are close, and lateness does not add up. The numbers above
        // are the result.
        CHECK(gaps[gaps.size() / 2] < 5000);
        CHECK(std::fabs((double)(ticks.back() - t0) / 1e6 - 20.0 * (double)(ticks.size() - 1)) < 100);
    }

    // Another tempo: not a tick more or less.
    int64_t all = (int64_t)ticks.size();
    r.now([&](int64_t n) { r.tr.setTempo(n, 240); });
    ::usleep(500000);
    // Nudged ahead: the ticks catch up one after the other. Back: they wait.
    r.now([&](int64_t n) { r.tr.nudge(n, 100); });
    ::usleep(300000);
    r.now([&](int64_t n) { r.tr.nudge(n, -60); });
    ::usleep(300000);
    // A new port while it plays is told where the song is, and nobody loses a tick.
    std::string told;
    for (int i = 0; i < 6; ++i)
    {
        r.out.setPorts(2, true);
        ::usleep(130000);
        told += " position continue";
    }
    double stood = 0;
    r.now([&](int64_t n) { r.tr.stop(n); stood = r.tr.timeline().anchorBeat; });
    ::usleep(100000);
    s = r.take();
    std::string w;
    for (const auto &x : s) if (x.kind != Kind::Clock) w += " " + nameOf(x.kind);
    CHECK_EQ(w, told + " stop");
    for (const auto &x : s) { if (x.kind == Kind::Stop) break; all += x.kind == Kind::Clock; }
    CHECK(std::abs((double)all - (std::floor(stood * 24) + 1)) <= 1);
    int64_t last = 0;
    bool apart = true;
    for (const auto &x : s) if (x.kind == Kind::Clock) { apart = apart && x.ns - last > 900000; last = x.ns; }
    CHECK(apart);

    // Again from where it stands: the position first, continue with that sixteenth.
    r.now([&](int64_t n) { r.tr.moveTo(n, 9.3); });
    ::usleep(50000);
    CHECK_EQ(words(r.take()), "");
    r.now([&](int64_t n) { r.tr.play(n); t0 = n; });
    ::usleep(300000);
    s = r.take();
    CHECK_EQ(words(s), "position=38 continue");
    for (size_t i = 0; i + 1 < s.size(); ++i)
        if (s[i].kind == Kind::Continue)
        {
            CHECK(s[i + 1].kind == Kind::Clock);
            const double late = (double)(s[i].ns - t0) / 1e6 - 0.2 * 250;       // beat 9.5 at 240 bpm
            CHECK(late > -1 && late < 50);
        }
    // A jump while it plays, to the beginning, and to a sixteenth.
    r.now([&](int64_t n) { r.tr.locate(n, 1, 1); });
    ::usleep(100000);
    CHECK_EQ(words(r.take()), "stop start");
    r.now([&](int64_t n) { r.tr.locate(n, 5, 1); });
    ::usleep(100000);
    CHECK_EQ(words(r.take()), "stop position=64 continue");
    // The service ends: the devices stop, and hear no more ticks.
    r.now([&](int64_t n) { r.tr.stop(n); });
    r.page.setRunning(false);
    ::usleep(150000);
    s = r.take();
    CHECK_EQ(words(s), "stop");
    ::usleep(150000);
    CHECK(count(r.take(), Kind::Clock) == 0);
    CHECK(!r.out.following());
    return finish();
}
