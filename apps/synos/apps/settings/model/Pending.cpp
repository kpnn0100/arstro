#include "Pending.h"
#include <cmath>
#include <cstdlib>

namespace arstro
{
namespace settings
{
    namespace
    {
        std::string programOf(const std::string &service) { return service == "shell" ? "the shell" : "synos-" + service; }

        bool same(const Row &r, const std::string &wanted)
        {
            const std::string now = currentValue(r);
            if (r.kind != Row::Kind::Slider && r.kind != Row::Kind::Stepper) return now == wanted;
            // A service may keep a number a little differently (a volume goes through PipeWire's cube).
            const double near = std::max(0.011 * (r.max - r.min) * (r.kind == Row::Kind::Slider ? 1.0 : 0.0), 0.5 * std::pow(10.0, -r.decimals));
            return std::fabs(std::atof(now.c_str()) - std::atof(wanted.c_str())) <= near;
        }
    }

    unsigned Pending::ask(const std::string &page, const Row &row, const std::string &value, const std::string &line, double nowMs)
    {
        Change c;
        c.ticket = ++mTickets;
        c.to = row.to;
        c.line = row.secret ? row.line : line;  // a password is not kept here
        c.wanted = row.secret ? "" : value;
        c.asks = row.asks;
        c.valued = row.kind != Row::Kind::Button || row.typed;
        c.at = nowMs;
        mChanges[page + "/" + row.id] = c;
        return c.ticket;
    }

    void Pending::fail(Change &c, const std::string &why)
    {
        c.failed = c.settled = true;
        c.error = why.empty() ? "Refused, without a reason." : why;
    }

    void Pending::answered(unsigned ticket, bool ok, const std::string &error)
    {
        for (auto &i : mChanges)
        {
            Change &c = i.second;
            if (c.ticket != ticket || c.settled) continue;
            if (!ok) fail(c, error);
            else { c.ok = true; c.okAt = mNow; }
        }
    }

    void Pending::event(const std::string &service, const svc::Event &e)
    {
        const bool audio = service == "audio" && e.name == "request.failed", shell = service == "shell" && e.name == "error";
        // synos-net's own `ok` to a radio's switch means asked. Everything else it does is told in its rows.
        const bool net = service == "net" && e.name == "failed" && (e.text("what") == "wifi.power" || e.text("what") == "bt.power");
        if (!audio && !shell && !net) return;
        const std::string what = net ? (e.text("what") == "wifi.power" ? "wifi " : "bluetooth ") : e.text("what");
        Change *hit = nullptr;
        for (auto &i : mChanges)
        {
            Change &c = i.second;
            if (c.settled || c.to != service) continue;
            // `what` is the beginning of the line that was sent; the shell does not repeat the line, so
            // the newest change is the one it means.
            if ((audio || net) && c.line.compare(0, what.size(), what) != 0) continue;
            if (!hit || c.ticket > hit->ticket) hit = &c;
        }
        if (hit) fail(*hit, e.text(shell ? "message" : "reason"));
    }

    void Pending::gone(const std::string &service, const std::string &why)
    {
        for (auto &i : mChanges)
            if (!i.second.settled && i.second.to == service) fail(i.second, why);
    }

    void Pending::stateRead(const std::string &service, double askedMs)
    {
        for (auto &i : mChanges)
            if (i.second.to == service && i.second.ok && askedMs >= i.second.okAt) i.second.seen = true;
    }

    void Pending::apply(Page &page, double nowMs)
    {
        // A row that is gone cannot wait any more: often its going IS the answer (a connection removed).
        for (auto i = mChanges.begin(); i != mChanges.end();)
        {
            const bool here = i->first.compare(0, page.id.size() + 1, page.id + "/") == 0;
            const bool over = i->second.settled || i->second.ok || nowMs - i->second.at > kPatienceMs;
            i = here && over && !page.find(i->first.substr(page.id.size() + 1)) ? mChanges.erase(i) : std::next(i);
        }
        for (Group &g : page.groups)
            for (Row &r : g.rows)
            {
                const auto i = mChanges.find(page.id + "/" + r.id);
                if (i == mChanges.end()) continue;
                Change &c = i->second;
                if (!c.settled)
                {
                    if (c.valued && same(r, c.wanted) && (c.ok || c.to == "shell")) c.settled = true;
                    // Done, and the service made something else of it: its value is the truth.
                    else if (c.ok && !c.asks && (c.seen || !c.valued)) c.settled = true;
                    else if (nowMs - c.at > kPatienceMs) fail(c, "No answer from " + programOf(c.to) + ".");
                }
                if (c.failed) r.error = c.error;
                else if (!c.settled) { r.pending = true; r.wanted = c.wanted; }
                else mChanges.erase(i);
            }
    }

    bool Pending::waiting() const
    {
        for (const auto &i : mChanges)
            if (!i.second.settled) return true;
        return false;
    }

    void Pending::forget(const std::string &page)
    {
        for (auto i = mChanges.begin(); i != mChanges.end();)
            i = i->second.settled && i->first.compare(0, page.size() + 1, page + "/") == 0 ? mChanges.erase(i) : std::next(i);
    }
}
}
