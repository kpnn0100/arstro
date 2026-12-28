/* synos-guard — Doctor: every real-time prerequisite of this machine, with the fix (R-GUARD-17). */
#pragma once
#include "Machine.h"
#include <functional>

namespace arstro
{
namespace guard
{
    struct Finding { std::string name, result, reason, fix; };   // result: pass warn fail unknown

    /** Whether FIFO is granted to this user's threads. `reason` when it is not. The limits decide, and
     *  then `trial` (a real attempt; may be empty) has the last word. */
    rt::Grant realtimeAllowed(const Machine &m, const std::function<rt::Grant()> &trial);

    std::vector<Finding> examine(const Machine &m, const rt::Cores &cores, const rt::Grant &realtime);
}
}
