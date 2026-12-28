/*
 *  arstro::clock — the shared page (R-CLOCK-1…4). Its layout, how it is read, and the arithmetic of
 *  a position. Header only: everything here may run in a real-time audio thread. It takes no lock,
 *  allocates nothing and makes no system call.
 *
 *  The file is <runtime dir>/clock.page, kPageBytes long. All numbers are in the machine's own byte
 *  order; the page never leaves the machine.
 *
 *      offset  size  field
 *           0     4  magic      "SCLK"; written last when the page is made
 *           4     4  version    kVersion
 *           8     4  bytes      kPageBytes
 *          12     4  pid        of the service that writes it
 *          64     4  seq        the writer's counter (below); also a futex word
 *          68     4  life       1 while the service runs, 0 after a clean end
 *          72     8  heartbeat  CLOCK_MONOTONIC ns, ten times a second
 *         128    64  copy 0     one Timeline as eight 64-bit words, in the order of kWords
 *         192    64  copy 1     the same
 *
 *  WHY TWO COPIES. With one copy a reader has to wait while a write is going on. An audio thread that
 *  pre-empts the writer on the same core would then wait for ever. Here `seq` says which copy is at
 *  rest: even: copy 0; odd: copy 1. The writer makes seq odd, writes copy 0, makes it even, writes
 *  copy 1. A writer stopped anywhere leaves one whole copy, and seq points at it. A reader tries again
 *  only when seq moved while it was reading, that is, when the writer did get on.
 */
#pragma once
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <limits>

namespace arstro
{
namespace clock
{
    constexpr uint32_t kMagic = 0x4b4c4353;  // "SCLK" in memory on a little-endian machine
    constexpr uint32_t kVersion = 1;
    constexpr uint32_t kPageBytes = 4096;
    /** No heartbeat for this long: the service is not running. */
    constexpr int64_t kStaleNs = 1000000000;
    /** Readers go on counting for this long after the last heartbeat, and a service that comes back
     *  within it takes over (R-CLOCK-13). */
    constexpr int64_t kGraceNs = 10000000000;
    /** nsAtBeat() of a transport that stands still. */
    constexpr int64_t kNever = std::numeric_limits<int64_t>::max();

    /** CLOCK_MONOTONIC. On the usual clock sources (tsc, arch_sys_counter) this is no system call. */
    inline int64_t monotonicNs()
    {
        timespec t;
        ::clock_gettime(CLOCK_MONOTONIC, &t);
        return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
    }

    /** One whole state of the clock. A beat here is a quarter note, counted from 0. */
    struct Timeline
    {
        uint64_t generation = 0;     // goes up when tempo, transport, signature or source is changed,
                                     // not while the tempo follows a MIDI clock
        int64_t anchorNs = 0;        // at this time ...
        double anchorBeat = 0;       // ... the position was this
        double beatsPerNs = 120 / 6e10;  // the slope to use. Near bpm/6e10; not equal while following MIDI
        double bpm = 120;            // the tempo to show
        double barBeat = 0;          // a bar starts at this beat ...
        int64_t barNumber = 1;       // ... and this is its number
        bool playing = false;
        bool midi = false;           // the source is an incoming MIDI clock
        uint8_t numerator = 4, denominator = 4;

        double beatAt(int64_t ns) const { return playing ? anchorBeat + (double)(ns - anchorNs) * beatsPerNs : anchorBeat; }
        /** When the position is, or was, `beat`. kNever when it stands still. */
        int64_t nsAtBeat(double beat) const
        {
            return playing ? anchorNs + (int64_t)std::llround((beat - anchorBeat) / beatsPerNs) : kNever;
        }
        double quartersPerBeat() const { return 4.0 / denominator; }
        double quartersPerBar() const { return numerator * quartersPerBeat(); }

        struct Position { int64_t bar; int beat; double phase; };
        Position positionOf(double beat) const
        {
            const double bars = std::floor((beat - barBeat) / quartersPerBar());
            const double units = (beat - barBeat - bars * quartersPerBar()) / quartersPerBeat();
            const double whole = std::fmin(std::fmax(std::floor(units), 0.0), numerator - 1.0);
            return {barNumber + (int64_t)bars, (int)whole + 1, std::fmin(std::fmax(units - whole, 0.0), 1.0)};
        }
    };

    constexpr int kWords = 8;
    struct Page
    {
        std::atomic<uint32_t> magic, version, bytes, pid;
        alignas(64) std::atomic<uint32_t> seq;
        std::atomic<uint32_t> life;
        std::atomic<int64_t> heartbeat;
        alignas(64) std::atomic<uint64_t> copy[2][kWords];
    };
    static_assert(offsetof(Page, seq) == 64 && offsetof(Page, heartbeat) == 72 && offsetof(Page, copy) == 128 && sizeof(Page) == 256,
                  "the layout is an interface: change kVersion with it");
    static_assert(std::atomic<uint64_t>::is_always_lock_free && std::atomic<uint32_t>::is_always_lock_free,
                  "a page shared between programs needs lock-free atomics");

    // ── a Timeline as words ──────────────────────────────────────────────────────────────────
    inline uint64_t bitsOf(double v) { uint64_t u; std::memcpy(&u, &v, 8); return u; }
    inline double doubleOf(uint64_t u) { double v; std::memcpy(&v, &u, 8); return v; }

    inline void pack(const Timeline &t, uint64_t (&w)[kWords])
    {
        w[0] = t.generation;
        w[1] = (uint64_t)t.anchorNs;
        w[2] = bitsOf(t.anchorBeat);
        w[3] = bitsOf(t.beatsPerNs);
        w[4] = bitsOf(t.bpm);
        w[5] = bitsOf(t.barBeat);
        w[6] = (uint64_t)t.barNumber;
        w[7] = (uint64_t)t.playing | (uint64_t)t.midi << 8 | (uint64_t)t.numerator << 16 | (uint64_t)t.denominator << 24;
    }
    inline void unpack(const uint64_t (&w)[kWords], Timeline &t)
    {
        t.generation = w[0];
        t.anchorNs = (int64_t)w[1];
        t.anchorBeat = doubleOf(w[2]);
        t.beatsPerNs = doubleOf(w[3]);
        t.bpm = doubleOf(w[4]);
        t.barBeat = doubleOf(w[5]);
        t.barNumber = (int64_t)w[6];
        t.playing = w[7] & 1;
        t.midi = w[7] >> 8 & 1;
        t.numerator = (uint8_t)(w[7] >> 16);
        t.denominator = (uint8_t)(w[7] >> 24);
    }

    // The words are atomics too, with acquire and release, so the order holds on ARM and a thread
    // sanitizer can check it. (A reader that sees a new word also sees the seq written before it.)
    inline void writeCopy(Page &p, int which, const uint64_t (&w)[kWords])
    {
        for (int i = 0; i < kWords; ++i) p.copy[which][i].store(w[i], std::memory_order_release);
    }

    /** False only when the writer got on 64 times during one read, which a real one cannot; `out` is
     *  then untouched. */
    inline bool readPage(const Page &p, Timeline &out)
    {
        for (int tries = 0; tries < 64; ++tries)
        {
            const uint32_t s = p.seq.load(std::memory_order_acquire);
            uint64_t w[kWords];
            for (int i = 0; i < kWords; ++i) w[i] = p.copy[s & 1][i].load(std::memory_order_acquire);
            if (p.seq.load(std::memory_order_relaxed) != s) continue;
            unpack(w, out);
            return true;
        }
        return false;
    }

    /** One writer only. */
    inline void writePage(Page &p, const Timeline &t)
    {
        uint64_t w[kWords];
        pack(t, w);
        const uint32_t s = p.seq.load(std::memory_order_relaxed);
        p.seq.store(s + 1, std::memory_order_release);
        writeCopy(p, 0, w);
        p.seq.store(s + 2, std::memory_order_release);
        writeCopy(p, 1, w);
    }

    /** Make both copies whole again after a writer that died in the middle of a write. */
    inline void repairPage(Page &p)
    {
        Timeline t;
        if (!readPage(p, t)) return;
        uint64_t w[kWords];
        pack(t, w);
        const uint32_t s = p.seq.load(std::memory_order_relaxed);
        if (s & 1)
        {
            writeCopy(p, 0, w);
            p.seq.store(s + 1, std::memory_order_release);
        }
        writeCopy(p, 1, w);
    }
}
}
