#include "AudioOutPulse.h"
#include <algorithm>
#include <thread>

namespace arstro
{
namespace solaris_host
{
    using Clock = std::chrono::steady_clock;
    static constexpr std::chrono::seconds kStall{1};

    AudioOutPulse::~AudioOutPulse()
    {
        if (!mPa.good() || stalled()) return;
        // what is queued is heard out — it is a few buffers, so a short wait is enough
        const double left = std::clamp(latency(), 0.0, 0.3);
        std::this_thread::sleep_for(std::chrono::duration<double>(left));
    }

    void AudioOutPulse::onRoom(pa_stream *, size_t, void *self)
    {
        auto *me = (AudioOutPulse *)self;
        { std::lock_guard<std::mutex> l(me->mMx); me->mAsked = true; }
        me->mRoom.notify_one();
    }

    bool AudioOutPulse::open(const std::string &device, int rate, int channels, int bufferFrames, std::string &err)
    {
        mChannels = channels;
        mRate = rate;
        mStalled.store(false);
        pa_sample_spec ss;
        ss.format = PA_SAMPLE_FLOAT32NE;
        ss.channels = (uint8_t)channels;
        ss.rate = (uint32_t)rate; // the server resamples when the device runs at another rate (R-DEV-7)
        pa_buffer_attr attr;
        const uint32_t bytes = (uint32_t)bufferFrames * (uint32_t)channels * sizeof(float);
        attr.maxlength = (uint32_t)-1;
        attr.tlength = 2 * bytes;  // two buffers queued: the latency the Settings dialog quotes, ×2
        attr.prebuf = (uint32_t)-1;
        attr.minreq = bytes;
        attr.fragsize = (uint32_t)-1;
        return mPa.open(false, device, "playback", ss, attr, onRoom, this, err);
    }

    size_t AudioOutPulse::put(const float *x, size_t bytes)
    {
        PulseStream::Lock l(mPa.loop());
        if (!mPa.good()) return 0;
        const size_t room = pa_stream_writable_size(mPa.stream()), frame = (size_t)mChannels * sizeof(float);
        if (room == (size_t)-1) return 0;
        const size_t n = std::min(bytes, room) / frame * frame;
        return n > 0 && pa_stream_write(mPa.stream(), x, n, nullptr, 0, PA_SEEK_RELATIVE) >= 0 ? n : 0;
    }

    bool AudioOutPulse::write(const float *interleaved, int frames)
    {
        if (!mPa.loop() || frames <= 0) return false;
        const auto begun = Clock::now();
        size_t at = 0;
        const size_t bytes = (size_t)frames * (size_t)mChannels * sizeof(float);
        auto moved = begun;
        for (;;)
        {
            { std::lock_guard<std::mutex> l(mMx); mAsked = false; }
            const size_t n = put(interleaved + at / sizeof(float), bytes - at);
            at += n;
            if (n > 0) { moved = Clock::now(); mStalled.store(false, std::memory_order_relaxed); }
            if (at >= bytes) return true;
            // once it has stopped, a write is as long as its sound and what found no room is dropped
            const auto end = stalled() ? begun + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>((double)frames / mRate)) : moved + kStall;
            std::unique_lock<std::mutex> l(mMx);
            if (!mRoom.wait_until(l, end, [&] { return mAsked; }))
            {
                mStalled.store(true, std::memory_order_relaxed);
                return false;
            }
        }
    }

    double AudioOutPulse::latency()
    {
        if (!mPa.loop()) return 0.0;
        PulseStream::Lock l(mPa.loop());
        return mPa.latency();
    }

    void AudioOutPulse::flush()
    {
        if (!mPa.loop()) return;
        PulseStream::Lock l(mPa.loop());
        mPa.flush();
    }
}
}
