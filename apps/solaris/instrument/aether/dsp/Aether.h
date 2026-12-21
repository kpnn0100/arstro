/*
 *  Aether — a vocal chain (REQ-aether-1…): everything between the microphone and the mix, in one device. The user
 *  (2026-12-21): "now make me Arstro Aether / this will be a filter use for vocal".
 *
 *  The chain (dsp/README.md AE-0), built a module at a time:
 *      x → Gate → [Tune → De-ess → EQ → Compress → Warmth] → v ;  sends [Chorus, Harmony, Delay, Reverb] ; [Output]
 *  (the bracketed ones are not built yet and are absent from the chain).
 *
 *  Two modes (REQ-aether-9): Realtime — nothing looks ahead, nothing is delayed that need not be; Full — every module may
 *  look ahead inside ONE fixed budget (`kFullBudgetMs`), and the whole chain is always late by exactly that budget, so a
 *  host compensates one number that only the mode changes.
 */
#pragma once
#include "Gate.h"

namespace arstro
{
    class Aether
    {
    public:
        struct Params
        {
            bool full = false; // the mode: Realtime (false) or Full
            aether::Gate::Params gate;
        };
        static constexpr Sample kFullBudgetMs = 48.0;

        Aether();
        void setParams(const Params &p);
        const Params &params() const { return mP; }
        void process(Sample &left, Sample &right);
        void reset();
        /** Samples the output lags the input: 0 in Realtime (so far), the budget in Full. */
        int latency() const { return mLatency; }
        /** The same in ms at any rate — what a face writes beside the mode. */
        static Sample latencyMs(bool full) { return full ? kFullBudgetMs : 0.0; }
        const aether::Gate &gate() const { return mGate; }

    private:
        void ensureRate();
        Params mP;
        Sample mRate = 0.0;
        int mLatency = 0, mPadDelay = 0;
        aether::Gate mGate;
        aether::Lag mPadL, mPadR; // Full: what the modules did not use of the budget
    };
}
