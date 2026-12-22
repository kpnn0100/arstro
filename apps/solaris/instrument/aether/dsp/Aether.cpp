#include "Aether.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
    Aether::Aether() { ensureRate(); }

    void Aether::ensureRate()
    {
        const Sample fs = AudioConfig::instance().sampleRate();
        if (fs == mRate) return;
        mRate = fs;
        const int budget = (int)std::llround(kFullBudgetMs * 0.001 * fs);
        mPadL.resize(budget);
        mPadR.resize(budget);
        mDuck.setRate(fs);
        setParams(mP);
    }

    void Aether::setParams(const Params &p)
    {
        mP = p;
        mGate.setParams(p.gate, p.full);
        mTune.setParams(p.tune, p.full);
        mDeEss.setParams(p.deess, p.full);
        mEq.setParams(p.eq, p.full);
        mComp.setParams(p.comp, p.full);
        mWarmth.setParams(p.warm, p.full);
        mChorus.setParams(p.chorus);
        // (AE-0b) the chain is late by the mode's budget whatever its modules use of it
        mLatency = (int)std::llround((p.full ? kFullBudgetMs : kRealtimeBudgetMs) * 0.001 * mRate);
        mPadDelay = std::max(0, mLatency - mGate.delay() - mTune.delay() - mDeEss.delay() - mEq.delay() - mComp.delay() - mWarmth.delay());
        mHarmony.setParams(p.harmony, p.tune, p.full, mPadDelay);
        mEcho.setParams(p.delay);
        mRoom.setParams(p.reverb, p.full);
    }

    void Aether::reset()
    {
        mGate.reset();
        mTune.reset();
        mDeEss.reset();
        mEq.reset();
        mComp.reset();
        mWarmth.reset();
        mChorus.reset();
        mHarmony.reset();
        mEcho.reset();
        mRoom.reset();
        mDuck.reset();
        mPadL.clear();
        mPadR.clear();
    }

    void Aether::process(Sample &left, Sample &right)
    {
        ensureRate();
        mGate.process(left, right);
        mTune.process(left, right);
        mDeEss.process(left, right);
        mEq.process(left, right);
        mComp.process(left, right);
        mWarmth.process(left, right);
        const Sample ahead = 0.5 * (left + right); // what Harmony hears: the voice before it waits
        if (mPadDelay > 0) { left = mPadL.process(left, mPadDelay); right = mPadR.process(right, mPadDelay); }
        // (AE-0a) the sends hear the finished voice and add to it
        const Sample vl = left, vr = right;
        mChorus.process(vl, vr, left, right);
        mHarmony.process(ahead, left, right);
        // Delay and Reverb hear all of that — the harmonies echo too — and not each other; both listen for the voice alone
        const Sample bl = left, br = right, singing = mDuck.process(vl, vr);
        mEcho.process(bl, br, singing, left, right);
        mRoom.process(bl, br, singing, left, right);
    }
}
