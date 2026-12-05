/*
 *  Venturi — a compressor (REQ-venturi-1…7). The user (2026-12-05): "now do compressor, give me design option named Venturi".
 *
 *  Feed-forward, in the log domain: a detector (peak, or RMS over 10 ms) of the louder channel — or of the KEY, another
 *  strip's sound, when the side chain is on (through its own high-pass) — the static curve with a soft knee (V3), the gain
 *  smoothed by attack and release (V4), makeup (or auto makeup) and a dry/wet mix. Both channels get the same gain. Built
 *  from the DSP library's `Biquad::design` (the side chain's high-pass). The math is dsp/README.md (V1)–(V8).
 */
#pragma once
#include "base/Sample.h"
#include "equalizer/Biquad.h"

namespace arstro
{
    class Venturi
    {
    public:
        struct Params
        {
            Sample thresholdDb = -18.0; // −60 … 0
            Sample ratio = 4.0;         // 1 … 20
            Sample kneeDb = 6.0;        // 0 … 24
            Sample attackMs = 10.0;     // 0.05 … 200
            Sample releaseMs = 120.0;   // 5 … 2000
            Sample makeupDb = 0.0;      // −12 … 24
            bool autoMakeup = true;
            Sample mix = 1.0;           // 0 … 1
            bool sidechain = false;
            Sample scHighPassHz = 80.0; // 20 … 500
            bool rms = false;
        };

        Venturi();
        void setParams(const Params &p);
        const Params &params() const { return mP; }
        /** One frame: `key` the side chain's sample (the louder of its channels), ignored unless the side chain is on. */
        void process(Sample &left, Sample &right, Sample key);
        void reset();

        /** (V3) the static curve: what `x` dB in becomes, in dB. */
        static Sample curveDb(const Params &p, Sample x);
        /** (V6) auto makeup, dB: half of what the curve takes from a full-scale signal. */
        static Sample autoMakeupDb(const Params &p);
        /** The gain reduction now, dB (≤ 0) — a face's meter reads it from any thread. */
        Sample reductionDb() const { return mGain; }
        /** The level listened to now, dB (−120 … 0): the detector's (V2). */
        Sample levelDb() const { return mLevelDb; }

    private:
        void ensureRate();
        Params mP;
        Sample mRate = 0.0, mAttack = 0.0, mRelease = 0.0, mRmsA = 0.0, mGain = 0.0, mRmsAcc = 0.0, mMakeup = 1.0, mLevelDb = -120.0;
        Biquad::Coeffs mHp;
        Sample mZ1 = 0.0, mZ2 = 0.0;
    };
}
