#include "FakeBackend.h"

namespace arstro
{
namespace audio
{
    static const char *kScarlett = "alsa_card.scarlett", *kCodec = "alsa_card.codec";

    FakeBackend::FakeBackend()
    {
        mGraph.available = mGraph.hasDefaults = mGraph.countsXruns = true;
        mGraph.clock.rate = 48000;
        mGraph.clock.quantum = 1024;
        plug(kScarlett);
        plug(kCodec);
        addNode("synth", "", 0, 2);
        addNode("fx", "", 2, 2);
        addNode("verb", "", 2, 2);
        addNode("recorder", "Stream/Input/Audio", 2, 0);
        mGraph.output = "alsa_output.scarlett";
        mGraph.input = "alsa_input.scarlett";
    }

    uint32_t FakeBackend::addNode(const std::string &name, const std::string &mediaClass, int inputs, int outputs, const std::string &linkGroup)
    {
        const uint32_t id = makeNode(name, mediaClass, inputs, outputs);
        mGraph.nodes[id].linkGroup = linkGroup;
        changed();
        return id;
    }
    uint32_t FakeBackend::makeNode(const std::string &name, const std::string &mediaClass, int inputs, int outputs)
    {
        static const char *kChannels[] = {"FL", "FR", "RL", "RR"};
        const bool sink = mediaClass == "Audio/Sink", source = mediaClass == "Audio/Source";
        Node n;
        n.id = mNext++;
        n.name = n.description = name;
        n.mediaClass = mediaClass;
        n.state = "running";
        n.hasVolume = !mediaClass.empty();
        mGraph.nodes[n.id] = n;
        const auto port = [&](bool output, int i, int of, const char *prefix, bool monitor) {
            Port p;
            p.id = mNext++;
            p.node = n.id;
            p.output = output;
            p.monitor = monitor;
            p.channel = of == 1 ? "MONO" : i < 4 ? kChannels[i] : "AUX" + std::to_string(i);
            p.name = std::string(prefix) + "_" + p.channel;
            if (sink && !output) p.latency.blocks = 1, p.latency.frames = 48;
            if (source) p.latency.blocks = 1;
            mGraph.ports[p.id] = p;
        };
        for (int i = 0; i < inputs; ++i) port(false, i, inputs, sink ? "playback" : "input", false);
        for (int i = 0; i < outputs; ++i) port(true, i, outputs, sink ? "monitor" : source ? "capture" : "output", sink);
        return n.id;
    }
    void FakeBackend::dropNode(uint32_t id)
    {
        for (auto p = mGraph.ports.begin(); p != mGraph.ports.end();)
        {
            if (p->second.node != id) { ++p; continue; }
            for (auto l = mGraph.links.begin(); l != mGraph.links.end();)
                l = l->second.output == p->first || l->second.input == p->first ? mGraph.links.erase(l) : std::next(l);
            p = mGraph.ports.erase(p);
        }
        mGraph.nodes.erase(id);
    }
    void FakeBackend::removeNode(const std::string &name)
    {
        for (const auto &n : mGraph.nodes)
            if (n.second.name == name) { dropNode(n.first); break; }
        changed();
    }

    void FakeBackend::makeCardNodes(const Device &d)
    {
        const bool usb = d.name == kScarlett;
        const std::string tail = usb ? "scarlett" : "codec";
        if (d.profiles[(size_t)d.profile].name == "off") return;
        const uint32_t out = makeNode("alsa_output." + tail, "Audio/Sink", 2, 2), in = makeNode("alsa_input." + tail, "Audio/Source", 0, usb ? 2 : 1);
        mGraph.nodes[out].device = mGraph.nodes[in].device = d.id;
        mGraph.nodes[out].description = d.description + " output";
        mGraph.nodes[in].description = d.description + " input";
    }
    void FakeBackend::plug(const std::string &name)
    {
        Device d;
        d.id = mNext++;
        d.name = name;
        d.description = name == kScarlett ? "Scarlett 2i2" : "Built-in codec";
        d.profiles = {{0, "off", "Off", true}, {1, "duplex", "Stereo duplex", true}, {2, "surround", "Surround 5.1", false}};
        d.profile = 1;
        mGraph.devices[d.id] = d;
        makeCardNodes(d);
        changed();
    }
    void FakeBackend::unplug(const std::string &name)
    {
        for (const auto &d : mGraph.devices)
            if (d.second.name == name)
            {
                std::vector<uint32_t> mine;
                for (const auto &n : mGraph.nodes)
                    if (n.second.device == d.first) mine.push_back(n.first);
                for (const uint32_t id : mine) dropNode(id);
                mGraph.devices.erase(d.first);
                break;
            }
        changed();
    }

    void FakeBackend::die(const std::string &reason)
    {
        mGraph.available = false;
        mGraph.reason = reason;
        changed();
    }
    void FakeBackend::revive()
    {
        mGraph.available = true;
        mGraph.reason.clear();
        mGraph.links.clear();
        mGraph.clock.forcedRate = mGraph.clock.forcedQuantum = 0;
        mXruns = 0;
        changed();
    }
    void FakeBackend::run(int n, int xruns, const std::vector<std::string> &late)
    {
        const Clock &c = mGraph.clock;
        for (int i = 1; i <= n && watching; ++i)
        {
            BlockReport b;
            for (const auto &node : mGraph.nodes)
                if (node.second.name == mGraph.output) b.driver = node.first;
                else b.followers.push_back(node.first);
            b.driverName = mGraph.output;
            b.at = std::chrono::steady_clock::now().time_since_epoch() / std::chrono::nanoseconds(1);
            b.rate = c.forcedRate ? c.forcedRate : c.rate;
            b.quantum = c.forcedQuantum ? c.forcedQuantum : c.quantum;
            b.load = 0.25;
            b.busyMs = i == n ? 2 : 1;
            if (i == n) { mXruns += xruns; b.unfinished = late; }
            b.xruns = mXruns;
            if (onBlock) onBlock(b);
        }
    }

    bool FakeBackend::hear(const std::string &what)
    {
        asked.push_back(what);
        if (!refuse.empty())
        {
            const std::string why = refuse;
            refuse.clear();
            // Later, as PipeWire does it.
            if (mSvc) mSvc->post([this, what, why] { failed(what, why); });
            return false;
        }
        return !deaf;
    }
    bool FakeBackend::doLink(const std::string &what, uint32_t output, uint32_t input, std::string &)
    {
        if (!hear(what)) return true;
        const uint32_t id = mNext++;
        Link l;
        l.id = id;
        l.output = output;
        l.input = input;
        l.state = "active";
        mGraph.links[id] = l;
        changed();
        return true;
    }
    bool FakeBackend::doUnlink(const std::string &what, uint32_t link, std::string &)
    {
        if (!hear(what)) return true;
        mGraph.links.erase(link);
        changed();
        return true;
    }
    bool FakeBackend::doDefault(const std::string &what, bool output, const std::string &node, std::string &)
    {
        if (!hear(what)) return true;
        (output ? mGraph.output : mGraph.input) = node;
        changed();
        return true;
    }
    bool FakeBackend::doClock(const std::string &what, int rate, int quantum, std::string &)
    {
        if (!hear(what)) return true;
        if (rate >= 0) mGraph.clock.forcedRate = rate;
        if (quantum >= 0) mGraph.clock.forcedQuantum = quantum;
        changed();
        return true;
    }
    bool FakeBackend::doVolume(const std::string &what, uint32_t node, double volume, std::string &)
    {
        if (!hear(what)) return true;
        mGraph.nodes[node].volume = volume;
        changed();
        return true;
    }
    bool FakeBackend::doMute(const std::string &what, uint32_t node, bool mute, std::string &)
    {
        if (!hear(what)) return true;
        mGraph.nodes[node].mute = mute;
        changed();
        return true;
    }
    bool FakeBackend::doProfile(const std::string &what, uint32_t device, int index, std::string &)
    {
        if (!hear(what)) return true;
        Device &d = mGraph.devices[device];
        d.profile = index;
        std::vector<uint32_t> mine;
        for (const auto &n : mGraph.nodes)
            if (n.second.device == device) mine.push_back(n.first);
        for (const uint32_t id : mine) dropNode(id);
        makeCardNodes(d);
        changed();
        return true;
    }
}
}
