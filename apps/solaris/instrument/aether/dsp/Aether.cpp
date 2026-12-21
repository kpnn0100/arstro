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
        setParams(mP);
    }

    void Aether::setParams(const Params &p)
    {
        mP = p;
        mGate.setParams(p.gate, p.full);
        // (AE-0b) Full: the chain is late by the budget whatever its modules use of it
        mLatency = p.full ? (int)std::llround(kFullBudgetMs * 0.001 * mRate) : 0;
        mPadDelay = std::max(0, mLatency - mGate.delay());
    }

    void Aether::reset()
    {
        mGate.reset();
        mPadL.clear();
        mPadR.clear();
    }

    void Aether::process(Sample &left, Sample &right)
    {
        ensureRate();
        mGate.process(left, right);
        if (mPadDelay > 0) { left = mPadL.process(left, mPadDelay); right = mPadR.process(right, mPadDelay); }
    }
}
