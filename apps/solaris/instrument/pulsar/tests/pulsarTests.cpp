// Pulsar: the analog synth's voice through its own rack (REQ-pulsar-1…3) — src/instrument/README.md ## Pulsar.
#include "MiniTest.h"
#include "synth_dsp.h"
#include "../dsp/AnalogSynth.h"
#include "../device/PulsarDevice.h"
#include "functional/MonotoneCurve.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

extern std::atomic<long> gAllocs; // the counting allocator in instrumentTests.cpp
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
    const char *kSlots[] = {"dist", "vowel", "comp", "pump", "chorus", "delay", "reverb", "tone", "crush", "fxfilter", "phaser", "flanger", "width"};

    /** Two notes for a second, released at half a second; `block` 0 = uneven pieces. A transport when `beat`. */
    std::vector<Sample> play(Device &d, int frames = 48000, int block = 128, bool beat = false)
    {
        std::vector<Sample> l((size_t)frames, 0.0), r((size_t)frames, 0.0);
        int at = 0, step = 0;
        while (at < frames)
        {
            if (at == 0) { d.noteOn(45, 110); d.noteOn(57, 100); }
            int n = std::min(block > 0 ? block : 1 + (step * 53) % 301, frames - at);
            if (at < frames / 2 && at + n > frames / 2) n = frames / 2 - at;
            if (beat) d.setTransport({at, 24000.0, 0.0});
            Sample *o[2] = {l.data() + at, r.data() + at};
            d.process(o, 2, n);
            at += n; ++step;
            if (at == frames / 2) { d.noteOff(45); d.noteOff(57); }
        }
        l.insert(l.end(), r.begin(), r.end()); // both channels, one after the other
        return l;
    }
    double rms(const std::vector<Sample> &y, size_t from, size_t n)
    {
        double e = 0;
        for (size_t i = 0; i < n; ++i) e += y[from + i] * y[from + i];
        return std::sqrt(e / (double)n);
    }
    double distance(const std::vector<Sample> &a, const std::vector<Sample> &b)
    {
        double e = 0;
        for (size_t i = 0; i < a.size(); ++i) e += (a[i] - b[i]) * (a[i] - b[i]);
        return std::sqrt(e / (double)a.size());
    }
}

// REQ-pulsar-1: Pulsar's first parameters ARE the analog synth's — name, range, default, order — then a switch and
// controls per slot, every slot off. So a patch written for the analog synth is a Pulsar patch.
TEST(Pulsar_carries_the_analog_synths_parameters_then_its_rack)
{
    configure48();
    const DeviceType *p = DeviceRegistry::find("pulsar"), *a = &instrument::analogPart();
    CHECK(p && a && p->kind == DeviceKind::Instrument);
    CHECK(p->params.size() > a->params.size());
    for (size_t i = 0; i < a->params.size(); ++i)
    {
        CHECK(p->params[i].name == a->params[i].name);
        CHECK(p->params[i].min == a->params[i].min && p->params[i].max == a->params[i].max && p->params[i].def == a->params[i].def);
        CHECK(p->params[i].choices == a->params[i].choices);
    }
    for (const char *slot : kSlots)
    {
        const int on = p->paramIndex(std::string(slot) + ".on");
        CHECK(on >= (int)a->params.size());
        CHECK(p->params[(size_t)on].isChoice() && p->params[(size_t)on].def == 0.0);
        bool titled = false;
        for (const auto &g : p->groupLabels) titled |= g.first == slot && !g.second.empty();
        CHECK(titled);
    }
    // a rack control is its effect's own parameter: the registry's range, not a second description
    const DeviceType *reverb = DeviceRegistry::part("reverb");
    const ParamSpec &mine = p->params[(size_t)p->paramIndex("reverb.size")], &its = reverb->params[(size_t)reverb->paramIndex("size")];
    CHECK(mine.min == its.min && mine.max == its.max && mine.unit == its.unit);
    // the instruments are listed together: Pulsar next to the synth whose voice it is
    const auto &all = DeviceRegistry::types();
    for (size_t i = 0; i + 1 < all.size(); ++i)
        if (all[i].name == "analog") CHECK(all[i + 1].name == "pulsar");
}

// REQ-pulsar-2: with every slot off Pulsar IS the analog synth, to the bit — with and without a transport.
TEST(Pulsar_with_its_rack_off_is_the_analog_synth_bit_for_bit)
{
    configure48();
    for (int beat = 0; beat < 2; ++beat)
    {
        const DeviceType *at = &instrument::analogPart();
        auto a = at->create(*at), p = DeviceRegistry::create("pulsar");
        for (Device *d : {a.get(), p.get()})
        {
            d->setParam("osc1.unison", 7); d->setParam("osc2.level", 0.6); d->setParam("filter.cutoff", 1500);
            d->setParam("filter.env", 3); d->setParam("lfo.cutoff", 1.5); d->setParam("lfo.sync", 6); d->setParam("sub.level", 0.4);
        }
        const auto ya = play(*a, 48000, 128, beat), yp = play(*p, 48000, 128, beat);
        size_t differ = 0;
        for (size_t i = 0; i < ya.size(); ++i) differ += ya[i] != yp[i];
        CHECK(differ == 0);
        CHECK(rms(yp, 4800, 9600) > 0.01);
        CHECK(p->latency() == a->latency());
    }
}

// REQ-pulsar-2: each slot, switched on alone, changes the sound; off again (its tail forgotten) the voice is back.
TEST(Pulsar_each_slot_changes_the_sound_and_off_is_clean)
{
    configure48();
    auto base = DeviceRegistry::create("pulsar");
    const auto dry = play(*base);
    for (const char *slot : kSlots)
    {
        auto d = DeviceRegistry::create("pulsar");
        const std::string s = slot;
        CHECK(d->setParam(s + ".on", 1));
        if (s == "tone") { d->setParam("tone.low", 9); d->setParam("tone.high", -9); }
        if (s == "width") { d->setParam("osc1.unison", 7); d->setParam("width.width", 0); } // a wide sound made mono: one voice has no width to change
        const auto wet = play(*d, 48000, 128, true);
        bool finite = true;
        for (Sample x : wet) finite &= std::isfinite(x);
        CHECK(finite);
        const double moved = distance(wet, dry) / rms(dry, 0, dry.size());
        std::printf("    %-6s on: the sound moves by %.3f of its level\n", slot, moved);
        CHECK(moved > 0.02);
        // switched off, and after a reset: the dry voice again, exactly
        d->setParam(s + ".on", 0);
        if (s == "width") d->setParam("osc1.unison", 1);
        d->reset();
        const auto again = play(*d, 48000, 128, true);
        auto ref = DeviceRegistry::create("pulsar");
        const auto dryBeat = play(*ref, 48000, 128, true);
        size_t differ = 0;
        for (size_t i = 0; i < again.size(); ++i) differ += again[i] != dryBeat[i];
        CHECK(differ == 0);
    }
    // the space rings after the keys are up: the reverb's tail is there where the dry voice has died
    auto wet = DeviceRegistry::create("pulsar");
    for (Device *d : {base.get(), wet.get()}) { d->reset(); d->setParam("amp.release", 20); }
    wet->setParam("reverb.on", 1); wet->setParam("reverb.mix", 0.5);
    const auto a = play(*base, 96000), b = play(*wet, 96000);
    std::printf("    a second after the release: dry %.6f rms, with the reverb %.6f\n", rms(a, 86000, 9000), rms(b, 86000, 9000));
    CHECK(rms(a, 86000, 9000) < 1e-5);
    CHECK(rms(b, 86000, 9000) > 1e-4);
    // the pump follows the song: at a quarter note, depth 1, the level just after a beat is far under the level before it
    auto pump = DeviceRegistry::create("pulsar");
    pump->setParam("pump.on", 1); pump->setParam("pump.depth", 1); pump->setParam("amp.sustain", 1); pump->setParam("voice.drift", 0);
    std::vector<Sample> l(48000, 0.0), r(48000, 0.0);
    pump->noteOn(57, 120);
    for (int at = 0; at < 48000; at += 128)
    {
        pump->setTransport({at, 24000.0, 0.0});
        Sample *o[2] = {l.data() + at, r.data() + at};
        pump->process(o, 2, std::min(128, 48000 - at));
    }
    const double ducked = rms(l, 24100, 900), open = rms(l, 22500, 900);
    std::printf("    the pump: %.4f rms just after the beat, %.4f before it\n", ducked, open);
    CHECK(ducked < 0.5 * open);
}

// REQ-pulsar-3: the same notes give the same samples however a host cuts time — the whole rack on.
TEST(Pulsar_renders_the_same_however_chopped_and_does_not_allocate)
{
    configure48();
    auto make = [] {
        auto d = DeviceRegistry::create("pulsar");
        for (const char *slot : kSlots) d->setParam(std::string(slot) + ".on", 1);
        d->setParam("osc1.unison", 7); d->setParam("filter.cutoff", 2400); d->setParam("lfo.sync", 6); d->setParam("lfo.cutoff", 1);
        return d;
    };
    auto d1 = make(), d2 = make(), d3 = make();
    const auto a = play(*d1, 36000, 128, true), b = play(*d2, 36000, 0, true), c = play(*d3, 36000, 1000, true);
    size_t differ = 0;
    for (size_t i = 0; i < a.size(); ++i) differ += a[i] != b[i] || a[i] != c[i];
    CHECK(differ == 0);
    CHECK(rms(a, 4800, 9600) > 0.005);

    auto d = make();
    std::vector<Sample> l(4096, 0.0), r(4096, 0.0);
    Sample *o[2] = {l.data(), r.data()};
    d->noteOn(48, 100);
    d->process(o, 2, 4096); // warm
    gAllocs = 0; gCounting = true;
    for (int k = 0; k < 20; ++k)
    {
        if (k == 5) d->noteOn(60, 90);
        if (k == 9) d->noteOff(48);
        d->setTransport({4096LL * (k + 1), 24000.0, 0.0});
        d->process(o, 2, k % 2 ? 4096 : 777);
    }
    gCounting = false;
    CHECK(gAllocs == 0);
}

// REQ-pulsar-5: a plugin's parameter id is its index, so what the first release had keeps its place — the later slots,
// the layer, the LFOs, the macros and the matrix come AFTER it, in that order.
TEST(Pulsar_grows_only_at_its_end)
{
    configure48();
    const DeviceType &p = *DeviceRegistry::find("pulsar");
    // (REQ-vst-3 amended, REQ-pulsar-13: the ID is what a host stores — the place it shipped at — not the index now)
    auto idOf = [&](const char *n) { return p.paramId(p.paramIndex(n)); };
    CHECK(idOf("dist.on") == 58 && idOf("tone.high") == 90); // the first release: 91 parameters
    CHECK(idOf("crush.on") == 91);
    CHECK(p.paramIndex("width.width") < p.paramIndex("lfo1.shape"));
    CHECK(p.paramIndex("lfo2.sync") < p.paramIndex("macro.1") && p.paramIndex("macro.4") < p.paramIndex("mod1.source"));
    CHECK(p.paramIndex("lfo3.shape") == p.paramIndex("mod8.amount") + 1); // REQ-pulsar-9 after everything before it
    CHECK(p.paramIndex("lfo1.points") == p.paramIndex("env3.release") + 1 && p.paramIndex("macro.5") == p.paramIndex("lfo3.p8y") + 1 && p.params.back().name == "width.rack"); // REQ-pulsar-10 after that
    const auto &src = p.params[(size_t)p.paramIndex("mod1.source")].choices;
    CHECK(src[1] == "lfo 1" && src[7] == "mod wheel" && src[8] == "lfo 3" && src[9] == "env 1" && src[11] == "env 3" && src[12] == "macro 5" && src[27] == "macro 20" && src[28] == "vel" && src.back() == "pitch");
    // every group has a page, the pages in the order a player reads them (REQ-device-13)
    std::vector<std::string> pages;
    for (const auto &g : p.groupPages)
        if (std::find(pages.begin(), pages.end(), g.second) == pages.end()) pages.push_back(g.second);
    CHECK(pages == (std::vector<std::string>{"Main", "Voice", "Matrix", "FX"}));
    for (const auto &spec : p.params)
    {
        const auto dot = spec.name.find('.');
        const std::string group = dot == std::string::npos ? "" : spec.name.substr(0, dot);
        bool paged = false;
        for (const auto &g : p.groupPages) paged |= g.first == group;
        CHECK(paged);
    }
    // the matrix may move every continuous parameter before it, by that parameter's own name, and nothing else
    const ParamSpec &dest = p.params[(size_t)p.paramIndex("mod1.dest")];
    CHECK(dest.choices.front() == "none");
    for (size_t k = 1; k < dest.choices.size(); ++k)
    {
        const int i = p.paramIndex(dest.choices[k]);
        CHECK(i >= 0 && i < p.paramIndex("macro.1") && !p.params[(size_t)i].isChoice() && !p.params[(size_t)i].integer);
    }
    CHECK(dest.choices.size() > 80);
}

// REQ-pulsar-12: an oscillator reads a table inside the voice — its position moves the sound, it starts with the voice,
// a shape is untouched, and the amp envelope's release reaches it.
TEST(Pulsar_oscillator_reads_a_table_and_its_position_moves_the_sound)
{
    configure48();
    const DeviceType &t = *DeviceRegistry::find("pulsar");
    const auto &waves = t.params[(size_t)t.paramIndex("osc1.wave")].choices;
    CHECK(waves.size() == 11 && waves[0] == "saw" && waves[3] == "sine" && waves[4] == "basic" && waves[10] == "user");
    auto waveOf = [&](const char *name) { return (double)(std::find(waves.begin(), waves.end(), name) - waves.begin()); };
    // how bright: the slope's rms over the level's
    auto bright = [](const std::vector<Sample> &y) {
        double e = 0, sl = 0;
        for (size_t i = 4801; i < 19200; ++i) { e += y[i] * y[i]; sl += (y[i] - y[i - 1]) * (y[i] - y[i - 1]); }
        return std::sqrt(sl / e);
    };
    auto make = [&](double pos) {
        auto d = DeviceRegistry::create("pulsar");
        d->setParam("voice.drift", 0); d->setParam("osc1.wave", waveOf("harmonics")); d->setParam("osc1.position", pos);
        return d;
    };
    auto lo = make(0.0), hi = make(1.0);
    const auto y0 = play(*lo, 24000), y1 = play(*hi, 24000);
    std::printf("    the harmonics table: brightness %.4f at position 0, %.4f at 1; level %.3f\n", bright(y0), bright(y1), rms(y0, 4800, 9600));
    CHECK(rms(y0, 4800, 9600) > 0.01 && rms(y1, 4800, 9600) > 0.01);
    CHECK(bright(y1) > 2 * bright(y0)); // more harmonics at the far end
    // the position does nothing to a shape: a saw at 0 and at 1 is the same to the bit
    auto s0 = DeviceRegistry::create("pulsar"), s1 = DeviceRegistry::create("pulsar");
    s1->setParam("osc1.position", 1);
    CHECK(play(*s0) == play(*s1));
    // it starts with the voice (the same 15 samples of delay) and its release is the voice's
    auto only = make(0.5);
    only->setParam("amp.attack", 0);
    std::vector<Sample> l(2000, 0.0), r(2000, 0.0);
    Sample *o[2] = {l.data(), r.data()};
    only->noteOn(57, 120);
    only->process(o, 2, 2000);
    int first = -1;
    for (int i = 0; i < 2000 && first < 0; ++i)
        if (std::fabs(l[(size_t)i]) > 1e-6 || std::fabs(r[(size_t)i]) > 1e-6) first = i;
    std::printf("    a table's first sample is %d (the voice's delay: %d)\n", first, only->latency());
    CHECK(first >= 0 && first <= only->latency() + 2);
    only->setParam("amp.release", 5);
    only->noteOff(57);
    std::vector<Sample> l2(9600, 0.0), r2(9600, 0.0);
    Sample *o2[2] = {l2.data(), r2.data()};
    only->process(o2, 2, 9600);
    CHECK(rms(l2, 4800, 4800) < 1e-5);
    // the envelope pulls the position: posenv 1 from position 0 is not the sound at position 0
    auto pulled = make(0.0);
    pulled->setParam("osc1.posenv", 1); pulled->setParam("fenv.decay", 4000); pulled->setParam("fenv.sustain", 1);
    CHECK(bright(play(*pulled, 24000)) > 1.5 * bright(y0));
}

// REQ-pulsar-7, -8: the matrix — a macro or an LFO moves a parameter in that parameter's own taper, on a grid.
TEST(Pulsar_matrix_moves_a_parameter_by_a_macro_and_an_lfo)
{
    configure48();
    // a macro all the way, amount −1, on the cutoff IS the cutoff at its minimum — to the bit
    auto a = DeviceRegistry::create("pulsar"), b = DeviceRegistry::create("pulsar");
    const DeviceType &t = a->type();
    auto destOf = [&](const char *name) {
        const auto &c = t.params[(size_t)t.paramIndex("mod1.dest")].choices;
        return (double)(std::find(c.begin(), c.end(), name) - c.begin());
    };
    a->setParam("mod1.source", 3); a->setParam("mod1.dest", destOf("filter.cutoff")); a->setParam("mod1.amount", -1); a->setParam("macro.1", 1);
    b->setParam("filter.cutoff", 20);
    const auto ya = play(*a), yb = play(*b);
    size_t differ = 0;
    for (size_t i = 0; i < ya.size(); ++i) differ += ya[i] != yb[i];
    CHECK(differ == 0);
    CHECK(a->param(t.paramIndex("filter.cutoff")) == 20000.0); // the panel's value is still the player's
    // let go (the macro back to 0): the open filter again, from the next grid point
    a->reset(); a->setParam("macro.1", 0);
    auto open = DeviceRegistry::create("pulsar");
    const auto yc = play(*a), yd = play(*open);
    differ = 0;
    for (size_t i = 0; i < yc.size(); ++i) differ += yc[i] != yd[i];
    CHECK(differ == 0);
    // LFO 2, a square at 2 Hz, all the way down on the oscillator's level: a quarter second of sound, a quarter second of none
    auto g = DeviceRegistry::create("pulsar");
    g->setParam("lfo1.shape", 4); g->setParam("lfo1.rate", 2); g->setParam("amp.sustain", 1);
    g->setParam("mod1.source", 1); g->setParam("mod1.dest", destOf("osc1.level")); g->setParam("mod1.amount", -1);
    std::vector<Sample> l(48000, 0.0), r(48000, 0.0);
    g->noteOn(57, 120);
    for (int at = 0; at < 48000; at += 128)
    {
        Sample *o[2] = {l.data() + at, r.data() + at};
        g->process(o, 2, 128);
    }
    // the square's first half is +1 (amount −1: the volume at its floor), its second −1 (the volume's own value)
    std::printf("    a 2 Hz square on the level: %.5f rms in its first half, %.4f in its second\n", rms(l, 2000, 9000), rms(l, 14000, 9000));
    CHECK(rms(l, 2000, 9000) < 0.02 * rms(l, 14000, 9000));
    // the mod wheel is a source: half way, amount 1, on a macro-free slot
    auto wheel = DeviceRegistry::create("pulsar");
    wheel->setParam("filter.cutoff", 200);
    wheel->setParam("mod2.source", 7); wheel->setParam("mod2.dest", destOf("filter.cutoff")); wheel->setParam("mod2.amount", 1);
    const auto dark = play(*wheel);
    wheel->reset();
    wheel->modWheel(1.0);
    const auto bright = play(*wheel);
    CHECK(rms(bright, 4800, 9600) > 2.0 * rms(dark, 4800, 9600));
}

// REQ-pulsar-3 again, with everything moving: the layer, every slot, two LFOs on the voice and on the rack.
TEST(Pulsar_modulated_renders_the_same_however_chopped_and_does_not_allocate)
{
    configure48();
    auto make = [] {
        auto d = DeviceRegistry::create("pulsar");
        const DeviceType &t = d->type();
        auto destOf = [&](const char *name) {
            const auto &c = t.params[(size_t)t.paramIndex("mod1.dest")].choices;
            return (double)(std::find(c.begin(), c.end(), name) - c.begin());
        };
        for (const char *slot : kSlots) d->setParam(std::string(slot) + ".on", 1);
        d->setParam("wt.on", 1); d->setParam("osc1.unison", 5); d->setParam("filter.cutoff", 1500);
        d->setParam("lfo1.rate", 3.3); d->setParam("lfo2.sync", 6); d->setParam("lfo2.shape", 5);
        const char *dests[] = {"filter.cutoff", "wt.position", "reverb.mix", "delay.time", "fxfilter.cutoff", "osc1.detune", "chorus.depth", "osc2.level"};
        for (int k = 0; k < 8; ++k)
        {
            const std::string m = "mod" + std::to_string(k + 1);
            d->setParam(m + ".source", 1 + k % 2); d->setParam(m + ".dest", destOf(dests[k])); d->setParam(m + ".amount", k % 3 ? 0.3 : -0.25);
        }
        return d;
    };
    auto d1 = make(), d2 = make(), d3 = make();
    const auto a = play(*d1, 36000, 128, true), b = play(*d2, 36000, 0, true), c = play(*d3, 36000, 1000, true);
    size_t differ = 0;
    for (size_t i = 0; i < a.size(); ++i) differ += a[i] != b[i] || a[i] != c[i];
    std::printf("    %zu of %zu samples differ between three ways of cutting time\n", differ, a.size());
    CHECK(differ == 0);
    bool finite = true;
    for (Sample x : a) finite &= std::isfinite(x);
    CHECK(finite && rms(a, 4800, 9600) > 0.001);

    // … and EVERY destination the matrix offers, one at a time, the whole instrument on: none makes the samples
    // depend on how time is cut (the three that would are not offered — REQ-pulsar-7)
    const DeviceType &t = *DeviceRegistry::find("pulsar");
    const auto &choices = t.params[(size_t)t.paramIndex("mod1.dest")].choices;
    size_t worst = 0;
    std::string worstName;
    for (size_t q = 1; q < choices.size(); ++q)
    {
        auto one = [&] {
            auto x = DeviceRegistry::create("pulsar");
            for (const char *slot : kSlots) x->setParam(std::string(slot) + ".on", 1);
            x->setParam("wt.on", 1); x->setParam("lfo1.rate", 3.3);
            x->setParam("mod1.source", 1); x->setParam("mod1.dest", (double)q); x->setParam("mod1.amount", 0.3);
            return x;
        };
        auto x1 = one(), x2 = one();
        const auto u = play(*x1, 4800, 128, true), w = play(*x2, 4800, 0, true);
        size_t n = 0;
        for (size_t i = 0; i < u.size(); ++i) n += u[i] != w[i];
        if (n > worst) { worst = n; worstName = choices[q]; }
    }
    std::printf("    %zu destinations walked; the worst differs in %zu samples%s%s\n", choices.size() - 1, worst, worst ? ": " : "", worstName.c_str());
    CHECK(worst == 0);

    auto d = make();
    std::vector<Sample> l(4096, 0.0), r(4096, 0.0);
    Sample *o[2] = {l.data(), r.data()};
    d->noteOn(48, 100);
    d->process(o, 2, 4096); // warm
    gAllocs = 0; gCounting = true;
    for (int k = 0; k < 20; ++k)
    {
        if (k == 5) d->noteOn(60, 90);
        if (k == 9) d->noteOff(48);
        d->setTransport({4096LL * (k + 1), 24000.0, 0.0});
        d->process(o, 2, k % 2 ? 4096 : 777);
    }
    gCounting = false;
    CHECK(gAllocs == 0);
}

// REQ-pulsar-9: three envelopes of the keys, as the matrix's sources — up on a key, down when the last is let go.
TEST(Pulsar_envelopes_of_the_keys_move_what_they_are_given)
{
    configure48();
    auto d = DeviceRegistry::create("pulsar");
    const DeviceType &t = d->type();
    const auto &c = t.params[(size_t)t.paramIndex("mod1.dest")].choices;
    // the oscillator's level at nothing, Env 1 all the way up on it: 200 ms to arrive, falling to nothing over the decay
    d->setParam("osc1.level", 0); d->setParam("amp.sustain", 1); d->setParam("amp.attack", 0);
    d->setParam("env1.attack", 200); d->setParam("env1.decay", 300); d->setParam("env1.sustain", 0); d->setParam("env1.release", 50);
    d->setParam("mod1.source", 9); d->setParam("mod1.dest", (double)(std::find(c.begin(), c.end(), "osc1.level") - c.begin())); d->setParam("mod1.amount", 1);
    std::vector<Sample> l(48000, 0.0), r(48000, 0.0);
    d->noteOn(57, 120);
    for (int at = 0; at < 48000; at += 128)
    {
        Sample *o[2] = {l.data() + at, r.data() + at};
        d->process(o, 2, 128);
    }
    const double early = rms(l, 480, 960), peak = rms(l, 9600, 1920), late = rms(l, 36000, 4800);
    std::printf("    Env 1 on a level: %.4f rms at 20 ms, %.4f at its peak (200 ms), %.5f after the decay\n", early, peak, late);
    CHECK(early < 0.25 * peak && late < 0.02 * peak && peak > 0.01);
    // a third LFO is a source too, and the same however time is cut
    auto make = [&] {
        auto x = DeviceRegistry::create("pulsar");
        x->setParam("lfo3.rate", 4); x->setParam("env2.attack", 30); x->setParam("env2.sustain", 0.4);
        x->setParam("mod1.source", 8); x->setParam("mod1.dest", (double)(std::find(c.begin(), c.end(), "filter.cutoff") - c.begin())); x->setParam("mod1.amount", -0.3);
        x->setParam("mod2.source", 10); x->setParam("mod2.dest", (double)(std::find(c.begin(), c.end(), "osc1.detune") - c.begin())); x->setParam("mod2.amount", 0.5);
        x->setParam("osc1.unison", 5);
        return x;
    };
    auto a1 = make(), a2 = make();
    const auto u = play(*a1, 24000, 128, true), w = play(*a2, 24000, 0, true);
    size_t differ = 0;
    for (size_t i = 0; i < u.size(); ++i) differ += u[i] != w[i];
    CHECK(differ == 0);
    auto plain = DeviceRegistry::create("pulsar");
    plain->setParam("osc1.unison", 5);
    CHECK(distance(u, play(*plain, 24000, 128, true)) / rms(u, 0, u.size()) > 0.05);
}

// REQ-pulsar-10: an LFO's own curve — the points drawn are the points played, smooth between them, never past them.
TEST(Pulsar_lfo_plays_the_curve_that_was_drawn)
{
    configure48();
    // the curve itself: through its points, flat at a turning point, never outside two neighbours' values
    const double x[4] = {0.0, 0.25, 0.75, 1.0}, y[4] = {0.0, 1.0, -1.0, 0.0};
    for (int k = 0; k < 4; ++k) CHECK(std::fabs(monotoneCurve(x, y, 4, x[k]) - y[k]) < 1e-12);
    double worst = 0.0;
    for (int k = 0; k <= 1000; ++k) worst = std::max(worst, std::fabs(monotoneCurve(x, y, 4, k / 1000.0)));
    CHECK(worst <= 1.0 + 1e-12);
    CHECK(monotoneCurve(x, y, 4, 0.5) < 0.05 && monotoneCurve(x, y, 4, 0.5) > -0.05); // half way down, by symmetry
    const double sx[4] = {0.0, 0.5, 0.5, 1.0}, sy[4] = {1.0, 1.0, -1.0, -1.0};      // two points at one x: a step
    CHECK(monotoneCurve(sx, sy, 4, 0.49) == 1.0 && monotoneCurve(sx, sy, 4, 0.51) == -1.0);
    // played: LFO 1 on that step, 2 Hz, all the way down on a level — silent while the curve is up, sounding while down
    auto d = DeviceRegistry::create("pulsar");
    const DeviceType &t = d->type();
    const auto &c = t.params[(size_t)t.paramIndex("mod1.dest")].choices;
    CHECK(t.params[(size_t)t.paramIndex("lfo1.shape")].choices.back() == "custom");
    d->setParam("lfo1.shape", 6); d->setParam("lfo1.rate", 2); d->setParam("amp.sustain", 1);
    d->setParam("lfo1.points", 4);
    for (int q = 0; q < 4; ++q) { d->setParam("lfo1.p" + std::to_string(q + 1) + "x", sx[q]); d->setParam("lfo1.p" + std::to_string(q + 1) + "y", sy[q]); }
    d->setParam("mod1.source", 1); d->setParam("mod1.dest", (double)(std::find(c.begin(), c.end(), "osc1.level") - c.begin())); d->setParam("mod1.amount", -1);
    std::vector<Sample> l(48000, 0.0), r(48000, 0.0);
    d->noteOn(57, 120);
    for (int at = 0; at < 48000; at += 128)
    {
        Sample *o[2] = {l.data() + at, r.data() + at};
        d->process(o, 2, 128);
    }
    std::printf("    a drawn step at 2 Hz on a level: %.5f rms while it is up, %.4f while it is down\n", rms(l, 2000, 9000), rms(l, 14000, 9000));
    CHECK(rms(l, 2000, 9000) < 0.02 * rms(l, 14000, 9000));
    // points out of order are held in order, not played backwards: the render is finite and the same however cut
    auto make = [&] {
        auto x2 = DeviceRegistry::create("pulsar");
        x2->setParam("lfo2.shape", 6); x2->setParam("lfo2.points", 8); x2->setParam("lfo2.p2x", 0.9); x2->setParam("lfo2.p3x", 0.1); x2->setParam("lfo2.p5y", 0.7);
        x2->setParam("mod1.source", 2); x2->setParam("mod1.dest", (double)(std::find(c.begin(), c.end(), "filter.cutoff") - c.begin())); x2->setParam("mod1.amount", -0.4);
        return x2;
    };
    auto a1 = make(), a2 = make();
    const auto u = play(*a1, 24000, 128), w = play(*a2, 24000, 0);
    size_t differ = 0;
    bool finite = true;
    for (size_t i = 0; i < u.size(); ++i) { differ += u[i] != w[i]; finite &= std::isfinite(u[i]); }
    CHECK(differ == 0 && finite);
}

// REQ-pulsar-14: a table given to an oscillator is what its wave `user` reads — a sine cycle given plays a sine; given
// to oscillator 1 it is not oscillator 2's; taken away, the basic table plays again; and the device says what it holds.
TEST(Pulsar_oscillator_plays_the_table_it_was_given)
{
    configure48();
    const DeviceType &t = *DeviceRegistry::find("pulsar");
    CHECK(!t.takesSample && t.tables.size() == 2 && t.tables[0] == "osc1" && t.tables[1] == "osc2");
    const auto &waves = t.params[(size_t)t.paramIndex("osc1.wave")].choices;
    const double user = (double)(std::find(waves.begin(), waves.end(), "user") - waves.begin());
    std::vector<float> cycle(2048);
    for (int n = 0; n < 2048; ++n) cycle[(size_t)n] = (float)std::sin(2 * M_PI * n / 2048.0);
    auto make = [&](const char *osc, const char *given) {
        auto d = DeviceRegistry::create("pulsar");
        d->setParam("voice.drift", 0); d->setParam("osc1.level", 0); d->setParam("osc2.level", 0);
        d->setParam(std::string(osc) + ".level", 0.8); d->setParam(std::string(osc) + ".wave", user);
        d->setParam(std::string(osc) + ".position", 1); // the basic table's far end is no sine
        if (given) d->setTable(given, cycle.data(), 1);
        return d;
    };
    auto bright = [](const std::vector<Sample> &y) {
        double e = 0, sl = 0;
        for (size_t i = 4801; i < 19200; ++i) { e += y[i] * y[i]; sl += (y[i] - y[i - 1]) * (y[i] - y[i - 1]); }
        return std::sqrt(sl / e);
    };
    auto g = make("osc1", "osc1"), b = make("osc1", nullptr), other = make("osc1", "osc2"), second = make("osc2", "osc2");
    const auto given = play(*g, 24000), basic = play(*b, 24000);
    std::printf("    a sine cycle given: brightness %.4f (a pure 220 Hz sine 0.0288), the basic table %.4f; level %.3f\n", bright(given), bright(basic), rms(given, 4800, 9600));
    CHECK(rms(given, 4800, 9600) > 0.01);
    CHECK(bright(given) < 0.04);
    CHECK(bright(basic) > 2 * bright(given));
    CHECK(play(*other, 24000) == basic);                 // oscillator 2's table is not oscillator 1's
    CHECK(bright(play(*second, 24000)) < 0.04);          // … and oscillator 2 plays its own
    std::vector<float> held;
    CHECK(g->tableData("osc1", held) && held == cycle && !g->tableData("osc2", held));
    g->setTable("osc1", nullptr, 0);                     // taken away: the basic table again
    g->reset();
    CHECK(play(*g, 24000) == basic && !g->tableData("osc1", held));
}

// REQ-pulsar-13: the layer is withdrawn — its parameters gone, every id a host stored unchanged, and a patch written
// with the layer moved onto an oscillator that was silent in it.
TEST(Pulsar_layer_is_withdrawn_its_ids_retired_and_old_patches_rewritten)
{
    const DeviceType &t = *DeviceRegistry::find("pulsar");
    for (const auto &p : t.params) CHECK(p.name.rfind("wt.", 0) != 0);
    // ids: one each, all different; what shipped keeps its number (the first is 0, lfo3.p8y was the last: 225), the
    // layer's fourteen (112 … 125) belong to nothing, the new parameters come after
    CHECK(t.paramIds.size() == t.params.size());
    std::vector<int> ids = t.paramIds;
    std::sort(ids.begin(), ids.end());
    CHECK(std::adjacent_find(ids.begin(), ids.end()) == ids.end() && ids.front() == 0);
    for (int id : ids) CHECK(id >= 0 && (id < 112 || id > 125));
    CHECK(t.paramId(t.paramIndex("osc1.wave")) == 0 && t.paramId(t.paramIndex("lfo3.p8y")) == 225);
    CHECK(t.paramId(t.paramIndex("lfo1.shape")) == 126 && t.paramId(t.paramIndex("osc1.position")) == 226 && t.paramId(t.paramIndex("osc2.posenv")) == 229);
    CHECK(t.indexOfId(126) == t.paramIndex("lfo1.shape") && t.indexOfId(112) < 0 && t.indexOfId(9999) < 0);
    // a patch with the layer on and oscillator 2 silent: the layer is oscillator 2
    CHECK((bool)t.migrate);
    std::vector<std::pair<std::string, std::string>> f = {{"osc1.level", "0.8"}, {"wt.on", "on"}, {"wt.table", "pulse"}, {"wt.position", "0.4"},
                                                          {"wt.level", "0.5"}, {"wt.voices", "5"}, {"wt.cutoff", "900"}, {"mod1.dest", "wt.position"}, {"mod2.dest", "wt.cutoff"}};
    auto of = [&](const char *k) { for (const auto &e : f) if (e.first == k) return e.second; return std::string("?"); };
    const auto notes = t.migrate(f);
    CHECK(notes.size() == 2); // moved; its filter dropped
    CHECK(of("osc2.wave") == "pwm" && of("osc2.position") == "0.4" && of("osc2.level") == "0.5" && of("osc2.unison") == "5");
    CHECK(of("mod1.dest") == "osc2.position" && of("mod2.dest") == "none" && of("wt.on") == "?" && of("osc1.level") == "0.8");
    for (const auto &e : f) CHECK(t.paramIndex(e.first) >= 0); // every name left is one Pulsar has
    // the layer alone: its filter becomes the main filter
    f = {{"osc1.level", "0"}, {"wt.on", "on"}, {"wt.table", "sample"}, {"wt.cutoff", "1500"}};
    t.migrate(f);
    CHECK(of("osc2.wave") == "user" && of("filter.cutoff") == "1500" && of("filter.mode") == "lowpass 12");
    // the layer off: its lines go and nothing else moves; a patch without it is not touched
    f = {{"osc1.level", "0.8"}, {"wt.position", "0.9"}};
    CHECK(t.migrate(f).empty() && f.size() == 1);
    CHECK(t.migrate(f).empty() && f.size() == 1);
}

// REQ-pulsar-17, -18: the sub plays any of the four shapes; twenty macros, the note's velocity and pitch and thirty-two
// routes move parameters as the first eight did; the rack runs in the order of its slots' places.
TEST(Pulsar_sub_shapes_more_sources_more_routes_and_a_rack_in_any_order)
{
    configure48();
    const DeviceType &t = *DeviceRegistry::find("pulsar");
    auto choiceOf = [&](const char *param, const char *name) {
        const auto &c = t.params[(size_t)t.paramIndex(param)].choices;
        const auto it = std::find(c.begin(), c.end(), name);
        CHECK(it != c.end());
        return (double)(it - c.begin());
    };
    auto bright = [](const std::vector<Sample> &y) {
        double e = 0, sl = 0;
        for (size_t i = 4801; i < y.size(); ++i) { e += y[i] * y[i]; sl += (y[i] - y[i - 1]) * (y[i] - y[i - 1]); }
        return std::sqrt(sl / e);
    };
    // the sub alone: a saw is far brighter than the sine it was, and the first two choices are where they were
    const auto &sw = t.params[(size_t)t.paramIndex("sub.wave")].choices;
    CHECK(sw.size() == 4 && sw[0] == "sine" && sw[1] == "square" && sw[2] == "saw" && sw[3] == "triangle");
    auto sub = [&](const char *wave) {
        auto d = DeviceRegistry::create("pulsar");
        d->setParam("voice.drift", 0); d->setParam("osc1.level", 0); d->setParam("sub.level", 0.8); d->setParam("sub.wave", choiceOf("sub.wave", wave));
        return play(*d, 24000);
    };
    const double bs = bright(sub("sine")), bw = bright(sub("saw")), bt = bright(sub("triangle"));
    std::printf("    the sub's brightness: sine %.4f, triangle %.4f, saw %.4f\n", bs, bt, bw);
    CHECK(bw > 4 * bs && bt > bs && bt < bw);
    // a late macro on a late route IS the first macro on the first route: macro 17 through mod 30, to the bit
    auto routed = [&](const char *mod, const char *source, const char *macro, double amount) {
        auto d = DeviceRegistry::create("pulsar");
        d->setParam("voice.drift", 0);
        d->setParam(std::string(mod) + ".source", choiceOf("mod1.source", source));
        d->setParam(std::string(mod) + ".dest", choiceOf("mod1.dest", "filter.cutoff"));
        d->setParam(std::string(mod) + ".amount", amount);
        if (macro) d->setParam(macro, 1.0);
        return d;
    };
    auto first = routed("mod1", "macro 1", "macro.1", -0.6), late = routed("mod30", "macro 17", "macro.17", -0.6), plain = DeviceRegistry::create("pulsar");
    plain->setParam("voice.drift", 0);
    const auto yf = play(*first), yl = play(*late), yp = play(*plain);
    CHECK(yf == yl && yf != yp);
    CHECK(t.params[(size_t)t.paramIndex("macro.count")].min == 4 && t.params[(size_t)t.paramIndex("macro.count")].max == 20);
    // the note's velocity and pitch (the LAST note's): one note, 57 at 100 — vel 100/127, pitch (57 − 60)/60 — so each
    // route is the same sound as a macro held at that value
    auto one = [](Device &d) {
        std::vector<Sample> l(24000, 0.0), r(24000, 0.0);
        d.noteOn(57, 100);
        for (int at = 0; at < 24000; at += 128)
        {
            Sample *o[2] = {l.data() + at, r.data() + at};
            d.process(o, 2, std::min(128, 24000 - at));
        }
        return l;
    };
    auto vel = routed("mod9", "vel", nullptr, -0.5), asVel = routed("mod1", "macro 1", nullptr, -0.5), noVel = routed("mod9", "vel", nullptr, 0.0);
    asVel->setParam("macro.1", 100.0 / 127.0);
    const auto yv = one(*vel);
    CHECK(yv == one(*asVel) && yv != one(*noVel));
    auto pit = routed("mod9", "pitch", nullptr, 1.0), asPit = routed("mod1", "macro 1", nullptr, -1.0);
    pit->setParam("filter.cutoff", 2000); asPit->setParam("filter.cutoff", 2000);
    asPit->setParam("macro.1", 3.0 / 60.0);
    CHECK(one(*pit) == one(*asPit));
    // the rack: by default the order it shipped in; the crusher moved AFTER the reverb is another sound, and moved back
    // the first again
    auto rack = [&](double crushPlace) {
        auto d = DeviceRegistry::create("pulsar");
        d->setParam("voice.drift", 0);
        d->setParam("crush.on", 1); d->setParam("crush.bits", 4); d->setParam("reverb.on", 1); d->setParam("reverb.mix", 0.6);
        if (crushPlace > 0) d->setParam("crush.place", crushPlace);
        return play(*d, 24000);
    };
    const auto def = rack(0), same = rack(2), after = rack(13);
    CHECK(t.params[(size_t)t.paramIndex("crush.place")].def == 2 && t.params[(size_t)t.paramIndex("reverb.place")].def == 11);
    CHECK(def == same && def != after);
    std::printf("    the crusher after the reverb: the sound moves by %.3f of its level\n", distance(def, after) / rms(def, 0, def.size()));
    // every new parameter has its id, after the ones before
    CHECK(t.paramId(t.paramIndex("macro.5")) == 230 && t.paramId(t.paramIndex("width.place")) == 331);
}
