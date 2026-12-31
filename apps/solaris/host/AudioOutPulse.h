/*
 *  solaris_host — the clock device through the sound server (R-PLAY-1, R-DEV-8): PulseAudio's API, which PipeWire also
 *  serves. A write waits for room — that back-pressure is the clock — but not for ever (R-DEV-12): a device that takes
 *  nothing for a second is `stalled`, and from then on a write lasts as long as its sound would, so the song, the
 *  meters and a stop go on without it. It plays again when it takes sound again.
 */
#pragma once
#include "AudioOut.h"
#include "PulseStream.h"

namespace arstro
{
namespace solaris_host
{
    class AudioOutPulse : public solaris::IAudioOut
    {
    public:
        ~AudioOutPulse() override;
        bool open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err) override;
        bool write(const float *interleaved, int frames) override;
        double latency() override;
        void flush() override;
        bool stalled() const override { return mStalled.load(std::memory_order_relaxed); }

    private:
        static void onRoom(pa_stream *, size_t, void *self);
        size_t put(const float *x, size_t bytes); // what there is room for now
        PulseStream mPa;
        std::mutex mMx;
        std::condition_variable mRoom;
        bool mAsked = false;
        std::atomic<bool> mStalled{false};
        int mChannels = 2, mRate = 48000;
    };
}
}
