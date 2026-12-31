/*
 *  synos-control — ControlService: the tables and what they do (REQUIREMENTS.md).
 *
 *  What a person asked for (routes, clock ports) is kept by NAME in Wanted lists and in the state file. What is
 *  there now comes from the backend. refresh() compares the two after every change and makes what is missing.
 */
#pragma once
#include "ClockOut.h"
#include "FakeBackend.h"
#include "svc/Client.h"
#include "svc/Main.h"
#include <map>
#include <map>
#include <set>
#include <tuple>

namespace arstro
{
namespace control
{
    /** `--backend` of the program: "" chooses by itself. */
    struct Choice { std::string backend; };

    class ControlService
    {
    public:
        ControlService(svc::Service &s, const svc::Options &o, const Choice &c = {});
        ~ControlService();

        Backend *backend() { return mBackend.get(); }
        FakeBackend *fake() { return mFake; }

    private:
        struct Route
        {
            std::string from, to;             // names
            std::string fromId, toId;         // set while the connection is ours and there
            std::string reason;               // why it is not there
            bool up() const { return !fromId.empty(); }
        };
        struct NamedPort : Port { std::string direction() const { return gives && takes ? "both" : gives ? "in" : "out"; } };

        bool start();
        void stop();
        void commands();

        // ports
        void refresh(const std::vector<std::string> &gone);
        void readPorts(const std::vector<std::string> &gone);
        const NamedPort *byId(const std::string &id) const;
        const NamedPort *byName(const std::string &name) const;
        /** By name or id; refuses with the argument's name in front. */
        const NamedPort *find(const std::string &arg, const std::string &what, bool gives, svc::Reply &r) const;

        // routes
        std::vector<svc::Pairs> routeRows();
        Route *route(const std::string &from, const std::string &to);
        bool ours(const Link &l) const;
        /** "A -> B -> A" when from->to would close a loop, else "". */
        std::string loop(const std::string &from, const std::string &to) const;
        void makeRoutes();
        void routeAdd(const svc::Args &a, svc::Reply &r);
        void routeRemove(const svc::Args &a, svc::Reply &r);

        // clock and listening
        void makeClock();
        void syncListen();
        void clockOutAdd(const svc::Args &a, svc::Reply &r);
        std::string clockOutText() const;
        std::string clockInReason();
        void message(const std::string &from, const Message &m, int64_t ns);
        void toClock(const Message &m, int64_t ns);
        void monitor(const std::string &port, const Message &m);
        void remember(const std::string &port, const Message &m);
        void forgetPort(const std::string &port);
        void sendNote(const svc::Args &a, svc::Reply &r);
        void endNotes(bool all);

        // state file
        void load();
        void save();

        svc::Service &svc;
        const svc::Options mOptions;
        const Choice mChoice;
        std::unique_ptr<Backend> mBackend;
        FakeBackend *mFake = nullptr;
        std::string mReason;
        std::string mFile;                    // "" : nothing is kept

        std::vector<NamedPort> mPorts;        // names here are unique
        std::vector<Link> mLinks;             // all of them, by id
        std::vector<Route> mRoutes;
        bool mStarted = false;

        ClockOut mOut;
        std::vector<std::string> mClockOut;   // names
        std::set<std::string> mClockOutUp;    // ids that are connected
        std::string mClockIn;                 // name

        std::set<std::string> mListening;     // ids
        bool mMonitor = false;
        std::string mMonitorPort;             // "" : every port
        int mShown = 0, mSkipped = 0;
        struct Place { std::string port; int channel, kind, number; bool operator<(const Place &o) const { return std::tie(port, channel, kind, number) < std::tie(o.port, o.channel, o.kind, o.number); } };
        std::map<Place, int> mHeld;           // while something is watched: the keys that are down, by velocity
        std::map<Place, int> mValues;         // ... and the last value of every controller that moved

        clock::Clock mPage;
        svc::Client mClockClient{"clock"};
        int64_t mLastTick = 0;
        std::string mClockRefused;

        struct Off { std::string id; Message m; int64_t at; };
        std::vector<Off> mOffs;
        int mTimer = -1;                      // for the ends of the notes
    };
}
}
