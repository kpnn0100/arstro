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
        // (AE-2a) the window by the voice: a shorter one answers sooner but cannot read a low note
        const bool fine = full && mP.tracking == 1;
        static const double lo[4] = {70.0, 60.0, 100.0, 190.0}, hi[4] = {1000.0, 350.0, 600.0, 1200.0};
        const int r = std::clamp(mP.range, 0, 3);
        // auto (and not fine): all three listen, each over what its window can read, and the shortest that can read the
        // note sung is the one believed (control) — a high voice is answered as fast as if it had been said to be high
        mAuto = r == 0 && !fine;
        if (mAuto)
        {
            mLong.setRange(70.0, 1000.0); mMid.setRange(100.0, 1000.0); mShort.setRange(190.0, 1200.0);
            for (PitchTracker *t : {&mLong, &mMid, &mShort}) t->setHop(256);
            return;
        }
        PitchTracker *t = fine || r <= 1 ? &mLong : r == 2 ? &mMid : &mShort;
        t->setRange(lo[r], hi[r]);
        t->setHop(fine ? 128 : 256);
        if (t != mTracker) { t->reset(); mTracker = t; }
    }

    void Tune::reset()
    {
        mL.reset();
        mR.reset();
        mDryL.clear();
        mDryR.clear();
        mShort.reset();
        mMid.reset();
        mLong.reset();
        mVoiced = false;
        mTarget = -1;
        mSlow = mGlide = mAge = mRead = mSlope = 0.0;
        mPitch.store(0.0, std::memory_order_relaxed);
        mTargetOut.store(0.0, std::memory_order_relaxed);
        mConfidence.store(0.0, std::memory_order_relaxed);
    }

    bool Tune::idle() const
    {
        return !mP.on || (mP.amount == 0.0 && mP.transpose == 0.0 && mP.fineCents == 0.0 && mP.formantShift == 0.0);
    }

    void Tune::control(double period, double clarity)
    {
        const double dt = mTracker->hop() / mRate;
        const bool voiced = period > 0.0;
        mConfidence.store(clarity, std::memory_order_relaxed);
        if (!voiced)
        {
            mVoiced = false;
            mTarget = -1;
            mL.setPeriod(0.0, false);
            mR.setPeriod(0.0, false);
            mPitch.store(0.0, std::memory_order_relaxed);
            mTargetOut.store(0.0, std::memory_order_relaxed);
            return;
        }
        const double read = 69.0 + 12.0 * std::log2(mRate / period / mP.referenceHz); // the sung note, in the reference's tuning
        // (AE-2a') the reading is the pitch at the window's middle, W/2 ago; the grain being laid is the sound `delay` ago.
        // Where the window is the longer (Realtime), the pitch is carried forward along its own slope to where the grain is
        const double lead = std::max(0.0, 0.5 * mTracker->window() + 0.5 * mTracker->hop() - mDelay) / mRate;
        const double step = mVoiced ? read - mRead : 0.0;
        mSlope = mVoiced && std::fabs(step) < 0.5 ? mSlope + (step / dt - mSlope) * 0.5 : 0.0; // a jump is a new note, not a slope
        mRead = read;
        const double m = read + std::clamp(mSlope * lead, -0.5, 0.5);
        // (AE-2b) the aim: the scale's nearest note — and it stays until another is clearly nearer
        int aim = nearest(m, mP.key, mMask);
        const bool held = mTarget >= 0 && (mMask >> (((mTarget - mP.key) % 12 + 12) % 12) & 1u);
        if (mVoiced && held && std::fabs(m - mTarget) < std::fabs(m - aim) + kStay) aim = mTarget;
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
        mPitch.store(read, std::memory_order_relaxed);
        mTargetOut.store((double)aim, std::memory_order_relaxed);
    }

    void Tune::process(Sample &left, Sample &right)
    {
        ensureRate();
        const Sample dl = mDryL.process(left, mDelay), dr = mDryR.process(right, mDelay);
        if (mP.on)
        {
            const double mono = 0.5 * ((double)left + (double)right);
            bool due = false;
            if (mAuto)
            {
                for (PitchTracker *t : {&mLong, &mMid, &mShort}) due = t->push(mono, mRate) || due; // the same hop: together
                if (due)
                {
                    // the note by the longest window (it reads them all); then the shortest window that reads that note
                    const double f = mLong.period() > 0.0 ? mRate / mLong.period() : 0.0;
                    const bool shortNow = mTracker == &mShort, midNow = mTracker == &mMid;
                    PitchTracker *t = f >= (shortNow ? 225.0 : 260.0) ? &mShort : f >= (midNow || shortNow ? 118.0 : 135.0) ? &mMid : &mLong;
                    if (t->period() <= 0.0) t = &mLong; // it could not read it after all
                    mTracker = t;
                }
            }
            else due = mTracker->push(mono, mRate);
            if (due) control(mTracker->period(), mTracker->clarity());
        }
        // the shifters always hear the voice, so switching Tune on has its past to cut from
        const Sample wl = mL.process(left), wr = mR.process(right);
        if (idle()) { left = dl; right = dr; }
        else { left = wl; right = wr; }
    }
}
}
