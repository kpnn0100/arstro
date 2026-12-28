/*
 *  synos-audio — FakeBackend: a small studio in memory. The same calls give the same ids and the same
 *  answers every time. It obeys at once; a test can make it refuse, stay silent, or pull a plug.
 */
#pragma once
#include "Backend.h"

namespace arstro
{
namespace audio
{
    class FakeBackend : public Backend
    {
    public:
        FakeBackend();
        const char *name() const override { return "fake"; }
        void start(svc::Service &svc) override { mSvc = &svc; }
        void watchBlocks(bool on) override { watching = on; }

        // ── what a person or a machine does to it ────────────────────────────────────────────
        void unplug(const std::string &device);
        /** Comes back with NEW ids, as in real life. */
        void plug(const std::string &device);
        uint32_t addNode(const std::string &name, const std::string &mediaClass, int inputs, int outputs, const std::string &linkGroup = "");
        void removeNode(const std::string &name);
        /** The daemon goes away / a new one comes, which has forgotten links and clock. */
        void die(const std::string &reason);
        void revive();
        /** The main output's driver ran `n` blocks; the last has `xruns` more, by `late`. */
        void run(int n, int xruns = 0, const std::vector<std::string> &late = {});
        Graph &edit() { return mGraph; }
        void tell() { changed(); }

        std::string refuse;       // not empty: the next request is refused later, with this reason
        bool deaf = false;        // requests are never answered
        bool watching = false;
        std::vector<std::string> asked;   // every request that reached the graph

    protected:
        bool doLink(const std::string &, uint32_t, uint32_t, std::string &) override;
        bool doUnlink(const std::string &, uint32_t, std::string &) override;
        bool doDefault(const std::string &, bool, const std::string &, std::string &) override;
        bool doClock(const std::string &, int, int, std::string &) override;
        bool doVolume(const std::string &, uint32_t, double, std::string &) override;
        bool doMute(const std::string &, uint32_t, bool, std::string &) override;
        bool doProfile(const std::string &, uint32_t, int, std::string &) override;

    private:
        /** True when the request is to be carried out. */
        bool hear(const std::string &what);
        uint32_t makeNode(const std::string &name, const std::string &mediaClass, int inputs, int outputs);
        void makeCardNodes(const Device &d);
        void dropNode(uint32_t id);
        svc::Service *mSvc = nullptr;
        uint32_t mNext = 30;
        int64_t mXruns = 0;
    };
}
}
