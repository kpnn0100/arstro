/*
 *  synos-audio — Routes: the connections to remember, by name, and their file (R-AUDIO-15).
 */
#pragma once
#include <string>
#include <vector>

namespace arstro
{
namespace audio
{
    struct Route
    {
        std::string from, to;     // "node:port"
        bool operator==(const Route &o) const { return from == o.from && to == o.to; }
    };

    /** `$XDG_STATE_HOME/synos/audio/routes`, else `~/.local/state/...`; `<root>/state/synos/audio/routes`. */
    std::string routesPath(const std::string &root);
    /** No file is no routes. A line that is not a route is reported in `bad` and left out. False when it
     *  exists but cannot be read. */
    bool loadRoutes(const std::string &path, std::vector<Route> &routes, std::vector<std::string> &bad, std::string &error);
    /** Write beside, fsync, rename. */
    bool saveRoutes(const std::string &path, const std::vector<Route> &routes, std::string &error);
}
}
