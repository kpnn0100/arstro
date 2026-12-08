/*
 *  Pulsar as a device (REQ-pulsar-1…10): the analog voice, a wavetable layer, a rack of thirteen of the library's effects, the matrix.
 *
 *  Moved here from the DSP library's DeviceRegistry.cpp (2026-12-04, R-UI-30 amended): an instrument is one folder.
 *  The catalog (apps/solaris/instrument/Catalog.cpp, generated) offers it by calling arstro::instrument::<name>().
 */
#include "device/Device.h"
#include "device/DeviceKit.h"
#include "../dsp/AnalogSynth.h"
#include "PulsarDevice.h"
#include "functional/MonotoneCurve.h"
#include "instrument/BasicSynth.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
    namespace
    {
        using namespace devicekit;

        // ── the analog synth (REQ-analog-6) ──

        const std::vector<Binding<AnalogSynth::Params>> &analogBindings()
        {
            using P = AnalogSynth::Params;
            static const std::vector<Binding<P>> b = [] {
                const P d;
                std::vector<Binding<P>> v;
                for (int k = 0; k < 2; ++k)
                {
                    const std::string o = k == 0 ? "osc1" : "osc2";
                    const AnalogSynth::Osc &od = k == 0 ? d.osc1 : d.osc2;
                    auto osc = [k](P &p) -> AnalogSynth::Osc & { return k == 0 ? p.osc1 : p.osc2; };
                    v.push_back({choice(o + ".wave", "Wave", {"saw", "pulse", "triangle", "sine", "basic", "pwm", "harmonics", "formant", "sync", "fold", "user"}, od.wave), [osc](P &p, double x) { osc(p).wave = (AnalogSynth::Wave)(int)x; }});
                    v.push_back({num(o + ".octave", "Octave", "oct", -3, 3, od.octave, false, true), [osc](P &p, double x) { osc(p).octave = (int)x; }});
                    v.push_back({num(o + ".semi", "Semitone", "st", -12, 12, od.semi, false, true), [osc](P &p, double x) { osc(p).semi = x; }});
                    v.push_back({num(o + ".fine", "Fine", "ct", -100, 100, od.fine), [osc](P &p, double x) { osc(p).fine = x; }});
                    v.push_back({num(o + ".level", "Level", "", 0, 1, od.level), [osc](P &p, double x) { osc(p).level = x; }});
                    v.push_back({num(o + ".width", "Pulse Width", "", 0.05, 0.95, od.width), [osc](P &p, double x) { osc(p).width = x; }});
                    v.push_back({num(o + ".unison", "Unison", "", 1, AnalogSynth::kUnison, od.unison, false, true), [osc](P &p, double x) { osc(p).unison = (int)x; }});
                    v.push_back({num(o + ".detune", "Detune", "", 0, 1, od.detune), [osc](P &p, double x) { osc(p).detune = x; }});
                    v.push_back({num(o + ".blend", "Blend", "", 0, 1, od.blend), [osc](P &p, double x) { osc(p).blend = x; }});
                    v.push_back({num(o + ".spread", "Spread", "", 0, 1, od.spread), [osc](P &p, double x) { osc(p).spread = x; }});
                    // REQ-pulsar-12: where in a table, and how far the filter envelope pulls it
                    v.push_back({num(o + ".position", "Position", "", 0, 1, od.position), [osc](P &p, double x) { osc(p).position = x; }});
                    v.push_back({num(o + ".posenv", "Env to Position", "", -1, 1, od.posEnv), [osc](P &p, double x) { osc(p).posEnv = x; }});
                }
                v.push_back({num("sub.level", "Sub", "", 0, 1, d.subLevel), [](P &p, double x) { p.subLevel = x; }});
                v.push_back({choice("sub.octave", "Sub Octave", {"-1", "-2"}, -d.subOctave - 1), [](P &p, double x) { p.subOctave = -(int)x - 1; }});
                v.push_back({choice("sub.wave", "Sub Wave", {"sine", "square", "saw", "triangle"}, d.subWave == AnalogSynth::Sine ? 0 : 1), [](P &p, double x) {
                    static const AnalogSynth::Wave w[4] = {AnalogSynth::Sine, AnalogSynth::Pulse, AnalogSynth::Saw, AnalogSynth::Triangle};
                    p.subWave = w[std::clamp((int)x, 0, 3)]; }});
                v.push_back({num("sub.noise", "Noise", "", 0, 1, d.noise), [](P &p, double x) { p.noise = x; }});
                v.push_back({choice("filter.mode", "Mode", {"lowpass 24", "lowpass 12", "bandpass 12", "highpass 12", "off"}, d.filterMode), [](P &p, double x) { p.filterMode = (AnalogSynth::FilterMode)(int)x; }});
                v.push_back({num("filter.cutoff", "Cutoff", "Hz", 20, 20000, d.cutoff, true), [](P &p, double x) { p.cutoff = x; }});
                v.push_back({num("filter.res", "Resonance", "", 0, 1, d.resonance), [](P &p, double x) { p.resonance = x; }});
                v.push_back({num("filter.drive", "Drive", "dB", 0, 24, d.drive), [](P &p, double x) { p.drive = x; }});
                v.push_back({num("filter.env", "Envelope", "oct", -8, 8, d.envAmount), [](P &p, double x) { p.envAmount = x; }});
                v.push_back({num("filter.keytrack", "Key Track", "", 0, 1, d.keytrack), [](P &p, double x) { p.keytrack = x; }});
                v.push_back({num("filter.velocity", "Velocity", "oct", 0, 4, d.velCutoff), [](P &p, double x) { p.velCutoff = x; }});
                v.push_back({num("fenv.attack", "Attack", "ms", 0, 10000, d.filterEnv.attack, true), [](P &p, double x) { p.filterEnv.attack = x; }});
                v.push_back({num("fenv.decay", "Decay", "ms", 0, 10000, d.filterEnv.decay, true), [](P &p, double x) { p.filterEnv.decay = x; }});
                v.push_back({num("fenv.sustain", "Sustain", "", 0, 1, d.filterEnv.sustain), [](P &p, double x) { p.filterEnv.sustain = x; }});
                v.push_back({num("fenv.release", "Release", "ms", 0, 10000, d.filterEnv.release, true), [](P &p, double x) { p.filterEnv.release = x; }});
                v.push_back({num("amp.attack", "Attack", "ms", 0, 10000, d.ampEnv.attack, true), [](P &p, double x) { p.ampEnv.attack = x; }});
                v.push_back({num("amp.decay", "Decay", "ms", 0, 10000, d.ampEnv.decay, true), [](P &p, double x) { p.ampEnv.decay = x; }});
                v.push_back({num("amp.sustain", "Sustain", "", 0, 1, d.ampEnv.sustain), [](P &p, double x) { p.ampEnv.sustain = x; }});
                v.push_back({num("amp.release", "Release", "ms", 0, 10000, d.ampEnv.release, true), [](P &p, double x) { p.ampEnv.release = x; }});
                v.push_back({num("penv.amount", "Amount", "st", -24, 24, d.pitchEnv), [](P &p, double x) { p.pitchEnv = x; }});
                v.push_back({num("penv.decay", "Decay", "ms", 1, 5000, d.pitchDecay, true), [](P &p, double x) { p.pitchDecay = x; }});
                v.push_back({choice("lfo.shape", "Shape", {"sine", "triangle", "saw", "square", "random"}, d.lfoShape), [](P &p, double x) { p.lfoShape = (AnalogSynth::LfoShape)(int)x; }});
                v.push_back({num("lfo.rate", "Rate", "Hz", 0.01, 30, d.lfoRate, true), [](P &p, double x) { p.lfoRate = x; }});
                v.push_back({choice("lfo.sync", "Sync", {"free", "4 bars", "2 bars", "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/2D", "1/4D", "1/8D", "1/16D", "1/2T", "1/4T", "1/8T", "1/16T"}, d.lfoSync), [](P &p, double x) { p.lfoSync = (int)x; }});
                v.push_back({num("lfo.fade", "Fade In", "ms", 0, 5000, d.lfoFade), [](P &p, double x) { p.lfoFade = x; }});
                v.push_back({num("lfo.pitch", "To Pitch", "st", -24, 24, d.lfoPitch), [](P &p, double x) { p.lfoPitch = x; }});
                v.push_back({num("lfo.cutoff", "To Cutoff", "oct", -4, 4, d.lfoCutoff), [](P &p, double x) { p.lfoCutoff = x; }});
                v.push_back({num("lfo.amp", "To Level", "", 0, 1, d.lfoAmp), [](P &p, double x) { p.lfoAmp = x; }});
                v.push_back({num("lfo.width", "To Pulse Width", "", 0, 0.45, d.lfoWidth), [](P &p, double x) { p.lfoWidth = x; }});
                v.push_back({choice("voice.mode", "Mode", {"poly", "mono", "legato"}, d.mode), [](P &p, double x) { p.mode = (AnalogSynth::Mode)(int)x; }});
                v.push_back({num("voice.glide", "Glide", "ms", 0, 2000, d.glide), [](P &p, double x) { p.glide = x; }});
                v.push_back({num("voice.bend", "Bend Range", "st", 0, 24, d.bendRange, false, true), [](P &p, double x) { p.bendRange = x; }});
                v.push_back({num("voice.drift", "Drift", "", 0, 1, d.drift), [](P &p, double x) { p.drift = x; }});
                v.push_back({choice("voice.phase", "Phase", {"free", "reset"}, d.phase), [](P &p, double x) { p.phase = (AnalogSynth::Phase)(int)x; }});
                v.push_back({num("vibrato.depth", "Vibrato", "st", 0, 2, d.vibrato), [](P &p, double x) { p.vibrato = x; }});
                v.push_back({num("vibrato.rate", "Vibrato Rate", "Hz", 0.1, 20, d.vibratoRate, true), [](P &p, double x) { p.vibratoRate = x; }});
                v.push_back({num("volume", "Volume", "dB", -60, 6, d.volumeDb), [](P &p, double x) { p.volumeDb = x; }});
                v.push_back({num("velocity", "Velocity", "", 0, 1, d.velocity), [](P &p, double x) { p.velocity = x; }});
                return v;
            }();
            return b;
        }

        class AnalogDevice : public Device
        {
        public:
            explicit AnalogDevice(const DeviceType &t) : Device(t), mP(mSynth.params()) { applyAll(); }
            void process(Sample *const *io, int channels, int frames) override { mSynth.render(io, channels, frames); }
            void noteOn(int n, int v) override { mSynth.noteOn(n, v); }
            void noteOff(int n) override { mSynth.noteOff(n); }
            void allNotesOff() override { mSynth.allNotesOff(); }
            void pitchBend(double a) override { mSynth.pitchBend(a); }
            void modWheel(double a) override { mSynth.modWheel(a); }
            void setTransport(const Transport &t) override { mSynth.setTransport(t.sample, t.samplesPerBeat, t.beatOffset); }
            void reset() override { mSynth.reset(); }
            int activeVoices() const override { return mSynth.activeVoices(); }
            int latency() const override { return AnalogSynth::kLatency; } // the half-band's delay (A5)
            void setTable(const std::string &name, const float *points, int frames) override
            {
                if (name == "osc1" || name == "osc2") mSynth.setTable(name == "osc1" ? 0 : 1, points, frames);
            }
            bool tableData(const std::string &name, std::vector<float> &points) const override
            {
                return (name == "osc1" || name == "osc2") && mSynth.tableData(name == "osc1" ? 0 : 1, points);
            }

        protected:
            void apply(int i, double v) override
            {
                analogBindings()[i].set(mP, v);
                mSynth.setParams(mP);
            }

        private:
            AnalogSynth mSynth;
            AnalogSynth::Params mP;
        };

    }

    namespace
    {
        /** REQ-pulsar-13: a patch stored while Pulsar had a wavetable layer (`wt.*`) — the layer is moved onto an
         *  oscillator that is silent in it (the second first), its own filter dropped; each line says what was done. */
        std::vector<std::string> migratePulsar(std::vector<std::pair<std::string, std::string>> &f)
        {
            std::vector<std::string> notes;
            auto get = [&f](const std::string &k, const std::string &def) {
                for (const auto &e : f)
                    if (e.first == k) return e.second;
                return def;
            };
            auto set = [&f](const std::string &k, const std::string &v) {
                for (auto &e : f)
                    if (e.first == k) { e.second = v; return; }
                f.push_back({k, v});
            };
            std::string moved; // the oscillator the layer became ("" while it was off)
            bool any = false;
            for (const auto &e : f) any = any || e.first.rfind("wt.", 0) == 0;
            if (!any) return notes;
            if (get("wt.on", "off") == "on")
            {
                const bool free2 = std::atof(get("osc2.level", "0").c_str()) <= 0.0, free1 = std::atof(get("osc1.level", "0.8").c_str()) <= 0.0;
                const std::string o = free2 || !free1 ? "osc2" : "osc1";
                moved = o;
                const std::string table = get("wt.table", "basic");
                set(o + ".wave", table == "pulse" ? "pwm" : table == "sample" ? "user" : table);
                set(o + ".position", get("wt.position", "0.3"));
                set(o + ".posenv", get("wt.posenv", "0"));
                set(o + ".octave", get("wt.octave", "0"));
                set(o + ".semi", get("wt.semi", "0"));
                set(o + ".fine", get("wt.fine", "0"));
                set(o + ".level", get("wt.level", "0.7"));
                const int voices = std::clamp((int)std::lround(std::atof(get("wt.voices", "3").c_str())), 1, (int)AnalogSynth::kUnison);
                set(o + ".unison", std::to_string(voices));
                // the layer's detune was the widest voice's cents; the oscillator's knob is the JP law (A7): 0.11 f at 1
                const double want = std::atof(get("wt.detune", "12").c_str()) / (1200.0 * std::log2(1.11));
                double lo = 0.0, hi = 1.0;
                for (int i = 0; i < 40; ++i)
                {
                    const double mid = 0.5 * (lo + hi);
                    (AnalogSynth::detuneCurve(mid) < want ? lo : hi) = mid;
                }
                char num[32];
                std::snprintf(num, sizeof num, "%.3f", 0.5 * (lo + hi));
                set(o + ".detune", num);
                set(o + ".blend", "0.5");
                notes.push_back("the wavetable layer is now " + std::string(o == "osc2" ? "oscillator 2" : "oscillator 1") +
                                (free2 || free1 ? "" : " (it replaced the oscillator that was there: both were in use)"));
                const double cutoff = std::atof(get("wt.cutoff", "20000").c_str());
                const bool filtered = cutoff < 19999.0 || std::atof(get("wt.env", "0").c_str()) != 0.0 || std::atof(get("wt.res", "0").c_str()) != 0.0;
                const bool alone = free1 && free2 && std::atof(get("sub.level", "0").c_str()) <= 0.0 && std::atof(get("sub.noise", "0").c_str()) <= 0.0;
                // (a main filter already set as the layer's was — one filter translated into both — is left as it is)
                const bool mainOpen = get("filter.mode", "lowpass 24") == "off" || std::atof(get("filter.cutoff", "20000").c_str()) >= 19999.0;
                const bool same = std::fabs(std::atof(get("filter.cutoff", "20000").c_str()) - cutoff) < 0.5 && get("filter.mode", "lowpass 24") != "off";
                if (filtered && same) {}
                else if (filtered && alone && mainOpen)
                {
                    // the layer was all that sounded: the main filter shaped nothing heard, so it takes the layer's filter
                    set("filter.mode", "lowpass 12");
                    set("filter.cutoff", get("wt.cutoff", "20000"));
                    set("filter.res", get("wt.res", "0"));
                    set("filter.env", get("wt.env", "0"));
                    set("filter.keytrack", "0");
                    set("filter.drive", "0");
                    notes.push_back("the layer was the only source: its filter (cutoff " + get("wt.cutoff", "20000") + " Hz) is now the main filter");
                }
                else if (filtered)
                    notes.push_back("the layer's own filter (cutoff " + get("wt.cutoff", "20000") + " Hz) is dropped: a table passes the main filter");
            }
            // what the matrix moved of the layer, it moves of that oscillator (or nothing, where there is no such thing)
            for (auto &e : f)
                if (e.second.rfind("wt.", 0) == 0 && e.first.size() > 5 && e.first.compare(e.first.size() - 5, 5, ".dest") == 0)
                {
                    const std::string what = e.second.substr(3);
                    const bool carried = !moved.empty() && (what == "position" || what == "posenv" || what == "fine" || what == "level" || what == "detune");
                    e.second = carried ? moved + "." + what : "none";
                }
            f.erase(std::remove_if(f.begin(), f.end(), [](const std::pair<std::string, std::string> &e) { return e.first.rfind("wt.", 0) == 0; }), f.end());
            return notes;
        }
    }

    namespace instrument
    {
        const DeviceType &analogPart()
        {
            // the analog voice (REQ-analog-6) — a part of Pulsar, never offered on its own
            static const DeviceType analog = [] {
                DeviceType analog; // REQ-analog-6
                analog.name = "analog"; analog.label = "Analog Synth"; analog.kind = DeviceKind::Instrument;
                analog.summary = "A virtual-analog polysynth: two alias-free oscillators with the JP-8000's seven-voice unison, a sub and "
                                 "noise, a four-pole ladder filter that drives and self-oscillates, capacitor-curved envelopes, a "
                                 "pitch envelope, an LFO that can follow the beat; 16 voices at twice the sample rate.";
                analog.params = specsOf(analogBindings());
                analog.groupLabels = {{"osc1", "Oscillator 1"}, {"osc2", "Oscillator 2"}, {"sub", "Sub & Noise"}, {"filter", "Filter"},
                                      {"fenv", "Filter Envelope"}, {"amp", "Amp Envelope"}, {"penv", "Pitch Envelope"}, {"lfo", "LFO"},
                                      {"voice", "Voice"}, {"vibrato", "Vibrato"}, {"", "Output"}};
                analog.tables = {"osc1", "osc2"};
                analog.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<AnalogDevice>(self); };
                return analog;
            }();
            return analog;
        }
    }

    namespace
    {
        using namespace devicekit;

        // ── Pulsar (REQ-pulsar-1…8): the analog synth's voice, a wavetable layer, a rack, and what moves them ──
        //
        // A COMPOSITION (rule 1): every sound here is a registry device that already exists — the voice is "analog",
        // the layer "wavetable", each slot of the rack one effect — created by the registry and driven through the
        // Device face, so Pulsar can never drift from them. What Pulsar adds is the wiring: the order, a switch per
        // slot, which of a child's parameters a synth's panel should carry, and a modulation matrix — two LFOs, four
        // macros and the mod wheel moving any continuous parameter on a grid counted from `reset`.
        // instrument/README.md ## Pulsar (P1)–(P9).
        struct PulsarParam
        {
            const char *suffix;                 // "<slot>.<suffix>" is Pulsar's name for it
            const char *label;
            std::vector<const char *> targets;  // the child's parameters it writes (the first one's spec is its own)
            double def;                         // NaN: the child's default
        };
        struct PulsarSlot
        {
            const char *prefix, *title, *type;
            int chain;                          // its place in the signal's order (the list is in PARAMETER order: frozen)
            std::vector<PulsarParam> params;
        };
        const std::vector<PulsarSlot> &pulsarSlots()
        {
            const double same = std::nan("");
            // PARAMETER order — a plugin's parameter id is its index, so a slot is only ever appended (REQ-vst-3).
            // The signal's order is `chain`: grit and bits before the voice of it, a filter over that, dynamics before
            // the beat's pump, the moving effects, then space, tone and width.
            static const std::vector<PulsarSlot> slots = {
                {"dist", "Distortion", "drive", 0, {{"drive", "Drive", {"drive"}, 6.0}, {"tone", "Tone", {"tone"}, 8000.0}, {"level", "Level", {"level"}, -6.0}}},
                {"vowel", "Vowel", "vowel", 2, {{"vowel", "Vowel", {"vowel"}, same}, {"resonance", "Resonance", {"resonance"}, same}, {"mix", "Mix", {"mix"}, same}}},
                {"comp", "Multiband", "multiband", 4, {{"threshold", "Threshold", {"low.threshold", "mid.threshold", "high.threshold"}, -24.0},
                                                       {"ratio", "Ratio", {"low.ratio", "mid.ratio", "high.ratio"}, 4.0},
                                                       {"gain", "Makeup", {"output"}, 6.0}}},
                {"pump", "Pump", "shaper", 5, {{"rate", "Rate", {"rate"}, 2.0}, {"shape", "Shape", {"shape"}, same}, {"depth", "Depth", {"depth"}, same}}},
                {"chorus", "Chorus", "chorus", 8, {{"rate", "Rate", {"rate"}, 0.6}, {"depth", "Depth", {"depth"}, same}, {"mix", "Mix", {"mix"}, 0.4}}},
                {"delay", "Delay", "delay", 9, {{"time", "Time", {"time"}, same}, {"feedback", "Feedback", {"feedback"}, same}, {"tone", "Tone", {"tone"}, same}, {"mix", "Mix", {"mix"}, 0.25}}},
                {"reverb", "Reverb", "reverb", 10, {{"size", "Size", {"size"}, same}, {"decay", "Decay", {"decay"}, 2400.0}, {"highcut", "High Cut", {"highcut"}, same}, {"mix", "Mix", {"mix"}, same}}},
                {"tone", "Tone", "eq", 11, {{"low", "Low", {"lowshelf.gain"}, same}, {"high", "High", {"highshelf.gain"}, same}}},
                // REQ-pulsar-5 (2026-12-02): five more
                {"crush", "Crusher", "bitcrusher", 1, {{"bits", "Bits", {"bits"}, same}, {"rate", "Sample Rate", {"rate"}, 12000.0}, {"mix", "Mix", {"mix"}, same}}},
                {"fxfilter", "FX Filter", "filter", 3, {{"mode", "Mode", {"mode"}, same}, {"cutoff", "Cutoff", {"cutoff"}, same}, {"res", "Resonance", {"res"}, same}, {"mix", "Mix", {"mix"}, same}}},
                {"phaser", "Phaser", "phaser", 6, {{"rate", "Rate", {"rate"}, same}, {"depth", "Depth", {"depth"}, same}, {"feedback", "Feedback", {"feedback"}, same}, {"mix", "Mix", {"mix"}, same}}},
                {"flanger", "Flanger", "flanger", 7, {{"rate", "Rate", {"rate"}, same}, {"depth", "Depth", {"depth"}, same}, {"feedback", "Feedback", {"feedback"}, same}, {"mix", "Mix", {"mix"}, same}}},
                {"width", "Width", "imager", 12, {{"width", "Width", {"width"}, 140.0}}},
            };
            return slots;
        }

        constexpr int kPulsarLfos = 2, kPulsarMacros = 4, kPulsarMods = 8, kPulsarEnvs = 3, kPulsarPoints = 8;
        // REQ-pulsar-18 (appended): sixteen more macros (twenty in all), twenty-four more routes (thirty-two in all)
        constexpr int kPulsarMacros2 = 16, kPulsarMods2 = 24;
        /** The matrix's sources, in an order that only grows (a host stores the index): the first eight, then
         *  (REQ-pulsar-9) a third LFO and three envelopes. */
        const std::vector<std::string> &pulsarSources()
        {
            static const std::vector<std::string> v = [] {
                std::vector<std::string> s = {"none", "lfo 1", "lfo 2", "macro 1", "macro 2", "macro 3", "macro 4", "mod wheel", "lfo 3", "env 1", "env 2", "env 3"};
                // REQ-pulsar-18 (appended): macros 5 … 20, then what the note brings — its velocity and its pitch
                for (int k = kPulsarMacros; k < kPulsarMacros + kPulsarMacros2; ++k) s.push_back("macro " + std::to_string(k + 1));
                s.push_back("vel");
                s.push_back("pitch");
                return s;
            }();
            return v;
        }

        /** Pulsar's parameters, in an order that only ever grows: the analog synth's, by its names; the slots; then
         *  (REQ-pulsar-6…8) the wavetable layer, two LFOs, four macros, the matrix. */
        /** A part of Pulsar: its own analog voice, or one of the library's building blocks (DeviceRegistry::part). */
        const DeviceType &partType(const std::string &name)
        {
            if (name == "analog") return instrument::analogPart();
            return *DeviceRegistry::part(name);
        }
        std::unique_ptr<Device> createPart(const std::string &name)
        {
            const DeviceType &t = partType(name);
            return t.create(t);
        }

        std::vector<ParamSpec> pulsarSpecs()
        {
            std::vector<ParamSpec> out = specsOf(analogBindings());
            for (const auto &sl : pulsarSlots())
            {
                const DeviceType &child = partType(sl.type);
                out.push_back(choice(std::string(sl.prefix) + ".on", "On", {"off", "on"}, 0));
                for (const auto &sp : sl.params)
                {
                    ParamSpec spec = child.params[(size_t)child.paramIndex(sp.targets.front())];
                    spec.name = std::string(sl.prefix) + "." + sp.suffix;
                    spec.label = sp.label;
                    if (!std::isnan(sp.def)) spec.def = sp.def;
                    out.push_back(spec);
                }
            }
            ParamSpec sync;
            for (const auto &p : out)
                if (p.name == "lfo.sync") sync = p;
            for (int k = 0; k < kPulsarLfos; ++k)
            {
                const std::string l = "lfo" + std::to_string(k + 1); // the matrix's LFOs are 1, 2, 3; the voice's own is `lfo`
                out.push_back(choice(l + ".shape", "Shape", {"sine", "triangle", "saw down", "saw up", "square", "random", "custom"}, 0));
                out.push_back(num(l + ".rate", "Rate", "Hz", 0.01, 30, k == 0 ? 2.0 : 0.25, true));
                sync.name = l + ".sync";
                out.push_back(sync);
            }
            // what the matrix may move: every continuous parameter so far, by its own name
            // — but three: the voice's volume and the Tone's two shelves ramp a write over the CALL that follows it, so
            // moved mid-render they would make the samples depend on how a host cuts time (measured: 18 864, 18 944 and
            // 7 656 of 19 200 samples differ). A level that moves is the LFO's "To Level" and the Pump; the test walks
            // every destination left.
            std::vector<std::string> dests = {"none"};
            for (const auto &p : out)
                if (!p.isChoice() && !p.integer && p.name != "volume" && p.name != "tone.low" && p.name != "tone.high") dests.push_back(p.name);
            for (int k = 0; k < kPulsarMacros; ++k) out.push_back(num("macro." + std::to_string(k + 1), "Macro " + std::to_string(k + 1), "", 0, 1, 0));
            for (int k = 0; k < kPulsarMods; ++k)
            {
                const std::string m = "mod" + std::to_string(k + 1);
                out.push_back(choice(m + ".source", "Source", pulsarSources(), 0));
                out.push_back(choice(m + ".dest", "Destination", dests, 0));
                out.push_back(num(m + ".amount", "Amount", "", -1, 1, 0));
            }
            // REQ-pulsar-9 (appended): a third LFO, and three envelopes of the keys — sources only
            sync.name = "lfo3.sync";
            out.push_back(choice("lfo3.shape", "Shape", {"sine", "triangle", "saw down", "saw up", "square", "random", "custom"}, 0));
            out.push_back(num("lfo3.rate", "Rate", "Hz", 0.01, 30, 0.5, true));
            out.push_back(sync);
            for (int k = 0; k < kPulsarEnvs; ++k)
            {
                const std::string e = "env" + std::to_string(k + 1);
                out.push_back(num(e + ".attack", "Attack", "ms", 0, 10000, 5.0, true));
                out.push_back(num(e + ".decay", "Decay", "ms", 0, 10000, 300.0, true));
                out.push_back(num(e + ".sustain", "Sustain", "", 0, 1, 0.0));
                out.push_back(num(e + ".release", "Release", "ms", 0, 10000, 200.0, true));
            }
            // REQ-pulsar-10 (appended): each LFO's own curve, for its shape "custom" — up to eight points, drawn by hand
            static const double px[kPulsarPoints] = {0.0, 0.25, 0.75, 1.0, 1.0, 1.0, 1.0, 1.0}, py[kPulsarPoints] = {0.0, 1.0, -1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
            for (int k = 0; k < kPulsarLfos + 1; ++k)
            {
                const std::string l = "lfo" + std::to_string(k + 1);
                out.push_back(num(l + ".points", "Points", "", 2, kPulsarPoints, 4, false, true));
                for (int q = 0; q < kPulsarPoints; ++q)
                {
                    out.push_back(num(l + ".p" + std::to_string(q + 1) + "x", "Point " + std::to_string(q + 1) + " X", "", 0, 1, px[q]));
                    out.push_back(num(l + ".p" + std::to_string(q + 1) + "y", "Point " + std::to_string(q + 1) + " Y", "", -1, 1, py[q]));
                }
            }
            // REQ-pulsar-18 (appended): macros 5 … 20 and how many a player has added (4 … 20: a face shows that many);
            // routes 9 … 32, the same three parameters each; and each slot's place in the rack (1 … 13 — the signal runs
            // through the slots that are on in the order of their places, a tie in the order they shipped in)
            for (int k = kPulsarMacros; k < kPulsarMacros + kPulsarMacros2; ++k) out.push_back(num("macro." + std::to_string(k + 1), "Macro " + std::to_string(k + 1), "", 0, 1, 0));
            out.push_back(num("macro.count", "Macros", "", kPulsarMacros, kPulsarMacros + kPulsarMacros2, kPulsarMacros, false, true));
            {
                std::vector<std::string> dests;
                for (const auto &prm : out)
                    if (prm.name == "mod1.dest") dests = prm.choices;
                for (int k = kPulsarMods; k < kPulsarMods + kPulsarMods2; ++k)
                {
                    const std::string m = "mod" + std::to_string(k + 1);
                    out.push_back(choice(m + ".source", "Source", pulsarSources(), 0));
                    out.push_back(choice(m + ".dest", "Destination", dests, 0));
                    out.push_back(num(m + ".amount", "Amount", "", -1, 1, 0));
                }
            }
            for (const auto &sl : pulsarSlots())
                out.push_back(num(std::string(sl.prefix) + ".place", "Place", "", 1, (double)pulsarSlots().size(), sl.chain + 1, false, true));
            // … and whether a player has put it IN the rack (a face lists the slots that are in it or on; the sound is
            // the switch's alone — a slot in the rack and off is silent)
            for (const auto &sl : pulsarSlots()) out.push_back(choice(std::string(sl.prefix) + ".rack", "In Rack", {"off", "on"}, 0));
            return out;
        }

        class PulsarDevice : public Device
        {
        public:
            static constexpr int kChunk = 256, kChannels = 8;
            static constexpr int kMod = 64;         // samples between the matrix's updates, counted from `reset` (P7)

            explicit PulsarDevice(const DeviceType &t)
                : Device(t), mVoice(createPart("analog"))
            {
                const size_t n = t.params.size();
                mRoutes.assign(n, Route{});
                mAcc.assign(n, 0.0);
                mModLast.assign(n, 0.0);
                mTouched.assign(n, 0);
                mWas.assign(n, 0);
                // the voice's parameters, by index
                const int voiceParams = mVoice->paramCount();
                for (int i = 0; i < voiceParams; ++i)
                {
                    mRoutes[(size_t)i].kind = Route::Voice;
                    mRoutes[(size_t)i].a = i;
                }
                int at = voiceParams;
                for (const auto &slot : pulsarSlots())
                {
                    Fx fx;
                    fx.device = createPart(slot.type);
                    fx.chain = slot.chain;
                    fx.place = slot.chain + 1;
                    const int k = (int)mFx.size();
                    mRoutes[(size_t)at].kind = Route::Switch;
                    mRoutes[(size_t)at++].a = k;
                    for (const auto &sp : slot.params)
                    {
                        Route &r = mRoutes[(size_t)at++];
                        r.kind = Route::Fx;
                        r.a = k;
                        for (const char *target : sp.targets) r.targets.push_back(fx.device->type().paramIndex(target));
                    }
                    mFx.push_back(std::move(fx));
                }
                for (int k = 0; k < (int)mFx.size(); ++k) mOrder.push_back(k);
                std::sort(mOrder.begin(), mOrder.end(), [this](int a, int b) { return mFx[(size_t)a].chain < mFx[(size_t)b].chain; });
                mLfoAt = at;
                at += 3 * kPulsarLfos;
                mMacroAt = at;
                at += kPulsarMacros;
                mModAt = at;
                mLfo3At = at + 3 * kPulsarMods;
                mEnvAt = mLfo3At + 3;
                mCurveAt = mEnvAt + 4 * kPulsarEnvs;
                mMacro2At = mCurveAt + (kPulsarLfos + 1) * (1 + 2 * kPulsarPoints);
                mMod2At = mMacro2At + kPulsarMacros2 + 1;
                mPlaceAt = mMod2At + 3 * kPulsarMods2;
                for (int k = 0; k < (int)mFx.size(); ++k)
                {
                    mRoutes[(size_t)(mPlaceAt + k)].kind = Route::Place;
                    mRoutes[(size_t)(mPlaceAt + k)].a = k;
                }
                // a destination's choice → the parameter of that name ("none" → −1)
                for (const auto &name : t.params[(size_t)(mModAt + 1)].choices) mDest.push_back(t.paramIndex(name));
                for (auto &b : mScratch) b.assign(kChunk, 0.0);
                mRate = (double)AudioConfig::instance().sampleRate();
                applyAll();
            }

            void process(Sample *const *io, int channels, int frames) override
            {
                const int ch = std::min(channels, (int)kChannels);
                Sample *bus[kChannels];
                for (int c = 0; c < ch; ++c) bus[c] = mScratch[(size_t)c].data();
                for (int done = 0; done < frames;)
                {
                    // a piece never crosses the matrix's grid, so a modulated value changes on the same sample however a
                    // host cuts time (P7)
                    const int toGrid = kMod - (int)(mClock % kMod);
                    const int n = std::min({(int)kChunk, frames - done, toGrid});
                    if (mClock % kMod == 0) tick(done);
                    for (int c = 0; c < ch; ++c) std::fill(bus[c], bus[c] + n, 0.0);
                    if (mHasTransport)
                    {
                        Transport t = mTransport;
                        t.sample += done;
                        mVoice->setTransport(t);
                        for (auto &fx : mFx) fx.device->setTransport(t);
                    }
                    mVoice->process(bus, ch, n);
                    for (int k : mOrder)
                        if (mFx[(size_t)k].on) mFx[(size_t)k].device->process(bus, ch, n);
                    for (int c = 0; c < ch; ++c)
                        for (int i = 0; i < n; ++i) io[c][done + i] += bus[c][i];
                    mClock += n;
                    done += n;
                }
                mTransport.sample += frames;
            }
            void noteOn(int n, int v) override
            {
                // REQ-pulsar-9: the envelopes are the KEYS' — every key struck starts them again from where they are
                if (n >= 0 && n < 128 && !mKey[(size_t)n]) { mKey[(size_t)n] = 1; ++mHeld; }
                for (auto &e : mEnv) e.stage = 1;
                // a note struck ON a grid point (the first of a render above all) starts from the matrix's values, not
                // from the values the matrix is about to replace
                // REQ-pulsar-18: what the note brings — the LAST note's, for every route that reads them
                mVel = std::clamp(v / 127.0, 0.0, 1.0);
                mPitch = std::clamp((n - 60) / 60.0, -1.0, 1.0); // middle C 0, five octaves either way ±1
                if (mClock % kMod == 0) tick(0);
                mVoice->noteOn(n, v);
            }
            void noteOff(int n) override
            {
                if (n >= 0 && n < 128 && mKey[(size_t)n]) { mKey[(size_t)n] = 0; --mHeld; }
                if (mHeld == 0) releaseEnvs(); // … and the last key up lets them go
                mVoice->noteOff(n);
            }
            void allNotesOff() override
            {
                mKey.fill(0);
                mHeld = 0;
                releaseEnvs();
                mVoice->allNotesOff();
            }
            // REQ-pulsar-14: each oscillator's own table is the voice's
            void setTable(const std::string &name, const float *points, int frames) override { mVoice->setTable(name, points, frames); }
            bool tableData(const std::string &name, std::vector<float> &points) const override { return mVoice->tableData(name, points); }
            void pitchBend(double a) override { mVoice->pitchBend(a); }
            void modWheel(double a) override { mVoice->modWheel(a); mWheel = a; }
            void setTransport(const Transport &t) override { mTransport = t; mHasTransport = true; }
            void reset() override
            {
                mVoice->reset();
                for (auto &fx : mFx) fx.device->reset();
                mClock = 0;
                mKey.fill(0);
                mHeld = 0;
                for (auto &e : mEnv) e = Env{};
                mEnvClock = -1;
            }
            int activeVoices() const override { return mVoice->activeVoices(); }
            int latency() const override { return mVoice->latency(); } // the rack adds none: no slot holds a latent effect

        protected:
            void apply(int i, double v) override
            {
                // a parameter the matrix is moving: the matrix writes it at its next grid point, from this new base
                if (mWas[(size_t)i]) return;
                route(i, v);
            }

        private:
            struct Fx
            {
                std::unique_ptr<Device> device;
                bool on = false;
                int chain = 0;
                int place = 0; // REQ-pulsar-18: where the player put it (1 … 13)
            };
            struct Route
            {
                enum Kind { Local, Voice, Switch, Fx, Place } kind = Local;
                int a = 0, b = -1;         // Voice: its index, and the layer's of the same name; Switch / Fx: the slot; Layer: its index
                std::vector<int> targets;  // Fx: the child's parameters
            };
            /** Push a value into the children — the base on a write, a modulated one from the matrix. */
            void route(int i, double v)
            {
                const Route &r = mRoutes[(size_t)i];
                switch (r.kind)
                {
                case Route::Voice:
                    mVoice->setParam(r.a, v);
                    break;
                case Route::Switch:
                {
                    Fx &fx = mFx[(size_t)r.a];
                    const bool on = v >= 0.5;
                    if (fx.on && !on) fx.device->reset(); // a slot switched off forgets its tail: on again it starts clean
                    fx.on = on;
                    break;
                }
                case Route::Fx:
                    for (int target : r.targets) mFx[(size_t)r.a].device->setParam(target, v);
                    break;
                case Route::Place:
                {
                    // REQ-pulsar-18: the rack in the order of the slots' places (no allocation: thirteen ints sorted in place)
                    mFx[(size_t)r.a].place = (int)std::lround(v);
                    std::sort(mOrder.begin(), mOrder.end(), [this](int a, int b) {
                        return mFx[(size_t)a].place != mFx[(size_t)b].place ? mFx[(size_t)a].place < mFx[(size_t)b].place : mFx[(size_t)a].chain < mFx[(size_t)b].chain;
                    });
                    break;
                }
                case Route::Local: break; // an LFO's, a macro's, the matrix's own: read at the grid
                }
            }
            struct Env
            {
                double level = 0.0, from = 0.0; // … and where its release began
                int stage = 0;                  // 0 at rest · 1 attack · 2 decay and sustain · 3 release
            };
            void releaseEnvs()
            {
                for (auto &e : mEnv)
                    if (e.stage != 0) { e.stage = 3; e.from = e.level; }
            }
            /** (P10) the envelopes, one grid step on — once a grid point, however often `tick` is asked for it. */
            void stepEnvs()
            {
                if (mEnvClock == mClock) return;
                mEnvClock = mClock;
                const double ms = 1000.0 * kMod / mRate;
                for (int k = 0; k < kPulsarEnvs; ++k)
                {
                    Env &e = mEnv[(size_t)k];
                    const double a = param(mEnvAt + 4 * k), d = param(mEnvAt + 4 * k + 1), s = param(mEnvAt + 4 * k + 2), r = param(mEnvAt + 4 * k + 3);
                    if (e.stage == 1)
                    {
                        e.level = a <= ms ? 1.0 : std::min(1.0, e.level + ms / a);
                        if (e.level >= 1.0) e.stage = 2;
                    }
                    else if (e.stage == 2) e.level = d <= ms ? s : std::max(s, e.level - (1.0 - s) * ms / d);
                    else if (e.stage == 3)
                    {
                        e.level = r <= ms ? 0.0 : std::max(0.0, e.level - e.from * ms / r);
                        if (e.level <= 0.0) e.stage = 0;
                    }
                }
            }
            /** (P8) an LFO's value, −1 … 1, at the grid point `done` frames into this block. */
            double lfo(int k, int done) const
            {
                const int at = k < kPulsarLfos ? mLfoAt + 3 * k : mLfo3At;
                const int shape = (int)param(at), sync = (int)param(at + 2);
                double cycles;
                if (sync > 0)
                {
                    const double beat = mHasTransport ? mTransport.beatOffset + (double)(mTransport.sample + done) / mTransport.samplesPerBeat
                                                      : (double)mClock / (mRate * 0.5); // no song: 120 bpm from `reset`, as the voice's LFO
                    cycles = beat / AnalogSynth::kSyncBeats[sync];
                }
                else cycles = param(at + 1) * (double)mClock / mRate;
                const double whole = std::floor(cycles), p = cycles - whole;
                switch (shape)
                {
                case 0: return std::sin(6.283185307179586 * p);
                case 1: return 1.0 - 4.0 * std::fabs(p - 0.5);        // from −1, up to 1 at the half, back
                case 2: return 1.0 - 2.0 * p;                         // saw down: the peak first
                case 3: return 2.0 * p - 1.0;
                case 4: return p < 0.5 ? 1.0 : -1.0;
                case 6:
                {
                    // (P11) its own curve: the points in order (an x behind its neighbour is held at it), one cycle wide
                    const int base = mCurveAt + k * (1 + 2 * kPulsarPoints), n = std::clamp((int)param(base), 2, (int)kPulsarPoints);
                    double xs[kPulsarPoints], ys[kPulsarPoints];
                    for (int q = 0; q < n; ++q)
                    {
                        xs[q] = param(base + 1 + 2 * q);
                        if (q > 0 && xs[q] < xs[q - 1]) xs[q] = xs[q - 1];
                        ys[q] = param(base + 2 + 2 * q);
                    }
                    return std::clamp(monotoneCurve(xs, ys, n, p), -1.0, 1.0);
                }
                default:
                {
                    // random: one value a cycle, the same for the same cycle on every machine
                    uint32_t h = (uint32_t)(long long)whole * 2654435761u + (uint32_t)k * 40503u + 0x9E3779B9u;
                    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
                    return (double)(h & 0xFFFFFF) / 8388607.5 - 1.0;
                }
                }
            }
            /** (P7) the matrix, at a grid point: each destination's base moved, in its own taper, by its slots' sum. */
            void tick(int done)
            {
                stepEnvs();
                bool any = false;
                for (int k = 0; k < kPulsarMods + kPulsarMods2; ++k)
                {
                    const int at = k < kPulsarMods ? mModAt + 3 * k : mMod2At + 3 * (k - kPulsarMods);
                    const int source = (int)param(at), dest = mDest[(size_t)param(at + 1)];
                    const double amount = param(at + 2);
                    if (source <= 0 || dest < 0 || amount == 0.0) continue;
                    double s;
                    if (source <= kPulsarLfos) s = lfo(source - 1, done);
                    else if (source <= kPulsarLfos + kPulsarMacros) s = param(mMacroAt + source - 1 - kPulsarLfos);
                    else if (source == 7) s = mWheel;
                    else if (source == 8) s = lfo(2, done);
                    else if (source <= 11) s = mEnv[(size_t)(source - 9)].level; // 0 … 1
                    else if (source < 12 + kPulsarMacros2) s = param(mMacro2At + source - 12); // macros 5 … 20
                    else if (source == 12 + kPulsarMacros2) s = mVel;   // 0 … 1
                    else s = mPitch;                                      // −1 … 1
                    mAcc[(size_t)dest] += amount * s;
                    mTouched[(size_t)dest] = 1;
                    any = true;
                }
                if (!any && !mAnyWas) return;
                mAnyWas = any;
                const auto &specs = type().params;
                for (size_t i = 0; i < specs.size(); ++i)
                {
                    if (mTouched[i])
                    {
                        const double n = std::clamp(normalizedFromValue(specs[i], param((int)i)) + mAcc[i], 0.0, 1.0);
                        const double v = valueFromNormalized(specs[i], n);
                        if (!mWas[i] || v != mModLast[i]) route((int)i, v);
                        mModLast[i] = v;
                        mWas[i] = 1;
                        mTouched[i] = 0;
                        mAcc[i] = 0.0;
                    }
                    else if (mWas[i])
                    {
                        route((int)i, param((int)i)); // let go: its own value again
                        mWas[i] = 0;
                    }
                }
            }

            std::unique_ptr<Device> mVoice;
            std::vector<Fx> mFx;
            std::vector<int> mOrder;                 // the slots in the signal's order
            std::vector<Route> mRoutes;              // per Pulsar parameter
            std::vector<int> mDest;                  // a destination choice → a parameter (−1: none)
            std::vector<double> mAcc, mModLast;
            std::vector<char> mTouched, mWas;
            int mLfoAt = 0, mMacroAt = 0, mModAt = 0, mLfo3At = 0, mEnvAt = 0, mCurveAt = 0, mMacro2At = 0, mMod2At = 0, mPlaceAt = 0;
            double mVel = 0.0, mPitch = 0.0;         // REQ-pulsar-18: the last note's velocity (0 … 1) and pitch (−1 … 1)
            std::array<Env, kPulsarEnvs> mEnv{};
            std::array<char, 128> mKey{};
            int mHeld = 0;
            long long mEnvClock = -1;
            bool mAnyWas = false;
            std::array<std::vector<Sample>, kChannels> mScratch;
            long long mClock = 0;                    // samples since `reset`
            double mRate = 48000.0, mWheel = 0.0;
            Transport mTransport;
            bool mHasTransport = false;
        };

    }

    namespace instrument
    {
        DeviceType pulsar()
        {
        DeviceType pulsar;
        pulsar.name = "pulsar"; pulsar.label = "Pulsar"; pulsar.kind = DeviceKind::Instrument;
        pulsar.summary = "The analog synth's voice — two supersaw oscillators, a sub, noise, the ladder filter, three envelopes, a "
                         "beat-locked LFO — with a wavetable layer beside it, through a rack of thirteen effects each with a "
                         "switch; two more LFOs, four macros and the mod wheel move any continuous parameter through an "
                         "eight-slot matrix.";
        pulsar.params = pulsarSpecs();
        pulsar.tables = {"osc1", "osc2"}; // REQ-pulsar-14: each oscillator's own table (wave `user`)
        {
            // REQ-vst-3, REQ-pulsar-13: the ids a host stores — frozen in vst3/ParamIds.inc, the layer's retired with it
            static const std::pair<const char *, int> ids[] = {
#include "../vst3/ParamIds.inc"
            };
            for (const auto &prm : pulsar.params)
            {
                int id = -1;
                for (const auto &e : ids)
                    if (prm.name == e.first) id = e.second;
                pulsar.paramIds.push_back(id); // −1: a parameter with no line — the test refuses it
            }
        }
        pulsar.migrate = &migratePulsar;
        pulsar.groupLabels = {{"osc1", "Oscillator 1"}, {"osc2", "Oscillator 2"}, {"sub", "Sub & Noise"}, {"filter", "Filter"},
                              {"fenv", "Filter Envelope"}, {"amp", "Amp Envelope"}, {"penv", "Pitch Envelope"}, {"lfo", "LFO"},
                              {"voice", "Voice"}, {"vibrato", "Vibrato"}, {"", "Output"}};
        for (const auto &slot : pulsarSlots()) pulsar.groupLabels.push_back({slot.prefix, slot.title});
        for (auto &g : pulsar.groupLabels)
            if (g.first == "lfo") g.second = "Voice LFO"; // each voice's own, with its four fixed targets; the matrix's are LFO 1 … 3
        pulsar.groupLabels.insert(pulsar.groupLabels.end(), {{"lfo1", "LFO 1"}, {"lfo2", "LFO 2"}, {"lfo3", "LFO 3"}, {"macro", "Macros"},
                                                             {"env1", "Env 1"}, {"env2", "Env 2"}, {"env3", "Env 3"}});
        for (int k = 0; k < kPulsarMods + kPulsarMods2; ++k) pulsar.groupLabels.push_back({"mod" + std::to_string(k + 1), "Mod " + std::to_string(k + 1)});
        // REQ-device-13: four pages — everything a sound is built from and moved by on the first; each voice's own
        // movers and the output; the matrix; the rack in the signal's order
        for (const char *g : {"sub", "osc1", "osc2", "filter", "amp", "env1", "env2", "env3", "lfo1", "lfo2", "lfo3", "macro", "voice"})
            pulsar.groupPages.push_back({g, "Main"});
        for (const char *g : {"lfo", "fenv", "penv", "vibrato", ""}) pulsar.groupPages.push_back({g, "Voice"});
        for (int k = 0; k < kPulsarMods + kPulsarMods2; ++k) pulsar.groupPages.push_back({"mod" + std::to_string(k + 1), "Matrix"});
        {
            std::vector<const PulsarSlot *> chain;
            for (const auto &slot : pulsarSlots()) chain.push_back(&slot);
            std::sort(chain.begin(), chain.end(), [](const PulsarSlot *a, const PulsarSlot *b) { return a->chain < b->chain; });
            for (const PulsarSlot *slot : chain) pulsar.groupPages.push_back({slot->prefix, "FX"});
        }
        pulsar.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<PulsarDevice>(self); };
            return pulsar;
        }
    }
}
