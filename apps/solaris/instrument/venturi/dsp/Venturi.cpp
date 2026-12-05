#include "Venturi.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
    namespace
    {
        constexpr Sample kRmsMs = 10.0;          // (V2) the RMS detector's window
        constexpr Sample kFloorDb = -120.0;
        constexpr Sample kButterworthQ = 0.70710678118654752;
    }

    Venturi::Venturi() { ensureRate(); }

    Sample Venturi::curveDb(const Params &p, Sample x)
    {
        // (V3) below the knee: x; through it: a quadratic; above: the threshold plus the excess over the ratio
        const Sample T = p.thresholdDb, R = std::max(p.ratio, (Sample)1.0), W = std::max(p.kneeDb, (Sample)0.0), d = x - T;
        if (2.0 * d < -W) return x;
        if (W > 0.0 && 2.0 * std::fabs(d) <= W) return x + (1.0 / R - 1.0) * (d + W / 2.0) * (d + W / 2.0) / (2.0 * W);
        return T + d / R;
    }

    Sample Venturi::autoMakeupDb(const Params &p) { return -0.5 * (curveDb(p, 0.0) - 0.0); }

    void Venturi::ensureRate()
    {
        const Sample fs = AudioConfig::instance().sampleRate();
        if (fs == mRate) return;
        mRate = fs;
        setParams(mP);
    }

    void Venturi::setParams(const Params &in)
    {
        Params p = in;
        p.thresholdDb = std::clamp(p.thresholdDb, (Sample)-60.0, (Sample)0.0);
        p.ratio = std::clamp(p.ratio, (Sample)1.0, (Sample)20.0);
        p.kneeDb = std::clamp(p.kneeDb, (Sample)0.0, (Sample)24.0);
        p.attackMs = std::clamp(p.attackMs, (Sample)0.05, (Sample)200.0);
        p.releaseMs = std::clamp(p.releaseMs, (Sample)5.0, (Sample)2000.0);
        p.makeupDb = std::clamp(p.makeupDb, (Sample)-12.0, (Sample)24.0);
        p.mix = std::clamp(p.mix, (Sample)0.0, (Sample)1.0);
        p.scHighPassHz = std::clamp(p.scHighPassHz, (Sample)20.0, (Sample)500.0);
        mP = p;
        if (mRate <= 0.0) return;
        // (V4) one-pole coefficients: the gain closes 1 − e⁻¹ of the way in the attack time, opens so in the release time
        mAttack = std::exp(-1000.0 / (p.attackMs * mRate));
        mRelease = std::exp(-1000.0 / (p.releaseMs * mRate));
        mRmsA = std::exp(-1000.0 / (kRmsMs * mRate));
        mMakeup = std::pow(10.0, (p.makeupDb + (p.autoMakeup ? autoMakeupDb(p) : 0.0)) / 20.0); // (V6)
        mHp = Biquad::design(Biquad::HighPass, p.scHighPassHz, kButterworthQ, 0.0, mRate);   // (V1)
    }

    void Venturi::reset()
    {
        mGain = 0.0;
        mRmsAcc = 0.0;
        mLevelDb = kFloorDb;
        mZ1 = mZ2 = 0.0;
    }

    void Venturi::process(Sample &left, Sample &right, Sample key)
    {
        ensureRate();
        // (V1) what is listened to: the louder channel, or the key through the side chain's high-pass
        Sample s;
        if (mP.sidechain)
        {
            const Sample y = mHp.b0 * key + mZ1;
            mZ1 = mHp.b1 * key - mHp.a1 * y + mZ2;
            mZ2 = mHp.b2 * key - mHp.a2 * y;
            s = std::fabs(y);
        }
        else s = std::max(std::fabs(left), std::fabs(right));
        // (V2) its level: the peak, or the RMS (× √2, so a sine reads its peak either way)
        mRmsAcc = mRmsA * mRmsAcc + (1.0 - mRmsA) * s * s;
        const Sample level = mP.rms ? std::sqrt(2.0 * mRmsAcc) : s;
        const Sample x = level > 0.0 ? std::max(kFloorDb, 20.0 * std::log10(level)) : kFloorDb;
        mLevelDb = x;
        // (V3) the curve's reduction; (V4) smoothed: attack while it deepens, release while it lets go
        const Sample target = curveDb(mP, x) - x;
        mGain = target < mGain ? mAttack * mGain + (1.0 - mAttack) * target : mRelease * mGain + (1.0 - mRelease) * target;
        // (V5)–(V7) the gain, the makeup, the mix
        const Sample g = std::pow(10.0, mGain / 20.0) * mMakeup;
        left = left * (1.0 - mP.mix) + left * g * mP.mix;
        right = right * (1.0 - mP.mix) + right * g * mP.mix;
    }
}
