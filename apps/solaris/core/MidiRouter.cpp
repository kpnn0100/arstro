#include "MidiRouter.h"
#include <algorithm>

namespace arstro
{
namespace solaris
{
    namespace
    {
        const MidiRoute *routeOf(const std::vector<MidiRoute> &routes, const std::string &name)
        {
            for (const auto &r : routes)
                if (r.name == name) return &r;
            return nullptr;
        }

        bool feeds(const std::vector<MidiRoute> &routes, const std::string &name, const std::string &device, int depth)
        {
            const MidiRoute *r = routeOf(routes, name);
            if (!r || depth > (int)routes.size()) return false;
            for (const auto &f : r->from)
                if (f == device || feeds(routes, f, device, depth + 1)) return true;
            return false;
        }

        bool circle(const std::vector<MidiRoute> &routes, const std::string &from, const std::string &to, std::vector<std::string> &trail)
        {
            const MidiRoute *r = routeOf(routes, from);
            if (!r || trail.size() > routes.size()) return false;
            trail.push_back(from);
            for (const auto &f : r->from)
                if (f == to || circle(routes, f, to, trail)) return true;
            trail.pop_back();
            return false;
        }

        // every way up from `name` to a device: the steps met, outermost last — so they are played in reverse
        void walk(const std::vector<MidiRoute> &routes, const std::string &name, const std::vector<std::string> &sources, int dest,
                  std::vector<MidiTable::Step> &steps, MidiTable &out)
        {
            const MidiRoute *r = routeOf(routes, name);
            if (!r || !r->on || steps.size() > routes.size() || out.paths.size() >= 1024) return;
            steps.push_back(MidiTable::Step{r->transpose + r->shift, r->low, r->high, r->channel});
            for (const auto &f : r->from)
            {
                if (routeOf(routes, f)) { walk(routes, f, sources, dest, steps, out); continue; }
                for (size_t i = 0; i < sources.size() && i < (size_t)MidiTable::kSources; ++i)
                    if (sources[i] == f)
                        out.paths.push_back(MidiTable::Path{(int)i, dest, std::vector<MidiTable::Step>(steps.rbegin(), steps.rend())});
            }
            steps.pop_back();
        }

        int arrives(const std::vector<MidiRoute> &routes, const std::string &name, const std::string &device, int pitch, int channel, int depth)
        {
            const MidiRoute *r = routeOf(routes, name);
            if (!r || depth > (int)routes.size()) return -1;
            for (const auto &f : r->from)
            {
                if (f == device) return pitch;
                const MidiRoute *up = routeOf(routes, f);
                if (!up || !up->on || (up->channel && up->channel != channel)) continue;
                const int p = arrives(routes, f, device, pitch, channel, depth + 1);
                if (p < up->low || p > up->high || p < 0) continue;
                const int q = p + up->transpose + up->shift;
                if (q >= 0 && q <= 127) return q;
            }
            return -1;
        }
    }

    int midiArrivesAt(const std::vector<MidiRoute> &routes, const std::string &name, const std::string &device, int pitch, int channel)
    {
        return arrives(routes, name, device, pitch, channel, 0);
    }

    bool midiFeeds(const std::vector<MidiRoute> &routes, const std::string &name, const std::string &device) { return feeds(routes, name, device, 0); }

    std::string midiCircle(const std::vector<MidiRoute> &routes, const std::string &name)
    {
        std::vector<std::string> trail;
        if (!circle(routes, name, name, trail)) return std::string();
        std::string out = name;
        for (auto it = trail.rbegin(); it != trail.rend(); ++it) out += " -> " + *it;
        return out;
    }

    void compileMidi(const std::vector<MidiRoute> &routes, const std::vector<std::string> &sources, const std::vector<MidiFixed> &fixed, MidiTable &out)
    {
        for (const auto &f : fixed)
        {
            out.dests.push_back(MidiTable::Dest{f.key, f.strip});
            std::vector<MidiTable::Step> steps;
            if (!f.port.empty()) walk(routes, f.port, sources, (int)out.dests.size() - 1, steps, out);
        }
    }

    std::string MidiTable::signature() const
    {
        std::string s;
        auto n = [&](long long v) { s += std::to_string(v); s += ','; };
        for (const auto &d : dests) { n(d.key); n(d.strip); }
        s += '|';
        for (const auto &p : paths)
        {
            n(p.source);
            n(p.dest);
            for (const auto &t : p.steps) { n(t.transpose); n(t.low); n(t.high); n(t.channel); }
            s += ';';
        }
        n(armed);
        n(armedFree);
        n(recordStrip);
        for (int i = 0; i < kSources; ++i)
        {
            n(keyboard[(size_t)i]);
            if (quietNotes[(size_t)i].any()) s += quietNotes[(size_t)i].to_string();
            s += '/';
            if (quietControls[(size_t)i].any()) s += quietControls[(size_t)i].to_string();
        }
        return s;
    }

    MidiRouter::~MidiRouter()
    {
        collect();
        delete mNext.exchange(nullptr);
        delete mTable;
    }

    void MidiRouter::collect()
    {
        MidiTable *t = nullptr;
        while (mRetired.pop(t)) delete t;
    }

    void MidiRouter::publish(MidiTable table)
    {
        collect();
        delete mNext.exchange(new MidiTable(std::move(table)), std::memory_order_acq_rel); // one never taken is ours still
    }

    void MidiRouter::reset()
    {
        for (Slot &s : mSlots) s = Slot();
        for (auto &src : mHeld)
            for (Held &h : src) h.n = 0;
        mPanic.store(false);
        // the table is played again from the start: its instruments need their slots
        if (mTable && !mNext.load()) { mNext.store(mTable); mTable = nullptr; }
    }
}
}
