#pragma once
/*
 *  Entangle in its VST3 plugin's editor (R-UI-31; REQ-entangle-7).
 *
 *  Included by apps/solaris/plugins/InstrumentEditor.cpp ONLY: the face's values and edits through the plugin host's
 *  ParamAccess (begin / perform / end, so a host records a gesture as automation). No parameter menu in a plugin: a host
 *  offers its own.
 */
#include "InstrumentEditor.h"
#include "entangle/face/EntangleEditor.h"
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class PluginEntangleAccess : public EntangleAccess
    {
    public:
        PluginEntangleAccess(const DeviceType &t, ParamAccess &a) : mT(t), mA(a) {}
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
