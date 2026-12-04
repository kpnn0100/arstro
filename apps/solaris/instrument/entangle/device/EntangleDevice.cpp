/*
 *  Entangle as a device (REQ-entangle-6): its twelve parameters — Fruity Reeverb 2's set, which Sugary Side uses sixteen
 *  times — and how they reach its sound. The catalog offers it by calling arstro::instrument::entangle().
 */
#include "device/Device.h"
#include "device/DeviceKit.h"
#include "../dsp/Entangle.h"
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
    namespace
    {
        using namespace devicekit;

        class EntangleDevice : public Device
        {
        public:
            explicit EntangleDevice(const DeviceType &t) : Device(t) { applyAll(); }
            void process(Sample *const *io, int channels, int frames) override
            {
                if (channels <= 0) return;
                for (int i = 0; i < frames; ++i)
                {
                    Sample l = io[0][i], r = channels > 1 ? io[1][i] : l;
                    mVerb.process(l, r);
                    if (channels == 1) io[0][i] = 0.5 * (l + r);
                    else
                    {
                        io[0][i] = l;
                        io[1][i] = r;
                    }
                }
            }
            void reset() override { mVerb.reset(); }

        protected:
            void apply(int i, double v) override
            {
                Entangle::Params p = mVerb.params();
                switch (i)
                {
                case 0: p.predelayMs = v; break;
                case 1: p.size = v / 100.0; break;
                case 2: p.diffusion = v / 100.0; break;
                case 3: p.decayS = v; break;
                case 4: p.bass = v; break;
                case 5: p.dampingHz = v; break;
                case 6: p.lowCutHz = v; break;
                case 7: p.highCutHz = v; break;
                case 8: p.width = v / 100.0; break;
                case 9: p.modulation = v / 100.0; break;
                case 10: p.dry = v / 100.0; break;
                default: p.wet = v / 100.0; break;
                }
                mVerb.setParams(p);
            }

        private:
            Entangle mVerb;
        };
    }

    namespace instrument
    {
        DeviceType entangle()
        {
            // REQ-entangle-6 (user request 2026-12-04: "now do reverb … reverb will named Entangle by arstro")
            DeviceType t;
            t.name = "entangle"; t.label = "Entangle"; t.kind = DeviceKind::Effect;
            t.summary = "A reverb: a pre-delay, twelve early reflections and an eight-line feedback delay network whose tail "
                        "rings longer in the lows (bass ×) and dies faster above the damping frequency; modulated, widened, "
                        "cut and mixed with the dry sound.";
            t.params = {num("predelay", "Pre-delay", "ms", 0, 250, 20),        num("size", "Size", "%", 0, 100, 60),
                        num("diffusion", "Diffusion", "%", 0, 100, 80),         num("decay", "Decay", "s", 0.2, 12, 2.4, true),
                        num("bass", "Bass", "x", 0.5, 2, 1.15, true),           num("damping", "Damping", "Hz", 1000, 20000, 6000, true),
                        num("lowcut", "Low Cut", "Hz", 20, 1000, 120, true),    num("highcut", "High Cut", "Hz", 2000, 20000, 14000, true),
                        num("width", "Width", "%", 0, 100, 100),                num("modulation", "Modulation", "%", 0, 100, 15),
                        num("dry", "Dry", "%", 0, 100, 100),                    num("wet", "Wet", "%", 0, 100, 30)};
            t.groupLabels = {{"", "Entangle"}};
            t.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<EntangleDevice>(self); };
            return t;
        }
    }
}
