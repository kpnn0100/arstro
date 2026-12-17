#pragma once
/*
 *  Grand in its VST3 plugin's editor (R-UI-38; REQ-grand-15).
 *
 *  Included by apps/solaris/plugins/InstrumentEditor.cpp ONLY: the face's values and edits through the plugin host's
 *  ParamAccess (begin / perform / end, so a host records a gesture as automation). No readings in a plugin (the editor
 *  holds no handle on the processor's device): a key clicked is DRAWN by the instrument's laws and is not heard — the
 *  host plays the notes. No parameter menu (a host offers its own).
 */
#include "InstrumentEditor.h"
#include "grand/face/GrandEditor.h"
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class PluginGrandAccess : public GrandAccess
    {
    public:
        PluginGrandAccess(const DeviceType &t, ParamAccess &a) : mT(t), mA(a) {}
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
