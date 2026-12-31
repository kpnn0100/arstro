/* synos-net — the service: commands in, the radios' state and events out. No D-Bus here (Backend.h). */
#pragma once
#include "Backend.h"
#include "svc/Main.h"
#include <map>

namespace arstro
{
namespace net
{
    struct Choice { std::string backend = "auto"; };  // auto | fake

    class NetService
    {
    public:
        NetService(svc::Service &s, const svc::Options &o, const Choice &c = {});
        ~NetService();

    private:
        void commands();
        void heard(const Tell &t);
        void took(const Snapshot &now);
        bool ready(bool wifi, svc::Reply &r) const;
        const Network *network(const std::string &name) const;
        const Peer *peer(const std::string &idOrName) const;
        void ask(Ask a);

        svc::Service &svc;
        Choice mChoice;
        std::unique_ptr<Backend> mBackend;
        std::shared_ptr<bool> mAlive = std::make_shared<bool>(true);
        Snapshot mNow;
        bool mKnown = false;
        struct Work { std::string doing, error; bool password = false; };
        std::map<std::string, Work> mWifiWork, mPeerWork;  // by network name, by device id
        Tell mPrompt;                                      // what a device wants to know; id "" = nothing
    };
}
}
