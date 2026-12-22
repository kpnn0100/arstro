#include "Warmth.h"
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
            constexpr Sample kLean[2] = {0.03, 0.6}; // (AE-6a) how far off its middle the curve rests: tape hardly, tube well
            Sample gainOf(Sample db) { return std::pow(10.0, db / 20.0); }
            /** The part of `x` under a corner (a bilinear one-pole: nothing of it left at Nyquist, so a shelf reaches its gain). */
            Sample under(Sample x, Sample &state, Sample a)
            {
                const Sample v = (x - state) * a, y = v + state;
                state = y + v;
                return y;
            }
            Sample glide(Sample at, Sample to, Sample by)
            {
                at += (to - at) * by;
                return std::fabs(to - at) < 1e-6 ? to : at;
            }
        }

        Warmth::Warmth() { ensureRate(); }

        void Warmth::ensureRate()
        {
            const Sample fs = AudioConfig::instance().sampleRate();
            if (fs == mRate) return;
            mRate = fs;
            const int most = Oversampler::latencyOf(Oversampler::kMaxFactor);
            for (Side *s : {&mL, &mR}) { s->dry.resize(most); s->wait.resize(most); s->clear(); }
            auto pole = [fs](Sample hz) { return 1.0 - std::exp(-2.0 * kPi * hz / fs); };
            mDcA = pole(kDcHz);
            auto corner = [fs](Sample hz) { const Sample g = std::tan(kPi * std::min(hz / fs, (Sample)0.45)); return g / (1.0 + g); };
            mToneA = corner(kToneHz);
            mTopA = corner(kTapeHz);
            mStep = 1000.0 / (kSwitchMs * fs);
            mGlide = 1.0 - std::exp(-1000.0 / (kGlideMs * fs));
            setParams(mP, mFull);
        }

        Sample Warmth::shape(int type, Sample u)
        {
            if (type == Soft)
            {
                const Sample v = std::clamp(u, (Sample)-1.0, (Sample)1.0);
                return v - v * v * v / 3.0;
            }
            const Sample b = kLean[type], t = std::tanh(b);
            return (std::tanh(u + b) - t) / (1.0 - t * t);
        }

        Sample Warmth::driven(const Params &p) { return std::max((Sample)1e-4, kPush * p.amount * gainOf(p.driveDb)); }

        Sample Warmth::levelled(int type, Sample s)
        {
            // (AE-6b) one turn of a sine at the reference level: its RMS going in over its RMS coming out (what stands still taken off)
            const int n = 64;
            const Sample a = std::sqrt((Sample)2.0) * gainOf(kLevelDb);
            Sample sum = 0.0, square = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const Sample y = shape(type, s * a * std::sin(2.0 * kPi * (i + 0.5) / n)) / s;
                sum += y;
                square += y * y;
            }
            return gainOf(kLevelDb) / std::sqrt(square / n - sum / n * (sum / n));
        }

        Sample Warmth::curve(const Params &p, Sample x)
        {
            const Sample s = driven(p);
            return levelled(p.type, s) * shape(p.type, s * x) / s;
        }

        void Warmth::setParams(const Params &in, bool full)
        {
            Params p = in;
            p.amount = std::clamp(p.amount, (Sample)0.0, (Sample)1.0);
            p.type = std::clamp(p.type, 0, 2);
            p.driveDb = std::clamp(p.driveDb, (Sample)0.0, (Sample)24.0);
            p.tone = std::clamp(p.tone, (Sample)0.0, (Sample)100.0);
            p.mix = std::clamp(p.mix, (Sample)0.0, (Sample)1.0);
            p.oversampling = std::clamp(p.oversampling, 0, 2);
            const bool same = p.amount == mP.amount && p.driveDb == mP.driveDb && p.type == mP.type && mPlaced;
            mP = p;
            mFull = full;
            mWantFactor = full ? 2 << p.oversampling : 1;
            if (!same)
            {
                mSTo = driven(p);
                mMTo = levelled(p.type, mSTo);
            }
            mToneTo = gainOf((p.tone - 50.0) / 50.0 * kToneDb * p.amount);
            mTopTo = p.type == Tape ? gainOf(kTapeDb * p.amount) : 1.0;
        }

        void Warmth::reset()
        {
            mL.clear();
            mR.clear();
            mPlaced = false;
        }

        Sample Warmth::run(Side &s, Sample x)
        {
            // (AE-6c) the sound that waits, and the shaped one, both `delay()` late
            const int late = delay();
            const Sample dry = s.dry.process(x, late);
            const Sample held = s.wait.process(x, late - s.over.latency());
            if (mOn == 0.0 && mWait > 0 && !(mP.on && mP.amount > 0.0)) { s.dc = s.tone = s.top = 0.0; return dry; } // off: not worked out
            const int type = mType;
            const Sample drive = mS, back = mM / mS;
            const Sample y = s.over.process(held, [type, drive](Sample v) { return shape(type, drive * v); }) * back;
            // what it adds, less what stands still (a lopsided curve moves the middle)
            Sample added = y - dry;
            s.dc += (added - s.dc) * mDcA;
            Sample wet = dry + (added - s.dc);
            // (AE-6d) the tone, and tape's top
            const Sample low = under(wet, s.tone, mToneA);
            wet = low + mTone * (wet - low);
            const Sample body = under(wet, s.top, mTopA);
            wet = body + mTop * (wet - body);
            const Sample share = mOn * mMix;
            return share == 0.0 ? dry : dry + (wet - dry) * share;
        }

        void Warmth::process(Sample &left, Sample &right)
        {
            ensureRate();
            const bool want = mP.on && mP.amount > 0.0;
            if (!mPlaced) // it starts as it is set
            {
                mType = mP.type;
                mFactor = mWantFactor;
                mL.over.setFactor(mFactor);
                mR.over.setFactor(mFactor);
                mS = mSTo; mM = mMTo; mMix = mP.mix; mTone = mToneTo; mTop = mTopTo;
                mOn = want ? 1.0 : 0.0;
                mWait = 0;
                mPlaced = true;
            }
            // (AE-6e) another curve or another rate comes in from the dry sound: out, changed, filled, in again
            const bool other = mType != mP.type || mFactor != mWantFactor;
            if (mOn == 0.0 && (other || !want))
            {
                if (other)
                {
                    mType = mP.type;
                    mFactor = mWantFactor;
                    mL.over.setFactor(mFactor);
                    mR.over.setFactor(mFactor);
                    mS = mSTo; mM = mMTo; mTone = mToneTo; mTop = mTopTo;
                }
                mWait = 2 * Oversampler::latencyOf(Oversampler::kMaxFactor);
            }
            if (mWait > 0) --mWait;
            const bool in = want && !other && mWait == 0;
            mOn = std::clamp(mOn + (in ? mStep : -mStep), (Sample)0.0, (Sample)1.0);
            if (!other) { mS = glide(mS, mSTo, mGlide); mM = glide(mM, mMTo, mGlide); mTone = glide(mTone, mToneTo, mGlide); mTop = glide(mTop, mTopTo, mGlide); }
            mMix = glide(mMix, mP.mix, mGlide);
            left = run(mL, left);
            right = run(mR, right);
        }
    }
}
