/*
 *  True Position as a device (REQ-trueposition-6): its thirteen parameters, the input averaged into its source.
 *
 *  Moved here from the DSP library's DeviceRegistry.cpp (2026-12-04, R-UI-30 amended): an instrument is one folder.
 *  The catalog (apps/solaris/instrument/Catalog.cpp, generated) offers it by calling arstro::instrument::<name>().
 */
#include "device/Device.h"
#include "device/DeviceKit.h"
#include "../dsp/TruePosition.h"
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

        /** REQ-trueposition-6: True Position as a device — the input's channels averaged into the one source it places, the
         *  two ears out (a mono host hears their average). */
        class TruePositionDevice : public Device
        {
        public:
            explicit TruePositionDevice(const DeviceType &t) : Device(t) { applyAll(); }
            void process(Sample *const *io, int channels, int frames) override
            {
                if (channels <= 0) return;
                for (int i = 0; i < frames; ++i)
                {
                    Sample x = 0.0;
                    for (int c = 0; c < channels; ++c) x += io[c][i];
                    x /= (Sample)channels;
                    Sample l = 0.0, r = 0.0;
                    mTp.process(x, l, r);
                    if (channels == 1) io[0][i] = 0.5 * (l + r);
                    else
                    {
                        io[0][i] = l;
                        io[1][i] = r;
                        for (int c = 2; c < channels; ++c) io[c][i] = 0.5 * (l + r);
                    }
                }
            }
            void reset() override { mTp.reset(); }
            const TruePosition &engine() const { return mTp; }

        protected:
            void apply(int i, double v) override
            {
                switch (i)
                {
                case 0: case 1: case 2: mTp.setRoomSize(i, v); break;
                case 3: case 4: case 5: mTp.setSourcePosition(i - 3, v); break;
                case 6: mTp.setDry(v); break;
                case 7: mTp.setWet(v); break;
                case 8: mTp.setReverb(v); break;
                case 9: mTp.setDecayMs(v); break;
                case 10: mTp.setLowCut(v); break;
                case 11: mTp.setHighCut(v); break;
                default: mTp.setKeepGain(v >= 0.5); break;
                }
            }

        private:
            TruePosition mTp;
        };

    }

    namespace instrument
    {
        DeviceType trueposition()
        {
        DeviceType tp;
        tp.name = "trueposition"; tp.label = "True Position"; tp.kind = DeviceKind::Effect;
        tp.summary = "A sound placed in a room: heard by two ears at the room's centre — straight from where it is, from its "
                     "six images in the walls, and through a reverb — each path delayed by its length over the speed of "
                     "sound, quieter by its distance and shadowed by the head.";
        tp.params = {num("room.x", "Width", "m", 1, 40, 2), num("room.y", "Height", "m", 1, 40, 2), num("room.z", "Depth", "m", 1, 40, 2),
                     num("source.x", "Left / Right", "", -1, 1, 0.6), num("source.y", "Down / Up", "", -1, 1, 0.6),
                     num("source.z", "Back / Front", "", -1, 1, 0.6),
                     num("mix.dry", "Dry", "", 0, 1, 1), num("mix.wet", "Wet", "", 0, 1, 0.5),
                     num("reverb.mix", "Reverb", "", 0, 1, 0.5), num("reverb.decay", "Decay", "ms", 1000, 6000, 1000),
                     num("cut.low", "Low Cut", "Hz", 20, 10000, 200, true), num("cut.high", "High Cut", "Hz", 10000, 20000, 19000, true),
                     choice("keepgain", "Keep Gain", {"off", "on"}, 0)};
        tp.groupLabels = {{"room", "Room"}, {"source", "Source"}, {"mix", "Mix"}, {"reverb", "Reverb"}, {"cut", "Cut"}, {"", "Gain"}};
        tp.create = [](const DeviceType &self) -> std::unique_ptr<Device> { return std::make_unique<TruePositionDevice>(self); };
            return tp;
        }
    }
}
