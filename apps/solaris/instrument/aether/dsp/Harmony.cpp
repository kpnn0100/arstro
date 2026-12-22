#include "Harmony.h"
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
            constexpr Sample kFadeMs = 10.0, kGlideMs = 10.0, kMoveMs = 150.0, kWakeMs = 60.0;
            constexpr int kFineAge = 2048 * 3 / 4 + 128 / 2 + 100; // Ear's fine reading: how long ago it was true, for a period of 200
            Sample glide(Sample at, Sample to, Sample by)
            {
                at += (to - at) * by;
                return std::fabs(to - at) < 1e-6 ? to : at;
            }
        }

        std::array<Harmony::Voice, Harmony::kVoices> Harmony::usual()
        {
            std::array<Voice, kVoices> v;
            const int interval[kVoices] = {2, 4, -3, 7, -7, -5, 5, 9};
            for (int i = 0; i < kVoices; ++i)
            {
                v[(size_t)i].interval = interval[i];
                v[(size_t)i].pan = i % 2 ? 0.45 : -0.45;
            }
            v[0] = {On, 2, -5.0, -0.6, 6.0};
            v[1] = {On, 4, -7.0, 0.6, -5.0};
            return v;
        }

        int Harmony::steps(int note, int n, int key, unsigned mask)
        {
            const int d = n < 0 ? -1 : 1;
            int at = note;
            for (int k = std::abs(n); k > 0; --k)
                do at += d;
                while (!((mask >> (((at - key) % 12 + 12) % 12)) & 1u)); // the key's own is always in: it ends
            while (at - note > 24) at -= 12; // the shifter's reach is two octaves
            while (note - at > 24) at += 12;
            return at;
        }

        Sample Harmony::lateShare(int i)
        {
            const Sample g = (i + 1) * 0.6180339887498949; // spread evenly however many there are
            return g - std::floor(g);
        }

        Harmony::Harmony() { ensureRate(); }

        void Harmony::ensureRate()
        {
            const Sample fs = AudioConfig::instance().sampleRate();
            if (fs == mRate) return;
            mRate = fs;
            const int most = (int)std::ceil(kMostWaitMs * 0.001 * fs) + 1;
            mLine.resize(most);
            mEarLine.resize(most);
            for (Singer &s : mSinger)
            {
                s.line.setSmoothEnable(false);
                s.line.setMaxDelay((int)std::ceil(kMostTimingMs * 0.001 * fs) + 4);
            }
            mStep = 1000.0 / (kFadeMs * fs);
            mGlide = 1.0 - std::exp(-1000.0 / (kGlideMs * fs));
            mMove = 1.0 - std::exp(-1000.0 / (kMoveMs * fs));
            setParams(mP, mTune, mFull, mSpare);
            reset();
        }

        void Harmony::setParams(const Params &p, const Tune::Params &tune, bool full, int spare)
        {
            mP = p;
            mP.send = std::clamp(mP.send, (Sample)0.0, (Sample)1.0);
            mP.humanize = std::clamp(mP.humanize, (Sample)0.0, (Sample)1.0);
            mP.timingMs = std::clamp(mP.timingMs, (Sample)0.0, (Sample)kMostTimingMs);
            mP.lowCutHz = std::clamp(mP.lowCutHz, (Sample)20.0, (Sample)800.0);
            mP.width = std::clamp(mP.width, (Sample)0.0, (Sample)1.0);
            for (Voice &v : mP.voice)
            {
                v.interval = std::clamp(v.interval, -14, 14);
                v.levelDb = std::clamp(v.levelDb, (Sample)-24.0, (Sample)6.0);
                v.pan = std::clamp(v.pan, (Sample)-1.0, (Sample)1.0);
                v.cents = std::clamp(v.cents, (Sample)-50.0, (Sample)50.0);
            }
            for (int i = 0; i < kVoices; ++i)
            {
                // (AE-8e) equal power from side to side; a voice in the middle at its level on both
                const Voice &v = mP.voice[(size_t)i];
                const Sample turn = (mP.width * v.pan + 1.0) * 0.25 * kPi, g = std::sqrt((Sample)2.0) * std::pow(10.0, v.levelDb / 20.0);
                Singer &s = mSinger[(size_t)i];
                s.toLeft = v.state == On ? g * std::cos(turn) : 0.0;
                s.toRight = v.state == On ? g * std::sin(turn) : 0.0;
                s.toLate = std::round(mP.timingMs * lateShare(i) * 0.001 * mRate);
            }
            mTune = tune;
            mTune.key = ((tune.key % 12) + 12) % 12;
            mMask = Tune::scaleMask(tune.scale, tune.note);
            mFull = full;
            mSpare = spare;
            // (AE-8a) the shifters' lateness is taken out of what the voice still waits, as far as that goes; the ear is held
            // back so that what it reads is the sound being cut
            mLate = (int)std::llround((full ? kFullLateMs : kRealtimeLateMs) * 0.001 * mRate);
            const int most = (int)std::ceil(kMostWaitMs * 0.001 * mRate);
            mWait = std::clamp(spare - mLate, 0, most);
            mEarWait = full ? std::clamp(mWait + mLate - kFineAge, 0, most) : 0;
            mEar.setRange(tune.range, full);
            for (Singer &s : mSinger) s.shift.setDelay(mLate);
        }

        void Harmony::reset()
        {
            mLine.clear();
            mEarLine.clear();
            mEar.reset();
            mLowL.reset();
            mLowR.reset();
            for (Singer &s : mSinger) s.awake = false;
            mPlaced = mAwake = mVoiced = false;
            mAim = -1;
            mClock = 0.0;
            mIn = 0.0;
            mHold = 0;
        }

        void Harmony::aim(int i, double m, double seconds)
        {
            Singer &s = mSinger[(size_t)i];
            const Voice &v = mP.voice[(size_t)i];
            // (AE-8c) on its own note; `humanize` of how far the singer is from theirs, and a slow drift of its own
            const double t = mClock / mRate, h = mP.humanize;
            const double drift = 0.6 * std::sin(2.0 * kPi * (0.31 + 0.07 * i) * t + 1.7 * i) + 0.4 * std::sin(2.0 * kPi * (0.83 + 0.11 * i) * t + 2.9 * i);
            const double goal = steps(mAim, v.interval, mTune.key, mMask), tau = 0.008 + 0.04 * h;
            s.note = seconds > 0.0 ? goal + (s.note - goal) * std::exp(-seconds / tau) : goal;
            const double sings = s.note + 0.01 * v.cents + h * (m - mAim) + 0.01 * kWanderCents * h * drift;
            const double ratio = std::pow(2.0, (sings - m) / 12.0), form = std::pow(2.0, mP.formantShift / 12.0);
            s.shift.setPeriod(mEar.period(), true);
            s.shift.setRatio(ratio);
            s.shift.setFormantRatio(mP.keepFormant ? form : ratio * form);
        }

        void Harmony::control()
        {
            if (mEar.period() <= 0.0) // an "s", a breath: each passes it as it is
            {
                mEar.silence();
                mVoiced = false;
                mAim = -1;
                for (Singer &s : mSinger) s.shift.setPeriod(0.0, false);
                return;
            }
            const double m = mEar.note(mRate, mTune.referenceHz, mEar.age() - (mWait + mLate - mEar.period() - mEarWait)); // a grain is cut a period before it is due
            mAim = Tune::aim(m, mVoiced ? mAim : -1, mTune.key, mMask);
            for (int i = 0; i < kVoices; ++i)
                if (mSinger[(size_t)i].awake) aim(i, m, mVoiced ? mEar.hop() / mRate : 0.0); // a phrase begins ON its note
            mVoiced = true;
        }

        void Harmony::process(Sample heard, Sample &toL, Sample &toR)
        {
            ensureRate();
            const Sample x = mLine.process(heard, mWait), e = mEarLine.process(heard, mEarWait);
            bool any = false;
            for (const Voice &v : mP.voice) any = any || v.state == On;
            const bool want = mP.on && mP.send > 0.0 && any, first = !mPlaced;
            if (first) { mIn = want ? 1.0 : 0.0; mSend = mP.send; mCut = mP.lowCutHz; mPlaced = true; }
            if (!want && mIn == 0.0) { mAwake = false; return; } // nothing is worked out while nobody sings
            if (!mAwake)
            {
                mEar.reset();
                mLowL.reset();
                mLowR.reset();
                for (Singer &s : mSinger) s.awake = false;
                mVoiced = false;
                mAim = -1;
                mHold = first ? 0 : (int)(kWakeMs * 0.001 * mRate); // silent until the ear knows the note
                mAwake = true;
            }
            mClock += 1.0;
            if (mEar.push(e, mRate)) control();
            if (mHold > 0) --mHold;
            mIn = std::clamp(mIn + (want && mHold == 0 ? mStep : -mStep), (Sample)0.0, (Sample)1.0);
            mSend = glide(mSend, mP.send, mGlide);
            mCut = glide(mCut, mP.lowCutHz, mGlide);
            Sample a = 0.0, b = 0.0;
            for (int i = 0; i < kVoices; ++i)
            {
                Singer &s = mSinger[(size_t)i];
                const bool sings = mP.voice[(size_t)i].state == On;
                if (!sings && s.left == 0.0 && s.right == 0.0) { s.awake = false; continue; }
                if (!s.awake)
                {
                    s.shift.reset();
                    const int n = (int)std::ceil(kMostTimingMs * 0.001 * mRate) + 4;
                    for (int k = 0; k <= n; ++k) s.line.write(0.0);
                    s.late = s.toLate;
                    s.left = s.right = 0.0;
                    s.hold = first ? 0 : 2 * mLate + (int)s.toLate;
                    if (first) { s.left = s.toLeft; s.right = s.toRight; }
                    s.awake = true;
                    if (mVoiced) aim(i, mEar.read(), 0.0);
                    else s.shift.setPeriod(0.0, false);
                }
                if (s.hold > 0) --s.hold;
                const bool now = sings && s.hold == 0;
                s.left = glide(s.left, now ? s.toLeft : 0.0, mGlide);
                s.right = glide(s.right, now ? s.toRight : 0.0, mGlide);
                s.late = glide(s.late, s.toLate, mMove);
                s.line.write(s.shift.process(x));
                const Sample y = s.line.read(s.late);
                a += s.left * y;
                b += s.right * y;
            }
            const Sample share = mIn * mSend;
            a = mLowL.tick(a, 0, mCut);
            b = mLowR.tick(b, 0, mCut);
            if (share == 0.0) return;
            toL += share * a;
            toR += share * b;
        }
    }
}
