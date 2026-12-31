/*
 *  synos-shell — ServiceLink: the shell's side of synos-audio, -video, -clock and -guard (R-SVCLINK).
 *
 *  Each service is a separate program that may be absent, start later, or restart. This keeps one
 *  non-blocking client for each, turns what they say into `service report` commands, and carries
 *  the few lines the shell sends them. Nothing here waits, so a stuck service cannot cost a frame.
 */
#pragma once
#include "../core/Media.h"
#include "../core/ShellService.h"
#include "svc/Client.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace shell
{
    class ServiceLink
    {
    public:
        using Run = std::function<void(const std::string &)>;
        /** `dir` holds the sockets. `run` applies one shell command line. */
        ServiceLink(const std::string &dir, Run run);

        /** Once a frame. */
        void poll(const Model &m, double nowMs);
        /** Live mode changed: the guard is told now, and again whenever it (re)connects. */
        void live(bool on);
        /** The user moved the volume: synos-audio gets the newest value. */
        void volume(double v) { mVolume = v; }
        /** The user switched a radio (`wifi` or `bluetooth`): synos-net does it. */
        void radio(const std::string &key, bool on);
        /** One line for a service (`service.send`). A refusal becomes a toast. */
        void send(const std::string &service, const std::string &line);

    private:
        struct Link
        {
            std::string name;
            std::unique_ptr<svc::Client> client;
            unsigned seen = 0;       // connections() when the state was last asked for
            bool up = false;         // the shell has been told it runs
            bool asked = false;      // a `state` is on its way
            bool stale = true;       // something happened since the last `state`
            double askedAt = -1e9;
            std::string said;        // the last report, so an unchanged one is not repeated
        };
        void ask(Link &l, double nowMs);
        void read(Link &l, const svc::State &s, double nowMs);
        void report(Link &l, const std::string &fields);
        Link *link(const std::string &name);
        void arrived(const std::string &title, const std::string &body);

        Run mRun;
        std::vector<std::unique_ptr<Link>> mLinks;
        BeatAnchor mBeat;
        bool mPlaying = false;
        int mBar = 0, mBeatNo = 0;
        double mNow = 0.0;
        bool mLive = false;
        double mVolume = -1.0, mVolumeSentAt = -1e9;
        bool mVolumeBusy = false;
        struct Radio { bool known = false, on = false; double askedAt = -1e9; bool asked = false; };
        std::map<std::string, Radio> mRadios;                 // what synos-net said last
        std::map<std::string, std::string> mSignals;          // HDMI inputs that have a picture, and their names
        bool mSignalsKnown = false;
        std::string mOutput;  // synos-audio's own name of the main output
    };
}
}
