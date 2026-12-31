/*
 *  synos.settings — World: everything the pages are made from, as plain data (R-SET-20).
 *
 *  One Service for each synos service (what `state --full` and `api --json` said last), what the shell
 *  told this app, the facts read from the machine, and the little that Settings itself remembers.
 */
#pragma once
#include "svc/Client.h"
#include <map>
#include <string>
#include <vector>

namespace arstro
{
namespace settings
{
    /** One settable key, as the running service describes it (R-SET-9). */
    struct Setting
    {
        std::string type;                 // text, int, number, bool, choice
        std::string unit;
        std::vector<std::string> values;  // choice
        double min = 0, max = 0;
        bool ranged = false;
    };
    struct Api
    {
        std::map<std::string, Setting> settings;
        /** From `api --json`. False, and nothing changes, when that is not one. */
        bool read(const std::string &json);
        const Setting *find(const std::string &key) const;
    };

    struct Service
    {
        bool running = false;             // connected, and its state has been read
        svc::State state;
        Api api;
        std::vector<svc::Record> checks;  // guard: the lines of `check`

        /** What the service itself says about working: "" when it works. */
        std::string trouble() const;
    };

    struct InstalledApp
    {
        std::string id, name, version;
        bool system = false;
    };

    /** Read from the machine, only to be shown. */
    struct Facts
    {
        struct Net { std::string name, state; int mbit = 0; bool wireless = false; };
        std::string board, kernel;
        double memoryGb = 0, diskGb = 0, diskFreeGb = 0;
        std::vector<Net> nets;
    };

    struct World
    {
        Service audio, video, clock, control, guard, net;

        // ── the shell ──
        std::map<std::string, std::string> shell;  // its settings, from setting.changed
        bool live = false;
        bool shellSocket = false;                  // its control socket answers: apps and agents are known
        int agents = -1;                           // -1: nobody has said
        std::vector<InstalledApp> apps;
        bool installed(const std::string &id) const;
        void readShell(const std::vector<std::string> &stateLines);

        Facts facts;
        std::vector<std::string> agentLog;         // the last lines of the agent's log, oldest first

        // ── Settings' own ──
        long xrunMark = 0;                         // count drop-outs from here (R-SET-14)
        std::string linkFrom, linkTo;              // the MIDI connection being put together
        std::string midiPort;                      // the device whose page is open; empty: the first one
        std::string hiddenNetwork;                 // the name of a hidden network, before its password
    };
}
}
