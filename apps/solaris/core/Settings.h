/*
 *  solaris_core — Settings: the MACHINE's, never a song's (R-SET-2, R-DEV-3).
 *
 *  A song names logical ports ("Main", "Phones"); this file says which device and channels each
 *  port is on THIS machine, which devices are in use, the rate new songs start at, the buffer, and
 *  the sample folders the browser lists first. The host gives the path; the text format is the
 *  suite's `key = value`, one per line, a folder per `folder` line, a port per `port.<name>` line.
 */
#pragma once
#include "MidiRouter.h"
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace solaris
{
    struct Settings
    {
        int sampleRate = 48000;                 // new songs start here; the clock device's preferred rate
        int bufferSize = 256;                   // frames per device write
        std::string output;                     // the clock device's id ("" = the system default)
        std::string input;
        std::vector<std::string> folders;       // R-SET-1: the browser's quick-access list, in order
        // R-VST-12: where `plugins scan` looks — once the user has edited it (`pluginFoldersSet`); until then the host's
        std::vector<std::string> pluginFolders;
        bool pluginFoldersSet = false;
        std::vector<std::pair<std::string, std::string>> ports; // port name → "<device id>:<first channel>"
        // R-SET-3: the rest of the sheet
        bool metronome = false;                 // clicks while playing (R-TIME-4), never in a render
        double metronomeLevel = -6.0;           // dB, −40 … 6
        double auditionLevel = -6.0;            // dB, −40 … 6: a sample previewed from the browser (R-EDM-9)
        double newBpm = 120.0;                  // what `project new` starts at without --bpm
        std::string newSig = "4/4";             // … and without --sig
        bool reducedMotion = false;             // the UI's tweens collapse (design rule §2.6), with the OS's
        int uiScale = 100;                      // R-ACCESS-1: the window drawn at this % (cosmo's steps), eased
        bool highContrast = false;              // R-ACCESS-1: the neutrals toward black, white and solid borders, eased
        std::string language = "auto";          // R-ACCESS-2: the window's words — auto (the OS's, when Solaris has it) or a code
        bool showIds = false;                   // R-UI-11: every object's id drawn beside its name (View › Show IDs)
        std::string agent = "claude";           // R-AGENT-2: the user's agent — claude | acp:<command> | cmd:<command>
        std::string agentArgs, agentSkills;     // … appended to it; extra skill folders, `:`-separated
        bool agentAllowAll = false;             // … approve every permission an ACP agent asks for
        int autosave = 60;                      // R-SAFE-1: seconds between autosaves of an unsaved song; 0 = off
        std::string driver = "pulse";            // R-DEV-9: pulse | pipewire | alsa (R-DEV-11: the card itself) | web — how the clock device is reached (web: R-SVC-7, the page that listens)
        std::string midiInputs = "all";         // R-MIDI-2: all | none | port names, comma-separated
        std::string surface = "none";           // R-CTRL-2: none | mcu (Mackie Control) | hui
        std::string surfacePort;                // … the port it is on, in and out — never the keyboard's
        std::string threads = "auto";           // R-PERF-2: auto | 1 … 16 — the engine's threads
        int cpuPercent = 75;                    // R-PERF-4: the share of the machine's cores "auto" may use, 25 … 100 (Cosmo's row)
        std::string recordQuantize = "off";     // R-MIDI-2: off | 1/4 | 1/8 | 1/16 | 1/32 — a recorded note's start
        int countIn = 0;                        // R-MIDI-2: bars of click before a recording (0 = none)
        // R-SET-4: `key.<action> = <combos>` — only the actions this machine re-keyed (the rest keep their defaults)
        std::vector<std::pair<std::string, std::string>> keys;
        // R-CTRL-1: `map.<cc> = <address>` — a MIDI control (`<n>` or `<ch>/<n>`) and the number it moves
        std::vector<std::pair<std::string, std::string>> maps;
        // R-MIDI-4: the named ports — `midiport.<name> = transpose=… low=… high=… channel=… on=…`, a `.from` line a source
        std::vector<MidiRoute> midiPorts;

        std::string text() const;
        static Settings parse(const std::string &text);
        /** The device a port name maps to on this machine ("" = the clock device). */
        std::string portDevice(const std::string &portName) const;
    };
}
}
