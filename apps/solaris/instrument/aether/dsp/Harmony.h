/*
 *  Aether's harmony (REQ-aether-24), a send: up to eight voices sung from the one, each an interval of Tune's key and scale
 *  above or below the note being sung. The math is dsp/README.md (AE-8).
 *
 *  It hears the voice as it leaves the chain, finds the scale's note it is on — whether Tune is on or not — and moves a
 *  copy for each voice to that note's own interval with the library's Psola, its formants left alone unless asked. The
 *  copies alone come out, added to the voice at `send`; the voice is not touched.
 *
 *  A shifter needs the sound's near future. In Realtime there is none, so the voices are 10 ms behind the singer. In Full
 *  they take it from what the chain has left of its budget and sing exactly with them.
 */
#pragma once
#include "Ear.h"
#include "Gate.h" // aether::Lag
#include "Tune.h"
#include "effects/Psola.h"
#include "equalizer/StateVariableFilter.h"
#include "simpleProcessor/Delay.h"
#include <array>

namespace arstro
{
    namespace aether
    {
        class Harmony
        {
        public:
            static constexpr int kVoices = 8, kSteps = 14;
            enum State { Off = 0, On, Muted }; // Muted: in the list, silent
            struct Voice
            {
                int state = Off;
                int interval = 2;    // steps of the scale, −14 … 14; 0 doubles
                Sample levelDb = -8.0; // −24 … 6
                Sample pan = 0.0;    // −1 … 1
                Sample cents = 0.0;  // −50 … 50
            };
            struct Params
            {
                bool on = false;
                Sample send = 0.5;      // 0 … 1
                Sample humanize = 0.3;  // 0 … 1: how much of the singer's own movement each keeps, and how much each has of its own
                Sample timingMs = 12.0; // 0 … 60: how far apart they come in
                bool keepFormant = true;
                Sample formantShift = 0.0; // semitones
                Sample lowCutHz = 160.0;   // 20 … 800
                Sample width = 1.0;        // 0 … 1: of every pan
                std::array<Voice, kVoices> voice = usual();
            };
            static std::array<Voice, kVoices> usual(); // what the voices are until they are changed: +3rd and +5th on

            static constexpr Sample kRealtimeLateMs = 10.0, kFullLateMs = 20.0, kMostWaitMs = 120.0, kMostTimingMs = 60.0;
            static constexpr Sample kWanderCents = 15.0;

            Harmony();
            /** `tune`: whose key, scale, reference and range; `spare`: samples the voice still waits before it is heard. */
            void setParams(const Params &p, const Tune::Params &tune, bool full, int spare);
            const Params &params() const { return mP; }
            /** `heard`: the voice (mono) as it leaves the chain, BEFORE it waits `spare`. Adds the voices to (toL, toR). */
            void process(Sample heard, Sample &toL, Sample &toR);
            void reset();

            /** (AE-8b) The note `n` steps of the scale from `note` (MIDI). */
            static int steps(int note, int n, int key, unsigned mask);
            /** (AE-8d) The share of the timing spread voice `i` comes in late by, 0 … 1. */
            static Sample lateShare(int i);

        private:
            void ensureRate();
            void control();
            struct Singer
            {
                Psola shift;
                Delay line;               // its own lateness
                bool awake = false;
                int hold = 0;             // samples until it has a past to sing from
                double note = 0.0;        // the note it is on, gliding
                Sample left = 0.0, right = 0.0, late = 0.0;       // as they glide
                Sample toLeft = 0.0, toRight = 0.0, toLate = 0.0; // what they glide to
            };
            void aim(int i, double m, double seconds);
            Params mP;
            Tune::Params mTune;
            bool mFull = false, mPlaced = false, mAwake = false, mVoiced = false;
            Sample mRate = 0.0, mStep = 0.0, mGlide = 0.0, mMove = 0.0;
            int mLate = 480, mWait = 0, mEarWait = 0, mHold = 0, mAim = -1, mSpare = 0;
            unsigned mMask = 0xAB5;
            double mClock = 0.0;
            Sample mIn = 0.0, mSend = 0.0, mCut = 160.0;
            Ear mEar;
            Lag mLine, mEarLine;
            std::array<Singer, kVoices> mSinger;
            StateVariableFilter mLowL{StateVariableFilter::HighPass, 160.0, 0.0}, mLowR{StateVariableFilter::HighPass, 160.0, 0.0};
        };
    }
}
