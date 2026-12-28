/*
 *  synos-clock — a tempo from times: MidiFollower for an incoming MIDI clock (R-CLOCK-9), TapTempo for
 *  a finger (R-CLOCK-7). Plain arithmetic on the times they are given.
 */
#pragma once
#include <cstdint>
#include <vector>

namespace arstro
{
namespace clock
{
    constexpr double kMinBpm = 20, kMaxBpm = 300;

    /** The best straight line through (index, time), by least squares. */
    struct Line
    {
        double nsPerStep = 0;
        double atLast = 0;      // the line at the last point, ns after that point
        double rmsNs = 0, peakNs = 0;
    };

    /**
     *  A MIDI clock says 24 times a quarter note "now", and each "now" is late by a different amount.
     *  This fits a line through the last kWindow of them. With n ticks and a jitter of s, the error of
     *  the period is s * sqrt(12 / n^3): for 96 ticks and 1 ms of jitter, about 0.01 bpm at 120.
     *  When five ticks in a row fall off the line on the same side the tempo has changed, and only those count.
     */
    class MidiFollower
    {
    public:
        void reset() { mTicks.clear(); mFit = {}; mRun = mMissedRun = 0; }
        /** One tick. False: not later than the one before, and ignored. */
        bool tick(int64_t ns);

        /** The tempo is worth using / worth showing. */
        bool usable() const { return (int)mTicks.size() >= kUsable && inRange(); }
        bool locked() const { return (int)mTicks.size() >= kLocked && inRange(); }
        double bpm() const { return mFit.nsPerStep > 0 ? 6e10 / 24 / mFit.nsPerStep : 0; }
        /** One standard deviation of bpm(), from the jitter that was measured. */
        double bpmError() const;
        /** How far the ticks lie from the line: the jitter, all sources of it together. */
        double jitterRmsMs() const { return mFit.rmsNs / 1e6; }
        double jitterPeakMs() const { return mFit.peakNs / 1e6; }

        int64_t count() const { return mTicks.empty() ? 0 : mTicks.back().index; }
        /** The tick number at a time, smoothed; between ticks it has a fraction. */
        double indexAt(int64_t ns) const;
        int64_t lastNs() const { return mTicks.empty() ? 0 : mTicks.back().ns; }
        bool empty() const { return mTicks.empty(); }

        static constexpr int kWindow = 96, kUsable = 6, kLocked = 12;
        /** The slowest tempo has 125 ms between ticks; four times that is silence. */
        static constexpr int64_t kLostNs = 500000000;

    private:
        struct Tick { int64_t index, ns; };
        bool inRange() const { return bpm() >= kMinBpm - 0.5 && bpm() <= kMaxBpm + 0.5; }
        void fit();
        std::vector<Tick> mTicks;
        Line mFit;
        int mRun = 0;        // ticks in a row off the line; the sign is the side
        int mMissedRun = 0;  // gaps in a row that looked like a lost tick
        int64_t mAdded = 0;  // ... and how many ticks were counted for them
    };

    class TapTempo
    {
    public:
        /** The tempo in bpm, or 0 when there is only one tap yet. */
        double tap(int64_t ns);
        int taps() const { return (int)mTimes.size(); }
        void reset() { mTimes.clear(); }
        /** Longer than one beat at the slowest tempo: a new count. */
        static constexpr int64_t kPauseNs = 3200000000;
        static constexpr int kMost = 8;

    private:
        std::vector<int64_t> mTimes;
    };
}
}
