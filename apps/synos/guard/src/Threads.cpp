#include "Threads.h"
#include <map>
#include <sys/resource.h>

namespace arstro
{
namespace guard
{
    std::string policyName(int p)
    {
        switch (p)
        {
        case SCHED_OTHER: return "normal";
        case SCHED_FIFO: return "fifo";
        case SCHED_RR: return "rr";
        case SCHED_BATCH: return "batch";
        case SCHED_IDLE: return "idle";
        case 6: return "deadline";
        }
        return "policy" + std::to_string(p);
    }
    std::string describe(const Attributes &a)
    {
        std::string o = policyName(a.policy);
        if (a.policy == SCHED_FIFO || a.policy == SCHED_RR) o += " " + std::to_string(a.priority);
        else if (a.policy == SCHED_OTHER && a.nice) o += " nice " + std::to_string(a.nice);
        return o;
    }

    bool readThread(const Machine &m, int pid, int tid, Thread &t)
    {
        const std::string dir = m.path("/proc/" + std::to_string(pid) + "/task/" + std::to_string(tid));
        std::string stat, status;
        if (!readFile(dir + "/stat", stat) || !readFile(dir + "/status", status)) return false;
        // "tid (name) S ..." — the name may hold spaces and brackets, so count from the last ')'.
        const size_t open = stat.find('('), close = stat.rfind(')');
        if (open == std::string::npos || close == std::string::npos || close < open) return false;
        const std::vector<std::string> f = words(stat.substr(close + 1));   // f[0] is field 3
        if (f.size() < 39) return false;
        t.pid = pid;
        t.tid = tid;
        t.name = stat.substr(open + 1, close - open - 1);
        t.is.nice = std::atoi(f[16].c_str());
        t.started = std::strtoull(f[19].c_str(), nullptr, 10);
        t.lastCore = std::atoi(f[36].c_str());
        t.is.priority = std::atoi(f[37].c_str());
        t.is.policy = std::atoi(f[38].c_str());
        const size_t at = status.find("Cpus_allowed_list:");
        const std::vector<std::string> w = at == std::string::npos ? std::vector<std::string>{} : words(status.substr(at + 18, status.find('\n', at) - at - 18));
        t.is.cpus = w.empty() ? "" : w[0];
        return true;
    }

    static bool starts(const std::string &s, const char *with) { return s.compare(0, std::strlen(with), with) == 0; }

    static const rt::RoleSpec *roleOf(const Thread &t, bool bundle)
    {
        if (const rt::RoleSpec *r = rt::findRole(t.name.substr(0, t.name.find(':')))) return r;
        if (starts(t.name, "data-loop") || starts(t.name, "pw-data-loop")) return &rt::spec(rt::Role::Audio);   // PipeWire's own
        if (t.tid != t.pid) return nullptr;
        if (t.program == "synos-shell") return &rt::spec(rt::Role::Compositor);
        if (t.program == "synos-pm") return &rt::spec(rt::Role::Background);
        if (bundle || starts(t.program, "synos-app-")) return &rt::spec(rt::Role::App);
        return nullptr;
    }

    static std::vector<Thread> find(const Machine &m, bool family)
    {
        std::vector<Thread> o;
        enum class Kin { Other, App, Video, Worker };
        struct Process { int parent = 0; std::string program; Kin kin = Kin::Other; bool ours = false; };
        std::map<int, Process> all;
        for (const std::string &p : listDir(m.path("/proc")))
        {
            const int pid = std::atoi(p.c_str());
            if (pid <= 0) continue;
            const std::string dir = m.path("/proc/" + p);
            std::string cmd;
            if (!readFile(dir + "/cmdline", cmd)) continue;
            Thread t;
            if (cmd.empty())
            {
                // A kernel thread. "irq/57-xhci-hcd", "irq/33-snd_hda": only the ones that carry sound.
                const std::string name = readLine(dir + "/comm");
                bool sound = false;
                for (const char *k : {"snd", "hda", "i2s", "xhci", "dwc3"}) sound = sound || name.find(k) != std::string::npos;
                if (!starts(name, "irq/") || !sound || !readThread(m, pid, pid, t)) continue;
                t.program = "kernel";
                t.role = &rt::spec(rt::Role::Irq);
                o.push_back(t);
                continue;
            }
            const std::string path = cmd.substr(0, cmd.find('\0'));
            const std::string program = path.substr(path.rfind('/') + 1);
            const bool bundle = path.find("/synos/apps/") != std::string::npos;
            if (family)
            {
                std::string stat;
                Process q;
                if (readFile(dir + "/stat", stat) && stat.rfind(')') != std::string::npos)
                    if (const std::vector<std::string> f = words(stat.substr(stat.rfind(')') + 1)); f.size() > 1) q.parent = std::atoi(f[1].c_str());
                q.program = program;
                q.ours = bundle || starts(program, "synos-") || program == "pipewire";
                q.kin = bundle || starts(program, "synos-app-") ? Kin::App : cmd.find(std::string("\0--worker\0", 10)) != std::string::npos ? Kin::Worker : program == "synos-video" ? Kin::Video : Kin::Other;
                all[pid] = q;
            }
            if (!bundle && !starts(program, "synos-") && program != "pipewire") continue;
            for (const std::string &tid : listDir(dir + "/task"))
            {
                Thread one;
                if (!readThread(m, pid, std::atoi(tid.c_str()), one)) continue;   // it just ended
                one.program = program;
                one.role = roleOf(one, bundle);
                o.push_back(one);
            }
        }
        for (const auto &e : all)
        {
            if (e.second.ours) continue;
            // Whose child is it? The nearest of ours above it says; a job of synos-video is itself (its argv is /proc/self/exe).
            Kin kin = Kin::Other;
            int at = e.first;
            for (int up = 0; up < 32 && kin == Kin::Other; ++up)
            {
                const auto p = all.find(at);
                if (p == all.end() || (p->second.ours && p->second.kin == Kin::Other)) break;
                kin = p->second.kin;
                at = p->second.parent;
            }
            if (kin == Kin::Worker)
            {
                const auto p = all.find(at);
                if (p == all.end() || p->second.kin != Kin::Video) kin = Kin::Other;   // another program's --worker
            }
            if (kin == Kin::Other) continue;
            for (const std::string &tid : listDir(m.path("/proc/" + std::to_string(e.first) + "/task")))
            {
                Thread one;
                if (!readThread(m, e.first, std::atoi(tid.c_str()), one)) continue;
                one.program = e.second.program;
                one.helper = true;
                one.role = kin == Kin::Video ? &rt::spec(rt::Role::Video) : kin == Kin::Worker ? &rt::spec(rt::Role::Background) : nullptr;
                o.push_back(one);
            }
        }
        return o;
    }
    std::vector<Thread> findThreads(const Machine &m) { return find(m, false); }
    std::vector<Thread> findFamily(const Machine &m) { return find(m, true); }

    int LinuxSetter::schedule(int tid, const Attributes &to)
    {
        const int now = ::sched_getscheduler(tid);
        if (now < 0) return errno;
        sched_param p{};
        p.sched_priority = to.priority;
        // A thread that asked for "reset on fork" keeps it: taking it away needs a privilege.
        if (::sched_setscheduler(tid, to.policy | (now & SCHED_RESET_ON_FORK), &p) != 0) return errno;
        if ((to.policy == SCHED_OTHER || to.policy == SCHED_BATCH))
        {
            errno = 0;
            const int nice = ::getpriority(PRIO_PROCESS, (id_t)tid);
            if (errno) return errno;
            if (nice != to.nice && ::setpriority(PRIO_PROCESS, (id_t)tid, to.nice) != 0) return errno;
        }
        return 0;
    }
    int LinuxSetter::cores(int tid, const std::string &cpus)
    {
        rt::CpuList l;
        if (!rt::parseCpus(cpus, l) || l.empty()) return EINVAL;
        cpu_set_t set;
        CPU_ZERO(&set);
        for (int c : l) CPU_SET(c, &set);
        return ::sched_setaffinity(tid, sizeof set, &set) == 0 ? 0 : errno;
    }

    Attributes aside(const rt::Cores &cores, const Thread &t)
    {
        Attributes a = t.is;
        const rt::CpuList &l = t.program == "synos-shell" ? cores.rest : cores.small;
        if (!l.empty()) a.cpus = rt::formatCpus(l);
        return a;
    }
    Attributes wanted(const rt::RoleSpec &role, const rt::Cores &cores, const Attributes &is)
    {
        Attributes a;
        a.policy = role.policy == rt::Policy::Fifo ? SCHED_FIFO : role.policy == rt::Policy::Idle ? SCHED_IDLE : SCHED_OTHER;
        a.priority = role.priority;
        a.nice = role.policy == rt::Policy::Normal ? role.nice : is.nice;
        a.cpus = rt::formatCpus(cores.of(role.role));
        if (a.cpus.empty()) a.cpus = is.cpus;
        return a;
    }

    Applied change(const Machine &m, Setter &s, const Thread &t, const Attributes &to, bool mustUndo)
    {
        Applied o;
        const std::string who = t.program + "/" + t.name + ": ";
        const auto why = [&](int e, const std::string &right) {
            if (e == ENOTSUP) return who + "a private root, so no real thread is touched";
            if (e == EPERM || e == EACCES) return who + (t.program == "kernel" ? "a kernel thread, which needs CAP_SYS_NICE" : right);
            return who + std::strerror(e);
        };
        if (!t.is.sameSchedule(to))
        {
            // Limits are those of the thread's own process: the kernel looks there, not at ours.
            const Limits l = m.limits(t.pid);
            const bool free = m.capability(kCapSysNice);
            // Leaving SCHED_IDLE, or lowering a nice value again, needs RLIMIT_NICE.
            const bool oneWay = to.policy == SCHED_IDLE || (to.policy == SCHED_OTHER && t.is.policy == SCHED_OTHER && to.nice > t.is.nice);
            // A priority that rtkit gave can be lowered by its owner, but raised again only within RLIMIT_RTPRIO.
            const bool wasRt = t.is.policy == SCHED_FIFO || t.is.policy == SCHED_RR;
            const bool lowers = wasRt && (to.policy != SCHED_FIFO || to.priority < t.is.priority);
            if (mustUndo && lowers && !free && l.rtprio < t.is.priority)
                o.denied.push_back(who + describe(to) + " could not be taken back: " + rt::needFifo(l.rtprio, t.is.priority));
            else if (mustUndo && oneWay && !free && l.nice < 20 - t.is.nice)
                o.denied.push_back(who + describe(to) + " could not be taken back: " + rt::needNice(l.nice, t.is.nice));
            else if (const int e = s.schedule(t.tid, to))
            {
                if (to.policy == SCHED_FIFO) o.denied.push_back(why(e, l.rtprio < to.priority ? rt::needFifo(l.rtprio, to.priority) : rt::refusedAnyway(e)));
                else o.denied.push_back(why(e, rt::needNice(l.nice, to.nice)));
            }
            else o.changed = true;
        }
        if (t.is.cpus != to.cpus)
        {
            if (const int e = s.cores(t.tid, to.cpus)) o.denied.push_back(why(e, "its cores can only be set by its owner or with CAP_SYS_NICE"));
            else o.changed = true;
        }
        return o;
    }
}
}
