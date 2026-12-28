/*
 *  synos-audio — Audio: the sound policy of the machine, as a synos service (R-AUDIO-1). It decides from
 *  the plain Graph a Backend keeps, and asks the Backend for changes. It never sees a sample.
 */
#pragma once
#include "Backend.h"
#include "Routes.h"
#include "svc/Main.h"
#include <chrono>

namespace arstro
{
namespace audio
{
    class Audio
    {
    public:
        Audio(svc::Service &svc, const svc::Options &options, std::unique_ptr<Backend> backend);
        Audio(const Audio &) = delete;

        /** How long PipeWire may take to confirm a request (R-AUDIO-16). Tests make it short. */
        int confirmMs = 2000;

    private:
        using Time = std::chrono::steady_clock;
        /** Something asked for and not seen yet. */
        struct Pending
        {
            std::string what;
            std::function<bool(const Graph &)> done;
            Time::time_point until;
            uint32_t output = 0, input = 0;      // a link: its ports
            bool route = false;                  // a remembered one
        };
        /** What the running graph under one driver last said. */
        struct Driver
        {
            BlockReport last;
            Time::time_point at;
        };
        struct ClockNow
        {
            int rate = 0, quantum = 0;
            bool running = false;
            double latency = 0, input = 0;       // ms
            bool reported = false, inputReported = false;
            double roundTrip() const { return latency + input; }
            bool operator==(const ClockNow &o) const
            { return rate == o.rate && quantum == o.quantum && running == o.running && latency == o.latency && input == o.input; }
        };
        struct Figure { std::string name, kind, value, unit, how; };
        static svc::Pairs fields(const Figure &f);

        void declareModel();
        void declareCommands();

        // the graph changed
        void changed();
        void compare(const Graph &was, const Graph &now);
        void settle();
        /** Connect the remembered routes that touch one of these ports; what happened, one line each. */
        std::vector<std::string> reconnect(const std::map<uint32_t, Port> &ports);
        void refreshClock();
        ClockNow clockNow() const;
        const Driver *mainDriver() const;
        std::string notice() const;

        // drop-outs
        void block(const BlockReport &b);
        void reportXruns();
        void tick();

        // commands
        bool present(svc::Reply &r) const;
        /** Run a request. It is pending before the back end can answer, and replaces an older one for the
         *  same `what`: of a slider's hundred volumes only the last must arrive. */
        bool request(Pending p, const std::function<bool(std::string &)> &run, std::string &error);
        const Node *findNode(const std::string &text, svc::Reply &r) const;
        bool ends(const std::string &text, bool output, std::vector<uint32_t> &ports, std::string &error) const;
        bool connect(uint32_t output, uint32_t input, bool route, std::string &error);
        std::string loop(uint32_t outputNode, uint32_t inputNode) const;
        bool linked(uint32_t output, uint32_t input) const;
        void link(const svc::Args &a, svc::Reply &r);
        void unlink(const svc::Args &a, svc::Reply &r);
        void setDefault(bool output, const svc::Args &a, svc::Reply &r);
        void routesSave(svc::Reply &r);
        void measure(const svc::Args &a, svc::Reply &r);
        void measured();
        bool applyClock(const char *key, const std::string &value, std::string &error);

        svc::Service &svc;
        svc::Options mOptions;
        std::unique_ptr<Backend> mBackend;
        Graph mSeen;
        ClockNow mClock;
        bool mComparing = false, mAgain = false;
        std::vector<Pending> mPending;
        std::vector<Route> mRoutes;
        std::string mRoutesFile;

        std::map<uint32_t, Driver> mDrivers;
        int64_t mXruns = 0, mUnreported = 0;
        std::string mLastXrun, mLastXrunNode, mLastXrunDriver;
        Time::time_point mReportedAt{};

        std::vector<Figure> mFigures;
        bool mMeasuring = false;
        bool mWindowOver = false;            // a block from after it has been reported
        int64_t mMeasureFrom = 0, mMeasureUntil = 0;   // ns, as BlockReport::at
        int64_t mBlocks = 0, mBlockXruns = 0;
        double mBusySum = 0, mBusyMax = 0;
    };
}
}
