/*
 *  Aether as a device (REQ-aether-1, -7, -9): the mode, then each module's parameters, APPENDED as the modules are built
 *  (a host stores a parameter by its place — never insert, never reorder). Names `<module>.<control>`; a module's
 *  `on` and `amount` first. The catalog offers it by calling arstro::instrument::aether().
 *
 *  Built so far: the mode and the Gate.
 */
#include "device/Device.h"
#include "device/DeviceKit.h"
#include "../dsp/Aether.h"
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
            double reading(int i) const override { return i == 0 ? mChain.gate().levelDb() : mChain.gate().gainDb(); }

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
                default: return;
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
                        "inside one fixed delay a host compensates). Built so far: a gate that closes between phrases.";
            t.params = {choice("mode", "Mode", {"realtime", "full"}, 0),
                        // the Gate (REQ-aether-15)
                        choice("gate.on", "On", {"off", "on"}, 1),               num("gate.amount", "Amount", "", 0, 1, 0.6),
                        num("gate.threshold", "Threshold", "dB", -80, 0, -45),   num("gate.range", "Range", "dB", -60, 0, -24),
                        num("gate.attack", "Attack", "ms", 0.1, 50, 1, true),    num("gate.hold", "Hold", "ms", 0, 500, 60),
                        num("gate.release", "Release", "ms", 10, 1000, 150, true), num("gate.lookahead", "Look-ahead", "ms", 0, 10, 3)};
            t.groupLabels = {{"", "Aether"}, {"gate", "Gate"}};
            t.readings = {{"gate.level", "Gate level", "dB"}, {"gate.gain", "Gate gain", "dB"}};
            t.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<AetherDevice>(self); };
            return t;
        }
    }
}
