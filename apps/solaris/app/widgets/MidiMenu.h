/*
 *  solaris_ui — MidiMenu: which named MIDI port an instrument is fixed to (R-MIDI-5) — the one menu a track's header and
 *  its strip in the mixer both open. Each pick is ONE `set <ch>.midi=…` line; the ports are the machine's
 *  (`settings.midiPorts`), and a port the strip names that this machine lacks is still listed, saying so.
 */
#pragma once
#include "AppModel.h"
#include "../Words.h"
#include "../../../cosmo/widgets/ContextMenu.h"
#include <functional>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    inline std::vector<cosmo_v2::ContextMenu::Item> midiInputItems(const std::vector<solaris::MidiRouteModel> &ports, const std::string &strip, const std::string &now,
                                                                   const std::function<void(const std::string &)> &command)
    {
        const std::string dot = "  \xC2\xB7 " + say("now");
        std::vector<cosmo_v2::ContextMenu::Item> items;
        items.push_back({say("The keyboard, while it is chosen") + (now.empty() ? dot : std::string()), [strip, command] { if (command) command("set " + strip + ".midi=none"); }});
        bool there = now.empty();
        for (const auto &p : ports)
        {
            there = there || p.name == now;
            items.push_back({say("Always {1}", p.name) + (p.name == now ? dot : std::string()), [strip, command, n = p.name] { if (command) command("set " + strip + ".midi=" + n); }});
        }
        if (!there) items.push_back({say("Always {1}", now) + " " + say("(not on this machine)") + dot, [] {}});
        if (ports.empty())
        {
            cosmo_v2::ContextMenu::Item hint{say("Name a MIDI port in Settings \xE2\x80\xBA MIDI"), [] {}};
            hint.enabled = false;
            items.push_back(hint);
        }
        return items;
    }
}
}
