#include "ClockOut.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace control
{
    using clock::monotonicNs;

    void ClockOut::start(Send send)
    {
        mSend = std::move(send);
        std::unique_lock<std::mutex> l(mLock);
        bool asked = false;
        mThread = std::thread([this, &asked] {
            {
                const clock::RtGrant g = clock::requestFifo("synos-midi-clk", kPriority);
                std::lock_guard<std::mutex> l(mLock);
                mRt = g;
                asked = true;
                mWake.notify_all();
            }
            loop();
        });
        mWake.wait(l, [&] { return asked; });
    }
    void ClockOut::stop()
    {
        {
            std::lock_guard<std::mutex> l(mLock);
            mQuit = mStop = true;
        }
        mWake.notify_all();
        if (mThread.joinable()) mThread.join();
    }
    void ClockOut::setPorts(int n, bool newOne)
    {
        {
            std::lock_guard<std::mutex> l(mLock);
            if (newOne) mTellPlace = true;
            mPorts = n;
        }
        mWake.notify_all();
    }

    void ClockOut::sayTick(int64_t meant, bool waited)
    {
        say(Kind::Clock);
        mLast = monotonicNs();
        mMeant = meant;
        const int64_t n = mTicks++;
        if (waited) mLate[n % 256] = (int32_t)std::min<int64_t>(mLast - meant, INT32_MAX);
    }
    void ClockOut::lateness(double &rmsUs, double &maxUs) const
    {
        const int n = (int)std::min<int64_t>(mTicks, 256);
        double sum = 0, most = 0;
        for (int i = 0; i < n; ++i)
        {
            const double us = mLate[i] / 1e3;
            sum += us * us;
            most = std::max(most, us);
        }
        rmsUs = n ? std::sqrt(sum / n) : 0;
        maxUs = most;
    }

    void ClockOut::begin(const clock::Timeline &t, int64_t now)
    {
        // This thread wakes a little after the start. A place that was passed under 5 ms ago is still it.
        const double pos = t.beatAt(now) - 5e6 * t.beatsPerNs;
        mNext = std::max<int64_t>(0, (int64_t)std::ceil(pos * 4)) * 6;
        open(mNext);
        mRunning = true;
    }
    /** `tick` is a sixteenth. */
    void ClockOut::open(int64_t tick)
    {
        mOpenAt = tick;
        if (tick > 0 && tick / 6 <= 16383) say(Kind::Position, (int)(tick / 6));  // MIDI cannot name a later one
    }

    void ClockOut::loop()
    {
        constexpr int64_t kLook = 500000000;      // how often to look for a synos-clock that is not there
        constexpr int64_t kCatchUp = 1000000;     // ticks that are behind follow each other this far apart
        int64_t looked = 0, waitedFor = 0;        // only a tick that was waited for can be late
        while (!mQuit)
        {
            if (mPorts == 0)
            {
                mRunning = false;
                std::unique_lock<std::mutex> l(mLock);
                mWake.wait_for(l, std::chrono::nanoseconds(kLook), [&] { return mStop || mPorts > 0; });
            }
            int64_t now = monotonicNs();
            const uint32_t seen = mClock.seq();
            clock::Now n = mClock.at(now);
            if (!n.running && now - looked >= kLook)
            {
                looked = now;
                mClock.open();
                n = mClock.at(now);
            }
            mFollowing = n.running;
            if (mPorts == 0) continue;

            const clock::Timeline t = mClock.timeline(now);
            // Never asleep for longer than this: a stop() or a new page must be seen.
            int64_t until = now + 100000000;
            if (t.playing)
            {
                if (mRunning && std::fabs(t.beatAt(now) - (double)mNext / 24) > 1) { say(Kind::Stop); mRunning = false; }  // it jumped
                const bool newPort = mTellPlace.exchange(false);
                if (!mRunning) begin(t, now);
                // Those that run already know a "continue" when they hear one, and lose no tick.
                else if (newPort && mOpenAt < mNext) open((mNext + 5) / 6 * 6);
                const int64_t due = t.nsAtBeat((double)mNext / 24);
                const int64_t from = std::max(due, mOpenAt == mNext ? 0 : mLast + kCatchUp);
                if (now >= from)
                {
                    if (mOpenAt == mNext) say(mNext == 0 ? Kind::Start : Kind::Continue);
                    sayTick(due, waitedFor == due);
                    ++mNext;
                    continue;
                }
                waitedFor = due;
                until = std::min(until, from);
            }
            else
            {
                if (mRunning) { say(Kind::Stop); mRunning = false; mOpenAt = -1; }
                mTellPlace = false;
                if (n.running)
                {
                    int64_t due = mMeant + (int64_t)(6e10 / 24 / t.bpm);
                    if (now - due > 50000000) due = now;  // the first one
                    if (now >= due) { sayTick(due, waitedFor == due); continue; }
                    waitedFor = due;
                    until = std::min(until, due);
                }
            }
            mClock.waitChange(seen, until);
        }
        if (mRunning) say(Kind::Stop);
    }
}
}
