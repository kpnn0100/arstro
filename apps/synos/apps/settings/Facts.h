/*
 *  synos.settings — Facts: what the kernel's own files say about this machine, read and only shown.
 *  Plain files and std::filesystem, no system call of its own; every fact may be missing.
 */
#pragma once
#include "model/World.h"

namespace arstro
{
namespace settings
{
    /** `root` is "" for the real machine. */
    Facts readFacts(const std::string &root = "");
    /** Where the agent's log is (mcp/README.md). "" when there is no home. */
    std::string agentLogPath();
    /** The end of a file, at most `bytes`, beginning at a whole line. */
    std::string fileTail(const std::string &path, size_t bytes);
}
}
