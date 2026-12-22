/*
 *  The catalog — every instrument and effect Solaris offers (REQ-device-14 amended, Solaris R-UI-30): each device of it
 *  built, every parameter at both ends rendering finite, nothing allocated once warm, its groups titled. Moved
 *  2026-12-04 from the DSP library's unittest/deviceTests.cpp with the instruments themselves.
 *
 *  Two kinds of test. The registry's own invariants (names unique, defaults in range, every
 *  write clamped) and a ROBUSTNESS SWEEP: every parameter of every device driven to its minimum
 *  and its maximum while it renders, asserting every sample stays finite — the test that catches
 *  the corner of a range nobody listened to. Then the adapters, each judged on rendered audio: a
 *  parameter written by NAME must do what the module's own setter does.
 *  The registry offers Pulsar and Drum Factory only (REQ-device-14, 2026-12-03); the effects are Pulsar's parts,
 *  tested through it (pulsarTests.cpp) and as modules (fxTests.cpp). */
#include "MiniTest.h"
#include "synth_dsp.h"
#include "pulsar/device/PulsarDevice.h"
#include "pulsar/dsp/AnalogSynth.h"
#include <atomic>
#include <cmath>
#include <set>
#include <vector>

using namespace arstro;

extern std::atomic<long> gAllocs;     // the counting allocator in instrumentTests.cpp
extern std::atomic<bool> gCounting;

namespace
{
    void configure()
    {
        AudioConfig::instance().setSampleRate(48000);
        AudioConfig::instance().setBufferSize(128);
        AudioConfig::instance().setChannelCount(2);
    }

    struct Stereo
    {
        std::vector<Sample> L, R;
        Stereo(int n) : L(n, 0.0), R(n, 0.0) {}
    };

    // Render `frames` through a device: an instrument from silence (a note held), an effect over
    // a 220 Hz sine at amplitude `amp`. Returns whether every sample was finite.
    bool renderFinite(Device &d, int frames, double amp = 0.5)
    {
        Stereo s(128);
        bool finite = true;
        for (int pos = 0; pos < frames; pos += 128)
        {
            for (int i = 0; i < 128; ++i)
            {
                const double x = d.isInstrument() ? 0.0 : amp * std::sin(2 * M_PI * 220.0 * (pos + i) / 48000.0);
                s.L[i] = s.R[i] = x;
            }
            Sample *io[2] = {s.L.data(), s.R.data()};
            d.process(io, 2, 128);
            for (int i = 0; i < 128; ++i) finite = finite && std::isfinite(s.L[i]) && std::isfinite(s.R[i]);
        }
        return finite;
    }

}

TEST(DeviceRegistry_offers_pulsar_drum_factory_and_true_position)
{
    configure();
    // REQ-device-14: the user's word (2026-12-03) — every other instrument and effect removed, Pulsar's parts kept inside it
    std::vector<std::string> names;
    for (const auto &t : DeviceRegistry::types()) names.push_back(t.name);
    // AMENDED (REQ-trueposition-6, 2026-12-04): and True Position, the one effect
    // … and Prism, and Entangle (2026-12-04): the list is ARSTRO_INSTRUMENTS, in its order
    CHECK((names == std::vector<std::string>{"pulsar", "drumfactory", "grand", "trueposition", "prism", "entangle", "venturi", "aether"}));
    for (const auto &t : DeviceRegistry::types()) CHECK(t.kind == (t.name == "pulsar" || t.name == "drumfactory" || t.name == "grand" ? DeviceKind::Instrument : DeviceKind::Effect));
    for (const char *gone : {"synth", "drums", "piano", "808", "sampler", "analog", "wavetable", "eq", "reverb", "compressor", "limiter", "filter"})
    {
        CHECK(DeviceRegistry::find(gone) == nullptr);
        CHECK(DeviceRegistry::create(gone) == nullptr);
    }
    for (const auto &t : DeviceRegistry::types())
    {
        CHECK(!t.label.empty() && !t.summary.empty() && !t.params.empty());
        std::set<std::string> pn;
        for (const auto &p : t.params)
        {
            pn.insert(p.name);
            CHECK(p.min <= p.def && p.def <= p.max);
            CHECK(!p.label.empty());
            if (p.isChoice()) CHECK(p.max == (double)p.choices.size() - 1);
        }
        CHECK(pn.size() == t.params.size()); // no two parameters share a name
        CHECK(t.paramIndex("no.such") == -1);
        CHECK(t.noteNames.empty() && t.notePrefixes.empty()); // no kit is offered: a key is a pitch
    }
}

TEST(DeviceRegistry_titles_every_instruments_parameter_groups)
{
    // REQ-device-10: a group is the prefix before a parameter's dot ("" for none); every group an instrument
    // has is titled, so a panel can draw it as a section named for a person
    for (const auto &t : DeviceRegistry::types())
    {
        if (t.kind != DeviceKind::Instrument) continue;
        for (const auto &p : t.params)
        {
            const auto dot = p.name.find('.');
            const std::string g = dot == std::string::npos ? std::string() : p.name.substr(0, dot);
            bool titled = false;
            for (const auto &gl : t.groupLabels) titled |= gl.first == g && !gl.second.empty();
            CHECK(titled);
        }
    }
}


TEST(Device_writes_are_clamped_rounded_and_named)
{
    configure();
    auto d = DeviceRegistry::create("pulsar");
    const int cutoff = d->type().paramIndex("filter.cutoff");
    const int wave = d->type().paramIndex("osc1.wave");
    const int oct = d->type().paramIndex("osc1.octave");
    CHECK(cutoff >= 0 && wave >= 0 && oct >= 0);
    const ParamSpec &cs = d->type().params[(size_t)cutoff], &ws = d->type().params[(size_t)wave];
    CHECK(d->param(cutoff) == cs.def);                  // the instrument's own default
    CHECK(d->setParam(cutoff, 1e9));
    CHECK(d->param(cutoff) == cs.max);                  // clamped to the spec
    CHECK(d->setParam("filter.cutoff", std::nan("")));
    CHECK(d->param(cutoff) == cs.def);                  // non-finite → the default
    CHECK(d->setParam(wave, ws.max - 0.4));
    CHECK(d->param(wave) == ws.max);                    // a choice rounds to an index
    CHECK(d->setParam(wave, -4));
    CHECK(d->param(wave) == 0.0);
    CHECK(d->setParam(oct, 1.4));
    CHECK(d->param(oct) == 1.0);                        // an integer rounds
    CHECK(!d->setParam("osc1.wav", 1.0));               // an unknown name changes nothing
    CHECK(!d->setParam(999999, 1.0));
    CHECK(d->param(999999) == 0.0);
    CHECK(d->paramCount() == (int)d->type().params.size());
    CHECK(d->isInstrument());
}

TEST(Device_every_parameter_at_both_ends_renders_finite)
{
    configure();
    for (const auto &t : DeviceRegistry::types())
    {
        for (int i = 0; i < (int)t.params.size(); ++i)
            for (double v : {t.params[i].min, t.params[i].max})
            {
                auto d = DeviceRegistry::create(t.name);
                d->setParam(i, v);
                d->noteOn(36, 127);
                d->noteOn(60, 127);
                const bool ok = renderFinite(*d, 4800);
                if (!ok) printf("    non-finite: %s.%s = %g\n", t.name.c_str(), t.params[i].name.c_str(), v);
                CHECK(ok);
            }
    }
}

TEST(Device_instruments_sound_and_stop)
{
    configure();
    for (const char *name : {"pulsar", "drumfactory", "grand"})
    {
        auto d = DeviceRegistry::create(name);
        d->noteOn(36, 120);
        CHECK(d->activeVoices() > 0);
        Stereo s(48000);
        Sample *io[2] = {s.L.data(), s.R.data()};
        d->process(io, 2, 24000);
        double peak = 0;
        for (int i = 0; i < 24000; ++i) peak = std::max(peak, (double)std::fabs(s.L[i]));
        CHECK(peak > 0.05);
        d->noteOff(36);
        d->allNotesOff();
        Sample *rest[2] = {s.L.data() + 24000, s.R.data() + 24000};
        for (int k = 0; k < 40 && d->activeVoices(); ++k) d->process(rest, 2, 24000);
        CHECK(d->activeVoices() == 0);
        d->noteOn(38, 100);
        d->reset();
        CHECK(d->activeVoices() == 0);
    }
}

TEST(Device_no_choice_is_named_a_number)
{
    // `set dv.x=2` is the choice NAMED 2 if there is one, else the third: a face sends the place, so a choice named by a
    // bare number would be another one than was clicked (Aether's chorus.voices "2", "4", "6", 2026-12-22)
    for (const auto &t : DeviceRegistry::types())
        for (const auto &p : t.params)
            for (const auto &c : p.choices)
            {
                char *end = nullptr;
                const double v = std::strtod(c.c_str(), &end);
                const bool number = !c.empty() && end && *end == 0 && v >= 0.0; // "-1" is no place in a list
                if (number) std::printf("    %s %s: \"%s\"\n", t.name.c_str(), p.name.c_str(), c.c_str());
                CHECK(!number);
            }
}

TEST(Device_process_does_not_allocate_once_warm)
{
    configure();
    // Solaris runs every device on its audio thread, which must not allocate (R-PLAY-2): after one
    // warm block (the engine warms every device at build), process() and notes allocate nothing.
    for (const auto &t : DeviceRegistry::types())
    {
        auto d = DeviceRegistry::create(t.name);
        std::vector<Sample> L(128, 0.0), R(128, 0.0);
        Sample *io[2] = {L.data(), R.data()};
        d->process(io, 2, 128);
        gAllocs = 0;
        gCounting = true;
        d->noteOn(36, 120);
        d->noteOn(60, 100);
        for (int k = 0; k < 8; ++k)
        {
            for (int i = 0; i < 128; ++i) L[i] = R[i] = 0.3 * std::sin(0.05 * (k * 128 + i));
            d->process(io, 2, 128);
        }
        d->noteOff(60);
        gCounting = false;
        if (gAllocs.load() != 0) printf("    %s allocated %ld times on the audio path\n", t.name.c_str(), gAllocs.load());
        CHECK(gAllocs.load() == 0);
    }
}

TEST(Device_reports_its_latency)
{
    configure();
    // REQ-device-8: a device says how many samples its output lags its input — Pulsar its voice's half-band decimator
    // (REQ-analog-1), Drum Factory none — so a host can compensate every other path
    CHECK(DeviceRegistry::create("pulsar")->latency() == AnalogSynth::kLatency);
    CHECK(DeviceRegistry::create("drumfactory")->latency() == 0);
}

