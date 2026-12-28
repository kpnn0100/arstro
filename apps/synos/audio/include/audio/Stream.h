/*
 *  arstro::audio — how a synos app makes and hears sound (R-AUDIO-18). It hides PipeWire.
 *
 *      arstro::audio::Stream s;
 *      std::string error;
 *      s.open({"synth", 0, 2}, [&](const arstro::audio::Block &b) {
 *          for (uint32_t i = 0; i < b.frames; ++i) b.out[0][i] = b.out[1][i] = next();
 *      }, error);
 *
 *  THE CALLBACK RUNS ON THE REAL-TIME THREAD, once for each block, in step with every other app and
 *  the sound card. A block of 64 frames at 48 kHz lasts 1.3 ms and the time is shared. So in it:
 *    - no memory:  no new, malloc, push_back that grows, std::string, std::function that is made there;
 *    - no waiting: no mutex, no condition, no sleep, no file, no socket, no printf, no logging;
 *    - no surprises: no exception may leave it, and its longest run counts, not its average.
 *  Pass values in and out through std::atomic or a lock-free queue. Take what you need before open().
 *  A callback that never returns takes the app with it: the kernel kills a real-time thread that has
 *  not rested for about 2 seconds.
 *
 *  One callback that is late is a drop-out for the whole machine, and synos-audio names its node.
 *
 *  The node is connected to nothing (R-AUDIO-19): `synos-audio` (link, routes) decides who hears it. The
 *  callback runs all the same, with silence on inputs nobody feeds.
 *
 *  open(), close() and the readers belong to the app's own thread.
 */
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace arstro
{
namespace audio
{
    /** The largest block there is; a buffer of this many frames is always enough. */
    constexpr uint32_t kMaxFrames = 8192;

    /** One block. Everything in it is valid only until the callback returns. */
    struct Block
    {
        const float *const *in;     // in[channel][frame]; silence where nothing is connected
        float *const *out;          // out[channel][frame]; zeroed, so what is not written is silence
        uint32_t inputs, outputs;
        uint32_t frames;            // may differ from the last block's
        uint32_t rate;              // Hz; may change while running
        uint64_t position;          // frames since the graph's clock began; it jumps after a drop-out
    };
    using Callback = std::function<void(const Block &)>;

    struct Config
    {
        std::string name = {};      // the node's name: what links and remembered routes call it
        int inputs = 0, outputs = 2;
        /** Frames a block should have at most, 0 = no wish. The graph runs at the smallest wish of all,
         *  unless `synos-audio` forces a quantum. */
        int quantum = 0;
        std::string description = {};  // for people; the name when empty
    };

    class Stream
    {
    public:
        Stream();
        ~Stream();
        Stream(const Stream &) = delete;
        Stream &operator=(const Stream &) = delete;

        /** False with the reason: no PipeWire, a bad config. Waits two seconds at most. */
        bool open(const Config &config, Callback callback, std::string &error);
        /** After it returns the callback is not running and will not run. */
        void close();

        /** Open, and the connection still stands. */
        bool isOpen() const;
        /** Why the stream ended by itself (PipeWire went away). "" when it did not. Open it again. */
        std::string error() const;
        /** From the last block; 0 before the first. */
        uint32_t rate() const;
        uint32_t frames() const;
        uint64_t blocks() const;
        /** Whether the callback's thread really has real-time priority. False before the first block. */
        bool realtime() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> d;
    };
}
}
