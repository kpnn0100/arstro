#pragma once
/*
 *  Prism in Solaris: its face's access over the song's grammar, its spectrum and its parameter menus (R-UI-29).
 *
 *  Included by app/widgets/DevicePanel.cpp ONLY — the panel's friend: it reads the panel's model and sends its command
 *  lines. Kept beside the instrument's face so everything Solaris has of the instrument is in this folder.
 */
#include "widgets/DevicePanel.h"
#include "widgets/ParamFormat.h"
#include "prism/face/PrismEditor.h"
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

    /** R-UI-29: Prism's face edits the song's device — each step ONE `set` line of what it moved; a parameter's address
     *  is the song's (`dv_3.band7.gain`), what it is bound to the model's bindings', its spectrum the playing engine's. */
    class SolarisPrismAccess : public PrismAccess
    {
    public:
        explicit SolarisPrismAccess(DevicePanel &p) : mP(p) {}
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
        bool spectrum(float *db, int points) const override { return mP.readSpectrum && mP.readSpectrum(mP.mDevice, db, points); }
        std::string address(const std::string &param) const override { return mP.mDevice + "." + param; }
        std::string bound(const std::string &param) const override
        {
            const std::string a = address(param);
            for (const auto &b : mP.mModel.bindings)
                if (b.address == a) return b.formula;
            return std::string();
        }
        void menu(const std::string &param, Point world) override
        {
            if (const auto *d = mP.model())
                for (const auto &pm : d->params)
                    if (pm.name == param) { mP.openParamMenuFor(pm, (int)std::lround(pm.value), world); return; }
        }
        bool live(const std::string &param, double &value) const override
        {
            const std::string a = address(param);
            for (const auto &b : mP.mModel.bindings)
                if (b.address == a && b.ok) { value = b.live; return true; }
            return false;
        }

    private:
        DevicePanel &mP;
    };
}
}
