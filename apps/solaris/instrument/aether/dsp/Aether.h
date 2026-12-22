/*
 *  Aether — a vocal chain (REQ-aether-1…): everything between the microphone and the mix, in one device. The user
 *  (2026-12-21): "now make me Arstro Aether / this will be a filter use for vocal".
 *
 *  The chain (dsp/README.md AE-0), built a module at a time:
 *      x → Gate → Tune → De-ess → EQ → Compress → Warmth → v ;  bus = v + Chorus(v) + Harmony(v) ;
 *      out = bus + Delay(bus) + Reverb(bus) ; [Output]
 *  (the bracketed one is not built yet and is absent from the chain).
 *
 *  Two modes (REQ-aether-9): Realtime — nothing looks ahead; the only delay is what Tune needs to cut a period of the
 *  voice (10 ms), spent whether Tune is on or not so that switching it never moves the voice in time; Full — every module may
 *  look ahead inside ONE fixed budget (`kFullBudgetMs`), and the whole chain is always late by exactly that budget, so a
 *  host compensates one number that only the mode changes.
 */
#pragma once
#include "Chorus.h"
#include "DeEss.h"
#include "Duck.h"
#include "Echo.h"
#include "Eq.h"
#include "Compress.h"
#include "Warmth.h"
#include "Gate.h"
#include "Harmony.h"
#include "Room.h"
#include "Tune.h"

namespace arstro
{
    class Aether
    {
    public:
        struct Params
        {
            bool full = false; // the mode: Realtime (false) or Full
            aether::Gate::Params gate;
            aether::Tune::Params tune;
            aether::DeEss::Params deess;
            aether::Eq::Params eq;
            aether::Compress::Params comp;
            aether::Warmth::Params warm;
            aether::Chorus::Params chorus; // a send
            aether::Harmony::Params harmony; // a send
            aether::Echo::Params delay;      // a send
            aether::Room::Params reverb;     // a send
        };
        /** Full: Tune 30, the gate 10, De-ess 5, the EQ's kernel up to 58.1 (at 44.1 kHz), Compress 10, Warmth's
         *  oversampling 1.3, and 5 kept for the limiter's look-ahead (it was 48 until the EQ: a linear phase needs the length). */
        static constexpr Sample kFullBudgetMs = 120.0, kRealtimeBudgetMs = 10.0; // Realtime: Tune's delay, nothing else

        Aether();
        void setParams(const Params &p);
        const Params &params() const { return mP; }
        void process(Sample &left, Sample &right);
        void reset();
        /** The song's tempo, for Delay. */
        void setBeat(Sample samplesPerBeat) { mEcho.setBeat(samplesPerBeat); }
        /** Samples the output lags the input: the mode's budget. */
        int latency() const { return mLatency; }
        /** The same in ms at any rate — what a face writes beside the mode. */
        static Sample latencyMs(bool full) { return full ? kFullBudgetMs : kRealtimeBudgetMs; }
        const aether::Gate &gate() const { return mGate; }
        const aether::Tune &tune() const { return mTune; }
        const aether::DeEss &deess() const { return mDeEss; }
        const aether::Compress &comp() const { return mComp; }

    private:
        void ensureRate();
        Params mP;
        Sample mRate = 0.0;
        int mLatency = 0, mPadDelay = 0;
        aether::Gate mGate;
        aether::Tune mTune;
        aether::DeEss mDeEss;
        aether::Eq mEq;
        aether::Compress mComp;
        aether::Warmth mWarmth;
        aether::Chorus mChorus;
        aether::Harmony mHarmony;
        aether::Echo mEcho;
        aether::Room mRoom;
        aether::Duck mDuck; // for both
        aether::Lag mPadL, mPadR; // Full: what the modules did not use of the budget
    };
}
