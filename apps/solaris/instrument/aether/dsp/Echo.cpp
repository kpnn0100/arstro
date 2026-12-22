#include "Echo.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
    namespace aether
    {
        namespace
        {
            Sample glide(Sample at, Sample to, Sample by)
            {
                at += (to - at) * by;
                return std::fabs(to - at) < 1e-6 ? to : at;
            }
        }

        Sample Echo::beats(int note)
        {
            static const Sample b[kNotes] = {0.25, 0.5, 0.75, 1.0, 1.5, 2.0};
            return b[std::clamp(note, 0, kNotes - 1)];
        }

        Echo::Echo() { ensureRate(); }

        void Echo::ensureRate()
        {
            const Sample fs = AudioConfig::instance().sampleRate();
            if (fs == mRate) return;
            mRate = fs;
            const int most = (int)std::ceil(kMostMs * 0.001 * fs) + 1, fade = (int)(kMoveMs * 0.001 * fs);
            mL.resize(most, fade);
            mR.resize(most, fade);
            mStep = 1000.0 / (kSwitchMs * fs);
            mGlide = 1.0 - std::exp(-1000.0 / (kGlideMs * fs));
            time();
            reset();
        }

        void Echo::time()
        {
            Sample late = mP.sync ? beats(mP.note) * (mBeat > 0.0 ? mBeat : 0.5 * mRate) : mP.ms * 0.001 * mRate;
            while (late > mL.most()) late *= 0.5; // still on the beat
            mLate = std::max(1, (int)std::llround(late));
        }

        void Echo::setBeat(Sample samplesPerBeat)
        {
            if (samplesPerBeat == mBeat || !(samplesPerBeat > 0.0)) return;
            mBeat = samplesPerBeat;
            time();
        }

        void Echo::setParams(const Params &in)
        {
            mP = in;
            mP.send = std::clamp(mP.send, (Sample)0.0, (Sample)1.0);
            mP.note = std::clamp(mP.note, 0, kNotes - 1);
            mP.ms = std::clamp(mP.ms, (Sample)20.0, (Sample)2000.0);
            mP.feedback = std::clamp(mP.feedback, (Sample)0.0, (Sample)0.95);
            mP.width = std::clamp(mP.width, (Sample)0.0, (Sample)1.0);
            mP.lowCutHz = std::clamp(mP.lowCutHz, (Sample)20.0, (Sample)1000.0);
            mP.highCutHz = std::clamp(mP.highCutHz, (Sample)1000.0, (Sample)18000.0);
            mP.duckDb = std::clamp(mP.duckDb, (Sample)0.0, (Sample)24.0);
            time();
        }

        void Echo::reset()
        {
            mPlaced = mAwake = false;
            mIn = 0.0;
        }

        void Echo::process(Sample l, Sample r, Sample singing, Sample &toL, Sample &toR)
        {
            ensureRate();
            if (!mPlaced) { mIn = mP.on ? 1.0 : 0.0; mPlaced = true; }
            if (!mP.on && mIn == 0.0) { mAwake = false; return; }
            if (!mAwake) // it wakes as it is set, with nothing to repeat
            {
                for (int s = 0; s < 2; ++s) { mHp[s].reset(); mLp[s].reset(); }
                mL.forget();
                mR.forget();
                mL.place(mLate);
                mR.place(mLate);
                mSend = mP.send; mFeed = mP.feedback; mCross = mP.pingpong ? 1.0 : 0.0; mWidth = mP.width;
                mLow = mP.lowCutHz; mHigh = mP.highCutHz; mDuck = mP.duckDb;
                mAwake = true;
            }
            mIn = std::clamp(mIn + (mP.on ? mStep : -mStep), (Sample)0.0, (Sample)1.0);
            mSend = glide(mSend, mP.send, mGlide);
            mFeed = glide(mFeed, mP.feedback, mGlide);
            mCross = glide(mCross, mP.pingpong ? 1.0 : 0.0, mGlide);
            mWidth = glide(mWidth, mP.width, mGlide);
            mLow = glide(mLow, mP.lowCutHz, mGlide);
            mHigh = glide(mHigh, mP.highCutHz, mGlide);
            mDuck = glide(mDuck, mP.duckDb, mGlide);
            // (AE-9b) out of the lines, through the cuts
            const Sample a = mLp[0].tick(mHp[0].tick(mL.read(mLate, 1), 0, mLow), 0, mHigh);
            const Sample b = mLp[1].tick(mHp[1].tick(mR.read(mLate, 1), 0, mLow), 0, mHigh);
            // (AE-9c) in: what is sent, and what comes round — each side its own, or crossed
            // (what goes in fades in as well: switched on inside a note, the note's echo would begin with a click)
            const Sample c = mCross, m = 0.5 * (l + r), send = mIn * mSend;
            mL.write(arstroFlush(send * ((1.0 - c) * l + c * m) + mFeed * ((1.0 - c) * a + c * b)));
            mR.write(arstroFlush(send * (1.0 - c) * r + mFeed * ((1.0 - c) * b + c * a)));
            // (AE-9d, e) the width; back while the voice sings
            const Sample g = mIn * Duck::gain(mDuck, singing), mid = 0.5 * (a + b), side = 0.5 * (a - b) * mWidth;
            toL += g * (mid + side);
            toR += g * (mid - side);
        }
    }
}
