/*
 *  synos-cc mcp — the tools an agent gets, on core/Mcp (R-MCP-6…11).
 */
#pragma once
#include "Agent.h"
#include "mcp/Server.h"

namespace arstro
{
namespace cc
{
    /** Register every tool. `agent` must outlive the server. With null the tools can be listed and
     *  not called: that is how the catalogue is printed. */
    void addTools(mcp::Server &server, Agent *agent);

    /** The catalogue, from the registered tools (R-MCP-11). */
    std::string toolsMarkdown(const mcp::Server &server);
    std::string toolsJson(const mcp::Server &server);

    /** `synos-cc mcp …`: args are what follows `mcp`. Returns the exit code. */
    int mcpMain(const std::vector<std::string> &args);
}
}
