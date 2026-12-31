/*
 *  synos.settings — Links: one non-blocking client for each service (svc/README.md). It keeps the World
 *  up to date: `api --json` and the state on every connection, the state again after an event, and once a
 *  second for the services whose numbers are on the screen. Nothing here waits.
 */
#pragma once
#include "model/Pending.h"
#include "model/World.h"
#include <memory>

namespace arstro
{
namespace settings
{
    class Links
    {
    public:
        Links(World &world, Pending &pending);

        /** Once a frame. `watched` names the services of the page that is open. True when the World changed. */
        bool poll(const std::string &watched, double nowMs);
        /** One command line; the answer goes to `ticket` in Pending. */
        void send(const std::string &service, const std::string &line, unsigned ticket, double nowMs);

        /** The descriptors of the connections, for a poll() that waits for them. */
        std::vector<int> descriptors() const;
        /** Every event of every service, after it was taken in. */
        std::function<void(const std::string &service, const svc::Event &)> onEvent;

    private:
        struct Link
        {
            std::string name;
            Service *service = nullptr;  // nullptr: the shell
            std::unique_ptr<svc::Client> client;
            unsigned seen = 0;
            bool asked = false, stale = false, checking = false;
            double askedAt = -1e9, readAt = -1e9;
        };
        void read(Link &l, double nowMs);
        void check(Link &l);

        World &mWorld;
        Pending &mPending;
        std::vector<std::unique_ptr<Link>> mLinks;
        double mNow = 0;
        bool mChanged = false;
    };
}
}
