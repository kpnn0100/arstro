// Entangle: a reverb (REQ-entangle-1…7) — dsp/README.md ## Math, (E1)–(E12).
#include "MiniTest.h"
#include "synth_dsp.h"
#include "../dsp/Entangle.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <vector>

extern std::atomic<long> gAllocs; // the counting allocator in instrument/tests/TestMain.cpp
extern std::atomic<bool> gCounting;

using namespace arstro;

namespace
{
    void configure48()
    {
        AudioConfig::instance().setSampleRate(48000);
        AudioConfig::instance().setBufferSize(128);
        AudioConfig::instance().setChannelCount(2);
    }
    /** An impulse through it, wet only: `frames` of each channel. */
    void impulse(Entangle &e, int frames, std::vector<double> &l, std::vector<double> &r)
    {
        l.assign((size_t)frames, 0.0);
        r.assign((size_t)frames, 0.0);
        for (int i = 0; i < frames; ++i)
        {
            Sample a = i == 0 ? 1.0 : 0.0, b = a;
            e.process(a, b);
            l[(size_t)i] = a;
            r[(size_t)i] = b;
        }
    }
    /** RT60 of `h` in the octave at `hz`, by Schroeder's backward integration, fitted from −5 to −25 dB (T20 × 3). */
    double measuredRt(const std::vector<double> &h, double hz, size_t from)
    {
        // three band-passes in series: steep enough that a slower band beside it does not leak into the reading
        Biquad bp1(Biquad::BandPass, hz, 2.0), bp2(Biquad::BandPass, hz, 2.0), bp3(Biquad::BandPass, hz, 2.0);
        std::vector<double> y(h.size());
        for (size_t i = 0; i < h.size(); ++i) y[i] = bp3.out(bp2.out(bp1.out(h[i], 0), 0), 0);
        std::vector<double> e(h.size(), 0.0);
        double acc = 0.0;
        for (size_t i = h.size(); i-- > from;) { acc += y[i] * y[i]; e[i] = acc; }
        const double e0 = e[from];
        double t5 = -1, t25 = -1;
        for (size_t i = from; i < h.size(); ++i)
        {
            const double db = 10.0 * std::log10(std::max(e[i] / e0, 1e-30));
            if (t5 < 0 && db <= -5.0) t5 = (double)i / 48000.0;
            if (t25 < 0 && db <= -25.0) { t25 = (double)i / 48000.0; break; }
        }
        return t25 > 0 && t5 > 0 ? 3.0 * (t25 - t5) : -1.0;
    }
    Entangle::Params wetOnly()
    {
        Entangle::Params p;
        p.dry = 0.0;
        p.wet = 1.0;
        p.lowCutHz = 20.0;
        p.highCutHz = 20000.0;
        p.modulation = 0.0;
        return p;
    }
}

// REQ-entangle-1: wet at 0 — the dry passes untouched, to the last bit
TEST(Entangle_dry_only_is_the_input)
{
    configure48();
    Entangle e;
    Entangle::Params p;
    p.wet = 0.0;
    e.setParams(p);
    for (int i = 0; i < 9600; ++i)
    {
        const double a = 0.5 * std::sin(i * 0.03), b = 0.3 * std::sin(i * 0.11 + 1);
        Sample l = a, r = b;
        e.process(l, r);
        CHECK(l == a && r == b);
    }
}

// REQ-entangle-2, (E2), (E3): nothing wet before the pre-delay plus the first reflection; the first reflection lands
// where (E3) puts it
TEST(Entangle_pre_delay_and_the_first_reflection_land_where_they_should)
{
    configure48();
    for (double pre : {0.0, 40.0, 180.0})
    {
        Entangle e;
        Entangle::Params p = wetOnly();
        p.predelayMs = pre;
        p.diffusion = 0.0;
        e.setParams(p);
        std::vector<double> l, r;
        impulse(e, 24000, l, r);
        size_t first = 0;
        while (first < l.size() && std::fabs(l[first]) < 1e-6) ++first;
        const double want = (pre + Entangle::tapMs(0, p.size)) * 48.0;
        CHECK(std::fabs((double)first - want) <= 2.0);
    }
}

// REQ-entangle-3, (E6)–(E10): the tail's RT60, measured, is what rt60At says — at the mids, in the lows with bass × 2,
// and shorter above the damping frequency
TEST(Entangle_decay_is_what_rt60At_says)
{
    configure48();
    struct Case { double decay, bass, damp, hz; };
    const Case cases[] = {{1.5, 1.0, 20000, 1000}, {3.0, 1.0, 20000, 1000}, {2.0, 2.0, 20000, 125}, {2.0, 1.0, 2000, 8000}};
    for (const Case &c : cases)
    {
        Entangle e;
        Entangle::Params p = wetOnly();
        p.decayS = c.decay;
        p.bass = c.bass;
        p.dampingHz = c.damp;
        e.setParams(p);
        std::vector<double> l, r;
        impulse(e, (int)(48000 * c.decay * c.bass * 1.6) + 24000, l, r);
        const double want = Entangle::rt60At(p, c.hz, 48000), got = measuredRt(l, c.hz, 9600);
        std::printf("    [entangle] decay %.1f s, bass %.1f, damping %.0f Hz: at %.0f Hz RT60 %.2f s, rt60At %.2f s\n", c.decay, c.bass, c.damp, c.hz, got, want);
        CHECK(got > 0 && std::fabs(got / want - 1.0) < 0.2);
    }
    // and rt60At itself: the mids at the setting, the lows × bass, the highs × 0.3 well above damping
    Entangle::Params p = wetOnly();
    p.decayS = 2.0; p.bass = 1.6; p.dampingHz = 3000;
    CHECK(std::fabs(Entangle::rt60At(p, 1000, 48000) / 2.0 - 1.0) < 0.1);
    CHECK(std::fabs(Entangle::rt60At(p, 40, 48000) / 3.2 - 1.0) < 0.05);
    CHECK(std::fabs(Entangle::rt60At(p, 18000, 48000) / 0.6 - 1.0) < 0.1);
}

// REQ-entangle-4, (E12): width 0 — the two channels are one; width 1 — they are apart
TEST(Entangle_width_parts_the_channels)
{
    configure48();
    for (double w : {0.0, 1.0})
    {
        Entangle e;
        Entangle::Params p = wetOnly();
        p.width = w;
        e.setParams(p);
        std::vector<double> l, r;
        impulse(e, 48000, l, r);
        double diff = 0, sum = 0;
        for (size_t i = 0; i < l.size(); ++i) { diff += (l[i] - r[i]) * (l[i] - r[i]); sum += (l[i] + r[i]) * (l[i] + r[i]); }
        if (w == 0.0) CHECK(diff < 1e-20 * (sum + 1e-30));
        else CHECK(diff > 0.05 * sum);
    }
}

// REQ-entangle-5, (E12): the cuts work on the wet sound — a 50 Hz sine through a 400 Hz low cut is far quieter wet
TEST(Entangle_low_cut_takes_the_wet_lows)
{
    configure48();
    auto level = [](double cut) {
        Entangle e;
        Entangle::Params p = wetOnly();
        p.lowCutHz = cut;
        e.setParams(p);
        double s = 0;
        for (int i = 0; i < 96000; ++i)
        {
            Sample l = 0.3 * std::sin(2 * M_PI * 50.0 * i / 48000.0), r = l;
            e.process(l, r);
            if (i > 48000) s += l * l;
        }
        return s;
    };
    CHECK(10 * std::log10(level(400.0) / level(20.0)) < -20.0);
}

// REQ-entangle-1: a moved setting never steps the tail, and nothing is allocated while it plays
TEST(Entangle_does_not_allocate_and_plays_finite)
{
    configure48();
    Entangle e;
    Sample l = 0, r = 0;
    e.process(l, r);
    gAllocs = 0;
    gCounting = true;
    bool finite = true;
    for (int i = 0; i < 48000; ++i)
    {
        if (i % 4800 == 0)
        {
            Entangle::Params p = e.params();
            p.size = (i / 4800 % 2) ? 0.2 : 0.9;
            p.decayS = (i / 4800 % 3) + 0.5;
            p.modulation = 1.0;
            e.setParams(p);
        }
        Sample a = 0.3 * std::sin(i * 0.05), b = a;
        e.process(a, b);
        finite = finite && std::isfinite(a) && std::isfinite(b) && std::fabs(a) < 10.0;
    }
    gCounting = false;
    CHECK(finite && gAllocs.load() == 0);
}

// REQ-entangle-6: the device — twelve parameters, the same samples however a host cuts time, one channel its mean
TEST(Entangle_as_a_device)
{
    configure48();
    const DeviceType *t = DeviceRegistry::find("entangle");
    CHECK(t != nullptr && t->kind == DeviceKind::Effect && t->params.size() == 12 && t->label == "Entangle");
    auto run = [&](int block) {
        auto d = DeviceRegistry::create("entangle");
        d->setParam("decay", 3.0);
        d->setParam("modulation", 60.0);
        std::vector<Sample> L(19200), R(19200);
        for (int i = 0; i < 19200; ++i) { L[(size_t)i] = 0.4 * std::sin(i * 0.05) * (i < 2400); R[(size_t)i] = 0.2 * std::sin(i * 0.013); }
        int at = 0, step = 0;
        while (at < 19200)
        {
            const int n = std::min(block > 0 ? block : 1 + (step * 53) % 257, 19200 - at);
            Sample *io[2] = {L.data() + at, R.data() + at};
            d->process(io, 2, n);
            at += n;
            ++step;
        }
        return std::make_pair(L, R);
    };
    const auto a = run(128), b = run(0), c = run(1);
    for (size_t i = 0; i < 19200; ++i) CHECK(a.first[i] == b.first[i] && a.first[i] == c.first[i] && a.second[i] == c.second[i]);
}
