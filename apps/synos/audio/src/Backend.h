/*
 *  synos-audio — Backend: the one way to a sound graph (R-AUDIO-2). It keeps `graph()` true and says when it
 *  changed; every decision is the service's. Everything happens on the service's thread.
 *
 *  A request returns false when it cannot even be asked. True means asked: the answer is a changed
 *  graph, or onFailed with the same `what` (R-AUDIO-16).
 */
#pragma once
#include "Graph.h"
#include "svc/Service.h"
#include <chrono>
#include <functional>
#include <memory>

namespace arstro
{
namespace audio
{
    class Backend
    {
    public:
        virtual ~Backend() = default;
        virtual const char *name() const = 0;
        /** Connect, list everything once (waiting a second at most), then follow through svc.addFd/every. */
        virtual void start(svc::Service &) {}
        /** Let the last requests reach the other side, then let go. */
        virtual void stop() {}
        /** A block may be reported this much later than it happened. */
        virtual std::chrono::milliseconds blockDelay() const { return std::chrono::milliseconds(0); }
        /** Whether to deliver onBlock. */
        virtual void watchBlocks(bool) {}

        const Graph &graph() const { return mGraph; }
        std::function<void()> onChanged;
        std::function<void(const BlockReport &)> onBlock;
        std::function<void(const std::string &what, const std::string &why)> onFailed;

        /** The one gate every change goes through (R-AUDIO-4). */
        bool readOnly = false;
        bool link(const std::string &what, uint32_t output, uint32_t input, std::string &e) { return allowed(e) && doLink(what, output, input, e); }
        bool unlink(const std::string &what, uint32_t link, std::string &e) { return allowed(e) && doUnlink(what, link, e); }
        bool setDefault(const std::string &what, bool output, const std::string &node, std::string &e) { return allowed(e) && doDefault(what, output, node, e); }
        /** 0 gives the choice back, -1 leaves it alone. */
        bool setClock(const std::string &what, int rate, int quantum, std::string &e) { return allowed(e) && doClock(what, rate, quantum, e); }
        bool setVolume(const std::string &what, uint32_t node, double volume, std::string &e) { return allowed(e) && doVolume(what, node, volume, e); }
        bool setMute(const std::string &what, uint32_t node, bool mute, std::string &e) { return allowed(e) && doMute(what, node, mute, e); }
        bool setProfile(const std::string &what, uint32_t device, int index, std::string &e) { return allowed(e) && doProfile(what, device, index, e); }

    protected:
        virtual bool doLink(const std::string &, uint32_t, uint32_t, std::string &e) { return no(e); }
        virtual bool doUnlink(const std::string &, uint32_t, std::string &e) { return no(e); }
        virtual bool doDefault(const std::string &, bool, const std::string &, std::string &e) { return no(e); }
        virtual bool doClock(const std::string &, int, int, std::string &e) { return no(e); }
        virtual bool doVolume(const std::string &, uint32_t, double, std::string &e) { return no(e); }
        virtual bool doMute(const std::string &, uint32_t, bool, std::string &e) { return no(e); }
        virtual bool doProfile(const std::string &, uint32_t, int, std::string &e) { return no(e); }

        void changed() { if (onChanged) onChanged(); }
        void failed(const std::string &what, const std::string &why) { if (onFailed) onFailed(what, why); }
        Graph mGraph;

    private:
        bool allowed(std::string &e) const
        {
            if (readOnly) e = "synos-audio runs with --read-only";
            return !readOnly;
        }
        static bool no(std::string &e) { e = "there is no sound graph"; return false; }
    };

    /** Built without PipeWire: nothing there, and it says so. */
    class NoneBackend : public Backend
    {
    public:
        explicit NoneBackend(const std::string &reason) { mGraph.reason = reason; }
        const char *name() const override { return "none"; }
    };

    /** The real one, or a NoneBackend that says why there is none. */
    std::unique_ptr<Backend> makePipewireBackend();
    std::unique_ptr<Backend> makePulseBackend();
}
}
