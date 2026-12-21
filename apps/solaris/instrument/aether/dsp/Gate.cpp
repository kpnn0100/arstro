#include "Gate.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
    namespace aether
    {
        namespace
        {
            constexpr Sample kFloorDb = -120.0;
            Sample pole(Sample ms, Sample rate) { return ms <= 0.0 ? 0.0 : std::exp(-1.0 / (ms * 0.001 * rate)); } // (AE-1c)
        }

        Gate::Gate() { ensureRate(); }

        void Gate::ensureRate()
        {
            const Sample fs = AudioConfig::instance().sampleRate();
            if (fs == mRate) return;
            mRate = fs;
            const int most = (int)std::ceil(kMaxLookaheadMs * 0.001 * fs) + 1;
            mL.resize(most);
            mR.resize(most);
            setParams(mP, mFull);
        }

        void Gate::setParams(const Params &in, bool full)
        {
            Params p = in;
            p.amount = std::clamp(p.amount, (Sample)0.0, (Sample)1.0);
            p.thresholdDb = std::clamp(p.thresholdDb, (Sample)-80.0, (Sample)0.0);
            p.rangeDb = std::clamp(p.rangeDb, (Sample)-60.0, (Sample)0.0);
            p.attackMs = std::clamp(p.attackMs, (Sample)0.1, (Sample)50.0);
            p.holdMs = std::clamp(p.holdMs, (Sample)0.0, (Sample)500.0);
            p.releaseMs = std::clamp(p.releaseMs, (Sample)10.0, (Sample)1000.0);
            p.lookaheadMs = std::clamp(p.lookaheadMs, (Sample)0.0, kMaxLookaheadMs);
            mP = p;
            mFull = full;
            mFall = pole(kDetectorFallMs, mRate);
            mAttack = pole(p.attackMs, mRate);
            mRelease = pole(p.releaseMs, mRate);
            mHold = (long long)std::llround(p.holdMs * 0.001 * mRate);
            mThreshLin = std::pow(10.0, p.thresholdDb / 20.0);
            mCloseLin = std::pow(10.0, (p.thresholdDb - kHysteresisDb) / 20.0);
            mDelay = full && p.on ? (int)std::llround(p.lookaheadMs * 0.001 * mRate) : 0;
        }

        void Gate::reset()
        {
            mEnv = 0.0;
            mGain = 0.0;
            mOpen = false;
            mHoldLeft = 0;
            mL.clear();
            mR.clear();
            mLevelOut.store(kFloorDb, std::memory_order_relaxed);
            mGainOut.store(0.0, std::memory_order_relaxed);
        }

        void Gate::process(Sample &left, Sample &right)
        {
            ensureRate();
            // (AE-1a) the detector: the louder channel, up at once, down over 10 ms
            const Sample x = std::max(std::fabs(left), std::fabs(right));
            mEnv = x > mEnv ? x : x + (mEnv - x) * mFall;
            // (AE-1b) open at the threshold; closed only 3 dB under it, and only after `hold`
            if (mEnv >= mThreshLin) { mOpen = true; mHoldLeft = mHold; }
            else if (mEnv >= mCloseLin) { if (mOpen) mHoldLeft = mHold; }
            else if (mOpen) { if (mHoldLeft > 0) --mHoldLeft; else mOpen = false; }
            // (AE-1c) the gain glides in dB: `attack` opening, `release` closing
            const Sample want = mOpen || !mP.on ? 0.0 : mP.rangeDb * mP.amount;
            mGain = want + (mGain - want) * (want > mGain ? mAttack : mRelease);
            // (AE-1d) Full: the sound waits `lookahead`, the detector did not
            if (mDelay > 0) { left = mL.process(left, mDelay); right = mR.process(right, mDelay); }
            if (mP.on && mGain < -1e-9)
            {
                const Sample g = std::pow(10.0, mGain / 20.0);
                left *= g;
                right *= g;
            }
            mLevelOut.store(mEnv > 1e-6 ? 20.0 * std::log10(mEnv) : kFloorDb, std::memory_order_relaxed);
            mGainOut.store(mP.on ? mGain : 0.0, std::memory_order_relaxed);
        }
    }
}
