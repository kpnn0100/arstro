/* arstro::rt: the role table against the design, core lists, core choice, and the calls on real threads of this test. */
#include "Threads.h"
#include "Jitter.h"
#include "Tree.h"
#include <sys/syscall.h>
#include <thread>
#include <sys/wait.h>
#include <sys/prctl.h>

using namespace arstro;

static std::string cpus(const rt::CpuList &l) { return rt::formatCpus(l); }

static void design()
{
    // Each row of the design's table is ['<thread>', '<scheduling>', '<cores>'].
    const std::string js = slurp(DESIGN);
    CHECK(!js.empty());
    int i = 0;
    for (const rt::RoleSpec &r : rt::kRoles)
    {
        CHECK((int)r.role == i++);
        CHECK(rt::findRole(r.name) == &r);
        std::string what = r.what;
        for (size_t at = 0; (at = what.find('\'', at)) != std::string::npos; at += 2) what.insert(at, "\\");
        const std::string how = r.policy == rt::Policy::Fifo ? "FIFO " + std::to_string(r.priority) : r.policy == rt::Policy::Idle ? "idle" : r.nice < 0 ? "normal, raised" : "normal";
        const std::string where = r.place == rt::Place::Audio ? "the 2 audio cores" : r.place == rt::Place::AudioFirst ? "an audio core" : r.place == rt::Place::Fast || r.place == rt::Place::Ui || r.place == rt::Place::Video ? "fast cores" : r.place == rt::Place::Small ? "small cores" : "fast, then small";
        if (js.find("['" + what + "', '" + how + "', '" + where) == std::string::npos) { ++gFailed; std::printf("FAIL the design has no row %s | %s | %s\n", what.c_str(), how.c_str(), where.c_str()); }
        ++gChecks;
    }
    CHECK(!rt::findRole("Audio") && !rt::findRole(""));
}

static void lists()
{
    rt::CpuList l;
    CHECK(rt::parseCpus("0-3,6", l)); CHECK_EQ(cpus(l), "0-3,6");
    CHECK(rt::parseCpus("7,6,5,7", l)); CHECK_EQ(cpus(l), "5-7");
    CHECK(rt::parseCpus("", l) && l.empty());
    for (const char *bad : {"x", "1-", "-1", "3-1", "1,", ",1", "1 2", "99999", "1-2-3"}) if (rt::parseCpus(bad, l)) { ++gFailed; std::printf("FAIL parseCpus took '%s'\n", bad); }
}

/** One fast core stays the screen's, whatever the others are for (R-GUARD-20). */
static void focus()
{
    const auto all = [](const rt::Cores &c) {
        std::string o;
        for (rt::Role r : {rt::Role::Compositor, rt::Role::Audio, rt::Role::Midi, rt::Role::Video, rt::Role::App, rt::Role::Background}) o += cpus(c.of(r)) + " ";
        return o;
    };
    TempDir d;
    const Tree t(d.path);
    t.board();
    const rt::Cores c = rt::readCores(t.root);
    CHECK_EQ(all(rt::focusOn(c, false, false)), "4-5 6-7 4-5 4-5 0-5 0-3 ");
    CHECK_EQ(all(rt::focusOn(c, true, false)), "4 5-7 5-7 0-3 0-4 0-3 ");
    CHECK_EQ(all(rt::focusOn(c, false, true)), "4 5-7 4 5-7 0-4 0-3 ");
    CHECK_EQ(all(rt::focusOn(c, true, true)), "4 6-7 6-7 0-3,5 0-4 0-3 ");
    CHECK_EQ(all(rt::focusOn(rt::readCores(t.root, "none"), true, true)), "4 6-7 6-7 0-3,5 0-4 0-3 ");
    TempDir e;
    const Tree pc(e.path);
    pc.desktop();
    CHECK_EQ(all(rt::focusOn(rt::readCores(pc.root), true, false)), "0 1-3 1-3 0 0 0 ");
    pc.put("/sys/devices/system/cpu/online", "0\n");
    const rt::Cores one = rt::readCores(pc.root);
    CHECK_EQ(all(rt::focusOn(one, true, true)), all(one));    // nothing to share out
}

static void cores()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    rt::Cores c = rt::readCores(t.root);
    CHECK(c.mixed && c.kept);
    CHECK_EQ(cpus(c.audio) + " " + cpus(c.fast) + " " + cpus(c.small) + " " + cpus(c.rest), "6-7 4-5 0-3 0-5");
    CHECK_EQ(cpus(c.of(rt::Role::Clock)), "6");
    CHECK_EQ(cpus(rt::readCores(t.root, "4").audio), "4");
    c = rt::readCores(t.root, "none");
    CHECK(!c.kept);
    CHECK_EQ(cpus(c.audio) + " " + cpus(c.fast) + " " + cpus(c.small) + " " + cpus(c.rest), "4-7 4-7 0-3 0-7");
    t.put("/sys/devices/system/cpu/isolated", "4-5\n");
    c = rt::readCores(t.root);
    CHECK_EQ(cpus(c.audio) + " " + cpus(c.fast), "4-5 6-7");
    t.put("/sys/devices/system/cpu/online", "0-5\n");   // two fast cores left: only one may go
    t.put("/sys/devices/system/cpu/isolated", "\n");
    c = rt::readCores(t.root);
    CHECK_EQ(cpus(c.audio) + " " + cpus(c.fast), "5 4");

    TempDir e;
    const Tree pc(e.path);
    pc.desktop();
    c = rt::readCores(pc.root);
    CHECK(!c.mixed && !c.kept);
    CHECK_EQ(cpus(c.audio) + " " + cpus(c.small), "0-3 0-3");
    CHECK_EQ(cpus(rt::readCores(pc.root, "0-3").audio), "0-3");
    CHECK(!rt::readCores(pc.root, "0-3").kept);          // it would leave nothing for the rest
    c = rt::readCores("/dev/shm/there-is-no-such-tree");
    CHECK(c.online.empty() && c.audio.empty() && c.of(rt::Role::Clock).empty());
}

/** The real calls, on threads of this test only. Granted or not depends on the machine; both must be told truly. */
static void ownThreads()
{
    const guard::Machine here("");
    const guard::Limits l = here.limits();
    CHECK(l.known);
    std::thread([&] {
        guard::Thread t;
        const int pid = ::getpid(), tid = (int)::syscall(SYS_gettid);
        const rt::Grant g = rt::promote(rt::Role::Audio, "a-very-long-name");
        CHECK(guard::readThread(here, pid, tid, t));
        CHECK_EQ(t.name, "audio:a-very-lo");
        CHECK(g.granted == g.reason.empty());
        CHECK_EQ(guard::describe(t.is), g.granted ? "fifo 80" : "normal");
        if (!g.granted && l.rtprio < 80) CHECK(g.reason.find("RLIMIT_RTPRIO 80 and it is " + std::to_string(l.rtprio)) != std::string::npos);
    }).join();
    std::thread([&] {
        guard::Thread t;
        const int pid = ::getpid(), tid = (int)::syscall(SYS_gettid);
        CHECK(rt::promote(rt::Role::Background).granted);
        CHECK(rt::pinTo({0}).granted);
        CHECK(guard::readThread(here, pid, tid, t));
        CHECK_EQ(guard::describe(t.is) + " " + t.is.cpus, "idle 0");
        CHECK(!rt::pinTo({CPU_SETSIZE - 1}).granted);
        CHECK(rt::pinTo({}).granted);
    }).join();
    // In a process of its own: a grant would lock this test's memory for good.
    if (const pid_t p = ::fork(); p == 0)
    {
        const rlimit small{65536, 65536};
        ::setrlimit(RLIMIT_MEMLOCK, &small);
        const rt::Grant g = rt::lockMemory();
        ::_exit(!g.granted && g.reason.find("64 KiB") != std::string::npos ? 0 : 1);
    }
    else { int st = 1; ::waitpid(p, &st, 0); CHECK(st == 0); }
}

/** LinuxSetter on a child of this test: change it, read it back from /proc, put it back. */
static void setter()
{
    const pid_t p = ::fork();
    if (p == 0) { ::prctl(PR_SET_PDEATHSIG, SIGKILL); ::sched_param s{}; ::sched_setscheduler(0, SCHED_OTHER | SCHED_RESET_ON_FORK, &s); for (;;) ::pause(); }
    ::usleep(100000);
    const guard::Machine here("");
    guard::LinuxSetter s;
    guard::Thread was, t;
    CHECK(guard::readThread(here, p, p, was));
    guard::Attributes to = was.is;
    to.policy = SCHED_BATCH;
    CHECK(s.schedule(p, to) == 0);
    CHECK(s.cores(p, "0") == 0);
    CHECK(guard::readThread(here, p, p, t));
    CHECK_EQ(guard::describe(t.is) + " " + t.is.cpus, "batch 0");
    // It asked for "reset on fork", which only a privilege can take away: putting it back must not try.
    CHECK(s.schedule(p, was.is) == 0);
    CHECK(s.cores(p, was.is.cpus) == 0);
    CHECK(guard::readThread(here, p, p, t));
    CHECK(t.is.sameSchedule(was.is));
    CHECK_EQ(t.is.cpus, was.is.cpus);
    CHECK(s.cores(p, "") == EINVAL);
    ::kill(p, SIGKILL);
    ::waitpid(p, nullptr, 0);
    CHECK(s.schedule(p, was.is) == ESRCH);
}

static void jitter()
{
    guard::Histogram h;
    guard::JitterResult r;
    h.result(r);
    CHECK(r.samples == 0 && r.max == 0);
    for (int i = 0; i < 98; ++i) h.add(10500);
    h.add(50200);
    h.add(90000000);                                    // past the last bin
    h.result(r);
    CHECK(r.samples == 100 && r.min == 10.5 && r.max == 90000);
    CHECK(r.p99 == 51);
    CHECK(r.avg > 910 && r.avg < 912);
    std::atomic<bool> stop{false};
    std::thread([&] { r = guard::measureJitter(0.2, 1000, {}, stop); }).join();
    CHECK(r.samples > 0 && r.samples <= 200 && r.samples + r.missed >= 195);   // a busy machine sleeps past the end
    CHECK(r.min >= 0 && r.min <= r.avg && r.avg <= r.max && r.p99 <= r.max);
    CHECK(r.realtime == r.reason.empty());
    CHECK_EQ(r.scheduling, r.realtime ? "fifo 80" : "normal");
    stop = true;
    std::thread([&] { r = guard::measureJitter(30, 1000, {}, stop); }).join();
    CHECK(r.samples <= 1);
}

/** What the package grants covers what the table asks for, and stays below the interrupts. */
static void limitsFile()
{
    std::istringstream in(slurp(SHARE "/limits.d/95-synos.conf"));
    std::map<std::string, std::string> l;
    for (std::string s; std::getline(in, s);) { const auto w = guard::words(s); if (w.size() == 4 && w[0] == "@synos" && w[1] == "-") l[w[2]] = w[3]; }
    CHECK(l.size() == 3 && l["memlock"] == "unlimited");
    const int rtprio = std::atoi(l["rtprio"].c_str()), nice = std::atoi(l["nice"].c_str());
    for (const rt::RoleSpec &r : rt::kRoles)
    {
        if (r.role == rt::Role::Irq) CHECK(rtprio < r.priority);
        else CHECK(rtprio >= r.priority);
        CHECK(nice <= r.nice);
    }
}

int main()
{
    design(); limitsFile(); lists(); cores(); focus(); ownThreads(); setter(); jitter();
    std::printf("rt: %d checks, %d failed\n", gChecks, gFailed);
    return gFailed != 0;
}
