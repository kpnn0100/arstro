#include "Keeper.h"
#include "svc/Codec.h"
#include "svc/Paths.h"
#include <fcntl.h>
#include <sstream>
#include <unistd.h>

namespace arstro
{
namespace guard
{
    std::string Outcome::reason() const
    {
        std::string o;
        for (const auto *l : {&denied, &notes}) for (const std::string &s : *l) o += (o.empty() ? "" : "; ") + s;
        return o;
    }

    static bool writeAll(int fd, const std::string &s)
    {
        for (size_t at = 0; at < s.size();)
        {
            const ssize_t n = ::write(fd, s.data() + at, s.size() - at);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;
            at += (size_t)n;
        }
        return true;
    }

    /** Write beside, sync, rename. No file at all when nothing is held. */
    bool Keeper::save(std::string &error) const
    {
        if (!holds())
        {
            if (::unlink(mFile.c_str()) == 0 || errno == ENOENT) return true;
            error = mFile + ": " + std::strerror(errno);
            return false;
        }
        const std::string dir = mFile.substr(0, mFile.rfind('/')), part = mFile + ".new";
        if (!svc::makeDirs(dir, error)) return false;
        std::string s;
        const auto line = [&](const char *name, const svc::Pairs &fields) {
            svc::Record r;
            r.name = name;
            for (const auto &f : fields) r.fields.push_back({f.first, f.second.text});
            s += svc::formatRecord(r) + "\n";
        };
        line("boot", {{"id", mMachine.bootId()}});
        for (const HeldPolicy &p : mPolicies) line("policy", {{"id", p.id}, {"was", p.was}, {"energy", p.energy}, {"set", p.set}});
        for (const HeldThread &t : mThreads)
            line("thread", {{"pid", t.pid}, {"tid", t.tid}, {"started", t.started}, {"who", t.who},
                            {"policy", t.was.policy}, {"priority", t.was.priority}, {"nice", t.was.nice}, {"cpus", t.was.cpus},
                            {"set_policy", t.set.policy}, {"set_priority", t.set.priority}, {"set_nice", t.set.nice}, {"set_cpus", t.set.cpus}});
        const int fd = ::open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        bool ok = fd >= 0 && writeAll(fd, s) && ::fsync(fd) == 0;
        if (!ok) error = part + ": " + std::strerror(errno);
        if (fd >= 0) ::close(fd);
        if (ok && ::rename(part.c_str(), mFile.c_str()) != 0) { ok = false; error = mFile + ": " + std::strerror(errno); }
        if (!ok) { ::unlink(part.c_str()); return false; }
        if (const int d = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); d >= 0) { ::fsync(d); ::close(d); }
        return true;
    }

    /** Write, then read back: the kernel may take a write and choose otherwise. */
    bool Keeper::writeSysfs(const std::string &path, const std::string &value, std::string &error) const
    {
        const int fd = ::open(path.c_str(), O_WRONLY | O_TRUNC | O_CLOEXEC);
        const bool ok = fd >= 0 && writeAll(fd, value + "\n");
        const int e = errno;
        if (fd >= 0) ::close(fd);
        if (!ok) { error = path + ": " + (e == EACCES || e == EPERM ? "not writable for this user (join the group synos)" : std::strerror(e)); return false; }
        const std::string now = readLine(path);
        if (now == value) return true;
        error = path + ": the kernel kept '" + now + "' and did not take '" + value + "'";
        return false;
    }

    bool Keeper::restore(const HeldPolicy &p, Outcome &o)
    {
        const std::string dir = mMachine.path("/sys/devices/system/cpu/cpufreq/" + p.id + "/");
        const std::string now = readLine(dir + "scaling_governor");
        std::string error;
        if (now.empty()) { o.notes.push_back(p.id + ": is gone"); return true; }
        if (now != p.was)
        {
            if (now != p.set) { o.notes.push_back(p.id + ": something else set it to " + now + " meanwhile, so it stays"); return true; }
            if (!writeSysfs(dir + "scaling_governor", p.was, error)) { o.denied.push_back(error); return false; }
        }
        // Some drivers tie the energy preference to the governor and do not bring the old one back.
        if (!p.energy.empty() && readLine(dir + "energy_performance_preference") != p.energy && !writeSysfs(dir + "energy_performance_preference", p.energy, error))
            o.denied.push_back(error);
        ++o.done;
        return true;
    }

    bool Keeper::restore(const HeldThread &t, Outcome &o)
    {
        Thread now;
        if (!readThread(mMachine, t.pid, t.tid, now) || now.started != t.started) return true;   // it ended; the id may be another's
        const bool scheduleWas = now.is.sameSchedule(t.was), cpusWas = now.is.cpus == t.was.cpus;
        if (scheduleWas && cpusWas) return true;
        // Each half is ours or as before: a kill between the two halves leaves one of each.
        if ((!scheduleWas && !now.is.sameSchedule(t.set)) || (!cpusWas && now.is.cpus != t.set.cpus))
        {
            o.notes.push_back(t.who + ": something else changed it meanwhile, so it stays");
            return true;
        }
        now.program = t.who.substr(0, t.who.find('/'));
        const Applied a = change(mMachine, mSetter, now, t.was, false);
        if (a.denied.empty()) { ++o.done; return true; }
        o.denied.insert(o.denied.end(), a.denied.begin(), a.denied.end());
        return false;
    }

    Outcome Keeper::recover()
    {
        Outcome o;
        std::string all, error;
        if (!readFile(mFile, all)) return o;
        std::istringstream in(all);
        bool sameBoot = false;
        for (std::string l; std::getline(in, l);)
        {
            svc::Record r;
            if (!svc::parseRecord(l, r)) continue;
            const auto num = [&](const char *k) { return (int)r.number(k); };
            if (r.name == "boot") sameBoot = r.text("id") == mMachine.bootId();
            else if (r.name == "policy" && r.text("id").compare(0, 6, "policy") == 0 && r.text("id").find('/') == std::string::npos)
                mPolicies.push_back({r.text("id"), r.text("was"), r.text("energy"), r.text("set")});
            else if (r.name == "thread")
            {
                HeldThread t;
                t.pid = num("pid"); t.tid = num("tid"); t.started = std::strtoull(r.text("started").c_str(), nullptr, 10); t.who = r.text("who");
                t.was = {num("policy"), num("priority"), num("nice"), r.text("cpus")};
                t.set = {num("set_policy"), num("set_priority"), num("set_nice"), r.text("set_cpus")};
                mThreads.push_back(t);
            }
        }
        if (!sameBoot)
        {
            // The kernel started fresh: its values are the machine's own again, and the ids are other threads.
            mPolicies.clear();
            mThreads.clear();
            o.notes.push_back("the machine restarted since, so there was nothing to put back");
        }
        const auto policies = mPolicies;
        mPolicies.clear();
        for (const HeldPolicy &p : policies) if (!restore(p, o)) mPolicies.push_back(p);
        const Outcome t = restoreThreads();
        o.done += t.done;
        o.denied.insert(o.denied.end(), t.denied.begin(), t.denied.end());
        o.notes.insert(o.notes.end(), t.notes.begin(), t.notes.end());
        if (!save(error)) o.denied.push_back(error);
        return o;
    }

    Outcome Keeper::governors(const std::function<std::string(const FreqPolicy &)> &want)
    {
        Outcome o;
        for (const FreqPolicy &p : mMachine.policies())
        {
            const std::string to = want(p);
            auto held = std::find_if(mPolicies.begin(), mPolicies.end(), [&](const HeldPolicy &h) { return h.id == p.id; });
            std::string error;
            if (to.empty())
            {
                if (held == mPolicies.end()) continue;
                const HeldPolicy h = *held;
                if (!restore(h, o)) continue;
                mPolicies.erase(held);
                if (!save(error)) o.denied.push_back(error);
                continue;
            }
            if (p.governor == to) { ++o.done; continue; }
            if (!p.governors.empty() && std::find(p.governors.begin(), p.governors.end(), to) == p.governors.end())
            {
                std::string have;
                for (const std::string &g : p.governors) have += (have.empty() ? "" : " ") + g;
                o.denied.push_back(p.id + ": has no governor '" + to + "' (it has: " + have + ")");
                continue;
            }
            if (!p.writable)
            {
                o.denied.push_back(p.id + ": scaling_governor is not writable for this user (join the group synos)");
                continue;
            }
            const std::vector<HeldPolicy> before = mPolicies;
            if (held == mPolicies.end()) mPolicies.push_back({p.id, p.governor, p.energy, to});
            else held->set = to;
            // The old value is on disk before the new one is in the kernel, or nothing changes.
            if (!save(error)) { mPolicies = before; o.denied.push_back(p.id + ": left alone, because the old governor could not be noted down: " + error); continue; }
            if (!writeSysfs(mMachine.path("/sys/devices/system/cpu/cpufreq/" + p.id + "/scaling_governor"), to, error))
            {
                mPolicies = before;
                o.denied.push_back(error);
                if (!save(error)) o.denied.push_back(error);
                continue;
            }
            ++o.done;
        }
        return o;
    }

    Outcome Keeper::threads(const std::vector<Thread> &list, const rt::Cores &cores)
    {
        Outcome o;
        for (const Thread &t : list)
        {
            if (!t.role) continue;
            const std::pair<int, uint64_t> key{t.tid, t.started};
            if (std::find(mTried.begin(), mTried.end(), key) != mTried.end()) continue;
            mTried.push_back(key);
            const Attributes to = wanted(*t.role, cores, t.is);
            if (t.is.sameSchedule(to) && t.is.cpus == to.cpus) { ++o.done; continue; }
            std::string error;
            mThreads.push_back({t.pid, t.tid, t.started, t.program + "/" + t.name, t.is, to});
            if (!save(error))
            {
                mThreads.pop_back();
                o.denied.push_back(t.program + "/" + t.name + ": left alone, because its old state could not be noted down: " + error);
                continue;
            }
            const Applied a = change(mMachine, mSetter, t, to, true);
            o.denied.insert(o.denied.end(), a.denied.begin(), a.denied.end());
            // What it really has now, which is less than asked when a step was denied.
            Thread now;
            if (a.changed && readThread(mMachine, t.pid, t.tid, now) && now.started == t.started) mThreads.back().set = now.is;
            else mThreads.pop_back();
            if (!save(error)) o.denied.push_back(error);
            if (a.denied.empty()) ++o.done;
        }
        return o;
    }

    Outcome Keeper::restoreThreads()
    {
        Outcome o;
        std::string error;
        const auto threads = mThreads;
        mThreads.clear();
        mTried.clear();
        for (const HeldThread &t : threads) if (!restore(t, o)) mThreads.push_back(t);
        if (!save(error)) o.denied.push_back(error);
        return o;
    }
}
}
