/* synos-guard — Jitter: wake-up latency, measured the way cyclictest does (R-GUARD-18). */
#pragma once
#include "rt/Rt.h"
#include <atomic>
#include <string>

namespace arstro
{
namespace guard
{
    struct JitterResult
    {
        long samples = 0, missed = 0;             // missed: whole periods slept through
        double min = 0, avg = 0, p99 = 0, max = 0; // µs late
        bool realtime = false;
        std::string scheduling, cores, reason;    // reason: why real-time priority was not granted
    };
    /** Keeps the counts apart from the clock, so they can be tested. */
    class Histogram
    {
    public:
        Histogram() : mBins(20001, 0) {}
        void add(long long ns);
        void result(JitterResult &r) const;
    private:
        std::vector<long> mBins;                  // 1 µs each; the last holds everything later
        long mCount = 0;
        long long mMin = 0, mMax = 0;
        double mSum = 0;
    };
    /** Runs in the calling thread, which it promotes: give it one of its own. */
    JitterResult measureJitter(double seconds, long intervalUs, const rt::CpuList &cores, const std::atomic<bool> &stop);
}
}
