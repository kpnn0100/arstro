#include "Graph.h"
#include <algorithm>
#include <deque>

namespace arstro
{
namespace audio
{
    std::string portName(const Graph &g, uint32_t port)
    {
        const auto p = g.ports.find(port);
        if (p == g.ports.end()) return "";
        const auto n = g.nodes.find(p->second.node);
        return (n == g.nodes.end() ? std::string() : n->second.name) + ":" + p->second.name;
    }
    uint32_t findPort(const Graph &g, const std::string &name, bool output)
    {
        for (const auto &p : g.ports)
            if (p.second.output == output && portName(g, p.first) == name) return p.first;
        return 0;
    }

    std::vector<uint32_t> loopBy(const Graph &g, const std::vector<Edge> &extra, uint32_t from, uint32_t to)
    {
        std::multimap<uint32_t, uint32_t> next;
        for (const auto &l : g.links)
        {
            const auto a = g.ports.find(l.second.output), b = g.ports.find(l.second.input);
            if (a != g.ports.end() && b != g.ports.end()) next.emplace(a->second.node, b->second.node);
        }
        for (const Edge &e : extra) next.emplace(e.from, e.to);
        // A loopback or a filter chain is two nodes with the sound passing between them unseen.
        for (const auto &a : g.nodes)
            for (const auto &b : g.nodes)
                if (a.first != b.first && !a.second.linkGroup.empty() && a.second.linkGroup == b.second.linkGroup)
                    next.emplace(a.first, b.first);

        // The shortest way from `to` back to `from`.
        std::map<uint32_t, uint32_t> cameFrom{{to, to}};
        std::deque<uint32_t> todo{to};
        while (!todo.empty() && !cameFrom.count(from))
        {
            const uint32_t at = todo.front();
            todo.pop_front();
            for (auto r = next.equal_range(at); r.first != r.second; ++r.first)
                if (cameFrom.emplace(r.first->second, at).second) todo.push_back(r.first->second);
        }
        if (!cameFrom.count(from)) return {};
        std::vector<uint32_t> loop{from};
        for (uint32_t at = from; at != to;) loop.push_back(at = cameFrom[at]);
        loop.push_back(from);
        std::reverse(loop.begin(), loop.end());
        return loop;
    }
}
}
