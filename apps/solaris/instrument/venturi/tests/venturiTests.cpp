// Venturi: a compressor (REQ-venturi-1…7) — dsp/README.md ## Math, (V1)–(V8).
#include "MiniTest.h"
#include "synth_dsp.h"
#include "device/Device.h"
#include "../dsp/Venturi.h"
#include <atomic>
#include <cmath>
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
    double db(double a) { return 20.0 * std::log10(std::fabs(a)); }
    Venturi::Params hard() // no knee, no makeup: the curve plain
    {
        Venturi::Params p;
        p.kneeDb = 0.0;
        p.autoMakeup = false;
        return p;
    }
    /** `n` frames of a constant `level` in both channels; the last frame out. */
    double hold(Venturi &v, double level, int n, double key = 0.0)
    {
        Sample l = 0, r = 0;
        for (int i = 0; i < n; ++i) { l = level; r = level; v.process(l, r, key); }
        return l;
    }
}

// REQ-venturi-3 (V3): the static curve — unity below, T + (x − T)/R above, the knee a quadratic meeting both lines smoothly
TEST(Venturi_curve_is_the_soft_knee)
{
    Venturi::Params p;
    p.thresholdDb = -20.0; p.ratio = 4.0; p.kneeDb = 10.0;
    CHECK(Venturi::curveDb(p, -40.0) == -40.0);
    CHECK(std::fabs(Venturi::curveDb(p, 0.0) - (-20.0 + 20.0 / 4.0)) < 1e-12);
    // continuous and smooth at both ends of the knee
    for (double e : {-25.0, -15.0})
    {
        const double a = Venturi::curveDb(p, e - 1e-6), b = Venturi::curveDb(p, e + 1e-6);
        const double sa = (Venturi::curveDb(p, e - 1e-4) - Venturi::curveDb(p, e - 2e-4)) / 1e-4;
        const double sb = (Venturi::curveDb(p, e + 2e-4) - Venturi::curveDb(p, e + 1e-4)) / 1e-4;
        CHECK(std::fabs(a - b) < 1e-5 && std::fabs(sa - sb) < 1e-3);
    }
    // in the knee's middle (x = T): half way to the full reduction's slope — W/8 · (1/R − 1) below the line
    CHECK(std::fabs(Venturi::curveDb(p, -20.0) - (-20.0 + 10.0 / 8.0 * (0.25 - 1.0))) < 1e-12);
}

// REQ-venturi-1: under the threshold nothing changes; over it, the steady gain is the curve's
TEST(Venturi_steady_gain_is_the_curve)
{
    configure48();
    Venturi v;
    v.setParams(hard());
    CHECK(std::fabs(hold(v, 0.05, 4800) - 0.05) < 1e-12); // −26 dB: under −18
    const double out = hold(v, 0.5, 48000);                // −6 dB in → −18 + 12/4 = −15 dB
    CHECK(std::fabs(db(out) - (-18.0 + (db(0.5) + 18.0) / 4.0)) < 0.01);
    CHECK(std::fabs(v.reductionDb() - (db(out) - db(0.5))) < 0.01);
    CHECK(std::fabs(v.levelDb() - db(0.5)) < 1e-9);
}

// REQ-venturi-2 (V4): attack — after the attack time the gain has closed 1 − e⁻¹ of the way; release likewise opening
TEST(Venturi_attack_and_release_are_one_pole)
{
    configure48();
    Venturi v;
    Venturi::Params p = hard();
    p.attackMs = 20.0; p.releaseMs = 200.0;
    v.setParams(p);
    const double target = Venturi::curveDb(p, db(0.5)) - db(0.5);
    hold(v, 0.5, 960); // 20 ms
    CHECK(std::fabs(v.reductionDb() / target - (1.0 - std::exp(-1.0))) < 0.01);
    hold(v, 0.5, 48000);
    hold(v, 0.01, 9600); // 200 ms under the threshold: 1/e of the reduction left
    CHECK(std::fabs(v.reductionDb() / target - std::exp(-1.0)) < 0.01);
}

// REQ-venturi-4 (V1): the side chain — the key's level drives the gain; the input's own does not
TEST(Venturi_side_chain_listens_to_the_key)
{
    configure48();
    Venturi v;
    Venturi::Params p = hard();
    p.sidechain = true; p.scHighPassHz = 20.0;
    v.setParams(p);
    // a quiet input (−26 dB, under the threshold) and a loud 1 kHz key: the input is turned down
    Sample l = 0, r = 0;
    for (int i = 0; i < 48000; ++i) { l = r = 0.05; v.process(l, r, std::fabs(0.9 * std::sin(2 * M_PI * 1000 * i / 48000.0))); }
    CHECK(db(l) < db(0.05) - 6.0);
    // side chain off: the same key changes nothing
    Venturi w;
    w.setParams(hard());
    CHECK(std::fabs(hold(w, 0.05, 4800, 0.9) - 0.05) < 1e-12);
    // the high-pass: a 40 Hz key under a 400 Hz high-pass barely reaches the detector
    Venturi h;
    p.scHighPassHz = 400.0;
    h.setParams(p);
    for (int i = 0; i < 48000; ++i) { l = r = 0.05; h.process(l, r, std::fabs(0.9 * std::sin(2 * M_PI * 40 * i / 48000.0))); }
    CHECK(db(l) > db(0.05) - 1.0);
}

// REQ-venturi-5 (V2): RMS reads a sine at its peak (× √2), so the two detectors agree on a steady sine
TEST(Venturi_rms_reads_a_sine_at_its_peak)
{
    configure48();
    Venturi v;
    Venturi::Params p = hard();
    p.rms = true;
    v.setParams(p);
    Sample l = 0, r = 0;
    for (int i = 0; i < 48000; ++i) { l = r = 0.5 * std::sin(2 * M_PI * 500 * i / 48000.0); v.process(l, r, 0.0); }
    CHECK(std::fabs(v.levelDb() - db(0.5)) < 0.3);
}

// REQ-venturi-1 (V6)(V7): auto makeup is half the curve's full-scale reduction; makeup adds; mix 0 is the input to the bit
TEST(Venturi_makeup_and_mix)
{
    configure48();
    Venturi::Params p = hard();
    CHECK(std::fabs(Venturi::autoMakeupDb(p) - 0.5 * (18.0 - 18.0 / 4.0)) < 1e-12);
    Venturi a;
    p.autoMakeup = true; p.makeupDb = 2.0;
    a.setParams(p);
    CHECK(std::fabs(db(hold(a, 0.05, 4800)) - (db(0.05) + 2.0 + Venturi::autoMakeupDb(p))) < 1e-9);
    Venturi m;
    p.mix = 0.0;
    m.setParams(p);
    for (int i = 0; i < 4800; ++i)
    {
        const double x = 0.8 * std::sin(i * 0.07);
        Sample l = x, r = -x;
        m.process(l, r, 0.0);
        CHECK(l == x && r == -x);
    }
}

TEST(Venturi_does_not_allocate_and_plays_finite)
{
    configure48();
    Venturi v;
    hold(v, 0.1, 1);
    gAllocs = 0;
    gCounting = true;
    bool finite = true;
    for (int i = 0; i < 48000; ++i)
    {
        if (i % 4800 == 0)
        {
            Venturi::Params p = v.params();
            p.ratio = 1.0 + (i / 4800 % 5) * 4.0;
            p.attackMs = (i / 4800 % 2) ? 0.05 : 50.0;
            p.rms = i / 4800 % 3 == 0;
            p.sidechain = i / 4800 % 4 == 0;
            v.setParams(p);
        }
        Sample a = 0.9 * std::sin(i * 0.05), b = a;
        v.process(a, b, std::fabs(std::sin(i * 0.01)));
        finite = finite && std::isfinite(a) && std::isfinite(b) && std::fabs(a) < 20.0;
    }
    gCounting = false;
    CHECK(finite && gAllocs.load() == 0);
}

// REQ-venturi-6: the device — eleven parameters, a key input, its readings; the same samples however a host cuts time
TEST(Venturi_as_a_device)
{
    configure48();
    const DeviceType *t = DeviceRegistry::find("venturi");
    CHECK(t != nullptr && t->kind == DeviceKind::Effect && t->params.size() == 11 && t->label == "Venturi" && t->takesKey);
    CHECK(t->readings.size() == 2 && t->readings[0].name == "reduction" && t->readings[1].name == "level");
    auto run = [&](int block, bool keyed) {
        auto d = DeviceRegistry::create("venturi");
        d->setParam("threshold", -30.0);
        d->setParam("ratio", 8.0);
        d->setParam("sidechain", keyed ? 1.0 : 0.0);
        std::vector<Sample> L(19200), R(19200), K(19200);
        for (int i = 0; i < 19200; ++i)
        {
            L[(size_t)i] = 0.4 * std::sin(i * 0.05) * (i < 9600 ? 1.0 : 0.1);
            R[(size_t)i] = 0.2 * std::sin(i * 0.013);
            K[(size_t)i] = 0.8 * std::sin(i * 0.11) * (i > 4800);
        }
        int at = 0, step = 0;
        while (at < 19200)
        {
            const int n = std::min(block > 0 ? block : 1 + (step * 53) % 257, 19200 - at);
            Sample *io[2] = {L.data() + at, R.data() + at};
            const Sample *key[2] = {K.data() + at, K.data() + at};
            d->setKey(key, 2);
            d->process(io, 2, n);
            at += n;
            ++step;
        }
        CHECK(d->reading(0) <= 0.0 && d->reading(1) <= 0.0);
        return std::make_pair(L, R);
    };
    const auto a = run(128, true), b = run(0, true), c = run(1, true), o = run(128, false);
    bool differs = false;
    for (size_t i = 0; i < 19200; ++i)
    {
        CHECK(a.first[i] == b.first[i] && a.first[i] == c.first[i] && a.second[i] == c.second[i]);
        differs = differs || a.first[i] != o.first[i];
    }
    CHECK(differs); // the key mattered
}
