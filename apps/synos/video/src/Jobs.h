/*
 *  synos-video — Jobs: the queue of worker processes (R-VIDEO-7, R-VIDEO-22). Belongs to the service's thread.
 *
 *  A copy that follows a running recording starts at once. Everything else waits its turn: one at a time,
 *  not while a take is recorded, never two in one take. Unfinished jobs are in `store`, rewritten at every
 *  change of state.
 */
#pragma once
#include "Json.h"
#include "Process.h"
#include "svc/Service.h"

namespace arstro
{
namespace video
{
    struct Job
    {
        int id = 0;
        std::string op;        // copy | check | convert | export | repair
        std::string take;      // the take's name
        std::string target;    // the variant it makes or checks
        std::vector<std::pair<std::string, std::string>> args;  // for the worker: src, out, codec, ...
        bool follow = false, check = false;
        // queued | running | checking | retrying | done | failed | cancelled
        std::string state = "queued";
        std::string error, note;
        int attempt = 1;
        uint64_t frames = 0, total = 0, bytes = 0;
        double fps = 0;
        // the check's answer
        bool checked = false, checkOk = false;
        uint64_t checkFrames = 0;
        std::string checkDetail;

        std::string arg(const std::string &k) const { for (const auto &a : args) if (a.first == k) return a.second; return ""; }
        void setArg(const std::string &k, const std::string &v) { for (auto &a : args) if (a.first == k) { a.second = v; return; } args.emplace_back(k, v); }
        bool finished() const { return state == "done" || state == "failed" || state == "cancelled"; }
        bool active() const { return state == "running" || state == "checking"; }

        Child child;
        std::string buffer;
        uint64_t retryAt = 0;
        bool cancelled = false;
    };

    class Jobs
    {
    public:
        static constexpr int kAttempts = 3;
        /** what: started | progress | copied | verified | retry | done | failed | cancelled. For copied the output has its
         *  final name; done means the whole job, its check included. */
        using Notify = std::function<void(Job &, const std::string &what)>;
        Jobs(svc::Service &s, Notify n) : mSvc(s), mNotify(std::move(n)) {}
        ~Jobs();

        /** Read the store and queue again what was cut off. */
        void load(const std::string &store);
        Job &add(Job j);
        Job *find(int id);
        bool cancel(int id, std::string &error);
        bool retry(int id, std::string &error);
        void clear();                    // forget the finished ones
        void hold(bool on);              // freeze every worker, start none
        bool held() const { return mHeld; }
        void setRecording(bool on) { mRecording = on; }
        /** Something unfinished reads or writes this take. */
        bool busy(const std::string &take) const;
        bool anyFor(const std::string &take, const std::string &op, const std::string &target) const;
        void renameTake(const std::string &from, const std::string &to);
        void tick();
        /** End the workers; the store keeps their jobs. */
        void shutdown();
        const std::vector<std::unique_ptr<Job>> &all() const { return mJobs; }
        int retryMs = 10000;             // times the attempt number

    private:
        void start(Job &j);
        void readable(Job &j);
        void line(Job &j, const std::string &l);
        void ended(Job &j);
        void fail(Job &j, const std::string &why);
        void save();
        svc::Service &mSvc;
        Notify mNotify;
        std::vector<std::unique_ptr<Job>> mJobs;
        std::string mStore, mSaved;
        int mNext = 1;
        bool mHeld = false, mRecording = false, mClosing = false;
    };
}
}
