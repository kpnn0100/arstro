/*
 *  Aether as a device (REQ-aether-1, -7, -9): the mode, then each module's parameters, APPENDED as the modules are built
 *  (a host stores a parameter by its place — never insert, never reorder). Names `<module>.<control>`; a module's
 *  `on` and `amount` first. The catalog offers it by calling arstro::instrument::aether().
 *
 *  Built so far: the mode, the Gate, Tune, De-ess, EQ, Compress, Warmth and the sends, Chorus, Harmony, Delay and Reverb.
 */
#include "device/Device.h"
#include "device/DeviceKit.h"
#include "../dsp/Aether.h"
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
    namespace
    {
        using namespace devicekit;

        class AetherDevice : public Device
        {
        public:
            explicit AetherDevice(const DeviceType &t) : Device(t) { applyAll(); }
            void process(Sample *const *io, int channels, int frames) override
            {
                if (channels <= 0) return;
                for (int i = 0; i < frames; ++i)
                {
                    Sample l = io[0][i], r = channels > 1 ? io[1][i] : l;
                    mChain.process(l, r);
                    io[0][i] = channels > 1 ? l : 0.5 * (l + r); // one channel: both sides of what a send spreads
                    if (channels > 1) io[1][i] = r;
                }
            }
            void reset() override { mChain.reset(); }
            void setTransport(const Transport &t) override { mChain.setBeat(t.samplesPerBeat); } // Delay's notes
            int latency() const override { return mChain.latency(); }
            double reading(int i) const override
            {
                switch (i)
                {
                case 0: return mChain.gate().levelDb();
                case 1: return mChain.gate().gainDb();
                case 2: return mChain.tune().pitch();
                case 3: return mChain.tune().target();
                case 4: return mChain.tune().confidence();
                case 5: return mChain.deess().levelDb();
                case 6: return mChain.deess().reductionDb();
                case 7: return mChain.comp().levelDb();
                default: return mChain.comp().reductionDb();
                }
            }

        protected:
            void apply(int i, double v) override
            {
                Aether::Params p = mChain.params();
                switch (i)
                {
                case 0: p.full = v >= 0.5; break;
                case 1: p.gate.on = v >= 0.5; break;
                case 2: p.gate.amount = v; break;
                case 3: p.gate.thresholdDb = v; break;
                case 4: p.gate.rangeDb = v; break;
                case 5: p.gate.attackMs = v; break;
                case 6: p.gate.holdMs = v; break;
                case 7: p.gate.releaseMs = v; break;
                case 8: p.gate.lookaheadMs = v; break;
                case 9: p.tune.on = v >= 0.5; break;
                case 10: p.tune.amount = v; break;
                case 11: p.tune.key = (int)std::lround(v); break;
                case 12: p.tune.scale = (int)std::lround(v); break;
                case 24: p.tune.speedMs = v; break;
                case 25: p.tune.humanize = v; break;
                case 26: p.tune.vibrato = v; break;
                case 27: p.tune.transpose = v; break;
                case 28: p.tune.fineCents = v; break;
                case 29: p.tune.referenceHz = v; break;
                case 30: p.tune.range = (int)std::lround(v); break;
                case 31: p.tune.keepFormant = v >= 0.5; break;
                case 32: p.tune.formantShift = v; break;
                case 33: p.tune.tracking = (int)std::lround(v); break;
                case 34: p.deess.on = v >= 0.5; break;
                case 35: p.deess.amount = v; break;
                case 36: p.deess.frequencyHz = v; break;
                case 37: p.deess.thresholdDb = v; break;
                case 38: p.deess.rangeDb = v; break;
                case 39: p.deess.wide = v >= 0.5; break;
                case 40: p.deess.listen = v >= 0.5; break;
                case 41: p.deess.lookaheadMs = v; break;
                case 42: p.eq.on = v >= 0.5; break;
                case 43: p.eq.amount = v; break;
                case 44: p.eq.lowCutHz = v; break;
                case 45: p.eq.slope = (int)std::lround(v); break;
                case 46: p.eq.bodyHz = v; break;
                case 47: p.eq.bodyDb = v; break;
                case 48: p.eq.presenceHz = v; break;
                case 49: p.eq.presenceDb = v; break;
                case 50: p.eq.airHz = v; break;
                case 51: p.eq.airDb = v; break;
                case 52: p.eq.linear = v >= 0.5; break;
                case 53: p.comp.on = v >= 0.5; break;
                case 54: p.comp.amount = v; break;
                case 55: p.comp.thresholdDb = v; break;
                case 56: p.comp.ratio = v; break;
                case 57: p.comp.attackMs = v; break;
                case 58: p.comp.releaseMs = v; break;
                case 59: p.comp.kneeDb = v; break;
                case 60: p.comp.makeupDb = v; break;
                case 61: p.comp.style = (int)std::lround(v); break;
                case 62: p.comp.mix = v / 100.0; break;
                case 63: p.comp.lookaheadMs = v; break;
                case 64: p.warm.on = v >= 0.5; break;
                case 65: p.warm.amount = v; break;
                case 66: p.warm.type = (int)std::lround(v); break;
                case 67: p.warm.driveDb = v; break;
                case 68: p.warm.tone = v; break;
                case 69: p.warm.mix = v / 100.0; break;
                case 70: p.warm.oversampling = (int)std::lround(v); break;
                case 71: p.chorus.on = v >= 0.5; break;
                case 72: p.chorus.send = v; break;
                case 73: p.chorus.voices = (int)std::lround(v); break;
                case 74: p.chorus.rateHz = v; break;
                case 75: p.chorus.depth = v / 100.0; break;
                case 76: p.chorus.delayMs = v; break;
                case 77: p.chorus.width = v / 100.0; break;
                case 78: p.chorus.lowCutHz = v; break;
                case 79: p.harmony.on = v >= 0.5; break;
                case 80: p.harmony.send = v; break;
                case 81: p.harmony.humanize = v / 100.0; break;
                case 82: p.harmony.timingMs = v; break;
                case 83: p.harmony.keepFormant = v >= 0.5; break;
                case 84: p.harmony.formantShift = v; break;
                case 85: p.harmony.lowCutHz = v; break;
                case 86: p.harmony.width = v / 100.0; break;
                case 127: p.delay.on = v >= 0.5; break;
                case 128: p.delay.send = v; break;
                case 129: p.delay.sync = v >= 0.5; break;
                case 130: p.delay.note = (int)std::lround(v); break;
                case 131: p.delay.ms = v; break;
                case 132: p.delay.feedback = v / 100.0; break;
                case 133: p.delay.pingpong = v >= 0.5; break;
                case 134: p.delay.width = v / 100.0; break;
                case 135: p.delay.lowCutHz = v; break;
                case 136: p.delay.highCutHz = v; break;
                case 137: p.delay.duckDb = v; break;
                case 138: p.reverb.on = v >= 0.5; break;
                case 139: p.reverb.send = v; break;
                case 140: p.reverb.type = (int)std::lround(v); break;
                case 141: p.reverb.size = v / 100.0; break;
                case 142: p.reverb.decayS = v; break;
                case 143: p.reverb.predelayMs = v; break;
                case 144: p.reverb.lowCutHz = v; break;
                case 145: p.reverb.highCutHz = v; break;
                case 146: p.reverb.width = v / 100.0; break;
                case 147: p.reverb.duckDb = v; break;
                case 148: p.reverb.high = v >= 0.5; break;
                default:
                    if (i >= 87 && i < 87 + 5 * aether::Harmony::kVoices) // a voice's five
                    {
                        aether::Harmony::Voice &h = p.harmony.voice[(size_t)((i - 87) / 5)];
                        switch ((i - 87) % 5)
                        {
                        case 0: h.state = (int)std::lround(v); break;
                        case 1: h.interval = (int)std::lround(v); break;
                        case 2: h.levelDb = v; break;
                        case 3: h.pan = v / 100.0; break;
                        default: h.cents = v; break;
                        }
                        break;
                    }
                    if (i >= 13 && i <= 23) { p.tune.note[i - 12] = v >= 0.5; break; } // the custom scale's notes 1 … 11
                    return;
                }
                mChain.setParams(p);
            }

        private:
            Aether mChain;
        };
    }

    namespace instrument
    {
        DeviceType aether()
        {
            // REQ-aether-1 (user request 2026-12-21: "now make me Arstro Aether / this will be a filter use for vocal")
            DeviceType t;
            t.name = "aether"; t.label = "Aether"; t.kind = DeviceKind::Effect;
            t.summary = "A vocal chain in one device, in two modes — Realtime (nothing looks ahead) and Full (look-ahead "
                        "inside one fixed delay a host compensates). Built so far: a gate that closes between phrases, Tune, which pulls each note onto a key's scale, De-ess, which turns \"s\" and \"sh\" down, an EQ of a low cut, body, presence and air, Compress, which evens loud and quiet, Warmth, a soft saturation, Chorus, a doubled, wider voice added beside it, Harmony, up to eight voices at intervals of Tune's key and scale, Delay, echoes in the song's time, and Reverb, a plate, a room, a hall or a chamber around it all.";
            t.params = {choice("mode", "Mode", {"realtime", "full"}, 0),
                        // the Gate (REQ-aether-15)
                        choice("gate.on", "On", {"off", "on"}, 1),               num("gate.amount", "Amount", "", 0, 1, 0.6),
                        num("gate.threshold", "Threshold", "dB", -80, 0, -45),   num("gate.range", "Range", "dB", -60, 0, -24),
                        num("gate.attack", "Attack", "ms", 0.1, 50, 1, true),    num("gate.hold", "Hold", "ms", 0, 500, 60),
                        num("gate.release", "Release", "ms", 10, 1000, 150, true), num("gate.lookahead", "Look-ahead", "ms", 0, 10, 3),
                        // Tune (REQ-aether-18) — 9 … 33
                        choice("tune.on", "On", {"off", "on"}, 1), num("tune.amount", "Amount", "", 0, 1, 0.7),
                        choice("tune.key", "Key", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 0),
                        choice("tune.scale", "Scale", {"major", "minor", "harmonic minor", "dorian", "mixolydian", "major pentatonic", "minor pentatonic", "blues", "chromatic", "custom"}, 0)};
            // the custom scale: the notes 1 … 11 semitones above the key (the key's own is always in); the major scale to begin
            for (int i = 1; i < 12; ++i)
                t.params.push_back(choice("tune.note" + std::to_string(i), "Note +" + std::to_string(i), {"off", "on"}, aether::Tune::Params().note[i] ? 1 : 0));
            for (const auto &p : {num("tune.speed", "Retune speed", "ms", 0, 400, 25), num("tune.humanize", "Humanize", "%", 0, 100, 20),
                                  num("tune.vibrato", "Keep vibrato", "%", 0, 100, 70), num("tune.transpose", "Transpose", "st", -12, 12, 0, false, true),
                                  num("tune.fine", "Fine tune", "ct", -100, 100, 0), num("tune.reference", "Reference A", "Hz", 425, 455, 440),
                                  choice("tune.range", "Voice", {"auto", "low", "middle", "high"}, 0), choice("tune.formant", "Keep formant", {"off", "keep"}, 1),
                                  num("tune.formantshift", "Formant shift", "st", -12, 12, 0), choice("tune.tracking", "Tracking", {"fast", "fine"}, 1)})
                t.params.push_back(p);
            // De-ess (REQ-aether-19) — 34 … 41
            for (const auto &p : {choice("deess.on", "On", {"off", "on"}, 1), num("deess.amount", "Amount", "", 0, 1, 0.6),
                                  num("deess.frequency", "Frequency", "Hz", 3000, 12000, 7000, true), num("deess.threshold", "Threshold", "dB", -60, 0, -28),
                                  num("deess.range", "Range", "dB", 0, 24, 8), choice("deess.band", "Band", {"split", "wide"}, 0),
                                  choice("deess.listen", "Listen", {"off", "on"}, 0), num("deess.lookahead", "Look-ahead", "ms", 0, 5, 2)})
                t.params.push_back(p);
            // the EQ (REQ-aether-20) — 42 … 52
            for (const auto &p : {choice("eq.on", "On", {"off", "on"}, 1), num("eq.amount", "Amount", "", 0, 1, 1),
                                  num("eq.lowcut", "Low cut", "Hz", 20, 400, 90, true), choice("eq.slope", "Slope", {"12 dB", "24 dB", "48 dB"}, 1),
                                  num("eq.body", "Body", "Hz", 80, 600, 220, true), num("eq.bodygain", "Body gain", "dB", -15, 15, 1.5),
                                  num("eq.presence", "Presence", "Hz", 1000, 6000, 3200, true), num("eq.presencegain", "Presence gain", "dB", -15, 15, 2.5),
                                  num("eq.air", "Air", "Hz", 6000, 18000, 11000, true), num("eq.airgain", "Air gain", "dB", -15, 15, 3),
                                  choice("eq.linear", "Linear phase", {"off", "on"}, 0)})
                t.params.push_back(p);
            // Compress (REQ-aether-21) — 53 … 63
            for (const auto &p : {choice("comp.on", "On", {"off", "on"}, 1), num("comp.amount", "Amount", "", 0, 1, 0.55),
                                  num("comp.threshold", "Threshold", "dB", -60, 0, -20), num("comp.ratio", "Ratio", ":1", 1, 20, 3, true),
                                  num("comp.attack", "Attack", "ms", 0.1, 100, 8, true), num("comp.release", "Release", "ms", 10, 1000, 120, true),
                                  num("comp.knee", "Knee", "dB", 0, 24, 6), num("comp.makeup", "Makeup", "dB", 0, 24, 4),
                                  choice("comp.style", "Style", {"clean", "opto", "vintage"}, 0), num("comp.mix", "Mix", "%", 0, 100, 100),
                                  num("comp.lookahead", "Look-ahead", "ms", 0, 10, 3)})
                t.params.push_back(p);
            // Warmth (REQ-aether-22) — 64 … 70
            for (const auto &p : {choice("warm.on", "On", {"off", "on"}, 1), num("warm.amount", "Amount", "", 0, 1, 0.3),
                                  choice("warm.type", "Type", {"tape", "tube", "soft clip"}, 0), num("warm.drive", "Drive", "dB", 0, 24, 6),
                                  num("warm.tone", "Tone", "%", 0, 100, 50), num("warm.mix", "Mix", "%", 0, 100, 60),
                                  choice("warm.oversampling", "Oversampling", {"2x", "4x", "8x"}, 1)})
                t.params.push_back(p);
            // Chorus, a send (REQ-aether-23) — 71 … 78
            for (const auto &p : {choice("chorus.on", "On", {"off", "on"}, 1), num("chorus.send", "Send", "", 0, 1, 0.25),
                                  choice("chorus.voices", "Voices", {"2 voices", "4 voices", "6 voices"}, 0), num("chorus.rate", "Rate", "Hz", 0.05, 5, 0.6, true),
                                  num("chorus.depth", "Depth", "%", 0, 100, 35), num("chorus.delay", "Delay time", "ms", 5, 40, 14),
                                  num("chorus.width", "Width", "%", 0, 100, 100), num("chorus.lowcut", "Low cut", "Hz", 20, 800, 200, true)})
                t.params.push_back(p);
            // Harmony, a send (REQ-aether-24) — 79 … 126: its own eight, then five for each of eight voices
            for (const auto &p : {choice("harmony.on", "On", {"off", "on"}, 0), num("harmony.send", "Send", "", 0, 1, 0.5),
                                  num("harmony.humanize", "Humanize", "%", 0, 100, 30), num("harmony.timing", "Timing spread", "ms", 0, 60, 12),
                                  choice("harmony.formant", "Keep formant", {"off", "keep"}, 1), num("harmony.formantshift", "Formant shift", "st", -12, 12, 0),
                                  num("harmony.lowcut", "Low cut", "Hz", 20, 800, 160, true), num("harmony.width", "Width", "%", 0, 100, 100)})
                t.params.push_back(p);
            const auto usual = aether::Harmony::usual();
            for (int i = 0; i < aether::Harmony::kVoices; ++i)
            {
                const auto &h = usual[(size_t)i];
                const std::string at = "harmony.v" + std::to_string(i + 1) + ".", is = "Voice " + std::to_string(i + 1);
                t.params.push_back(choice(at + "on", is, {"off", "on", "muted"}, h.state));
                t.params.push_back(num(at + "interval", is + " interval", "steps", -14, 14, h.interval, false, true)); // of the scale: 2 = a 3rd
                t.params.push_back(num(at + "level", is + " level", "dB", -24, 6, h.levelDb));
                t.params.push_back(num(at + "pan", is + " pan", "", -100, 100, 100.0 * h.pan));
                t.params.push_back(num(at + "detune", is + " detune", "ct", -50, 50, h.cents));
            }
            // Delay, a send (REQ-aether-25) — 127 … 137
            for (const auto &p : {choice("delay.on", "On", {"off", "on"}, 0), num("delay.send", "Send", "", 0, 1, 0.35),
                                  choice("delay.sync", "Tempo sync", {"off", "on"}, 1), choice("delay.note", "Note", {"1/16", "1/8", "1/8 dot", "1/4", "1/4 dot", "1/2"}, 2),
                                  num("delay.time", "Free time", "ms", 20, 2000, 375, true), num("delay.feedback", "Feedback", "%", 0, 95, 45),
                                  choice("delay.pingpong", "Ping-pong", {"off", "on"}, 1), num("delay.width", "Width", "%", 0, 100, 80),
                                  num("delay.lowcut", "Low cut", "Hz", 20, 1000, 250, true), num("delay.highcut", "High cut", "Hz", 1000, 18000, 6000, true),
                                  num("delay.duck", "Duck", "dB", 0, 24, 6)})
                t.params.push_back(p);
            // Reverb, a send (REQ-aether-26) — 138 … 148
            for (const auto &p : {choice("reverb.on", "On", {"off", "on"}, 0), num("reverb.send", "Send", "", 0, 1, 0.5),
                                  choice("reverb.type", "Type", {"plate", "room", "hall", "chamber"}, 0), num("reverb.size", "Size", "%", 0, 100, 55),
                                  num("reverb.decay", "Decay", "s", 0.2, 10, 2.2, true), num("reverb.predelay", "Pre-delay", "ms", 0, 200, 30),
                                  num("reverb.lowcut", "Low cut", "Hz", 20, 1000, 220, true), num("reverb.highcut", "High cut", "Hz", 1000, 18000, 8000, true),
                                  num("reverb.width", "Width", "%", 0, 100, 100), num("reverb.duck", "Duck", "dB", 0, 24, 3),
                                  choice("reverb.quality", "Quality", {"normal", "high"}, 1)})
                t.params.push_back(p);
            t.groupLabels = {{"", "Aether"}, {"gate", "Gate"}, {"tune", "Tune"}, {"deess", "De-ess"}, {"eq", "EQ"}, {"comp", "Compress"}, {"warm", "Warmth"}, {"chorus", "Chorus"}, {"harmony", "Harmony"}, {"delay", "Delay"}, {"reverb", "Reverb"}};
            t.readings = {{"gate.level", "Gate level", "dB"}, {"gate.gain", "Gate gain", "dB"},
                          {"tune.pitch", "Sung note", "MIDI"}, {"tune.target", "Aimed note", "MIDI"}, {"tune.confidence", "Pitch confidence", ""},
                          {"deess.level", "Sibilance level", "dB"}, {"deess.reduction", "Sibilance reduction", "dB"},
                          {"comp.level", "Compressor level", "dB"}, {"comp.reduction", "Compressor reduction", "dB"}};
            t.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<AetherDevice>(self); };
            return t;
        }
    }
}
