/*
 *  Aether's gate (REQ-aether-15) — closes the microphone between phrases. The math is dsp/README.md (AE-1).
 *
 *  A detector on the louder channel, a threshold with 3 dB of hysteresis, a hold, and a gain that glides in dB — open
 *  with `attack`, closed (to `range × amount`) with `release`. In Full mode the sound is delayed by `lookahead` and the
 *  detector is not, so a phrase's first consonant is already open when it arrives; in Realtime nothing is delayed.
 */
#pragma once
#include "base/Sample.h"
#include <algorithm>
#include <atomic>
#include <vector>

namespace arstro
{
    namespace aether
    {
        /** A whole-sample delay, sized once (nothing allocated while it runs). */
        class Lag
        {
        public:
            void resize(int maxSamples) { mBuf.assign((size_t)maxSamples + 1, 0.0); mAt = 0; }
            void clear() { std::fill(mBuf.begin(), mBuf.end(), 0.0); }
            /** `x` in; what went in `delay` samples ago out (0: `x` itself). */
            Sample process(Sample x, int delay)
            {
                const int n = (int)mBuf.size();
                mBuf[(size_t)mAt] = x;
                int from = mAt - delay;
                if (from < 0) from += n;
                const Sample y = mBuf[(size_t)from];
                if (++mAt == n) mAt = 0;
                return y;
            }

        private:
            std::vector<Sample> mBuf = std::vector<Sample>(1, 0.0);
            int mAt = 0;
        };

        class Gate
        {
        public:
            struct Params
            {
                bool on = true;
                Sample amount = 0.6;       // 0 … 1: the share of `range` it closes by
                Sample thresholdDb = -45.0; // −80 … 0
                Sample rangeDb = -24.0;     // −60 … 0: how far it closes
                Sample attackMs = 1.0;      // 0.1 … 50
                Sample holdMs = 60.0;       // 0 … 500
                Sample releaseMs = 150.0;   // 10 … 1000
                Sample lookaheadMs = 3.0;   // 0 … 10 — Full mode only
            };
            static constexpr Sample kHysteresisDb = 3.0, kDetectorFallMs = 10.0, kMaxLookaheadMs = 10.0;

            Gate();
            /** `full`: Full mode (the look-ahead runs). */
            void setParams(const Params &p, bool full);
            const Params &params() const { return mP; }
            void process(Sample &left, Sample &right);
            void reset();
            /** Samples its sound lags its input now: the look-ahead in Full while it is on, else 0. */
            int delay() const { return mDelay; }
            /** The detector's level now, dBFS (−120 … 0), and the gain applied now, dB (≤ 0) — read from any thread. */
            Sample levelDb() const { return mLevelOut.load(std::memory_order_relaxed); }
            Sample gainDb() const { return mGainOut.load(std::memory_order_relaxed); }

        private:
            void ensureRate();
            Params mP;
            bool mFull = false, mOpen = false;
            Sample mRate = 0.0, mEnv = 0.0, mFall = 0.0, mAttack = 0.0, mRelease = 0.0, mGain = 0.0, mThreshLin = 0.0, mCloseLin = 0.0;
            long long mHold = 0, mHoldLeft = 0;
            int mDelay = 0;
            Lag mL, mR;
            std::atomic<Sample> mLevelOut{-120.0}, mGainOut{0.0};
        };
    }
}
