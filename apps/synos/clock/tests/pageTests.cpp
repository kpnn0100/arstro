/* The shared page: never a torn read, never a wait, and what a reader sees when the service is not there. */
#include "../../svc/tests/Check.h"
#include "PageWriter.h"
#include "clock/Clock.h"
#include <algorithm>
#include <fcntl.h>
#include <memory>
#include <sys/stat.h>
#include <thread>

using namespace arstro::clock;

/** Every field follows from `i`, so a mix of two writes shows. */
static Timeline made(uint64_t i)
{
    Timeline t;
    t.generation = i;
    t.anchorNs = (int64_t)i * 3;
    t.anchorBeat = (double)i * 0.5;
    t.beatsPerNs = (double)i * 0.25;
    t.bpm = (double)i * 7;
    t.barBeat = (double)i * 11;
    t.barNumber = (int64_t)i * 13;
    t.playing = i & 1;
    t.midi = i & 2;
    t.numerator = (uint8_t)(i % 31);
    t.denominator = (uint8_t)(i % 13);
    return t;
}
static bool whole(const Timeline &t)
{
    uint64_t a[kWords], b[kWords];
    pack(t, a);
    pack(made(t.generation), b);
    return std::equal(a, a + kWords, b);
}

static void hammer()
{
    auto page = std::make_unique<Page>();
    page->seq = 0;
    writePage(*page, made(0));
    std::atomic<bool> stop{false};
    std::atomic<uint64_t> torn{0}, reads{0}, refused{0}, backwards{0};
    std::vector<std::thread> readers;
    for (int r = 0; r < 4; ++r)
        readers.emplace_back([&] {
            uint64_t n = 0, last = 0;
            Timeline t;
            while (!stop)
            {
                if (!readPage(*page, t)) { ++refused; continue; }
                if (!whole(t)) ++torn;
                if (t.generation < last) ++backwards;
                last = t.generation;
                ++n;
            }
            reads += n;
        });
    uint64_t i = 1;
    for (const double end = nowMs() + 1000; nowMs() < end;)
        for (int k = 0; k < 1000; ++k) writePage(*page, made(i++));
    stop = true;
    for (std::thread &t : readers) t.join();
    std::printf("hammer: %llu writes, %llu reads by 4 threads, %llu torn, %llu given up\n", (unsigned long long)i,
                (unsigned long long)reads, (unsigned long long)torn, (unsigned long long)refused);
    CHECK(torn == 0);
    CHECK(backwards == 0);
    CHECK(reads > 1000);
}

/** A writer stopped after any of its stores leaves a page that can be read at once (R-CLOCK-2). */
static void stoppedWriter()
{
    for (int stopAfter = 0; stopAfter <= 2 + 2 * kWords; ++stopAfter)
    {
        Page p{};
        writePage(p, made(5));
        uint64_t w[kWords];
        pack(made(9), w);
        int left = stopAfter;
        const uint32_t s = p.seq;
        const auto step = [&](auto &&store) { if (left > 0) { store(); --left; } };
        step([&] { p.seq = s + 1; });
        for (int i = 0; i < kWords; ++i) step([&] { p.copy[0][i] = w[i]; });
        step([&] { p.seq = s + 2; });
        for (int i = 0; i < kWords; ++i) step([&] { p.copy[1][i] = w[i]; });

        Timeline t;
        CHECK(readPage(p, t));
        CHECK(whole(t));
        CHECK(t.generation == (stopAfter > 1 + kWords ? 9u : 5u));
        const uint64_t was = t.generation;
        // The next service finds this page.
        repairPage(p);
        CHECK(readPage(p, t) && whole(t) && t.generation == was);
        for (int i = 0; i < kWords; ++i) CHECK(p.copy[0][i] == p.copy[1][i]);
        writePage(p, made(12));
        CHECK(readPage(p, t) && whole(t) && t.generation == 12);
    }
}

static void absent(const TempDir &dir)
{
    Clock c;
    CHECK(!c.open());
    CHECK(c.error().find("synos-clock is not running") == 0);
    Now n = c.now();
    CHECK(!n.running && !n.playing && n.bpm == 120 && n.bar == 1 && n.beat == 1);
    CHECK_EQ(n.reason, "synos-clock is not running");
    CHECK(c.nsAtBeat(4) == kNever);

    const std::string path = dir.path + "/clock.page";
    { std::ofstream(path) << "short"; }
    CHECK(!c.open());
    CHECK_EQ(c.error(), path + " is not a clock page");

    // A file that is not a page is replaced whole.
    PageWriter w;
    std::string error;
    CHECK(w.open(path, error));
    CHECK_EQ(error, "");
    CHECK(c.open());
    PageWriter second;
    CHECK(!second.open(path, error));
    CHECK_EQ(error, "another synos-clock writes " + path);

    Timeline t;
    const int64_t now = monotonicNs();
    t.playing = true;
    t.anchorNs = now;
    t.anchorBeat = 8;
    w.publish(t);
    w.heartbeat(now);
    CHECK(!c.at(now).running);  // not said to be running yet
    w.setRunning(true);
    n = c.at(now + 500000000);
    CHECK(n.running && n.playing && n.beatsTotal == 9 && n.bar == 3 && n.beat == 2 && n.phase == 0);
    CHECK_EQ(n.reason, "");
    CHECK(c.beatAt(now + 250000000) == 8.5);
    CHECK(c.nsAtBeat(10) == now + 1000000000);

    // Dead: the position goes on for ten seconds and then stands.
    n = c.at(now + 2000000000);
    CHECK(!n.running && n.playing && n.beatsTotal == 12);
    CHECK_EQ(n.reason, "synos-clock does not answer");
    n = c.at(now + 60000000000);
    CHECK(!n.running && !n.playing && n.beatsTotal == 28);

    // The next service takes the same file: the reader needs no new open().
    w.abandon();
    PageWriter next;
    CHECK(next.open(path, error));
    Timeline left;
    CHECK(next.leftBehind(now + 3000000000, left) && left.anchorBeat == 8 && left.playing);
    CHECK(!next.leftBehind(now + 11000000000, left));
    CHECK(!next.leftBehind(now - 1, left));  // from before a reboot
    left.bpm = 99;
    next.publish(left);
    CHECK(c.now().bpm == 99);
    next.close();
    CHECK(!c.now().running);
    CHECK_EQ(c.now().reason, "synos-clock is not running");
    CHECK(next.open(path, error) && !next.leftBehind(now, left));  // it ended well
    next.close();

    // Another version: said, not guessed; and the reader's old page stays readable.
    {
        const int fd = ::open(path.c_str(), O_RDWR);
        const uint32_t v = 7;
        CHECK(::pwrite(fd, &v, 4, 4) == 4);
        ::close(fd);
    }
    Clock other;
    CHECK(!other.open());
    CHECK_EQ(other.error(), path + " has version 7 and this program reads version 1");
    CHECK(next.open(path, error));
    CHECK(other.open());
    CHECK(c.open() && c.error().empty());
    next.setRunning(true);
    next.heartbeat(monotonicNs());
    CHECK(c.now().running && other.now().running);
    struct stat st{};
    CHECK(::stat(path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600 && st.st_size == kPageBytes);
}

static void waiting(const TempDir &dir)
{
    PageWriter w;
    std::string error;
    CHECK(w.open(dir.path + "/clock.page", error));
    Clock c;
    CHECK(c.open());
    const double before = nowMs();
    c.waitChange(c.seq(), monotonicNs() + 50000000);
    CHECK(nowMs() - before >= 49);
    std::thread t([&] { ::usleep(20000); w.publish(made(3)); });
    const double from = nowMs();
    c.waitChange(c.seq(), monotonicNs() + 5000000000);
    CHECK(nowMs() - from < 2000);
    t.join();
}

static void cost(const TempDir &dir)
{
    PageWriter w;
    std::string error;
    CHECK(w.open(dir.path + "/clock.page", error));
    Timeline t;
    t.playing = true;
    t.anchorNs = monotonicNs();
    w.publish(t);
    w.heartbeat(t.anchorNs);
    w.setRunning(true);
    Clock c;
    CHECK(c.open());
    const auto measure = [](const char *what, auto &&fn) {
        std::vector<double> runs;
        double sink = 0;
        const int n = 200000;
        for (int r = 0; r < 15; ++r)
        {
            const int64_t a = monotonicNs();
            for (int i = 0; i < n; ++i) sink += fn(i);
            runs.push_back((double)(monotonicNs() - a) / n);
        }
        std::sort(runs.begin(), runs.end());
        std::printf("cost: %-28s %.1f ns (median of 15 runs)%s\n", what, runs[7], sink == -1 ? "!" : "");
        return runs[7];
    };
    measure("clock_gettime alone", [](int) { return (double)monotonicNs(); });
    measure("Clock::at(ns)", [&](int i) { return c.at(t.anchorNs + i).beatsTotal; });
    const double all = measure("Clock::now()", [&](int) { return c.now().beatsTotal; });
    CHECK(all < 5000);  // a wild bound: a system call or a lock would show, a busy machine would not
}

int main()
{
    TempDir dir;
    ::setenv("SYNOS_RUNTIME_DIR", dir.path.c_str(), 1);
    stoppedWriter();
    hammer();
    absent(dir);
    waiting(dir);
    cost(dir);
    return finish();
}
