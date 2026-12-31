#include "Links.h"

namespace arstro
{
namespace settings
{
    namespace
    {
        constexpr double kRefreshMs = 1000.0;  // numbers that no event tells
        constexpr double kGapMs = 60.0;        // a storm of events is one reading in this time
    }

    Links::Links(World &world, Pending &pending) : mWorld(world), mPending(pending)
    {
        const std::pair<const char *, Service *> all[] = {{"audio", &world.audio}, {"video", &world.video}, {"clock", &world.clock}, {"control", &world.control}, {"guard", &world.guard}, {"net", &world.net}, {"shell", nullptr}};
        for (const auto &a : all)
        {
            mLinks.push_back(std::make_unique<Link>());
            Link &l = *mLinks.back();
            l.name = a.first;
            l.service = a.second;
            l.client = std::make_unique<svc::Client>(l.name);
            l.client->watch([this, &l](const svc::Event &e) {
                l.stale = true;
                mPending.event(l.name, e);
                if (onEvent) onEvent(l.name, e);
                if (l.name == "guard" && (e.name == "live.changed" || e.name == "setting.changed")) check(l);
            });
        }
    }

    void Links::read(Link &l, double nowMs)
    {
        l.asked = true;
        l.stale = false;
        l.askedAt = nowMs;
        l.client->send(l.service ? "state --full" : "state", [this, &l, nowMs](const svc::Result &r) {
            l.asked = false;
            if (!r.ok) return;
            l.readAt = mNow;
            mChanged = true;
            if (!l.service)
            {
                mWorld.shellSocket = true;
                mWorld.readShell(r.lines);
                return;
            }
            l.service->state = svc::State(r.lines);
            l.service->running = true;
            mPending.stateRead(l.name, nowMs);
        });
    }

    /** The guard's report. It is an answer, not a part of the state, so it is asked for by itself. */
    void Links::check(Link &l)
    {
        if (l.checking) return;
        l.checking = true;
        l.client->send("check", [this, &l](const svc::Result &r) {
            l.checking = false;
            if (!r.ok || !l.service) return;
            l.service->checks.clear();
            for (const std::string &line : r.lines)
            {
                svc::Record rec;
                if (svc::parseRecord(line, rec)) l.service->checks.push_back(rec);
            }
            mChanged = true;
        });
    }

    bool Links::poll(const std::string &watched, double nowMs)
    {
        mNow = nowMs;
        mPending.now(nowMs);
        mChanged = false;
        for (const auto &p : mLinks)
        {
            Link &l = *p;
            l.client->poll();
            if (!l.client->connected())
            {
                if (l.service && l.service->running)
                {
                    *l.service = Service();
                    mPending.gone(l.name, "synos-" + l.name + " stopped before it answered.");
                    mChanged = true;
                }
                if (!l.service && mWorld.shellSocket)
                {
                    mWorld.shellSocket = false;
                    mWorld.agents = -1;
                    mWorld.apps.clear();
                    mChanged = true;
                }
                l.asked = l.checking = false;
                continue;
            }
            if (l.client->connections() != l.seen)
            {
                l.seen = l.client->connections();
                l.asked = l.checking = false;
                if (l.service)
                    l.client->send("api --json", [this, &l](const svc::Result &r) {
                        std::string text;
                        for (const std::string &line : r.lines) text += line + "\n";
                        if (r.ok && l.service->api.read(text)) mChanged = true;
                    });
                if (l.name == "guard") check(l);
                read(l, nowMs);
                continue;
            }
            const bool onScreen = (" " + watched + " ").find(" " + l.name + " ") != std::string::npos;
            if (!l.asked && ((l.stale && nowMs - l.askedAt >= kGapMs) || (onScreen && nowMs - l.askedAt >= kRefreshMs))) read(l, nowMs);
        }
        return mChanged;
    }

    std::vector<int> Links::descriptors() const
    {
        std::vector<int> v;
        for (const auto &l : mLinks)
            if (l->client->fd() >= 0) v.push_back(l->client->fd());
        return v;
    }

    void Links::send(const std::string &service, const std::string &line, unsigned ticket, double nowMs)
    {
        mPending.now(nowMs);
        for (const auto &p : mLinks)
        {
            Link &l = *p;
            if (l.name != service) continue;
            const bool doctor = service == "guard" && line == "check";
            if (doctor) check(l);
            l.client->send(line, [this, &l, ticket](const svc::Result &r) {
                mPending.answered(ticket, r.ok, r.error);
                l.stale = true;
                mChanged = true;
            });
            return;
        }
    }
}
}
