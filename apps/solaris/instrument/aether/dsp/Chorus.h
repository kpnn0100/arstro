/*
 *  Aether's chorus (REQ-aether-23), the first of its sends — a doubled, wider voice. The math is dsp/README.md (AE-7).
 *
 *  Two, four or six copies of the voice, each a little late and its lateness swinging slowly, so that each drifts a little
 *  sharp and flat in turn; spread over the swing and from left to right. The copies ALONE come out of it, added to the dry
 *  voice at `send`: the voice itself is not touched, and is not late by anything.
 *
 *  Built of the library's Delay (one line, read once a copy), Phasor and StateVariableFilter. Not its `effects/Chorus`:
 *  that is one copy a side at fixed phases, with the dry sound mixed in.
 */
#pragma once
#include "equalizer/StateVariableFilter.h"
#include "generator/Phasor.h"
#include "simpleProcessor/Delay.h"

namespace arstro
{
    namespace aether
    {
        class Chorus
        {
        public:
            static constexpr int kMost = 6;
            struct Params
            {
                bool on = true;
                Sample send = 0.25;    // 0 … 1: the copies' level, all of them together, against the voice
                int voices = 0;        // 0: 2, 1: 4, 2: 6
                Sample rateHz = 0.6;   // 0.05 … 5
                Sample depth = 0.35;   // 0 … 1
                Sample delayMs = 14.0; // 5 … 40
                Sample width = 1.0;    // 0 … 1
                Sample lowCutHz = 200.0; // 20 … 800
            };
            static constexpr Sample kSwingMs = 4.0, kBend = 0.03, kSpread = 0.2; // (AE-7b), (AE-7a)
            static constexpr Sample kSwitchMs = 10.0, kGlideMs = 10.0, kMoveMs = 150.0;

            Chorus();
            void setParams(const Params &p);
            const Params &params() const { return mP; }
            /** Hears the voice (l, r) and ADDS its copies to (toL, toR). Off, or with no send, it adds nothing at all. */
            void process(Sample l, Sample r, Sample &toL, Sample &toR);
            void reset();

            static int count(const Params &p) { return 2 + 2 * p.voices; }
            /** (AE-7b) How far a copy's lateness swings to each side, ms. */
            static Sample swingMs(const Params &p);
            /** (AE-7a, b) How late copy `i` is, `seconds` into the swing, ms — what is played, and what a face draws. */
            static Sample delayMs(const Params &p, int i, Sample seconds);
            /** (AE-7c) Where copy `i` stands: −1 left … 1 right. */
            static Sample place(const Params &p, int i);

        private:
            void ensureRate();
            void stand(); // the copies' levels at each side, from their places
            static Sample rest(int i, int n) { return 1.0 + kSpread * across(i, n); }
            static Sample across(int i, int n) { return 2.0 * i / (n - 1) - 1.0; }
            Sample read(Sample late); // the line between its samples (AE-7d)
            Params mP;
            Sample mRate = 0.0, mStep = 0.0, mGlide = 0.0, mMove = 0.0;
            bool mPlaced = false;
            int mVoices = 0; // what plays now
            Sample mIn = 0.0, mSend = 0.0, mSwing = 0.0, mDelay = 0.0, mWidth = 1.0, mCut = 200.0; // as they glide; delays in samples
            Sample mL[kMost] = {0}, mR[kMost] = {0};
            Phasor mTurn;
            Delay mLine;
            StateVariableFilter mLow{StateVariableFilter::HighPass, 200.0, 0.0}; // Q 0.707
        };
    }
}
