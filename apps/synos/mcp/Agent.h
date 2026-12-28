/*
 *  synos-cc mcp — Agent: what is different when the one typing is an agent (R-MCP-12…16).
 *
 *  Every line a tool sends goes through run(). It marks the connection, refuses what an agent may not
 *  do now, counts the changes, and writes down each one. It never looks at what a command means:
 *  whether it changes anything is what the service's own API document says.
 */
#pragma once
#include "../cli/Services.h"
#include <chrono>
#include <deque>

namespace arstro
{
namespace cc
{
    struct Limits
    {
        bool readOnly = false;
        int rate = 30;  // changing lines in any one second; 0 = no limit
    };

    class Agent
    {
    public:
        explicit Agent(Limits limits);
        ~Agent();
        Agent(const Agent &) = delete;
        Agent &operator=(const Agent &) = delete;

        /** The one way a tool reaches a service. */
        svc::Result run(const std::string &service, const std::string &line, int timeoutMs = 5000);
        /** The same for a line this front end wrote itself to look at something and that leaves
         *  nothing behind (a picture into a private directory): no limit applies. */
        svc::Result look(const std::string &service, const std::string &line) { return services.run(service, line); }

        /** Events kept since they were last taken, oldest first, as `service event…`. */
        struct Taken { std::vector<std::string> lines; size_t lost = 0, left = 0; };
        /** Those of one service ("" = all), from the position `from` on; at most kAnswer of them. */
        Taken take(const std::string &service = "", size_t from = 0);
        size_t kept() const { return mEvents.size() + mLost; }
        bool saw(const std::string &service, const std::string &prefix, std::string *event = nullptr) const;

        /** Keep connections and events moving while no tool runs. */
        void idle();

        Services services;

        static constexpr size_t kKept = 2000, kAnswer = 500;

    private:
        /** Why this changing line may not go now; "" when it may. */
        std::string refusal(const std::string &what);
        void log(const char *event, const std::string &service, const std::string &line, const std::string &result);

        Limits mLimits;
        std::deque<std::pair<std::string, std::string>> mEvents;  // service, event
        size_t mLost = 0;
        bool mWasLive = false;
        std::deque<std::chrono::steady_clock::time_point> mSent;
        std::chrono::steady_clock::time_point mLooked;
        std::string mLogPath;
    };

    /** `$XDG_STATE_HOME/synos/agent/agent.log`, else under `~/.local/state`. */
    std::string agentLogPath();
}
}
