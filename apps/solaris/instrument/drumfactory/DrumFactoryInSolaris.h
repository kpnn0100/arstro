#pragma once
/*
 *  Drum Factory in Solaris: its face's access over the song's grammar (R-UI-24).
 *
 *  Included by app/widgets/DevicePanel.cpp ONLY — the panel's friend: it reads the panel's model and sends its command
 *  lines. Kept beside the instrument's face so everything Solaris has of the instrument is in this folder.
 */
#include "widgets/DevicePanel.h"
#include "widgets/ParamFormat.h"
#include "drumfactory/DrumFactoryEditor.h"
#include "../../../../core/DigitalSignalProcessing/src/util/SampleText.h" // encodePcm16: the one codec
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

    /** R-UI-24: Drum Factory's face over Solaris's grammar — a value the model's, an edit one `set` line, a drawn sound
     *  ONE `device draw` line (kept as a file beside the song: undo gives the sound before), a key `note preview`. The
     *  sound is the host's decode of the device's sample; its revision moves when the model names another file. */
    class SolarisDrumAccess : public DrumAccess
    {
    public:
        explicit SolarisDrumAccess(DevicePanel &p) : mP(p) {}
        double value(const std::string &param) const override
        {
            if (const auto *d = mP.model())
                for (const auto &pm : d->params)
                    if (pm.name == param) return pm.value;
            return 0.0;
        }
        void set(const std::string &param, double v) override
        {
            if (mP.onCommand) mP.onCommand("set " + mP.mDevice + "." + param + "=" + storeText(v, false));
        }
        const std::vector<float> &sample() const override { refresh(); return mSample; }
        double sampleRate() const override { refresh(); return mRate; }
        int sampleRevision() const override { refresh(); return mRevision; }
        void commit(const std::vector<float> &mono, double rate, int root) override
        {
            if (!mP.onCommand) return;
            char r[32];
            std::snprintf(r, sizeof r, "%.0f", rate);
            mP.onCommand("device draw " + mP.mDevice + " --data " + encodePcm16(mono) + " --rate " + r + " --root " + std::to_string(root));
        }
        void play(int pitch, int velocity) override
        {
            if (mP.onCommand && !mP.mStrip.empty()) mP.onCommand("note preview " + mP.mStrip + " " + std::to_string(pitch) + " --vel " + std::to_string(std::max(1, velocity)));
        }

    private:
        void refresh() const
        {
            const auto *d = mP.model();
            const std::string file = d ? d->sample : std::string();
            if (mRead && file == mFile) return;
            mRead = true;
            mFile = file;
            mSample.clear();
            if (mP.readSample) mP.readSample(mP.mDevice, mSample, mRate);
            ++mRevision;
        }
        DevicePanel &mP;
        mutable std::vector<float> mSample;
        mutable double mRate = 48000.0;
        mutable std::string mFile;
        mutable bool mRead = false;
        mutable int mRevision = 0;
    };
}
}
