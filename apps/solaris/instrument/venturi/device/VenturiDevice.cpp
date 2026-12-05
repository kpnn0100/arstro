/*
 *  Venturi as a device (REQ-venturi-6): eleven parameters — Fruity Compressor's set (the song uses it sixteen times) with
 *  what Pro-C 2 adds — and a key input: Solaris hands another strip's sound in through `setKey` (R-MIX-15). The catalog
 *  offers it by calling arstro::instrument::venturi().
 */
#include "device/Device.h"
#include "device/DeviceKit.h"
#include "../dsp/Venturi.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
    namespace
    {
        using namespace devicekit;

        class VenturiDevice : public Device
        {
        public:
            explicit VenturiDevice(const DeviceType &t) : Device(t) { applyAll(); }
            void setKey(const Sample *const *key, int channels) override { mKey = key; mKeyChannels = key ? channels : 0; }
            void process(Sample *const *io, int channels, int frames) override
            {
                if (channels <= 0) return;
                for (int i = 0; i < frames; ++i)
                {
                    Sample k = 0.0; // (V1) the key: the louder of its channels; none handed in — silence
                    for (int c = 0; c < mKeyChannels; ++c) k = std::max(k, std::fabs(mKey[c][i]));
                    Sample l = io[0][i], r = channels > 1 ? io[1][i] : l;
                    mComp.process(l, r, k);
                    io[0][i] = l;
                    if (channels > 1) io[1][i] = r;
                }
                mKey = nullptr; // valid for this block only
                mKeyChannels = 0;
            }
            void reset() override { mComp.reset(); }
            double reading(int i) const override { return i == 0 ? mComp.reductionDb() : mComp.levelDb(); } // what its face draws

        protected:
            void apply(int i, double v) override
            {
                Venturi::Params p = mComp.params();
                switch (i)
                {
                case 0: p.thresholdDb = v; break;
                case 1: p.ratio = v; break;
                case 2: p.kneeDb = v; break;
                case 3: p.attackMs = v; break;
                case 4: p.releaseMs = v; break;
                case 5: p.makeupDb = v; break;
                case 6: p.autoMakeup = v >= 0.5; break;
                case 7: p.mix = v / 100.0; break;
                case 8: p.sidechain = v >= 0.5; break;
                case 9: p.scHighPassHz = v; break;
                default: p.rms = v >= 0.5; break;
                }
                mComp.setParams(p);
            }

        private:
            Venturi mComp;
            const Sample *const *mKey = nullptr;
            int mKeyChannels = 0;
        };
    }

    namespace instrument
    {
        DeviceType venturi()
        {
            // REQ-venturi-6 (user request 2026-12-05: "now do compressor, give me design option named Venturi")
            DeviceType t;
            t.name = "venturi"; t.label = "Venturi"; t.kind = DeviceKind::Effect;
            t.summary = "A compressor: a soft-kneed curve on the louder channel's level (peak or RMS), or on another strip's "
                        "sound through a side chain and its high-pass; attack, release, makeup (or auto), and a dry/wet mix.";
            t.params = {num("threshold", "Threshold", "dB", -60, 0, -18),          num("ratio", "Ratio", ":1", 1, 20, 4, true),
                        num("knee", "Knee", "dB", 0, 24, 6),                        num("attack", "Attack", "ms", 0.05, 200, 10, true),
                        num("release", "Release", "ms", 5, 2000, 120, true),        num("makeup", "Makeup", "dB", -12, 24, 0),
                        choice("auto", "Auto Makeup", {"off", "on"}, 1),            num("mix", "Mix", "%", 0, 100, 100),
                        choice("sidechain", "Side Chain", {"off", "on"}, 0),        num("schp", "SC High-pass", "Hz", 20, 500, 80, true),
                        choice("detector", "Detector", {"peak", "rms"}, 0)};
            t.groupLabels = {{"", "Venturi"}};
            t.takesKey = true;
            t.readings = {{"reduction", "Reduction", "dB"}, {"level", "Level", "dB"}};
            t.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<VenturiDevice>(self); };
            return t;
        }
    }
}
