#include "AudioInPulse.h"
#include <algorithm>

namespace arstro
{
namespace solaris_host
{
    AudioInPulse::~AudioInPulse() { mPa.close(); }

    void AudioInPulse::onSound(pa_stream *s, size_t, void *self)
    {
        auto *me = (AudioInPulse *)self;
        const size_t frame = (size_t)me->mChannels * sizeof(float);
        while (pa_stream_readable_size(s) > 0)
        {
            const void *data = nullptr;
            size_t bytes = 0;
            if (pa_stream_peek(s, &data, &bytes) < 0 || bytes == 0) break;
            for (size_t left = bytes / frame, at = 0; left > 0;)
            {
                const size_t n = data ? left : std::min(left, me->mSilence.size() / (size_t)me->mChannels);
                me->mRing.push(data ? (const float *)data + at * (size_t)me->mChannels : me->mSilence.data(), (int)n);
                at += n;
                left -= n;
            }
            pa_stream_drop(s);
            me->mStamp.mark((int)(bytes / frame)); // R-DEV-2: when it landed
        }
        me->mServerLatency.store(me->mPa.latency());
    }

    bool AudioInPulse::open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err)
    {
        mPa.close();
        mChannels = std::clamp(channels, 1, 2);
        mRate = rate;
        mBuffer = std::max(32, bufferFrames);
        pa_sample_spec ss;
        ss.format = PA_SAMPLE_FLOAT32NE;
        ss.channels = (uint8_t)mChannels;
        ss.rate = (uint32_t)rate; // the server resamples a device at another rate (R-DEV-7)
        pa_buffer_attr attr;
        attr.maxlength = (uint32_t)-1;
        attr.tlength = (uint32_t)-1;
        attr.prebuf = (uint32_t)-1;
        attr.minreq = (uint32_t)-1;
        attr.fragsize = (uint32_t)mBuffer * (uint32_t)mChannels * sizeof(float); // a fragment a buffer: what a read waits for
        mSilence.assign((size_t)mBuffer * (size_t)mChannels, 0.0f);
        mRing.reset(mChannels, std::max(8 * mBuffer, rate / 2)); // half a second between the server and the player
        mMissed.store(0);
        return mPa.open(true, device, "record", ss, attr, onSound, this, err);
    }

    int AudioInPulse::read(float *interleaved, int frames)
    {
        const int got = mRing.read(interleaved, frames); // what is missing is silence
        if (got < frames && mRing.xruns() > 0) mMissed.fetch_add(frames - got);
        return got;
    }

    double AudioInPulse::latency()
    {
        // what the server still holds, and what waits in the ring for the player
        return mServerLatency.load() + (double)mRing.filled() / std::max(1, mRate);
    }
}
}
