/*
 *  Entangle — a reverb (REQ-entangle-1…7). The user (2026-12-04): "now do reverb … reverb will named Entangle by arstro".
 *
 *  An eight-line feedback delay network (Householder feedback) fed through a pre-delay, twelve early reflections and
 *  four diffusing all-passes; each line's loop carries the decay — a gain, a low shelf (bass ×) and a high shelf (damping)
 *  — so the tail rings longer in the lows and shorter in the highs exactly as `rt60At` says; four lines are modulated; the
 *  wet sound is widened (mid/side), cut (low cut, high cut) and mixed with the dry. Built from the DSP library's `Delay`
 *  (its fractional read) and `Biquad::design`. The math is dsp/README.md (E1)–(E12).
 *
 *  Two channels in (averaged into the network), two out; a mono host gets their mean. Nothing is allocated while it plays.
 */
#pragma once
#include "base/Sample.h"
#include "equalizer/Biquad.h"
#include "simpleProcessor/Delay.h"
#include <array>

namespace arstro
{
    class Entangle
    {
    public:
        static constexpr int kLines = 8, kTaps = 12, kAllpasses = 4;

        struct Params
        {
            Sample predelayMs = 20.0;   // 0 … 250
            Sample size = 0.6;          // 0 … 1
            Sample diffusion = 0.8;     // 0 … 1
            Sample decayS = 2.4;        // 0.2 … 12: RT60 at mid frequencies
            Sample bass = 1.15;         // 0.5 … 2: the lows' RT60 over the mids'
            Sample dampingHz = 6000.0;  // 1000 … 20000: above it the tail dies faster (E8)
            Sample lowCutHz = 120.0;    // 20 … 1000, on the wet sound
            Sample highCutHz = 14000.0; // 2000 … 20000, on the wet sound
            Sample width = 1.0;         // 0 … 1
            Sample modulation = 0.15;   // 0 … 1
            Sample dry = 1.0;           // 0 … 1, linear
            Sample wet = 0.3;           // 0 … 1, linear
            Sample early = 1.0;         // 0 … 1: the early reflections' share (E11); Aether's plate has few (not a parameter here)
        };

        Entangle();
        void setParams(const Params &p);
        const Params &params() const { return mP; }
        void process(Sample &left, Sample &right);
        void reset();

        /** (E10) The tail's RT60 at `hz`, in seconds, for these settings — from the very filters the loops run, so a face
         *  draws what is heard. The lines' mean (each line decays at the same rate by construction, to a rounding). */
        static Sample rt60At(const Params &p, Sample hz, Sample sampleRate);
        /** (E5) the base delay of line `i` in ms at `size`. */
        static Sample lineMs(int i, Sample size);
        /** (E3) the early reflections' times (ms after the pre-delay) and gains (dB) at `size`. */
        static Sample tapMs(int k, Sample size);
        static Sample tapDb(int k);

    private:
        struct Section // a biquad's state, TDF-II (B10), coefficients from Biquad::design
        {
            Biquad::Coeffs c;
            Sample z1 = 0.0, z2 = 0.0;
            Sample run(Sample x)
            {
                const Sample y = c.b0 * x + z1;
                z1 = c.b1 * x - c.a1 * y + z2;
                z2 = c.b2 * x - c.a2 * y;
                return y;
            }
            void clear() { z1 = z2 = 0.0; }
        };
        void ensureRate();
        void design();

        Params mP;
        Sample mRate = 0.0;
        Delay mPre, mEarly;
        std::array<Delay, kAllpasses> mAp;
        std::array<Delay, kLines> mLine;
        std::array<Section, kLines> mShelfLow, mShelfHigh;
        std::array<Sample, kLines> mGain{}, mLen{}, mLenNow{}, mOut{};
        std::array<Sample, kAllpasses> mApLen{};
        std::array<Section, 2> mLowCut, mHighCut;
        std::array<Sample, 4> mModPhase{};
        Sample mApGain = 0.56, mGlide = 0.0, mModInc = 0.0;
        bool mFirst = true;
    };
}
