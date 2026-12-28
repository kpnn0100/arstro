#include "PatchModel.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace patchbay
{
    namespace
    {
        using svc::Record;
        using svc::quoteValue;

        /** Longer than the services take to give up themselves (synos-audio: 2 s), so their reason comes first. */
        constexpr double kGiveUpMs = 4000;

        bool starts(const std::string &s, const std::string &with) { return s.compare(0, with.size(), with) == 0; }

        std::string nodeOf(const std::string &port)
        {
            const size_t c = port.rfind(':');
            return c == std::string::npos ? port : port.substr(0, c);
        }
        std::string channelName(const std::string &channel, const std::string &port)
        {
            static const std::map<std::string, const char *> names = {
                {"FL", "Left"}, {"FR", "Right"}, {"MONO", "Mono"}, {"FC", "Centre"}, {"LFE", "Low"}, {"RL", "Rear left"},
                {"RR", "Rear right"}, {"SL", "Side left"}, {"SR", "Side right"}};
            const auto n = names.find(channel);
            if (n != names.end()) return n->second;
            return channel.empty() ? port : channel;
        }
        /** "a, b, c", where a name may hold ", " itself: the known names are taken out first. */
        std::vector<std::string> portList(std::string text, const std::vector<Record> &ports)
        {
            std::vector<std::string> out;
            text = ", " + text + ", ";
            for (const Record &p : ports)
            {
                const std::string name = p.text("name"), in = ", " + name + ", ";
                const size_t at = text.find(in);
                if (name.empty() || at == std::string::npos) continue;
                out.push_back(name);
                text.replace(at, in.size(), ", ");
            }
            for (size_t at = 2; at < text.size();)
            {
                const size_t e = text.find(", ", at);
                if (e == std::string::npos) break;
                if (e > at) out.push_back(text.substr(at, e - at));
                at = e + 2;
            }
            return out;
        }
    }

    // ── the services ─────────────────────────────────────────────────────────────────────────

    PatchModel::Side *PatchModel::side(const std::string &service)
    {
        for (Side &s : mSides)
            if (service == s.service) return &s;
        return nullptr;
    }
    Tab PatchModel::tabOf(const std::string &service) const
    {
        for (int i = 0; i < kTabs; ++i)
            if (service == mSides[i].service) return (Tab)i;
        return Tab::Audio;
    }

    void PatchModel::read(Side &s)
    {
        // One at a time: a burst of events is one more reading, not one for each.
        if (s.asked) { s.stale = true; return; }
        s.asked = true;
        s.stale = false;
        mAsks.push_back({s.service, "state"});
    }

    void PatchModel::opened(const std::string &service)
    {
        Side *s = side(service);
        if (!s) return;
        s->asked = false;
        s->life = Life::Reading;
        read(*s);
        changed();
    }

    void PatchModel::missing(const std::string &service)
    {
        Side *s = side(service);
        if (!s || s->life == Life::Missing) return;
        s->life = Life::Missing;
        s->state = svc::State();
        s->asked = s->stale = false;
        s->note.clear();
        s->warning = false;
        forget(tabOf(service), true);
        changed();
    }

    void PatchModel::forget(Tab tab, bool refusals)
    {
        mWishes.erase(std::remove_if(mWishes.begin(), mWishes.end(), [&](const Wish &w) { return w.tab == tab; }), mWishes.end());
        if (!refusals) return;
        for (auto r = mRefused.begin(); r != mRefused.end();)
            r = r->first.first == (int)tab ? mRefused.erase(r) : std::next(r);
    }

    void PatchModel::event(const std::string &service, const svc::Event &e)
    {
        Side *s = side(service);
        if (!s) return;
        const Tab tab = tabOf(service);
        if (e.name == "request.failed")
        {
            const std::string what = e.text("what");
            for (auto w = mWishes.begin(); w != mWishes.end(); ++w)
                if (w->tab == tab && std::find(w->names.begin(), w->names.end(), what) != w->names.end())
                {
                    mWishes.erase(w);
                    say(tab, "That did not happen: " + e.text("reason"), true, true);
                    break;
                }
            return;
        }
        // These say nothing about who is connected to whom.
        static const std::set<std::string> other = {"rejected", "error", "client.dropped", "setting.ignored", "xrun", "volume.changed",
                                                    "clock.changed", "measure.done", "monitor", "monitor.skipped"};
        if (other.count(e.name) && !(tab == Tab::Midi && e.name == "clock.changed")) return;
        if (tab == Tab::Video && e.name != "sources.changed" && e.name != "setting.changed" && !starts(e.name, "capture.")) return;
        // What made a loop may be gone with it: nothing is crossed out for a reason that has passed.
        static const std::set<std::string> gone = {"link.removed", "node.removed", "route.removed", "route.down", "port.removed",
                                                   "routes.changed", "clock.changed", "available.changed"};
        if (gone.count(e.name))
            for (auto r = mRefused.begin(); r != mRefused.end();)
            {
                if (r->first.first != (int)tab) { ++r; continue; }
                r = mRefused.erase(r);
                changed();
            }
        read(*s);
    }

    void PatchModel::reply(const std::string &service, const std::string &line, const svc::Result &r)
    {
        Side *s = side(service);
        if (!s) return;
        const Tab tab = tabOf(service);
        if (line == "state")
        {
            s->asked = false;
            if (r.ok)
            {
                s->state = svc::State(r.lines);
                s->life = Life::Here;
                settle(tab);
                changed();
            }
            else if (s->life != Life::Missing) s->stale = true;  // no answer in time: ask again
            if (s->stale && s->life != Life::Missing) read(*s);
            return;
        }
        if (line == "routes save" || line == "routes restore")
        {
            if (!r.ok) say(tab, r.error, true, true);
            else if (line == "routes save")
            {
                svc::Record n;
                if (!r.lines.empty()) svc::parseRecord(r.lines[0], n);
                const std::string saved = n.text("saved"), away = n.text("kept_absent");
                say(tab, saved + (saved == "1" ? " connection is remembered." : " connections are remembered.") +
                             (away.empty() || away == "0" ? "" : " Also kept: " + away + " whose device or program is away."), false, true);
            }
            else
            {
                // "asked A -> B" and "skipped A -> B: why"
                size_t asked = 0;
                std::string skipped;
                for (const std::string &l : r.lines)
                {
                    if (starts(l, "asked ")) ++asked;
                    else if (starts(l, "skipped ") && skipped.empty()) skipped = l.substr(8);
                }
                if (!skipped.empty()) say(tab, "Not restored: " + skipped, true, true);
                else say(tab, asked ? "Restoring " + std::to_string(asked) + (asked == 1 ? " connection." : " connections.")
                                    : "Everything that is remembered and here is connected already.", false, true);
            }
            read(*s);
            return;
        }
        const auto w = std::find_if(mWishes.begin(), mWishes.end(), [&](const Wish &x) { return x.tab == tab && x.line == line; });
        if (w == mWishes.end()) return;
        if (r.ok) { read(*s); return; }   // asked; it is done when the state says so
        // The client's own words begin with the service's name: it did not refuse, it did not answer.
        const bool refused = !starts(r.error, service + ": ");
        if (refused && w->on) mRefused[{(int)tab, {w->row, w->col}}] = true;
        mWishes.erase(w);
        say(tab, r.error, true, true);
    }

    void PatchModel::tick(double nowMs)
    {
        mNow = nowMs;
        for (auto w = mWishes.begin(); w != mWishes.end();)
        {
            if (w->since < 0) w->since = nowMs;
            if (nowMs - w->since < kGiveUpMs) { ++w; continue; }
            const Tab tab = w->tab;
            w = mWishes.erase(w);
            say(tab, std::string("synos-") + side(tab).service + " did not confirm it.", true, true);
        }
    }

    /** A wish ends when the state shows it. */
    void PatchModel::settle(Tab tab)
    {
        if (std::none_of(mWishes.begin(), mWishes.end(), [&](const Wish &w) { return w.tab == tab; })) return;
        const Page p = page(tab);
        mWishes.erase(std::remove_if(mWishes.begin(), mWishes.end(), [&](const Wish &w) {
            if (w.tab != tab) return false;
            for (size_t r = 0; r < p.rows.size(); ++r)
                for (size_t c = 0; c < p.cols.size(); ++c)
                    if (p.rows[r].key == w.row && p.cols[c].key == w.col)
                    {
                        const Cell::Mark m = p.at(r, c).mark;
                        const bool on = m == Cell::Mark::On || m == Cell::Mark::Part;
                        // A MIDI route is taken away when it is forgotten too, not when it only rests.
                        return w.on ? on : tab == Tab::Midi ? m == Cell::Mark::Off : !on;
                    }
            return true;  // its row or column has gone
        }), mWishes.end());
    }

    void PatchModel::say(Tab tab, const std::string &text, bool warning, bool toast)
    {
        side(tab).note = text;
        side(tab).warning = warning;
        if (toast) mNotices.push_back({text, warning});
        changed();
    }

    const PatchModel::Wish *PatchModel::wish(Tab tab, const std::string &row, const std::string &col) const
    {
        for (const Wish &w : mWishes)
            if (w.tab == tab && w.row == row && w.col == col) return &w;
        return nullptr;
    }

    // ── the finger ───────────────────────────────────────────────────────────────────────────

    void PatchModel::ask(Tab tab, const std::string &row, const std::string &col, bool on, const std::string &line, std::vector<std::string> names)
    {
        mRefused.erase({(int)tab, {row, col}});  // asked again: the service answers again
        side(tab).note.clear();
        side(tab).warning = false;
        mWishes.push_back({tab, row, col, line, on, -1, std::move(names)});
        mAsks.push_back({side(tab).service, line});
        changed();
    }

    void PatchModel::tap(Tab tab, const std::string &row, const std::string &col)
    {
        const Page p = page(tab);
        for (size_t r = 0; r < p.rows.size(); ++r)
            for (size_t c = 0; c < p.cols.size(); ++c)
            {
                if (p.rows[r].key != row || p.cols[c].key != col) continue;
                const Cell &cell = p.at(r, c);
                if (cell.pending || cell.mark == Cell::Mark::None) return;
                if (tab == Tab::Audio) tapAudio(row, col, p, r, c);
                else if (tab == Tab::Video) tapVideo(row, col, cell);
                else tapMidi(row, col, p, r, c);
                return;
            }
    }

    void PatchModel::toggle(Tab tab, bool row, const std::string &key)
    {
        std::set<std::string> &open = row ? side(tab).openRows : side(tab).openCols;
        if (!open.erase(key)) open.insert(key);
        changed();
    }

    void PatchModel::save() { mAsks.push_back({"audio", "routes save"}); }
    void PatchModel::restore() { mAsks.push_back({"audio", "routes restore"}); }

    void PatchModel::tapAudio(const std::string &row, const std::string &col, const Page &p, size_t r, size_t c)
    {
        const Cell &cell = p.at(r, c);
        if (p.rows[r].away || p.cols[c].away)
        {
            const Line &gone = p.rows[r].away ? p.rows[r] : p.cols[c];
            say(Tab::Audio, gone.name + " is away." + (cell.mark == Cell::Mark::Kept ? " This connection comes back with it." : ""), false, false);
            return;
        }
        const bool on = cell.mark != Cell::Mark::On && cell.mark != Cell::Mark::Part;
        const std::string verb = on ? "link " : "unlink ";
        std::vector<std::string> names;
        for (const Ports &f : audioLines(true))
            if (f.line.key == row)
                for (const Ports &t : audioLines(false))
                    if (t.line.key == col)
                        for (const std::string &a : f.ports)
                            for (const std::string &b : t.ports) names.push_back(verb + a + " " + b);
        ask(Tab::Audio, row, col, on, verb + quoteValue(row) + " " + quoteValue(col), std::move(names));
    }

    void PatchModel::tapVideo(const std::string &row, const std::string &col, const Cell &cell)
    {
        if (cell.mark == Cell::Mark::On)
        {
            say(Tab::Video, "The capture always has one source. Tap another row to change it.", false, false);
            return;
        }
        ask(Tab::Video, row, col, true, "set source=" + quoteValue(row));
    }

    void PatchModel::tapMidi(const std::string &row, const std::string &col, const Page &p, size_t r, size_t c)
    {
        const Cell &cell = p.at(r, c);
        const bool clockOut = row == kClockKey, clockIn = col == kClockKey;
        // A remembered one is taken away: that is the only thing left to do with it.
        const bool on = cell.mark == Cell::Mark::Off;
        if (on && (p.rows[r].away || p.cols[c].away))
        {
            say(Tab::Midi, (p.rows[r].away ? p.rows[r] : p.cols[c]).name + " is away.", false, false);
            return;
        }
        std::string line;
        if (clockOut) line = std::string(on ? "clock out add " : "clock out remove ") + quoteValue(col);
        else if (clockIn) line = on ? "clock in set " + quoteValue(row) : "clock in clear";
        else line = std::string(on ? "route add " : "route remove ") + quoteValue(row) + " " + quoteValue(col);
        ask(Tab::Midi, row, col, on, line);
    }

    // ── the pages ────────────────────────────────────────────────────────────────────────────

    Page PatchModel::page(Tab tab) const
    {
        const Side &s = side(tab);
        Page p;
        if (s.life == Life::Unknown || s.life == Life::Reading) return p;
        const std::string program = std::string("synos-") + s.service;
        p.body = Page::Body::Message;
        if (s.life == Life::Missing)
        {
            p.title = program + " is not running";
            p.text = "This page fills by itself when it starts.";
            return p;
        }
        // synos-video says false when only the chosen source is missing: then another can be chosen here.
        if (tab != Tab::Video && !s.state.flag("available"))
        {
            p.title = tab == Tab::Audio ? "There is no sound graph" : "MIDI cannot be used";
            p.text = s.state.text("reason");
            return p;
        }
        if (tab == Tab::Audio) audioPage(p);
        else if (tab == Tab::Video) videoPage(p);
        else midiPage(p);
        if (p.rows.empty() || p.cols.empty())
        {
            p.title = "Nothing to connect";
            p.text = tab == Tab::Midi ? "Connect a MIDI device and it appears here." : "A device or a program appears here by itself.";
            return p;
        }
        p.body = Page::Body::Matrix;
        for (size_t r = 0; r < p.rows.size(); ++r)
            for (size_t c = 0; c < p.cols.size(); ++c)
            {
                Cell &cell = p.cells[r * p.cols.size() + c];
                cell.pending = wish(tab, p.rows[r].key, p.cols[c].key) != nullptr;
                cell.refused = cell.mark == Cell::Mark::Off && mRefused.count({(int)tab, {p.rows[r].key, p.cols[c].key}});
            }
        p.note = s.note;
        p.warning = s.warning;
        if (p.note.empty())
            p.note = tab == Tab::Video ? "Rows are sources. The capture is what Camera shows and records."
                                       : "Rows are sources, columns are destinations. A crossed-out square was refused, for example because it would make a loop.";
        return p;
    }

    std::vector<PatchModel::Ports> PatchModel::audioLines(bool rows) const
    {
        const svc::State &s = side(Tab::Audio).state;
        const std::vector<Record> nodes = s.rows("nodes"), ports = s.rows("ports");
        const std::set<std::string> &open = rows ? side(Tab::Audio).openRows : side(Tab::Audio).openCols;
        const std::string main = s.text(rows ? "input" : "output");
        std::map<std::string, int> named;
        for (const Record &n : nodes) ++named[n.text("name")];

        struct Item { int order; double id; std::vector<Ports> lines; };
        std::vector<Item> items;
        for (const Record &n : nodes)
        {
            const std::string name = n.text("name"), kind = n.text("kind");
            // What plays through an output can be heard again: its monitor is a source, listed last.
            const bool monitor = rows && n.number("outputs") <= 0;
            std::vector<const Record *> mine;
            for (const Record &p : ports)
                if (nodeOf(p.text("name")) == name && (p.text("direction") == "out") == rows && p.flag("monitor") == monitor) mine.push_back(&p);
            if (mine.empty()) continue;
            // Two nodes with one name are told apart by their number, as the service asks for.
            const std::string address = named[name] > 1 ? n.text("id") : name;
            Ports whole;
            whole.line.key = address;
            whole.line.name = n.text("description").empty() ? name : n.text("description");
            static const std::map<std::string, const char *> kinds = {{"sink", "output"}, {"source", "input"}, {"duplex", "input and output"},
                                                                      {"playback", "plays"}, {"recording", "records"}, {"filter", "app"}};
            const auto k = kinds.find(kind);
            whole.line.detail = monitor ? "what it plays" : name == main ? (rows ? "main input" : "main output") : k == kinds.end() ? kind : k->second;
            if (named[name] > 1) whole.line.detail += " · " + address;
            whole.line.opens = mine.size() > 1;
            whole.line.open = whole.line.opens && open.count(address);
            for (const Record *p : mine) whole.ports.push_back(p->text("name"));
            const int order = monitor ? 9 : name == main ? 0 : kind == "source" || kind == "sink" ? 1 : kind == "duplex" ? 2
                              : kind == "playback" ? 3 : kind == "filter" ? 4 : 5;
            Item item{order, n.number("id"), {whole}};
            if (whole.line.open)
                for (const Record *p : mine)
                {
                    const std::string full = p->text("name"), port = full.substr(full.rfind(':') + 1);
                    Ports one;
                    one.line = {address + ":" + port, channelName(p->text("channel"), port), port, true, false, false, false};
                    one.ports = {full};
                    item.lines.push_back(one);
                }
            items.push_back(std::move(item));
        }
        std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.order != b.order ? a.order < b.order : a.id < b.id; });
        std::vector<Ports> out;
        for (Item &i : items) out.insert(out.end(), i.lines.begin(), i.lines.end());

        std::map<std::string, std::set<std::string>> away;
        for (const Record &r : s.rows("routes"))
        {
            const std::string port = r.text(rows ? "from" : "to");
            if (r.text("status") == "absent" && !named.count(nodeOf(port))) away[nodeOf(port)].insert(port);
        }
        for (const auto &a : away)
            out.push_back({{a.first, a.first, "away", false, false, false, true}, {a.second.begin(), a.second.end()}});
        return out;
    }

    void PatchModel::audioPage(Page &p) const
    {
        const svc::State &s = side(Tab::Audio).state;
        const std::vector<Ports> rows = audioLines(true), cols = audioLines(false);
        std::set<Pair> links, kept;
        for (const Record &l : s.rows("links")) links.insert({l.text("from"), l.text("to")});
        for (const Record &r : s.rows("routes"))
            if (r.text("status") != "connected") kept.insert({r.text("from"), r.text("to")});
        for (const Ports &r : rows) p.rows.push_back(r.line);
        for (const Ports &c : cols) p.cols.push_back(c.line);
        for (const Ports &r : rows)
            for (const Ports &c : cols)
            {
                bool on = false, held = false;
                std::set<std::string> from, to;
                for (const std::string &a : r.ports)
                    for (const std::string &b : c.ports)
                    {
                        held = held || kept.count({a, b});
                        if (!links.count({a, b})) continue;
                        on = true;
                        from.insert(a);
                        to.insert(b);
                    }
                // Whole is what the service makes of a whole node: channel to channel, or one to all.
                const size_t n = r.ports.size(), m = c.ports.size(), least = std::min(n, m);
                const bool whole = on && from.size() >= (m == 1 ? n : least) && to.size() >= (n == 1 ? m : least);
                Cell cell;
                cell.mark = whole ? Cell::Mark::On : on ? Cell::Mark::Part : held ? Cell::Mark::Kept : Cell::Mark::Off;
                p.cells.push_back(cell);
            }
        p.saves = !s.flag("read_only");
    }

    void PatchModel::videoPage(Page &p) const
    {
        const svc::State &s = side(Tab::Video).state;
        for (const Record &r : s.rows("sources"))
        {
            const std::string kind = r.text("kind");
            const bool here = r.flag("available");
            p.rows.push_back({r.text("id"), r.text("name"), here ? (kind == "pattern" ? "test pattern" : kind == "hdmi" ? "HDMI in" : kind) : r.text("reason"),
                              false, false, false, !here});
        }
        const double w = s.number("width"), h = s.number("height"), fps = s.number("fps");
        std::string detail = "Camera, takes";
        if (w > 0 && h > 0 && fps > 0) detail = std::to_string((int)w) + "×" + std::to_string((int)h) + " · " + svc::Value(std::round(fps * 100) / 100).text;
        p.cols.push_back({"capture", "Capture", detail, false, false, false, false});
        for (const Line &r : p.rows)
        {
            Cell c;
            if (r.key == s.text("source")) c.mark = Cell::Mark::On;
            p.cells.push_back(c);
        }
    }

    void PatchModel::midiPage(Page &p) const
    {
        const svc::State &s = side(Tab::Midi).state;
        const std::vector<Record> ports = s.rows("ports"), routes = s.rows("routes");
        const std::vector<std::string> clockOut = portList(s.text("clock_out"), ports);
        const std::string clockIn = s.text("clock_in");
        const auto add = [](std::vector<Line> &to, const std::string &name, const std::string &detail, bool away) {
            for (const Line &l : to)
                if (l.key == name) return;
            to.push_back({name, name, detail, false, false, false, away});
        };
        for (const Record &q : ports)
        {
            const std::string d = q.text("direction");
            if (d != "out") add(p.rows, q.text("name"), "MIDI in", false);
            if (d != "in") add(p.cols, q.text("name"), "MIDI out", false);
        }
        for (const Record &r : routes)
        {
            add(p.rows, r.text("from"), "away", true);
            add(p.cols, r.text("to"), "away", true);
        }
        for (const std::string &q : clockOut) add(p.cols, q, "away", true);
        if (!clockIn.empty()) add(p.rows, clockIn, "away", true);
        if (p.rows.empty() && p.cols.empty()) return;  // the clock alone has nobody to talk to
        p.rows.push_back({kClockKey, "synos clock", "tempo and transport", false, false, false, false});
        p.cols.push_back({kClockKey, "synos clock", "follows it", false, false, false, false});
        for (const Line &r : p.rows)
            for (const Line &c : p.cols)
            {
                Cell cell;
                const bool out = r.key == kClockKey, in = c.key == kClockKey;
                bool connected = false;
                if (out && in) cell.mark = Cell::Mark::None;
                else if (out) connected = std::find(clockOut.begin(), clockOut.end(), c.key) != clockOut.end();
                else if (in) connected = clockIn == r.key;
                else
                    for (const Record &q : routes)
                        if (q.text("from") == r.key && q.text("to") == c.key)
                        {
                            cell.mark = q.flag("active") ? Cell::Mark::On : Cell::Mark::Kept;
                            cell.foreign = !q.flag("mine");
                        }
                if (connected) cell.mark = r.away || c.away ? Cell::Mark::Kept : Cell::Mark::On;
                p.cells.push_back(cell);
            }
    }
}
}
