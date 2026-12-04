#pragma once
/*
 *  Drum Factory in its VST3 plugin's editor (R-UI-24, R-VST-11).
 *
 *  Included by apps/solaris/plugins/InstrumentEditor.cpp ONLY: the face's values and edits through the plugin host's
 *  ParamAccess (begin / perform / end, so a host records a gesture as automation).
 */
#include "InstrumentEditor.h"
#include "drumfactory/face/DrumFactoryEditor.h"
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    /** R-UI-24: Drum Factory's face over the plugin's parameters and its sound — a value by its registry name, an
     *  edit the host's (begin, perform, end), a drawn sound the controller's (and its root, one more edit). */
    class PluginDrumAccess : public DrumAccess
    {
    public:
        PluginDrumAccess(const DeviceType &t, ParamAccess &a) : mT(t), mA(a) {}
        double value(const std::string &p) const override { const int i = mT.paramIndex(p); return i >= 0 ? mA.value(i) : 0.0; }
        void set(const std::string &p, double v) override
        {
            const int i = mT.paramIndex(p);
            if (i < 0) return;
            mA.begin(i);
            mA.perform(i, v);
            mA.end(i);
        }
        const std::vector<float> &sample() const override { const auto *s = mA.sample(); return s ? *s : mEmpty; }
        double sampleRate() const override { return mA.sampleRate(); }
        int sampleRevision() const override { return mA.sampleRevision(); }
        void commit(const std::vector<float> &mono, double rate, int root) override
        {
            mA.setSample(mono, rate);
            if ((int)std::lround(value("root")) != root) set("root", root);
        }
        void play(int pitch, int velocity) override { mA.play(pitch, velocity); }

    private:
        const DeviceType &mT;
        ParamAccess &mA;
        std::vector<float> mEmpty;
    };
}
}
