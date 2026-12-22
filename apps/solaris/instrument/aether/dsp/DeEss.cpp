#include "DeEss.h"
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
            Sample pole(Sample ms, Sample rate) { return std::exp(-1.0 / (ms * 0.001 * rate)); }
            Sample resonanceFor(Sample q) { return std::log2(q / 0.70710678) / 5.5; } // the filter's (S5), solved for Q
        }

        DeEss::DeEss()
        {
            for (auto *f : {&mHearL, &mHearR, &mCutL, &mCutR})
            {
                f->setMode(StateVariableFilter::BandPass);
                f->setResonance(resonanceFor(f == &mHearL || f == &mHearR ? kQ : kCutQ));
            }
            // the filter's band peaks at its Q: these make it 1
            mHear = 1.0 / StateVariableFilter::qFor(resonanceFor(kQ));
            mCut = 1.0 / StateVariableFilter::qFor(resonanceFor(kCutQ));
            ensureRate();
        }

        void DeEss::ensureRate()
        {
            const Sample fs = AudioConfig::instance().sampleRate();
            if (fs == mRate) return;
            mRate = fs;
            const int most = (int)std::ceil(kMaxLookaheadMs * 0.001 * fs) + 1;
            mL.resize(most);
            mR.resize(most);
            mAttack = pole(kAttackMs, fs);
            mRelease = pole(kReleaseMs, fs);
            setParams(mP, mFull);
        }

        void DeEss::setParams(const Params &in, bool full)
        {
            Params p = in;
            p.amount = std::clamp(p.amount, (Sample)0.0, (Sample)1.0);
            p.frequencyHz = std::clamp(p.frequencyHz, (Sample)3000.0, (Sample)12000.0);
            p.thresholdDb = std::clamp(p.thresholdDb, (Sample)-60.0, (Sample)0.0);
            p.rangeDb = std::clamp(p.rangeDb, (Sample)0.0, (Sample)24.0);
            p.lookaheadMs = std::clamp(p.lookaheadMs, (Sample)0.0, kMaxLookaheadMs);
            mP = p;
            mFull = full;
            mDelay = full && p.on ? (int)std::llround(p.lookaheadMs * 0.001 * mRate) : 0;
        }

        void DeEss::reset()
        {
            mEnv = 0.0;
            for (auto *f : {&mHearL, &mHearR, &mCutL, &mCutR}) f->reset();
            mL.clear();
            mR.clear();
            mLevelOut.store(kFloorDb, std::memory_order_relaxed);
            mReductionOut.store(0.0, std::memory_order_relaxed);
        }

        Sample DeEss::reductionFor(const Params &p, Sample levelDb)
        {
            // (AE-3b) what it is over, a 3 dB soft knee, never more than `range`; the share `amount` of it
            const Sample over = levelDb - p.thresholdDb, half = 0.5 * kKneeDb;
            const Sample r = over <= -half ? 0.0 : over >= half ? over : (over + half) * (over + half) / (2.0 * kKneeDb);
            return std::min(r, p.rangeDb) * p.amount;
        }

        Sample DeEss::splitGainDb(Sample hz, Sample frequencyHz, Sample reductionDb)
        {
            // (AE-3c) |1 − (1 − g)·H|, H = 1 / (1 + j·Q·(f/f₀ − f₀/f)), Q the cut's
            const Sample g = std::pow(10.0, -reductionDb / 20.0), x = hz / frequencyHz, d = kCutQ * (x - 1.0 / x);
            return 10.0 * std::log10((g * g + d * d) / (1.0 + d * d));
        }

        void DeEss::process(Sample &left, Sample &right)
        {
            ensureRate();
            // (AE-3a) the band, unity at its middle, of the louder channel; up in 1 ms, down in 40
            const Sample hearL = mHear * mHearL.tick(left, 0, mP.frequencyHz), hearR = mHear * mHearR.tick(right, 0, mP.frequencyHz);
            const Sample x = std::max(std::fabs(hearL), std::fabs(hearR));
            mEnv = x + (mEnv - x) * (x > mEnv ? mAttack : mRelease);
            const Sample level = mEnv > 1e-6 ? 20.0 * std::log10(mEnv) : kFloorDb;
            const Sample reduction = mP.on ? reductionFor(mP, level) : 0.0;
            mLevelOut.store(level, std::memory_order_relaxed);
            mReductionOut.store(reduction, std::memory_order_relaxed);

            // (AE-3d) Full: the sound waits `lookahead`, and its band is taken from the sound that waited
            if (mDelay > 0) { left = mL.process(left, mDelay); right = mR.process(right, mDelay); }
            const Sample bandL = mCut * mCutL.tick(left, 0, mP.frequencyHz), bandR = mCut * mCutR.tick(right, 0, mP.frequencyHz);
            if (!mP.on) return;
            if (mP.listen) { left = bandL; right = bandR; return; }
            if (reduction <= 0.0) return; // nothing over: the sound itself, bit for bit
            const Sample g = std::pow(10.0, -reduction / 20.0);
            if (mP.wide) { left *= g; right *= g; }
            else { left -= (1.0 - g) * bandL; right -= (1.0 - g) * bandR; } // (AE-3c)
        }
    }
}
