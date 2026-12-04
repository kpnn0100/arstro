/*
 *  Arstro DSP — expression in the instruments (REQ-inst-expr-1, REQ-synth2-7, REQ-synth2-8): the pitch wheel, the mod
 *  wheel (the Basic Synth's vibrato), a mono / legato mode with constant-time glide; the Sampler's bend.
 *
 *  Judged by the pitch they make, measured from zero crossings — a bend's interval, a vibrato's swing, a glide's
 *  midpoint — by what legato keeps (no new attack), and by the render being the same however time is chopped.
 */
#include "MiniTest.h"
#include "synth_dsp.h"
#include "../dsp/AnalogSynth.h"
#include <atomic>
#include <cmath>
#include <vector>

using namespace arstro;

extern std::atomic<long> gAllocs; // instrumentTests.cpp's counting allocator
extern std::atomic<bool> gCounting;

namespace
{
    constexpr double kFs = 48000.0;
    void configure()
    {
        AudioConfig::instance().setSampleRate(48000);
        AudioConfig::instance().setBufferSize(128);
        AudioConfig::instance().setChannelCount(2);
    }
    /** A pure sine voice: one oscillator, the filter open, no envelope to speak of. */
    BasicSynth::Params sineParams()
    {
        BasicSynth::Params p;
        p.osc1 = BasicSynth::Osc{BasicSynth::Sine, 0, 0.0, 0.0, 0.8, 1, 0.0, 0.0};
        p.osc2.level = 0.0;
        p.noise = 0.0;
        p.cutoff = 20000.0;
        p.keytrack = 0.0;
        p.envAmount = 0.0;
        p.ampEnv = {0.0, 0.0, 1.0, 5.0};
        p.volumeDb = 0.0;
        p.velocity = 0.0;
        return p;
    }
    /** Render `frames` of instrument `s` in blocks of `block`, left channel kept. */
    template <class I> std::vector<Sample> render(I &s, int frames, int block)
    {
        std::vector<Sample> out((size_t)frames, 0.0), r((size_t)frames, 0.0);
        for (int pos = 0; pos < frames; pos += block)
        {
            const int n = std::min(block, frames - pos);
            Sample *io[2] = {out.data() + pos, r.data() + pos};
            s.render(io, 2, n);
        }
        return out;
    }
    /** The frequency over [a, b): positive-going zero crossings, interpolated, first to last. */
    double hz(const std::vector<Sample> &x, size_t a, size_t b)
    {
        double first = -1, last = -1;
        int n = 0;
        for (size_t i = a + 1; i < b && i < x.size(); ++i)
            if (x[i - 1] < 0.0 && x[i] >= 0.0)
            {
                const double t = (double)(i - 1) + x[i - 1] / (x[i - 1] - x[i]);
                if (first < 0) first = t;
                else ++n;
                last = t;
            }
        return n > 0 ? n * kFs / (last - first) : 0.0;
    }
    double rms(const std::vector<Sample> &x, size_t a, size_t b)
    {
        double s = 0;
        for (size_t i = a; i < b; ++i) s += x[i] * x[i];
        return std::sqrt(s / (double)(b - a));
    }
}

TEST(Expression_reaches_the_instruments_through_the_registry)
{
    configure();
    // the Device seam forwards the bend to Pulsar's voice: its sub alone, a sine an octave under A5 (440 Hz), bent a
    // whole step (its default range) — and Drum Factory, a drawn drum, takes a bend and the wheel unharmed
    auto run = [](double bend) {
        auto p = DeviceRegistry::create("pulsar");
        for (const char *k : {"osc1.level", "osc2.level", "sub.noise", "voice.drift", "lfo.pitch", "vibrato.depth", "penv.amount"})
            if (p->type().paramIndex(k) >= 0) p->setParam(k, 0.0);
        p->setParam("sub.level", 1.0);
        p->setParam("sub.wave", 0.0);                   // sine
        p->setParam("filter.cutoff", 20000.0);
        p->setParam("filter.env", 0.0);
        p->noteOn(81, 100);
        p->pitchBend(bend);
        std::vector<Sample> l(19200, 0.0), r(19200, 0.0);
        Sample *io[2] = {l.data(), r.data()};
        for (int i = 0; i < 19200; i += 128)
        {
            Sample *o[2] = {io[0] + i, io[1] + i};
            p->process(o, 2, 128);
        }
        return hz(l, 4800, 19200);
    };
    CHECK_NEAR(run(0.0), 440.0, 1.0);
    CHECK_NEAR(run(1.0), 440.0 * std::pow(2.0, 2.0 / 12.0), 1.0);
    // (Drum Factory taking a bend and the wheel unharmed: drumfactory/tests/drumFactoryTests.cpp)
}

