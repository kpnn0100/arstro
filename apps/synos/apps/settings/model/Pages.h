/*
 *  synos.settings — Pages: what each page says (R-SET-4, R-SET-20).
 *
 *  One pure function for each page: the World in, a Page out. The words, the order and which row is
 *  disabled and why are all decided here and nowhere else.
 */
#pragma once
#include "Row.h"
#include "World.h"

namespace arstro
{
namespace settings
{
    struct PageInfo
    {
        const char *id, *title, *icon;
        const char *services;  // whose state it shows, for how often that is read
    };
    /** The rail, in its order. */
    const std::vector<PageInfo> &pageList();
    /** The page a name means ("clock" is on "midi"); "" when it means none. */
    std::string pageNamed(const std::string &name);

    /** The device whose page is open and that gives MIDI: what synos-control should watch. "" = none. */
    std::string watchedPort(const World &w);
    Page makePage(const std::string &id, const World &w);

    /** The last `count` lines of the agent's log, short enough to read: time, service, line, result. */
    std::vector<std::string> agentLogLines(const std::string &logText, size_t count);
    /** How to connect an agent: the lines of mcp/README.md. */
    const std::vector<std::string> &connectOnDevice();
    const std::vector<std::string> &connectOverSsh();
}
}
