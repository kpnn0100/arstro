#include "Agent.h"
#include "../core/Command.h"
#include "svc/Paths.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "svc/Log.h"

namespace arstro
{
namespace cc
{
    using Clock = std::chrono::steady_clock;

    std::string agentLogPath()
    {
        const char *state = std::getenv("XDG_STATE_HOME"), *home = std::getenv("HOME");
        const std::string base = state && *state ? state : home && *home ? std::string(home) + "/.local/state" : "";
        return base.empty() ? "" : base + "/synos/agent/agent.log";
    }

    Agent::Agent(Limits limits)
        : services([this](const std::string &service, const std::string &event) {
              mEvents.emplace_back(service, event);
              if (mEvents.size() > kKept) { mEvents.pop_front(); ++mLost; }
          }),
          mLimits(limits), mLogPath(agentLogPath())
    {
        std::string why;
        const size_t dir = mLogPath.rfind('/');
        if (mLogPath.empty() || !svc::makeDirs(mLogPath.substr(0, dir), why))
        {
            std::fprintf(stderr, "synos-cc mcp: no log file: %s\n", mLogPath.empty() ? "HOME is not set" : why.c_str());
            mLogPath.clear();
        }
        services.agent = true;
        services.scan();
        services.pump(0);
    }

    Agent::~Agent()
    {
        for (const std::string &name : services.names())
            if (name == kShell) services.run(kShell, "agent detach", 500);
    }

    void Agent::idle()
    {
        if (Clock::now() - mLooked > std::chrono::seconds(1))
        {
            mLooked = Clock::now();
            services.scan();
        }
        services.pump(0);
    }

    // ── the limits ───────────────────────────────────────────────────────────────────────────
    /** `live=true`, `setting live=true` or `live on`: 1 on, 0 off, -1 the line is about something else. */
    static int liveLine(std::string l)
    {
        if (l.compare(0, 8, "setting ") == 0) l.erase(0, 8);
        if (l.compare(0, 5, "live=") != 0 && l.compare(0, 5, "live ") != 0) return -1;
        const std::string v = l.substr(5, l.find(' ', 5) - 5);
        return v == "false" || v == "off" || v == "0" || v == "no" ? 0 : 1;
    }

    std::string Agent::refusal(const std::string &what)
    {
        if (mLimits.readOnly) return "read-only — this server was started with --read-only: " + what;

        const svc::Result s = services.run(kShell, "state", 1500);
        if (s.ok)
        {
            mWasLive = false;
            for (const std::string &l : s.lines)
                if (liveLine(l) == 1) mWasLive = true;
            if (mWasLive) return "live mode — the agent is read-only: " + what;
        }
        else if (mWasLive) return "live mode — the agent is read-only (the shell went away while it was on): " + what;
        else if (svc::available(kShell)) return "the shell does not say whether Live mode is on (" + s.error + "), so nothing was changed: " + what;

        const auto now = Clock::now();
        while (!mSent.empty() && now - mSent.front() >= std::chrono::seconds(1)) mSent.pop_front();
        if (mLimits.rate > 0 && (int)mSent.size() >= mLimits.rate)
            return "rate limit — at most " + std::to_string(mLimits.rate) + " changing lines a second: " + what;
        mSent.push_back(now);
        return "";
    }

    svc::Result Agent::run(const std::string &service, const std::string &line, int timeoutMs)
    {
        svc::Result r;
        if (!services.known(service, r.error)) return r;
        const std::string what = service + " " + line;
        const std::vector<std::string> w = shell::splitWords(line);
        // `agent …` would take the mark off, `--origin user …` would speak as the person (R-MCP-12).
        if (service == kShell && !w.empty() && (w[0] == "agent" || w[0].compare(0, 8, "--origin") == 0))
        {
            r.error = "who is speaking is not for the agent to say: " + what;
            log("agent.refused", service, line, r.error);
            return r;
        }
        if (services.isQuery(service, line)) return services.run(service, line, timeoutMs);

        r.error = refusal(what);
        if (!r.error.empty())
        {
            log("agent.refused", service, line, r.error);
            return r;
        }
        r = services.run(service, line, timeoutMs);
        log("agent.command", service, line, r.ok ? "ok" : "error: " + r.error);
        return r;
    }

    void Agent::log(const char *event, const std::string &service, const std::string &line, const std::string &result)
    {
        svc::Event e;
        e.name = event;
        e.fields = {{"service", service}, {"line", svc::maskSecrets(line)}, {"result", result}};
        const std::string text = svc::formatRecord(e);
        std::fprintf(stderr, "[evt] %s\n", text.c_str());
        if (mLogPath.empty()) return;

        struct stat st{};
        if (::stat(mLogPath.c_str(), &st) == 0 && st.st_size > 1 << 20) std::rename(mLogPath.c_str(), (mLogPath + ".1").c_str());
        const int fd = ::open(mLogPath.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
        if (fd < 0) return;
        char when[32];
        const std::time_t t = std::time(nullptr);
        std::tm tm{};
        ::localtime_r(&t, &tm);
        std::strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%S%z ", &tm);
        const std::string out = when + text + "\n";
        (void)!::write(fd, out.data(), out.size());
        ::close(fd);
    }

    // ── the events ───────────────────────────────────────────────────────────────────────────
    Agent::Taken Agent::take(const std::string &service, size_t from)
    {
        Taken t;
        // `from` counts every event ever kept; those before it stay for a later call.
        size_t i = from > mLost ? from - mLost : 0;
        if (from == 0) { t.lost = mLost; mLost = 0; }
        else if (from < mLost) t.lost = mLost - from;
        while (i < mEvents.size())
        {
            if (!service.empty() && mEvents[i].first != service) { ++i; continue; }
            if (t.lines.size() == kAnswer) { ++t.left; ++i; continue; }
            t.lines.push_back(mEvents[i].first + " " + mEvents[i].second);
            mEvents.erase(mEvents.begin() + (long)i);
        }
        return t;
    }

    bool Agent::saw(const std::string &service, const std::string &prefix, std::string *event) const
    {
        for (const auto &e : mEvents)
            if ((service.empty() || e.first == service) && e.second.compare(0, prefix.size(), prefix) == 0)
            {
                if (event) *event = e.second;
                return true;
            }
        return false;
    }
}
}
