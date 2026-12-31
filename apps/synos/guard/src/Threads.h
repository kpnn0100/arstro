/*
 *  synos-guard — Threads: the threads of the synos programs, and the only door through which one is
 *  changed (R-GUARD-7, R-GUARD-4, R-GUARD-12, R-GUARD-16).
 */
#pragma once
#include "Machine.h"

namespace arstro
{
namespace guard
{
    /** What a thread has, as /proc says it. `cpus` is a list like "0-3". */
    struct Attributes
    {
        int policy = 0, priority = 0, nice = 0;
        std::string cpus;
        bool sameSchedule(const Attributes &o) const { return policy == o.policy && priority == o.priority && (policy != SCHED_OTHER || nice == o.nice); }
    };
    std::string policyName(int policy);                 // "fifo" "normal" ...
    std::string describe(const Attributes &a);          // "fifo 80", "normal nice -10"

    struct Thread
    {
        int pid = 0, tid = 0, lastCore = -1;
        uint64_t started = 0;                           // with the tid, this names one thread for ever
        std::string program, name;
        bool helper = false;                            // of a program that a synos app started: its agent, a shell's command
        const rt::RoleSpec *role = nullptr;             // nullptr: not known, so never changed by itself
        Attributes is;
    };

    /** Every thread of a synos program, of the PipeWire daemon, and the sound card's interrupt threads. */
    std::vector<Thread> findThreads(const Machine &m);
    /** The same and, for a focus (R-GUARD-20), what they started: synos-video's coders, and an app's helpers. */
    std::vector<Thread> findFamily(const Machine &m);
    bool readThread(const Machine &m, int pid, int tid, Thread &out);

    /** Changes a thread. 0 or an errno. Tests put a fake here. */
    struct Setter
    {
        virtual ~Setter() = default;
        virtual int schedule(int tid, const Attributes &to) = 0;
        virtual int cores(int tid, const std::string &cpus) = 0;
    };
    struct LinuxSetter : Setter
    {
        int schedule(int tid, const Attributes &to) override;
        int cores(int tid, const std::string &cpus) override;
    };
    /** For --root: the ids in a fake tree belong to somebody else's real threads. */
    struct NoSetter : Setter
    {
        int schedule(int, const Attributes &) override { return ENOTSUP; }
        int cores(int, const std::string &) override { return ENOTSUP; }
    };

    /** What an unknown thread gets during a focus: as it is, on the small cores. The shell's own may use the screen's too. */
    Attributes aside(const rt::Cores &cores, const Thread &t);
    Attributes wanted(const rt::RoleSpec &role, const rt::Cores &cores, const Attributes &is);

    struct Applied { bool changed = false; std::vector<std::string> denied; };
    /** Bring a thread to `to`, as far as allowed. `mustUndo` refuses a step that could not be taken back. */
    Applied change(const Machine &m, Setter &s, const Thread &t, const Attributes &to, bool mustUndo);
}
}
