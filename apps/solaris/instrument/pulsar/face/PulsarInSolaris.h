#pragma once
/*
 *  Pulsar in Solaris: its deck's host over the song's grammar (R-UI-25).
 *
 *  Included by app/widgets/DevicePanel.cpp ONLY — the panel's friend: it reads the panel's model and sends its command
 *  lines. Kept beside the instrument's face so everything Solaris has of the instrument is in this folder.
 */
#include "widgets/DevicePanel.h"
#include "widgets/ParamFormat.h"
#include "pulsar/face/PulsarDeck.h"
#include "widgets/AnalogFace.h"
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

    /** R-UI-25: Pulsar's deck in Solaris — the standalone's own, its acts the song's grammar: a key a preview of the note
     *  through the strip (`note preview`, let go `note release`), a preset `preset load` / `preset save` (R-PRESET-1, -4),
     *  a name asked in the rename field; the tempo the song's, the level the strip's meter. */
    class SolarisPulsarHost : public PulsarHost
    {
    public:
        explicit SolarisPulsarHost(DevicePanel &p) : mP(p) {}
        void note(int pitch, int velocity) override
        {
            if (!mP.onCommand || mP.mStrip.empty()) return;
            if (velocity > 0) mP.onCommand("note preview " + mP.mStrip + " " + std::to_string(pitch) + " --vel " + std::to_string(velocity) + " --length 16");
            else mP.onCommand("note release " + mP.mStrip);
        }
        double tempo() const override { return mP.mModel.bpm; }
        double level() const override
        {
            for (const auto &s : mP.mModel.strips)
                if (s.id == mP.mStrip) return std::max(s.peak[0], s.peak[1]);
            return 0.0;
        }
        std::vector<PulsarPreset> presets() const override
        {
            std::vector<PulsarPreset> v;
            for (const auto &x : mP.mModel.presets)
                if (x.type == "pulsar")
                {
                    PulsarPreset q;
                    q.name = x.name;
                    q.category = x.category;
                    q.factory = x.factory;
                    q.init = x.name == "Init";
                    v.push_back(q);
                }
            return v;
        }
        bool loadPreset(const PulsarPreset &p, std::string &shown, std::string &err) override
        {
            shown = p.name;
            if (mP.onCommand && mP.onCommand("preset load " + mP.mDevice + " \"" + p.name + "\"")) return true;
            err = "refused";
            return false;
        }
        bool savePreset(const std::string &name, bool replace, std::string &err) override
        {
            if (mP.onCommand && mP.onCommand("preset save " + mP.mDevice + " \"" + name + "\"" + (replace ? " --replace" : ""))) return true;
            err = "not saved";
            return false;
        }
        bool askName(const std::string &suggest, std::function<void(const std::string &)> done) override
        {
            if (!mP.onRename) return false;
            const AnalogFace *f = mP.face();
            const Rect bar = f ? f->presetRect(0) : Rect{};
            Point at{bar.x + (f ? f->x.value() : 0.0), bar.bottom() + (f ? f->y.value() : 0.0)};
            const Point world = mP.worldTransform().apply(at);
            mP.onRename(suggest.empty() ? std::string("My Sound") : suggest, world, std::move(done));
            return true;
        }
        std::string startName() const override
        {
            if (const auto *d = mP.model())
                for (const auto &pm : d->params)
                    if (pm.value != pm.def) return "Edited";
            return "Init";
        }

    private:
        DevicePanel &mP;
    };
}
}
