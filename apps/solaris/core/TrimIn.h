/*
 *  solaris_core — an input on the CLOCK's own device, kept close (R-REC-5). A host's capture starts filling its ring
 *  when it is opened; the audio thread starts reading a little later, block for block — so whatever landed in
 *  between (and whatever lands while the clock stalls: a slow block, a window dragged) would wait in the ring for
 *  ever, and every sound after it would be heard and recorded that much late (up to the ring's half second).
 *
 *  TrimIn is that input with the backlog dropped: when the capture holds more than the block asked for plus
 *  `kLimit` blocks, what is oldest is skipped until one block of cushion is left beside what is read. In step, a
 *  capture holds between none and two blocks, so nothing is ever skipped while things run as they should. A capture
 *  that cannot say what it holds (`held` false) is read as it is. An input on ANOTHER device is DriftIn's.
 */
#pragma once
#include "AudioIn.h"
#include <algorithm>
#include <atomic>
#include <memory>
#include <vector>

namespace arstro
{
namespace solaris
{
    class TrimIn : public IAudioIn
    {
    public:
        static constexpr int kLimit = 3;  // blocks beside the one read before the backlog is dropped
        static constexpr int kKeep = 1;   // blocks left as cushion after a drop

        TrimIn(std::unique_ptr<IAudioIn> in, int channels, int block)
            : mIn(std::move(in)), mChannels(std::max(1, channels)), mBlock(std::max(1, block)), mTmp((size_t)mBlock * (size_t)mChannels, 0.0f) {}
        bool open(const std::string &, int, int, int, std::string &) override { return true; } // opened before
        /** The audio thread: never blocks, never allocates. */
        int read(float *interleaved, int frames) override
        {
            long long held = 0, ns = 0;
            int last = 0;
            if (mIn->held(held, ns, last) && held > (long long)frames + (long long)kLimit * mBlock)
            {
                long long skip = held - ((long long)frames + (long long)kKeep * mBlock);
                mSkipped.fetch_add(skip, std::memory_order_relaxed);
                while (skip > 0)
                {
                    const int n = (int)std::min<long long>(mBlock, skip);
                    mIn->read(mTmp.data(), n);
                    skip -= n;
                }
            }
            return mIn->read(interleaved, frames);
        }
        double latency() override { return mIn->latency(); }
        long long missed() const override { return mIn->missed(); }
        bool held(long long &frames, long long &lastNs, int &lastFrames) const override { return mIn->held(frames, lastNs, lastFrames); }
        /** Frames dropped as backlog since it was made. */
        long long skipped() const { return mSkipped.load(std::memory_order_relaxed); }

    private:
        std::unique_ptr<IAudioIn> mIn;
        int mChannels, mBlock;
        std::vector<float> mTmp;
        std::atomic<long long> mSkipped{0};
    };
}
}
