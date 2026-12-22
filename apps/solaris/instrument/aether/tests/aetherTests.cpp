// Aether: the vocal chain (REQ-aether-…) — dsp/README.md ## Math. Built so far: (AE-0) the chain and its modes, (AE-1) the gate, (AE-2) Tune, (AE-3) De-ess, (AE-4) EQ, (AE-5) Compress, (AE-6) Warmth, (AE-7) Chorus, (AE-8) Harmony, (AE-9) Delay, (AE-10) Reverb.
#include "MiniTest.h"
#include "synth_dsp.h"
#include "device/Device.h"
#include "../dsp/Aether.h"
#include "meter/Yin.h"
#include <atomic>
#include <cmath>
#include <vector>

extern std::atomic<long> gAllocs; // the counting allocator in instrument/tests/TestMain.cpp
extern std::atomic<bool> gCounting;

using namespace arstro;
using aether::Gate;
using aether::Tune;
using aether::DeEss;
using aether::Eq;
using aether::Compress;
using aether::Warmth;

namespace
{
    constexpr double kFs = 48000.0;
    void configure48()
    {
        AudioConfig::instance().setSampleRate(48000);
        AudioConfig::instance().setBufferSize(128);
        AudioConfig::instance().setChannelCount(2);
    }
    double db(double a) { return 20.0 * std::log10(std::max(std::fabs(a), 1e-12)); }
    double tone(long long i, double levelDb) { return std::pow(10.0, levelDb / 20.0) * std::sin(2.0 * M_PI * 1000.0 * (double)i / kFs); }
    /** A 1 kHz tone at `levelDb` for `n` samples through `g`; the peak of the last 10 ms that came out. */
    double settle(Gate &g, double levelDb, int n, long long &clock)
    {
        double peak = 0.0;
        for (int i = 0; i < n; ++i, ++clock)
        {
            Sample l = tone(clock, levelDb), r = l;
            g.process(l, r);
            if (i >= n - 480) peak = std::max(peak, std::fabs(l));
        }
        return peak;
    }
}

// REQ-aether-15 (AE-1b, c): over the threshold the voice passes; under it, it settles `range × amount` lower
TEST(Aether_gate_passes_the_loud_and_lowers_the_quiet)
{
    configure48();
    Gate g;
    Gate::Params p; // threshold −45, range −24, amount 0.6
    g.setParams(p, false);
    long long clock = 0;
    const double loud = settle(g, -20.0, 48000, clock);
    CHECK(std::fabs(db(loud) - -20.0) < 0.1);
    const double quiet = settle(g, -60.0, 96000, clock);
    CHECK(std::fabs(db(quiet) - (-60.0 + -24.0 * 0.6)) < 0.5);
    CHECK(std::fabs(g.gainDb() - -14.4) < 0.1 && std::fabs(g.levelDb() - -60.0) < 0.5);
    // amount 1: the whole range; amount 0: nothing
    p.amount = 1.0; g.setParams(p, false);
    CHECK(std::fabs(db(settle(g, -60.0, 96000, clock)) - -84.0) < 0.5);
    p.amount = 0.0; g.setParams(p, false);
    CHECK(std::fabs(db(settle(g, -60.0, 96000, clock)) - -60.0) < 0.1);
}

// (AE-1c): the gain is 63 % of the way after `attack` opening and after `release` closing
TEST(Aether_gate_attack_and_release_are_their_time_constants)
{
    configure48();
    Gate g;
    Gate::Params p;
    p.amount = 1.0; p.rangeDb = -40.0; p.attackMs = 20.0; p.releaseMs = 200.0; p.holdMs = 0.0;
    g.setParams(p, false);
    long long clock = 0;
    settle(g, -70.0, 96000, clock); // closed, settled at −40
    CHECK(std::fabs(g.gainDb() - -40.0) < 0.05);
    // a loud tone: it opens — 63 % of 40 dB after 20 ms
    int at = -1;
    for (int i = 0; i < 9600 && at < 0; ++i, ++clock)
    {
        Sample l = tone(clock, -10.0), r = l;
        g.process(l, r);
        if (g.gainDb() >= -40.0 * std::exp(-1.0)) at = i;
    }
    CHECK(at > 0 && std::fabs(at / kFs * 1000.0 - 20.0) < 2.0);
    settle(g, -10.0, 48000, clock);
    // silence: the detector falls, then it closes — from the moment it starts to close, 63 % after 200 ms
    int began = -1, there = -1;
    for (int i = 0; i < 96000 && there < 0; ++i, ++clock)
    {
        Sample l = 0.0, r = 0.0;
        g.process(l, r);
        if (began < 0 && g.gainDb() < -1e-6) began = i;
        if (g.gainDb() <= -40.0 * (1.0 - std::exp(-1.0))) there = i;
    }
    CHECK(began > 0 && there > began && std::fabs((there - began) / kFs * 1000.0 - 200.0) < 20.0);
}

// (AE-1b): `hold` keeps it open that much longer; 3 dB of hysteresis keeps a level just under the threshold open
TEST(Aether_gate_holds_and_does_not_chatter)
{
    configure48();
    auto closesAt = [](double holdMs) {
        Gate g;
        Gate::Params p;
        p.holdMs = holdMs;
        g.setParams(p, false);
        long long clock = 0;
        settle(g, -20.0, 24000, clock);
        for (int i = 0; i < 96000; ++i)
        {
            Sample l = 0.0, r = 0.0;
            g.process(l, r);
            if (g.gainDb() < -1e-6) return i;
        }
        return -1;
    };
    const int none = closesAt(0.0), held = closesAt(100.0);
    CHECK(none > 0 && held > none && std::fabs((held - none) / kFs * 1000.0 - 100.0) < 1.0);
    // open at −44 (over −45); falling to −47 (inside the 3 dB) it stays open; at −49 it closes
    Gate g;
    Gate::Params p;
    p.holdMs = 0.0;
    g.setParams(p, false);
    long long clock = 0;
    settle(g, -44.0, 24000, clock);
    settle(g, -47.0, 48000, clock);
    CHECK(g.gainDb() > -1e-6);
    settle(g, -49.5, 96000, clock);
    CHECK(g.gainDb() < -14.0);
}

// REQ-aether-9 (AE-1d): in Full the look-ahead opens the gate BEFORE the phrase arrives; in Realtime its start is cut
TEST(Aether_gate_looks_ahead_only_in_Full)
{
    configure48();
    auto firstMs = [](bool full, int &delay) {
        Gate g;
        Gate::Params p;
        p.amount = 1.0; p.rangeDb = -60.0; p.attackMs = 1.0; p.lookaheadMs = 5.0;
        g.setParams(p, full);
        delay = g.delay();
        long long clock = 0;
        for (int i = 0; i < 48000; ++i) { Sample l = 0.0, r = 0.0; g.process(l, r); }
        // a burst at −10 dBFS: the energy of its first 5 ms as it comes out, against what went in
        double in = 0.0, out = 0.0;
        for (int i = 0; i < 4800; ++i, ++clock)
        {
            const double x = tone(clock, -10.0);
            Sample l = x, r = x;
            g.process(l, r);
            if (i < 240) in += x * x;
            if (i >= delay && i < delay + 240) out += l * l;
        }
        return 10.0 * std::log10(out / in);
    };
    int dFull = 0, dRt = 0;
    const double full = firstMs(true, dFull), rt = firstMs(false, dRt);
    CHECK(dFull == 240 && dRt == 0);
    CHECK(full > -0.5); // already open: the first 5 ms whole
    CHECK(rt < -3.0);   // opening as it arrives: the first 5 ms lose level
}

// off: bit for bit; nothing allocated while it runs, whatever is changed; finite
TEST(Aether_gate_off_is_exact_and_never_allocates)
{
    configure48();
    Aether a;
    Aether::Params p;
    p.gate.on = false;
    p.tune.on = false;
    p.deess.on = false;
    p.eq.on = false;
    p.comp.on = false;
    p.warm.on = false;
    p.chorus.on = false;
    a.setParams(p);
    bool exact = true;
    std::vector<Sample> xs(4800), ys(4800);
    for (int i = 0; i < 4800; ++i)
    {
        const Sample x = 0.001 * std::sin(i * 0.05), y = 0.3 * std::sin(i * 0.02);
        xs[(size_t)i] = x; ys[(size_t)i] = y;
        Sample l = x, r = y;
        a.process(l, r);
        // everything off: the same samples, the mode's 10 ms later (AE-0b)
        exact = exact && (i < 480 ? l == 0.0 && r == 0.0 : l == xs[(size_t)(i - 480)] && r == ys[(size_t)(i - 480)]);
    }
    CHECK(exact);
    gAllocs = 0;
    gCounting = true;
    bool finite = true;
    for (int i = 0; i < 96000; ++i)
    {
        if (i % 4800 == 0)
        {
            p.full = i / 4800 % 2 == 1;
            p.gate.on = i / 4800 % 5 != 0;
            p.gate.lookaheadMs = (i / 4800 % 4) * 3.0;
            p.gate.thresholdDb = -60.0 + (i / 4800 % 6) * 10.0;
            p.gate.attackMs = (i / 4800 % 3) ? 0.1 : 50.0;
            p.tune.on = i / 4800 % 7 != 0;
            p.tune.range = i / 4800 % 4;
            p.tune.scale = i / 4800 % 10;
            p.tune.key = i / 4800 % 12;
            p.tune.transpose = (i / 4800 % 5) - 2.0;
            p.tune.keepFormant = i / 4800 % 2 == 0;
            p.tune.tracking = i / 4800 % 2;
            p.deess.on = i / 4800 % 3 != 0;
            p.deess.wide = i / 4800 % 4 == 1;
            p.deess.listen = i / 4800 % 6 == 5;
            p.deess.thresholdDb = -60.0;
            p.deess.frequencyHz = 3000.0 + 900.0 * (i / 4800 % 10);
            p.deess.lookaheadMs = i / 4800 % 6;
            p.eq.on = i / 4800 % 5 != 1;
            p.eq.linear = i / 4800 % 4 > 1;
            p.eq.slope = i / 4800 % 3;
            p.eq.lowCutHz = 20.0 + 20.0 * (i / 4800 % 20);
            p.eq.airDb = (i / 4800 % 7) - 3.0;
            p.comp.on = i / 4800 % 4 != 2;
            p.comp.style = i / 4800 % 3;
            p.comp.lookaheadMs = i / 4800 % 11;
            p.comp.thresholdDb = -40.0;
            p.comp.makeupDb = 0.0;
            p.warm.on = i / 4800 % 6 != 3;
            p.warm.type = i / 4800 % 3;
            p.warm.oversampling = i / 9600 % 3;
            p.warm.driveDb = i / 4800 % 13;
            p.delay.on = i / 4800 % 4 != 1;
            p.delay.sync = i / 4800 % 3 != 0;
            p.delay.note = i / 4800 % 6;
            p.delay.ms = 20.0 + 90.0 * (i / 4800 % 9);
            p.delay.feedback = 0.95;
            p.delay.pingpong = i / 9600 % 2 == 0;
            p.reverb.on = i / 4800 % 7 != 3;
            p.reverb.type = i / 4800 % 4;
            p.reverb.size = i / 4800 % 5 / 4.0;
            p.reverb.high = i / 4800 % 3 != 1;
            p.reverb.predelayMs = 40.0 * (i / 4800 % 6);
            a.setBeat(18000.0 + 500.0 * (i / 4800 % 8));
            p.harmony.on = i / 4800 % 5 != 2;
            p.harmony.timingMs = 6.0 * (i / 4800 % 11);
            for (int k = 0; k < 8; ++k) { p.harmony.voice[(size_t)k].state = (i / 4800 + k) % 3; p.harmony.voice[(size_t)k].interval = (i / 4800 * 5 + 7 * k) % 29 - 14; }
            a.setParams(p);
        }
        Sample l = 0.9 * std::sin(i * 0.05) * (i / 2400 % 2), r = l;
        a.process(l, r);
        finite = finite && std::isfinite(l) && std::isfinite(r) && std::fabs(l) < 8.0; // echoes at 95 % pile up; a hard-cut 382 Hz tone rings through a steep 400 Hz low cut
    }
    gCounting = false;
    CHECK(finite && gAllocs.load() == 0);
}

namespace
{
    /** A voice-like tone: harmonics of f0 under a resonance at 1 kHz; `vibrato` cents at 5.5 Hz. */
    std::vector<double> sung(double f0, int n, double vibrato = 0.0)
    {
        std::vector<double> x((size_t)n);
        double ph = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double f = f0 * std::pow(2.0, vibrato / 1200.0 * std::sin(2.0 * M_PI * 5.5 * i / kFs));
            ph += 2.0 * M_PI * f / kFs;
            double v = 0.0;
            for (int k = 1; k * f0 < 6000.0; ++k)
            {
                const double d = (k * f0 - 1000.0) / 250.0;
                v += (0.15 + std::exp(-0.5 * d * d)) / k * std::sin(k * ph + 0.3 * k);
            }
            x[(size_t)i] = 0.2 * v;
        }
        return x;
    }
    std::vector<double> through(Tune &t, const std::vector<double> &x)
    {
        std::vector<double> y(x.size());
        for (size_t i = 0; i < x.size(); ++i)
        {
            Sample l = x[i], r = x[i];
            t.process(l, r);
            y[i] = l;
        }
        return y;
    }
    double hz(const std::vector<double> &x, int from)
    {
        Yin y(8192);
        const double p = y.period(x.data() + from, kFs, 60.0, 1200.0, 0.15);
        return p > 0.0 ? kFs / p : 0.0;
    }
    double cents(double f, double ref) { return 1200.0 * std::log2(f / ref); }
    /** How far the pitch of x[from …) wanders, cents peak to peak, read every 512 samples over 1024. */
    double wander(const std::vector<double> &x, int from)
    {
        Yin y(1024);
        double lo = 1e9, hi = -1e9;
        for (int at = from; at + 1024 <= (int)x.size(); at += 512)
        {
            const double p = y.period(x.data() + at, kFs, 150.0, 1200.0, 0.2);
            if (p <= 0.0) continue;
            const double c = 1200.0 * std::log2(kFs / p / 440.0);
            lo = std::min(lo, c);
            hi = std::max(hi, c);
        }
        return hi - lo;
    }
}

// REQ-aether-18 (AE-2b): the scales, and the nearest note of one
TEST(Aether_tune_scales_and_the_nearest_note)
{
    CHECK(Tune::scaleMask(Tune::Major, nullptr) == 0xAB5 && Tune::scaleMask(Tune::Chromatic, nullptr) == 0xFFF);
    int count[Tune::kScales] = {7, 7, 7, 7, 7, 5, 5, 6, 12, 1};
    for (int s = 0; s < Tune::kScales; ++s)
    {
        const unsigned m = Tune::scaleMask(s, nullptr);
        int n = 0;
        for (int i = 0; i < 12; ++i) n += (m >> i) & 1u;
        CHECK(n == count[s] && (m & 1u));
    }
    bool custom[12] = {false, false, false, false, false, false, false, true, false, false, false, false}; // the key and its fifth
    CHECK(Tune::scaleMask(Tune::Custom, custom) == 0x081);
    CHECK(Tune::nearest(61.3, 0, 0xAB5) == 62 && Tune::nearest(60.7, 0, 0xAB5) == 60); // C sharp in C major: to C or to D
    CHECK(Tune::nearest(66.0, 0, 0xAB5) == 65 || Tune::nearest(66.0, 0, 0xAB5) == 67);
    CHECK(Tune::nearest(61.0, 1, 0xAB5) == 61);  // in C sharp major it is the key
    CHECK(Tune::nearest(69.0, 0, 0x081) == 67);  // only C and G: A goes to G
}

// (AE-2): a flat note lands on its note; a C sharp in C major goes to D; a custom scale is honoured; transpose; reference
TEST(Aether_tune_pulls_a_note_onto_the_scale)
{
    configure48();
    for (bool full : {false, true})
    {
        Tune t;
        Tune::Params p;
        p.amount = 1.0;
        t.setParams(p, full);
        CHECK(t.delay() == (full ? 1440 : 480));
        const auto y = through(t, sung(440.0 * std::pow(2.0, -45.0 / 1200.0), 72000)); // A4, 2.6 % flat
        CHECK(std::fabs(cents(hz(y, 40000), 440.0)) < 5.0);
        CHECK(std::fabs(t.pitch() - (69.0 - 0.45)) < 0.05 && t.target() == 69.0 && t.confidence() > 0.8);
    }
    {
        Tune t;
        Tune::Params p;
        p.amount = 1.0;
        t.setParams(p, false);
        const auto y = through(t, sung(277.18 * std::pow(2.0, 20.0 / 1200.0), 72000)); // C sharp 4 and a little: D is nearer
        CHECK(std::fabs(cents(hz(y, 40000), 293.66)) < 5.0);
        p.amount = 0.5; // half of the way
        t.setParams(p, false);
        t.reset();
        const auto h = through(t, sung(440.0 * std::pow(2.0, -40.0 / 1200.0), 72000));
        CHECK(std::fabs(cents(hz(h, 40000), 440.0) - -20.0) < 5.0);
    }
    {
        Tune t;
        Tune::Params p;
        p.amount = 1.0;
        p.scale = Tune::Custom;
        for (int i = 1; i < 12; ++i) p.note[i] = i == 7; // C and G alone
        t.setParams(p, false);
        const auto y = through(t, sung(440.0, 72000));
        CHECK(std::fabs(cents(hz(y, 40000), 392.0)) < 5.0);
    }
    {
        Tune t;
        Tune::Params p;
        p.amount = 1.0;
        p.transpose = 7.0;
        p.fineCents = 25.0;
        t.setParams(p, false);
        const auto y = through(t, sung(220.0, 72000));
        CHECK(std::fabs(cents(hz(y, 40000), 220.0 * std::pow(2.0, 7.25 / 12.0))) < 5.0);
        // tuned to A = 432: a 432 Hz note is in tune and stays; at 440 it is 32 cents flat and is pulled up
        p.transpose = p.fineCents = 0.0;
        p.referenceHz = 432.0;
        t.setParams(p, false);
        t.reset();
        CHECK(std::fabs(cents(hz(through(t, sung(432.0, 72000)), 40000), 432.0)) < 3.0);
        p.referenceHz = 440.0;
        t.setParams(p, false);
        t.reset();
        CHECK(std::fabs(cents(hz(through(t, sung(432.0, 72000)), 40000), 440.0)) < 5.0);
    }
}

// (AE-2c): Keep vibrato — none of it kept, the note is held still; all of it kept, it still moves
TEST(Aether_tune_keeps_or_flattens_vibrato)
{
    configure48();
    const auto x = sung(440.0, 96000, 40.0); // 80 cents peak to peak
    CHECK(wander(x, 30000) > 60.0);
    for (int how = 0; how < 3; ++how) // Realtime (auto), Realtime with the voice said to be high, Full
    {
        Tune t;
        Tune::Params p;
        p.amount = 1.0;
        p.humanize = 0.0;
        p.speedMs = 10.0;
        p.range = how == 1 ? 3 : 0;
        p.vibrato = 0.0;
        t.setParams(p, how == 2);
        const double flat = wander(through(t, x), 30000);
        p.vibrato = 100.0;
        t.setParams(p, how == 2);
        t.reset();
        const double kept = wander(through(t, x), 30000);
        CHECK(flat < 30.0 && kept > 55.0 && kept > 2.0 * flat);
    }
}

// off, or nothing to do: the same samples, the mode's delay later; an "s" (noise) passes as it is
TEST(Aether_tune_off_is_exact_and_noise_passes)
{
    configure48();
    const auto x = sung(430.0, 24000);
    for (int how = 0; how < 2; ++how)
    {
        Tune t;
        Tune::Params p;
        p.on = how == 0 ? false : true;
        p.amount = how == 0 ? 1.0 : 0.0;
        t.setParams(p, false);
        const auto y = through(t, x);
        bool exact = true;
        for (int i = 480; i < 24000; ++i) exact = exact && y[(size_t)i] == (double)(Sample)x[(size_t)(i - 480)];
        CHECK(exact);
    }
    Tune t;
    Tune::Params p;
    p.amount = 1.0;
    p.transpose = 5.0; // even transposed: what has no pitch is not moved
    t.setParams(p, false);
    std::vector<double> n(48000);
    unsigned s = 4242;
    for (auto &v : n) { s = s * 1664525u + 1013904223u; v = ((s >> 8) / 8388608.0 - 1.0) * 0.2; }
    const auto y = through(t, n);
    double err = 0.0, sig = 0.0;
    for (int i = 4800; i < 48000; ++i) { const double d = y[(size_t)i] - n[(size_t)(i - 480)]; err += d * d; sig += n[(size_t)(i - 480)] * n[(size_t)(i - 480)]; }
    CHECK(10.0 * std::log10(err / sig + 1e-30) < -20.0);
}

// REQ-aether-9 (AE-0b): Realtime is late by 10 ms (Tune's), Full by the budget — exactly, whatever the gate's look-ahead
TEST(Aether_modes_latency)
{
    configure48();
    for (double look : {0.0, 3.0, 10.0})
        for (bool gateOn : {true, false})
        {
            Aether a;
            Aether::Params p;
            p.gate.on = gateOn;
            p.gate.lookaheadMs = look;
            p.gate.thresholdDb = -80.0; // open: the impulse passes
            p.comp.on = false;
            p.comp.lookaheadMs = look;
            p.warm.on = false;
            p.eq.on = false;            // … and as it was: the EQ would raise its first sample past the check
            p.eq.linear = look > 0.0;
            p.full = false;
            a.setParams(p);
            CHECK(a.latency() == 480);
            p.full = true;
            a.setParams(p);
            CHECK(a.latency() == 5760 && Aether::latencyMs(true) == 120.0 && Aether::latencyMs(false) == 10.0);
            int at = -1;
            for (int i = 0; i < 9600; ++i)
            {
                Sample l = i == 0 ? 0.5 : 0.0, r = l;
                a.process(l, r);
                if (at < 0 && std::fabs(l) > 0.05) at = i;
            }
            CHECK(at == 5760);
        }
}

namespace
{
    double sine(long long i, double hz, double levelDb) { return std::pow(10.0, levelDb / 20.0) * std::sin(2.0 * M_PI * hz * (double)i / kFs); }
    /** A signal `x(i)` through `d` for `n` samples: the level in and out (dB, RMS over the second half). */
    template <class F> std::pair<double, double> through(DeEss &d, F x, int n)
    {
        double in = 0.0, out = 0.0;
        for (int i = 0; i < n; ++i)
        {
            Sample l = x(i), r = l;
            const double was = l;
            d.process(l, r);
            if (i >= n / 2) { in += was * was; out += l * l; }
        }
        return {10.0 * std::log10(2.0 * in / (n / 2)), 10.0 * std::log10(2.0 * out / (n / 2))};
    }
    /** An "s": noise between 6 and 9 kHz (many sines, fixed phases), at `levelDb` RMS as `through` counts it. */
    std::vector<double> ess(int n, double levelDb)
    {
        std::vector<double> x((size_t)n, 0.0);
        unsigned seed = 7;
        const int lines = 120;
        for (int k = 0; k < lines; ++k)
        {
            seed = seed * 1103515245u + 12345u;
            const double hz = 6000.0 + 3000.0 * (k + 0.5) / lines + 7.0 * ((seed >> 16) % 3), ph = 2.0 * M_PI * ((seed >> 16) & 1023) / 1024.0;
            for (int i = 0; i < n; ++i) x[(size_t)i] += std::sin(2.0 * M_PI * hz * i / kFs + ph);
        }
        const double g = std::pow(10.0, levelDb / 20.0) / std::sqrt((double)lines);
        for (double &v : x) v *= g;
        return x;
    }
}

// REQ-aether-19 (AE-3b, c): an "s" is lowered by `range`; a low note just as loud is not touched; amount is its share
TEST(Aether_deess_lowers_an_s_and_leaves_a_low_note)
{
    configure48();
    const auto s = ess(48000, -10.0);
    for (bool wide : {false, true})
        for (bool full : {false, true})
        {
            DeEss d;
            DeEss::Params p;
            p.amount = 1.0; p.wide = wide;
            d.setParams(p, full);
            const auto got = through(d, [&](int i) { return s[(size_t)i]; }, 48000);
            CHECK(std::fabs(got.first - -10.0) < 0.5);
            CHECK(std::fabs((got.first - got.second) - 8.0) < 1.0);
            CHECK(std::fabs(d.reductionDb() - 8.0) < 1e-9 && d.levelDb() > -28.0);
            DeEss low;
            low.setParams(p, full);
            const auto note = through(low, [&](int i) { return sine(i, 300.0, -10.0); }, 48000);
            CHECK(std::fabs(note.first - note.second) < 0.1);
        }
    // a tone at the band's middle: exactly range × amount, split or wide
    for (double amount : {0.0, 0.5, 1.0})
    {
        DeEss d;
        DeEss::Params p;
        p.amount = amount; p.rangeDb = 12.0;
        d.setParams(p, false);
        const auto got = through(d, [&](int i) { return sine(i, 7000.0, -10.0); }, 48000);
        CHECK(std::fabs((got.first - got.second) - 12.0 * amount) < 0.1);
    }
}

// (AE-3b): the reduction follows what is over the threshold, softly at the knee, up to `range`
TEST(Aether_deess_reduction_is_what_is_over)
{
    DeEss::Params p;
    p.amount = 1.0;
    CHECK(DeEss::reductionFor(p, -30.0) == 0.0);
    CHECK(std::fabs(DeEss::reductionFor(p, -28.0) - 0.375) < 1e-9); // the knee's middle: 1.5² / 6
    CHECK(std::fabs(DeEss::reductionFor(p, -23.0) - 5.0) < 1e-9);
    CHECK(DeEss::reductionFor(p, -10.0) == 8.0);
    p.amount = 0.5;
    CHECK(DeEss::reductionFor(p, -10.0) == 4.0);
}

// (AE-3c): with nothing over, the sound itself — bit for bit, split or wide, at every frequency; off likewise, however loud
TEST(Aether_deess_is_the_sound_itself_when_idle_or_off)
{
    configure48();
    for (int how = 0; how < 3; ++how)
    {
        DeEss d;
        DeEss::Params p;
        p.on = how != 2; p.wide = how == 1; p.listen = how == 2;
        d.setParams(p, false);
        bool same = true;
        for (double hz : {20.0, 200.0, 2000.0, 7000.0, 20000.0})
            for (int i = 0; i < 9600; ++i)
            {
                const Sample x = sine(i, hz, how == 2 ? -3.0 : -45.0);
                Sample l = x, r = x;
                d.process(l, r);
                same = same && l == x && r == x;
            }
        CHECK(same);
    }
    // while it works, the split band's response is the curve the face draws
    for (double hz : {1000.0, 5000.0, 7000.0, 10000.0})
    {
        DeEss d;
        DeEss::Params p;
        p.amount = 1.0; p.thresholdDb = -60.0;
        d.setParams(p, false);
        const auto got = through(d, [&](int i) { return sine(i, hz, -6.0); }, 48000);
        CHECK(std::fabs((got.second - got.first) - DeEss::splitGainDb(std::tan(M_PI * hz / kFs) / std::tan(M_PI * 7000.0 / kFs), 1.0, 8.0)) < 0.1);
    }
}

// Listen: only the band; REQ-aether-9 (AE-3d): in Full the start of an "s" is down when it arrives, in Realtime it is not
TEST(Aether_deess_listens_and_looks_ahead_only_in_Full)
{
    configure48();
    DeEss d;
    DeEss::Params p;
    p.listen = true;
    d.setParams(p, false);
    const auto mid = through(d, [&](int i) { return sine(i, 7000.0, -10.0); }, 24000);
    const auto low = through(d, [&](int i) { return sine(i, 300.0, -10.0); }, 24000);
    CHECK(std::fabs(mid.first - mid.second) < 0.1 && std::fabs((low.first - low.second) - 25.0) < 0.1); // |H| at 300 Hz, Q 0.707 about 7 kHz, both warped (S1): d = 0.707 · 25.1
    auto firstMs = [](bool full, int &delay) {
        DeEss e;
        DeEss::Params q;
        q.amount = 1.0; q.wide = true; q.rangeDb = 12.0; q.lookaheadMs = 5.0;
        e.setParams(q, full);
        delay = e.delay();
        double peak = 0.0;
        for (int i = 0; i < 4800 + delay + 24; ++i)
        {
            Sample l = i < 4800 ? 0.0 : sine(i - 4800, 7000.0, -10.0), r = l;
            e.process(l, r);
            if (i >= 4800 + delay) peak = std::max(peak, std::fabs(l)); // its first half a millisecond, as it comes out
        }
        return db(peak);
    };
    int dRt = -1, dFull = -1;
    const double rt = firstMs(false, dRt), full = firstMs(true, dFull);
    CHECK(dRt == 0 && dFull == 240);
    CHECK(std::fabs(full - -22.0) < 0.2 && rt > -13.0);
}

// REQ-aether-1, -7: the device — the mode and the gate's eight; its readings; its latency; the same samples however a host cuts time
namespace
{
    Eq::Params flatEq()
    {
        Eq::Params p;
        p.bodyDb = p.presenceDb = p.airDb = 0.0;
        p.lowCutHz = 20.0;
        p.slope = 0;
        return p;
    }
    /** What `p` does to a steady sine at `hz`, dB, played in Realtime. */
    double plays(const Eq::Params &p, double hz)
    {
        Eq e;
        e.setParams(p, false);
        double in = 0.0, out = 0.0;
        for (int i = 0; i < 48000; ++i)
        {
            Sample l = 0.1 * std::sin(2.0 * M_PI * hz * i / kFs), r = l;
            const double was = l;
            e.process(l, r);
            if (i >= 24000) { in += was * was; out += l * l; }
        }
        return 10.0 * std::log10(out / in);
    }
    /** … and in Full, linear: from its impulse response `h`. */
    double of(const std::vector<double> &h, double hz)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < h.size(); ++i) { re += h[i] * std::cos(2.0 * M_PI * hz * i / kFs); im += h[i] * std::sin(2.0 * M_PI * hz * i / kFs); }
        return 10.0 * std::log10(re * re + im * im);
    }
}

// REQ-aether-20 (AE-4a, b): each hill is its gain at its frequency (the shelf half of it there, all of it above); the low
// cut is −3 dB at its frequency whatever its slope, and falls by its slope an octave; the curve drawn is what is played
TEST(Aether_eq_gains_and_low_cut_are_what_they_say)
{
    configure48();
    Eq::Params p = flatEq();
    p.bodyDb = 9.0;
    CHECK(std::fabs(plays(p, 220.0) - 9.0) < 0.2);
    p = flatEq(); p.presenceDb = -12.0;
    CHECK(std::fabs(plays(p, 3200.0) - -12.0) < 0.2);
    p = flatEq(); p.airDb = 8.0; p.airHz = 6000.0;
    CHECK(std::fabs(plays(p, 6000.0) - 4.0) < 0.2 && std::fabs(plays(p, 20000.0) - 8.0) < 0.2 && std::fabs(plays(p, 500.0)) < 0.1);
    const double slope[3] = {12.0, 24.0, 48.0};
    for (int s = 0; s < 3; ++s)
    {
        p = flatEq(); p.lowCutHz = 400.0; p.slope = s;
        CHECK(std::fabs(plays(p, 400.0) - -3.01) < 0.1);
        CHECK(std::fabs((plays(p, 200.0) - plays(p, 100.0)) - slope[s]) < 1.0);
    }
    p = Eq::Params();
    for (double hz : {60.0, 90.0, 220.0, 1000.0, 3200.0, 11000.0, 18000.0}) CHECK(std::fabs(plays(p, hz) - Eq::responseDb(p, hz, kFs)) < 0.05);
    p.amount = 0.5; p.bodyDb = 10.0; // the share of the gains
    CHECK(std::fabs(plays(p, 220.0) - Eq::responseDb(p, 220.0, kFs)) < 0.05 && std::fabs(plays(p, 220.0) - 5.0) < 0.3);
}

// off, or with no amount: the sound itself, bit for bit — at once in Realtime, the kernel's delay later in Full
TEST(Aether_eq_off_or_without_amount_is_the_sound_itself)
{
    configure48();
    for (int how = 0; how < 8; ++how)
    {
        Eq e;
        Eq::Params p;
        p.on = how & 1; p.amount = 0.0; p.linear = how & 2;
        e.setParams(p, how & 4);
        const int late = how & 4 ? 2560 : 0;
        CHECK(e.delay() == late);
        std::vector<double> x(12000);
        bool same = true;
        for (int i = 0; i < 12000; ++i)
        {
            x[(size_t)i] = 0.7 * std::sin(i * 0.031) + 0.2 * std::sin(i * 1.7);
            Sample l = x[(size_t)i], r = -0.3 * x[(size_t)i];
            e.process(l, r);
            same = same && (i < late ? l == 0.0 : l == x[(size_t)(i - late)] && r == -0.3 * x[(size_t)(i - late)]);
        }
        CHECK(same);
    }
}

// (AE-4d): linear phase — the impulse response symmetric about the delay, the same curve; choosing it is a cross-fade
TEST(Aether_eq_linear_phase_is_symmetric_and_joins_without_a_jump)
{
    configure48();
    Eq e;
    Eq::Params p;
    p.linear = true;
    e.setParams(p, true);
    std::vector<double> h(6000);
    const int first = 20000; // the kernel is full long before
    for (int i = 0; i < first + 6000; ++i)
    {
        Sample l = i == first ? 1.0 : 0.0, r = l;
        e.process(l, r);
        if (i >= first) h[(size_t)(i - first)] = l;
    }
    double odd = 0.0;
    for (int k = 1; k < 2000; ++k) odd = std::max(odd, std::fabs(h[(size_t)(2560 - k)] - h[(size_t)(2560 + k)]));
    CHECK(odd < 1e-9 && h[2560] > 0.5);
    for (double hz : {220.0, 1000.0, 3200.0, 11000.0}) CHECK(std::fabs(of(h, hz) - Eq::responseDb(p, hz, kFs)) < 0.1);
    std::printf("    linear phase about the 90 Hz low cut: %+.2f dB at 90 Hz (the curve %+.2f), %+.1f at 45 Hz (%+.1f)\n", of(h, 90.0), Eq::responseDb(p, 90.0, kFs), of(h, 45.0),
                Eq::responseDb(p, 45.0, kFs));
    CHECK(std::fabs(of(h, 90.0) - Eq::responseDb(p, 90.0, kFs)) < 0.5);
    // a 1 kHz sine while linear, on and off are switched: never a step larger than the sine's own (its phase barely turns there)
    Eq s;
    p.linear = false;
    s.setParams(p, true);
    double prev = 0.0, step = 0.0;
    for (int i = 0; i < 96000; ++i)
    {
        if (i == 24000) { p.linear = true; s.setParams(p, true); }
        if (i == 48000) { p.linear = false; s.setParams(p, true); }
        if (i == 60000) { p.linear = true; s.setParams(p, true); }
        if (i == 80000) { p.on = false; s.setParams(p, true); }
        Sample l = 0.5 * std::sin(2.0 * M_PI * 1000.0 * i / kFs), r = l;
        s.process(l, r);
        if (i > 8000) step = std::max(step, std::fabs(l - prev));
        prev = l;
    }
    const double own = 0.5 * std::pow(10.0, Eq::responseDb(Eq::Params(), 1000.0, kFs) / 20.0) * 2.0 * M_PI * 1000.0 / kFs;
    CHECK(step < 1.05 * own);
}

namespace
{
    /** Amount 1, no knee, no makeup: the plain law. */
    Compress::Params plainComp()
    {
        Compress::Params p;
        p.amount = 1.0; p.kneeDb = 0.0; p.makeupDb = 0.0; p.ratio = 4.0;
        return p;
    }
    /** A sine at `hz`, `levelDb` for a second and a half through `c`; the level of the last half second, dB (a sine's peak). */
    double steady(Compress &c, double levelDb, double hz = 1000.0)
    {
        double sum = 0.0;
        for (int i = 0; i < 72000; ++i)
        {
            Sample l = std::pow(10.0, levelDb / 20.0) * std::sin(2.0 * M_PI * hz * i / kFs), r = 0.5 * l;
            c.process(l, r);
            if (i >= 48000) sum += l * l;
        }
        return 10.0 * std::log10(2.0 * sum / 24000.0);
    }
    double steady(const Compress::Params &p, double levelDb, double hz = 1000.0)
    {
        Compress c;
        c.setParams(p, false);
        return steady(c, levelDb, hz);
    }
    /** ms until its reduction has gone 63 % of the way from where it is to `to`, a constant level fed. */
    double reaches(Compress &c, double level, double to)
    {
        const double from = c.reductionDb();
        for (int i = 0; i < 192000; ++i)
        {
            Sample l = level, r = level;
            c.process(l, r);
            if (std::fabs(c.reductionDb() - from) >= (1.0 - std::exp(-1.0)) * std::fabs(to - from)) return i / 48.0;
        }
        return 1e9;
    }
}

// REQ-aether-21 (AE-5a, e): 12 dB over the threshold comes out 12/ratio over it, in every style and down to a low voice;
// amount is the share of the ratio and of the makeup; the curve drawn is the curve played; mix is a parallel share
TEST(Aether_compress_plays_its_curve_makeup_and_mix)
{
    configure48();
    Compress::Params p = plainComp();
    for (int style = 0; style < 3; ++style)
    {
        p.style = style;
        const double at1k = steady(p, -8.0), low = steady(p, -8.0, 110.0);
        std::printf("    style %d: -8 dB in -> %.2f dB at 1 kHz, %.2f at 110 Hz (the curve -17)\n", style, at1k, low);
        CHECK(std::fabs(at1k - -17.0) < 0.3 && std::fabs(low - -17.0) < 0.5);
        CHECK(std::fabs(steady(p, -30.0) - -30.0) < 0.01); // under the threshold: untouched
    }
    p = Compress::Params(); // the defaults, their knee and amount
    p.makeupDb = 0.0;
    for (double in : {-24.0, -20.0, -18.0, -6.0}) CHECK(std::fabs(steady(p, in) - Compress::curveDb(p, in)) < 0.3);
    CHECK(std::fabs(Compress::curveDb(p, -8.0) - (-20.0 + 12.0 / 2.1)) < 1e-9); // 3:1 at 0.55 = 2.1:1
    p = plainComp(); p.makeupDb = 6.0;
    CHECK(std::fabs(steady(p, -30.0) - -24.0) < 0.01);
    p.amount = 0.5;
    CHECK(std::fabs(steady(p, -30.0) - -27.0) < 0.01);
    p.amount = 1.0; p.mix = 0.5; // half the sound, half of it 6 dB louder
    CHECK(std::fabs(steady(p, -30.0) - (-30.0 + db(0.5 + 0.5 * std::pow(10.0, 0.3)))) < 0.01);
}

// (AE-5b, c): attack and release are their time constants; opto lets go more slowly the more it holds
TEST(Aether_compress_attack_release_and_opto)
{
    configure48();
    double release[3][2];
    for (int style : {0, 1})
        for (int deep : {0, 1})
        {
            Compress::Params p = plainComp();
            p.style = style; p.attackMs = 20.0; p.releaseMs = 200.0;
            Compress c;
            c.setParams(p, false);
            const double level = deep ? 1.0 : std::pow(10.0, -16.0 / 20.0), full = (deep ? 20.0 : 4.0) * 0.75;
            const double attack = reaches(c, level, full);
            CHECK(std::fabs(attack - 20.0) < 2.0);
            for (int i = 0; i < 48000; ++i) { Sample l = level, r = level; c.process(l, r); }
            CHECK(std::fabs(c.reductionDb() - full) < 0.01);
            release[style][deep] = reaches(c, 0.0, 0.0);
        }
    std::printf("    release 200 ms: clean %.0f / %.0f ms after 3 / 15 dB, opto %.0f / %.0f\n", release[0][0], release[0][1], release[1][0], release[1][1]);
    CHECK(std::fabs(release[0][0] - 200.0) < 20.0 && std::fabs(release[0][1] - 200.0) < 20.0);
    CHECK(release[1][0] > 1.15 * release[0][0] && release[1][1] > 2.0 * release[0][1]);
}

// (AE-5d): vintage colours what it compresses with odd harmonics; clean and opto do not; under the threshold none does
TEST(Aether_compress_vintage_has_a_little_colour)
{
    configure48();
    double third[3], quiet = 0.0;
    for (int style = 0; style < 4; ++style)
    {
        Compress::Params p = plainComp();
        p.style = std::min(style, 2);
        p.attackMs = 30.0; p.releaseMs = 400.0;
        Compress c;
        c.setParams(p, false);
        const double a = std::pow(10.0, (style == 3 ? -30.0 : -4.0) / 20.0);
        double h[2][2] = {{0, 0}, {0, 0}};
        for (int i = 0; i < 144000; ++i)
        {
            const double w = 2.0 * M_PI * 1000.0 * i / kFs;
            Sample l = a * std::sin(w), r = l;
            c.process(l, r);
            if (i >= 96000)
                for (int k = 0; k < 2; ++k) { h[k][0] += l * std::cos((2 * k + 1) * w); h[k][1] += l * std::sin((2 * k + 1) * w); }
        }
        const double t3 = 20.0 * std::log10(std::hypot(h[1][0], h[1][1]) / std::hypot(h[0][0], h[0][1]) + 1e-12);
        (style == 3 ? quiet : third[style]) = t3;
    }
    std::printf("    third harmonic at -4 dB in: clean %.0f dB, opto %.0f, vintage %.0f; vintage under the threshold %.0f\n", third[0], third[1], third[2], quiet);
    CHECK(third[0] < -70.0 && third[1] < -70.0 && third[2] > -60.0 && third[2] < -30.0 && quiet < -100.0);
}

// off, no amount or no mix: the sound itself, bit for bit, late only by the look-ahead in Full; switched on and off, or
// its makeup jumped, while a tone sounds: no step
TEST(Aether_compress_off_is_the_sound_itself_and_joins_without_a_jump)
{
    configure48();
    for (int how = 0; how < 6; ++how)
    {
        Compress c;
        Compress::Params p;
        p.on = how % 3 != 0;
        if (how % 3 == 1) p.amount = 0.0;
        if (how % 3 == 2) p.mix = 0.0;
        p.style = how % 3;
        p.lookaheadMs = 10.0;
        c.setParams(p, how >= 3);
        const int late = how >= 3 ? 480 : 0;
        CHECK(c.delay() == late);
        std::vector<double> x(6000);
        bool same = true;
        for (int i = 0; i < 6000; ++i)
        {
            x[(size_t)i] = 0.9 * std::sin(i * 0.031);
            Sample l = x[(size_t)i], r = -0.3 * l;
            c.process(l, r);
            same = same && (i < late ? l == 0.0 : l == x[(size_t)(i - late)] && r == -0.3 * x[(size_t)(i - late)]);
        }
        CHECK(same);
    }
    Compress c;
    Compress::Params p;
    double prev = 0.0, step = 0.0, most = 0.0;
    for (int i = 0; i < 72000; ++i)
    {
        if (i % 12000 == 0) { p.on = i / 12000 % 2 == 0; p.makeupDb = i / 12000 < 3 ? 4.0 : 0.0; c.setParams(p, true); }
        Sample l = 0.5 * std::sin(2.0 * M_PI * 200.0 * i / kFs), r = l;
        c.process(l, r);
        if (i > 480) { step = std::max(step, std::fabs(l - prev)); most = std::max(most, std::fabs(l)); }
        prev = l;
    }
    CHECK(step < 1.1 * most * 2.0 * M_PI * 200.0 / kFs);
}

// Full only: the look-ahead has the gain on its way down before a loud word arrives
TEST(Aether_compress_looks_ahead_only_in_Full)
{
    configure48();
    double peak[2];
    for (int full : {0, 1})
    {
        Compress::Params p = plainComp();
        p.attackMs = 2.0; p.lookaheadMs = 6.0;
        Compress c;
        c.setParams(p, full);
        CHECK(c.delay() == (full ? 288 : 0));
        peak[full] = 0.0;
        for (int i = 0; i < 9600; ++i)
        {
            Sample l = i < 4800 ? 0.0 : 0.9 * std::cos(2.0 * M_PI * 1000.0 * (i - 4800) / kFs), r = l;
            c.process(l, r);
            peak[full] = std::max(peak[full], std::fabs(l));
        }
    }
    std::printf("    a word at -0.9 dB, attack 2 ms: its first peak %.1f dB in Realtime, %.1f with 6 ms of look-ahead (settled -15.2)\n", db(peak[0]), db(peak[1]));
    CHECK(db(peak[0]) > -3.0 && db(peak[1]) < -13.0);
}

namespace
{
    /** A 1 kHz sine of `peak` through Warmth, settled: the levels of its DC and harmonics 1 … 9, peak. */
    std::vector<double> harmonics(const Warmth::Params &p, double peak, bool full, double hz = 1000.0)
    {
        Warmth w;
        w.setParams(p, full);
        std::vector<double> c(10, 0.0), q(10, 0.0);
        const int from = 24000, n = 24000;
        for (int i = 0; i < from + n; ++i)
        {
            Sample l = peak * std::sin(2.0 * M_PI * hz * i / kFs), r = l;
            w.process(l, r);
            if (i >= from)
                for (int k = 0; k < 10; ++k) { c[(size_t)k] += l * std::cos(2.0 * M_PI * hz * k * i / kFs); q[(size_t)k] += l * std::sin(2.0 * M_PI * hz * k * i / kFs); }
        }
        for (int k = 0; k < 10; ++k) c[(size_t)k] = std::hypot(c[(size_t)k], q[(size_t)k]) * (k ? 2.0 : 1.0) / n;
        return c;
    }
    double rms18() { return std::sqrt(2.0) * std::pow(10.0, -18.0 / 20.0); } // the peak of a sine at −18 dBFS RMS
}

// REQ-aether-22 (AE-6a, b): the tube's harmonics are even first, the tape's and the soft clip's odd; more drive is more
// colour and not more level: a voice at −18 dBFS stays within 1 dB, whatever the drive; nothing stands still in it
TEST(Aether_warmth_adds_colour_and_not_loudness)
{
    configure48();
    const char *names[3] = {"tape", "tube", "soft clip"};
    for (int type = 0; type < 3; ++type)
    {
        Warmth::Params p;
        p.type = type; p.amount = 1.0; p.mix = 1.0;
        double before = 0.0;
        for (double drive : {0.0, 6.0, 12.0, 24.0})
        {
            p.driveDb = drive;
            const auto h = harmonics(p, rms18(), true);
            double over = 0.0, all = h[1] * h[1];
            for (int k = 2; k < 10; ++k) over += h[(size_t)k] * h[(size_t)k];
            const double thd = std::sqrt(over) / h[1], level = db(std::sqrt(all + over) / rms18());
            std::printf("    %s, drive %2.0f: %4.1f %% of colour, 2nd %.0f dB, 3rd %.0f; level %+.2f dB\n", names[type], drive, 100.0 * thd, db(h[2] / h[1]), db(h[3] / h[1]), level);
            CHECK(thd > before && std::fabs(level) < 1.0 && h[0] < 1e-4);
            if (drive <= 12.0) CHECK(type == Warmth::Tube ? h[2] > 2.0 * h[3] : h[3] > h[2]);
            before = thd;
        }
    }
    // the curve drawn is the curve played: the sine's own turn through it has the same harmonics
    Warmth::Params p;
    p.type = Warmth::Soft; p.amount = 0.7; p.mix = 1.0;
    const auto h = harmonics(p, 0.4, false);
    double c1 = 0.0, c3 = 0.0;
    for (int i = 0; i < 4800; ++i)
    {
        const double a = 2.0 * M_PI * i / 4800.0, y = Warmth::curve(p, 0.4 * std::sin(a));
        c1 += y * std::sin(a) / 2400.0; c3 += y * std::sin(3.0 * a) / 2400.0;
    }
    CHECK(std::fabs(h[1] - c1) < 1e-3 && std::fabs(h[3] - std::fabs(c3)) < 1e-3);
}

// (AE-6c): in Full the curve runs faster, so that what it makes above hearing does not fold back as tones in no key
TEST(Aether_warmth_folds_back_less_in_Full)
{
    configure48();
    Warmth::Params p;
    p.type = Warmth::Soft; p.driveDb = 12.0; p.amount = 1.0; p.mix = 1.0;
    double folded[4];
    for (int how = 0; how < 4; ++how)
    {
        p.oversampling = std::max(0, how - 1);
        Warmth w;
        w.setParams(p, how > 0);
        CHECK(w.delay() == (how ? 54 : 0));
        double c[8] = {0}, q[8] = {0};
        for (int i = 0; i < 48000; ++i)
        {
            Sample l = 0.5 * std::sin(2.0 * M_PI * 9000.0 * i / kFs), r = l;
            w.process(l, r);
            if (i >= 24000)
                for (int k = 1; k < 8; ++k) { c[k] += l * std::cos(2.0 * M_PI * 3000.0 * k * i / kFs); q[k] += l * std::sin(2.0 * M_PI * 3000.0 * k * i / kFs); }
        }
        // 9 kHz's harmonics fold onto 3, 6, 12, 15 and 21 kHz: none of them its own
        double sum = 0.0;
        for (int k : {1, 2, 4, 5, 7}) sum += c[k] * c[k] + q[k] * q[k];
        folded[how] = 10.0 * std::log10(sum / (c[3] * c[3] + q[3] * q[3]));
    }
    std::printf("    a 9 kHz tone driven 12 dB: folded back %.0f dB in Realtime, %.0f / %.0f / %.0f in Full at 2, 4, 8 times\n", folded[0], folded[1], folded[2], folded[3]);
    CHECK(folded[1] < folded[0] - 10.0 && folded[2] < folded[1] - 5.0 && folded[3] < folded[2] - 5.0);
}

// (AE-6c): at every rate the shaped sound and the dry one arrive together — half of each keeps a high note whole
TEST(Aether_warmth_keeps_the_dry_and_the_shaped_together)
{
    configure48();
    Warmth::Params p;
    p.type = Warmth::Soft; p.driveDb = 0.0; p.amount = 0.01; p.mix = 0.5;
    for (int rate = 0; rate < 3; ++rate)
        for (double hz : {3400.0, 10000.0, 16000.0})
        {
            p.oversampling = rate;
            CHECK(std::fabs(db(harmonics(p, 0.1, true, hz)[1] / 0.1)) < 0.05);
        }
}

// (AE-6d): the tone tilts what is above 3 kHz, tape gives up a little top, both by the amount
TEST(Aether_warmth_tone_and_tapes_top)
{
    configure48();
    auto at = [](double tone, int type, double amount, double hz) {
        Warmth::Params p;
        p.type = type; p.tone = tone; p.amount = amount; p.driveDb = 0.0; p.mix = 1.0;
        return db(harmonics(p, 0.01, false, hz)[1] / 0.01) - db(harmonics([&] { auto q = p; q.tone = 50.0; q.type = Warmth::Soft; return q; }(), 0.01, false, hz)[1] / 0.01);
    };
    CHECK(std::fabs(at(100.0, Warmth::Soft, 1.0, 100.0)) < 0.2 && std::fabs(at(100.0, Warmth::Soft, 1.0, 16000.0) - 12.0) < 1.0);
    CHECK(at(0.0, Warmth::Soft, 1.0, 16000.0) < -8.0 && std::fabs(at(100.0, Warmth::Soft, 0.5, 16000.0) - 6.0) < 1.0);
    const double top = at(50.0, Warmth::Tape, 1.0, 16000.0);
    std::printf("    tape's top at 16 kHz: %.1f dB\n", top);
    CHECK(top < -1.0 && top > -3.2 && std::fabs(at(50.0, Warmth::Tape, 1.0, 500.0)) < 0.2);
}

// off, no amount or no mix: the sound itself, bit for bit, 54 samples late in Full; its type, rate, drive and switch
// moved while a tone sounds: no step
TEST(Aether_warmth_off_is_the_sound_itself_and_joins_without_a_jump)
{
    configure48();
    for (int how = 0; how < 6; ++how)
    {
        Warmth w;
        Warmth::Params p;
        p.on = how % 3 != 0;
        if (how % 3 == 1) p.amount = 0.0;
        if (how % 3 == 2) p.mix = 0.0;
        p.type = how % 3; p.tone = 90.0;
        w.setParams(p, how >= 3);
        const int late = how >= 3 ? 54 : 0;
        std::vector<double> x(6000);
        bool same = true;
        for (int i = 0; i < 6000; ++i)
        {
            x[(size_t)i] = 0.9 * std::sin(i * 0.031);
            Sample l = x[(size_t)i], r = -0.3 * l;
            w.process(l, r);
            same = same && (i < late ? l == 0.0 : l == x[(size_t)(i - late)] && r == -0.3 * x[(size_t)(i - late)]);
        }
        CHECK(same);
    }
    Warmth w;
    Warmth::Params p;
    p.amount = 0.6; p.mix = 1.0;
    double prev = 0.0, step = 0.0;
    for (int i = 0; i < 96000; ++i)
    {
        if (i % 12000 == 0)
        {
            const int k = i / 12000;
            p.type = k % 3; p.oversampling = k / 2 % 3; p.on = k != 4; p.driveDb = k == 6 ? 12.0 : 6.0;
            w.setParams(p, true);
        }
        Sample l = 0.3 * std::sin(2.0 * M_PI * 200.0 * i / kFs), r = l;
        w.process(l, r);
        if (i > 200) step = std::max(step, std::fabs(l - prev));
        prev = l;
    }
    const double own = 0.3 * 2.0 * M_PI * 200.0 / kFs; // the sine's steepest; a driven one is a little steeper
    std::printf("    changed while it sounds: the largest step %.2f of the tone's own\n", step / own);
    CHECK(step < 2.0 * own);
}

namespace
{
    using Doubler = arstro::aether::Chorus; // the library has an arstro::Chorus too
    /** What it adds alone, from a tone (or noise, hz = 0), both sides. */
    std::pair<std::vector<double>, std::vector<double>> copies(const Doubler::Params &p, double hz, int n)
    {
        Doubler c;
        c.setParams(p);
        std::vector<double> L((size_t)n), R((size_t)n);
        unsigned seed = 1;
        for (int i = 0; i < n; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            const Sample x = hz > 0.0 ? 0.5 * std::sin(2.0 * M_PI * hz * i / kFs) : 0.5 * ((double)seed / 2147483648.0 - 1.0);
            Sample l = 0.0, r = 0.0;
            c.process(x, x, l, r);
            L[(size_t)i] = l; R[(size_t)i] = r;
        }
        return {L, R};
    }
    double rmsOf(const std::vector<double> &x, int from)
    {
        double s = 0.0;
        for (size_t i = (size_t)from; i < x.size(); ++i) s += x[i] * x[i];
        return std::sqrt(s / (double)(x.size() - (size_t)from));
    }
    /** The phase of 1 kHz around `at`, in ms of lateness, modulo 1 ms. */
    double lateMs(const std::vector<double> &x, int at)
    {
        double c = 0.0, s = 0.0;
        for (int i = at - 48; i < at + 48; ++i) { c += x[(size_t)i] * std::cos(2.0 * M_PI * 1000.0 * i / kFs); s += x[(size_t)i] * std::sin(2.0 * M_PI * 1000.0 * i / kFs); }
        return -std::atan2(c, s) / (2.0 * M_PI);
    }
}

// REQ-aether-23, (AE-7a, b): each copy is as late as it says, swinging at the rate and as deep as asked — read from the
// phase of a tone, one copy a side — and never bends the pitch by more than 3 %
TEST(Aether_chorus_swings_as_it_says)
{
    configure48();
    for (double rate : {0.6, 1.5, 5.0})
        for (double depth : {0.0, 0.35, 1.0})
        {
            Doubler::Params p;
            p.send = 1.0; p.rateHz = rate; p.depth = depth; p.lowCutHz = 20.0;
            const auto w = copies(p, 1000.0, 144000);
            double worst = 0.0, lo = 1e9, hi = -1e9, bend = 0.0;
            for (int at = 9600; at < 143000; at += 480)
                for (int side = 0; side < 2; ++side)
                {
                    const double want = Doubler::delayMs(p, side, at / kFs), off = lateMs(side ? w.second : w.first, at) - want;
                    worst = std::max(worst, std::fabs(off - std::round(off)));
                    if (!side) { lo = std::min(lo, want); hi = std::max(hi, want); bend = std::max(bend, std::fabs(Doubler::delayMs(p, 0, at / kFs + 1e-4) - want) * 10.0); }
                }
            std::printf("    %.1f Hz, depth %3.0f %%: %.1f ... %.1f ms late, pitch bent %.0f cents at most; off by %.3f ms\n", rate, 100.0 * depth, lo, hi, 1200.0 * std::log2(1.0 + bend), worst);
            CHECK(worst < 0.03 && std::fabs(0.5 * (hi - lo) - Doubler::swingMs(p)) < 0.02);
            CHECK(bend <= 0.0301 && (depth == 0.0 || hi - lo > 0.3));
        }
}

// (AE-7c): width 0 is the same sound at both sides; whatever the number of copies, together as loud as the voice; the low cut
TEST(Aether_chorus_places_level_and_low_cut)
{
    configure48();
    for (int voices = 0; voices < 3; ++voices)
        for (double width : {0.0, 1.0})
        {
            Doubler::Params p;
            p.send = 1.0; p.voices = voices; p.width = width; p.lowCutHz = 20.0;
            const auto w = copies(p, 0.0, 192000);
            const double l = rmsOf(w.first, 9600), r = rmsOf(w.second, 9600), in = 0.5 / std::sqrt(3.0);
            double apart = 0.0;
            for (size_t i = 0; i < w.first.size(); ++i) apart = std::max(apart, std::fabs(w.first[i] - w.second[i]));
            std::printf("    %d copies, width %3.0f %%: left %+.1f dB, right %+.1f dB of the voice\n", 2 + 2 * voices, 100.0 * width, db(l / in), db(r / in));
            CHECK(std::fabs(db(l / in)) < 1.5 && std::fabs(db(r / in)) < 1.5);
            CHECK(width == 0.0 ? apart < 1e-12 : apart > 0.1);
        }
    auto at = [](double hz) { Doubler::Params p; p.send = 1.0; p.depth = 0.0; return db(rmsOf(copies(p, hz, 96000).first, 48000) / (0.5 / std::sqrt(2.0))); };
    std::printf("    low cut 200 Hz: %.2f dB there, %.1f an octave under; top: %.1f dB at 10 kHz\n", at(200.0), at(100.0), at(10000.0));
    CHECK(std::fabs(at(200.0) + 3.0) < 0.2 && at(100.0) < -11.0 && std::fabs(at(1000.0)) < 0.1);
}

// off, or with no send, it adds nothing, bit for bit; its copies' number, its switch and every control moved while a tone
// sounds: no step
TEST(Aether_chorus_off_adds_nothing_and_joins_without_a_jump)
{
    configure48();
    for (int how = 0; how < 2; ++how)
    {
        Doubler c;
        Doubler::Params p;
        if (how) p.send = 0.0;
        else p.on = false;
        c.setParams(p);
        bool same = true;
        for (int i = 0; i < 9600; ++i)
        {
            const Sample x = 0.9 * std::sin(i * 0.031);
            Sample l = x, r = -0.3 * x;
            c.process(x, -0.3 * x, l, r);
            same = same && l == x && r == -0.3 * x;
        }
        CHECK(same);
    }
    Doubler c;
    Doubler::Params p;
    p.send = 1.0; p.lowCutHz = 20.0;
    double prev = 0.0, step = 0.0;
    for (int i = 0; i < 144000; ++i)
    {
        if (i % 12000 == 0)
        {
            const int k = i / 12000;
            p.voices = k % 3; p.on = k != 4; p.width = k == 6 ? 0.0 : 1.0; p.delayMs = k == 7 ? 40.0 : k == 8 ? 5.0 : 14.0; p.depth = k == 9 ? 1.0 : 0.35;
            c.setParams(p);
        }
        const Sample x = 0.3 * std::sin(2.0 * M_PI * 200.0 * i / kFs);
        Sample l = 0.0, r = 0.0;
        c.process(x, x, l, r);
        if (i > 200) step = std::max(step, std::fabs(l - prev));
        prev = l;
    }
    const double own = 0.3 * 2.0 * M_PI * 200.0 / kFs * std::sqrt(6.0); // six copies all together at their steepest
    std::printf("    changed while it sounds: the largest step %.2f of the most the tone's own could be\n", step / own);
    CHECK(step < 1.2 * own);
}

namespace
{
    using arstro::aether::Harmony;
    /** One voice alone, plain: no movement of its own, in the middle, on the beat, nothing cut. */
    Harmony::Params alone(int interval)
    {
        Harmony::Params p;
        p.on = true; p.send = 1.0; p.humanize = 0.0; p.timingMs = 0.0; p.lowCutHz = 20.0;
        for (auto &v : p.voice) v = {};
        p.voice[0] = {Harmony::On, interval, 0.0, 0.0, 0.0};
        return p;
    }
    /** What the voices add to a sung line, left and right. */
    std::pair<std::vector<double>, std::vector<double>> choir(const Harmony::Params &p, const Tune::Params &t, const std::vector<double> &x, bool full = false, int spare = 0)
    {
        Harmony h;
        h.setParams(p, t, full, spare);
        std::pair<std::vector<double>, std::vector<double>> y{std::vector<double>(x.size()), std::vector<double>(x.size())};
        for (size_t i = 0; i < x.size(); ++i)
        {
            Sample l = 0.0, r = 0.0;
            h.process(x[i], l, r);
            y.first[i] = l; y.second[i] = r;
        }
        return y;
    }
    double levelOf(const std::vector<double> &x, size_t from) { double s = 0.0; for (size_t i = from; i < x.size(); ++i) s += x[i] * x[i]; return std::sqrt(s / (double)(x.size() - from)); }
}

// REQ-aether-24, (AE-8b): an interval is counted in the scale's own steps
TEST(Aether_harmony_counts_steps_of_the_scale)
{
    const unsigned major = Tune::scaleMask(Tune::Major, nullptr), minor = Tune::scaleMask(Tune::Minor, nullptr), five = Tune::scaleMask(Tune::MajorPentatonic, nullptr);
    CHECK(Harmony::steps(69, 2, 0, major) == 72 && Harmony::steps(72, 2, 0, major) == 76);   // +3rd in C: A → C (3 semitones), C → E (4)
    CHECK(Harmony::steps(69, 4, 0, major) == 76 && Harmony::steps(71, 4, 0, major) == 77);   // +5th: A → E, B → F (a diminished one: the scale's)
    CHECK(Harmony::steps(69, -4, 0, major) == 62 && Harmony::steps(69, 7, 0, major) == 81 && Harmony::steps(69, -14, 0, major) == 45 && Harmony::steps(69, 0, 0, major) == 69);
    CHECK(Harmony::steps(69, 2, 9, minor) == 72 && Harmony::steps(60, 2, 0, five) == 64);
    bool custom[12] = {true};
    const unsigned one = Tune::scaleMask(Tune::Custom, custom); // the key alone: every step an octave, held to two
    CHECK(Harmony::steps(60, 1, 0, one) == 72 && Harmony::steps(60, 14, 0, one) == 84 && Harmony::steps(60, -14, 0, one) == 36);
}

// (AE-8c): what is sung IS that note, whatever the singer's own tuning, Tune on or off, in both modes
TEST(Aether_harmony_sings_its_interval)
{
    configure48();
    Tune::Params t;
    double worst = 0.0;
    for (bool full : {false, true})
        for (bool tune : {true, false})
        {
            t.on = tune;
            for (double f0 : {220.0, 440.0, 523.2511})
                for (int n : {2, 4, -4, 7, 0})
                {
                    const auto y = choir(alone(n), t, sung(f0 * std::pow(2.0, 20.0 / 1200.0), 48000), full).first; // sung 20 cents sharp
                    const int note = Harmony::steps((int)std::lround(69.0 + 12.0 * std::log2(f0 / 440.0)), n, 0, 0xAB5);
                    const double off = cents(hz(y, 30000), 440.0 * std::pow(2.0, (note - 69) / 12.0));
                    if (std::fabs(off) > 2.0) std::printf("    %.0f Hz, %+d steps, %s: %+.1f cents\n", f0, n, full ? "Full" : "Realtime", off);
                    worst = std::max(worst, std::fabs(off));
                }
        }
    std::printf("    A3, A4 and C5 at five intervals: %.2f cents off at most\n", worst);
    CHECK(worst < 2.0);
    auto p = alone(2);
    p.voice[0].cents = 30.0;
    CHECK(std::fabs(cents(hz(choir(p, t, sung(440.0, 48000)).first, 30000), 523.2511) - 30.0) < 2.0);
    // the singer moves to another note: so does the voice, to that note's own third
    auto x = sung(440.0, 48000);
    const auto on = sung(523.2511, 48000);
    x.insert(x.end(), on.begin(), on.end());
    const auto y = choir(alone(2), t, x).first;
    CHECK(std::fabs(cents(hz(y, 30000), 523.2511)) < 2.0 && std::fabs(cents(hz(y, 78000), 659.2551)) < 2.0);
    // humanize keeps that share of the singer's vibrato; without it the note stands still
    const auto shaky = sung(440.0, 96000, 40.0);
    p = alone(7);
    p.voice[0].interval = 0;
    const double still = wander(choir(p, t, shaky, true, 4800).first, 24000);
    p.humanize = 1.0;
    const double moved = wander(choir(p, t, shaky, true, 4800).first, 24000);
    std::printf("    a vibrato of 80 cents: %.0f left at humanize 0, %.0f at 100 %%\n", still, moved);
    CHECK(still < 25.0 && moved > 60.0);
}

// (AE-8e, d, a): level, pan and width; how late each comes in; and in Full, with room in the budget, not late at all
TEST(Aether_harmony_level_place_and_time)
{
    configure48();
    Tune::Params t;
    const auto x = sung(440.0, 72000);
    const double in = levelOf(x, 24000);
    auto p = alone(0);
    auto at = [&](double level, double pan, double width) {
        p.voice[0].levelDb = level; p.voice[0].pan = pan; p.width = width;
        const auto y = choir(p, t, x);
        return std::make_pair(db(levelOf(y.first, 24000) / in + 1e-9), db(levelOf(y.second, 24000) / in + 1e-9));
    };
    const auto mid = at(0.0, 0.0, 1.0), low = at(-12.0, 0.0, 1.0), left = at(0.0, -1.0, 1.0), none = at(0.0, -1.0, 0.0);
    std::printf("    in the middle %+.2f dB of the voice; hard left %+.2f / %.0f\n", mid.first, left.first, left.second);
    CHECK(std::fabs(mid.first) < 0.3 && std::fabs(mid.first - mid.second) < 1e-6 && std::fabs(low.first - mid.first + 12.0) < 0.01);
    CHECK(std::fabs(left.first - mid.first - 3.0103) < 0.01 && left.second < -100.0 && std::fabs(none.first - mid.first) < 0.01 && std::fabs(none.second - mid.second) < 0.01);
    // noise (no pitch: each passes it as it is): when it comes out, against when the voice is heard (`spare` after it went in)
    auto lag = [&](bool full, int spare, double timing) {
        std::vector<double> b(24000, 0.0);
        unsigned seed = 7;
        for (size_t i = 6000; i < b.size(); ++i) { seed = seed * 1664525u + 1013904223u; b[i] = 0.3 * ((double)seed / 2147483648.0 - 1.0); }
        auto q = alone(0);
        q.timingMs = timing;
        const auto y = choir(q, t, b, full, spare).first;
        int best = 0;
        double most = -1.0;
        for (int d = 0; d < 6000; ++d)
        {
            double c = 0.0;
            for (int i = 6000; i < 9000; ++i) c += b[(size_t)i] * y[(size_t)(i + d)];
            if (c > most) { most = c; best = d; }
        }
        return best - spare;
    };
    const int rt = lag(false, 0, 0.0), full = lag(true, 3000, 0.0), tight = lag(true, 276, 0.0), spread = lag(false, 0, 40.0);
    std::printf("    behind the singer: %d samples in Realtime, %d in Full, %d with the budget all but spent; %d with 40 ms of spread\n", rt, full, tight, spread);
    CHECK(rt == 480 && full == 0 && tight == 960 - 276 && std::abs(spread - 480 - (int)std::lround(1920 * Harmony::lateShare(0))) <= 1);
}

// off, no send or nobody singing: nothing added, bit for bit; voices added, muted, moved and the whole switched while a
// note sounds: no click
TEST(Aether_harmony_off_adds_nothing_and_joins_without_a_click)
{
    configure48();
    Tune::Params t;
    const auto x = sung(220.0, 144000);
    for (int how = 0; how < 3; ++how)
    {
        auto p = alone(2);
        if (how == 0) p.on = false;
        if (how == 1) p.send = 0.0;
        if (how == 2) p.voice[0].state = Harmony::Muted;
        const auto y = choir(p, t, x);
        bool none = true;
        for (size_t i = 0; i < x.size(); ++i) none = none && y.first[i] == 0.0 && y.second[i] == 0.0;
        CHECK(none);
    }
    auto roughest = [&](bool change) {
        Harmony h;
        auto p = alone(2);
        double a = 0.0, b = 0.0, most = 0.0;
        for (int i = 0; i < 144000; ++i)
        {
            if (i % 12000 == 0)
            {
                const int k = change ? i / 12000 : 0;
                p.on = k != 3; p.voice[1] = {k >= 2 && k != 6 ? Harmony::On : Harmony::Off, 0, -6.0, 0.5, 0.0};
                p.voice[0].state = k == 8 ? Harmony::Muted : Harmony::On; p.voice[0].pan = k == 5 ? -1.0 : 0.0;
                p.voice[0].levelDb = k == 7 ? -12.0 : 0.0; p.timingMs = k == 9 ? 40.0 : 0.0;
                h.setParams(p, t, false, 0);
            }
            Sample l = 0.0, r = 0.0;
            h.process(x[(size_t)i], l, r);
            if (i > 2000) most = std::max(most, std::fabs(l - 2.0 * a + b)); // a corner, which is what a click is
            b = a; a = l;
        }
        return most;
    };
    const double calm = roughest(false), changed = roughest(true);
    std::printf("    changed while it sings: the sharpest corner %.2f times an undisturbed voice's\n", changed / calm);
    CHECK(changed < 2.2 * calm);
}

namespace
{
    using arstro::aether::Duck;
    using arstro::aether::Echo;
    using arstro::aether::Room;
    using Sides = std::pair<std::vector<double>, std::vector<double>>;
    /** What a send adds, side by side. `singing`: how much the voice is taken to sing. */
    template <class S> Sides added(S &s, const std::vector<double> &l, const std::vector<double> &r, double singing = 0.0)
    {
        Sides y{std::vector<double>(l.size()), std::vector<double>(l.size())};
        for (size_t i = 0; i < l.size(); ++i)
        {
            Sample a = 0.0, b = 0.0;
            s.process(l[i], r[i], singing, a, b);
            y.first[i] = a; y.second[i] = b;
        }
        return y;
    }
    int firstHeard(const std::vector<double> &x, int from = 0)
    {
        for (size_t i = (size_t)from; i < x.size(); ++i)
            if (std::fabs(x[i]) > 1e-12) return (int)i;
        return -1;
    }
    double rms(const std::vector<double> &x, int from, int n) { double s = 0.0; for (int i = from; i < from + n; ++i) s += x[(size_t)i] * x[(size_t)i]; return std::sqrt(s / n); }
    /** A 1 kHz burst of 50 ms, then nothing. */
    std::vector<double> burst(int n)
    {
        std::vector<double> x((size_t)n, 0.0);
        for (int i = 0; i < 2400 && i < n; ++i) x[(size_t)i] = 0.5 * std::sin(2.0 * M_PI * i / 48.0) * std::sin(M_PI * i / 2400.0);
        return x;
    }
    double corner(const std::vector<double> &x, int from) { double m = 0.0; for (size_t i = (size_t)from + 2; i < x.size(); ++i) m = std::max(m, std::fabs(x[i] - 2.0 * x[i - 1] + x[i - 2])); return m; }
}

// REQ-aether-25 (AE-9a, b, c): an echo is a note long at the song's tempo, to the sample; each is `feedback` of the last; they cross
TEST(Aether_delay_is_in_time_and_repeats_as_it_says)
{
    configure48();
    std::vector<double> click(200000, 0.0);
    click[0] = 1.0;
    for (double bpm : {97.0, 120.0, 174.0})
        for (int note = 0; note < Echo::kNotes; ++note)
        {
            Echo e;
            Echo::Params p;
            p.on = true; p.note = note; p.width = 1.0;
            e.setParams(p);
            e.setBeat(48000.0 * 60.0 / bpm);
            const int late = (int)std::llround(48000.0 * 60.0 / bpm * Echo::beats(note));
            const auto y = added(e, click, click);
            CHECK(firstHeard(y.first) == late && firstHeard(y.second) == 2 * late); // the first at the left, the second at the right
        }
    Echo free;
    Echo::Params p;
    p.on = true; p.sync = false; p.ms = 333.0; p.pingpong = false;
    free.setParams(p);
    CHECK(firstHeard(added(free, click, click).first) == 15984);
    Echo slow; // 1/2 at 15 a minute is 8 s: halved, still on the beat
    p.sync = true; p.note = 5;
    slow.setParams(p);
    slow.setBeat(192000.0);
    CHECK(slow.late() == 192000);
    double worst = 0.0;
    for (bool cross : {true, false})
    {
        Echo e;
        p = {};
        p.on = true; p.send = 1.0; p.sync = false; p.ms = 200.0; p.feedback = 0.6; p.pingpong = cross; p.width = 1.0; p.lowCutHz = 20.0; p.highCutHz = 18000.0;
        e.setParams(p);
        const auto x = burst(80000);
        const auto y = added(e, x, x);
        for (int k = 1; k <= 6; ++k)
        {
            const auto &here = cross && k % 2 == 0 ? y.second : y.first, &there = cross && k % 2 == 0 ? y.first : y.second;
            const double want = std::pow(0.6, k - 1) * rms(x, 0, 4800);
            worst = std::max(worst, std::fabs(db(rms(here, 9600 * k, 4800) / want)));
            CHECK(cross ? rms(there, 9600 * k, 4800) < 1e-3 * want : std::fabs(db(rms(there, 9600 * k, 4800) / want)) < 0.1);
        }
    }
    std::printf("    six echoes at 60 %%: %.3f dB off at most\n", worst);
    CHECK(worst < 0.1);
    // the cuts are in the loop: a tone at the high cut loses 3 dB a repeat more
    Echo dull;
    p = {};
    p.on = true; p.send = 1.0; p.sync = false; p.ms = 200.0; p.feedback = 0.5; p.pingpong = false; p.highCutHz = 1000.0; p.lowCutHz = 20.0;
    dull.setParams(p);
    const auto x = burst(80000);
    const auto y = added(dull, x, x).first;
    const double third = db(rms(y, 28800, 4800) / rms(y, 19200, 4800));
    CHECK(std::fabs(third - (-6.02 - 3.01)) < 0.3);
}

// (AE-9d, e, f): width, the duck, a throw, off, and every change while it sounds
TEST(Aether_delay_ducks_throws_and_joins_without_a_click)
{
    configure48();
    // the listener: a voice at −20 dBFS is singing, −60 is not
    for (double level : {-20.0, -60.0})
    {
        Duck d;
        d.setRate(48000.0);
        double at = 0.0;
        for (int i = 0; i < 48000; ++i) { const double v = std::pow(10.0, level / 20.0) * std::sin(i * 0.03); at = d.process(v, v); }
        CHECK(level > -40.0 ? at > 0.999 : at == 0.0);
    }
    Echo::Params p;
    p.on = true; p.duckDb = 12.0;
    const auto x = sung(220.0, 96000);
    Echo a, b;
    a.setParams(p); b.setParams(p);
    const auto apart = added(a, x, x, 0.0), over = added(b, x, x, 1.0);
    CHECK(std::fabs(db(rms(over.first, 48000, 48000) / rms(apart.first, 48000, 48000)) + 12.0) < 0.01);
    p.width = 0.0;
    Echo m;
    m.setParams(p);
    const auto mono = added(m, x, x);
    bool same = true;
    for (size_t i = 0; i < x.size(); ++i) same = same && mono.first[i] == mono.second[i];
    CHECK(same);
    // off: nothing at all; a throw: the send brought down after a word, the word goes on repeating — and nothing after it
    p = {};
    Echo off;
    off.setParams(p);
    CHECK(firstHeard(added(off, x, x).first) == -1);
    p.on = true; p.sync = false; p.ms = 250.0; p.send = 1.0; p.pingpong = false;
    Echo t;
    t.setParams(p);
    auto word = burst(12000);
    const auto thrown = added(t, word, word);
    p.send = 0.0;
    t.setParams(p);
    const auto after = added(t, std::vector<double>(48000, 0.0), std::vector<double>(48000, 0.0));
    CHECK(rms(after.first, 0, 2400) > 0.1 && rms(after.first, 12000, 2400) > 0.05);
    CHECK(rms(added(t, x, x).first, 72000, 24000) < 1e-3);
    // changed while it sounds
    auto roughest = [&](bool change) {
        Echo e;
        Echo::Params q;
        q.on = true; q.send = 1.0; q.sync = false; q.feedback = 0.7; q.ms = 400.0;
        e.setBeat(12800.0); // every time a whole number of the tone's periods: echoes only ever add up, so a corner is a click
        std::vector<double> all;
        for (int k = 0; k < 24; ++k)
        {
            if (change)
            {
                q.ms = k == 2 ? 100.0 : 400.0; q.pingpong = k != 4; q.on = k != 6; q.feedback = k == 8 ? 0.0 : 0.7; q.width = k == 9 ? 0.0 : 0.8;
                q.highCutHz = k == 10 ? 1500.0 : 6000.0; q.duckDb = k == 11 ? 20.0 : 6.0; q.sync = k == 12;
            }
            e.setParams(q);
            const std::vector<double> part(sung(220.0, 12000));
            const auto y = added(e, part, part, 0.5).first; // 12000 = 55 periods: the parts join
            all.insert(all.end(), y.begin(), y.end());
        }
        return corner(all, 24000);
    };
    const double calm = roughest(false), changed = roughest(true);
    std::printf("    changed while it sounds: the sharpest corner %.2f times an undisturbed one's\n", changed / calm);
    CHECK(changed < 1.6 * calm);
}

// REQ-aether-26 (AE-10a, b, d): it rings as long as Decay says, whatever the type; the pre-delay to the sample; its level
TEST(Aether_reverb_rings_as_long_as_it_says)
{
    configure48();
    for (int type = 0; type < Room::kTypes; ++type)
        for (bool high : {false, true})
        {
            Room r;
            Room::Params p;
            p.on = true; p.send = 1.0; p.type = type; p.decayS = 1.5; p.predelayMs = 0.0; p.lowCutHz = 20.0; p.highCutHz = 18000.0;
            r.setParams(p, high);
            std::vector<double> x(96000, 0.0);
            unsigned s = 11;
            for (int i = 0; i < 24000; ++i) { s = s * 1664525u + 1013904223u; x[(size_t)i] = 0.3 * ((double)s / 2147483648.0 - 1.0); }
            auto y = added(r, x, x).first;
            StateVariableFilter band{StateVariableFilter::BandPass, 1000.0, 0.8}; // the middle, where Decay is meant
            for (double &v : y) v = band.tick(v, 0, 1000.0);
            // Schroeder: the energy still to come, −5 … −25 dB of it, times three
            std::vector<double> left(y.size() + 1, 0.0);
            for (size_t i = y.size(); i-- > 0;) left[i] = left[i + 1] + y[i] * y[i];
            const double from = left[24000];
            int t5 = 0, t25 = 0;
            for (int i = 24000; i < 96000; ++i)
            {
                const double d = 10.0 * std::log10(left[(size_t)i] / from + 1e-30);
                if (!t5 && d < -5.0) t5 = i;
                if (!t25 && d < -25.0) t25 = i;
            }
            const double rt = 3.0 * (t25 - t5) / 48000.0, want = Room::rt60At(p, 1000.0, 48000.0);
            std::printf("    type %d%s: rings %.2f s, %.2f asked, %.2f by its filters\n", type, high ? ", high" : "", rt, p.decayS, want);
            CHECK(std::fabs(rt / p.decayS - 1.0) < 0.15);
        }
    std::vector<double> click(12000, 0.0);
    click[0] = 1.0;
    int at[2];
    for (int k = 0; k < 2; ++k)
    {
        Room r;
        Room::Params p;
        p.on = true; p.predelayMs = k ? 120.0 : 0.0;
        r.setParams(p, false);
        at[k] = firstHeard(added(r, click, click).first);
    }
    CHECK(at[1] - at[0] == 5760);
}

// (AE-10c): the duck, the width, off, a throw, and every change while it sounds; the chain's two echoes are the sum of each alone
TEST(Aether_reverb_ducks_throws_and_joins_without_a_click)
{
    configure48();
    const auto x = sung(220.0, 96000);
    Room::Params p;
    p.on = true; p.duckDb = 9.0;
    Room a, b, m, off;
    a.setParams(p, false); b.setParams(p, false);
    CHECK(std::fabs(db(rms(added(b, x, x, 1.0).first, 48000, 48000) / rms(added(a, x, x, 0.0).first, 48000, 48000)) + 9.0) < 0.01);
    p.width = 0.0;
    m.setParams(p, true);
    const auto mono = added(m, x, x);
    bool same = true;
    for (size_t i = 0; i < x.size(); ++i) same = same && mono.first[i] == mono.second[i];
    CHECK(same);
    p.on = false;
    off.setParams(p, true);
    CHECK(firstHeard(added(off, x, x).first) == -1);
    auto roughest = [&](bool change) {
        Room r;
        Room::Params q;
        q.on = true; q.send = 1.0;
        std::vector<double> all;
        for (int k = 0; k < 16; ++k)
        {
            if (change)
            {
                q.type = k == 3 ? Room::Hall : k == 4 ? Room::Small : Room::Plate; q.size = k == 5 ? 1.0 : 0.55; q.decayS = k == 6 ? 0.5 : 2.2; q.predelayMs = k == 7 ? 150.0 : 30.0;
                q.on = k != 9; q.width = k == 11 ? 0.0 : 1.0; q.highCutHz = k == 12 ? 2000.0 : 8000.0; q.high = k != 13; q.send = k == 14 ? 0.0 : 1.0;
            }
            r.setParams(q, true);
            const std::vector<double> part(sung(220.0, 12000));
            const auto y = added(r, part, part, 0.0).first;
            all.insert(all.end(), y.begin(), y.end());
        }
        return corner(all, 24000);
    };
    const double calm = roughest(false), changed = roughest(true);
    std::printf("    changed while it sounds: the sharpest corner %.2f times an undisturbed one's\n", changed / calm);
    CHECK(changed < 2.2 * calm);
    // the chain: Delay and Reverb hear the same thing, not each other
    std::vector<std::vector<double>> out;
    for (int how = 0; how < 4; ++how)
    {
        Aether c;
        Aether::Params q;
        q.harmony.on = true;
        q.delay.on = how & 1;
        q.reverb.on = how & 2;
        c.setParams(q);
        std::vector<double> y;
        for (int i = 0; i < 48000; ++i) { Sample l = x[(size_t)i], r = l; c.process(l, r); y.push_back(l); }
        out.push_back(y);
    }
    double apart = 0.0, much = 0.0;
    for (size_t i = 0; i < out[0].size(); ++i)
    {
        apart = std::max(apart, std::fabs(out[3][i] - out[1][i] - out[2][i] + out[0][i]));
        much = std::max(much, std::fabs(out[3][i] - out[0][i]));
    }
    CHECK(apart < 1e-12 && much > 0.01);
}

TEST(Aether_as_a_device)
{
    configure48();
    const DeviceType *t = DeviceRegistry::find("aether");
    CHECK(t != nullptr && t->kind == DeviceKind::Effect && t->label == "Aether");
    // parameters are only ever APPENDED: these places are a host's ids
    const char *order[] = {"mode", "gate.on", "gate.amount", "gate.threshold", "gate.range", "gate.attack", "gate.hold", "gate.release", "gate.lookahead"};
    CHECK(t->params.size() >= 34);
    for (int i = 0; i < 9; ++i) CHECK(t->params[(size_t)i].name == order[i]);
    const char *tune[] = {"tune.on", "tune.amount", "tune.key", "tune.scale", "tune.note1", "tune.note2", "tune.note3", "tune.note4", "tune.note5", "tune.note6",
                          "tune.note7", "tune.note8", "tune.note9", "tune.note10", "tune.note11", "tune.speed", "tune.humanize", "tune.vibrato", "tune.transpose",
                          "tune.fine", "tune.reference", "tune.range", "tune.formant", "tune.formantshift", "tune.tracking"};
    for (int i = 0; i < 25; ++i) CHECK(t->params[(size_t)(9 + i)].name == tune[i]);
    const char *deess[] = {"deess.on", "deess.amount", "deess.frequency", "deess.threshold", "deess.range", "deess.band", "deess.listen", "deess.lookahead"};
    CHECK(t->params.size() >= 42);
    for (int i = 0; i < 8; ++i) CHECK(t->params[(size_t)(34 + i)].name == deess[i]);
    const char *eq[] = {"eq.on", "eq.amount", "eq.lowcut", "eq.slope", "eq.body", "eq.bodygain", "eq.presence", "eq.presencegain", "eq.air", "eq.airgain", "eq.linear"};
    CHECK(t->params.size() >= 53);
    for (int i = 0; i < 11; ++i) CHECK(t->params[(size_t)(42 + i)].name == eq[i]);
    const char *comp[] = {"comp.on", "comp.amount", "comp.threshold", "comp.ratio", "comp.attack", "comp.release", "comp.knee", "comp.makeup", "comp.style", "comp.mix", "comp.lookahead"};
    CHECK(t->params.size() >= 64);
    for (int i = 0; i < 11; ++i) CHECK(t->params[(size_t)(53 + i)].name == comp[i]);
    const char *warm[] = {"warm.on", "warm.amount", "warm.type", "warm.drive", "warm.tone", "warm.mix", "warm.oversampling"};
    CHECK(t->params.size() >= 71);
    for (int i = 0; i < 7; ++i) CHECK(t->params[(size_t)(64 + i)].name == warm[i]);
    const char *chorus[] = {"chorus.on", "chorus.send", "chorus.voices", "chorus.rate", "chorus.depth", "chorus.delay", "chorus.width", "chorus.lowcut"};
    CHECK(t->params.size() >= 79);
    for (int i = 0; i < 8; ++i) CHECK(t->params[(size_t)(71 + i)].name == chorus[i]);
    const char *harmony[] = {"harmony.on", "harmony.send", "harmony.humanize", "harmony.timing", "harmony.formant", "harmony.formantshift", "harmony.lowcut", "harmony.width"};
    const char *of[] = {"on", "interval", "level", "pan", "detune"};
    CHECK(t->params.size() >= 127);
    for (int i = 0; i < 8; ++i) CHECK(t->params[(size_t)(79 + i)].name == harmony[i]);
    for (int i = 0; i < 40; ++i) CHECK(t->params[(size_t)(87 + i)].name == "harmony.v" + std::to_string(i / 5 + 1) + "." + of[i % 5]);
    CHECK(t->params[79].def == 0.0 && t->params[87].def == 1.0 && t->params[92].def == 1.0 && t->params[97].def == 0.0); // off; two voices ready
    const char *sends[] = {"delay.on", "delay.send", "delay.sync", "delay.note", "delay.time", "delay.feedback", "delay.pingpong", "delay.width", "delay.lowcut", "delay.highcut", "delay.duck",
                           "reverb.on", "reverb.send", "reverb.type", "reverb.size", "reverb.decay", "reverb.predelay", "reverb.lowcut", "reverb.highcut", "reverb.width", "reverb.duck", "reverb.quality"};
    CHECK(t->params.size() >= 149);
    for (int i = 0; i < 22; ++i) CHECK(t->params[(size_t)(127 + i)].name == sends[i]);
    CHECK(t->params[127].def == 0.0 && t->params[138].def == 0.0); // off: a song made before them is as it was
    {
        // the song's tempo reaches Delay: 1/4 at 150 a minute
        auto d = DeviceRegistry::create("aether");
        for (const char *off : {"gate.on", "tune.on", "deess.on", "eq.on", "comp.on", "warm.on", "chorus.on"}) d->setParam(off, 0.0);
        d->setParam("delay.on", 1.0);
        d->setParam("delay.note", 3.0);
        d->setTransport({0, 19200.0, 0.0});
        std::vector<Sample> l(24000, 0.0), r(24000, 0.0);
        l[0] = r[0] = 1.0;
        Sample *io[2] = {l.data(), r.data()};
        d->process(io, 2, 24000);
        CHECK(firstHeard(l) == 480 && firstHeard(l, 481) == 480 + 19200);
    }
    CHECK(t->readings.size() >= 9 && t->readings[7].name == "comp.level" && t->readings[8].name == "comp.reduction");
    CHECK(t->readings.size() >= 7 && t->readings[5].name == "deess.level" && t->readings[6].name == "deess.reduction");
    CHECK(t->readings.size() >= 5 && t->readings[2].name == "tune.pitch" && t->readings[3].name == "tune.target" && t->readings[4].name == "tune.confidence");
    CHECK(t->readings.size() >= 2 && t->readings[0].name == "gate.level" && t->readings[1].name == "gate.gain");
    auto run = [&](int block, bool full) {
        auto d = DeviceRegistry::create("aether");
        d->setParam("mode", full ? 1.0 : 0.0);
        d->setParam("gate.threshold", -30.0);
        d->setParam("gate.hold", 5.0);
        d->setParam("deess.threshold", -60.0); // low enough that it works on this signal
        d->setParam("eq.linear", full ? 1.0 : 0.0);
        d->setParam("comp.style", full ? 2.0 : 1.0); // both of the characters that are more than Venturi
        d->setParam("comp.threshold", -40.0);
        d->setParam("warm.type", full ? 1.0 : 0.0);
        d->setParam("chorus.voices", full ? 2.0 : 0.0);
        d->setParam("harmony.on", 1.0);
        d->setParam("harmony.v3.on", 1.0);
        d->setParam("delay.on", 1.0);
        d->setParam("delay.note", 0.0);
        d->setParam("reverb.on", 1.0);
        CHECK(d->latency() == (full ? 5760 : 480));
        std::vector<Sample> L(19200), R(19200);
        for (int i = 0; i < 19200; ++i)
        {
            L[(size_t)i] = 0.4 * std::sin(i * 0.05) * (i / 3200 % 2 ? 1.0 : 0.01);
            R[(size_t)i] = 0.2 * std::sin(i * 0.013) * (i / 3200 % 2 ? 1.0 : 0.01);
        }
        int at = 0, step = 0;
        while (at < 19200)
        {
            const int n = std::min(block > 0 ? block : 1 + (step * 53) % 257, 19200 - at);
            Sample *io[2] = {L.data() + at, R.data() + at};
            d->process(io, 2, n);
            at += n;
            ++step;
        }
        CHECK(d->reading(0) <= 0.0 && d->reading(1) <= 0.0);
        return std::make_pair(L, R);
    };
    for (bool full : {false, true})
    {
        const auto a = run(128, full), b = run(77, full), c = run(0, full);
        bool same = true;
        for (size_t i = 0; i < 19200; ++i) same = same && a.first[i] == b.first[i] && a.first[i] == c.first[i] && a.second[i] == b.second[i];
        CHECK(same);
    }
}
