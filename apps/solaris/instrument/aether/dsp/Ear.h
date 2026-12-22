/*
 *  Aether's ear — which note is sung now (AE-2a, a'): the library's PitchTracker at three window lengths, and the reading
 *  carried to the moment a shifter is about to cut. Tune and Harmony each have one: Tune hears the voice as it came in,
 *  Harmony as it leaves the chain.
 */
#pragma once
#include "meter/PitchTracker.h"

namespace arstro
{
namespace aether
{
    class Ear
    {
    public:
        /** `range` 0 auto, 1 low, 2 middle, 3 high; `fine`: the longest window read twice as often. */
        void setRange(int range, bool fine);
        /** A sample in; true when there is a new reading. */
        bool push(double x, double rate);
        /** The sung note now, MIDI in the reference's tuning, carried `lead` samples on from where it was read; call once a
         *  reading, voiced only. */
        double note(double rate, double referenceHz, double lead);
        void silence() { mHad = false; } // a reading without a pitch: the next note begins anew
        void reset();

        double period() const { return mNow->period(); } // samples; 0 = none
        double clarity() const { return mNow->clarity(); }
        double read() const { return mRead; }            // the last note as it was read, not carried
        int hop() const { return mNow->hop(); }
        int window() const { return mNow->window(); }
        /** How long ago a reading was true (its hop's half counted): YIN sets the window's oldest half against itself a period
         *  on, so what it hears is centred (W/2 + P)/2 from the window's old end. */
        double age() const { return 0.75 * mNow->window() - 0.5 * period() + 0.5 * mNow->hop(); }

    private:
        PitchTracker mShort{512, 256}, mMid{1024, 256}, mLong{2048, 256};
        PitchTracker *mNow = &mLong;
        bool mAuto = true, mHad = false;
        double mRead = 0.0, mSlope = 0.0;
    };
}
}
