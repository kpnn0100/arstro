#include "Eq.h"
#include "base/AudioConfig.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
    namespace aether
    {
        namespace
        {
            // (AE-4a) a Butterworth of 2, 4 and 8 poles in sections: −3 dB at the frequency, whatever the slope
            constexpr int kSections[3] = {1, 2, 4};
            constexpr Sample kCutQ[3][4] = {{0.70710678, 0.70710678, 0.70710678, 0.70710678},
                                            {0.54119610, 1.30656296, 0.70710678, 0.70710678},
                                            {0.50979558, 0.60134489, 0.89997622, 2.56291545}};
        }

        Eq::Eq() { ensureRate(); }

        void Eq::ensureRate()
        {
            const Sample fs = AudioConfig::instance().sampleRate();
            if (fs == mRate) return;
            mRate = fs;
            mIir = std::make_unique<Prism>();
            mFir = std::make_unique<Prism>();
            mFir->setMode(Prism::Fir);
            mKernelLag = mFir->latency();
            mNeeds = mFir->kernelSize() + 2 * mFir->blockSize(); // a kernel's length of sound: before it, its output is partly silence
            mFade = 1.0 - std::exp(-1000.0 / (kFadeMs * fs));
            mL.resize(mKernelLag);
            mR.resize(mKernelLag);
            mMix = 0.0;
            mFilled = 0;
            setParams(mP, mFull);
        }

        Prism::Band Eq::band(const Params &p, int i)
        {
            Prism::Band b;
            // with no amount the module does nothing, the low cut included
            const bool in = p.on && p.amount > 0.0;
            if (i < kCuts)
            {
                b.on = in && i < kSections[p.slope];
                b.shape = Prism::LowCut;
                b.hz = p.lowCutHz;
                b.q = kCutQ[p.slope][i];
                return b;
            }
            b.on = in;
            b.shape = i == kAir ? Prism::HighShelf : Prism::Bell;
            b.hz = i == kBody ? p.bodyHz : i == kPresence ? p.presenceHz : p.airHz;
            b.q = i == kBody ? kBodyQ : i == kPresence ? kPresenceQ : 0.70710678;
            b.gainDb = p.amount * (i == kBody ? p.bodyDb : i == kPresence ? p.presenceDb : p.airDb);
            return b;
        }

        Sample Eq::responseDb(const Params &p, Sample hz, Sample sampleRate)
        {
            Params q = p;
            q.on = true;
            q.slope = std::clamp(q.slope, 0, 2);
            Sample db = 0.0;
            for (int i = 0; i < kUsed; ++i)
                if (const Prism::Band b = band(q, i); b.on) db += Prism::bandDb(b, hz, sampleRate);
            return db;
        }

        void Eq::push(Prism &to)
        {
            // only what changed: a Prism told anything designs its kernel again
            for (int i = 0; i < kUsed; ++i)
            {
                const Prism::Band want = band(mP, i), &has = to.band(i);
                if (want.shape != has.shape) to.setShape(i, want.shape);
                if (want.hz != has.hz) to.setFrequency(i, want.hz);
                if (want.q != has.q) to.setQ(i, want.q);
                if (want.gainDb != has.gainDb) to.setGainDb(i, want.gainDb);
                if (want.on != has.on) to.setOn(i, want.on);
            }
        }

        void Eq::setParams(const Params &in, bool full)
        {
            Params p = in;
            p.amount = std::clamp(p.amount, (Sample)0.0, (Sample)1.0);
            p.lowCutHz = std::clamp(p.lowCutHz, (Sample)20.0, (Sample)400.0);
            p.slope = std::clamp(p.slope, 0, 2);
            p.bodyHz = std::clamp(p.bodyHz, (Sample)80.0, (Sample)600.0);
            p.presenceHz = std::clamp(p.presenceHz, (Sample)1000.0, (Sample)6000.0);
            p.airHz = std::clamp(p.airHz, (Sample)6000.0, (Sample)18000.0);
            for (Sample *g : {&p.bodyDb, &p.presenceDb, &p.airDb}) *g = std::clamp(*g, (Sample)-15.0, (Sample)15.0);
            mP = p;
            mFull = full;
            push(*mIir);
            push(*mFir);
        }

        void Eq::reset()
        {
            mIir->reset();
            mFir->reset();
            mL.clear();
            mR.clear();
            mMix = 0.0;
            mFilled = 0;
        }

        void Eq::process(Sample &left, Sample &right)
        {
            ensureRate();
            const Sample inL = left, inR = right;
            // (AE-4c) the filters; with every band out (off, or no amount) the sound itself, bit for bit
            bool idle = !mP.on || mP.amount <= 0.0;
            for (int i = 0; idle && i < kUsed; ++i) idle = mIir->amount(i, Prism::Mid) == 0.0 && mIir->amount(i, Prism::Side) == 0.0;
            if (!idle) mIir->process(left, right);
            if (!mFull) return;
            // (AE-4d) Full: late by the kernel's delay, always; `linear` fades to the kernel's sound once it is full
            left = mL.process(left, mKernelLag);
            right = mR.process(right, mKernelLag);
            const bool want = mP.linear && mP.on && mP.amount > 0.0;
            if (!want && mMix == 0.0) { mFilled = 0; return; }
            if (mFilled == 0) mFir->reset();
            Sample l = inL, r = inR;
            mFir->process(l, r);
            if (mFilled < mNeeds) { ++mFilled; if (!want) mMix = 0.0; return; }
            const Sample to = want ? 1.0 : 0.0;
            mMix += (to - mMix) * mFade;
            if (std::fabs(to - mMix) < 1e-5) mMix = to;
            left += (l - left) * mMix;
            right += (r - right) * mMix;
        }
    }
}
