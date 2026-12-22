#include "Compress.h"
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
            Sample glide(Sample at, Sample to, Sample by)
            {
                at += (to - at) * by;
                return std::fabs(to - at) < 1e-5 ? to : at;
            }
        }

        Compress::Compress() { ensureRate(); }

        void Compress::ensureRate()
        {
            const Sample fs = AudioConfig::instance().sampleRate();
            if (fs == mRate) return;
            mRate = fs;
            const int most = (int)std::ceil(kMaxLookaheadMs * 0.001 * fs) + 1;
            mL.resize(most);
            mR.resize(most);
            mFall = std::exp(-1000.0 / (kPeakFallMs * fs));
            mFade = 1.0 - std::exp(-1000.0 / (kFadeMs * fs));
            setParams(mP, mFull);
        }

        Venturi::Params Compress::venturi(const Params &p)
        {
            Venturi::Params v;
            v.thresholdDb = p.thresholdDb;
            v.ratio = 1.0 + (p.ratio - 1.0) * p.amount; // (AE-5a)
            v.kneeDb = p.kneeDb;
            v.attackMs = p.attackMs;
            v.releaseMs = p.releaseMs;
            v.rms = p.style == Vintage;
            v.autoMakeup = false; // the gain alone is taken from it: the makeup and the mix are done here
            return v;
        }

        Sample Compress::curveDb(const Params &p, Sample x) { return Venturi::curveDb(venturi(p), x); }

        void Compress::setParams(const Params &in, bool full)
        {
            Params p = in;
            p.amount = std::clamp(p.amount, (Sample)0.0, (Sample)1.0);
            p.thresholdDb = std::clamp(p.thresholdDb, (Sample)-60.0, (Sample)0.0);
            p.ratio = std::clamp(p.ratio, (Sample)1.0, (Sample)20.0);
            p.attackMs = std::clamp(p.attackMs, (Sample)0.1, (Sample)100.0);
            p.releaseMs = std::clamp(p.releaseMs, (Sample)10.0, (Sample)1000.0);
            p.kneeDb = std::clamp(p.kneeDb, (Sample)0.0, (Sample)24.0);
            p.makeupDb = std::clamp(p.makeupDb, (Sample)0.0, (Sample)24.0);
            p.style = std::clamp(p.style, 0, 2);
            p.mix = std::clamp(p.mix, (Sample)0.0, (Sample)1.0);
            p.lookaheadMs = std::clamp(p.lookaheadMs, (Sample)0.0, kMaxLookaheadMs);
            mP = p;
            mFull = full;
            mComp.setParams(venturi(p));
            mMakeupTo = std::pow(10.0, p.makeupDb * p.amount / 20.0);
            mDelay = full ? (int)std::llround(p.lookaheadMs * 0.001 * mRate) : 0;
        }

        void Compress::reset()
        {
            mComp.reset();
            mEnv = 0.0;
            mTick = 0;
            mPlaced = false;
            mL.clear();
            mR.clear();
            mLevelOut.store(kFloorDb, std::memory_order_relaxed);
            mReductionOut.store(0.0, std::memory_order_relaxed);
        }

        void Compress::process(Sample &left, Sample &right)
        {
            ensureRate();
            const bool want = mP.on && mP.amount > 0.0;
            if (!mPlaced) { mOn = want ? 1.0 : 0.0; mMix = mP.mix; mMakeup = mMakeupTo; mPlaced = true; } // it starts as it is set

            // (AE-5b) what is listened to, before any waiting: the louder channel — its peaks, held a few ms so that a low
            // note's gain does not follow its waveform; vintage hears the sound itself and averages it (Venturi's RMS)
            const Sample x = std::max(std::fabs(left), std::fabs(right));
            mEnv = std::max(x, mEnv * mFall);
            if (mDelay > 0) { left = mL.process(left, mDelay); right = mR.process(right, mDelay); }
            else if (mFull) { mL.process(left, 0); mR.process(right, 0); } // its past is kept for a longer look-ahead

            if (mP.style == Opto && ++mTick >= kOptoEvery) // (AE-5c) the more it holds, the more slowly it lets go
            {
                mTick = 0;
                Venturi::Params v = mComp.params();
                v.releaseMs = mP.releaseMs * std::min(kOptoMost, 1.0 - mComp.reductionDb() / kOptoDb);
                mComp.setParams(v);
            }
            Sample a = mP.style == Vintage ? x : mEnv, b = a;
            mComp.process(a, b, 0.0);
            const Sample gain = mComp.reductionDb();
            mLevelOut.store(mComp.levelDb(), std::memory_order_relaxed);
            mReductionOut.store(want ? -gain : 0.0, std::memory_order_relaxed);

            mOn = glide(mOn, want ? 1.0 : 0.0, mFade);
            mMix = glide(mMix, mP.mix, mFade);
            mMakeup = glide(mMakeup, mMakeupTo, mFade);
            const Sample share = mOn * mMix;
            if (share == 0.0) return; // off, or no amount, or no mix: the sound itself, bit for bit
            const Sample g = std::pow(10.0, gain / 20.0);
            const Sample colour = mP.style == Vintage ? kColour * mP.amount * std::min(1.0, -gain / 12.0) : 0.0;
            for (Sample *s : {&left, &right})
            {
                Sample y = *s * g;
                if (colour > 0.0) y += colour * (0.5 * std::tanh(2.0 * y) - y); // (AE-5d)
                *s += (y * mMakeup - *s) * share;                               // (AE-5e)
            }
        }
    }
}
