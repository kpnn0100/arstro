#pragma once
/*
 *  Grand in Solaris: its face's access over the song's grammar, its readings and its parameter menus (R-UI-38).
 *
 *  Included by app/widgets/DevicePanel.cpp ONLY — the panel's friend: it reads the panel's model and sends its command
 *  lines. Kept beside the instrument's face so everything Solaris has of the instrument is in this folder.
 */
#include "widgets/DevicePanel.h"
#include "widgets/ParamFormat.h"
#include "grand/face/GrandEditor.h"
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

    /** R-UI-38: Grand's face edits the song's device — each step ONE `set` line (a microphone moved is its two values in
     *  one); what rings and what answers are the device's readings (live while the song plays); a key of the picture is a
     *  preview of the note through the strip (`note preview`, let go `note release`); a control right-clicked opens the
     *  shared parameter menu (R-WIN-3). */
    class SolarisGrandAccess : public GrandAccess
    {
    public:
        explicit SolarisGrandAccess(DevicePanel &p) : mP(p) {}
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
        void note(int key, int velocity) override
        {
            if (!mP.onCommand || mP.mStrip.empty()) return;
            if (velocity > 0) mP.onCommand("note preview " + mP.mStrip + " " + std::to_string(key) + " --vel " + std::to_string(velocity) + " --length 16");
            else mP.onCommand("note release " + mP.mStrip);
        }

    private:
        DevicePanel &mP;
    };
}
}
