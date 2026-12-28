/*
 *  synos-guard — Keeper: changes that must be undone (R-GUARD-9 … R-GUARD-12).
 *
 *  It remembers what every frequency policy and every thread was before the first change, ON DISK
 *  and before that change, so a guard that is killed can still put it back at its next start.
 */
#pragma once
#include "Threads.h"
#include <functional>

namespace arstro
{
namespace guard
{
    struct Outcome
    {
        int done = 0;
        std::vector<std::string> denied, notes;   // notes: left alone on purpose, and why
        std::string reason() const;               // both, one text
    };

    class Keeper
    {
    public:
        /** `file`: where the old values are kept while something is changed. */
        Keeper(const Machine &m, Setter &s, std::string file) : mMachine(m), mSetter(s), mFile(std::move(file)) {}

        /** Read what a killed guard left and put it back. Nothing from before a reboot. */
        Outcome recover();
        /** Give each policy the governor `want` names, "" meaning the one it had before the guard. */
        Outcome governors(const std::function<std::string(const FreqPolicy &)> &want);
        /** Give these threads their role. Each thread is tried once until restoreThreads(). */
        Outcome threads(const std::vector<Thread> &list, const rt::Cores &cores);
        Outcome restoreThreads();
        bool holds() const { return !mPolicies.empty() || !mThreads.empty(); }

    private:
        struct HeldPolicy { std::string id, was, energy, set; };
        struct HeldThread { int pid = 0, tid = 0; uint64_t started = 0; std::string who; Attributes was, set; };
        bool save(std::string &error) const;
        bool writeSysfs(const std::string &path, const std::string &value, std::string &error) const;
        /** True when the policy is no longer held. */
        bool restore(const HeldPolicy &p, Outcome &o);
        bool restore(const HeldThread &t, Outcome &o);

        const Machine &mMachine;
        Setter &mSetter;
        std::string mFile;
        std::vector<HeldPolicy> mPolicies;
        std::vector<HeldThread> mThreads;
        std::vector<std::pair<int, uint64_t>> mTried;
    };
}
}
