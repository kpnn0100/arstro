#include "Room.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
    namespace aether
    {
        namespace
        {
            Sample glide(Sample at, Sample to, Sample by)
            {
                at += (to - at) * by;
                return std::fabs(to - at) < 1e-6 ? to : at;
            }
        }

        Entangle::Params Room::network(const Params &p, bool second)
        {
            // (AE-10a) what makes each: how small and how large it goes, how dense, its lows, where its highs begin to die,
            // how much it moves, how much of the first reflections (a plate has no walls)
            struct Kind { Sample from, to, diffusion, bass, damping, modulation, early; };
            static const Kind k[kTypes] = {{0.15, 0.70, 1.00, 0.90, 9000.0, 0.30, 0.25},  // plate
                                           {0.12, 0.50, 0.70, 1.00, 5000.0, 0.05, 1.00},  // room
                                           {0.45, 1.00, 0.85, 1.25, 5000.0, 0.20, 0.60},  // hall
                                           {0.15, 0.65, 0.95, 1.10, 6500.0, 0.10, 0.80}}; // chamber
            const Kind &t = k[std::clamp(p.type, 0, kTypes - 1)];
            Entangle::Params e;
            e.predelayMs = 0.0; // its own is a jump; Room's fades
            e.size = t.from + (t.to - t.from) * p.size;
            if (second) e.size = 0.83 * e.size - 0.085; // every line 0.83 as long: s = 0.4 + 0.8·size
            e.diffusion = t.diffusion;
            e.decayS = p.decayS;
            e.bass = t.bass;
            e.dampingHz = t.damping;
            e.lowCutHz = 20.0;
            e.highCutHz = 20000.0;
            e.width = 1.0;
            e.modulation = t.modulation;
            e.early = t.early;
            e.dry = 0.0;
            e.wet = 1.0;
            return e;
        }

        Room::Room() { ensureRate(); }

        void Room::ensureRate()
        {
            const Sample fs = AudioConfig::instance().sampleRate();
            if (fs == mRate) return;
            mRate = fs;
            mPre.resize((int)std::ceil(0.2 * fs) + 1, (int)(kMoveMs * 0.001 * fs));
            mStep = 1000.0 / (kSwitchMs * fs);
            mGlide = 1.0 - std::exp(-1000.0 / (kGlideMs * fs));
            mDenser = 1.0 - std::exp(-1000.0 / (kDenseMs * fs));
            mLate = (int)std::llround(mP.predelayMs * 0.001 * fs);
            build();
            reset();
        }

        void Room::build()
        {
            mOne.setParams(network(mP, false));
            mOther.setParams(network(mP, true));
        }

        void Room::setParams(const Params &in, bool full)
        {
            Params p = in;
            p.send = std::clamp(p.send, (Sample)0.0, (Sample)1.0);
            p.type = std::clamp(p.type, 0, kTypes - 1);
            p.size = std::clamp(p.size, (Sample)0.0, (Sample)1.0);
            p.decayS = std::clamp(p.decayS, (Sample)0.2, (Sample)10.0);
            p.predelayMs = std::clamp(p.predelayMs, (Sample)0.0, (Sample)200.0);
            p.lowCutHz = std::clamp(p.lowCutHz, (Sample)20.0, (Sample)1000.0);
            p.highCutHz = std::clamp(p.highCutHz, (Sample)1000.0, (Sample)18000.0);
            p.width = std::clamp(p.width, (Sample)0.0, (Sample)1.0);
            p.duckDb = std::clamp(p.duckDb, (Sample)0.0, (Sample)24.0);
            const bool other = p.type != mP.type || p.size != mP.size || p.decayS != mP.decayS;
            mP = p;
            mFull = full;
            mLate = (int)std::llround(p.predelayMs * 0.001 * mRate);
            if (other) build(); // its filters are worked out again only when they are others
        }

        void Room::reset()
        {
            mPlaced = false;
            mOne.reset();
            mOther.reset();
            mPre.forget();
            mAwake = mTwoAwake = false;
            mIn = 0.0;
        }

        void Room::process(Sample l, Sample r, Sample singing, Sample &toL, Sample &toR)
        {
            ensureRate();
            if (!mPlaced) { mIn = mP.on ? 1.0 : 0.0; mPlaced = true; }
            if (!mP.on && mIn == 0.0)
            {
                if (mAwake) { mOne.reset(); mOther.reset(); mPre.forget(); mAwake = mTwoAwake = false; }
                return;
            }
            const Sample two = mP.high && mFull ? 1.0 : 0.0;
            if (!mAwake)
            {
                for (int s = 0; s < 2; ++s) { mHp[s].reset(); mLp[s].reset(); }
                mPre.place(mLate);
                mSend = mP.send; mWidth = mP.width; mLow = mP.lowCutHz; mHigh = mP.highCutHz; mDuck = mP.duckDb;
                mTwo = two;
                mAwake = true;
            }
            mIn = std::clamp(mIn + (mP.on ? mStep : -mStep), (Sample)0.0, (Sample)1.0);
            mSend = glide(mSend, mP.send, mGlide);
            mWidth = glide(mWidth, mP.width, mGlide);
            mLow = glide(mLow, mP.lowCutHz, mGlide);
            mHigh = glide(mHigh, mP.highCutHz, mGlide);
            mDuck = glide(mDuck, mP.duckDb, mGlide);
            mTwo = glide(mTwo, two, mDenser);
            mPre.write(mIn * mSend * 0.5 * (l + r)); // it fades in, too
            const Sample x = mPre.read(mLate, 0);
            Sample a = x, b = x;
            mOne.process(a, b);
            if (mTwo > 0.0) // (AE-10b) two networks, together as loud as one
            {
                Sample c = x, d = x;
                mOther.process(c, d);
                const Sample n = 1.0 / std::sqrt(1.0 + mTwo * mTwo);
                a = n * (a + mTwo * c);
                b = n * (b + mTwo * d);
                mTwoAwake = true;
            }
            else if (mTwoAwake) { mOther.reset(); mTwoAwake = false; }
            // (AE-10c) the cuts, the width; back while the voice sings
            a = mLp[0].tick(mHp[0].tick(a, 0, mLow), 0, mHigh);
            b = mLp[1].tick(mHp[1].tick(b, 0, mLow), 0, mHigh);
            const Sample g = kLevel * mIn * Duck::gain(mDuck, singing), mid = 0.5 * (a + b), side = 0.5 * (a - b) * mWidth;
            toL += g * (mid + side);
            toR += g * (mid - side);
        }
    }
}
