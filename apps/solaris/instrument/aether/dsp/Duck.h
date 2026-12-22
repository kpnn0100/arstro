/*
 *  Is the voice singing now (AE-9e)? One listener for the two sends that step back while it does, Delay and Reverb. 0: silent;
 *  1: singing. It hears the voice itself, never the harmonies or the echoes.
 */
#pragma once
#include "base/Sample.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
    namespace aether
    {
        class Duck
        {
        public:
            static constexpr Sample kFromDb = -50.0, kToDb = -30.0; // nothing under the first, all of it over the second
            static constexpr Sample kFallMs = 50.0, kUpMs = 10.0, kDownMs = 250.0;
            void setRate(Sample fs)
            {
                mFall = std::exp(-1000.0 / (kFallMs * fs));
                mUp = 1.0 - std::exp(-1000.0 / (kUpMs * fs));
                mDown = 1.0 - std::exp(-1000.0 / (kDownMs * fs));
                reset();
            }
            void reset() { mPeak = mAt = 0.0; }
            Sample process(Sample l, Sample r)
            {
                mPeak = std::max({std::fabs(l), std::fabs(r), mPeak * mFall});
                const Sample want = mPeak < 1e-4 ? 0.0 : std::clamp((20.0 * std::log10(mPeak) - kFromDb) / (kToDb - kFromDb), (Sample)0.0, (Sample)1.0);
                mAt += (want - mAt) * (want > mAt ? mUp : mDown);
                if (mAt < 1e-6 && want == 0.0) mAt = 0.0;
                return mAt;
            }
            /** What is left of a send ducked by `db` while the voice sings that much. */
            static Sample gain(Sample db, Sample singing) { return db <= 0.0 || singing <= 0.0 ? 1.0 : std::pow(10.0, -db * singing / 20.0); }

        private:
            Sample mFall = 0.0, mUp = 0.0, mDown = 0.0, mPeak = 0.0, mAt = 0.0;
        };
    }
}
