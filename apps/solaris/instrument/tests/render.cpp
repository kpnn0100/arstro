/*
 *  The instruments' render harness — what their integration checks render (apps/solaris/instrument/tests/integration.py):
 *  each scenario a device of the CATALOG, rendered and written as a 16-bit WAV for Python to measure against the math in
 *  the instrument's dsp/README.md. Moved 2026-12-04 from the DSP library's tests/render_harness.cpp with the instruments.
 *
 *  Usage:  instrument_render <scenario> <out.wav> [arg]
 *    analog <mode>        Pulsar's analog voice: 0 a seven-voice supersaw, 1 the ladder singing at 1 kHz
 *    prism <mode>         an impulse in the left channel through Prism (0 IIR, 1 FIR) — stereo
 *    trueposition <x>     an impulse through True Position, the source at x — stereo
 *    entangle <decay>     an impulse through Entangle, wet only, the decay in seconds — stereo, 6 s
 *    grand <note>         the catalog's "grand": MIDI note <note> struck at velocity 100 and held, 6 s — stereo
 *    venturi <ratio>      a 1 kHz sine stepped up from −40 to 0 dBFS, 0.5 s a step of 5 dB, through Venturi (threshold
 *                         −24 dB, no knee, no makeup, peak) — stereo
 */
#include "synth_dsp.h"
#include "pulsar/device/PulsarDevice.h"
#include "entangle/dsp/Entangle.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace arstro;

static std::unique_ptr<Device> makePart(const char *name)
{
    if (std::string(name) == "analog") return instrument::analogPart().create(instrument::analogPart());
    const DeviceType *t = DeviceRegistry::part(name);
    return t ? t->create(*t) : nullptr;
}

static const int kSampleRate = 48000;

static int16_t toPcm(double s)
{
    if (s > 1.0) s = 1.0;
    if (s < -1.0) s = -1.0;
    return static_cast<int16_t>(std::lround(s * 32767.0));
}

static void writeWavMono16(const std::string &path, const std::vector<double> &samples, int sr)
{
    std::vector<int16_t> pcm(samples.size());
    for (size_t i = 0; i < samples.size(); ++i) pcm[i] = toPcm(samples[i]);

    const uint32_t dataBytes = static_cast<uint32_t>(pcm.size() * sizeof(int16_t));
    const uint32_t byteRate = static_cast<uint32_t>(sr) * 1 * 2;
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) { std::perror("fopen"); std::exit(2); }

    auto u32 = [&](uint32_t v){ std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v){ std::fwrite(&v, 2, 1, f); };

    std::fwrite("RIFF", 1, 4, f);  u32(36 + dataBytes);  std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f);  u32(16);  u16(1);     // PCM
    u16(1);                                              // mono
    u32(static_cast<uint32_t>(sr));  u32(byteRate);  u16(2);  u16(16);
    std::fwrite("data", 1, 4, f);  u32(dataBytes);
    std::fwrite(pcm.data(), sizeof(int16_t), pcm.size(), f);
    std::fclose(f);
}

static void writeWavStereo16(const std::string &path,
                             const std::vector<double> &L, const std::vector<double> &R, int sr)
{
    const size_t frames = L.size();
    std::vector<int16_t> pcm(frames * 2);
    for (size_t i = 0; i < frames; ++i) { pcm[2 * i] = toPcm(L[i]); pcm[2 * i + 1] = toPcm(R[i]); }

    const uint32_t dataBytes = static_cast<uint32_t>(pcm.size() * sizeof(int16_t));
    const uint32_t byteRate = static_cast<uint32_t>(sr) * 2 * 2;
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) { std::perror("fopen"); std::exit(2); }
    auto u32 = [&](uint32_t v){ std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v){ std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f);  u32(36 + dataBytes);  std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f);  u32(16);  u16(1);     // PCM
    u16(2);                                              // stereo
    u32(static_cast<uint32_t>(sr));  u32(byteRate);  u16(4);  u16(16);
    std::fwrite("data", 1, 4, f);  u32(dataBytes);
    std::fwrite(pcm.data(), sizeof(int16_t), pcm.size(), f);
    std::fclose(f);
}

// Mono burst through the STEREO reverb; returns L and R (must decorrelate at width 1).
// The registry's "analog" (REQ-analog-2, -3), A4 for 2 s. mode 0: a seven-voice supersaw at detune 0.9, all at the
// centre, the filter off; mode 1: no oscillator, a breath of noise, the ladder at 1 kHz and full resonance.
static std::vector<double> renderAnalog(double mode)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = makePart("analog");
    d->setParam("volume", -6.0);
    d->setParam("voice.drift", 0.0);
    d->setParam("amp.sustain", 1.0);
    if (mode < 0.5)
    {
        d->setParam("osc1.unison", 7); d->setParam("osc1.detune", 0.9); d->setParam("osc1.blend", 1.0);
        d->setParam("osc1.spread", 0.0); d->setParam("filter.mode", 4);
    }
    else
    {
        d->setParam("osc1.level", 0.0); d->setParam("sub.noise", 0.001);
        d->setParam("filter.cutoff", 1000.0); d->setParam("filter.res", 1.0);
    }
    d->noteOn(69, 127);
    std::vector<Sample> L(2 * kSampleRate, 0.0), R(2 * kSampleRate, 0.0);
    for (int at = 0; at < 2 * kSampleRate; at += 256)
    {
        Sample *o[2] = {L.data() + at, R.data() + at};
        d->process(o, 2, std::min(256, 2 * kSampleRate - at));
    }
    return std::vector<double>(L.begin(), L.end());
}

// REQ-prism-1…4: an impulse in the LEFT channel alone (half mid, half side) through the registry's "prism" — a stereo
// bell, a high shelf on the mid, a low cut on the side; mode = arg (0 IIR, 1 FIR). 0.5 s of each channel
static void renderPrism(double mode, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("prism");
    d->setParam("mode", mode);
    d->setParam("band1.on", 1); d->setParam("band1.freq", 1000); d->setParam("band1.gain", 6); d->setParam("band1.q", 1);
    d->setParam("band2.on", 1); d->setParam("band2.shape", 2); d->setParam("band2.freq", 5000); d->setParam("band2.gain", -6);
    d->setParam("band2.hears", 1);
    d->setParam("band3.on", 1); d->setParam("band3.shape", 3); d->setParam("band3.freq", 400); d->setParam("band3.hears", 2);
    std::vector<Sample> l(24000, 0.0), r(24000, 0.0);
    l[0] = 0.5;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, (int)std::min<size_t>(128, l.size() - pos));
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-trueposition-1…6: an impulse through the registry's "trueposition" — a 4 × 3 × 5 m room, the source at x = arg
// (−1 the left wall), level with the ears and between them front to back; the direct path alone, 0.5 s of each ear
static void renderTruePosition(double x, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("trueposition");
    d->setParam("room.x", 4.0);
    d->setParam("room.y", 3.0);
    d->setParam("room.z", 5.0);
    d->setParam("source.x", x);
    d->setParam("source.y", 0.0);
    d->setParam("source.z", 0.0);
    d->setParam("mix.wet", 0.0);
    d->setParam("reverb.mix", 0.0);
    std::vector<Sample> l(24000, 0.0), r(24000, 0.0);
    l[0] = r[0] = 1.0;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, (int)std::min<size_t>(128, l.size() - pos));
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-entangle-3: an impulse through the catalog's "entangle", wet only, flat (bass 1, damping and cuts wide open)
static void renderEntangle(double decay, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("entangle");
    d->setParam("dry", 0.0); d->setParam("wet", 100.0); d->setParam("decay", decay); d->setParam("bass", 1.0);
    d->setParam("damping", 20000.0); d->setParam("lowcut", 20.0); d->setParam("highcut", 20000.0); d->setParam("modulation", 0.0);
    std::vector<Sample> l(6 * kSampleRate, 0.0), r(6 * kSampleRate, 0.0);
    l[0] = r[0] = 0.5;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, (int)std::min<size_t>(128, l.size() - pos));
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-aether-15: the gate, measured — 0.25 s of silence, then a 1 kHz sine 0.5 s at −20 dBFS, 1 s at −60, 0.5 s at −20,
// through the catalog's "aether" (its defaults: threshold −45, range −24, amount 0.6); `mode` 0 Realtime, 1 Full
static void renderAether(double mode, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("aether");
    d->setParam("mode", mode);
    d->setParam("eq.on", 0.0);
    d->setParam("comp.on", 0.0);
    d->setParam("warm.on", 0.0);
    d->setParam("chorus.on", 0.0);
    d->setParam("tune.on", 0.0); // the gate alone: Tune would pull the sine onto a note
    const size_t q = kSampleRate / 4;
    std::vector<Sample> l(9 * q), r;
    for (size_t i = 0; i < l.size(); ++i)
    {
        const double db = i < q ? -200.0 : i < 3 * q ? -20.0 : i < 7 * q ? -60.0 : -20.0;
        l[i] = std::pow(10.0, db / 20.0) * std::sin(2.0 * M_PI * 1000.0 * (double)i / kSampleRate);
    }
    r = l;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        const int n = (int)std::min<size_t>(128, l.size() - pos);
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, n);
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-aether-18: Tune, measured — a voice-like A4 sung 45 cents flat, 3 s, through "aether" with the gate off and Tune's
// amount 1; `how` 0 Tune off, 1 Realtime, 2 Full
static void renderAetherTune(double how, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("aether");
    d->setParam("gate.on", 0.0);
    d->setParam("tune.on", how >= 0.5 ? 1.0 : 0.0);
    d->setParam("eq.on", 0.0);
    d->setParam("comp.on", 0.0);
    d->setParam("warm.on", 0.0);
    d->setParam("chorus.on", 0.0);
    d->setParam("tune.amount", 1.0);
    d->setParam("mode", how >= 1.5 ? 1.0 : 0.0);
    const double f0 = 440.0 * std::pow(2.0, -45.0 / 1200.0);
    std::vector<Sample> l(3 * kSampleRate), r;
    for (size_t i = 0; i < l.size(); ++i)
    {
        double v = 0.0;
        for (int k = 1; k * f0 < 6000.0; ++k)
        {
            const double g = (k * f0 - 1000.0) / 250.0;
            v += (0.15 + std::exp(-0.5 * g * g)) / k * std::sin(2.0 * M_PI * k * f0 * (double)i / kSampleRate + 0.3 * k);
        }
        l[i] = 0.2 * v;
    }
    r = l;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        const int n = (int)std::min<size_t>(128, l.size() - pos);
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, n);
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-aether-19: De-ess, measured — a sine at −10 dBFS, 1 s at 300 Hz then 1 s at 7 kHz, through "aether" with the gate
// and Tune off and De-ess's amount 1 (threshold −28, range 8); `how` 0 off, 1 split, 2 wide
static void renderAetherDeEss(double how, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("aether");
    d->setParam("gate.on", 0.0);
    d->setParam("tune.on", 0.0);
    d->setParam("deess.on", how >= 0.5 ? 1.0 : 0.0);
    d->setParam("eq.on", 0.0);
    d->setParam("comp.on", 0.0);
    d->setParam("warm.on", 0.0);
    d->setParam("chorus.on", 0.0);
    d->setParam("deess.amount", 1.0);
    d->setParam("deess.band", how >= 1.5 ? 1.0 : 0.0);
    std::vector<Sample> l(2 * (size_t)kSampleRate), r;
    for (size_t i = 0; i < l.size(); ++i)
        l[i] = std::pow(10.0, -10.0 / 20.0) * std::sin(2.0 * M_PI * (i < (size_t)kSampleRate ? 300.0 : 7000.0) * (double)i / kSampleRate);
    r = l;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, (int)std::min<size_t>(128, l.size() - pos));
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-aether-20: the EQ, measured — an impulse of 0.25 at 0.5 s, 1 s in all, through "aether" with everything else off:
// low cut 100 Hz at 24 dB, body +6 at 300, presence −4 at 3 kHz, air +5 at 10 kHz; `how` 0 Realtime, 1 Full with linear phase
static void renderAetherEq(double how, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("aether");
    for (const char *off : {"gate.on", "tune.on", "deess.on", "comp.on", "warm.on", "chorus.on"}) d->setParam(off, 0.0);
    d->setParam("mode", how);
    d->setParam("eq.linear", how);
    d->setParam("eq.lowcut", 100.0);
    d->setParam("eq.body", 300.0); d->setParam("eq.bodygain", 6.0);
    d->setParam("eq.presence", 3000.0); d->setParam("eq.presencegain", -4.0);
    d->setParam("eq.air", 10000.0); d->setParam("eq.airgain", 5.0);
    std::vector<Sample> l((size_t)kSampleRate, 0.0), r;
    l[(size_t)kSampleRate / 2] = 0.25;
    r = l;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, (int)std::min<size_t>(128, l.size() - pos));
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-aether-21: Compress, measured — 1 kHz at −30, −20, −14, −6 dBFS, half a second each, through "aether" with everything
// else off: threshold −20, ratio 5 at amount 0.75, knee 6, makeup 8 (0.75 of it), clean; `how` 0 Realtime, 1 Full
static void renderAetherComp(double how, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("aether");
    for (const char *off : {"gate.on", "tune.on", "deess.on", "eq.on", "warm.on", "chorus.on"}) d->setParam(off, 0.0);
    d->setParam("mode", how);
    d->setParam("comp.threshold", -20.0); d->setParam("comp.ratio", 5.0); d->setParam("comp.amount", 0.75);
    d->setParam("comp.knee", 6.0); d->setParam("comp.makeup", 8.0);
    const double steps[4] = {-30.0, -20.0, -14.0, -6.0};
    std::vector<Sample> l(2 * (size_t)kSampleRate + 9600), r;
    for (size_t i = 0; i < l.size(); ++i)
        l[i] = std::pow(10.0, steps[std::min<size_t>(3, i / ((size_t)kSampleRate / 2))] / 20.0) * std::sin(2.0 * M_PI * 1000.0 * (double)i / kSampleRate);
    r = l;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, (int)std::min<size_t>(128, l.size() - pos));
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-aether-22: Warmth, measured — 1 kHz at a peak of 0.25, a second, through "aether" with everything else off: drive
// 12 dB at amount 0.5, all wet; `how` 0 tape, 1 tube, 2 soft clip in Realtime, 3 tube in Full at 8 times
static void renderAetherWarm(double how, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("aether");
    for (const char *off : {"gate.on", "tune.on", "deess.on", "eq.on", "comp.on", "chorus.on"}) d->setParam(off, 0.0);
    d->setParam("mode", how >= 2.5 ? 1.0 : 0.0);
    d->setParam("warm.type", how >= 2.5 ? 1.0 : how);
    d->setParam("warm.oversampling", 2.0);
    d->setParam("warm.amount", 0.5); d->setParam("warm.drive", 12.0); d->setParam("warm.mix", 100.0);
    std::vector<Sample> l((size_t)kSampleRate), r;
    for (size_t i = 0; i < l.size(); ++i) l[i] = 0.25 * std::sin(2.0 * M_PI * 1000.0 * (double)i / kSampleRate);
    r = l;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, (int)std::min<size_t>(128, l.size() - pos));
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-aether-23: Chorus, measured — 1 kHz at a peak of 0.25, five seconds, through "aether" with everything else off: two
// copies hard left and right, all of the send, 1 Hz and 60 % deep; `how` 1: Full
static void renderAetherChorus(double how, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("aether");
    for (const char *off : {"gate.on", "tune.on", "deess.on", "eq.on", "comp.on", "warm.on"}) d->setParam(off, 0.0);
    d->setParam("mode", how >= 0.5 ? 1.0 : 0.0);
    d->setParam("chorus.send", 1.0); d->setParam("chorus.rate", 1.0); d->setParam("chorus.depth", 60.0); d->setParam("chorus.lowcut", 20.0);
    std::vector<Sample> l(5 * (size_t)kSampleRate), r;
    for (size_t i = 0; i < l.size(); ++i) l[i] = 0.25 * std::sin(2.0 * M_PI * 1000.0 * (double)i / kSampleRate);
    r = l;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, (int)std::min<size_t>(128, l.size() - pos));
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-venturi-1: the static curve, measured — a sine in steps through the catalog's "venturi"
static void renderVenturi(double ratio, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("venturi");
    d->setParam("threshold", -24.0); d->setParam("ratio", ratio); d->setParam("knee", 0.0); d->setParam("auto", 0.0);
    d->setParam("attack", 1.0); d->setParam("release", 500.0); // slow: no ripple between the cycles
    const size_t step = kSampleRate / 2;
    std::vector<Sample> l(9 * step), r;
    for (size_t i = 0; i < l.size(); ++i)
        l[i] = std::pow(10.0, (-40.0 + 5.0 * (double)(i / step)) / 20.0) * std::sin(2.0 * M_PI * 1000.0 * (double)i / kSampleRate);
    r = l;
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, (int)std::min<size_t>(128, l.size() - pos));
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

// REQ-grand-2, -5: one key of the catalog's "grand", struck and held
static void renderGrand(double note, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("grand");
    std::vector<Sample> l(6 * (size_t)kSampleRate, 0.0), r = l;
    d->noteOn((int)note, 100);
    for (size_t pos = 0; pos < l.size(); pos += 128)
    {
        Sample *io[2] = {l.data() + pos, r.data() + pos};
        d->process(io, 2, (int)std::min<size_t>(128, l.size() - pos));
    }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

/** Aether's Harmony alone (REQ-aether-24): 2.5 s of a sung-like A4, 20 cents flat; a 3rd above at the left, a 5th below at the
 *  right, the voice itself taken away again. arg 0 Realtime, 1 Full. */
static void renderAetherHarmony(double arg, std::vector<double> &L, std::vector<double> &R)
{
    const bool full = arg >= 0.5;
    const int n = 5 * kSampleRate / 2, late = full ? kSampleRate * 12 / 100 : kSampleRate / 100;
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("aether");
    for (const char *off : {"gate.on", "tune.on", "deess.on", "eq.on", "comp.on", "warm.on", "chorus.on"}) d->setParam(off, 0.0);
    d->setParam("mode", full ? 1.0 : 0.0);
    d->setParam("harmony.on", 1.0);
    d->setParam("harmony.send", 1.0);
    d->setParam("harmony.humanize", 0.0);
    d->setParam("harmony.timing", 0.0);
    const double set[2][4] = {{2, -100, 0, 0}, {-4, 100, 0, 0}};
    for (int v = 0; v < 2; ++v)
    {
        const std::string p = "harmony.v" + std::to_string(v + 1) + ".";
        d->setParam(p + "interval", set[v][0]);
        d->setParam(p + "pan", set[v][1]);
        d->setParam(p + "level", 0.0);
        d->setParam(p + "detune", 0.0);
    }
    std::vector<Sample> l((size_t)n), r;
    for (int i = 0; i < n; ++i)
        for (int k = 1; k <= 8; ++k) l[(size_t)i] += 0.15 / k * std::sin(2.0 * M_PI * k * 440.0 * std::pow(2.0, -20.0 / 1200.0) * i / kSampleRate + 0.3 * k);
    r = l;
    const auto dry = l;
    for (int at = 0; at < n; at += 128)
    {
        Sample *io[2] = {l.data() + at, r.data() + at};
        d->process(io, 2, std::min(128, n - at));
    }
    for (int i = late; i < n; ++i) { l[(size_t)i] -= dry[(size_t)(i - late)]; r[(size_t)i] -= dry[(size_t)(i - late)]; }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}

/** Aether with every module off but one send, over `l` (both sides); the voice itself taken away again. */
static void aetherSend(std::vector<Sample> l, bool full, const std::vector<std::pair<const char *, double>> &set, std::vector<double> &L, std::vector<double> &R)
{
    AudioConfig::instance().setSampleRate(kSampleRate);
    AudioConfig::instance().setChannelCount(2);
    auto d = DeviceRegistry::create("aether");
    for (const char *off : {"gate.on", "tune.on", "deess.on", "eq.on", "comp.on", "warm.on", "chorus.on"}) d->setParam(off, 0.0);
    d->setParam("mode", full ? 1.0 : 0.0);
    for (const auto &kv : set) d->setParam(kv.first, kv.second);
    const int n = (int)l.size(), late = full ? kSampleRate * 12 / 100 : kSampleRate / 100;
    std::vector<Sample> r = l;
    const auto dry = l;
    for (int at = 0; at < n; at += 128)
    {
        Sample *io[2] = {l.data() + at, r.data() + at};
        d->process(io, 2, std::min(128, n - at));
    }
    for (int i = late; i < n; ++i) { l[(size_t)i] -= dry[(size_t)(i - late)]; r[(size_t)i] -= dry[(size_t)(i - late)]; }
    L.assign(l.begin(), l.end());
    R.assign(r.begin(), r.end());
}
/** REQ-aether-25: Delay alone — a 1 kHz burst of 50 ms, echoed at 1/8 dotted of 120 a minute, 50 %, ping-pong. arg 0 Realtime, 1 Full. */
static void renderAetherDelay(double arg, std::vector<double> &L, std::vector<double> &R)
{
    std::vector<Sample> l((size_t)(5 * kSampleRate / 2), 0.0);
    for (int i = 0; i < kSampleRate / 20; ++i) l[(size_t)i] = 0.8 * std::sin(2.0 * M_PI * 1000.0 * i / kSampleRate) * std::sin(M_PI * i / (kSampleRate / 20));
    aetherSend(l, arg >= 0.5, {{"delay.on", 1.0}, {"delay.send", 1.0}, {"delay.note", 2.0}, {"delay.feedback", 50.0}, {"delay.width", 100.0}, {"delay.lowcut", 20.0}, {"delay.highcut", 18000.0}, {"delay.duck", 0.0}}, L, R);
}
/** REQ-aether-26: Reverb alone — half a second of noise into a tail of 1 s. arg: the type; + 10 in Full, high. */
static void renderAetherReverb(double arg, std::vector<double> &L, std::vector<double> &R)
{
    std::vector<Sample> l((size_t)(2 * kSampleRate), 0.0);
    unsigned s = 3;
    double low = 0.0;
    for (int i = 0; i < kSampleRate / 2; ++i)
    {
        s = s * 1664525u + 1013904223u;
        low += 0.15 * (0.8 * ((double)s / 2147483648.0 - 1.0) - low);
        l[(size_t)i] = low;
    }
    const bool full = arg >= 9.5;
    aetherSend(l, full, {{"reverb.on", 1.0}, {"reverb.send", 1.0}, {"reverb.type", full ? arg - 10.0 : arg}, {"reverb.decay", 1.0}, {"reverb.predelay", 0.0}, {"reverb.duck", 0.0}}, L, R);
}

int main(int argc, char **argv)
{
    if (argc < 3)
    {
        std::fprintf(stderr, "usage: %s <scenario> <out.wav> [arg]\n", argv[0]);
        return 1;
    }
    const std::string scenario = argv[1], out = argv[2];
    const double arg = argc > 3 ? std::atof(argv[3]) : 0.0;
    if (scenario == "prism" || scenario == "trueposition" || scenario == "entangle" || scenario == "venturi" || scenario == "grand" || scenario == "aether" || scenario == "aether-tune" || scenario == "aether-deess" || scenario == "aether-eq" || scenario == "aether-comp" || scenario == "aether-warm" || scenario == "aether-chorus" || scenario == "aether-harmony" || scenario == "aether-delay" || scenario == "aether-reverb")
    {
        std::vector<double> L, R;
        if (scenario == "prism") renderPrism(arg, L, R);
        else if (scenario == "trueposition") renderTruePosition(arg, L, R);
        else if (scenario == "venturi") renderVenturi(arg, L, R);
        else if (scenario == "grand") renderGrand(arg, L, R);
        else if (scenario == "aether") renderAether(arg, L, R);
        else if (scenario == "aether-tune") renderAetherTune(arg, L, R);
        else if (scenario == "aether-deess") renderAetherDeEss(arg, L, R);
        else if (scenario == "aether-eq") renderAetherEq(arg, L, R);
        else if (scenario == "aether-comp") renderAetherComp(arg, L, R);
        else if (scenario == "aether-warm") renderAetherWarm(arg, L, R);
        else if (scenario == "aether-chorus") renderAetherChorus(arg, L, R);
        else if (scenario == "aether-harmony") renderAetherHarmony(arg, L, R);
        else if (scenario == "aether-delay") renderAetherDelay(arg, L, R);
        else if (scenario == "aether-reverb") renderAetherReverb(arg, L, R);
        else renderEntangle(arg, L, R);
        writeWavStereo16(out, L, R, kSampleRate);
        return 0;
    }
    if (scenario == "analog")
    {
        writeWavMono16(out, renderAnalog(arg), kSampleRate);
        return 0;
    }
    std::fprintf(stderr, "unknown scenario: %s\n", scenario.c_str());
    return 1;
}
