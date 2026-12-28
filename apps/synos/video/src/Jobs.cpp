#include "Jobs.h"
#include "Source.h"
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <unistd.h>

namespace arstro
{
namespace video
{
    Jobs::~Jobs() { shutdown(); }

    void Jobs::load(const std::string &store)
    {
        mStore = store;
        std::string text, why;
        Json j;
        if (!readFile(store, text)) return;
        if (!Json::parse(text, j, why)) { mSvc.fault("the job file is damaged and was ignored: " + why); return; }
        mNext = std::max(1, (int)j["next"].integer(1));
        for (const Json &o : j["jobs"].items())
        {
            auto p = std::make_unique<Job>();
            p->id = (int)o["id"].integer();
            p->op = o["op"].text(); p->take = o["take"].text(); p->target = o["target"].text(); p->note = o["note"].text();
            p->check = o["check"].flag();
            p->attempt = std::max(1, (int)o["attempt"].integer(1));
            for (size_t i = 0; i < o["args"].keys().size(); ++i) p->args.emplace_back(o["args"].keys()[i], o["args"].items()[i].text());
            if (o["running"].flag())  // the crash may have been its doing, so it counts
            {
                ++p->attempt;
                p->note = "resumed after an interruption";
            }
            // it was made, only the check was missing: do not make it again
            if (p->op == "copy" && o["phase"].text() == "checking" && ::access(p->arg("out").c_str(), F_OK) == 0) { p->op = "check"; p->setArg("copy", p->arg("out")); }
            if (::access(p->arg("src").c_str(), F_OK) != 0) { p->state = "failed"; p->error = "its source is gone: " + p->arg("src"); }
            else if (p->attempt > kAttempts) { p->state = "failed"; p->error = "interrupted " + std::to_string(kAttempts) + " times; use 'job retry " + std::to_string(p->id) + "'"; }
            mNext = std::max(mNext, p->id + 1);
            mJobs.push_back(std::move(p));
        }
        save();
    }
    void Jobs::save()
    {
        if (mStore.empty()) return;
        Json list = Json::array();
        for (const auto &j : mJobs)
        {
            if (j->finished()) continue;
            Json a = Json::object(), o = Json::object();
            for (const auto &p : j->args) a.set(p.first, p.second);
            o.set("id", j->id).set("op", j->op).set("take", j->take).set("target", j->target).set("args", a).set("check", j->check)
                .set("attempt", j->attempt).set("note", j->note).set("running", j->active() && !mClosing).set("phase", j->state);
            list.push(o);
        }
        Json all = Json::object();
        all.set("next", mNext).set("jobs", list);
        const std::string text = all.dump(true);
        if (text == mSaved) return;
        std::string error;
        if (writeFileAtomic(mStore, text, error)) mSaved = text; else mSvc.fault("the jobs are not saved: " + error);
    }

    Job &Jobs::add(Job j)
    {
        auto p = std::make_unique<Job>(std::move(j));
        p->id = mNext++;
        mJobs.push_back(std::move(p));
        Job &r = *mJobs.back();
        save();
        return r;
    }
    Job *Jobs::find(int id)
    {
        for (const auto &j : mJobs) if (j->id == id) return j.get();
        return nullptr;
    }
    bool Jobs::busy(const std::string &take) const
    {
        return std::any_of(mJobs.begin(), mJobs.end(), [&](const auto &j) { return !j->finished() && j->take == take; });
    }
    bool Jobs::anyFor(const std::string &take, const std::string &op, const std::string &target) const
    {
        return std::any_of(mJobs.begin(), mJobs.end(), [&](const auto &j) { return !j->finished() && j->take == take && j->op == op && j->target == target; });
    }
    void Jobs::renameTake(const std::string &from, const std::string &to) { for (const auto &j : mJobs) if (j->take == from) j->take = to; }

    void Jobs::tick()
    {
        if (mHeld || mClosing) return;
        const uint64_t now = monotonicNs();
        const auto taken = [&](const Job &me) { return std::any_of(mJobs.begin(), mJobs.end(), [&](const auto &j) { return j.get() != &me && j->active() && j->take == me.take; }); };
        const auto crowded = [&] { return std::any_of(mJobs.begin(), mJobs.end(), [](const auto &j) { return j->active() && !j->follow; }); };
        for (size_t i = 0; i < mJobs.size(); ++i)
        {
            Job &j = *mJobs[i];
            if (j.state != "queued" && !(j.state == "retrying" && now >= j.retryAt)) continue;
            if (taken(j) || (!j.follow && (mRecording || crowded()))) continue;
            start(j);
        }
    }
    void Jobs::start(Job &j)
    {
        svc::Record r;
        r.name = j.op;
        r.fields = j.args;
        if (j.op == "copy")
        {
            r.fields.emplace_back("follow", j.follow ? "true" : "false");
            r.fields.emplace_back("check", j.check ? "true" : "false");
        }
        SpawnPlan p;
        p.out = p.group = true;
        p.nice = 10;
        j.buffer.clear();
        j.frames = j.total = 0;
        j.fps = 0;
        j.checked = false;
        j.error.clear();
        std::string error;
        if (!spawn({"/proc/self/exe", "--worker", svc::formatRecord(r)}, p, j.child, error)) { fail(j, error); return; }
        ::fcntl(j.child.out, F_SETFL, O_NONBLOCK);
        j.state = j.op == "check" ? "checking" : "running";
        const int id = j.id;
        mSvc.addFd(j.child.out, POLLIN, [this, id](short) { if (Job *k = find(id)) readable(*k); });
        save();
        mNotify(j, "started");
    }
    void Jobs::readable(Job &j)
    {
        char b[8192];
        for (;;)
        {
            const ssize_t n = ::read(j.child.out, b, sizeof b);
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && errno == EAGAIN) return;
            if (n <= 0) break;
            j.buffer.append(b, (size_t)n);
            for (size_t at; (at = j.buffer.find('\n')) != std::string::npos;)
            {
                const std::string l = j.buffer.substr(0, at);
                j.buffer.erase(0, at + 1);
                line(j, l);
            }
        }
        ended(j);
    }
    void Jobs::line(Job &j, const std::string &l)
    {
        svc::Record r;
        if (!svc::parseRecord(l, r)) return;
        if (r.name == "progress")
        {
            j.frames = (uint64_t)r.number("frames"); j.total = (uint64_t)r.number("total"); j.fps = r.number("fps");
            mNotify(j, "progress");
        }
        else if (r.name == "note") j.note = r.text("text");
        else if (r.name == "failed") j.error = r.text("error");
        else if (r.name == "copied")
        {
            j.bytes = (uint64_t)r.number("bytes");
            if ((uint64_t)r.number("frames")) j.frames = j.total = (uint64_t)r.number("frames");
            if (j.check) { j.state = "checking"; j.frames = 0; save(); }
            mNotify(j, "copied");
        }
        else if (r.name == "checked")
        {
            j.checked = true;
            j.checkOk = r.flag("ok"); j.checkFrames = (uint64_t)r.number("frames"); j.checkDetail = r.text("detail");
            if (!j.checkOk) j.error = "the copy is not the same: " + j.checkDetail;
        }
    }
    void Jobs::ended(Job &j)
    {
        mSvc.removeFd(j.child.out);
        int code = 0;
        // its output is closed, so it is ending; one that is not gets no more time
        if (!waitChild(j.child.pid, 1000, code)) { endChild(j.child.pid, true); code = 128 + SIGKILL; }
        ::kill(-j.child.pid, SIGKILL);  // a coder it may have left
        j.child.closeAll();
        j.child.pid = -1;
        if (!j.arg("out").empty()) ::unlink((j.arg("out") + ".part").c_str());
        if (j.cancelled) { j.state = "cancelled"; save(); mNotify(j, "cancelled"); return; }
        if (j.checked) mNotify(j, "verified");
        if (code == 0) { j.state = "done"; j.frames = j.total = std::max(j.frames, j.total); save(); mNotify(j, "done"); return; }
        fail(j, !j.error.empty() ? j.error : "the worker ended: " + exitText(code));
    }
    void Jobs::fail(Job &j, const std::string &why)
    {
        j.error = why;
        if (j.op == "check" && !j.arg("codec").empty()) j.op = "copy";  // it was a copy that load() found already made
        j.follow = false;  // the next attempt reads a finished file
        if (j.attempt >= kAttempts || j.op == "check")  // the same check again gives the same answer
        {
            j.state = "failed";
            save();
            mNotify(j, "failed");
            return;
        }
        j.retryAt = monotonicNs() + (uint64_t)retryMs * 1000000ull * (uint64_t)j.attempt;
        ++j.attempt;
        j.state = "retrying";
        save();
        mNotify(j, "retry");
    }

    bool Jobs::cancel(int id, std::string &error)
    {
        Job *j = find(id);
        if (!j) { error = "id: there is no job " + std::to_string(id); return false; }
        if (j->finished()) { error = "job " + std::to_string(id) + " is " + j->state + " already"; return false; }
        if (j->active())  // ended() does the rest when its output closes
        {
            j->cancelled = true;
            ::kill(-j->child.pid, SIGKILL);
            return true;
        }
        j->state = "cancelled";
        save();
        mNotify(*j, "cancelled");
        return true;
    }
    bool Jobs::retry(int id, std::string &error)
    {
        Job *j = find(id);
        if (!j) { error = "id: there is no job " + std::to_string(id); return false; }
        if (j->state != "failed" && j->state != "cancelled") { error = "job " + std::to_string(id) + " is " + j->state + ", only a failed or cancelled one runs again"; return false; }
        if (::access(j->arg("src").c_str(), F_OK) != 0) { error = "its source is gone: " + j->arg("src"); return false; }
        j->state = "queued"; j->attempt = 1; j->cancelled = false; j->error.clear(); j->follow = false;
        save();
        return true;
    }
    void Jobs::clear() { mJobs.erase(std::remove_if(mJobs.begin(), mJobs.end(), [](const auto &j) { return j->finished(); }), mJobs.end()); save(); }
    void Jobs::hold(bool on)
    {
        mHeld = on;
        for (const auto &j : mJobs) if (j->active() && j->child.pid > 0) ::kill(-j->child.pid, on ? SIGSTOP : SIGCONT);
    }
    void Jobs::shutdown()
    {
        if (mClosing) return;
        mClosing = true;
        for (const auto &j : mJobs)
            if (j->active() && j->child.pid > 0)
            {
                mSvc.removeFd(j->child.out);
                ::kill(-j->child.pid, SIGKILL);
                int code;
                waitChild(j->child.pid, -1, code);
                j->child.closeAll();
                j->child.pid = -1;
                if (!j->arg("out").empty()) ::unlink((j->arg("out") + ".part").c_str());
            }
        save();  // "running" is false now: an orderly stop is not an attempt
    }
}
}
