/*
 *  Drum Factory as a device (REQ-drumfactory-4): its parameters and how they reach its sound.
 *
 *  Moved here from the DSP library's DeviceRegistry.cpp (2026-12-04, R-UI-30 amended): an instrument is one folder.
 *  The catalog (apps/solaris/instrument/Catalog.cpp, generated) offers it by calling arstro::instrument::<name>().
 */
#include "device/Device.h"
#include "device/DeviceKit.h"
#include "../dsp/DrumFactory.h"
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

        // ── Drum Factory (REQ-drumfactory-4): a sample drawn by hand, played in tune ──

        const std::vector<Binding<DrumFactory::Params>> &drumFactoryBindings()
        {
            using P = DrumFactory::Params;
            static const std::vector<Binding<P>> b = [] {
                P d;
                d.root = DrumFactory::kicks()[0].root();
                std::vector<Binding<P>> v;
                v.push_back({num("root", "Root", "", 12, 96, d.root, false, true), [](P &p, double x) { p.root = (int)x; }});
                v.push_back({num("tune", "Tune", "ct", -100, 100, d.tune), [](P &p, double x) { p.tune = x; }});
                v.push_back({num("fade.start", "Fade Start", "ms", 0, 4000, d.fadeStart), [](P &p, double x) { p.fadeStart = x; }});
                v.push_back({num("fade.length", "Fade Length", "ms", 0, 4000, d.fadeLength), [](P &p, double x) { p.fadeLength = x; }});
                v.push_back({choice("fade.shape", "Fade Shape", {"smooth", "linear", "fast", "slow"}, d.fadeShape), [](P &p, double x) { p.fadeShape = (DrumFactory::FadeShape)(int)x; }});
                v.push_back({num("volume", "Volume", "dB", -60, 6, d.volumeDb), [](P &p, double x) { p.volumeDb = x; }});
                v.push_back({num("velocity", "Velocity", "", 0, 1, d.velocity), [](P &p, double x) { p.velocity = x; }});
                return v;
            }();
            return b;
        }

        class DrumFactoryDevice : public Device
        {
        public:
            explicit DrumFactoryDevice(const DeviceType &t) : Device(t), mP(mDrum.params()) { applyAll(); }
            void process(Sample *const *io, int channels, int frames) override { mDrum.render(io, channels, frames); }
            void noteOn(int n, int v) override { mDrum.noteOn(n, v); }
            void reset() override { mDrum.reset(); }
            int activeVoices() const override { return mDrum.activeVoices(); }
            void setSample(const float *x, long long frames, int channels, double rate) override
            {
                // a host's recording, made mono (the channels' mean)
                std::vector<float> mono((size_t)std::max(0LL, frames));
                for (long long i = 0; i < frames; ++i)
                {
                    double s = 0.0;
                    for (int c = 0; c < channels; ++c) s += x[(size_t)(i * channels + c)];
                    mono[(size_t)i] = (float)(s / std::max(1, channels));
                }
                mDrum.setSample(mono.data(), frames, rate);
            }
            bool sampleData(std::vector<float> &mono, double &rate) const override
            {
                mono = mDrum.sample();
                rate = mDrum.sampleRate();
                return true;
            }

        protected:
            void apply(int i, double v) override
            {
                drumFactoryBindings()[(size_t)i].set(mP, v);
                mDrum.setParams(mP);
            }

        private:
            DrumFactory mDrum;
            DrumFactory::Params mP;
        };

    }

    namespace instrument
    {
        DeviceType drumfactory()
        {
        DeviceType drumFactory; // REQ-drumfactory-4
        drumFactory.name = "drumfactory"; drumFactory.label = "Drum Factory"; drumFactory.kind = DeviceKind::Instrument;
        drumFactory.summary = "A drum you draw: one sample — drawn by hand, edited, or rendered from a kick recipe — tuned to a "
                              "root note and played resampled from it, so it sits in the song's key; a fade-out applied as it "
                              "plays; eight voices.";
        drumFactory.params = specsOf(drumFactoryBindings());
        drumFactory.takesSample = true;
        drumFactory.groupLabels = {{"", "Output"}, {"fade", "Fade"}};
        drumFactory.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<DrumFactoryDevice>(self); };
            return drumFactory;
        }
    }
}
