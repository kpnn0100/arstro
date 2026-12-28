#include "Followers.h"
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace arstro
{
namespace clock
{
    /** x and y are counted from the last point, so the numbers stay small. */
    template <class X, class Y>
    static Line fitLine(size_t n, X x, Y y)
    {
        Line l;
        if (n < 2) return l;
        double mx = 0, my = 0, sxx = 0, sxy = 0;
        for (size_t i = 0; i < n; ++i) { mx += x(i); my += y(i); }
        mx /= (double)n;
        my /= (double)n;
        for (size_t i = 0; i < n; ++i) { sxx += (x(i) - mx) * (x(i) - mx); sxy += (x(i) - mx) * (y(i) - my); }
        l.nsPerStep = sxy / sxx;
        l.atLast = my - mx * l.nsPerStep;
        double sum = 0;
        for (size_t i = 0; i < n; ++i)
        {
            const double off = y(i) - (l.atLast + x(i) * l.nsPerStep);
            sum += off * off;
            l.peakNs = std::max(l.peakNs, std::fabs(off));
        }
        l.rmsNs = std::sqrt(sum / (double)n);
        return l;
    }

    void MidiFollower::fit()
    {
        const Tick last = mTicks.back();
        mFit = fitLine(mTicks.size(), [&](size_t i) { return (double)(mTicks[i].index - last.index); },
                       [&](size_t i) { return (double)(mTicks[i].ns - last.ns); });
    }

    bool MidiFollower::tick(int64_t ns)
    {
        if (mTicks.empty()) { mTicks.push_back({0, ns}); return true; }
        const Tick last = mTicks.back();
        const int64_t gap = ns - last.ns;
        if (gap <= 0) return false;
        if (gap > kLostNs)
        {
            reset();
            mTicks.push_back({last.index + 1, ns});  // the count goes on, the old times do not
            return true;
        }

        int64_t step = 1;
        if (locked())
        {
            // A gap of two, three or four periods is a tick that got lost — unless it goes on like that.
            const double periods = (double)gap / mFit.nsPerStep;
            const double whole = std::round(periods);
            if (whole >= 2 && whole <= 4 && std::fabs(periods - whole) < 0.25)
            {
                step = (int64_t)whole;
                mAdded += step - 1;
                if (++mMissedRun >= 3)
                {
                    // It is half the tempo, not a bad cable. Take the made-up ticks out again.
                    const int64_t index = last.index + step - mAdded;
                    reset();
                    mAdded = 0;
                    mTicks.push_back({index - 1, last.ns});
                    mTicks.push_back({index, ns});
                    fit();
                    return true;
                }
            }
            else mMissedRun = 0, mAdded = 0;

            const double expected = (double)last.ns + mFit.atLast + (double)step * mFit.nsPerStep;
            const double off = (double)ns - expected;
            const int side = std::fabs(off) <= std::max(2.5 * mFit.rmsNs, 250000.0) ? 0 : off > 0 ? 1 : -1;
            mRun = side == 0 ? 0 : (mRun * side > 0 ? mRun + side : side);
        }
        mTicks.push_back({last.index + step, ns});
        if (std::abs(mRun) >= 5)
        {
            mTicks.erase(mTicks.begin(), mTicks.end() - 6);  // the last one on the old line and five after it
            mRun = 0;
        }
        if ((int)mTicks.size() > kWindow) mTicks.erase(mTicks.begin());
        fit();
        return true;
    }

    double MidiFollower::bpmError() const
    {
        const double n = (double)mTicks.size();
        return n < 3 ? kMaxBpm : bpm() * mFit.rmsNs * std::sqrt(12 / (n * n * n)) / mFit.nsPerStep;
    }

    double MidiFollower::indexAt(int64_t ns) const
    {
        if (mTicks.empty()) return 0;
        const Tick last = mTicks.back();
        if (mFit.nsPerStep <= 0) return (double)last.index;
        return (double)last.index + ((double)(ns - last.ns) - mFit.atLast) / mFit.nsPerStep;
    }

    double TapTempo::tap(int64_t ns)
    {
        if (!mTimes.empty())
        {
            const int64_t gap = ns - mTimes.back();
            const double mean = mTimes.size() < 2 ? 0 : (double)(mTimes.back() - mTimes.front()) / (double)(mTimes.size() - 1);
            if (gap <= 0 || gap > kPauseNs) mTimes.clear();
            // Far off the others: the finger went to another tempo. Start from the last two.
            else if (mean > 0 && std::fabs((double)gap - mean) > 0.35 * mean) mTimes.erase(mTimes.begin(), mTimes.end() - 1);
        }
        mTimes.push_back(ns);
        if ((int)mTimes.size() > kMost) mTimes.erase(mTimes.begin());
        const size_t n = mTimes.size();
        const Line l = fitLine(n, [&](size_t i) { return (double)i; }, [&](size_t i) { return (double)(mTimes[i] - ns); });
        return l.nsPerStep > 0 ? 6e10 / l.nsPerStep : 0;
    }
}
}
