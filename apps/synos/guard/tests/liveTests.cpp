/* The service on fake machines: numbers, Live on and off, a crash, denials, refusals by name. */
#include "Guard.h"
#include "Tree.h"
#include <memory>

using namespace arstro;
using namespace arstro::guard;
using namespace arstro::svc;

/** Does what the kernel would, to the fake tree. `rtprio`: the highest priority it grants. */
struct FakeSetter : Setter
{
    const Tree &tree;
    int rtprio = 89, calls = 0;
    std::string before;                 // what was on disk when the first change came
    explicit FakeSetter(const Tree &t) : tree(t) {}
    Thread find(int tid) { Thread t; for (int pid : {50, 100, 200, 300, 400, 500, 510, 511, 520, 530, 531, 540}) if (readThread(Machine(tree.root), pid, tid, t)) return t; return t; }
    void write(const Thread &t)
    {
        const std::string all = tree.get("/proc/" + std::to_string(t.pid) + "/cmdline");
        put(t);
        if (t.pid == t.tid) tree.put("/proc/" + std::to_string(t.pid) + "/cmdline", all);
    }
    void put(const Thread &t) { tree.thread(t.pid, t.tid, t.pid == t.tid ? cmdline(t.pid) : "", t.name, t.is.policy, t.is.priority, t.is.nice, t.is.cpus, (long)t.started); }
    std::string cmdline(int pid) { const std::string c = tree.get("/proc/" + std::to_string(pid) + "/cmdline"); return c.substr(0, c.find('\0')); }
    int schedule(int tid, const Attributes &to) override
    {
        if (!calls++) before = tree.get("/state/synos/guard/before");
        Thread t = find(tid);
        if (t.program == "kernel" || t.pid == 50 || (to.policy == SCHED_FIFO && to.priority > rtprio)) return EPERM;
        const std::string cpus = t.is.cpus;
        t.is = to;
        t.is.cpus = cpus;
        write(t);
        return 0;
    }
    int cores(int tid, const std::string &cpus) override
    {
        if (!calls++) before = tree.get("/state/synos/guard/before");
        Thread t = find(tid);
        if (t.pid == 50) return EPERM;
        t.is.cpus = cpus;
        write(t);
        return 0;
    }
};

struct Bench
{
    const Tree &tree;
    FakeSetter *setter;
    std::unique_ptr<Service> svc{new Service({"guard", "t", "t"})};
    std::unique_ptr<Guard> guard;
    std::vector<std::string> events;
    explicit Bench(const Tree &t, const std::string &settings = "") : tree(t), setter(new FakeSetter(t))
    {
        Options o;
        o.root = t.root;
        guard.reset(new Guard(*svc, o, std::unique_ptr<Setter>(setter)));
        svc->subscribe([this](const Event &e) { events.push_back(formatRecord(e)); });
        std::string error;
        if (!settings.empty()) { t.put("/config/x.conf", settings); CHECK(svc->settingsFile(t.root + "/config/x.conf", error)); }
        CHECK(svc->start(error));
        CHECK_EQ(error, "");
    }
    ~Bench() { if (svc) { svc->finish(); guard.reset(); } }
    /** As a kill does: nobody gets to tidy up. (The memory is lost on purpose; a Service that goes away calls onStop.) */
    void kill() { (void)guard.release(); (void)svc.release(); }
    std::string run(const std::string &l) { const Result r = svc->run(l); return r.text() + (r.ok ? "" : "error: " + r.error); }
    std::string get(const std::string &k) { std::string s = run("get " + k); while (!s.empty() && s.back() == '\n') s.pop_back(); return s; }
    std::string event(const std::string &starts) { std::string o; for (const std::string &e : events) if (e.compare(0, starts.size(), starts) == 0) o = e; return o; }
};

static const char *kGovernor[] = {"/sys/devices/system/cpu/cpufreq/policy0/scaling_governor", "/sys/devices/system/cpu/cpufreq/policy4/scaling_governor", "/sys/devices/system/cpu/cpufreq/policy6/scaling_governor"};
static std::string governors(const Tree &t) { std::string o; for (const char *p : kGovernor) o += t.get(p); return o; }
/** All that Live mode may change, byte by byte. */
static std::string changeable(const Tree &t)
{
    std::string o = governors(t);
    for (const char *p : {"50/task/50", "100/task/100", "100/task/101", "200/task/200", "300/task/300", "300/task/301", "300/task/302", "400/task/400"})
        for (const char *f : {"/stat", "/status"}) o += t.get(std::string("/proc/") + p + f);
    return o;
}
static bool has(const std::string &s, const std::string &part) { return s.find(part) != std::string::npos; }
#define HAS(s, part) do { ++gChecks; const std::string s_ = (s); if (!has(s_, part)) { ++gFailed; std::printf("FAIL %s:%d  no '%s' in\n%s\n", __FILE__, __LINE__, part, s_.c_str()); } } while (0)

static void numbers()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    Bench b(t);
    CHECK_EQ(b.get("cpu_percent"), "cpu_percent=\"\"");   // one sample is no percentage
    std::vector<std::pair<long, long>> next(8, {1000, 9100});
    next[6] = {1100, 9000};
    t.stat(next);
    CHECK_EQ(b.run("sample"), "");
    CHECK_EQ(b.get("cpu_percent"), "cpu_percent=12.5");
    HAS(b.get("cores"), "cores id=6 kind=fast audio=true isolated=false capacity=1024 percent=100 mhz=2208");
    CHECK_EQ(b.get("temp_c"), "temp_c=52.3");
    CHECK_EQ(b.get("governor"), "governor=schedutil,ondemand");
    CHECK_EQ(b.get("mem_used_mb"), "mem_used_mb=2000");
    CHECK_EQ(b.get("mem_total_mb"), "mem_total_mb=8000");
    CHECK_EQ(b.get("rt_granted"), "rt_granted=true");
    CHECK_EQ(b.get("available"), "available=true");
    HAS(b.get("disk_free_gb"), "disk_free_gb=");
    HAS(b.get("temps"), "temps name=package-thermal cpu=true c=48.5\n");   // its limit is not known, so not there
    HAS(b.get("roles"), "roles role=clock scheduling=\"fifo 75\" cores=6");
    CHECK(b.svc->state() == b.svc->state());
    CHECK_EQ(b.event("error"), "");

    // The timer, and the slower event.
    CHECK_EQ(b.run("set sample_ms=100 stats_ms=300"), "");
    b.events.clear();
    const double from = nowMs();
    while (nowMs() - from < 1000) b.svc->step(20);
    int stats = 0;
    for (const std::string &e : b.events) stats += e.compare(0, 6, "stats ") == 0;
    CHECK(stats >= 1 && stats <= 4);
    HAS(b.event("stats"), "throttled=false governor=schedutil,ondemand cores=");
}

static void missing()
{
    TempDir d;
    const Tree t(d.path);
    Bench b(t);
    CHECK_EQ(b.get("available"), "available=false");
    CHECK_EQ(b.get("reason"), "reason=\"/proc/stat cannot be read\"");
    for (const char *k : {"cpu_percent", "temp_c", "mem_total_mb", "load", "rtprio_limit", "governor"}) CHECK_EQ(b.get(k), std::string(k) + "=\"\"");
    HAS(b.run("live on"), "step=governor granted=false reason=\"the kernel offers no frequency scaling here\"");
    CHECK_EQ(b.get("live"), "live=true");
    b.run("live off");
    b.svc->state(true);
    CHECK_EQ(b.event("error"), "");
}

static void liveOnOff()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    const std::string was = changeable(t);
    Bench b(t);
    const std::string on = b.run("live on");
    HAS(on, "step=governor granted=true reason=\"\"");
    HAS(on, "step=threads granted=false reason=\"kernel/irq/57-xhci-hcd: a kernel thread, which needs CAP_SYS_NICE");
    HAS(on, "step=idle_states granted=true");
    CHECK_EQ(governors(t), "performance\nperformance\nperformance\n");
    CHECK(t.get("/dev/cpu_dma_latency") == std::string(4, '\0'));
    CHECK(has(b.setter->before, "policy id=policy4 was=ondemand") && has(b.setter->before, "thread pid="));   // noted down first
    const std::string threads = b.run("threads");
    HAS(threads, "tid=101 program=synos-clock thread=clock role=clock scheduling=\"fifo 75\" cores=6 wanted=\"fifo 75\" wanted_cores=6 as_wanted=true");
    HAS(threads, "tid=200 program=synos-shell thread=synos-shell role=compositor scheduling=\"fifo 20\" cores=4-5");
    HAS(threads, "tid=301 program=synos-video thread=video:cam0 role=video scheduling=\"normal nice -10\" cores=4-5");
    HAS(threads, "tid=302 program=synos-video thread=background:enc role=background scheduling=idle cores=0-3");
    HAS(threads, "tid=100 program=synos-clock thread=synos-clock role=\"\" scheduling=normal cores=0-7");
    CHECK(!has(threads, "firefox"));
    CHECK_EQ(b.get("background_held"), "background_held=true");
    CHECK_EQ(b.event("background.hold"), "background.hold held=true work=\"packages,video jobs,indexing,network\"");
    CHECK_EQ(b.event("live.changed"), "live.changed live=true granted=4 denied=1");
    const size_t n = b.events.size();
    CHECK_EQ(b.run("live on"), on);                      // again: the same answer and nothing done
    CHECK(b.events.size() == n);
    HAS(b.run("live off"), "step=governor granted=true reason=\"\"\nlive_steps step=threads granted=true reason=\"\"\n");
    CHECK(changeable(t) == was);
    CHECK(!std::filesystem::exists(t.root + "/state/synos/guard/before"));
    CHECK_EQ(b.get("idle_held"), "idle_held=false");
    CHECK_EQ(b.event("error"), "");

    // The end of the program puts everything back as well.
    b.run("live on");
    CHECK(changeable(t) != was);
    b.svc->finish();
    CHECK(changeable(t) == was);
}

/** The machine knows what it is for (R-GUARD-20 … 23). */
static void focusOnOff()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    // Solaris, its agent and the agent's own child; synos-video's coder, and a job of it with a coder; a stranger.
    const auto child = [&](int pid, int parent, const std::string &cmd, const std::string &name) {
        t.limits(89, 31, "unlimited", pid);
        t.thread(pid, pid, cmd, name, 0, 0, 0, "0-7");
        std::string s = t.get("/proc/" + std::to_string(pid) + "/task/" + std::to_string(pid) + "/stat");
        const size_t at = s.find(") S 1 ");
        s.replace(at, 6, ") S " + std::to_string(parent) + " ");
        t.put("/proc/" + std::to_string(pid) + "/stat", s);
    };
    child(500, 200, "/home/u/.local/share/synos/apps/a.solaris/bin/solaris-synos", "solaris-synos");
    t.thread(500, 502, "", "pulse", 0, 0, 0, "0-7");
    child(510, 500, "/usr/bin/claude", "claude");
    child(511, 510, "/usr/bin/make", "make");
    child(520, 300, "/usr/bin/ffmpeg", "ffmpeg");
    child(530, 300, std::string("/proc/self/exe\0--worker", 23), "synos-video");
    child(531, 530, "/usr/bin/ffmpeg", "ffmpeg");
    child(540, 1, "/usr/bin/gcc", "gcc");
    const auto on = [&](int pid, int tid) {
        const std::string s = t.get("/proc/" + std::to_string(pid) + "/task/" + std::to_string(tid) + "/status");
        const size_t at = s.find("list:\t") + 6;
        return s.substr(at, s.find('\n', at) - at);
    };
    const std::vector<int> pids{500, 510, 511, 520, 530, 531, 540, 200, 300};
    const auto where = [&] { std::string o; for (int p : pids) o += on(p, p) + " "; return o; };
    const std::string was = changeable(t), before = where();
    Bench b(t);
    CHECK_EQ(b.run("set sample_ms=100"), "");
    const auto until = [&](const std::function<bool()> &f, double ms) { const double from = nowMs(); while (!f() && nowMs() - from < ms) b.svc->step(20); return f(); };
    until([] { return false; }, 300);
    CHECK_EQ(b.get("doing"), "doing=nothing");
    CHECK(changeable(t) == was);                                    // nothing is played: nothing is touched

    t.thread(500, 501, "", "audio:player", 0, 0, 0, "0-7");
    CHECK(until([&] { return b.get("doing") == "doing=audio"; }, 1000));
    CHECK_EQ(b.event("focus.changed"), "focus.changed doing=audio why=solaris-synos/audio:player ui_cores=4 sound_cores=5-7 camera_cores=\"\"");
    CHECK_EQ(on(500, 501), "5-7");
    HAS(b.run("threads"), "tid=501 program=solaris-synos thread=audio:player role=audio scheduling=\"fifo 80\" cores=5-7");
    CHECK_EQ(on(200, 200), "4");                                     // the screen
    CHECK_EQ(on(500, 502), "0-3");                                   // a thread nobody knows: aside
    CHECK_EQ(where(), "0-4 0-3 0-3 0-3 0-3 0-3 0-7 4 0-3 ");         // the stranger is not ours
    CHECK_EQ(governors(t), "performance\nperformance\nperformance\n");
    CHECK_EQ(b.get("background_held"), "background_held=true");
    CHECK_EQ(b.get("live"), "live=false");                           // the shell's word, not the guard's
    CHECK(!has(b.run("threads"), "claude"));

    t.thread(300, 303, "", "video:capture", 0, 0, 0, "0-7");
    CHECK(until([&] { return b.get("doing") == "doing=audio+video"; }, 1000));
    CHECK_EQ(on(500, 501) + " " + on(300, 303) + " " + on(520, 520) + " " + on(200, 200), "6-7 0-3,5 0-3,5 4");
    t.drop("/proc/500/task/501");
    CHECK_EQ(b.get("doing"), "doing=audio+video");                   // a little longer
    CHECK(until([&] { return b.get("doing") == "doing=video"; }, 7000));
    CHECK_EQ(on(300, 303) + " " + on(520, 520) + " " + on(531, 531), "5-7 5-7 0-3");

    // Born while its parent was aside, on the cores that one was given: it gets all of them back as well.
    t.thread(510, 512, "", "worker", 0, 0, 0, "0-4", 4000000000000);
    // Live mode comes and goes meanwhile: the focus stays.
    HAS(b.run("live on"), "step=governor granted=true");
    HAS(b.run("live off"), "step=background granted=true reason=\"asked to pause\"");
    CHECK_EQ(on(300, 303), "5-7");
    CHECK_EQ(governors(t), "performance\nperformance\nperformance\n");

    CHECK_EQ(b.run("set focus=off"), "");
    CHECK(until([&] { return b.get("doing") == "doing=nothing"; }, 1000));
    CHECK(changeable(t) == was);
    CHECK_EQ(where(), before);
    CHECK_EQ(on(510, 512), "0-7");
    CHECK(!std::filesystem::exists(t.root + "/state/synos/guard/before"));
    CHECK_EQ(b.event("background.hold"), "background.hold held=false work=\"packages,video jobs,indexing,network\"");
    CHECK_EQ(b.event("error"), "");

    // Asked for by hand; and the end of the guard puts everything back.
    CHECK_EQ(b.run("set focus=audio"), "");
    CHECK(until([&] { return b.get("doing") == "doing=audio"; }, 1000));
    CHECK_EQ(b.get("doing_why"), "doing_why=\"the setting focus\"");
    b.svc->finish();
    CHECK(changeable(t) == was);
    CHECK_EQ(where(), before);
}

static void othersChanges()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    Bench b(t);
    b.run("live on");
    t.put(kGovernor[1], "powersave\n");
    t.thread(100, 101, "", "clock", SCHED_FIFO, 10, 0, "2");
    const std::string off = b.run("live off");
    HAS(off, "policy4: something else set it to powersave meanwhile, so it stays");
    HAS(off, "synos-clock/clock: something else changed it meanwhile, so it stays");
    CHECK_EQ(governors(t), "schedutil\npowersave\nschedutil\n");
    HAS(b.run("threads"), "tid=101 program=synos-clock thread=clock role=clock scheduling=\"fifo 10\" cores=2");
}

static void crash()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    const std::string was = changeable(t);
    { Bench b(t); b.run("live on"); b.kill(); }
    CHECK_EQ(governors(t), "performance\nperformance\nperformance\n");
    {
        Bench b(t);
        CHECK(changeable(t) == was);
        CHECK_EQ(b.get("live"), "live=false");           // the shell says it again if the show goes on
        HAS(b.get("recovered"), "put back 7 settings");
        CHECK(!std::filesystem::exists(t.root + "/state/synos/guard/before"));
    }
    { Bench b(t); CHECK_EQ(b.get("recovered"), "recovered=\"\""); }

    // A thread that ended, its number now another's: left alone.
    { Bench b(t); b.run("live on"); b.kill(); }
    t.thread(100, 101, "", "clock", SCHED_FIFO, 75, 0, "6", 7777);   // even when it looks exactly like ours
    { Bench b(t); HAS(b.run("threads"), "tid=101 program=synos-clock thread=clock role=clock scheduling=\"fifo 75\" cores=6"); }
    t.thread(100, 101, "", "clock", 0, 0, 0, "0-7");

    // After a reboot the machine has its own values again; only the boot id tells.
    { Bench b(t); b.run("live on"); b.kill(); }
    t.put("/proc/sys/kernel/random/boot_id", "boot-two\n");
    {
        Bench b(t);
        CHECK_EQ(governors(t), "performance\nperformance\nperformance\n");
        HAS(b.get("recovered"), "the machine restarted since");
        CHECK(!std::filesystem::exists(t.root + "/state/synos/guard/before"));
    }
}

static void denied()
{
    TempDir d;
    const Tree t(d.path);
    t.desktop();
    t.thread(100, 103, "", "audio:x", SCHED_FIFO, 88, 0, "0-3");   // rtkit gave it this
    Bench b(t);
    b.setter->rtprio = 0;
    b.svc->state(true);
    CHECK_EQ(b.event("error"), "");
    CHECK_EQ(b.get("rt_granted"), "rt_granted=false");
    HAS(b.get("rt_reason"), "needs RLIMIT_RTPRIO 80 and it is 0");
    const std::string on = b.run("live on");
    HAS(on, "step=governor granted=false reason=\"policy0: scaling_governor is not writable for this user");
    HAS(on, "synos-clock/clock: real-time priority 75 needs RLIMIT_RTPRIO 75 and it is 0");
    // SCHED_IDLE is free to enter and not to leave, so it is not entered (R-GUARD-12).
    HAS(on, "synos-clock/background:x: idle could not be taken back: nice 0 needs RLIMIT_NICE 20 and it is 0");
    HAS(on, "synos-clock/audio:x: fifo 80 could not be taken back: real-time priority 88 needs RLIMIT_RTPRIO 88 and it is 0");
    HAS(b.get("cores"), "cores id=0 kind=same audio=false");
    HAS(on, "step=idle_states granted=false");
    HAS(on, "step=background granted=true");
    CHECK_EQ(b.get("live"), "live=true");
    CHECK_EQ(b.get("governor"), "governor=powersave");
    HAS(b.run("live off"), "step=governor granted=true");
    HAS(b.run("apply clock"), "error: denied: synos-clock/clock: real-time priority 75 needs RLIMIT_RTPRIO 75");
    HAS(b.event("role.applied"), "role=clock tid=101 program=synos-clock thread=clock granted=false");

    // The old values cannot be noted down: then nothing may change.
    TempDir e;
    const Tree u(e.path);
    u.board();
    const std::string was = changeable(u);
    u.put("/state", "a file where the directory should be");
    Bench c(u);
    HAS(c.run("live on"), "could not be noted down");
    CHECK(changeable(u) == was);
}

static void energy()
{
    TempDir d;
    const Tree t(d.path);
    t.desktop();
    const std::string dir = "/sys/devices/system/cpu/cpufreq/policy2/";
    t.policy(2, "2", "powersave", "performance powersave", true, "balance_performance");
    Bench b(t);
    HAS(b.run("live on"), "step=governor granted=false reason=\"policy0:");
    CHECK_EQ(t.get(dir + "scaling_governor"), "performance\n");
    t.put(dir + "energy_performance_preference", "performance\n");   // the driver does this by itself
    b.run("live off");
    CHECK_EQ(t.get(dir + "scaling_governor") + t.get(dir + "energy_performance_preference"), "powersave\nbalance_performance\n");
}

static void speed()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    {
        Bench b(t, "speed=full\n");
        CHECK_EQ(b.get("governor"), "governor=performance");
        b.run("live on");
        b.run("live off");
        CHECK_EQ(b.get("governor"), "governor=performance");
        CHECK_EQ(b.run("set speed=balanced"), "");
        CHECK_EQ(b.get("governor"), "governor=schedutil");
        CHECK_EQ(b.run("set speed=system"), "");
        CHECK_EQ(governors(t), "schedutil\nondemand\nschedutil\n");
        b.run("set speed=full");
    }
    CHECK_EQ(governors(t), "schedutil\nondemand\nschedutil\n");
}

static void refusals()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    const std::string was = changeable(t);
    Bench b(t);
    const char *cases[][2] = {
        {"live", "missing on|off"}, {"live maybe", "maybe"}, {"live on now", "now"}, {"apply drums", "drums"}, {"apply clock tid=0", "tid"}, {"apply clock tid=400", "tid: 400 is not a thread of a synos program"},
        {"apply all tid=100", "synos-clock has none"}, {"apply audio", "no running thread has the role audio"}, {"measure", "measure"}, {"measure jitter seconds=0", "seconds"}, {"measure jitter secs=1", "secs"},
        {"measure stop", "nothing is being measured"}, {"set audio_cores=9", "there is no core 9"}, {"set audio_cores=six", "'six' is not auto"}, {"set audio_cores=0-7", "one core at least"}, {"set speed=fast", "speed"},
        {"set sample_ms=1", "sample_ms"}, {"set governor=performance", "governor"}, {"frobnicate", "frobnicate"}};
    for (const auto &c : cases)
    {
        const std::string r = b.run(c[0]);
        ++gChecks;
        if (!has(r, "error: ") || !has(r, c[1])) { ++gFailed; std::printf("FAIL '%s' gave '%s'\n", c[0], r.c_str()); }
        HAS(b.event("rejected"), c[1]);
    }
    CHECK(changeable(t) == was && b.setter->calls == 0);
    CHECK_EQ(b.run("set audio_cores=4"), "");
    HAS(b.run("apply clock tid=100"), "tid=100 program=synos-clock thread=synos-clock granted=true");
    HAS(b.run("threads"), "tid=100 program=synos-clock thread=synos-clock role=\"\" scheduling=\"fifo 75\" cores=4");
}

/** An agent may only use queries while Live mode is on: looking and measuring must be among them, changing not. */
static void readOnly()
{
    TempDir d;
    const Tree t(d.path);
    Bench b(t);
    for (const char *q : {"check", "threads", "measure jitter", "measure stop", "sample"}) { const CommandSpec *c = b.svc->spec().command(q); CHECK(c && c->query); }
    for (const char *q : {"live", "apply"}) { const CommandSpec *c = b.svc->spec().command(q); CHECK(c && !c->query); }
}

/** With --root and no fake: the ids in the tree may be real threads of this machine. */
static void privateRoot()
{
    TempDir d;
    const Tree t(d.path);
    t.board();
    Service s({"guard", "t", "t"});
    Options o;
    o.root = t.root;
    Guard g(s, o);
    std::string error;
    CHECK(s.start(error));
    HAS(s.run("apply clock").error, "a private root, so no real thread is touched");
    s.finish();
}

int main()
{
    numbers(); missing(); liveOnOff(); focusOnOff(); othersChanges(); crash(); denied(); energy(); speed(); refusals(); readOnly(); privateRoot();
    std::printf("live: %d checks, %d failed\n", gChecks, gFailed);
    return gFailed != 0;
}
