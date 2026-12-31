/*
 *  solaris_core — a thread that makes sound says so (R-PERF-5): `beAudioThread("player")` at its start names it
 *  "audio:player" and opens every core to it. synos (its real-time guard, R-GUARD-20) knows it by that name and keeps the
 *  fast cores for it while it lives; a thread is born on the cores of the one that started it, which may be the few the
 *  screen has. On another system: nothing.
 */
#pragma once
#ifdef __linux__
#include <cstring>
#include <pthread.h>
#include <sched.h>
#include <string>
#endif

namespace arstro
{
namespace solaris
{
    inline void beAudioThread(const char *who)
    {
#ifdef __linux__
        cpu_set_t all;
        std::memset(&all, 0xff, sizeof all);
        ::sched_setaffinity(0, sizeof all, &all);
        ::pthread_setname_np(::pthread_self(), (std::string("audio:") + who).substr(0, 15).c_str());
#else
        (void)who;
#endif
    }
}
}
