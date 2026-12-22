/*
 *  Aether's long delay line — Delay's echoes and Reverb's pre-delay (AE-9a). A whole number of samples late, so a repeat of
 *  a repeat loses nothing between two samples; a new lateness is faded to, never slid to, so no echo bends in pitch; and it
 *  forgets in no time at all: what was written before `forget()` reads as silence, with nothing to clear.
 */
#pragma once
#include "base/Sample.h"
#include <algorithm>
#include <vector>

namespace arstro
{
    namespace aether
    {
        class Tap
        {
        public:
            /** Room for a lateness of `most`; a change of it takes `fadeSamples`. Allocates. */
            void resize(int most, int fadeSamples)
            {
                mBuf.assign((size_t)most + 1, 0.0);
                mStep = 1.0 / std::max(1, fadeSamples);
                mAt = mSince = 0;
                mMix = 0.0;
            }
            int most() const { return (int)mBuf.size() - 1; }
            void forget() { mSince = 0; }
            /** At once: how late from now on. */
            void place(int late) { mNow = mNext = std::clamp(late, 0, most()); mMix = 0.0; }
            void write(Sample x)
            {
                if (++mAt == (int)mBuf.size()) mAt = 0;
                mBuf[(size_t)mAt] = x;
                mSince = std::min(mSince + 1, (int)mBuf.size());
            }
            /** One step on toward `late`, and what was written that long ago. `ahead`: 1 when the sample of now is yet to be
             *  written (a loop reads before it writes), else 0. */
            Sample read(int late, int ahead)
            {
                late = std::clamp(late, ahead, most());
                if (mNow == mNext && late != mNow) { mNext = late; mMix = 0.0; }
                if (mNow == mNext) return back(mNow - ahead);
                mMix = std::min((Sample)1.0, mMix + mStep);
                const Sample y = (1.0 - mMix) * back(mNow - ahead) + mMix * back(mNext - ahead);
                if (mMix >= 1.0) mNow = mNext;
                return y;
            }

        private:
            Sample back(int n) const
            {
                if (n >= mSince) return 0.0;
                int i = mAt - n;
                if (i < 0) i += (int)mBuf.size();
                return mBuf[(size_t)i];
            }
            std::vector<Sample> mBuf = std::vector<Sample>(1, 0.0);
            int mAt = 0, mSince = 0, mNow = 0, mNext = 0;
            Sample mStep = 1.0, mMix = 0.0;
        };
    }
}
