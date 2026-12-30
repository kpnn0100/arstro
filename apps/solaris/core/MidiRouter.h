/*
 *  solaris_core — the MIDI ROUTER (R-MIDI-4/5): which instruments a key reaches, and as which note.
 *
 *  Two halves. `compileMidi` (the service's thread) turns the machine's named ports, the song's fixed instruments, the
 *  armed strip and the macros' triggers into a TABLE: every way from a device to an instrument, flattened, with each
 *  port's filter on the way. `MidiRouter` (the audio thread — whichever player runs, one at a time) takes the newest
 *  table at the start of a block and plays the keyboard's messages through it, without a lock or an allocation.
 *
 *  A key remembers what it began: its note-off ends those very notes, whatever the transpose, the range or the armed
 *  strip became meanwhile — so nothing hangs.
 */
#pragma once
#include "MidiIn.h"
#include "base/LockFreeQueue.h"
#include <array>
#include <atomic>
#include <bitset>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris
{
    /** R-MIDI-4: a named port — the machine's. `from` names devices and other named ports. */
    struct MidiRoute
    {
        std::string name;
        std::vector<std::string> from;
        int transpose = 0;            // semitones, after the range
        int low = 0, high = 127;      // the keys that pass, as they arrive
        int channel = 0;              // 1 … 16; 0 any
        bool on = true;
        int shift = 0;                // the session's live transpose, on top (never saved)
    };

    struct MidiTable
    {
        static constexpr int kSources = 32;
        struct Step
        {
            int transpose = 0, low = 0, high = 127, channel = 0;
        };
        struct Path
        {
            int source = 0, dest = 0;
            std::vector<Step> steps;
        };
        struct Dest
        {
            int key = -1;             // the strip's own number (its id's) — an engine swap renumbers `strip`, never this
            int strip = -1;           // its place in the engine that plays now
        };
        std::vector<Path> paths;
        std::vector<Dest> dests;
        int armed = -1;               // the armed instrument strip's dest, −1 none
        bool armedFree = false;       // it is fixed to no port: it hears what no fixed instrument took
        int recordStrip = -1;         // whose notes a recording keeps (an engine strip)
        std::array<bool, kSources> keyboard{};                 // a device the armed strip listens to (`midiInputs`)
        std::array<std::bitset<128>, kSources> quietNotes{}, quietControls{}; // a macro's triggers: they make no sound
        std::string signature() const; // equal text, equal table
    };

    /** The key and the number that reach the port `name` when `pitch` is pressed on device `device` (−1: they do not) —
     *  as they ARRIVE there, before its own filter. */
    int midiArrivesAt(const std::vector<MidiRoute> &routes, const std::string &name, const std::string &device, int pitch, int channel);
    /** Whether device `device` feeds the port `name`, however deep (filters and switches aside). */
    bool midiFeeds(const std::vector<MidiRoute> &routes, const std::string &name, const std::string &device);
    /** A circle through `name` ("" none): the ports on it, for the refusal. */
    std::string midiCircle(const std::vector<MidiRoute> &routes, const std::string &name);

    struct MidiFixed
    {
        int key = -1, strip = -1;
        std::string port;             // "" the armed strip, fixed to nothing
    };
    /** Every way from `sources` (device names, by index) to the fixed instruments. */
    void compileMidi(const std::vector<MidiRoute> &routes, const std::vector<std::string> &sources, const std::vector<MidiFixed> &fixed, MidiTable &out);

    class MidiRouter
    {
    public:
        MidiRouter() = default;
        ~MidiRouter();
        MidiRouter(const MidiRouter &) = delete;
        MidiRouter &operator=(const MidiRouter &) = delete;

        // ── the service's thread ──
        void publish(MidiTable table);
        void collect();
        /** Every note ended at the next block (R-MIDI-4, `midi panic`). */
        void panic() { mPanic.store(true); }
        /** No consumer runs: what was held belonged to an engine that is gone. */
        void reset();

        // ── the audio thread ── `note(strip, pitch, velocity)` (velocity 0 its end), `control(strip, kind, value)` (0 bend, 1 mod)
        template <class N> void begin(N note);
        template <class N, class C> void handle(const MidiEvent &e, N note, C control);
        const MidiTable *table() const { return mTable; }

    private:
        static constexpr int kSlots = 64, kEach = 6;
        struct Slot // one instrument strip playing live
        {
            int key = -1, strip = -1;
            SustainPedal pedal;
            std::bitset<128> pedalled;             // let go while the pedal was down
            std::array<uint8_t, 128> count{};      // how many keys hold each note
        };
        struct Held // one key down: the notes it began
        {
            uint8_t n = 0;
            std::array<uint8_t, kEach> slot{}, pitch{};
        };
        int slotOf(int dest) const
        {
            if (dest < 0 || dest >= (int)mTable->dests.size()) return -1;
            const int key = mTable->dests[(size_t)dest].key;
            for (int i = 0; i < kSlots; ++i)
                if (mSlots[(size_t)i].key == key) return i;
            return -1;
        }
        template <class N> void silence(Slot &s, N note);
        template <class N> void press(int slot, int pitch, int velocity, Held &h, N note);
        template <class N> void release(Held &h, N note);

        MidiTable *mTable = nullptr;               // the audio thread's
        std::atomic<MidiTable *> mNext{nullptr};
        LockFreeQueue<MidiTable *> mRetired{256};
        std::atomic<bool> mPanic{false};
        std::array<Slot, kSlots> mSlots{};
        std::array<std::array<Held, 128>, MidiTable::kSources> mHeld{};
    };

    // ── the audio thread's half ──────────────────────────────────────────────────────────────────

    template <class N> void MidiRouter::silence(Slot &s, N note)
    {
        for (int p = 0; p < 128; ++p)
            if (s.count[(size_t)p] || s.pedalled.test((size_t)p)) note(s.strip, p, 0);
        s.count.fill(0);
        s.pedalled.reset();
        s.pedal.reset();
    }

    template <class N> void MidiRouter::begin(N note)
    {
        if (MidiTable *next = mNext.exchange(nullptr, std::memory_order_acq_rel))
        {
            MidiTable *old = mTable;
            mTable = next;
            bool gone = false;
            std::array<bool, kSlots> dropped{};
            for (int i = 0; i < kSlots; ++i)
            {
                Slot &s = mSlots[(size_t)i];
                if (s.key < 0) continue;
                const MidiTable::Dest *at = nullptr;
                for (const auto &d : next->dests)
                    if (d.key == s.key) at = &d;
                if (at) { s.strip = at->strip; continue; }
                silence(s, note); // no longer played: what it still held is let go where it was
                s.key = s.strip = -1;
                dropped[(size_t)i] = gone = true;
            }
            if (gone)
                for (auto &src : mHeld)
                    for (Held &h : src)
                        for (int k = h.n - 1; k >= 0; --k)
                            if (dropped[h.slot[(size_t)k]])
                            {
                                --h.n;
                                h.slot[(size_t)k] = h.slot[h.n];
                                h.pitch[(size_t)k] = h.pitch[h.n];
                            }
            for (const auto &d : next->dests)
            {
                bool there = false;
                int free = -1;
                for (int i = kSlots - 1; i >= 0; --i)
                {
                    if (mSlots[(size_t)i].key == d.key) there = true;
                    if (mSlots[(size_t)i].key < 0) free = i;
                }
                if (there || free < 0) continue;
                mSlots[(size_t)free].key = d.key;
                mSlots[(size_t)free].strip = d.strip;
            }
            if (old && !mRetired.push(old)) { /* the service collects before each publish: never full */ }
        }
        if (mPanic.exchange(false, std::memory_order_acq_rel))
        {
            for (Slot &s : mSlots)
                if (s.key >= 0) silence(s, note);
            for (auto &src : mHeld)
                for (Held &h : src) h.n = 0;
        }
    }

    template <class N> void MidiRouter::press(int slot, int pitch, int velocity, Held &h, N note)
    {
        if (slot < 0 || pitch < 0 || pitch > 127 || h.n >= kEach) return;
        for (int k = 0; k < h.n; ++k)
            if (h.slot[(size_t)k] == slot && h.pitch[(size_t)k] == pitch) return; // two ways to one note: one note
        Slot &s = mSlots[(size_t)slot];
        if (s.pedal.on(pitch) || s.count[(size_t)pitch]) note(s.strip, pitch, 0); // struck again: a fresh attack
        s.pedalled.reset((size_t)pitch);
        ++s.count[(size_t)pitch];
        h.slot[h.n] = (uint8_t)slot;
        h.pitch[h.n] = (uint8_t)pitch;
        ++h.n;
        note(s.strip, pitch, velocity);
    }

    template <class N> void MidiRouter::release(Held &h, N note)
    {
        for (int k = 0; k < h.n; ++k)
        {
            Slot &s = mSlots[h.slot[(size_t)k]];
            const int p = h.pitch[(size_t)k];
            if (!s.count[(size_t)p] || --s.count[(size_t)p]) continue; // another key holds it still
            if (s.pedal.off(p)) note(s.strip, p, 0);
            else s.pedalled.set((size_t)p);
        }
        h.n = 0;
    }

    template <class N, class C> void MidiRouter::handle(const MidiEvent &e, N note, C control)
    {
        if (!mTable || e.source >= MidiTable::kSources) return;
        const int src = e.source, number = e.d1 & 0x7F, channel = (e.status & 0x0F) + 1;
        const MidiTable &t = *mTable;
        const int armed = t.armedFree && t.keyboard[(size_t)src] ? slotOf(t.armed) : -1;
        if (e.noteOn())
        {
            Held &h = mHeld[(size_t)src][(size_t)number];
            release(h, note);
            if (t.quietNotes[(size_t)src].test((size_t)number)) return;
            for (const auto &p : t.paths)
            {
                if (p.source != src) continue;
                int pitch = number;
                bool passes = true;
                for (const auto &st : p.steps)
                {
                    if (pitch < st.low || pitch > st.high || (st.channel && st.channel != channel)) { passes = false; break; }
                    pitch += st.transpose;
                    if (pitch < 0 || pitch > 127) { passes = false; break; }
                }
                if (passes) press(slotOf(p.dest), pitch, e.d2 & 0x7F, h, note);
            }
            if (h.n == 0) press(armed, number, e.d2 & 0x7F, h, note); // no fixed instrument took it: the armed one's
            return;
        }
        if (e.noteOff()) { release(mHeld[(size_t)src][(size_t)number], note); return; }
        const bool bend = e.kind() == 0xE0, cc = e.kind() == 0xB0;
        if (!bend && !cc) return;
        if (cc && (number == 120 || number == 123)) // all sound / all notes off: this device's
        {
            for (Held &h : mHeld[(size_t)src])
                if (h.n) release(h, note);
        }
        if (cc && t.quietControls[(size_t)src].test((size_t)number)) return;
        // a wheel or a pedal reaches every instrument the device plays, whatever keys pass
        std::array<bool, kSlots> done{};
        auto reach = [&](int slot) {
            if (slot < 0 || done[(size_t)slot]) return;
            done[(size_t)slot] = true;
            Slot &s = mSlots[(size_t)slot];
            auto up = [&](int p) { s.pedalled.reset((size_t)p); if (!s.count[(size_t)p]) note(s.strip, p, 0); };
            if (bend) control(s.strip, 0, std::min(1.0, std::max(-1.0, (((e.d2 & 0x7F) << 7 | (e.d1 & 0x7F)) - 8192) / 8192.0)));
            else if (number == 1) control(s.strip, 1, (e.d2 & 0x7F) / 127.0);
            else if (number == 64) s.pedal.pedal(e.d2, up);
            else if (number == 120 || number == 123) s.pedal.pedal(0, up);
        };
        for (const auto &p : t.paths)
        {
            if (p.source != src) continue;
            bool passes = true;
            for (const auto &st : p.steps) passes = passes && (!st.channel || st.channel == channel);
            if (passes) reach(slotOf(p.dest));
        }
        reach(armed);
    }
}
}
