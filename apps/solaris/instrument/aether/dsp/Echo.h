/*
 *  Aether's Delay (REQ-aether-25), a send: echoes in the song's time. The math is dsp/README.md (AE-9).
 *
 *  Two lines, a side each. Straight, each side repeats itself; ping-pong, the voice goes in at the left and each line feeds the
 *  other, so the echoes cross. The two cuts stand inside the loop: every repeat is thinner and duller than the last. `send` is
 *  what goes IN: brought down after a word, that word's echoes go on (a throw). The class is not called Delay, the
 *  library's name.
 */
#pragma once
#include "Duck.h"
#include "Tap.h"
#include "equalizer/StateVariableFilter.h"

namespace arstro
{
    namespace aether
    {
        class Echo
        {
        public:
            static constexpr int kNotes = 6;
            struct Params
            {
                bool on = false;
                Sample send = 0.35;     // 0 … 1
                bool sync = true;       // in time with the song, or `ms`
                int note = 2;           // 1/16, 1/8, 1/8 dotted, 1/4, 1/4 dotted, 1/2
                Sample ms = 375.0;      // 20 … 2000
                Sample feedback = 0.45; // 0 … 0.95
                bool pingpong = true;
                Sample width = 0.8;     // 0 … 1
                Sample lowCutHz = 250.0, highCutHz = 6000.0;
                Sample duckDb = 6.0;    // 0 … 24
            };
            static constexpr Sample kMostMs = 6000.0; // half a bar at 20 bpm; a longer one is halved until it fits
            static constexpr Sample kSwitchMs = 10.0, kGlideMs = 10.0, kMoveMs = 30.0;

            Echo();
            void setParams(const Params &p);
            const Params &params() const { return mP; }
            /** The song's tempo; until it is told, 120 a minute. */
            void setBeat(Sample samplesPerBeat);
            /** Hears (l, r); ADDS its echoes to (toL, toR). `singing` 0 … 1: the voice now (Duck). */
            void process(Sample l, Sample r, Sample singing, Sample &toL, Sample &toR);
            void reset();

            /** (AE-9a) A note's length in beats. */
            static Sample beats(int note);
            /** How late the first echo is now, samples. */
            int late() const { return mLate; }

        private:
            void ensureRate();
            void time();
            Params mP;
            Sample mRate = 0.0, mStep = 0.0, mGlide = 0.0, mBeat = 0.0; // mBeat 0: not told
            int mLate = 1;
            bool mPlaced = false, mAwake = false;
            Sample mIn = 0.0, mSend = 0.0, mFeed = 0.0, mCross = 0.0, mWidth = 0.0, mLow = 250.0, mHigh = 6000.0, mDuck = 0.0;
            Tap mL, mR;
            StateVariableFilter mHp[2]{{StateVariableFilter::HighPass, 250.0, 0.0}, {StateVariableFilter::HighPass, 250.0, 0.0}};
            StateVariableFilter mLp[2]{{StateVariableFilter::LowPass, 6000.0, 0.0}, {StateVariableFilter::LowPass, 6000.0, 0.0}};
        };
    }
}
