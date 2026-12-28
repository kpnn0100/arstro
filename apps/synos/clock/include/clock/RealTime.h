/* arstro::clock — ask for real-time scheduling for the calling thread, and say what came of it. */
#pragma once
#include <cerrno>
#include <cstring>
#include <pthread.h>
#include <sched.h>
#include <string>
#include <sys/prctl.h>
#include <sys/resource.h>

namespace arstro
{
namespace clock
{
    struct RtGrant
    {
        bool granted = false;
        std::string reason;  // "" when granted
    };

    /** SCHED_FIFO at `priority` and a name (15 letters at most) that a tool can find the thread by.
     *  Refused, the thread goes on as it was, with the shortest timer slack. Never fails. */
    inline RtGrant requestFifo(const char *name, int priority)
    {
        ::pthread_setname_np(::pthread_self(), name);
        // An ordinary thread may be woken 50 us late on purpose, to save power. Not this one.
        ::prctl(PR_SET_TIMERSLACK, 1UL, 0, 0, 0);
        sched_param p{};
        p.sched_priority = priority;
        // A child of this process must not inherit it.
        const int why = ::pthread_setschedparam(::pthread_self(), SCHED_FIFO | SCHED_RESET_ON_FORK, &p);
        if (why == 0) return {true, ""};
        rlimit r{};
        ::getrlimit(RLIMIT_RTPRIO, &r);
        return {false, "SCHED_FIFO " + std::to_string(priority) + " was refused: " + std::strerror(why) +
                           " (this user may ask for at most " + std::to_string((unsigned long long)r.rlim_cur) + ")"};
    }
}
}
