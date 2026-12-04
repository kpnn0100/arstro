#pragma once
/*
 *  True Position in its VST3 plugin's editor (R-UI-28).
 *
 *  Included by apps/solaris/plugins/InstrumentEditor.cpp ONLY: the face's values and edits through the plugin host's
 *  ParamAccess (begin / perform / end, so a host records a gesture as automation).
 */
#include "InstrumentEditor.h"
#include "trueposition/face/TruePositionEditor.h"
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    /** R-UI-28: True Position's face edits the plugin's parameters — each value one begin / perform / end, so a host
     *  records the gesture as automation. */
    class PluginPositionAccess : public PositionAccess
    {
    public:
        PluginPositionAccess(const DeviceType &t, ParamAccess &a) : mT(t), mA(a) {}
        double value(const std::string &p) const override { const int i = mT.paramIndex(p); return i >= 0 ? mA.value(i) : 0.0; }
        void set(const std::vector<std::pair<std::string, double>> &values) override
        {
            for (const auto &kv : values)
            {
                const int i = mT.paramIndex(kv.first);
                if (i < 0) continue;
                mA.begin(i);
                mA.perform(i, kv.second);
                mA.end(i);
            }
        }

    private:
        const DeviceType &mT;
        ParamAccess &mA;
    };
}
}
