/*
 *  Shared by Patchbay and Monitor — ServiceFeed: the services' sockets, heard in App::tick().
 *
 *  An idle app is not drawn (R-SDK-3) and still has to hear a service. The SDK calls tick() when a socket can be
 *  read and on a slow beat (for a new try to connect, and the model's own times); a frame is asked for
 *  only when the model says something changed. Nothing here waits: every call on a client returns at once.
 */
#pragma once
#include "App.h"
#include "svc/Client.h"
#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace feed
{
    /** One line for one service. */
    struct Ask
    {
        std::string service, line;
        bool operator==(const Ask &o) const { return service == o.service && line == o.line; }
    };

    /** What a page is made of. No clock, no socket: a test plays the services. */
    class Model
    {
    public:
        virtual ~Model() = default;
        virtual void opened(const std::string &service) = 0;   // connected, for the first time or again
        virtual void missing(const std::string &service) = 0;  // not there, or gone
        virtual void event(const std::string &service, const svc::Event &e) = 0;
        virtual void reply(const std::string &service, const std::string &line, const svc::Result &r) = 0;
        virtual void tick(double nowMs) = 0;
        /** The lines to send now; the model forgets them. */
        virtual std::vector<Ask> take() = 0;
        /** Goes up with every change worth a frame. */
        virtual unsigned revision() const = 0;
    };

    inline double steadyMs()
    {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    template <class M> class ServiceFeed
    {
        static_assert(std::is_base_of<Model, M>::value, "a feed::Model");

    public:
        static constexpr double kBeatMs = 200;

        ServiceFeed(app::Context &ctx, const std::vector<std::string> &services) : mCtx(ctx)
        {
            for (const std::string &name : services) mLinks.push_back({name, std::make_unique<svc::Client>(name)});
            for (Link &l : mLinks) l.client->watch([this, name = l.name](const svc::Event &e) { mModel.event(name, e); });
            mCtx.wakeEvery(kBeatMs);
            tick();
        }
        ServiceFeed(const ServiceFeed &) = delete;
        ServiceFeed &operator=(const ServiceFeed &) = delete;

        /** Call it from App::tick(). */
        void tick()
        {
            const unsigned before = mModel.revision();
            for (Link &l : mLinks) turn(l);
            mModel.tick(steadyMs());
            send();
            if (mModel.revision() != before) mCtx.invalidate();
        }
        /** Act on the model; what it asks for is sent at once. */
        template <class F> auto with(F &&f)
        {
            struct After
            {
                ServiceFeed &s;
                unsigned before;
                ~After()
                {
                    s.send();
                    if (s.mModel.revision() != before) s.mCtx.invalidate();
                }
            } after{*this, mModel.revision()};
            return f(mModel);
        }
        const M &model() const { return mModel; }

    private:
        struct Link
        {
            std::string name;
            std::unique_ptr<svc::Client> client;
            unsigned seen = 0;
            bool up = false, told = false;
            int fd = -1;
        };
        void send()
        {
            for (const Ask &a : mModel.take())
                for (Link &l : mLinks)
                    if (l.name == a.service)
                        l.client->send(a.line, [this, a](const svc::Result &r) { mModel.reply(a.service, a.line, r); });
        }
        void turn(Link &l)
        {
            const bool was = l.up;
            l.client->poll();
            l.up = l.client->connected();
            if (l.client->fd() != l.fd)
            {
                if (l.fd >= 0) mCtx.unwatchFd(l.fd);
                l.fd = l.client->fd();
                if (l.fd >= 0) mCtx.watchFd(l.fd);
            }
            // Also when it went and came back between two turns.
            if (was && (!l.up || l.client->connections() != l.seen)) mModel.missing(l.name);
            else if (!l.up && !l.told) mModel.missing(l.name);
            l.told = true;
            if (l.up && l.client->connections() != l.seen)
            {
                l.seen = l.client->connections();
                mModel.opened(l.name);
            }
        }

        app::Context &mCtx;
        M mModel;
        std::vector<Link> mLinks;
    };
}
}
