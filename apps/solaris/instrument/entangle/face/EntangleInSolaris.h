#pragma once
/*
 *  Entangle in Solaris: its face's access over the song's grammar and its parameter menus (R-UI-31).
 *
 *  Included by app/widgets/DevicePanel.cpp ONLY — the panel's friend: it reads the panel's model and sends its command
 *  lines. Kept beside the instrument's face so everything Solaris has of the instrument is in this folder.
 */
#include "widgets/DevicePanel.h"
#include "widgets/ParamFormat.h"
#include "entangle/face/EntangleEditor.h"
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    using artboard::Point;
    using paramfmt::storeText;

    /** R-UI-31: Entangle's face edits the song's device — each step ONE `set` line of what it moved; a control
     *  right-clicked opens the shared parameter menu (R-WIN-3). */
    class SolarisEntangleAccess : public EntangleAccess
    {
    public:
        explicit SolarisEntangleAccess(DevicePanel &p) : mP(p) {}
        double value(const std::string &param) const override
        {
            if (const auto *d = mP.model())
                for (const auto &pm : d->params)
                    if (pm.name == param) return pm.value;
            return 0.0;
        }
        void set(const std::vector<std::pair<std::string, double>> &values) override
        {
            if (!mP.onCommand || values.empty()) return;
            std::string line = "set";
            for (const auto &kv : values) line += " " + mP.mDevice + "." + kv.first + "=" + storeText(kv.second, false);
            mP.onCommand(line);
        }
        void menu(const std::string &param, Point world) override
        {
            if (const auto *d = mP.model())
                for (const auto &pm : d->params)
                    if (pm.name == param) { mP.openParamMenuFor(pm, (int)std::lround(pm.value), world); return; }
        }

    private:
        DevicePanel &mP;
    };
}
}
