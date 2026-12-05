#pragma once
/*
 *  Venturi in Solaris: its face's access over the song's grammar, its readings and its parameter menus (R-UI-32).
 *
 *  Included by app/widgets/DevicePanel.cpp ONLY — the panel's friend: it reads the panel's model and sends its command
 *  lines. Kept beside the instrument's face so everything Solaris has of the instrument is in this folder.
 */
#include "widgets/DevicePanel.h"
#include "widgets/ParamFormat.h"
#include "venturi/face/VenturiEditor.h"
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

    /** R-UI-32: Venturi's face edits the song's device — each step ONE `set` line; its meters are the device's readings
     *  (R-FX-17's, live while the song plays); a control right-clicked opens the shared parameter menu (R-WIN-3). */
    class SolarisVenturiAccess : public VenturiAccess
    {
    public:
        explicit SolarisVenturiAccess(DevicePanel &p) : mP(p) {}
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
        bool reading(const std::string &name, double &v) const override
        {
            if (const auto *d = mP.model())
                for (const auto &r : d->readings)
                    if (r.name == name) { v = r.value; return true; }
            return false;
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
