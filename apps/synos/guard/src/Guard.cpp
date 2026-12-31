#include "Guard.h"
#include <cmath>
#include <fcntl.h>
#include <sys/timerfd.h>
#include <unistd.h>

namespace arstro
{
namespace guard
{
    using namespace svc;

    /** Who must pause in Live mode, and what (R-GUARD-13). They watch `background.hold`, or the shell's `live`. */
    static const struct { const char *work, *who; } kBackground[] = {
        {"packages", "synos-pm: installs and updates"},
        {"video jobs", "synos-video: conversions of finished takes"},
        {"indexing", "Files: indexing and thumbnails"},
        {"network", "Settings: Wi-Fi and Bluetooth scans"},
    };

    static constexpr double kLinger = 5000;   // ms a focus outlives the work it was for

    static double round1(double v) { return std::round(v * 10) / 10; }
    /** "schedutil", or "performance,schedutil" when the policies differ. */
    static std::string governorNames(const std::vector<FreqPolicy> &l)
    {
        std::string o;
        for (const FreqPolicy &p : l) if (("," + o + ",").find("," + p.governor + ",") == std::string::npos) o += (o.empty() ? "" : ",") + p.governor;
        return o;
    }
    static Value num(const std::optional<double> &v) { return v ? Value(round1(*v)) : Value(""); }

    /** In a list row a value that is not known is left out; only a model field may be empty. */
    static Pairs known(Pairs row, const std::vector<std::string> &optional)
    {
        row.erase(std::remove_if(row.begin(), row.end(), [&](const auto &p) { return p.second.text.empty() && std::find(optional.begin(), optional.end(), p.first) != optional.end(); }), row.end());
        return row;
    }

    static std::string stateFile(const std::string &root)
    {
        std::string base = root + "/state";
        if (root.empty())
        {
            const char *x = std::getenv("XDG_STATE_HOME"), *h = std::getenv("HOME");
            base = x && *x ? x : std::string(h ? h : "") + "/.local/state";
        }
        return base + "/synos/guard/before";
    }

    Guard::Guard(Service &s, const Options &o, std::unique_ptr<Setter> setter)
        : mSvc(s), mMachine(o.root), mPassive(o.once && o.root.empty()), mFake(!o.root.empty()),
          mSetter(setter ? std::move(setter) : o.root.empty() ? std::unique_ptr<Setter>(new LinuxSetter) : std::unique_ptr<Setter>(new NoSetter)),
          mKeeper(mMachine, *mSetter, stateFile(o.root)), mOnce(o.once)
    {
        declare();
    }
    Guard::~Guard()
    {
        joinProbe();
        if (mIdleFd >= 0) ::close(mIdleFd);
        if (mTimer >= 0) ::close(mTimer);
    }
    void Guard::joinProbe()
    {
        mProbeStop = true;
        if (mProbe.joinable()) mProbe.join();
        mProbeStop = false;
    }

    // ── the tables ───────────────────────────────────────────────────────────────────────────
    void Guard::declare()
    {
        Service &s = mSvc;
        s.setting(integer("sample_ms").unit("ms").range(100, 60000).def(1000).help("How often the numbers are read."));
        s.setting(integer("stats_ms").unit("ms").range(100, 600000).def(2000).help("How often a stats event is sent; never more often than the numbers are read."));
        s.setting(integer("live_ms").unit("ms").range(1000, 600000).def(5000).help("Both of these while Live mode is on."));
        s.setting(text("media_dir").def("").help("The directory disk_free_gb is about. Empty: the home directory."));
        s.setting(text("audio_cores").def("auto").help("auto: isolated cores, else two fast ones where the machine has fast and small cores. none: keep no core. Or a list like 6-7."));
        s.setting(choice("focus", {"auto", "off", "audio", "video"}).def("auto").help("What the fast cores are for. auto: for the sound while an app plays (a thread named audio:...), for the camera while it is on (video:capture), shared out when both; one of them is always left to the screen. off: never. audio, video: all the time."));
        s.setting(choice("speed", {"system", "balanced", "full"}).def("system").help("The processor's governor outside Live mode. system: the guard leaves it alone."));

        // The contract's keys (docs/DEVELOPING.md, "Contracts between units").
        s.field(boolean("available").help("The guard can read this machine."), [this] { return !mNow.times.empty(); });
        s.field(text("reason").help("Why it cannot; empty when available."), [this] { return mNow.times.empty() ? "/proc/stat cannot be read" : ""; });
        s.field(boolean("live").help("The guard's side of Live mode is on. The shell owns Live mode."), [this] { return mLive; });
        s.field(text("doing").help("What the fast cores are kept for now: nothing, audio, video, audio+video."), [this] { return doing(); });
        s.field(text("doing_why").help("The program and thread it was seen by, or the setting."), [this] { return mWhy; });
        s.field(text("ui_cores").help("Left to the screen while they are kept."), [this] { return focused() ? rt::formatCpus(mCores.ui) : ""; });
        s.field(text("sound_cores").help("The sound's now; empty when they are not kept for it."), [this] { return mSound ? rt::formatCpus(mCores.audio) : ""; });
        s.field(text("camera_cores").help("The camera's and its coders' now; empty when they are not kept for it."), [this] { return mCamera ? rt::formatCpus(mCores.video) : ""; });
        s.field(number("cpu_percent").unit("%").optional().transient().help("All cores together, between the last two samples."), [this] { return num(mNow.cpu); });
        s.field(number("temp_c").unit("°C").optional().transient().help("The processor's hottest sensor."), [this] {
            const Temperature *t = Machine::hottest(mNow.temps);
            return t ? num(t->c) : Value("");
        });
        s.field(text("governor").help("Of every frequency policy; several when they differ; empty when the kernel offers none."), [this] { return governorNames(mMachine.policies()); });
        s.field(boolean("rt_granted").help("This user's threads get FIFO at the audio priority."), [this] { return mRealtime.granted; });
        s.field(text("rt_reason").help("Which right is missing; empty when granted."), [this] { return mRealtime.reason; });
        s.field(number("mem_used_mb").unit("MiB").optional().transient().help("Total minus what the kernel calls available."), [this] { return mNow.memory ? num(mNow.memory->usedMb) : Value(""); });
        s.field(number("mem_total_mb").unit("MiB").optional(), [this] { return mNow.memory ? num(mNow.memory->totalMb) : Value(""); });
        s.field(number("disk_free_gb").unit("GB").optional().transient().help("Free where media_dir is; 1 GB is 10^9 bytes."), [this] { return num(mNow.disk); });

        s.field(number("load").optional().transient().help("Load average over one minute."), [this] { return mNow.load ? Value(*mNow.load) : Value(""); });
        s.field(boolean("throttled").transient().help("The processor is slowed down now, for heat or power."), [this] { return !mNow.slow.empty(); });
        s.field(text("throttle_reason").transient(), [this] { return mNow.slow; });
        s.field(text("kernel"), [this] { return mMachine.kernel(); });
        s.field(boolean("kernel_rt").help("The kernel is PREEMPT_RT."), [this] { return mMachine.realtimeKernel(); });
        s.field(integer("rtprio_limit").optional().help("RLIMIT_RTPRIO."), [this] { const Limits l = mMachine.limits(); return l.known ? Value(l.rtprio) : Value(""); });
        s.field(text("memlock_limit").help("RLIMIT_MEMLOCK in KiB, or unlimited."), [this] {
            const Limits l = mMachine.limits();
            return !l.known ? std::string() : l.memlockFree ? "unlimited" : std::to_string((long)l.memlockKb);
        });
        s.field(text("isolated_cores").help("From the kernel's command line."), [this] { return rt::formatCpus(mCores.isolated); });
        s.field(boolean("cores_kept").help("The audio cores are for audio alone, as far as synos programs go."), [this] { return mCores.kept; });
        s.field(boolean("big_little").help("Fast and small cores."), [this] { return mCores.mixed; });
        s.field(boolean("idle_held").help("Deep idle states are held off."), [this] { return mIdleFd >= 0; });
        s.field(boolean("background_held").help("Background work must pause; see the list background."), [this] { return held(); });
        s.field(text("speed_reason").help("Why the setting speed could not be applied; empty when it was."), [this] { return mSpeedReason; });
        s.field(text("recovered").help("What this start put back after a guard that was killed; empty when nothing."), [this] { return mRecovered; });
        s.field(boolean("measuring").transient().help("measure jitter is running."), [this] { return mProbing; });

        s.list("cores", {integer("id"), choice("kind", {"fast", "small", "same"}), boolean("audio"), boolean("isolated"), integer("capacity").optional(),
                         number("percent").unit("%").optional().transient(), number("mhz").optional().transient()},
               "Each core that is on. audio: kept for audio.", [this] {
            std::vector<Pairs> rows;
            const auto in = [](const rt::CpuList &l, int c) { return std::find(l.begin(), l.end(), c) != l.end(); };
            int top = 0;
            for (int c : mCores.capacity) top = std::max(top, c);
            for (int c : mCores.online)
            {
                const int cap = mCores.capacity[(size_t)c];
                const auto p = mNow.cores.find(c), f = mNow.mhz.find(c);
                rows.push_back(known({{"id", c}, {"kind", !mCores.mixed ? "same" : cap * 4 >= top * 3 ? "fast" : "small"}, {"audio", mCores.kept && in(mCores.audio, c)}, {"isolated", in(mCores.isolated, c)},
                                {"capacity", cap ? Value(cap) : Value("")}, {"percent", p == mNow.cores.end() ? Value("") : num(p->second)}, {"mhz", f == mNow.mhz.end() ? Value("") : num(f->second)}}, {"capacity", "percent", "mhz"}));
            }
            return rows;
        });
        s.list("policies", {text("id"), text("cpus"), text("governor"), text("governors"), text("energy"), text("driver"), boolean("writable"), number("max_mhz").optional(), number("mhz").optional().transient()},
               "Each frequency policy: cores that share one speed. governors: what the kernel offers.", [this] {
            std::vector<Pairs> rows;
            for (const FreqPolicy &p : mMachine.policies())
            {
                std::string have;
                for (const std::string &g : p.governors) have += (have.empty() ? "" : ",") + g;
                rows.push_back(known({{"id", p.id}, {"cpus", p.cpus}, {"governor", p.governor}, {"governors", have}, {"energy", p.energy}, {"driver", p.driver}, {"writable", p.writable}, {"max_mhz", num(p.maxMhz)}, {"mhz", num(p.mhz)}}, {"max_mhz", "mhz"}));
            }
            return rows;
        });
        s.list("temps", {text("name"), boolean("cpu"), number("limit_c").unit("°C").optional(), number("c").unit("°C").transient()}, "Each sensor. limit_c: where the processor starts to slow down.", [this] {
            std::vector<Pairs> rows;
            for (const Temperature &t : mNow.temps) rows.push_back(known({{"name", t.name}, {"cpu", t.cpu}, {"limit_c", num(t.limit)}, {"c", num(t.c)}}, {"limit_c"}));
            return rows;
        });
        const std::vector<Field> thread = {integer("pid"), integer("tid"), text("program"), text("thread"), text("role").help("Empty: not known, so it is left alone."), text("scheduling"),
                                           text("cores"), text("wanted").help("The scheduling its role asks for."), text("wanted_cores"), boolean("as_wanted"), integer("on").transient().help("The core it ran on last.")};
        s.list("threads", thread, "The threads of the synos programs and of the audio graph, as they really are.", [this] {
            std::vector<Pairs> rows;
            for (const Thread &t : findThreads(mMachine)) rows.push_back(row(t));
            return rows;
        });
        s.list("roles", {text("role"), text("scheduling"), text("cores"), text("what")}, "The design's thread table, with this machine's cores.", [this] {
            std::vector<Pairs> rows;
            for (const rt::RoleSpec &r : rt::kRoles) { const Attributes a = wanted(r, mCores, {}); rows.push_back({{"role", r.name}, {"scheduling", describe(a)}, {"cores", a.cpus}, {"what", r.what}}); }
            return rows;
        });
        s.list("live_steps", {text("step"), boolean("granted"), text("reason")}, "What the last live on or live off did.", [this] {
            std::vector<Pairs> rows;
            for (const Step &st : mSteps) rows.push_back({{"step", st.name}, {"granted", st.granted}, {"reason", st.reason}});
            return rows;
        });
        s.list("background", {text("work"), text("who"), boolean("held")}, "Work that must pause while Live mode is on or the fast cores are kept for something. Whoever does it obeys; the guard stops nobody.", [this] {
            std::vector<Pairs> rows;
            for (const auto &b : kBackground) rows.push_back({{"work", b.work}, {"who", b.who}, {"held", held()}});
            return rows;
        });
        const std::vector<Field> jitter = {integer("samples"), number("min_us").unit("µs"), number("avg_us").unit("µs"), number("p99_us").unit("µs"), number("max_us").unit("µs"), integer("missed").help("Whole periods slept through."),
                                           boolean("rt").help("Measured WITH real-time priority."), text("scheduling"), text("cores"), text("reason").help("Why not with real-time priority.")};
        s.list("jitter", jitter, "The last measurement: how late a sleeping thread wakes up. No row before the first.", [this] { return mHaveJitter ? std::vector<Pairs>{jitterRow()} : std::vector<Pairs>{}; });

        s.event("stats", {number("cpu_percent").optional(), number("temp_c").optional(), number("mem_used_mb").optional(), number("disk_free_gb").optional(), number("load").optional(), boolean("throttled"),
                          text("governor"), text("cores").help("Percent of each core, in the order of the list cores.")}, "The numbers, at a low rate.");
        s.event("live.changed", {boolean("live"), integer("granted"), integer("denied")}, "Live mode went on or off here; the steps come before it.");
        s.event("focus.changed", {text("doing"), text("why"), text("ui_cores"), text("sound_cores"), text("camera_cores")}, "The fast cores are for something else now.");
        s.event("live.step", {text("step"), boolean("granted"), text("reason")}, "One part of it.");
        s.event("background.hold", {boolean("held"), text("work").help("Separated by commas.")}, "Pause this work, or go on with it.");
        s.event("role.applied", {text("role"), integer("tid"), text("program"), text("thread"), boolean("granted"), text("reason")}, "A thread was given its role, or not.");
        s.event("jitter.done", jitter, "measure jitter finished.");

        s.command("live", {choice("state", {"on", "off"})}, "The machine's side of Live mode. A denied step is reported and the rest goes on.", [this](const Args &a, Reply &r) { live(a.text("state") == "on", r); });
        std::vector<std::string> names{"all"};
        for (const rt::RoleSpec &r : rt::kRoles) names.push_back(r.name);
        s.command("apply", {choice("role", names), integer("tid").key().atLeast(1).optional().help("Give the role to this thread of a synos program, whatever it is called.")},
                  "Give a role's policy, priority and cores to the threads that have it. It stays until the thread ends.", [this](const Args &a, Reply &r) { apply(a, r); });
        s.query("threads", {}, "The list threads.", [this](const Args &, Reply &r) { for (const Thread &t : findThreads(mMachine)) r.record("threads", row(t)); });
        s.query("check", {}, "Is this machine ready for real time? One line for each prerequisite, with the fix.", [this](const Args &, Reply &r) {
            int pass = 0, warn = 0, fail = 0, unknown = 0;
            for (const Finding &f : examine(mMachine, mCores, mRealtime))
            {
                r.record("check", {{"name", f.name}, {"result", f.result}, {"reason", f.reason}, {"fix", f.fix}});
                ++(f.result == "pass" ? pass : f.result == "warn" ? warn : f.result == "fail" ? fail : unknown);
            }
            r.record("summary", {{"pass", pass}, {"warn", warn}, {"fail", fail}, {"unknown", unknown}});
        });
        s.query("sample", {}, "Read the numbers now.", [this](const Args &, Reply &) { sample(); });
        // Queries: they change nothing of the machine, so an agent may still use them while Live mode makes it read only.
        s.query("measure jitter", {integer("seconds").key().unit("s").range(1, 600).def(5), integer("interval_us").key().unit("µs").range(100, 100000).def(1000)},
                  "Measure how late a sleeping thread wakes up, on the audio cores. The answer is the event jitter.done; with --once it is the reply.", [this](const Args &a, Reply &r) { measure(a, r); });
        s.query("measure stop", {}, "End the measurement now; jitter.done still comes.", [this](const Args &, Reply &r) {
            if (!mProbing) { r.fail("nothing is being measured"); return; }
            mProbeStop = true;
        });

        s.onSet([this](const Args &c, std::string &e) { return onSet(c, e); });
        s.onStart([this](std::string &e) { return start(e); });
        s.onStop([this] { stop(); });
    }

    Pairs Guard::row(const Thread &t) const
    {
        const Attributes to = t.role ? wanted(*t.role, mCores, t.is) : focused() ? aside(mCores, t) : Attributes{};
        return {{"pid", t.pid}, {"tid", t.tid}, {"program", t.program}, {"thread", t.name}, {"role", t.role ? t.role->name : ""}, {"scheduling", describe(t.is)}, {"cores", t.is.cpus},
                {"wanted", t.role ? describe(to) : ""}, {"wanted_cores", to.cpus}, {"as_wanted", (!t.role && !focused()) || (t.is.sameSchedule(to) && t.is.cpus == to.cpus)}, {"on", t.lastCore}};
    }
    Pairs Guard::jitterRow() const
    {
        const JitterResult &j = mJitter;
        return {{"samples", j.samples}, {"min_us", round1(j.min)}, {"avg_us", round1(j.avg)}, {"p99_us", round1(j.p99)}, {"max_us", round1(j.max)}, {"missed", j.missed},
                {"rt", j.realtime}, {"scheduling", j.scheduling}, {"cores", j.cores}, {"reason", j.reason}};
    }

    // ── start, stop, the timer ───────────────────────────────────────────────────────────────
    bool Guard::start(std::string &)
    {
        readCores(mSvc.text("audio_cores"));
        mRealtime = realtimeAllowed(mMachine, mFake ? std::function<rt::Grant()>() : [] {
            // A real attempt, on a thread that then ends.
            rt::Grant g;
            std::thread([&g] { g = rt::promote(rt::Role::Audio); }).join();
            return g;
        });
        if (!mPassive)
        {
            const Outcome o = mKeeper.recover();
            if (o.done) mRecovered = "put back " + std::to_string(o.done) + " settings a guard left behind when it was killed";
            if (!o.reason().empty()) mRecovered += (mRecovered.empty() ? "" : "; ") + o.reason();
        }
        mStarted = true;
        if (!mPassive && mSvc.text("speed") != "system") mSpeedReason = applyGovernors(false, mSvc.text("speed")).reason();
        sample();
        if (mOnce)
        {
            // A percentage needs two samples, and there will be no second tick.
            if (!mFake) ::usleep(200000);
            sample();
            return true;
        }
        mTimer = ::timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        if (mTimer < 0) mSvc.fault(std::string("no timer, so the numbers stand still: ") + std::strerror(errno));
        else
        {
            mSvc.addFd(mTimer, POLLIN, [this](short) {
                uint64_t n;
                if (::read(mTimer, &n, sizeof n) == (ssize_t)sizeof n) tick();
            });
            arm();
        }
        return true;
    }
    void Guard::stop()
    {
        joinProbe();
        if (mTimer >= 0) { mSvc.removeFd(mTimer); ::close(mTimer); mTimer = -1; }
        if (mIdleFd >= 0) { ::close(mIdleFd); mIdleFd = -1; }
        if (mPassive) return;
        Outcome o = releaseThreads();
        const Outcome g = mKeeper.governors([](const FreqPolicy &) { return ""; });
        o.denied.insert(o.denied.end(), g.denied.begin(), g.denied.end());
        if (!o.denied.empty()) mSvc.fault("not put back: " + o.reason());
    }
    void Guard::arm()
    {
        if (mTimer < 0) return;
        const int64_t ms = mSvc.integer(mLive && !focused() ? "live_ms" : "sample_ms");
        itimerspec t{};
        t.it_interval = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000};
        t.it_value = t.it_interval;
        ::timerfd_settime(mTimer, 0, &t, nullptr);
    }
    void Guard::tick()
    {
        sample();
        const double ms = (double)mSvc.integer(mLive && !focused() ? "live_ms" : "sample_ms");
        mSinceStats += ms;
        const std::vector<Thread> list = findThreads(mMachine);
        look(list, mSvc.text("focus"));
        // Programs that started since get their role too.
        if (focused()) holdThreads();
        else if (mLive) mKeeper.threads(list, mCores);
        if (mLive || mSinceStats + ms / 2 >= (double)mSvc.integer("stats_ms")) { mSinceStats = 0; emitStats(); }
    }

    // ── what the machine is for (R-GUARD-20 … 23) ────────────────────────────────────────────
    void Guard::readCores(const std::string &choice)
    {
        mBase = rt::readCores(mMachine.root(), choice);
        mCores = rt::focusOn(mBase, mSound, mCamera);
    }
    static double clockMs(clockid_t which)
    {
        timespec t{};
        ::clock_gettime(which, &t);
        return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
    }
    void Guard::look(const std::vector<Thread> &list, const std::string &setting)
    {
        const double now = clockMs(CLOCK_MONOTONIC);
        std::string sound, camera;
        for (const Thread &x : list)
        {
            if (sound.empty() && x.name.compare(0, 6, "audio:") == 0) sound = x.program + "/" + x.name;
            if (camera.empty() && x.name == "video:capture") camera = x.program + "/" + x.name;
        }
        if (!sound.empty()) mSoundAt = now;
        if (!camera.empty()) mCameraAt = now;
        // At once when it begins; a little after it ends, so a stop and a start again change nothing.
        const bool aut = setting == "auto";
        const bool s = aut ? now - mSoundAt < kLinger : setting == "audio", c = aut ? now - mCameraAt < kLinger : setting == "video";
        if (s == mSound && c == mCamera) return;
        focus(s, c, !aut ? (s || c ? "the setting focus" : "") : sound + (sound.empty() || camera.empty() ? "" : ", ") + camera);
    }
    Outcome Guard::holdThreads() { return mKeeper.threads(focused() ? findFamily(mMachine) : findThreads(mMachine), mCores, focused()); }
    Outcome Guard::releaseThreads()
    {
        // Those that started since the last look were born on their parents' cores: held first, so they too get all of them back.
        if (focused()) holdThreads();
        return mKeeper.restoreThreads();
    }
    std::string Guard::holdIdle(bool on)
    {
        if (!on)
        {
            if (mIdleFd >= 0) ::close(mIdleFd);
            mIdleFd = -1;
            return "";
        }
        if (mIdleFd >= 0) return "";
        // The kernel holds off deep sleep for as long as this stays open, so a kill undoes it too.
        const std::string file = mMachine.idleLatencyFile();
        const int32_t us = 0;
        mIdleFd = ::open(file.c_str(), O_WRONLY | O_CLOEXEC);
        if (mIdleFd >= 0 && ::write(mIdleFd, &us, sizeof us) == (ssize_t)sizeof us) return "";
        const int e = errno;
        if (mIdleFd >= 0) ::close(mIdleFd);
        mIdleFd = -1;
        return file + ": " + (e == EACCES ? "not writable for this user (join the group synos)" : std::strerror(e));
    }
    void Guard::sayBackground()
    {
        std::string work;
        for (const auto &b : kBackground) work += (work.empty() ? "" : ",") + std::string(b.work);
        mSvc.emit("background.hold", {{"held", held()}, {"work", work}});
    }
    void Guard::focus(bool sound, bool camera, const std::string &why)
    {
        const bool was = held();
        if (was) releaseThreads();
        if (!focused()) mKeeper.begin((uint64_t)(clockMs(CLOCK_BOOTTIME) / 1e3 * (double)::sysconf(_SC_CLK_TCK)));
        mSound = sound;
        mCamera = camera;
        mWhy = why;
        mCores = rt::focusOn(mBase, sound, camera);
        // What this user may not do is left out: rt_reason and check say what is missing.
        if (held()) holdThreads();
        const Outcome speed = applyGovernors(held(), mSvc.text("speed"));
        if (!held() && mSvc.text("speed") != "system") mSpeedReason = speed.reason();
        holdIdle(held());
        arm();
        mSvc.emit("focus.changed", {{"doing", doing()}, {"why", why}, {"ui_cores", focused() ? rt::formatCpus(mCores.ui) : ""}, {"sound_cores", sound ? rt::formatCpus(mCores.audio) : ""}, {"camera_cores", camera ? rt::formatCpus(mCores.video) : ""}});
        if (was != held()) sayBackground();
    }

    std::string Guard::mediaDir() const
    {
        const std::string d = mSvc.text("media_dir");
        const char *h = std::getenv("HOME");
        return !d.empty() ? d : mFake ? "" : h ? h : "/";
    }

    void Guard::sample()
    {
        const CpuStat before = std::move(mNow.times);
        mNow.times = mMachine.cpuStat();
        mNow.cores.clear();
        mNow.mhz.clear();
        mNow.cpu.reset();
        for (const auto &c : mNow.times)
        {
            const auto was = before.find(c.first);
            const std::optional<double> p = was == before.end() ? std::nullopt : percent(was->second, c.second);
            if (c.first < 0) mNow.cpu = p;
            else mNow.cores[c.first] = p;
        }
        // Cores can be switched off and on.
        rt::CpuList online;
        if (rt::parseCpus(readLine(mMachine.path("/sys/devices/system/cpu/online")), online) && online != mBase.online) readCores(mSvc.text("audio_cores"));
        for (int c : mCores.online) mNow.mhz[c] = mMachine.coreMhz(c);
        mNow.load = mMachine.load();
        mNow.memory = mMachine.memory();
        mNow.disk = mMachine.diskFreeGb(mediaDir());
        mNow.temps = mMachine.temperatures();
        mNow.slow = mMachine.throttling();
    }

    void Guard::emitStats()
    {
        Pairs p;
        const auto add = [&](const char *k, const std::optional<double> &v) { if (v) p.push_back({k, round1(*v)}); };
        add("cpu_percent", mNow.cpu);
        const Temperature *t = Machine::hottest(mNow.temps);
        add("temp_c", t ? std::optional<double>(t->c) : std::nullopt);
        add("mem_used_mb", mNow.memory ? std::optional<double>(mNow.memory->usedMb) : std::nullopt);
        add("disk_free_gb", mNow.disk);
        if (mNow.load) p.push_back({"load", *mNow.load});
        p.push_back({"throttled", !mNow.slow.empty()});
        std::string cores;
        for (int c : mCores.online)
        {
            const auto at = mNow.cores.find(c);
            cores += (cores.empty() ? "" : ",") + (at != mNow.cores.end() && at->second ? std::to_string((int)std::lround(*at->second)) : std::string("-"));
        }
        p.push_back({"governor", governorNames(mMachine.policies())});
        p.push_back({"cores", cores});
        mSvc.emit("stats", p);
    }

    // ── speed, settings ──────────────────────────────────────────────────────────────────────
    std::string Guard::wantGovernor(const FreqPolicy &p, bool live, const std::string &speed) const
    {
        if (live || speed == "full") return "performance";
        if (speed != "balanced") return "";
        for (const char *g : {"schedutil", "ondemand", "conservative", "powersave"})
            // powersave means "balanced" only where the processor chooses its own speed.
            if (std::find(p.governors.begin(), p.governors.end(), g) != p.governors.end() && (std::string(g) != "powersave" || !p.energy.empty())) return g;
        return "schedutil";
    }
    Outcome Guard::applyGovernors(bool live, const std::string &speed)
    {
        return mKeeper.governors([&](const FreqPolicy &p) { return wantGovernor(p, live, speed); });
    }

    bool Guard::onSet(const Args &c, std::string &error)
    {
        if (c.has("audio_cores"))
        {
            const std::string v = c.text("audio_cores");
            rt::CpuList l, online;
            if (v != "auto" && v != "none")
            {
                if (!rt::parseCpus(v, l) || l.empty()) { error = "audio_cores: '" + v + "' is not auto, none or a list like 6-7"; return false; }
                rt::parseCpus(readLine(mMachine.path("/sys/devices/system/cpu/online")), online);
                const rt::CpuList gone = rt::without(l, online);
                if (mStarted && !gone.empty()) { error = "audio_cores: there is no core " + rt::formatCpus(gone) + " (this machine has " + rt::formatCpus(online) + ")"; return false; }
                if (mStarted && l.size() >= online.size()) { error = "audio_cores: one core at least must be left for everything else"; return false; }
            }
            if (mStarted) readCores(v);
        }
        if (!mStarted) return true;   // start() applies it
        if (c.has("speed") && !mPassive) mSpeedReason = applyGovernors(held(), c.text("speed")).reason();
        if (c.has("focus") && !mPassive) mSvc.post([this] { look(findThreads(mMachine), mSvc.text("focus")); });
        if (c.has("sample_ms") || c.has("live_ms")) mSvc.post([this] { arm(); });   // the new value stands after this
        return true;
    }

    // ── Live mode ────────────────────────────────────────────────────────────────────────────
    void Guard::live(bool on, Reply &r)
    {
        if (mPassive) { r.fail("live: needs the running service; with --once nothing would be left to put things back"); return; }
        if (on != mLive)
        {
            mSteps.clear();
            const auto step = [&](const char *name, bool granted, const std::string &reason) { mSteps.push_back({name, granted, reason}); };
            const bool before = held();
            const Outcome g = applyGovernors(on || focused(), mSvc.text("speed"));
            const bool none = mMachine.policies().empty();
            step("governor", g.denied.empty() && !none, none ? "the kernel offers no frequency scaling here" : g.reason());

            const Outcome t = on || focused() ? holdThreads() : releaseThreads();
            step("threads", t.denied.empty(), t.denied.empty() && t.notes.empty() && !t.done ? "no thread to change" : t.reason());

            const std::string idle = holdIdle(on || focused());
            step("idle_states", idle.empty(), idle);
            mLive = on;
            arm();
            step("background", true, held() ? "asked to pause" : "may go on");
            step("sampling", true, "every " + std::to_string(mSvc.integer(on && !focused() ? "live_ms" : "sample_ms")) + " ms");
            if (!on) mSpeedReason = mSvc.text("speed") == "system" ? "" : g.reason();

            if (before != held()) sayBackground();
            int granted = 0;
            for (const Step &s : mSteps) { granted += s.granted; mSvc.emit("live.step", {{"step", s.name}, {"granted", s.granted}, {"reason", s.reason}}); }
            mSvc.emit("live.changed", {{"live", on}, {"granted", granted}, {"denied", (int)mSteps.size() - granted}});
        }
        for (const Step &s : mSteps) r.record("live_steps", {{"step", s.name}, {"granted", s.granted}, {"reason", s.reason}});
    }

    void Guard::apply(const Args &a, Reply &r)
    {
        if (mPassive) { r.fail("apply: needs the running service, not --once"); return; }
        const std::string name = a.text("role");
        const rt::RoleSpec *only = rt::findRole(name);
        std::vector<Thread> list;
        for (Thread &t : findThreads(mMachine))
        {
            if (a.has("tid") ? t.tid != (int)a.integer("tid") : !t.role || (only && t.role != only)) continue;
            if (a.has("tid") && only) t.role = only;
            list.push_back(t);
        }
        if (a.has("tid") && list.empty()) { r.fail("tid: " + a.text("tid") + " is not a thread of a synos program"); return; }
        if (a.has("tid") && !list[0].role) { r.fail("role: the thread " + list[0].name + " has none; name one"); return; }
        if (list.empty()) { r.fail("role: no running thread has the role " + name); return; }
        bool any = false;
        std::string why;
        for (const Thread &t : list)
        {
            const Attributes to = wanted(*t.role, mCores, t.is);
            const Applied done = change(mMachine, *mSetter, t, to, false);
            any = any || done.changed || done.denied.empty();
            std::string reason;
            for (const std::string &d : done.denied) reason += (reason.empty() ? "" : "; ") + d;
            why += (why.empty() || reason.empty() ? "" : "; ") + reason;
            const Pairs p{{"role", t.role->name}, {"tid", t.tid}, {"program", t.program}, {"thread", t.name}, {"granted", done.denied.empty()}, {"reason", reason}};
            r.record("role.applied", p);
            mSvc.emit("role.applied", p);
        }
        if (!any) r.fail("denied: " + why);
    }

    // ── measuring ────────────────────────────────────────────────────────────────────────────
    void Guard::measure(const Args &a, Reply &r)
    {
        if (mProbing) { r.fail("a measurement is running; measure stop ends it"); return; }
        joinProbe();
        const double seconds = a.number("seconds");
        const long interval = (long)a.integer("interval_us");
        // In a private root the cores are not this machine's.
        const rt::CpuList cores = mCores.kept && !mFake ? mCores.audio : rt::CpuList{};
        if (mOnce)
        {
            std::thread([&] { mJitter = measureJitter(seconds, interval, cores, mProbeStop); }).join();
            mHaveJitter = true;
            r.record("jitter", jitterRow());
            return;
        }
        mProbing = true;
        mProbe = std::thread([this, seconds, interval, cores] {
            const JitterResult j = measureJitter(seconds, interval, cores, mProbeStop);
            mSvc.post([this, j] {
                mJitter = j;
                mProbing = false;
                mHaveJitter = true;
                mSvc.emit("jitter.done", jitterRow());
            });
        });
    }
}
}
