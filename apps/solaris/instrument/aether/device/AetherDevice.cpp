/*
 *  Aether as a device (REQ-aether-1, -7, -9): the mode, then each module's parameters, APPENDED as the modules are built
 *  (a host stores a parameter by its place — never insert, never reorder). Names `<module>.<control>`; a module's
 *  `on` and `amount` first. The catalog offers it by calling arstro::instrument::aether().
 *
 *  Built so far: the mode, the Gate, Tune and De-ess.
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
                    io[0][i] = l;
                    if (channels > 1) io[1][i] = r;
                }
            }
            void reset() override { mChain.reset(); }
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
                default: return mChain.deess().reductionDb();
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
                default:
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
                        "inside one fixed delay a host compensates). Built so far: a gate that closes between phrases, Tune, which pulls each note onto a key's scale, and De-ess, which turns \"s\" and \"sh\" down.";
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
            t.groupLabels = {{"", "Aether"}, {"gate", "Gate"}, {"tune", "Tune"}, {"deess", "De-ess"}};
            t.readings = {{"gate.level", "Gate level", "dB"}, {"gate.gain", "Gate gain", "dB"},
                          {"tune.pitch", "Sung note", "MIDI"}, {"tune.target", "Aimed note", "MIDI"}, {"tune.confidence", "Pitch confidence", ""},
                          {"deess.level", "Sibilance level", "dB"}, {"deess.reduction", "Sibilance reduction", "dB"}};
            t.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<AetherDevice>(self); };
            return t;
        }
    }
}
