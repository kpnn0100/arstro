/* Every source, read from fake machines; the doctor; what is empty when a source is missing. */
#include "Doctor.h"
#include "Threads.h"
#include "Tree.h"

using namespace arstro;
using namespace arstro::guard;

static bool near(const std::optional<double> &v, double want) { return v && std::abs(*v - want) < 0.05; }
static const Finding &find(const std::vector<Finding> &l, const std::string &name)
{
    static const Finding none;
    for (const Finding &f : l) if (f.name == name) return f;
    ++gFailed;
    std::printf("FAIL no finding %s\n", name.c_str());
    return none;
}

static void board()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    const Machine m(t.root);

    const CpuStat a = m.cpuStat();
    CHECK(a.size() == 9);
    CHECK(!percent(a.at(-1), a.at(-1)));                 // no time passed: no number, not 0
    std::vector<std::pair<long, long>> next(8, {1000, 9100});
    next[7] = {1075, 9025};
    t.stat(next);
    const CpuStat b = m.cpuStat();
    CHECK(near(percent(a.at(7), b.at(7)), 75) && near(percent(a.at(0), b.at(0)), 0) && near(percent(a.at(-1), b.at(-1)), 9.375));
    CHECK(!percent(b.at(7), a.at(7)));                   // counters went back
    t.put("/proc/stat", "cpu  10 20 30 400 50 6 7 8 999 999\ncpu3 10 20 30 400 50 6 7 8 999 999\n");
    CHECK(m.cpuStat().at(3).busy == 81 && m.cpuStat().at(3).total == 531);   // waiting for a disk is idle; guest is in user already

    CHECK(near(m.load(), 1.25));
    CHECK(near(m.memory()->totalMb, 8000) && near(m.memory()->usedMb, 2000));
    CHECK(m.diskFreeGb("") && *m.diskFreeGb("") > 0);
    CHECK(m.diskFreeGb("/not/made/yet") && std::abs(*m.diskFreeGb("/not/made/yet") - *m.diskFreeGb("")) < 1);

    const std::vector<Temperature> temps = m.temperatures();
    CHECK(temps.size() == 3);                            // the zone without a reading is not there
    const Temperature *hot = Machine::hottest(temps);
    CHECK_EQ(hot->name, "bigcore0-thermal");             // not the hotter GPU
    CHECK(near(hot->c, 52.3) && near(hot->limit, 85));   // the passive trip, not the fan's
    CHECK_EQ(m.throttling(), "");
    t.put("/sys/class/thermal/cooling_device0/cur_state", "3\n");
    CHECK_EQ(m.throttling(), "cooling cpufreq-cpu4");
    t.put("/sys/devices/platform/soc/soc:firmware/get_throttled", "50005\n");
    CHECK_EQ(m.throttling(), "cooling cpufreq-cpu4, under-voltage, throttled");

    const std::vector<FreqPolicy> p = m.policies();
    CHECK(p.size() == 3);
    CHECK_EQ(p[1].id + " " + p[1].cpus + " " + p[1].governor, "policy4 4-5 ondemand");
    CHECK(p[0].governors.size() == 6 && p[0].writable && near(p[0].mhz, 1200) && near(p[0].maxMhz, 2400));
    CHECK(near(m.coreMhz(7), 2208) && !m.coreMhz(12));
    CHECK(m.realtimeKernel());
    t.put("/proc/sys/kernel/version", "#1 SMP PREEMPT\n");
    CHECK(!m.realtimeKernel());
    t.put("/sys/kernel/realtime", "1\n");
    CHECK(m.realtimeKernel());
    const Limits l = m.limits();
    CHECK(l.known && l.rtprio == 89 && l.nice == 31 && l.memlockFree);
    CHECK(!m.capability(kCapSysNice));
    t.put("/proc/self/status", "CapEff:\t0000000000800000\n");
    CHECK(m.capability(kCapSysNice) && !m.capability(kCapIpcLock));
}

static void threads()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    t.thread(500, 500, "/home/x/.local/share/synos/apps/arstro.solaris/bin/solaris", "solaris", 0, 0, 0, "0-7");
    t.thread(500, 501, "", "data-loop.0", 1, 88, 0, "0-7");
    t.thread(500, 502, "", "odd ) (name", 0, 0, 0, "0-7");
    std::string all;
    for (const Thread &x : findThreads(Machine(t.root))) all += std::to_string(x.tid) + "=" + (x.role ? x.role->name : "-") + " ";
    CHECK_EQ(all, "50=irq 100=- 101=clock 200=compositor 300=- 301=video 302=background 500=app 501=audio 502=- ");
    Thread x;
    CHECK(readThread(Machine(t.root), 500, 502, x));
    CHECK_EQ(x.name, "odd ) (name");
    CHECK(readThread(Machine(t.root), 300, 301, x) && x.is.nice == 5 && x.started == 5000 && x.lastCore == 3);
    CHECK(!readThread(Machine(t.root), 300, 999, x));
}

static void doctor()
{
    TempDir d, e, f;
    const Tree good(d.path), pc(e.path), none(f.path);
    good.board();
    const Machine m(good.root);
    std::vector<Finding> r = examine(m, rt::readCores(good.root), realtimeAllowed(m, {}));
    for (const Finding &x : r)
    {
        const std::string want = x.name == "isolated_cores" ? "warn" : "pass";
        if (x.result != want) { ++gFailed; std::printf("FAIL board: %s is %s: %s\n", x.name.c_str(), x.result.c_str(), x.reason.c_str()); }
        CHECK((x.result == "pass") == x.fix.empty());
    }
    CHECK_EQ(find(r, "isolated_cores").fix, "add isolcpus=6-7 to the kernel's command line");
    // The limit is right and the kernel still refuses: only a real attempt can tell.
    r = examine(m, rt::readCores(good.root), realtimeAllowed(m, [] { return rt::Grant{false, rt::refusedAnyway(EPERM)}; }));
    CHECK_EQ(find(r, "rtprio").result, "fail");
    CHECK(find(r, "rtprio").fix.find("rt_group_sched=0") != std::string::npos);
    good.put("/sys/class/thermal/thermal_zone1/temp", "79000\n");
    CHECK_EQ(find(examine(m, {}, {}), "thermal").result, "warn");
    good.put("/sys/class/thermal/cooling_device0/cur_state", "1\n");
    CHECK_EQ(find(examine(m, {}, {}), "thermal").result, "fail");

    pc.desktop();
    const Machine n(pc.root);
    int tried = 0;
    r = examine(n, rt::readCores(pc.root), realtimeAllowed(n, [&] { ++tried; return rt::Grant{true, ""}; }));
    CHECK(tried == 0);
    for (const char *bad : {"kernel_rt", "rtprio", "memlock", "governor"}) CHECK_EQ(find(r, bad).result, "fail");
    for (const char *odd : {"nice", "swap", "isolated_cores", "usb_autosuspend", "idle_states"}) CHECK_EQ(find(r, odd).result, "warn");
    CHECK_EQ(find(r, "thermal").result, "unknown");      // k10temp does not say where it slows down
    CHECK(find(r, "rtprio").reason.find("needs RLIMIT_RTPRIO 80 and it is 0") != std::string::npos);
    CHECK(find(r, "memlock").reason.find("8192 KiB") != std::string::npos);
    CHECK(find(r, "usb_autosuspend").reason.find("Scarlett 2i2") != std::string::npos);
    for (const Finding &x : r) if (x.result == "fail" || x.result == "warn") CHECK(!x.fix.empty());
    CHECK_EQ(Machine::hottest(n.temperatures())->name, "k10temp Tctl");   // not the disk

    const Machine z(none.root);
    CHECK(z.cpuStat().empty() && !z.load() && !z.memory() && z.temperatures().empty() && z.policies().empty() && !z.limits().known && findThreads(z).empty());
    r = examine(z, rt::readCores(none.root), realtimeAllowed(z, {}));
    for (const char *u : {"kernel_rt", "rtprio", "memlock", "nice", "governor", "thermal", "idle_states"}) CHECK_EQ(find(r, u).result, "unknown");
}

int main()
{
    board(); threads(); doctor();
    std::printf("machine: %d checks, %d failed\n", gChecks, gFailed);
    return gFailed != 0;
}
