#pragma once
/*
 *  Prism in its VST3 plugin's editor (R-UI-29; Prism's plugin, REQ-prism-8).
 *
 *  Included by apps/solaris/plugins/InstrumentEditor.cpp ONLY: the face's values and edits through the plugin host's
 *  ParamAccess (begin / perform / end, so a host records a gesture as automation). In a plugin there is no song: no
 *  addresses beyond the parameter's own name, no formulas, no parameter menu (a host offers its own), and the
 *  spectrum is not drawn — the editor holds no handle on the processor's device (an open item).
 */
#include "InstrumentEditor.h"
#include "prism/face/PrismEditor.h"
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class PluginPrismAccess : public PrismAccess
    {
    public:
        PluginPrismAccess(const DeviceType &t, ParamAccess &a) : mT(t), mA(a) {}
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
