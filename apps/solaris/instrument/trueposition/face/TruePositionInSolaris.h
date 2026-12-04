#pragma once
/*
 *  True Position in Solaris: its face's access over the song's grammar (R-UI-28).
 *
 *  Included by app/widgets/DevicePanel.cpp ONLY — the panel's friend: it reads the panel's model and sends its command
 *  lines. Kept beside the instrument's face so everything Solaris has of the instrument is in this folder.
 */
#include "widgets/DevicePanel.h"
#include "widgets/ParamFormat.h"
#include "trueposition/face/TruePositionEditor.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    using artboard::Point;
    using artboard::Rect;
    using paramfmt::storeText;

    /** R-UI-28: True Position's face edits the song's device — each step ONE `set` line of what it moved. */
    class SolarisPositionAccess : public PositionAccess
    {
    public:
        explicit SolarisPositionAccess(DevicePanel &p) : mP(p) {}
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

    private:
        DevicePanel &mP;
    };
}
}
