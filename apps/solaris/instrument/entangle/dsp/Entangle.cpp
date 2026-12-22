#include "Entangle.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
    namespace
    {
        constexpr double kPi = 3.14159265358979323846;
        // (E5) the lines' base delays at size 1, ms: mutually prime-ish, spread over 29 … 74 ms (empirical, after Jot)
        constexpr Sample kLineMs[Entangle::kLines] = {29.7, 37.1, 41.1, 43.7, 53.3, 59.3, 67.1, 73.9};
        // (E4) the all-passes' base delays at size 1, ms (Schroeder's ratios)
        constexpr Sample kApMs[Entangle::kAllpasses] = {4.7, 3.6, 12.7, 9.3};
        // (E3) the early taps' jitter, a fixed table so every render is the same
        constexpr Sample kTapJitter[Entangle::kTaps] = {0.31, 0.77, 0.12, 0.58, 0.93, 0.44, 0.05, 0.66, 0.29, 0.81, 0.17, 0.52};
        constexpr Sample kShelfLowHz = 250.0;          // (E7) where "bass" turns into "mids"
        constexpr Sample kHighRatio = 0.3;             // (E8) above the damping frequency the RT60 is this × the mids'
        constexpr Sample kGlideMs = 60.0;              // (E5) a size change glides the lines' lengths
        constexpr Sample kModDepthMs = 0.25;           // (E9) at modulation 1, ± this
        constexpr Sample kModHz[4] = {0.31, 0.43, 0.57, 0.71};
        constexpr Sample kLateGain = 0.35;             // (E11) the tail's level against the early reflections (empirical)
        constexpr Sample kButterworthQ = 0.70710678118654752;

        Sample sizeScale(Sample size) { return 0.4 + 0.8 * std::clamp(size, (Sample)0.0, (Sample)1.0); } // (E5)
    }

    Sample Entangle::lineMs(int i, Sample size) { return kLineMs[std::clamp(i, 0, kLines - 1)] * sizeScale(size); }
    Sample Entangle::tapMs(int k, Sample size)
    {
        k = std::clamp(k, 0, kTaps - 1);
        return (4.0 + (k + kTapJitter[k]) / kTaps * 85.0) * (0.15 + 0.85 * std::clamp(size, (Sample)0.0, (Sample)1.0));
    }
    Sample Entangle::tapDb(int k)
    {
        k = std::clamp(k, 0, kTaps - 1);
        return -5.0 - 1.9 * k - 5.0 * kTapJitter[k];
    }

    namespace
    {
        // (E6)–(E8) one line's loop filters for a length of `samples`: its gain, its low shelf and its high shelf
        void loopFilters(const Entangle::Params &p, Sample samples, Sample fs, Sample &gain, Biquad::Coeffs &low, Biquad::Coeffs &high)
        {
            const Sample T = std::max(p.decayS, (Sample)0.05);
            const Sample perPass = -60.0 * samples / fs;                    // dB lost per pass, per second of RT60
            gain = std::pow(10.0, perPass / T / 20.0);                       // (E6) the mids: RT60 = T
            const Sample lowDb = perPass / (T * std::max(p.bass, (Sample)0.05)) - perPass / T; // (E7) the lows: T · bass
            const Sample highDb = perPass / (T * kHighRatio) - perPass / T;  // (E8) above damping: T · 0.3
            low = Biquad::design(Biquad::LowShelf, kShelfLowHz, kButterworthQ, lowDb, fs);
            high = Biquad::design(Biquad::HighShelf, p.dampingHz, kButterworthQ, highDb, fs);
        }
    }

    Sample Entangle::rt60At(const Params &p, Sample hz, Sample fs)
    {
        // (E10) for each line, the dB lost per pass at hz, from the filters themselves; RT60 = 60 dB over that rate
        Sample sum = 0.0;
        for (int i = 0; i < kLines; ++i)
        {
            const Sample samples = lineMs(i, p.size) * fs / 1000.0;
            Sample g;
            Biquad::Coeffs lo, hi;
            loopFilters(p, samples, fs, g, lo, hi);
            const Sample db = 20.0 * std::log10(g) + Biquad::magnitudeDb(lo, hz, fs) + Biquad::magnitudeDb(hi, hz, fs);
            sum += db < -1e-9 ? 60.0 * samples / fs / -db : 1e9;
        }
        return sum / kLines;
    }

    Entangle::Entangle() { ensureRate(); }

    void Entangle::ensureRate()
    {
        const Sample fs = AudioConfig::instance().sampleRate();
        if (fs == mRate) return;
        mRate = fs;
        mPre.setMaxDelay((int)std::ceil(0.26 * fs) + 4);
        mEarly.setMaxDelay((int)std::ceil(0.1 * fs) + 4);
        for (int a = 0; a < kAllpasses; ++a) mAp[(size_t)a].setMaxDelay((int)std::ceil(kApMs[a] * 1.2 * fs / 1000.0) + 4);
        for (int i = 0; i < kLines; ++i) mLine[(size_t)i].setMaxDelay((int)std::ceil((kLineMs[i] * 1.2 + 2.0 * kModDepthMs) * fs / 1000.0) + 4);
        mGlide = 1.0 - std::exp(-1000.0 / (kGlideMs * fs));
        mModInc = 2.0 * kPi / fs;
        mFirst = true;
        design();
        reset();
    }

    void Entangle::setParams(const Params &in)
    {
        Params p = in;
        p.predelayMs = std::clamp(p.predelayMs, (Sample)0.0, (Sample)250.0);
        p.size = std::clamp(p.size, (Sample)0.0, (Sample)1.0);
        p.diffusion = std::clamp(p.diffusion, (Sample)0.0, (Sample)1.0);
        p.decayS = std::clamp(p.decayS, (Sample)0.2, (Sample)12.0);
        p.bass = std::clamp(p.bass, (Sample)0.5, (Sample)2.0);
        p.dampingHz = std::clamp(p.dampingHz, (Sample)1000.0, (Sample)20000.0);
        p.lowCutHz = std::clamp(p.lowCutHz, (Sample)20.0, (Sample)1000.0);
        p.highCutHz = std::clamp(p.highCutHz, (Sample)2000.0, (Sample)20000.0);
        p.width = std::clamp(p.width, (Sample)0.0, (Sample)1.0);
        p.modulation = std::clamp(p.modulation, (Sample)0.0, (Sample)1.0);
        p.early = std::clamp(p.early, (Sample)0.0, (Sample)1.0);
        p.dry = std::clamp(p.dry, (Sample)0.0, (Sample)1.0);
        p.wet = std::clamp(p.wet, (Sample)0.0, (Sample)1.0);
        mP = p;
        design();
    }

    void Entangle::design()
    {
        if (mRate <= 0.0) return;
        for (int i = 0; i < kLines; ++i)
        {
            mLen[(size_t)i] = lineMs(i, mP.size) * mRate / 1000.0;
            loopFilters(mP, mLen[(size_t)i], mRate, mGain[(size_t)i], mShelfLow[(size_t)i].c, mShelfHigh[(size_t)i].c);
        }
        for (int a = 0; a < kAllpasses; ++a) mApLen[(size_t)a] = std::max((Sample)1.0, kApMs[a] * sizeScale(mP.size) * mRate / 1000.0);
        mApGain = 0.7 * mP.diffusion; // (E4)
        for (auto &s : mLowCut) s.c = Biquad::design(Biquad::HighPass, mP.lowCutHz, kButterworthQ, 0.0, mRate);
        for (auto &s : mHighCut) s.c = Biquad::design(Biquad::LowPass, mP.highCutHz, kButterworthQ, 0.0, mRate);
        if (mFirst) mLenNow = mLen; // nothing heard yet: a render starts where it is set
    }

    void Entangle::reset()
    {
        const int pre = (int)std::ceil(0.26 * std::max(mRate, (Sample)1.0)) + 4;
        for (int n = 0; n < pre; ++n) mPre.write(0.0);
        for (int n = 0; n < (int)std::ceil(0.1 * mRate) + 4; ++n) mEarly.write(0.0);
        for (auto &d : mAp)
            for (int n = 0; n < (int)std::ceil(0.02 * mRate) + 4; ++n) d.write(0.0);
        for (auto &d : mLine)
            for (int n = 0; n < (int)std::ceil(0.1 * mRate) + 4; ++n) d.write(0.0);
        for (auto &s : mShelfLow) s.clear();
        for (auto &s : mShelfHigh) s.clear();
        for (auto &s : mLowCut) s.clear();
        for (auto &s : mHighCut) s.clear();
        mOut.fill(0.0);
        mModPhase = {0.0, 1.7, 3.1, 4.6};
        mLenNow = mLen;
        mFirst = true;
    }

    void Entangle::process(Sample &left, Sample &right)
    {
        ensureRate();
        mFirst = false;
        // (E1) the network hears the channels' mean; (E2) through the pre-delay
        const Sample x = 0.5 * (left + right);
        mPre.write(x);
        const Sample xp = mPre.read(mP.predelayMs * mRate / 1000.0);
        // (E3) twelve early reflections, the right channel's a little later the wider it is
        mEarly.write(xp);
        Sample eL = 0.0, eR = 0.0;
        for (int k = 0; k < kTaps; ++k)
        {
            const Sample t = tapMs(k, mP.size) * mRate / 1000.0, g = std::pow(10.0, tapDb(k) / 20.0);
            eL += g * mEarly.read(t);
            eR += g * mEarly.read(t * (1.0 + 0.06 * mP.width * (k % 2 ? 1.0 : -1.0)));
        }
        // (E4) four all-passes diffuse what enters the tail
        Sample d = xp;
        for (int a = 0; a < kAllpasses; ++a)
        {
            Delay &line = mAp[(size_t)a];
            const Sample w = line.read(mApLen[(size_t)a]);
            const Sample v = d + mApGain * w;
            line.write(v);
            d = w - mApGain * v;
        }
        // (E5)–(E9) the network: each line's output through its loop filters; then mixed by the Householder matrix
        // H = I − (2/N)·11ᵀ (orthogonal: it loses nothing) and fed back with the diffused input
        Sample lateL = 0.0, lateR = 0.0, sum = 0.0;
        for (int i = 0; i < kLines; ++i)
        {
            Sample &len = mLenNow[(size_t)i];
            len += (mLen[(size_t)i] - len) * mGlide;
            Sample read = len;
            if (i < 4) // (E9) four lines' lengths swing slowly
            {
                Sample &ph = mModPhase[(size_t)i];
                ph += mModInc * kModHz[i];
                if (ph > 2.0 * kPi) ph -= 2.0 * kPi;
                read += mP.modulation * kModDepthMs * mRate / 1000.0 * std::sin(ph);
            }
            const Sample y = mLine[(size_t)i].read(std::max((Sample)1.0, read - 1.0));
            const Sample filtered = mShelfHigh[(size_t)i].run(mShelfLow[(size_t)i].run(mGain[(size_t)i] * y));
            mOut[(size_t)i] = filtered;
            sum += filtered;
            if (i % 2) lateR += filtered;
            else lateL += filtered;
        }
        const Sample house = 2.0 / kLines * sum;
        for (int i = 0; i < kLines; ++i)
        {
            const Sample in = (i % 2 ? -1.0 : 1.0) * d; // alternating signs: the lines start apart
            mLine[(size_t)i].write(arstroFlush(in + mOut[(size_t)i] - house));
        }
        // (E11) early + late; (E12) width by mid/side, then the cuts
        Sample wL = mP.early * eL + kLateGain * lateL, wR = mP.early * eR + kLateGain * lateR;
        const Sample m = 0.5 * (wL + wR), s = 0.5 * (wL - wR) * mP.width;
        wL = mHighCut[0].run(mLowCut[0].run(m + s));
        wR = mHighCut[1].run(mLowCut[1].run(m - s));
        left = mP.dry * left + mP.wet * wL;
        right = mP.dry * right + mP.wet * wR;
    }
}
