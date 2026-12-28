#include "Jitter.h"
#include <ctime>

namespace arstro
{
namespace guard
{
    void Histogram::add(long long ns)
    {
        ns = std::max(0LL, ns);
        mMin = mCount ? std::min(mMin, ns) : ns;
        mMax = std::max(mMax, ns);
        mSum += (double)ns;
        ++mCount;
        ++mBins[(size_t)std::min<long long>(ns / 1000, (long long)mBins.size() - 1)];
    }
    void Histogram::result(JitterResult &r) const
    {
        r.samples = mCount;
        if (!mCount) return;
        r.min = (double)mMin / 1000;
        r.max = (double)mMax / 1000;
        r.avg = mSum / (double)mCount / 1000;
        // The smallest whole µs that 99 % of the wake-ups were not later than.
        long seen = 0;
        size_t i = 0;
        for (; i < mBins.size(); ++i) if ((seen += mBins[i]) * 100 >= mCount * 99) break;
        r.p99 = i + 1 >= mBins.size() ? r.max : std::min(r.max, (double)(i + 1));
    }

    JitterResult measureJitter(double seconds, long intervalUs, const rt::CpuList &cores, const std::atomic<bool> &stop)
    {
        JitterResult r;
        Histogram h;
        rt::pinTo(cores);
        const rt::Grant g = rt::promote(rt::Role::Audio);
        r.realtime = g.granted;
        r.reason = g.reason;
        r.scheduling = g.granted ? "fifo " + std::to_string(rt::spec(rt::Role::Audio).priority) : "normal";
        cpu_set_t set;
        rt::CpuList on;
        if (::sched_getaffinity(0, sizeof set, &set) == 0) for (int c = 0; c < CPU_SETSIZE; ++c) if (CPU_ISSET(c, &set)) on.push_back(c);
        r.cores = rt::formatCpus(on);

        const auto now = [] { timespec t{}; ::clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000LL + t.tv_nsec; };
        const long long step = intervalUs * 1000LL, end = now() + (long long)(seconds * 1e9);
        for (long long next = now() + step; next <= end && !stop; next += step)
        {
            const timespec at{(time_t)(next / 1000000000LL), (long)(next % 1000000000LL)};
            int e;
            while ((e = ::clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &at, nullptr)) == EINTR && !stop) {}
            if (e) break;
            const long long late = now() - next;
            h.add(late);
            if (late >= step) { r.missed += (long)(late / step); next += late / step * step; }
        }
        h.result(r);
        return r;
    }
}
}
