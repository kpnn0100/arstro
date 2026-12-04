/*
 *  Pulsar — the engine: the DSP library's `pulsar` device played live (P-ENG-1…4).
 *
 *  No sound lives here (Solaris law 1): the instrument is `DeviceRegistry::create("pulsar")` — the analog synth's
 *  voice through its own rack — and this class only PLAYS it: it holds the values a front end shows, carries every
 *  change to the thread that renders through a lock-free queue, keeps the song's beat for the LFO and the pump, and
 *  renders blocks. The same class renders offline (`pulsar render`), so what a test measures is what a player hears.
 *
 *  Threads. The CONTROL thread (a window, a script) calls `set`, `setTempo`, `loadPreset`, and reads `value`; it and
 *  a MIDI thread may both call `note`, `bend`, `mod`, `allNotesOff`. The AUDIO thread calls `render` and nothing
 *  else. Between them: one ring, sized so a whole preset fits many times over — its writers take a mutex among
 *  themselves, its one reader takes nothing, so `render` never allocates, locks or waits. Offline all are the one
 *  thread, and the order of calls is the order of events.
 */
#pragma once
#include "device/Device.h"
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace arstro
{
namespace pulsar
{
    class PulsarEngine
    {
    public:
        static constexpr int kRate = 48000;
        static constexpr int kBlock = 128;      // the most `render` hands the device at once: a change waits this long at most
        static constexpr int kQueue = 4096;

        explicit PulsarEngine(double bpm = 140.0);

        const DeviceType &type() const { return *mType; }
        int paramCount() const { return (int)mType->params.size(); }

        // ── the control thread ──
        /** A parameter's value, in engineering units — what was last set (clamped as the registry says). */
        double value(int index) const;
        double value(const std::string &name) const { return value(mType->paramIndex(name)); }
        /** False for an index the type does not have, or when the queue is full (nothing changed). */
        bool set(int index, double value);
        bool set(const std::string &name, double value) { return set(mType->paramIndex(name), value); }
        /** A key: velocity 1 … 127 down, 0 up. */
        void note(int pitch, int velocity);
        void bend(double amount);               // −1 … +1
        void mod(double amount);                // 0 … 1
        void allNotesOff();
        double tempo() const { return mBpm; }
        void setTempo(double bpm);              // 40 … 240
        /** A preset in Solaris's text (`arstro-preset = 1`, `type = pulsar`, `name = …`, `<param> = <value>`):
         *  every parameter back to its default, then the file's. A line it does not understand is refused BY NAME
         *  and nothing changes. An analog synth's preset is accepted — its parameters are Pulsar's first. */
        bool loadPreset(const std::string &text, std::string &name, std::string &err);
        /** The values as that text — what `loadPreset` reads back to the same values. */
        std::string presetText(const std::string &name) const;

        // ── the audio thread ──
        /** `frames` interleaved stereo floats: the changes waiting are applied, then the device renders. */
        void render(float *interleaved, int frames);

        // ── either ──
        /** The loudest sample of the last second or so, decaying: a lamp reads it. */
        double level() const { return mLevel.load(std::memory_order_relaxed); }
        int voices() const { return mVoices.load(std::memory_order_relaxed); }

    private:
        struct Msg
        {
            enum Kind { Param, Note, Bend, Mod, Tempo, Panic } kind = Param;
            int a = 0;
            double v = 0.0;
        };
        bool push(const Msg &m);
        void apply(const Msg &m);

        const DeviceType *mType;
        std::unique_ptr<Device> mDevice;
        std::vector<double> mShadow;            // the control thread's copy
        double mBpm;
        std::array<Msg, kQueue> mRing;
        std::atomic<unsigned> mHead{0}, mTail{0};
        std::mutex mWriters;                    // the ring's writers, among themselves
        std::array<Sample, kBlock> mL{}, mR{};
        long long mPos = 0;                     // samples rendered: the song's position
        double mSamplesPerBeat;
        std::atomic<double> mLevel{0.0};
        std::atomic<int> mVoices{0};
    };
}
}
