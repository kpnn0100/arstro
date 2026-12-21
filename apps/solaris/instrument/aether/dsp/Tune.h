/*
 *  Aether's Tune (REQ-aether-18): each sung note pulled onto a scale. dsp/README.md (AE-2).
 *
 *  The pitch is read by the library's `PitchTracker` (YIN), the nearest note of the key's scale is the target, and the
 *  library's `Psola` moves the voice there — its formants left alone unless asked. Unvoiced sound ("s", breath) passes
 *  as it is. One fixed delay a mode (10 ms Realtime, 30 ms Full), spent whether Tune is on or not, so switching it never
 *  moves the voice in time.
 */
#pragma once
#include "Gate.h" // aether::Lag
#include "effects/Psola.h"
#include "meter/PitchTracker.h"
#include <atomic>

namespace arstro
{
namespace aether
{
    class Tune
    {
    public:
        enum Scale { Major = 0, Minor, HarmonicMinor, Dorian, Mixolydian, MajorPentatonic, MinorPentatonic, Blues, Chromatic, Custom, kScales };
        struct Params
        {
            bool on = true;
            Sample amount = 0.7;       // the share of the correction applied
            int key = 0;               // 0 C … 11 B
            int scale = Major;
            bool note[12] = {true, false, true, false, true, true, false, true, false, true, false, true}; // Custom's: semitones above the key
            Sample speedMs = 25.0;     // the glide onto the note
            Sample humanize = 20.0;    // %: long notes are pulled more slowly
            Sample vibrato = 70.0;     // %: how much of the fast movement is kept
            Sample transpose = 0.0;    // semitones
            Sample fineCents = 0.0;
            Sample referenceHz = 440.0;
            int range = 0;             // auto, low, middle, high
            bool keepFormant = true;
            Sample formantShift = 0.0; // semitones
            int tracking = 1;          // fast, fine — Full only
        };
        static constexpr Sample kRealtimeDelayMs = 10.0, kFullDelayMs = 30.0;
        /** The scale's notes as bits: bit i = the note i semitones above the key. */
        static unsigned scaleMask(int scale, const bool *custom);
        /** The scale's note nearest `midi` (fractional), in `key` with `mask`, at reference pitch (midi is already so). */
        static int nearest(double midi, int key, unsigned mask);

        Tune();
        void setParams(const Params &p, bool full);
        const Params &params() const { return mP; }
        void process(Sample &left, Sample &right);
        void reset();
        /** Samples the output is late: the mode's, on or off. */
        int delay() const { return mDelay; }

        // readings (any thread): the sung pitch and the note aimed at, MIDI (fractional; 0 = no pitch); how sure, 0 … 1
        double pitch() const { return mPitch.load(std::memory_order_relaxed); }
        double target() const { return mTargetOut.load(std::memory_order_relaxed); }
        double confidence() const { return mConfidence.load(std::memory_order_relaxed); }

    private:
        void ensureRate();
        void control(double period, double clarity); // once a tracker's hop
        bool idle() const;                            // nothing to move: the delay alone
        Params mP;
        bool mFull = false;
        Sample mRate = 0.0;
        int mDelay = 480;
        PitchTracker mShort{512, 256}, mMid{1024, 256}, mLong{2048, 256};
        PitchTracker *mTracker = &mLong;
        Psola mL, mR;
        Lag mDryL, mDryR;
        unsigned mMask = 0xAB5; // C major
        // the control's state
        bool mVoiced = false, mAuto = true;
        int mTarget = -1;
        double mSlow = 0.0, mGlide = 0.0, mAge = 0.0, mRead = 0.0, mSlope = 0.0;
        std::atomic<double> mPitch{0.0}, mTargetOut{0.0}, mConfidence{0.0};
    };
}
}
