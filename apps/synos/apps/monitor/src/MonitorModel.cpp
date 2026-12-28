#include "MonitorModel.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <tuple>

namespace arstro
{
namespace monitor
{
    namespace
    {
        using svc::Record;

        Number numberOf(const std::string &text)
        {
            char *end = nullptr;
            const double v = std::strtod(text.c_str(), &end);
            if (text.empty() || end == text.c_str() || *end || !std::isfinite(v)) return {};
            return v;
        }
        Number field(const Record &r, const char *key) { return numberOf(r.text(key)); }
        Number field(const svc::State &s, const char *key) { return numberOf(s.text(key)); }

        bool same(const Sound &a, const Sound &b)
        {
            const auto all = [](const Sound &s) {
                return std::tie(s.life, s.available, s.counted, s.running, s.estimated, s.reason, s.output, s.lastTime, s.lastNode, s.rate, s.quantum, s.block, s.latency, s.load, s.xruns);
            };
            return all(a) == all(b);
        }
        bool same(const Time &a, const Time &b)
        {
            const auto all = [](const Time &t) {
                return std::tie(t.life, t.available, t.playing, t.midi, t.locked, t.rtGranted, t.reason, t.signature, t.rtReason, t.bpm, t.late, t.jitter, t.jitterPeak);
            };
            return all(a) == all(b);
        }

        std::string timeOfDay()
        {
            const std::time_t t = std::time(nullptr);
            std::tm tm{};
            localtime_r(&t, &tm);
            char b[16];
            std::strftime(b, sizeof b, "%H:%M:%S", &tm);
            return b;
        }
    }

    std::string figure(const Number &v, int decimals, const std::string &unit)
    {
        if (!v) return kUnknown;
        char b[48];
        std::snprintf(b, sizeof b, "%.*f", decimals, *v);
        std::string s = b;
        if (s.find_first_not_of("-0.") == std::string::npos && s[0] == '-') s.erase(0, 1);
        return unit.empty() ? s : s + " " + unit;
    }
    std::string word(const std::string &s) { return s.empty() ? kUnknown : s; }

    void MonitorModel::ask(const std::string &service, const std::string &line)
    {
        const feed::Ask a{service, line};
        if (std::find(mWaiting.begin(), mWaiting.end(), a) != mWaiting.end()) return;
        mWaiting.push_back(a);
        mAsks.push_back(a);
    }

    void MonitorModel::opened(const std::string &service)
    {
        // Answers still open belonged to the old connection.
        mWaiting.erase(std::remove_if(mWaiting.begin(), mWaiting.end(), [&](const feed::Ask &a) { return a.service == service; }), mWaiting.end());
        Life *life = service == "guard" ? &mView.guard.life : service == "audio" ? &mView.sound.life : service == "clock" ? &mView.time.life : nullptr;
        if (!life) return;
        if (*life != Life::Here) *life = Life::Reading;
        ask(service, "state --full");
        if (service == "guard") checkAgain();
        changed();
    }

    void MonitorModel::missing(const std::string &service)
    {
        // The numbers go with the one who said them.
        if (service == "guard")
        {
            mView.guard = Guard();
            mView.guard.life = Life::Missing;
            mView.cpu.cut(mView.now);
        }
        else if (service == "audio")
        {
            mView.sound = Sound();
            mView.sound.life = Life::Missing;
            mView.load.cut(mView.now);
        }
        else if (service == "clock")
        {
            mView.time = Time();
            mView.time.life = Life::Missing;
        }
        changed();
    }

    void MonitorModel::event(const std::string &service, const svc::Event &e)
    {
        if (service == "guard")
        {
            Guard &g = mView.guard;
            if (e.name == "stats")
            {
                if (g.life != Life::Here) return;
                mHeard = mView.now;
                g.cpu = field(e, "cpu_percent");
                g.temp = field(e, "temp_c");
                g.memUsed = field(e, "mem_used_mb");
                g.diskFree = field(e, "disk_free_gb");
                g.load = field(e, "load");
                if (e.flag("throttled") != g.throttled) ask("guard", "state --full");   // the reason is only there
                g.throttled = e.flag("throttled");
                g.governor = e.text("governor");
                // "12,30,-,…" in the order of the list cores; "-" is not known
                const std::string all = e.text("cores");
                size_t at = 0;
                for (Core &c : g.cores)
                {
                    const size_t comma = std::min(all.find(',', at), all.size());
                    c.percent = at < all.size() ? numberOf(all.substr(at, comma - at)) : Number();
                    at = comma + 1;
                }
                mView.cpu.add(mView.now, g.cpu);
                // The other questions go with this report, so one stretch of drawing shows all the answers.
                if (mView.now - mSampled >= kSampleMs * 0.75) mNext = 0;
                changed();
            }
            else if (e.name == "jitter.done")
            {
                g.jitter = jitterOf(e);
                g.measuring = false;
                g.measureFrom = g.measureTo = 0;
                changed();
            }
            else if (e.name == "live.changed" || e.name == "setting.changed" || e.name == "role.applied")
            {
                ask("guard", "state --full");
                if (e.name == "live.changed") checkAgain();
            }
        }
        else if (service == "audio")
        {
            if (e.name == "xrun")
            {
                const int n = std::max(1, (int)e.number("count", 1));
                // Two inside one tick are still two: the view tells them apart by their time.
                const double at = mView.dropouts.empty() ? mView.now : std::max(mView.now, mView.dropouts.back().at + 1.0);
                mView.dropouts.push_back({at, clockText ? clockText() : timeOfDay(), e.text("node"), n});
                while (mView.dropouts.size() > kDropouts) mView.dropouts.pop_front();
                mView.sound.xruns = field(e, "total");
                changed();
            }
            if (e.name == "xrun" || e.name == "clock.changed" || e.name == "available.changed" || e.name == "output.changed" || e.name == "setting.changed")
                ask("audio", "state --full");
        }
        else if (service == "clock" && e.name != "rejected" && e.name != "client.dropped") ask("clock", "state --full");
    }

    void MonitorModel::reply(const std::string &service, const std::string &line, const svc::Result &r)
    {
        mWaiting.erase(std::remove(mWaiting.begin(), mWaiting.end(), feed::Ask{service, line}), mWaiting.end());
        if (line == "state --full")
        {
            if (!r.ok) return;     // silence; the next sample asks again
            const svc::State s(r.lines);
            // Asked every two seconds: an answer that says nothing new costs no frame (R-MON-11).
            if (service == "guard") readGuard(s);
            else if (service == "audio")
            {
                const Sound before = mView.sound;
                readSound(s);
                if (same(before, mView.sound) && !mView.sound.load) return;
            }
            else if (service == "clock")
            {
                const Time before = mView.time;
                readTime(s);
                if (same(before, mView.time)) return;
            }
            changed();
        }
        else if (line == "threads" && r.ok)
        {
            threads(svc::State(r.lines).rows("threads"));
            changed();
        }
        else if (line == "check")
        {
            Guard &g = mView.guard;
            g.checking = false;
            if (r.ok)
            {
                g.checks.clear();
                for (const Record &c : svc::State(r.lines).rows("check")) g.checks.push_back({c.text("name"), c.text("result"), c.text("reason"), c.text("fix")});
            }
            changed();
        }
        else if (line.compare(0, 14, "measure jitter") == 0 && !r.ok)
        {
            mView.guard.jitterError = r.error;
            mView.guard.measuring = false;
            mView.guard.measureFrom = mView.guard.measureTo = 0;
            changed();
        }
    }

    void MonitorModel::threads(const std::vector<Record> &rows)
    {
        std::vector<Thread> out;
        for (const Record &t : rows)
            out.push_back({t.text("program"), t.text("thread"), t.text("role"), t.text("scheduling"), t.text("cores"), t.text("wanted"), t.text("wanted_cores"), t.flag("as_wanted")});
        // The urgent roles first, in the order of the design's table; a thread without a role last.
        static const char *const order[] = {"irq", "audio", "clock", "midi", "compositor", "video", "app", "background"};
        const auto rank = [](const Thread &t) { return std::find(std::begin(order), std::end(order), t.role) - std::begin(order); };
        std::stable_sort(out.begin(), out.end(), [&](const Thread &a, const Thread &b) { return rank(a) < rank(b); });
        mView.guard.threads = std::move(out);
    }

    Jitter MonitorModel::jitterOf(const Record &r)
    {
        return {field(r, "min_us"), field(r, "avg_us"), field(r, "p99_us"), field(r, "max_us"), field(r, "missed"), field(r, "samples"),
                r.flag("rt"), r.text("scheduling"), r.text("cores"), r.text("reason")};
    }

    void MonitorModel::readGuard(const svc::State &s)
    {
        Guard &g = mView.guard;
        g.life = Life::Here;
        g.available = s.flag("available");
        g.reason = s.text("reason");
        g.live = s.flag("live");
        g.cpu = field(s, "cpu_percent");
        g.temp = field(s, "temp_c");
        g.governor = s.text("governor");
        g.rtGranted = s.flag("rt_granted");
        g.rtReason = s.text("rt_reason");
        g.memUsed = field(s, "mem_used_mb");
        g.memTotal = field(s, "mem_total_mb");
        g.diskFree = field(s, "disk_free_gb");
        g.load = field(s, "load");
        g.throttled = s.flag("throttled");
        g.throttleReason = s.text("throttle_reason");
        g.kernel = s.text("kernel");
        g.kernelRt = s.flag("kernel_rt");
        g.measuring = s.flag("measuring") || g.measureTo > mView.now;
        g.tempLimit.reset();
        for (const Record &t : s.rows("temps"))
        {
            const Number limit = t.flag("cpu") ? field(t, "limit_c") : Number();
            if (limit && (!g.tempLimit || *limit < *g.tempLimit)) g.tempLimit = limit;
        }
        g.cores.clear();
        for (const Record &c : s.rows("cores")) g.cores.push_back({(int)c.number("id"), c.text("kind"), c.flag("audio"), field(c, "percent"), field(c, "mhz")});
        threads(s.rows("threads"));
        const std::vector<Record> j = s.rows("jitter");
        if (!j.empty()) g.jitter = jitterOf(j.back());
        mHeard = mView.now;
        mView.cpu.add(mView.now, g.cpu);
    }

    void MonitorModel::readSound(const svc::State &s)
    {
        Sound &a = mView.sound;
        a.life = Life::Here;
        a.available = s.flag("available");
        a.reason = s.text("reason");
        a.counted = a.available && s.flag("xruns_measured");
        a.running = a.available && s.text("clock_from") == "running";
        a.estimated = s.text("latency_from") != "device";
        const auto positive = [&](const char *key) {
            const Number v = a.available ? field(s, key) : Number();
            return v && *v > 0 ? v : Number();     // no graph has a rate of 0: it is not known
        };
        a.rate = positive("rate_now");
        a.quantum = positive("quantum_now");
        a.block = positive("block_ms");
        a.latency = positive("latency_ms");
        // The service says 0 while nothing runs or nobody looks. That is not a measured 0.
        a.load = a.running && a.counted ? field(s, "load_percent") : Number();
        a.xruns = a.counted ? field(s, "xruns") : Number();
        a.lastTime = a.counted ? s.text("last_xrun") : "";
        a.lastNode = a.counted ? s.text("last_xrun_node") : "";
        a.output = s.text("output");
        for (const Record &n : s.rows("nodes"))
            if (n.text("name") == a.output && !n.text("description").empty()) a.output = n.text("description");
        if (a.load) mView.load.add(mView.now, a.load);
        else mView.load.cut(mView.now);
    }

    void MonitorModel::readTime(const svc::State &s)
    {
        Time &c = mView.time;
        c.life = Life::Here;
        c.available = s.flag("available");
        c.reason = s.text("reason");
        c.playing = s.flag("playing");
        c.midi = s.text("source") == "midi";
        c.locked = s.flag("midi_locked");
        c.rtGranted = s.flag("rt_granted");
        c.rtReason = s.text("rt_reason");
        c.signature = s.text("signature");
        c.bpm = field(s, "bpm");
        // 0 is what it says before the first wake-up of its thread, and without a MIDI clock.
        c.late = field(s, "wake_late_us");
        if (c.late && *c.late <= 0) c.late.reset();
        c.jitter = c.locked ? field(s, "midi_jitter_ms") : Number();
        c.jitterPeak = c.locked ? field(s, "midi_jitter_peak_ms") : Number();
    }

    void MonitorModel::tick(double nowMs)
    {
        mView.now = nowMs;
        Guard &g = mView.guard;
        if (g.life == Life::Here && nowMs - mHeard > kStaleMs)
        {
            // It is connected and says nothing: the last numbers are not the present ones.
            mHeard = nowMs;
            g.cpu.reset(); g.temp.reset(); g.memUsed.reset(); g.diskFree.reset(); g.load.reset();
            for (Core &c : g.cores) c.percent.reset();
            mView.cpu.cut(nowMs);
            ask("guard", "state --full");
            changed();
        }
        if (g.measureTo > 0 && nowMs > g.measureTo + 5000)
        {
            g.measureFrom = g.measureTo = 0;
            g.measuring = false;
            g.jitterError = "synos-guard sent no result.";
            changed();
        }
        if (nowMs >= mNext)
        {
            mSampled = nowMs;
            mNext = nowMs + (g.life == Life::Here ? kSampleMs * 1.3 : kSampleMs);   // with a guard, its report comes first
            if (mView.sound.life == Life::Here || mView.sound.life == Life::Reading) ask("audio", "state --full");
            if (mInFront && (mView.time.life == Life::Here || mView.time.life == Life::Reading)) ask("clock", "state --full");
            if (g.life == Life::Reading) ask("guard", "state --full");
        }
        if (mInFront && g.life == Life::Here && nowMs >= mNextThreads)
        {
            if (mNextThreads > 0) ask("guard", "threads");
            mNextThreads = nowMs + kThreadsMs;
        }
    }

    void MonitorModel::measure()
    {
        Guard &g = mView.guard;
        if (g.life != Life::Here || g.measuring) return;
        g.measuring = true;
        g.jitterError.clear();
        g.measureFrom = mView.now;
        g.measureTo = mView.now + kMeasureS * 1000.0;
        ask("guard", "measure jitter seconds=" + std::to_string(kMeasureS));
        changed();
    }

    void MonitorModel::checkAgain()
    {
        if (mView.guard.life == Life::Missing || mView.guard.life == Life::Unknown) return;
        mView.guard.checking = true;
        ask("guard", "check");
        changed();
    }
}
}
