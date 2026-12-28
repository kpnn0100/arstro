/*
 *  synos-audio — Graph: what a back end knows, as plain data (R-AUDIO-2, R-AUDIO-5). No PipeWire here.
 */
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace arstro
{
namespace audio
{
    struct Profile
    {
        int index = 0;
        std::string name, description;
        bool available = true;
    };
    /** PipeWire gives the id of a dead thing to the next one, so an id alone does not say that a thing is
     *  still the same. `birth` does; a back end that never reuses ids may leave it 0. */
    struct Thing
    {
        uint32_t id = 0;
        uint64_t birth = 0;
    };
    struct Device : Thing
    {
        std::string name, description;
        int profile = -1;                  // the index of the active one, -1 = not known
        std::vector<Profile> profiles;
    };
    struct Node : Thing
    {
        std::string name, description, mediaClass, state, error;
        uint32_t device = 0;               // 0 = belongs to no card
        std::string linkGroup;             // nodes with the same one are connected inside their program
        bool hasVolume = false, mute = false;
        double volume = 1;                 // on the slider's (cubic) scale
    };
    /** What a device says about its own delay, in three parts that add up. */
    struct Latency
    {
        double blocks = 0, frames = 0, ns = 0;
        bool known() const { return blocks > 0 || frames > 0 || ns > 0; }
        double ms(int rate, int quantum) const { return (rate > 0 ? (blocks * quantum + frames) * 1000.0 / rate : 0) + ns / 1e6; }
    };
    struct Port : Thing
    {
        uint32_t node = 0;
        std::string name, channel;
        bool output = false, monitor = false;
        Latency latency;
    };
    struct Link : Thing
    {
        uint32_t output = 0, input = 0;    // port ids
        std::string state;
    };
    /** What PipeWire's settings say. What a running graph really does arrives in BlockReport. */
    struct Clock
    {
        int rate = 0, quantum = 0;               // the defaults
        int forcedRate = 0, forcedQuantum = 0;   // 0 = not forced
    };

    struct Graph
    {
        /** Connected AND everything listed once. Before that the graph is not to be believed. */
        bool available = false;
        std::string reason;                      // why not available
        bool hasDefaults = false;                // something keeps a main output and input (a session manager)
        bool countsXruns = false;                // PipeWire offers its profiler
        std::string output, input;               // node names, "" = none
        Clock clock;
        std::map<uint32_t, Device> devices;
        std::map<uint32_t, Node> nodes;
        std::map<uint32_t, Port> ports;
        std::map<uint32_t, Link> links;
    };

    /** One block of a running graph, as its driver recorded it. */
    struct BlockReport
    {
        uint32_t driver = 0;
        std::string driverName;
        int64_t at = 0;                          // when it began, ns of the steady clock
        int rate = 0, quantum = 0;
        double load = 0;                         // 0..1 of the block's time, smoothed
        double busyMs = 0;                       // from the wake-up to the end
        int64_t xruns = 0;                       // how often the device ran dry, since it exists
        std::vector<uint32_t> followers;
        std::vector<std::string> unfinished;     // who had begun and not finished when the next block was due
    };

    /** "node:port", the name a route is remembered by. */
    std::string portName(const Graph &g, uint32_t port);
    /** The port with that name, 0 when it is not here. The lowest id when several have it. */
    uint32_t findPort(const Graph &g, const std::string &name, bool output);

    struct Edge { uint32_t from, to; };          // node ids
    /** If connecting `from` to `to` closes a loop: its nodes, first one repeated at the end. `extra` are
     *  connections that are asked for but not in the graph yet. Empty = no loop (R-AUDIO-12). */
    std::vector<uint32_t> loopBy(const Graph &g, const std::vector<Edge> &extra, uint32_t from, uint32_t to);
}
}
