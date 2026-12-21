// Aether: the vocal chain (REQ-aether-…) — dsp/README.md ## Math. Built so far: (AE-0) the chain and its modes, (AE-1) the gate.
#include "MiniTest.h"
#include "synth_dsp.h"
#include "device/Device.h"
#include "../dsp/Aether.h"
#include <atomic>
#include <cmath>
#include <vector>

extern std::atomic<long> gAllocs; // the counting allocator in instrument/tests/TestMain.cpp
extern std::atomic<bool> gCounting;

using namespace arstro;
using aether::Gate;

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
    a.setParams(p);
    bool exact = true;
    for (int i = 0; i < 4800; ++i)
    {
        const Sample x = 0.001 * std::sin(i * 0.05), y = 0.3 * std::sin(i * 0.02);
        Sample l = x, r = y;
        a.process(l, r);
        exact = exact && l == x && r == y;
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
            a.setParams(p);
        }
        Sample l = 0.9 * std::sin(i * 0.05) * (i / 2400 % 2), r = l;
        a.process(l, r);
        finite = finite && std::isfinite(l) && std::isfinite(r) && std::fabs(l) < 2.0;
    }
    gCounting = false;
    CHECK(finite && gAllocs.load() == 0);
}

// REQ-aether-9 (AE-0b): Realtime is not late; Full is late by the budget — exactly, whatever the gate's look-ahead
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
            p.full = false;
            a.setParams(p);
            CHECK(a.latency() == 0);
            p.full = true;
            a.setParams(p);
            CHECK(a.latency() == 2304 && Aether::latencyMs(true) == 48.0 && Aether::latencyMs(false) == 0.0);
            int at = -1;
            for (int i = 0; i < 4800; ++i)
            {
                Sample l = i == 0 ? 0.5 : 0.0, r = l;
                a.process(l, r);
                if (at < 0 && std::fabs(l) > 0.05) at = i;
            }
            CHECK(at == 2304);
        }
}

// REQ-aether-1, -7: the device — the mode and the gate's eight; its readings; its latency; the same samples however a host cuts time
TEST(Aether_as_a_device)
{
    configure48();
    const DeviceType *t = DeviceRegistry::find("aether");
    CHECK(t != nullptr && t->kind == DeviceKind::Effect && t->label == "Aether");
    // parameters are only ever APPENDED: these places are a host's ids
    const char *order[] = {"mode", "gate.on", "gate.amount", "gate.threshold", "gate.range", "gate.attack", "gate.hold", "gate.release", "gate.lookahead"};
    CHECK(t->params.size() >= 9);
    for (int i = 0; i < 9; ++i) CHECK(t->params[(size_t)i].name == order[i]);
    CHECK(t->readings.size() >= 2 && t->readings[0].name == "gate.level" && t->readings[1].name == "gate.gain");
    auto run = [&](int block, bool full) {
        auto d = DeviceRegistry::create("aether");
        d->setParam("mode", full ? 1.0 : 0.0);
        d->setParam("gate.threshold", -30.0);
        d->setParam("gate.hold", 5.0);
        CHECK(d->latency() == (full ? 2304 : 0));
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
