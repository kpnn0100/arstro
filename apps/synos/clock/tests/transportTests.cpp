/* The arithmetic: positions across changes, taps, and a tempo out of a jittery MIDI clock. */
#include "../../svc/tests/Check.h"
#include "Followers.h"
#include "Transport.h"
#include <random>

using namespace arstro::clock;

static bool near(double a, double b, double by) { return std::fabs(a - b) <= by; }

static void positions()
{
    Transport tr;
    const int64_t t0 = 5000000000000;
    tr.setTempo(t0, 120);
    tr.play(t0);
    CHECK(tr.timeline().beatAt(t0) == 0);
    CHECK(tr.timeline().beatAt(t0 + 500000000) == 1);
    // 1000 tempo changes at odd moments. Each: the same beat before and after, to the last bit.
    std::mt19937 rng(1);
    std::uniform_real_distribution<double> bpm(20, 300);
    std::uniform_int_distribution<int64_t> gap(1, 3000000000);
    int64_t t = t0;
    long double expected = 0;
    bool same = true;
    double tempo = 120, worst = 0;
    for (int i = 0; i < 1000; ++i)
    {
        const int64_t dt = gap(rng);
        t += dt;
        expected += (long double)dt * (long double)tempo / 6e10L;
        const double before = tr.timeline().beatAt(t);
        tempo = bpm(rng);
        tr.setTempo(t, tempo);
        same = same && tr.timeline().beatAt(t) == before;
        worst = std::max(worst, std::fabs((double)((long double)before - expected)));
    }
    std::printf("tempo changes: 1000 over %.0f beats, no step at any, sum off by %.2g beats\n", (double)expected, worst);
    CHECK(same);
    CHECK(worst < 1e-9);
    // There and back.
    const Timeline &l = tr.timeline();
    for (double b = l.anchorBeat; b < l.anchorBeat + 100; b += 0.37) CHECK(near(l.beatAt(l.nsAtBeat(b)), b, 1e-8));

    tr.stop(t + 1000);
    const double stood = tr.timeline().beatAt(t + 1000);
    CHECK(tr.timeline().beatAt(t + 999999999) == stood);
    CHECK(tr.timeline().nsAtBeat(stood) == kNever);
    tr.play(t + 2000000000);
    CHECK(tr.timeline().beatAt(t + 2000000000) == stood);
}

static void bars()
{
    Transport tr;
    const auto at = [&](double beat) {
        const Timeline::Position p = tr.timeline().positionOf(beat);
        char s[64];
        std::snprintf(s, sizeof s, "%lld.%d+%.2f", (long long)p.bar, p.beat, p.phase);
        return std::string(s);
    };
    CHECK_EQ(at(0), "1.1+0.00");
    CHECK_EQ(at(3.75), "1.4+0.75");
    CHECK_EQ(at(4), "2.1+0.00");
    tr.setSignature(0, 6, 8);  // three quarters in a bar, a beat is an eighth
    CHECK_EQ(at(1.25), "1.3+0.50");
    CHECK_EQ(at(3), "2.1+0.00");
    // Bar 3 of 4/4, on its beat 3; then 3/4: the bar keeps its start and its number.
    tr = Transport();
    tr.locate(0, 3, 3);
    CHECK(tr.timeline().anchorBeat == 10);
    tr.setSignature(0, 3, 4);
    CHECK(tr.timeline().anchorBeat == 10);
    CHECK_EQ(at(10), "3.3+0.00");
    CHECK_EQ(at(11), "4.1+0.00");
    CHECK_EQ(at(8), "3.1+0.00");
    tr.locate(0, 5, 2);
    CHECK(tr.timeline().anchorBeat == 13);
    CHECK_EQ(at(13), "5.2+0.00");
}

static void taps()
{
    TapTempo t;
    CHECK(t.tap(1000000000) == 0);
    CHECK(near(t.tap(1500000000), 120, 1e-9));
    CHECK(near(t.tap(2000000000), 120, 1e-9));
    // A finger that is 10 ms early or late.
    t.reset();
    double got = 0;
    const int off[] = {0, 9, -8, 10, -10, 7, -5, 3};
    for (int i = 0; i < 8; ++i) got = t.tap((int64_t)((i * 60000.0 / 128 + off[i]) * 1e6));
    std::printf("tap: 8 taps at 128 bpm, each up to 10 ms off -> %.2f bpm\n", got);
    CHECK(near(got, 128, 1.0));
    // A pause starts again; so does another tempo.
    const int64_t late = 60000000000;
    CHECK(t.tap(late) == 0 && t.taps() == 1);
    for (int i = 1; i < 4; ++i) t.tap(late + i * 500000000ll);
    CHECK(near(t.tap(late + 1500000000 + 300000000), 200, 1e-9));
    CHECK(near(t.tap(late + 1500000000 + 600000000), 200, 1e-9));
}

struct Feed
{
    std::mt19937 rng{7};
    double t = 1e12;          // ns, of the tick as it was meant
    double jitter = 0;        // ns, evenly spread to both sides
    int64_t sent = 0;
    /** Ticks at a tempo; the largest error of the tempo after each. */
    double run(MidiFollower &f, double bpm, int ticks)
    {
        std::uniform_real_distribution<double> j(-jitter, jitter);
        double worst = 0;
        for (int i = 0; i < ticks; ++i)
        {
            t += 6e10 / 24 / bpm;
            f.tick((int64_t)(t + j(rng)));
            ++sent;
            worst = std::max(worst, std::fabs(f.bpm() - bpm));
        }
        return worst;
    }
};

static void midi()
{
    for (const double bpm : {20.0, 60.0, 120.0, 174.0, 300.0})
    {
        MidiFollower f;
        Feed in;
        in.run(f, bpm, 96);
        CHECK(f.locked());
        CHECK(near(f.bpm(), bpm, 1e-3));   // the times are whole ns
    }
    {
        MidiFollower f;
        Feed in;
        in.jitter = 1e6;
        in.run(f, 120, 96);
        const double worst = in.run(f, 120, 24 * 200);
        std::printf("midi in: 120 bpm with +-1 ms: worst error %.3f bpm over 200 beats, measured jitter %.2f ms rms, %.2f peak\n", worst,
                    f.jitterRmsMs(), f.jitterPeakMs());
        CHECK(worst < 0.1);
        CHECK(near(f.jitterRmsMs(), 1 / std::sqrt(3.0), 0.12));  // what an even spread of +-1 ms has
        CHECK(near(f.jitterPeakMs(), 1, 0.15));
        CHECK(f.bpmError() < 0.03);
        // Another tempo: there within a beat.
        in.run(f, 128, 24);
        const double after = in.run(f, 128, 24 * 20);
        std::printf("midi in: 120 -> 128 bpm: one beat later within %.2f bpm\n", after);
        CHECK(after < 0.6);
        CHECK(near(f.bpm(), 128, 0.1));
        // A slow ride from 128 to 140 over 16 beats is followed.
        double off = 0;
        for (int i = 0; i < 16 * 24; ++i) off = std::max(off, in.run(f, 128 + 12.0 * i / (16 * 24), 1));
        std::printf("midi in: 128 -> 140 bpm over 16 beats: never more than %.2f bpm behind\n", off);
        CHECK(off < 2);
    }
    {
        // Lost ticks do not change the tempo or the count.
        MidiFollower f;
        Feed in;
        in.jitter = 3e5;
        in.run(f, 120, 96);
        double worst = 0;
        for (int i = 0; i < 20; ++i)
        {
            in.t += 6e10 / 24 / 120;
            ++in.sent;
            worst = std::max(worst, in.run(f, 120, 17));
        }
        CHECK(worst < 0.1);
        CHECK(f.count() == in.sent - 1);
        // Half the tempo looks like that at first. It must be understood, and nothing counted twice.
        in.run(f, 60, 48);
        CHECK(near(f.bpm(), 60, 0.1));
        CHECK(f.count() == in.sent - 1);
        in.run(f, 240, 96);
        CHECK(near(f.bpm(), 240, 0.2));
        CHECK(f.count() == in.sent - 1);
    }
    {
        MidiFollower f;
        CHECK(f.tick(100) && !f.tick(100) && !f.tick(99));
        Feed in;
        f.reset();
        in.run(f, 400, 96);   // nobody plays this: not followed
        CHECK(!f.locked() && !f.usable());
    }
}

int main()
{
    positions();
    bars();
    taps();
    midi();
    return finish();
}
