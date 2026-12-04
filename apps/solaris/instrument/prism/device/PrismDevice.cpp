/*
 *  Prism as a device (REQ-prism-7): mode, gain, and six parameters a band.
 *
 *  Moved here from the DSP library's DeviceRegistry.cpp (2026-12-04, R-UI-30 amended): an instrument is one folder.
 *  The catalog (apps/solaris/instrument/Catalog.cpp, generated) offers it by calling arstro::instrument::<name>().
 */
#include "device/Device.h"
#include "device/DeviceKit.h"
#include "../dsp/Prism.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
    namespace
    {
        using namespace devicekit;

        /** REQ-prism-7: Prism as a device — parameter 0 its mode, 1 its output gain, then six a band: on, shape, freq,
         *  gain, q, hears. Channels 0 and 1 are the pair it works on (one channel: all mid); any others pass. */
        class PrismDevice : public Device
        {
        public:
            explicit PrismDevice(const DeviceType &t) : Device(t) { applyAll(); }
            void process(Sample *const *io, int channels, int frames) override
            {
                if (channels <= 0) return;
                for (int i = 0; i < frames; ++i)
                {
                    Sample l = io[0][i], r = channels > 1 ? io[1][i] : l;
                    mEq.process(l, r);
                    if (channels == 1) io[0][i] = 0.5 * (l + r);
                    else
                    {
                        io[0][i] = l;
                        io[1][i] = r;
                    }
                }
            }
            void reset() override { mEq.reset(); }
            int latency() const override { return mEq.latency(); }
            std::shared_ptr<const SpectrumTap> spectrumTap() const override { return mEq.tap(); }

        protected:
            void apply(int i, double v) override
            {
                if (i == 0) { mEq.setMode(v >= 0.5 ? Prism::Fir : Prism::Iir); return; }
                if (i == 1) { mEq.setOutputDb(v); return; }
                const int band = (i - 2) / 6;
                switch ((i - 2) % 6)
                {
                case 0: mEq.setOn(band, v >= 0.5); break;
                case 1: mEq.setShape(band, (Prism::Shape)(int)std::lround(v)); break;
                case 2: mEq.setFrequency(band, v); break;
                case 3: mEq.setGainDb(band, v); break;
                case 4: mEq.setQ(band, v); break;
                default: mEq.setHears(band, (Prism::Hears)(int)std::lround(v)); break;
                }
            }

        private:
            Prism mEq;
        };

    }

    namespace instrument
    {
        DeviceType prism()
        {
        DeviceType prism;
        prism.name = "prism"; prism.label = "Prism"; prism.kind = DeviceKind::Effect;
        prism.summary = "An equaliser of up to 24 bands — bell, shelves, cuts, notch — each hearing the whole signal, its "
                        "mid or its side; worked as IIR (no latency) or as FIR (linear phase). A band is there when it is "
                        "on; every setting of every band is a parameter.";
        prism.params = {choice("mode", "Mode", {"iir", "fir"}, 0), num("gain", "Output", "dB", -24, 24, 0)};
        prism.groupLabels = {{"", "Prism"}};
        for (int b = 1; b <= Prism::kBands; ++b)
        {
            const std::string g = "band" + std::to_string(b);
            prism.params.push_back(choice(g + ".on", "On", {"off", "on"}, 0));
            prism.params.push_back(choice(g + ".shape", "Shape", {"bell", "lowshelf", "highshelf", "lowcut", "highcut", "notch"}, 0));
            prism.params.push_back(num(g + ".freq", "Frequency", "Hz", 20, 20000, 1000, true));
            prism.params.push_back(num(g + ".gain", "Gain", "dB", -24, 24, 0));
            prism.params.push_back(num(g + ".q", "Q", "", 0.1, 18, 0.7071, true));
            prism.params.push_back(choice(g + ".hears", "Hears", {"stereo", "mid", "side"}, 0));
            prism.groupLabels.push_back({g, "Band " + std::to_string(b)});
        }
        prism.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<PrismDevice>(self); };
            return prism;
        }
    }
}
