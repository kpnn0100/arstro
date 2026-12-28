/*
 *  synos-clock — ClockService: the tables and what they do (REQUIREMENTS.md).
 *
 *  THREADS. The service's thread runs every command and is the only one that writes positions. A write
 *  is an anchor, so the position does not depend on this thread being on time. The timing thread writes
 *  the heartbeat and measures how late it was woken; it never waits for anything else.
 */
#pragma once
#include "Followers.h"
#include "PageWriter.h"
#include "Transport.h"
#include "clock/RealTime.h"
#include "svc/Main.h"
#include <atomic>
#include <thread>

namespace arstro
{
namespace clock
{
    class ClockService
    {
    public:
        ClockService(svc::Service &s, const svc::Options &o);
        ~ClockService();

        /** A test gives its own time. */
        std::function<int64_t()> now = monotonicNs;
        const Timeline &timeline() const { return mTransport.timeline(); }
        /** Once in a while: has the incoming clock gone? The service calls it by itself. */
        void checkMidi();
        /** End the threads and leave the page as a crash would. For tests. */
        void crash();

    private:
        bool start();
        void stop();
        void tell(const char *why);               // publish the page, and the event
        void ownSet(const svc::Pairs &p);         // change a setting that onSet refuses to others
        bool onSet(const svc::Args &c, std::string &error);
        void locate(const std::string &where, svc::Reply &r);
        void tap(const svc::Args &a, svc::Reply &r);
        void midiTick(int64_t at, svc::Reply &r);
        bool midiLeads(svc::Reply &r);
        void timing();

        svc::Service &svc;
        const bool mOnce;
        Transport mTransport;
        PageWriter mPage;
        std::string mReason;
        bool mOwnSet = false;

        TapTempo mTap;

        MidiFollower mMidi;
        bool mLocked = false;
        bool mArmed = false;                      // start or continue came; the next tick begins it
        bool mPending = true;                     // the next tick is tied to a position
        int64_t mRefIndex = 0;
        double mRefBeat = 0;                      // tick mRefIndex is at this beat

        std::thread mThread;
        std::atomic<bool> mStop{false};
        std::atomic<int64_t> mLate{0};            // the worst wake-up of the last ten seconds, ns
        RtGrant mRt;
    };
}
}
