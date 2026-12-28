/*
 *  synos-clock — Transport: what a command does to a Timeline (R-CLOCK-5, R-CLOCK-6). No device, no
 *  thread, no clock of its own: the time is an argument, so a test decides it.
 *
 *  Each change first moves the anchor to `now` with the position it has there, so the position is the
 *  same number just before and just after.
 */
#pragma once
#include "clock/Page.h"

namespace arstro
{
namespace clock
{
    class Transport
    {
    public:
        const Timeline &timeline() const { return t; }
        void adopt(const Timeline &from) { t = from; }

        void setTempo(int64_t now, double bpm)
        {
            anchor(now);
            t.bpm = bpm;
            t.beatsPerNs = bpm / 6e10;
            ++t.generation;
        }
        void setSignature(int64_t now, int numerator, int denominator)
        {
            // The bar we are in keeps its start and its number.
            const double beat = t.beatAt(now);
            const Timeline::Position p = t.positionOf(beat);
            t.barBeat += (double)(p.bar - t.barNumber) * t.quartersPerBar();
            t.barNumber = p.bar;
            t.numerator = (uint8_t)numerator;
            t.denominator = (uint8_t)denominator;
            ++t.generation;
        }
        void setMidi(int64_t now, bool on)
        {
            anchor(now);
            t.midi = on;
            t.beatsPerNs = t.bpm / 6e10;
            ++t.generation;
        }
        void play(int64_t now)
        {
            if (t.playing) return;
            t.anchorNs = now;
            t.playing = true;
            ++t.generation;
        }
        void stop(int64_t now)
        {
            if (!t.playing) return;
            anchor(now);
            t.playing = false;
            ++t.generation;
        }
        /** Every bar from the beginning then has the signature of now: the clock keeps no list of changes. */
        void locate(int64_t now, int64_t bar, int beat)
        {
            t.barBeat = 0;
            t.barNumber = 1;
            moveTo(now, (double)(bar - 1) * t.quartersPerBar() + (beat - 1) * t.quartersPerBeat());
        }
        void moveTo(int64_t now, double beat)
        {
            t.anchorNs = now;
            t.anchorBeat = beat;
            ++t.generation;
        }
        /** False, and nothing changes, when that is before the beginning. */
        bool nudge(int64_t now, double ms)
        {
            const double to = t.beatAt(now) + ms * 1e6 * t.beatsPerNs;
            if (to < 0) return false;
            moveTo(now, to);
            return true;
        }
        /** Following: be at `target` half a beat from now, by running a little faster or slower, never by
         *  a step. True when the distance was too big for that and the position did jump. */
        bool steer(int64_t now, double target, double bpm)
        {
            const double off = target - t.beatAt(now);
            t.bpm = bpm;
            t.beatsPerNs = bpm / 6e10;
            if (!t.playing) return false;
            if (std::fabs(off) > kJump) { moveTo(now, target); return true; }
            t.anchorBeat = target - off;
            t.anchorNs = now;
            t.beatsPerNs *= 1 + std::fmin(std::fmax(off / 0.5, -0.1), 0.1);
            return false;
        }
        static constexpr double kJump = 0.125;

    private:
        void anchor(int64_t now) { t.anchorBeat = t.beatAt(now); t.anchorNs = now; }
        Timeline t;
    };
}
}
