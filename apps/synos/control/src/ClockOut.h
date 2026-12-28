/*
 *  synos-control — ClockOut: MIDI clock from the shared page (R-CONTROL-7). A thread that sleeps until the
 *  next tick or until the page changes, whichever comes first. It asks synos-clock nothing.
 *
 *  While the transport stands still the ticks go on at the tempo, so a device keeps the right one.
 *  A start in the middle of a song: song position is sent at once and "continue" with the next sixteenth,
 *  because MIDI can only name sixteenths.
 */
#pragma once
#include "Backend.h"
#include "clock/Clock.h"
#include "clock/RealTime.h"
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <thread>

namespace arstro
{
namespace control
{
    class ClockOut
    {
    public:
        using Send = std::function<void(const Message &)>;
        ~ClockOut() { stop(); }
        /** `send` is called on the thread. */
        void start(Send send);
        void stop();
        /** How many ports listen; with none the thread sleeps. `newOne`: one of them has just come (it may have
         *  taken the place of another), so say where the song is. */
        void setPorts(int n, bool newOne);

        /** Is there a synos-clock to follow? */
        bool following() const { return mFollowing; }
        int64_t ticks() const { return mTicks; }
        /** How late the last 256 ticks left, against the time the page gives them. */
        void lateness(double &rmsUs, double &maxUs) const;
        const clock::RtGrant &rt() const { return mRt; }   // after start()

        static constexpr int kPriority = 70;               // the accepted thread table

    private:
        void loop();
        void say(Kind k, int value = -1) { mSend({k, 0, -1, value}); }
        void sayTick(int64_t meant, bool waited);
        void begin(const clock::Timeline &t, int64_t now);
        void open(int64_t tick);

        Send mSend;
        clock::Clock mClock;
        clock::RtGrant mRt;
        std::thread mThread;
        std::mutex mLock;
        std::condition_variable mWake;
        bool mStop = false;                                // under mLock
        std::atomic<int> mPorts{0};
        std::atomic<bool> mTellPlace{false}, mQuit{false}, mFollowing{false};
        std::atomic<int64_t> mTicks{0};
        std::atomic<int32_t> mLate[256] = {};              // ns

        // the thread's own
        bool mRunning = false;                             // the devices were told to run
        int64_t mNext = 0;                                 // the number of the next tick: 24 to a quarter note
        int64_t mOpenAt = -1;                              // start or continue goes out just before this one
        int64_t mLast = 0, mMeant = 0;                     // when the last tick left, and when it should have
    };
}
}
