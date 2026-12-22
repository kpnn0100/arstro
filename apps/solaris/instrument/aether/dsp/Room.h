/*
 *  Aether's Reverb (REQ-aether-26), a send: a room around the voice. The math is dsp/README.md (AE-10).
 *
 *  Its networks are Entangle's, linked, not copied: `type` is a way of setting one up — how dense, how bright, how much of the
 *  early reflections, how large its sizes run — and Size and Decay move it from there. In Full, `high` runs two of them
 *  of different lengths together: twice the echoes, a smoother tail. `send` is what goes in: lowered, the tail goes on.
 */
#pragma once
#include "Duck.h"
#include "Tap.h"
#include "entangle/dsp/Entangle.h"
#include "equalizer/StateVariableFilter.h"

namespace arstro
{
    namespace aether
    {
        class Room
        {
        public:
            enum Type { Plate = 0, Small, Hall, Chamber, kTypes };
            struct Params
            {
                bool on = false;
                Sample send = 0.5;       // 0 … 1
                int type = Plate;
                Sample size = 0.55;      // 0 … 1, of the type's own span
                Sample decayS = 2.2;     // 0.2 … 10: RT60 in the middle
                Sample predelayMs = 30.0; // 0 … 200
                Sample lowCutHz = 220.0, highCutHz = 8000.0;
                Sample width = 1.0;      // 0 … 1
                Sample duckDb = 3.0;     // 0 … 24
                bool high = true;        // Full only
            };
            static constexpr Sample kLevel = 0.316; // (AE-10d) −10 dB: at send 1 a plate of 2.2 s is 8 dB under the voice
            static constexpr Sample kSwitchMs = 10.0, kGlideMs = 10.0, kMoveMs = 30.0, kDenseMs = 100.0;

            Room();
            void setParams(const Params &p, bool full);
            const Params &params() const { return mP; }
            /** Hears (l, r); ADDS its room to (toL, toR). `singing` 0 … 1: the voice now (Duck). */
            void process(Sample l, Sample r, Sample singing, Sample &toL, Sample &toR);
            void reset();

            /** (AE-10a) The network a setting asks for: the first, or the second that `high` adds. */
            static Entangle::Params network(const Params &p, bool second);
            /** How long the tail rings at `hz`, seconds: what is played, and what a face draws. */
            static Sample rt60At(const Params &p, Sample hz, Sample rate) { return Entangle::rt60At(network(p, false), hz, rate); }

        private:
            void ensureRate();
            void build();
            Params mP;
            Sample mRate = 0.0, mStep = 0.0, mGlide = 0.0, mDenser = 0.0;
            bool mFull = false, mPlaced = false, mAwake = false, mTwoAwake = false;
            int mLate = 0;
            Sample mIn = 0.0, mSend = 0.0, mWidth = 1.0, mLow = 220.0, mHigh = 8000.0, mDuck = 0.0, mTwo = 0.0;
            Entangle mOne, mOther;
            Tap mPre;
            StateVariableFilter mHp[2]{{StateVariableFilter::HighPass, 220.0, 0.0}, {StateVariableFilter::HighPass, 220.0, 0.0}};
            StateVariableFilter mLp[2]{{StateVariableFilter::LowPass, 8000.0, 0.0}, {StateVariableFilter::LowPass, 8000.0, 0.0}};
        };
    }
}
