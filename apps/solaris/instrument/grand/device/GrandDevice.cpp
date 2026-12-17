/*
 *  Grand as a device (REQ-grand-10): the piano's twenty-six parameters — every one a number a formula or an automation
 *  lane can move, the sustain pedal among them (a Device has no controller 64: `pedal.sustain` IS the pedal). The catalog
 *  offers it by calling arstro::instrument::grand().
 */
#include "device/Device.h"
#include "device/DeviceKit.h"
#include "../dsp/Grand.h"
#include <atomic>
#include <cmath>
#include <memory>

namespace arstro
{
    namespace
    {
        using namespace devicekit;

        class GrandDevice : public Device
        {
        public:
            explicit GrandDevice(const DeviceType &t) : Device(t) { applyAll(); }
            void process(Sample *const *io, int channels, int frames) override
            {
                mGrand.process(io, channels, frames);
                // REQ-grand-14: what its face draws, kept where any thread may read it
                double v[kReadings];
                v[0] = mGrand.lastKey();
                v[1] = (double)mGrand.strikes();
                v[2] = mGrand.lastContactTime() * 1000.0;
                v[3] = mGrand.lastPeakForce();
                v[4] = 20.0 * std::log10(0.5 * mGrand.boardLevel() + 1e-6);
                mGrand.soundingKeys(v[5], v[6]);
                mGrand.answeringKeys(v[7], v[8]);
                for (int i = 0; i < kReadings; ++i) mReading[i].store(v[i], std::memory_order_relaxed);
            }
            double reading(int i) const override { return i >= 0 && i < kReadings ? mReading[i].load(std::memory_order_relaxed) : 0.0; }
            void noteOn(int note, int velocity) override { mGrand.noteOn(note, velocity); }
            void noteOff(int note) override { mGrand.noteOff(note); }
            void allNotesOff() override { mGrand.allNotesOff(); }
            void reset() override { mGrand.reset(); }
            int activeVoices() const override { return mGrand.activeVoices(); }

        protected:
            void apply(int i, double v) override
            {
                Grand::Params p = mGrand.params();
                switch (i)
                {
                case 0: p.volumeDb = v; break;
                case 1: p.tuneHz = v; break;
                case 2: p.dynamics = v; break;
                case 3: p.hardness = v; break;
                case 4: p.hammerMass = v; break;
                case 5: p.felt = v; break;
                case 6: p.strike = v; break;
                case 7: p.knock = v; break;
                case 8: p.unison = v; break;
                case 9: p.stretch = v; break;
                case 10: p.stiffness = v; break;
                case 11: p.sustain = v; break;
                case 12: p.damping = v; break;
                case 13: p.bloom = v; break;
                case 14: p.impedance = v; break;
                case 15: p.ring = v; break;
                case 16: p.resonance = v; break;
                case 17: p.width = v; break;
                case 18: p.pedal = v; break;
                case 19: p.soft = v; break;
                case 20: p.damperTime = v; break;
                case 21: p.micHeight = v; break;
                case 22: p.micLeftAlong = v; break;
                case 23: p.micLeftAcross = v; break;
                case 24: p.micRightAlong = v; break;
                default: p.micRightAcross = v; break;
                }
                mGrand.setParams(p);
            }

        private:
            static constexpr int kReadings = 9;
            Grand mGrand;
            std::atomic<double> mReading[kReadings] = {};
        };
    }

    namespace instrument
    {
        DeviceType grand()
        {
            // REQ-grand-1 (user request 2026-12-13: "make me physical base piano that can replicate true sound of grand
            // pino")
            DeviceType t;
            t.name = "grand"; t.label = "Grand"; t.kind = DeviceKind::Instrument;
            t.summary = "A grand piano computed from its physics: felt hammers solved against stiff strings, unison strings "
                        "coupled through the bridge (two-stage decay, beating), a soundboard of bending modes, dampers, the "
                        "sustain pedal and the strings that answer it. Nothing is sampled. A new value is heard from the "
                        "next note struck; the pedals and the volume at once.";
            t.params = {num("volume", "Volume", "dB", -40, 12, 0),
                        num("tune", "Tuning", "Hz", 415, 466, 440),
                        num("dynamics", "Dynamics", "", 0.25, 2, 1),
                        num("hammer.hardness", "Hardness", "", 0.1, 10, 1, true),
                        num("hammer.mass", "Mass", "", 0.5, 2, 1, true),
                        num("hammer.felt", "Felt Loss", "", 0, 3, 1),
                        num("hammer.strike", "Strike Point", "", 0.5, 2, 1, true),
                        num("hammer.knock", "Knock", "", 0, 4, 1),
                        num("string.unison", "Unison Width", "", 0, 5, 1),
                        num("string.stretch", "Stretch", "", 0, 2, 1),
                        num("string.stiffness", "Stiffness", "", 0.1, 10, 1, true),
                        num("string.sustain", "Sustain", "", 0.25, 4, 1, true),
                        num("string.damping", "High Loss", "", 0.1, 10, 1, true),
                        num("string.bloom", "Bloom", "", 0, 3, 1),
                        num("board.impedance", "Impedance", "", 0.25, 4, 1, true),
                        num("board.ring", "Ring", "", 0.25, 4, 1, true),
                        num("board.resonance", "Sympathetic", "", 0, 2, 1),
                        num("board.width", "Width", "", 0, 1, 1),
                        num("pedal.sustain", "Sustain Pedal", "", 0, 1, 0),
                        num("pedal.soft", "Una Corda", "", 0, 1, 0),
                        num("pedal.damper", "Damper Time", "", 0.25, 4, 1, true),
                        // REQ-grand-13 (the user, 2026-12-13: "also can we add microphone position") — appended
                        num("mic.height", "Height", "m", 0, 0.5, 0),
                        num("mic.lalong", "Left Along", "", 0, 1, 0.55),
                        num("mic.lacross", "Left Across", "", 0, 1, 0.30),
                        num("mic.ralong", "Right Along", "", 0, 1, 0.45),
                        num("mic.racross", "Right Across", "", 0, 1, 0.70)};
            t.groupLabels = {{"", "Grand"}, {"hammer", "Hammer"}, {"string", "Strings"}, {"board", "Soundboard"}, {"pedal", "Pedals"}, {"mic", "Microphones"}};
            // REQ-grand-14: what the face draws — the last blow, and which strings ring (a bit a key: bit 0 = A0;
            // `low` keys 21…64, `high` 65…108)
            t.readings = {{"key", "Key", ""}, {"strikes", "Strikes", ""}, {"contact", "Contact", "ms"}, {"force", "Force", "N"},
                          {"level", "Level", "dB"}, {"sounding.low", "Sounding (low keys)", ""}, {"sounding.high", "Sounding (high keys)", ""},
                          {"answering.low", "Answering (low keys)", ""}, {"answering.high", "Answering (high keys)", ""}};
            t.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<GrandDevice>(self); };
            return t;
        }
    }
}
