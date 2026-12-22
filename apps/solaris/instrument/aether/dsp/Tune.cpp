#include "Tune.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace aether
{
    namespace
    {
        constexpr double kPi = 3.14159265358979323846;
        constexpr double kSplitHz = 2.0;     // (AE-2c) under it the note, over it the vibrato
        constexpr double kStay = 0.15;       // (AE-2b) semitones a new note must be nearer by, before the aim moves
        constexpr double kHumanizeMs = 1.5;  // (AE-2d) ms of glide a % of humanize adds to a long note
        constexpr double kLongNoteS = 0.3;
        const unsigned kMasks[Tune::kScales] = {
            0xAB5, // major            0 2 4 5 7 9 11
            0x5AD, // minor            0 2 3 5 7 8 10
            0x9AD, // harmonic minor   0 2 3 5 7 8 11
            0x6AD, // dorian           0 2 3 5 7 9 10
            0x6B5, // mixolydian       0 2 4 5 7 9 10
            0x295, // major pentatonic 0 2 4 7 9
            0x4A9, // minor pentatonic 0 3 5 7 10
            0x4E9, // blues            0 3 5 6 7 10
            0xFFF, // chromatic
            0x001};
    }

    unsigned Tune::scaleMask(int scale, const bool *custom)
    {
        if (scale != Custom || !custom) return kMasks[std::clamp(scale, 0, (int)kScales - 1)] | 1u;
        unsigned m = 1u; // the key's own note is always in
        for (int i = 1; i < 12; ++i)
            if (custom[i]) m |= 1u << i;
        return m;
    }

    int Tune::nearest(double midi, int key, unsigned mask)
    {
        const int c = (int)std::lround(midi);
        int best = c;
        double d = 1e9;
        for (int k = c - 6; k <= c + 6; ++k)
        {
            if (!(mask >> (((k - key) % 12 + 12) % 12) & 1u)) continue;
            const double e = std::fabs(k - midi);
            if (e < d - 1e-9) { d = e; best = k; }
        }
        return best;
    }

    int Tune::aim(double midi, int held, int key, unsigned mask)
    {
        const int best = nearest(midi, key, mask);
        const bool in = held >= 0 && (mask >> (((held - key) % 12 + 12) % 12) & 1u);
        return in && std::fabs(midi - held) < std::fabs(midi - best) + kStay ? held : best;
    }

    Tune::Tune() { ensureRate(); }

    void Tune::ensureRate()
    {
        const Sample fs = AudioConfig::instance().sampleRate();
        if (fs == mRate) return;
        mRate = fs;
        const int most = (int)std::llround(kFullDelayMs * 0.001 * fs);
        mDryL.resize(most);
        mDryR.resize(most);
        setParams(mP, mFull);
    }

    void Tune::setParams(const Params &p, bool full)
    {
        mP = p;
        mP.amount = std::clamp(p.amount, (Sample)0.0, (Sample)1.0);
        mP.key = ((p.key % 12) + 12) % 12;
        mFull = full;
        mMask = scaleMask(mP.scale, mP.note);
        const int delay = (int)std::llround((full ? kFullDelayMs : kRealtimeDelayMs) * 0.001 * mRate);
        if (delay != mDelay)
        {
            mDelay = delay;
            mL.setDelay(delay);
            mR.setDelay(delay);
            mDryL.clear();
            mDryR.clear();
        }
        mEar.setRange(mP.range, full && mP.tracking == 1);
    }

    void Tune::reset()
    {
        mL.reset();
        mR.reset();
        mDryL.clear();
        mDryR.clear();
        mEar.reset();
        mVoiced = false;
        mTarget = -1;
        mSlow = mGlide = mAge = 0.0;
        mPitch.store(0.0, std::memory_order_relaxed);
        mTargetOut.store(0.0, std::memory_order_relaxed);
        mConfidence.store(0.0, std::memory_order_relaxed);
    }

    bool Tune::idle() const
    {
        return !mP.on || (mP.amount == 0.0 && mP.transpose == 0.0 && mP.fineCents == 0.0 && mP.formantShift == 0.0);
    }

    void Tune::control()
    {
        const double dt = mEar.hop() / mRate, period = mEar.period();
        const bool voiced = period > 0.0;
        mConfidence.store(mEar.clarity(), std::memory_order_relaxed);
        if (!voiced)
        {
            mEar.silence();
            mVoiced = false;
            mTarget = -1;
            mL.setPeriod(0.0, false);
            mR.setPeriod(0.0, false);
            mPitch.store(0.0, std::memory_order_relaxed);
            mTargetOut.store(0.0, std::memory_order_relaxed);
            return;
        }
        const double m = mEar.note(mRate, mP.referenceHz, 0.5 * (mEar.window() + mEar.hop()) - mDelay); // the sung note, in the reference's tuning
        // (AE-2b) the aim: the scale's nearest note — and it stays until another is clearly nearer
        const int aim = Tune::aim(m, mVoiced ? mTarget : -1, mP.key, mMask);
        if (!mVoiced) { mGlide = 0.0; mSlow = m; mAge = 0.0; }       // a note begins as it was sung, then is pulled
        else if (aim != mTarget) { mSlow = m; mAge = 0.0; }
        mVoiced = true;
        mTarget = aim;
        // (AE-2c) the note under the vibrato
        mSlow += (m - mSlow) * (1.0 - std::exp(-dt * 2.0 * kPi * kSplitHz));
        const double fast = m - mSlow;
        // (AE-2d) the glide onto the aim; a long note more slowly, by humanize
        mAge += dt;
        const double tau = (mP.speedMs + mP.humanize * kHumanizeMs * std::min(1.0, mAge / kLongNoteS)) * 0.001;
        const double want = aim - mSlow;
        mGlide = tau > 1e-6 ? want + (mGlide - want) * std::exp(-dt / tau) : want;
        // (AE-2e) the shift
        const double shift = mP.amount * (mGlide - (1.0 - mP.vibrato * 0.01) * fast) + mP.transpose + mP.fineCents * 0.01;
        const double ratio = std::pow(2.0, shift / 12.0), form = std::pow(2.0, mP.formantShift / 12.0);
        for (Psola *s : {&mL, &mR})
        {
            s->setPeriod(period, true);
            s->setRatio(ratio);
            s->setFormantRatio(mP.keepFormant ? form : ratio * form);
        }
        mPitch.store(mEar.read(), std::memory_order_relaxed);
        mTargetOut.store((double)aim, std::memory_order_relaxed);
    }

    void Tune::process(Sample &left, Sample &right)
    {
        ensureRate();
        const Sample dl = mDryL.process(left, mDelay), dr = mDryR.process(right, mDelay);
        if (mP.on)
        {
            if (mEar.push(0.5 * ((double)left + (double)right), mRate)) control();
        }
        // the shifters always hear the voice, so switching Tune on has its past to cut from
        const Sample wl = mL.process(left), wr = mR.process(right);
        if (idle()) { left = dl; right = dr; }
        else { left = wl; right = wr; }
    }
}
}
