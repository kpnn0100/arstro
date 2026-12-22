/*
 *  Aether's warmth (REQ-aether-22) — a soft saturation. The math is dsp/README.md (AE-6).
 *
 *  The voice is driven into one of three curves — tape (nearly even-sided: odd harmonics, a little less top), tube (one side
 *  gives before the other: even harmonics), soft clip (straight, then rounded off) — and turned back so that a voice at
 *  −18 dBFS keeps its level: drive adds colour, not loudness. `amount` is the share of the drive, of the tone and of the
 *  tape's top; at 0 the module does nothing at all.
 *
 *  In Full the curve runs at 2, 4 or 8 times the rate (the library's Oversampler), and the module is late by the longest
 *  of them whichever is chosen, on or off; in Realtime it runs as it is and nothing is late.
 */
#pragma once
#include "Gate.h" // aether::Lag
#include "resample/Oversampler.h"

namespace arstro
{
    namespace aether
    {
        class Warmth
        {
        public:
            enum Type { Tape = 0, Tube, Soft };
            struct Params
            {
                bool on = true;
                Sample amount = 0.3;   // 0 … 1
                int type = Tape;
                Sample driveDb = 6.0;  // 0 … 24
                Sample tone = 50.0;    // 0 … 100: darker … brighter; 50 leaves it
                Sample mix = 0.6;      // 0 … 1
                int oversampling = 1;  // 0: 2 times, 1: 4, 2: 8 — Full mode only
            };
            static constexpr Sample kPush = 2.0, kLevelDb = -18.0, kToneDb = 12.0, kToneHz = 3000.0, kTapeDb = -3.0, kTapeHz = 10000.0;
            static constexpr Sample kSwitchMs = 5.0, kGlideMs = 10.0, kDcHz = 8.0;

            Warmth();
            void setParams(const Params &p, bool full);
            const Params &params() const { return mP; }
            void process(Sample &left, Sample &right);
            void reset();
            /** Samples its sound lags its input: the longest oversampler's in Full (on or off), else 0. */
            int delay() const { return mFull ? Oversampler::latencyOf(Oversampler::kMaxFactor) : 0; }

            /** (AE-6a, b) What a sample `x` becomes, before the tone and the mix — what a face draws. */
            static Sample curve(const Params &p, Sample x);

        private:
            static Sample shape(int type, Sample u);          // (AE-6a)
            static Sample driven(const Params &p);            // s
            static Sample levelled(int type, Sample s);       // (AE-6b) M
            void ensureRate();
            struct Side
            {
                Oversampler over{Oversampler::kMaxFactor};
                Lag dry, wait;
                Sample dc = 0.0, tone = 0.0, top = 0.0;
                void clear() { over.reset(); dry.clear(); wait.clear(); dc = tone = top = 0.0; }
            };
            Sample run(Side &s, Sample x);
            Params mP;
            bool mFull = false, mPlaced = false;
            int mType = Tape, mFactor = 1, mWantFactor = 1, mWait = 0; // what plays now; what is asked; samples until it is full of sound
            Sample mRate = 0.0, mOn = 0.0, mStep = 0.0, mGlide = 0.0, mDcA = 0.0, mToneA = 0.0, mTopA = 0.0;
            Sample mS = 1.0, mSTo = 1.0, mM = 1.0, mMTo = 1.0, mMix = 0.6, mTone = 1.0, mToneTo = 1.0, mTop = 1.0, mTopTo = 1.0;
            Side mL, mR;
        };
    }
}
