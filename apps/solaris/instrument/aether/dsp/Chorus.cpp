#include "Chorus.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
    namespace aether
    {
        namespace
        {
            constexpr Sample kPi = 3.14159265358979323846;
            Sample glide(Sample at, Sample to, Sample by)
            {
                at += (to - at) * by;
                return std::fabs(to - at) < 1e-6 ? to : at;
            }
        }

        Chorus::Chorus() { ensureRate(); }

        void Chorus::ensureRate()
        {
            const Sample fs = AudioConfig::instance().sampleRate();
            if (fs == mRate) return;
            mRate = fs;
            mLine.setSmoothEnable(false);
            mLine.setMaxDelay((int)std::ceil((40.0 * (1.0 + kSpread) + kSwingMs) * 0.001 * fs) + 8);
            mStep = 1000.0 / (kSwitchMs * fs);
            mGlide = 1.0 - std::exp(-1000.0 / (kGlideMs * fs));
            mMove = 1.0 - std::exp(-1000.0 / (kMoveMs * fs));
            reset();
        }

        Sample Chorus::swingMs(const Params &p)
        {
            // as wide as `depth` asks of the most, which is the least of: 4 ms; what bends the pitch by 3 % (half a semitone)
            // at this rate; what the nearest copy has before it
            const Sample most = std::min({kSwingMs, 1000.0 * kBend / (2.0 * kPi * p.rateHz), 0.9 * (1.0 - kSpread) * p.delayMs});
            return p.depth * most;
        }
        Sample Chorus::delayMs(const Params &p, int i, Sample seconds)
        {
            const int n = count(p);
            return p.delayMs * rest(i, n) + swingMs(p) * std::sin(2.0 * kPi * (p.rateHz * seconds + (Sample)i / n));
        }
        Sample Chorus::place(const Params &p, int i) { return p.width * across(i, count(p)); }

        void Chorus::setParams(const Params &in)
        {
            mP = in;
            mP.send = std::clamp(mP.send, (Sample)0.0, (Sample)1.0);
            mP.voices = std::clamp(mP.voices, 0, 2);
            mP.rateHz = std::clamp(mP.rateHz, (Sample)0.05, (Sample)5.0);
            mP.depth = std::clamp(mP.depth, (Sample)0.0, (Sample)1.0);
            mP.delayMs = std::clamp(mP.delayMs, (Sample)5.0, (Sample)40.0);
            mP.width = std::clamp(mP.width, (Sample)0.0, (Sample)1.0);
            mP.lowCutHz = std::clamp(mP.lowCutHz, (Sample)20.0, (Sample)800.0);
        }

        void Chorus::reset()
        {
            const int n = (int)std::ceil((40.0 * (1.0 + kSpread) + kSwingMs) * 0.001 * mRate) + 8;
            for (int i = 0; i <= n; ++i) mLine.write(0.0);
            mLow.reset();
            mTurn.reset();
            mPlaced = false;
        }

        void Chorus::stand()
        {
            // (AE-7c) equal power from side to side; all of them together as loud as the voice
            const int n = 2 + 2 * mVoices;
            const Sample each = std::sqrt((Sample)2.0 / n);
            for (int i = 0; i < n; ++i)
            {
                const Sample a = (mWidth * across(i, n) + 1.0) * 0.25 * kPi;
                mL[i] = each * std::cos(a);
                mR[i] = each * std::sin(a);
            }
        }

        Sample Chorus::read(Sample late)
        {
            // (AE-7d) a cubic through the four samples around it (Catmull-Rom)
            const int k = (int)late;
            const Sample f = late - k;
            const Sample a = mLine.read(k - 1), b = mLine.read(k), c = mLine.read(k + 1), d = mLine.read(k + 2);
            return b + 0.5 * f * (c - a + f * (2.0 * a - 5.0 * b + 4.0 * c - d + f * (3.0 * (b - c) + d - a)));
        }

        void Chorus::process(Sample l, Sample r, Sample &toL, Sample &toR)
        {
            ensureRate();
            const Sample ms = 0.001 * mRate;
            const bool want = mP.on && mP.send > 0.0;
            if (!mPlaced) // it starts as it is set
            {
                mVoices = mP.voices;
                mIn = want ? 1.0 : 0.0;
                mSend = mP.send; mSwing = swingMs(mP) * ms; mDelay = mP.delayMs * ms; mWidth = mP.width; mCut = mP.lowCutHz;
                stand();
                mPlaced = true;
            }
            // the line is always kept full, and the swing goes on: switched on again, it is as if it had never been off
            mCut = glide(mCut, mP.lowCutHz, mGlide);
            mLine.write(mLow.tick(0.5 * (l + r), 0, mCut));
            const Sample turn = mTurn.advance(mP.rateHz / mRate);
            mSwing = glide(mSwing, swingMs(mP) * ms, mMove);
            mDelay = glide(mDelay, mP.delayMs * ms, mMove);
            mSend = glide(mSend, mP.send, mGlide);
            // (AE-7e) another number of copies comes in from silence: out, changed, in again
            const bool other = mVoices != mP.voices;
            if (mIn == 0.0 && other) { mVoices = mP.voices; stand(); }
            if (mWidth != mP.width) { mWidth = glide(mWidth, mP.width, mGlide); stand(); }
            mIn = std::clamp(mIn + (want && mVoices == mP.voices ? mStep : -mStep), (Sample)0.0, (Sample)1.0);
            const Sample share = mIn * mSend;
            if (share == 0.0) return;
            const int n = 2 + 2 * mVoices;
            Sample a = 0.0, b = 0.0;
            for (int i = 0; i < n; ++i)
            {
                // the swing and the delay glide apart: never nearer than the cubic needs
                const Sample late = std::max((Sample)2.0, mDelay * rest(i, n) + mSwing * std::sin(2.0 * kPi * (turn + (Sample)i / n)));
                const Sample y = read(late);
                a += mL[i] * y;
                b += mR[i] * y;
            }
            toL += share * a;
            toR += share * b;
        }
    }
}
