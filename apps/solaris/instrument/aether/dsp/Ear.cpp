#include "Ear.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace aether
{
    void Ear::setRange(int range, bool fine)
    {
        // (AE-2a) the window by the voice: a shorter one answers sooner but cannot read a low note
        static const double lo[4] = {70.0, 60.0, 100.0, 190.0}, hi[4] = {1000.0, 350.0, 600.0, 1200.0};
        const int r = std::clamp(range, 0, 3);
        // auto (and not fine): all three listen, each over what its window can read, and the shortest that can read the
        // note sung is the one believed (push) — a high voice is answered as fast as if it had been said to be high
        mAuto = r == 0 && !fine;
        if (mAuto)
        {
            mLong.setRange(70.0, 1000.0); mMid.setRange(100.0, 1000.0); mShort.setRange(190.0, 1200.0);
            for (PitchTracker *t : {&mLong, &mMid, &mShort}) t->setHop(256);
            return;
        }
        PitchTracker *t = fine || r <= 1 ? &mLong : r == 2 ? &mMid : &mShort;
        t->setRange(lo[r], hi[r]);
        t->setHop(fine ? 128 : 256);
        if (t != mNow) { t->reset(); mNow = t; }
    }

    bool Ear::push(double x, double rate)
    {
        if (!mAuto) return mNow->push(x, rate);
        bool due = false;
        for (PitchTracker *t : {&mLong, &mMid, &mShort}) due = t->push(x, rate) || due; // the same hop: together
        if (due)
        {
            // the note by the longest window (it reads them all); then the shortest window that reads that note
            const double f = mLong.period() > 0.0 ? rate / mLong.period() : 0.0;
            const bool shortNow = mNow == &mShort, midNow = mNow == &mMid;
            PitchTracker *t = f >= (shortNow ? 225.0 : 260.0) ? &mShort : f >= (midNow || shortNow ? 118.0 : 135.0) ? &mMid : &mLong;
            if (t->period() <= 0.0) t = &mLong; // it could not read it after all
            mNow = t;
        }
        return due;
    }

    double Ear::note(double rate, double referenceHz, double lead)
    {
        const double dt = hop() / rate, read = 69.0 + 12.0 * std::log2(rate / period() / referenceHz);
        // (AE-2a') the reading is older than the sound being cut: carried forward along its own slope to where that is
        const double step = mHad ? read - mRead : 0.0;
        mSlope = mHad && std::fabs(step) < 0.5 ? mSlope + (step / dt - mSlope) * 0.5 : 0.0; // a jump is a new note, not a slope
        mRead = read;
        mHad = true;
        return read + std::clamp(mSlope * std::max(0.0, lead) / rate, -0.5, 0.5);
    }

    void Ear::reset()
    {
        mShort.reset();
        mMid.reset();
        mLong.reset();
        mHad = false;
        mRead = mSlope = 0.0;
    }
}
}
