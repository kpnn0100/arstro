/*
 *  solaris_host — a capture device through the sound server (R-REC-1, R-DEV-8): PulseAudio's API, which
 *  PipeWire also serves. The server's thread pushes what arrives into an AudioRing and nothing waits for a device (R-DEV-12); the
 *  player takes a block from the ring each cycle and never waits either — what has not arrived is silence, counted.
 *  The latency is taken as each piece arrives and handed over through an atomic.
 */
#pragma once
#include "AudioIn.h"
#include "AudioRing.h"
#include "PulseStream.h"
#include <atomic>
#include <vector>

namespace arstro
{
namespace solaris_host
{
    class AudioInPulse : public solaris::IAudioIn
    {
    public:
        ~AudioInPulse() override;
        bool open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err) override;
        int read(float *interleaved, int frames) override;
        double latency() override;
        long long missed() const override { return mMissed.load() + mRing.dropped(); }
        /** R-DEV-2: the ring's frames and when its last block landed. */
        bool held(long long &frames, long long &lastNs, int &lastFrames) const override
        {
            frames = mRing.filled();
            return mStamp.read(lastNs, lastFrames);
        }

    private:
        static void onSound(pa_stream *s, size_t, void *self);
        AudioRing mRing;
        solaris::CaptureStamp mStamp; // R-DEV-2: each block's landing
        std::atomic<double> mServerLatency{0};
        std::atomic<long long> mMissed{0};
        int mChannels = 2, mRate = 48000, mBuffer = 256;
        std::vector<float> mSilence; // a hole in what arrived
        PulseStream mPa; // last: closed first, before what its thread writes to
    };
}
}
