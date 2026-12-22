/*
 *  Aether's compressor (REQ-aether-21) — evens loud and quiet. The math is dsp/README.md (AE-5).
 *
 *  The compressor is Venturi (instrument/venturi, linked): its curve, its detectors, its attack and release. It is run on
 *  what is LISTENED to, and the gain it finds is applied to the sound — so in Full the sound may wait `lookahead` while the
 *  detector does not. `amount` is the share of the ratio, the makeup and the vintage colour; at 0 the module does nothing.
 *
 *  Three characters: clean (peaks), opto (peaks, letting go more slowly the more it holds), vintage (the average level,
 *  and a little odd-harmonic colour that grows with the reduction).
 */
#pragma once
#include "Gate.h" // aether::Lag
#include "venturi/dsp/Venturi.h"
#include <atomic>

namespace arstro
{
    namespace aether
    {
        class Compress
        {
        public:
            enum Style { Clean = 0, Opto, Vintage };
            struct Params
            {
                bool on = true;
                Sample amount = 0.55;       // 0 … 1
                Sample thresholdDb = -20.0; // −60 … 0
                Sample ratio = 3.0;         // 1 … 20
                Sample attackMs = 8.0;      // 0.1 … 100
                Sample releaseMs = 120.0;   // 10 … 1000
                Sample kneeDb = 6.0;        // 0 … 24
                Sample makeupDb = 4.0;      // 0 … 24
                int style = Clean;
                Sample mix = 1.0;           // 0 … 1
                Sample lookaheadMs = 3.0;   // 0 … 10 — Full mode only
            };
            static constexpr Sample kMaxLookaheadMs = 10.0, kFadeMs = 10.0, kPeakFallMs = 5.0;
            static constexpr Sample kOptoDb = 6.0, kOptoMost = 4.0, kColour = 0.25;
            static constexpr int kOptoEvery = 32; // samples between two looks at the opto's release

            Compress();
            void setParams(const Params &p, bool full);
            const Params &params() const { return mP; }
            void process(Sample &left, Sample &right);
            void reset();
            /** Samples its sound lags its input: the look-ahead in Full (on or off, so switching it never jumps in time), else 0. */
            int delay() const { return mDelay; }
            /** The level listened to now, dBFS (−120 … 0), and what is taken away now, dB (≥ 0) — read from any thread. */
            Sample levelDb() const { return mLevelOut.load(std::memory_order_relaxed); }
            Sample reductionDb() const { return mReductionOut.load(std::memory_order_relaxed); }

            /** (AE-5a) What a level of `x` dB becomes, before the makeup and the mix — what a face draws. */
            static Sample curveDb(const Params &p, Sample x);

        private:
            static Venturi::Params venturi(const Params &p);
            void ensureRate();
            Params mP;
            Venturi mComp;
            bool mFull = false, mPlaced = false;
            Sample mRate = 0.0, mEnv = 0.0, mFall = 0.0, mFade = 0.0, mOn = 0.0, mMix = 1.0, mMakeup = 1.0, mMakeupTo = 1.0;
            int mDelay = 0, mTick = 0;
            Lag mL, mR;
            std::atomic<Sample> mLevelOut{-120.0}, mReductionOut{0.0};
        };
    }
}
