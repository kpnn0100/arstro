/*
 *  arstro::rt — real-time rights for your own thread, and the table that says who gets what
 *  (R-GUARD-5, R-GUARD-6, R-GUARD-8). Header only, Linux only, needs nothing else of synos.
 *
 *      #include "rt/Rt.h"
 *      // first thing in the thread, never inside the audio callback (it reads files, it allocates):
 *      const arstro::rt::Grant g = arstro::rt::promote(arstro::rt::Role::Clock, "clock");
 *      if (!g.granted) report(g.reason);      // and carry on: nothing here is ever fatal
 *      arstro::rt::pinTo(arstro::rt::readCores().of(arstro::rt::Role::Clock));
 *
 *  CMake: target_link_libraries(<you> PRIVATE synos_rt), or add guard/include to your include path.
 *
 *  THREAD NAMES. synos-guard finds a thread's role by its name: `<role>` or `<role>:<who>`
 *  ("audio:solaris", 15 characters at most). promote(role, who) sets it; nameThread() alone does too.
 */
#pragma once
#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <pthread.h>
#include <sched.h>
#include <string>
#include <sys/mman.h>
#include <sys/resource.h>
#include <vector>

namespace arstro
{
namespace rt
{
    enum class Role { Irq, Audio, Clock, Midi, Compositor, Video, App, Background };
    enum class Policy { Fifo, Normal, Idle };
    /** AudioFirst: one audio core. Rest: every core that is not kept for audio. */
    enum class Place { Audio, AudioFirst, Fast, Ui, Video, Rest, Small };

    struct RoleSpec
    {
        Role role;
        const char *name;   // in commands, in the model and in thread names
        Policy policy;
        int priority;       // FIFO only
        int nice;           // Normal only
        Place place;
        const char *what;   // the design's words (docs/synos, "Real-time budgets")
    };

    /** The table. In the order of Role. */
    inline constexpr RoleSpec kRoles[] = {
        {Role::Irq, "irq", Policy::Fifo, 90, 0, Place::Audio, "Sound card interrupt (USB, I2S)"},
        {Role::Audio, "audio", Policy::Fifo, 80, 0, Place::Audio, "Audio graph and every app's audio thread"},
        {Role::Clock, "clock", Policy::Fifo, 75, 0, Place::AudioFirst, "synos-clock"},
        {Role::Midi, "midi", Policy::Fifo, 70, 0, Place::Fast, "MIDI and control input"},
        {Role::Compositor, "compositor", Policy::Fifo, 20, 0, Place::Ui, "Shell: touch input and compositor"},
        {Role::Video, "video", Policy::Normal, 0, -10, Place::Video, "Video capture and encode"},
        {Role::App, "app", Policy::Normal, 0, 0, Place::Rest, "App screens"},
        {Role::Background, "background", Policy::Idle, 0, 0, Place::Small, "Background: packages, files, network"},
    };
    inline const RoleSpec &spec(Role r) { return kRoles[(int)r]; }
    inline const RoleSpec *findRole(const std::string &name)
    {
        for (const RoleSpec &s : kRoles) if (name == s.name) return &s;
        return nullptr;
    }

    // ── cores ────────────────────────────────────────────────────────────────────────────────
    using CpuList = std::vector<int>;

    /** "0-3,6" -> 0 1 2 3 6. False when it is not such a list. An empty text is an empty list. */
    inline bool parseCpus(const std::string &in, CpuList &out)
    {
        out.clear();
        size_t i = 0;
        const auto num = [&](int &v) {
            if (i >= in.size() || !std::isdigit((unsigned char)in[i])) return false;
            for (v = 0; i < in.size() && std::isdigit((unsigned char)in[i]); ++i) if ((v = v * 10 + (in[i] - '0')) >= CPU_SETSIZE) return false;
            return true;
        };
        while (i < in.size())
        {
            int a = 0, b = 0;
            if (!num(a)) return false;
            b = a;
            if (i < in.size() && in[i] == '-') { ++i; if (!num(b) || b < a) return false; }
            for (int c = a; c <= b; ++c) out.push_back(c);
            if (i == in.size()) break;
            if (in[i++] != ',' || i == in.size()) return false;
        }
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
        return true;
    }
    inline std::string formatCpus(const CpuList &l)
    {
        std::string o;
        for (size_t i = 0, j; i < l.size(); i = j)
        {
            for (j = i + 1; j < l.size() && l[j] == l[j - 1] + 1; ++j) {}
            o += (o.empty() ? "" : ",") + std::to_string(l[i]);
            if (j - i > 1) o += "-" + std::to_string(l[j - 1]);
        }
        return o;
    }
    inline CpuList without(const CpuList &a, const CpuList &b)
    {
        CpuList o;
        for (int c : a) if (std::find(b.begin(), b.end(), c) == b.end()) o.push_back(c);
        return o;
    }

    struct Cores
    {
        CpuList online, isolated;
        CpuList audio, fast, small, rest;   // never empty when `online` is not
        CpuList ui, video;                  // the screen's and the camera's; empty: the fast ones
        std::vector<int> capacity;          // by core number; 0 = the kernel does not say
        bool mixed = false;                 // fast and small cores (big.LITTLE)
        bool kept = false;                  // the audio cores are for audio alone

        const CpuList first() const { return audio.empty() ? audio : CpuList{audio.front()}; }
        CpuList of(Place p) const
        {
            switch (p)
            {
            case Place::Audio: return audio;
            case Place::AudioFirst: return kept ? first() : audio;
            case Place::Fast: return fast;
            case Place::Ui: return ui.empty() ? fast : ui;
            case Place::Video: return video.empty() ? fast : video;
            case Place::Small: return small;
            case Place::Rest: break;
            }
            return rest;
        }
        CpuList of(Role r) const { return of(spec(r).place); }
    };

    /** Which cores are for what. `choice`: "auto", "none", or a list ("6-7"). */
    inline void chooseCores(Cores &c, const std::string &choice = "auto")
    {
        int top = 0;
        const auto cap = [&](int cpu) { return cpu < (int)c.capacity.size() ? c.capacity[(size_t)cpu] : 0; };
        for (int cpu : c.online) top = std::max(top, cap(cpu));
        CpuList big;
        for (int cpu : c.online) if (cap(cpu) * 4 >= top * 3) big.push_back(cpu);
        CpuList little = without(c.online, big);
        c.mixed = !little.empty();
        if (!c.mixed) little = c.online;

        CpuList keep, asked;
        if (choice != "auto" && choice != "none" && parseCpus(choice, asked))
        {
            for (int cpu : asked) if (std::find(c.online.begin(), c.online.end(), cpu) != c.online.end()) keep.push_back(cpu);
        }
        else if (choice != "none")
        {
            for (int cpu : c.isolated) if (std::find(c.online.begin(), c.online.end(), cpu) != c.online.end()) keep.push_back(cpu);
            if (keep.empty() && c.mixed && big.size() >= 2) keep.assign(big.end() - (big.size() >= 4 ? 2 : 1), big.end());
        }
        if (keep.size() >= c.online.size()) keep.clear();   // nothing would be left for the rest
        c.kept = !keep.empty();
        c.rest = without(c.online, keep);
        c.audio = c.kept ? keep : big;
        c.fast = without(big, keep);
        if (c.fast.empty()) c.fast = c.rest;
        c.small = without(little, keep);
        if (c.small.empty()) c.small = c.rest;
    }

    /** The same cores while the machine is for one thing (R-GUARD-20): one fast core stays the screen's, the other fast
     *  ones are the sound's, the camera's, or shared out between both; all the rest is for everything else. With fewer
     *  than two fast cores there is nothing to share out: unchanged. */
    inline Cores focusOn(const Cores &was, bool audio, bool video)
    {
        CpuList fast = was.audio;
        for (int c : was.fast) if (std::find(fast.begin(), fast.end(), c) == fast.end()) fast.push_back(c);
        std::sort(fast.begin(), fast.end());
        if ((!audio && !video) || fast.size() < 2) return was;
        Cores c = was;
        const CpuList free = was.kept ? without(was.fast, was.audio) : fast;
        c.ui = {free.empty() ? fast.front() : free.front()};
        const CpuList work = without(fast, c.ui);
        c.rest = without(was.online, work);
        c.small = without(c.rest, c.ui);
        if (c.small.empty()) c.small = c.rest;
        c.kept = true;
        c.audio = c.video = work;
        if (audio && video && work.size() >= 2)
        {
            // The sound first: the cores it always had, else the larger half. The coder has the others and the small ones.
            c.audio = without(was.audio, c.ui);
            if (!was.kept || without(work, c.audio).empty()) c.audio.assign(work.end() - (long)((work.size() + 1) / 2), work.end());
            c.video = without(work, c.audio);
            for (int s : c.small) if (std::find(c.ui.begin(), c.ui.end(), s) == c.ui.end()) c.video.push_back(s);
            std::sort(c.video.begin(), c.video.end());
        }
        else if (audio) c.video = c.small;
        c.fast = audio ? c.audio : c.ui;   // MIDI goes with what is played
        return c;
    }

    inline Cores readCores(const std::string &root = "", const std::string &choice = "auto")
    {
        const std::string dir = root + "/sys/devices/system/cpu/";
        const auto line = [](const std::string &path) { std::ifstream f(path); std::string s; std::getline(f, s); return s; };
        Cores c;
        parseCpus(line(dir + "online"), c.online);
        parseCpus(line(dir + "isolated"), c.isolated);
        for (int cpu : c.online)
        {
            c.capacity.resize((size_t)cpu + 1, 0);
            c.capacity[(size_t)cpu] = std::atoi(line(dir + "cpu" + std::to_string(cpu) + "/cpu_capacity").c_str());
        }
        chooseCores(c, choice);
        return c;
    }

    // ── your own thread ──────────────────────────────────────────────────────────────────────
    struct Grant
    {
        bool granted = false;
        std::string reason;     // empty when granted
    };

    inline std::string needFifo(long limit, int need)
    {
        return "real-time priority " + std::to_string(need) + " needs RLIMIT_RTPRIO " + std::to_string(need) + " and it is " + std::to_string(limit) +
               " (join the group synos and log in again)";
    }
    inline std::string needNice(long limit, int nice)
    {
        return "nice " + std::to_string(nice) + " needs RLIMIT_NICE " + std::to_string(20 - nice) + " and it is " + std::to_string(limit) +
               " (join the group synos and log in again)";
    }
    /** The limit allows it and the kernel still says EPERM. */
    inline std::string refusedAnyway(int error)
    {
        return error == EPERM ? "the kernel refused real-time priority although the limit allows it: it has RT_GROUP_SCHED on (start it with rt_group_sched=0), or a sandbox forbids it"
                              : std::string("the kernel refused: ") + std::strerror(error);
    }

    /** Name the calling thread `<role>` or `<role>:<who>`, cut at 15 characters. */
    inline void nameThread(Role r, const std::string &who = "")
    {
        const std::string n = (std::string(spec(r).name) + (who.empty() ? "" : ":" + who)).substr(0, 15);
        ::pthread_setname_np(::pthread_self(), n.c_str());
    }

    /** Give the calling thread its role's policy and priority. What it starts later does not inherit
     *  them. Not granted: the thread runs on exactly as it was. */
    inline Grant promote(Role r, const std::string &who = "")
    {
        const RoleSpec &s = spec(r);
        if (!who.empty()) nameThread(r, who);
        rlimit lim{};
        sched_param p{};
        if (s.policy == Policy::Fifo)
        {
            p.sched_priority = s.priority;
            if (::sched_setscheduler(0, SCHED_FIFO | SCHED_RESET_ON_FORK, &p) == 0) return {true, ""};
            const int e = errno;
            ::getrlimit(RLIMIT_RTPRIO, &lim);
            if (e == EPERM && lim.rlim_cur < (rlim_t)s.priority) return {false, needFifo((long)lim.rlim_cur, s.priority)};
            return {false, refusedAnyway(e)};
        }
        // Once asked for, "reset on fork" cannot be taken back without a privilege: keep the flag.
        const int now = ::sched_getscheduler(0), flag = now < 0 ? 0 : now & SCHED_RESET_ON_FORK;
        const int policy = s.policy == Policy::Idle ? SCHED_IDLE : SCHED_OTHER;
        if ((now & ~SCHED_RESET_ON_FORK) != policy && ::sched_setscheduler(0, policy | flag, &p) != 0)
            return {false, std::string("the kernel refused: ") + std::strerror(errno)};
        if (s.policy == Policy::Normal && ::setpriority(PRIO_PROCESS, 0, s.nice) != 0)
        {
            const int e = errno;
            ::getrlimit(RLIMIT_NICE, &lim);
            return {false, e == EACCES || e == EPERM ? needNice((long)lim.rlim_cur, s.nice) : std::string("the kernel refused: ") + std::strerror(e)};
        }
        return {true, ""};
    }

    /** Keep the calling thread on these cores. An empty list changes nothing and is granted. */
    inline Grant pinTo(const CpuList &cores)
    {
        if (cores.empty()) return {true, ""};
        cpu_set_t set;
        CPU_ZERO(&set);
        for (int c : cores) if (c >= 0 && c < CPU_SETSIZE) CPU_SET(c, &set);
        if (::sched_setaffinity(0, sizeof set, &set) == 0) return {true, ""};
        return {false, "cores " + formatCpus(cores) + ": " + std::strerror(errno)};
    }

    /** A thread that carries the sound or the pictures, at its start: every core is open to it again (it may come from a
     *  thread the guard keeps on the small ones), then its name, by which the guard knows it (R-GUARD-20). */
    inline void beginWork(Role r, const std::string &who)
    {
        cpu_set_t all;
        std::memset(&all, 0xff, sizeof all);
        ::sched_setaffinity(0, sizeof all, &all);
        nameThread(r, who);
    }

    /** Lock all memory of the process, now and later, into RAM. Only with no limit: under a limit the
     *  call may succeed and a later malloc would then FAIL when the limit is reached. */
    inline Grant lockMemory()
    {
        rlimit lim{};
        ::getrlimit(RLIMIT_MEMLOCK, &lim);
        if (lim.rlim_cur != RLIM_INFINITY)
            return {false, "locking memory needs RLIMIT_MEMLOCK unlimited and it is " + std::to_string(lim.rlim_cur / 1024) + " KiB (join the group synos and log in again)"};
        if (::mlockall(MCL_CURRENT | MCL_FUTURE) == 0) return {true, ""};
        return {false, std::string("mlockall: ") + std::strerror(errno)};
    }
}
}
