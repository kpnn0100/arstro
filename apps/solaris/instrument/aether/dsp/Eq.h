/*
 *  Aether's equaliser (REQ-aether-20) — a low cut and three hills: body, presence, air. The math is dsp/README.md (AE-4).
 *
 *  The filters are Prism's (instrument/prism, linked): the low cut as one, two or four sections (12, 24, 48 dB an
 *  octave), two bells and a high shelf. `amount` scales the three gains; at 0 the module does nothing at all.
 *
 *  `linear` (Full mode only) plays the same curve without turning the phase, through Prism's kernel, which is late by
 *  `latency()`. In Full this module is ALWAYS late by exactly that, linear or not, so that switching it is a cross-fade
 *  between two aligned sounds and never a jump in time; in Realtime it is never late.
 */
#pragma once
#include "Gate.h" // aether::Lag
#include "prism/dsp/Prism.h"
#include <memory>

namespace arstro
{
    namespace aether
    {
        class Eq
        {
        public:
            struct Params
            {
                bool on = true;
                Sample amount = 1.0;           // 0 … 1: the share of the three gains
                Sample lowCutHz = 90.0;        // 20 … 400
                int slope = 1;                 // 0: 12 dB an octave, 1: 24, 2: 48
                Sample bodyHz = 220.0, bodyDb = 1.5;          // 80 … 600; −15 … 15
                Sample presenceHz = 3200.0, presenceDb = 2.5; // 1000 … 6000
                Sample airHz = 11000.0, airDb = 3.0;          // 6000 … 18000
                bool linear = false;           // Full mode only
            };
            static constexpr Sample kBodyQ = 0.9, kPresenceQ = 0.8, kFadeMs = 10.0;

            Eq();
            void setParams(const Params &p, bool full);
            const Params &params() const { return mP; }
            void process(Sample &left, Sample &right);
            void reset();
            /** Samples its sound lags its input: the kernel's in Full (linear or not), else 0. */
            int delay() const { return mFull ? mKernelLag : 0; }

            /** (AE-4b) What these settings do at `hz`, dB — on or not; what a face draws. */
            static Sample responseDb(const Params &p, Sample hz, Sample sampleRate);

        private:
            enum { kCuts = 4, kBody = kCuts, kPresence, kAir, kUsed };
            static Prism::Band band(const Params &p, int i); // (AE-4a)
            void ensureRate();
            void push(Prism &to);
            Params mP;
            bool mFull = false;
            Sample mRate = 0.0, mMix = 0.0, mFade = 0.0;
            int mKernelLag = 0, mFilled = 0, mNeeds = 0;
            std::unique_ptr<Prism> mIir, mFir; // made with the rate: nothing is allocated when `linear` is chosen
            Lag mL, mR;
        };
    }
}
