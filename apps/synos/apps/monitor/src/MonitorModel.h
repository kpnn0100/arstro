/*
 *  synos.monitor — MonitorModel: the services' lines in, what the cards say out (R-MON-13). No window, no
 *  socket, no clock of its own.
 *
 *  A number is a std::optional: a value nobody reported is absent, and `figure()` writes it as "—"
 *  (R-MON-2). When a service goes, its numbers go with it; what it said before stays in the history, at the
 *  time it was said.
 */
#pragma once
#include "ServiceFeed.h"
#include <deque>
#include <optional>
#include <utility>

namespace arstro
{
namespace monitor
{
    using Number = std::optional<double>;

    constexpr const char *kUnknown = "—";
    /** With `decimals` places and the unit after it, or "—". */
    std::string figure(const Number &v, int decimals, const std::string &unit = "");
    /** A word the service left empty is not known either. */
    std::string word(const std::string &s);

    /** Samples and when they came; at most kLength of them (R-MON-3). */
    struct History
    {
        static constexpr size_t kLength = 240;
        struct Sample { double at; Number value; };
        std::deque<Sample> samples;
        void add(double at, const Number &v)
        {
            samples.push_back({at, v});
            while (samples.size() > kLength) samples.pop_front();
        }
        /** Nothing is known from here on: the line ends. */
        void cut(double at) { if (!samples.empty() && samples.back().value) add(at, {}); }
    };

    enum class Life { Unknown, Missing, Reading, Here };

    struct Core
    {
        int id = 0;
        std::string kind;
        bool audio = false;
        Number percent, mhz;
    };
    struct Thread
    {
        std::string program, name, role, scheduling, cores, wanted, wantedCores;
        bool asWanted = true;
    };
    struct Check { std::string name, result, reason, fix; };
    /** Drop-outs that came as one event. `at` is this app's steady time; `clock` the time of day. */
    struct Dropout
    {
        double at = 0;
        std::string clock, node;
        int count = 1;
    };
    struct Jitter
    {
        Number min, avg, p99, max, missed, samples;
        bool rt = false;
        std::string scheduling, cores, reason;
    };

    struct Guard
    {
        Life life = Life::Unknown;
        bool available = false, live = false, throttled = false, rtGranted = false, kernelRt = false, measuring = false;
        std::string reason, governor, throttleReason, rtReason, kernel;
        Number cpu, temp, tempLimit, memUsed, memTotal, diskFree, load;
        std::vector<Core> cores;
        std::vector<Thread> threads;
        std::vector<Check> checks;
        bool checking = false;
        std::optional<Jitter> jitter;
        std::string jitterError;           // why it could not be measured
        double measureFrom = 0, measureTo = 0;   // steady ms, while this app waits for its measurement
    };
    struct Sound
    {
        Life life = Life::Unknown;
        bool available = false, counted = false, running = false, estimated = false;
        std::string reason, output, lastTime, lastNode;
        Number rate, quantum, block, latency, load, xruns;
    };
    struct Time
    {
        Life life = Life::Unknown;
        bool available = false, playing = false, midi = false, locked = false, rtGranted = false;
        std::string reason, signature, rtReason;
        Number bpm, late, jitter, jitterPeak;
    };

    class MonitorModel : public feed::Model
    {
    public:
        static constexpr double kSampleMs = 2000;      // how often the numbers that no event brings are asked for
        static constexpr double kThreadsMs = 10000;    // the guard looks at every process for these
        static constexpr double kStaleMs = 15000;      // three of the guard's slowest reports: then it is silent
        static constexpr int kMeasureS = 5;
        static constexpr size_t kDropouts = 64;

        void opened(const std::string &service) override;
        void missing(const std::string &service) override;
        void event(const std::string &service, const svc::Event &e) override;
        void reply(const std::string &service, const std::string &line, const svc::Result &r) override;
        void tick(double nowMs) override;
        std::vector<feed::Ask> take() override { return std::exchange(mAsks, {}); }
        unsigned revision() const override { return mRevision; }

        // ── from the finger ──────────────────────────────────────────────────────────────────
        void measure();
        void checkAgain();
        /** Behind another app only the history goes on (R-MON-11). */
        void setInFront(bool on) { mInFront = on; mNextThreads = 0; }

        // ── to the view ──────────────────────────────────────────────────────────────────────
        struct View
        {
            Guard guard;
            Sound sound;
            Time time;
            History cpu, load;
            std::deque<Dropout> dropouts;
            double now = 0;
        };
        const View &view() const { return mView; }

        /** The time of day, "13:04:22"; a test sets its own. */
        std::string (*clockText)() = nullptr;

    private:
        void ask(const std::string &service, const std::string &line);
        void changed() { ++mRevision; }
        void readGuard(const svc::State &s);
        void readSound(const svc::State &s);
        void readTime(const svc::State &s);
        void threads(const std::vector<svc::Record> &rows);
        static Jitter jitterOf(const svc::Record &r);

        View mView;
        std::vector<feed::Ask> mAsks;
        std::vector<feed::Ask> mWaiting;       // sent and not answered: never asked twice at once
        double mNext = 0, mSampled = -kSampleMs, mNextThreads = 0, mHeard = 0;
        bool mInFront = true;
        unsigned mRevision = 0;
    };
}
}
