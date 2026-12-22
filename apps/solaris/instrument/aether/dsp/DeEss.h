/*
 *  Aether's de-esser (REQ-aether-19) — turns "s" and "sh" down while they last. The math is dsp/README.md (AE-3).
 *
 *  A band around `frequency` is listened to; while it is over the threshold it is lowered by what it is over, up to
 *  `range`, the share `amount` of it. `split` lowers only that region (a bell, twice as wide as what is listened to: an
 *  "s" is some 4 kHz wide, and a bell as narrow as the detector took 8 dB off its middle and under 4 off its edge; that is flat, bit for bit, while nothing is
 *  over); `wide` lowers the whole voice. In Full the sound waits `lookahead` and the detector does not, so the first
 *  millisecond of an "s" is already down when it arrives; in Realtime nothing is delayed.
 */
#pragma once
#include "Gate.h" // aether::Lag
#include "equalizer/StateVariableFilter.h"
#include <atomic>

namespace arstro
{
    namespace aether
    {
        class DeEss
        {
        public:
            struct Params
            {
                bool on = true;
                Sample amount = 0.6;         // 0 … 1: the share of the reduction applied
                Sample frequencyHz = 7000.0; // 3000 … 12000: the band's middle
                Sample thresholdDb = -28.0;  // −60 … 0, of the band's level
                Sample rangeDb = 8.0;        // 0 … 24: the most it takes away
                bool wide = false;           // the whole voice, not only the band
                bool listen = false;         // hear only the band
                Sample lookaheadMs = 2.0;    // 0 … 5 — Full mode only
            };
            static constexpr Sample kQ = 1.4, kCutQ = 0.70710678, kKneeDb = 3.0, kAttackMs = 1.0, kReleaseMs = 40.0, kMaxLookaheadMs = 5.0;

            DeEss();
            void setParams(const Params &p, bool full);
            const Params &params() const { return mP; }
            void process(Sample &left, Sample &right);
            void reset();
            /** Samples its sound lags its input now: the look-ahead in Full while it is on, else 0. */
            int delay() const { return mDelay; }
            /** The band's level now, dBFS (−120 … 0), and what is taken away now, dB (≥ 0) — read from any thread. */
            Sample levelDb() const { return mLevelOut.load(std::memory_order_relaxed); }
            Sample reductionDb() const { return mReductionOut.load(std::memory_order_relaxed); }

            /** (AE-3b) What a band at `levelDb` loses, dB ≥ 0. */
            static Sample reductionFor(const Params &p, Sample levelDb);
            /** (AE-3c) The split band's gain at `hz`, dB ≤ 0, while it takes `reductionDb` away — what a face draws. */
            static Sample splitGainDb(Sample hz, Sample frequencyHz, Sample reductionDb);

        private:
            void ensureRate();
            Params mP;
            bool mFull = false;
            Sample mRate = 0.0, mEnv = 0.0, mAttack = 0.0, mRelease = 0.0, mHear = 1.0, mCut = 1.0;
            int mDelay = 0;
            StateVariableFilter mHearL, mHearR, mCutL, mCutR; // what is listened to; the (delayed) sound's band that is lowered
            Lag mL, mR;
            std::atomic<Sample> mLevelOut{-120.0}, mReductionOut{0.0};
        };
    }
}
