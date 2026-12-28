/*
 *  arstro::clock — Clock: how a program reads the machine's tempo and transport.
 *
 *      Clock c;
 *      c.open();                              // not in the audio thread; false: c.error() says why
 *      // in the audio callback:
 *      const Now n = c.at(timeOfThisBlock);   // or c.now()
 *      if (n.running && n.playing) ...  n.bpm, n.bar, n.beat, n.phase, n.beatsTotal
 *      const int64_t ns = c.nsAtBeat(std::ceil(n.beatsTotal));   // when the next quarter note is
 *
 *  THREADS. now(), at(), beatAt(), nsAtBeat() and timeline() are real-time safe (see Page.h) and belong
 *  to ONE reading thread of each Clock; give every thread its own. open() may be called from one other
 *  thread at the same time, for example each second until the service is there.
 *
 *  WITHOUT THE SERVICE a Clock still answers: running=false and `reason`, 120 bpm, stopped. When the service
 *  dies the position goes on for kGraceNs and then stands still, so a restart is not heard.
 */
#pragma once
#include "clock/Page.h"
#include <string>
#include <vector>

namespace arstro
{
namespace clock
{
    struct Now
    {
        bool running = false;              // the service is there
        const char *reason = "";           // why not
        double bpm = 120;                  // quarter notes per minute
        bool playing = false;
        int64_t bar = 1;                   // from 1
        int beat = 1;                      // from 1, in units of the signature's lower number
        double phase = 0;                  // how far into that beat, 0 to 1
        double beatsTotal = 0;             // quarter notes since the beginning
        int numerator = 4, denominator = 4;
        bool midi = false;                 // the tempo comes from a MIDI clock
        uint64_t generation = 0;           // see Timeline
    };

    class Clock
    {
    public:
        Clock() = default;
        ~Clock();
        Clock(const Clock &) = delete;
        Clock &operator=(const Clock &) = delete;

        /** Map the page. "" means <runtime dir>/clock.page. Cheap when it is open already; finds the new
         *  page when the file was replaced. NOT real-time safe. */
        bool open(const std::string &path = "");
        const std::string &error() const { return mError; }

        Now now() { return at(monotonicNs()); }
        /** The clock at another time, usually when the block being made will be heard. */
        Now at(int64_t ns)
        {
            const Page *p = refresh();
            Now n;
            if (!p) { n.reason = "synos-clock is not running"; return n; }
            const Timeline t = held(p, ns);
            const double beat = t.beatAt(ns);
            const Timeline::Position pos = t.positionOf(beat);
            n.running = alive(p, ns);
            if (!n.running) n.reason = p->life.load(std::memory_order_acquire) ? "synos-clock does not answer" : "synos-clock is not running";
            n.bpm = t.bpm;
            n.playing = t.playing;
            n.bar = pos.bar;
            n.beat = pos.beat;
            n.phase = pos.phase;
            n.beatsTotal = beat;
            n.numerator = t.numerator;
            n.denominator = t.denominator;
            n.midi = t.midi;
            n.generation = t.generation;
            return n;
        }
        double beatAt(int64_t ns)
        {
            const Page *p = refresh();
            return p ? held(p, ns).beatAt(ns) : 0;
        }
        /** kNever when the transport stands still. */
        int64_t nsAtBeat(double beat) { return timeline(monotonicNs()).nsAtBeat(beat); }
        /** Everything at once, for a thread that works out many times from one reading. */
        Timeline timeline(int64_t ns)
        {
            const Page *p = refresh();
            return p ? held(p, ns) : Timeline{};
        }

        /** NOT real-time safe: sleep until `untilNs`, or until something on the page changes after
         *  `seenSeq`, whichever comes first. Read seq() BEFORE the timeline. */
        void waitChange(uint32_t seenSeq, int64_t untilNs) const;
        uint32_t seq() const
        {
            const Page *p = mPage.load(std::memory_order_acquire);
            return p ? p->seq.load(std::memory_order_acquire) : 0;
        }

    private:
        const Page *refresh()
        {
            const Page *p = mPage.load(std::memory_order_acquire);
            if (p) readPage(*p, mLast);
            return p;
        }
        static bool alive(const Page *p, int64_t ns)
        {
            return p->life.load(std::memory_order_acquire) == 1 && ns - p->heartbeat.load(std::memory_order_acquire) < kStaleNs;
        }
        /** What was read; standing still where the grace time ended when the service is long dead. */
        Timeline held(const Page *p, int64_t ns) const
        {
            Timeline t = mLast;
            const int64_t end = p->heartbeat.load(std::memory_order_acquire) + kGraceNs;
            if (t.playing && ns > end) { t.anchorBeat = t.beatAt(end); t.anchorNs = end; t.playing = false; }
            return t;
        }

        std::atomic<const Page *> mPage{nullptr};
        Timeline mLast;                      // the reading thread's
        std::string mError;                  // the opening thread's, as is the rest
        std::vector<const Page *> mMapped;   // an old page stays mapped: the reader may be on it
        uint64_t mDev = 0, mIno = 0;
    };

    /** <runtime dir>/clock.page */
    std::string pagePath();
}
}
