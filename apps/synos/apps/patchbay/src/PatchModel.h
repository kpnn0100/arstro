/*
 *  synos.patchbay — PatchModel: the services' lines in, a page out; a tap in, a command line out
 *  (R-PATCH-2, R-PATCH-13). No window, no socket, no clock of its own.
 *
 *  The truth is always the service's last `state`. An event only says that it is time to read it again.
 *  What is kept here besides that: which nodes are opened into channels, what was asked for and not
 *  confirmed yet, and what the service refused.
 */
#pragma once
#include "ServiceFeed.h"
#include <map>
#include <set>
#include <utility>

namespace arstro
{
namespace patchbay
{
    enum class Tab { Audio, Video, Midi };
    constexpr int kTabs = 3;

    /** A row or a column. `key` is how the service addresses it. */
    struct Line
    {
        std::string key, name, detail;
        bool channel = false;      // one channel of the line before it
        bool opens = false;        // a tap on its name shows its channels
        bool open = false;
        bool away = false;         // its device or program is not here
    };

    struct Cell
    {
        enum class Mark
        {
            Off,
            On,
            Part,      // some of its channels are connected
            Kept,      // remembered, not connected now
            None       // no such square: nothing to connect
        };
        Mark mark = Mark::Off;
        bool pending = false;      // asked for, not confirmed
        bool refused = false;      // the service said no
        bool foreign = false;      // made by another program
        bool operator==(const Cell &o) const
        {
            return mark == o.mark && pending == o.pending && refused == o.refused && foreign == o.foreign;
        }
    };

    struct Page
    {
        enum class Body { Waiting, Message, Matrix };
        Body body = Body::Waiting;
        std::string title, text;            // of a Message
        std::vector<Line> rows, cols;
        std::vector<Cell> cells;            // row by row
        std::string note;                   // the line under the matrix
        bool warning = false;               // the note is a refusal or a failure
        bool saves = false;                 // the service offers save and restore
        const Cell &at(size_t r, size_t c) const { return cells[r * cols.size() + c]; }
    };

    /** Something the user should not miss, once. */
    struct Notice
    {
        std::string text;
        bool warning = false;
    };

    class PatchModel : public feed::Model
    {
    public:
        // ── from the services ────────────────────────────────────────────────────────────────
        void opened(const std::string &service) override;
        void missing(const std::string &service) override;
        void event(const std::string &service, const svc::Event &e) override;
        void reply(const std::string &service, const std::string &line, const svc::Result &r) override;
        void tick(double nowMs) override;
        std::vector<feed::Ask> take() override { return std::exchange(mAsks, {}); }
        unsigned revision() const override { return mRevision; }

        // ── from the finger ──────────────────────────────────────────────────────────────────
        void tap(Tab tab, const std::string &row, const std::string &col);
        /** Open a node into its channels, or close it. */
        void toggle(Tab tab, bool row, const std::string &key);
        void save();
        void restore();

        // ── to the view ──────────────────────────────────────────────────────────────────────
        Page page(Tab tab) const;
        std::vector<Notice> notices() { return std::exchange(mNotices, {}); }

    private:
        enum class Life { Unknown, Missing, Reading, Here };
        struct Side
        {
            Side(const char *name) : service(name) {}
            const char *service;
            Life life = Life::Unknown;
            svc::State state;
            bool asked = false, stale = false;     // a `state` is on its way; it is out of date already
            std::string note;
            bool warning = false;
            std::set<std::string> openRows, openCols;
        };
        struct Wish
        {
            Tab tab;
            std::string row, col, line;
            bool on = true;
            double since = -1;
            std::vector<std::string> names;        // what the service calls it when it fails later
        };
        using Pair = std::pair<std::string, std::string>;
        /** One line of the audio matrix with the ports it stands for. */
        struct Ports
        {
            Line line;
            std::vector<std::string> ports;
        };

        Side &side(Tab t) { return mSides[(int)t]; }
        const Side &side(Tab t) const { return mSides[(int)t]; }
        Side *side(const std::string &service);
        Tab tabOf(const std::string &service) const;
        void read(Side &s);
        void changed() { ++mRevision; }
        void say(Tab tab, const std::string &text, bool warning, bool toast);
        void forget(Tab tab, bool refusals);
        void settle(Tab tab);
        void ask(Tab tab, const std::string &row, const std::string &col, bool on, const std::string &line,
                 std::vector<std::string> names = {});
        const Wish *wish(Tab tab, const std::string &row, const std::string &col) const;

        std::vector<Ports> audioLines(bool rows) const;
        void audioPage(Page &p) const;
        void videoPage(Page &p) const;
        void midiPage(Page &p) const;
        void tapAudio(const std::string &row, const std::string &col, const Page &p, size_t r, size_t c);
        void tapVideo(const std::string &row, const std::string &col, const Cell &cell);
        void tapMidi(const std::string &row, const std::string &col, const Page &p, size_t r, size_t c);

        Side mSides[kTabs] = {"audio", "video", "control"};
        std::vector<Wish> mWishes;
        std::map<std::pair<int, Pair>, bool> mRefused;
        std::vector<feed::Ask> mAsks;
        std::vector<Notice> mNotices;
        double mNow = 0;
        unsigned mRevision = 0;
    };

    /** The machine's clock on the MIDI page: no port has such a name. */
    constexpr const char *kClockKey = "\x01" "clock";
}
}
