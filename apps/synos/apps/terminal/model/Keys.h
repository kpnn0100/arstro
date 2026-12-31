/* synos.terminal — Keys: what a key sends to a program, as an xterm does (R-TERM-4). */
#pragma once
#include <string>

namespace arstro
{
namespace terminal
{
    struct Held { bool ctrl = false, alt = false, shift = false; };

    /** "ctrl-alt-left" → what is held, and "left". */
    std::string takeHeld(std::string name, Held &held);
    /** A named key ("up", "f5", "enter") or one letter. `cursorKeys`: the program asked for the other arrows. */
    std::string bytesFor(const std::string &key, const Held &held, bool cursorKeys);
}
}
