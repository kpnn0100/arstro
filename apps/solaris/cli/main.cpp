/*
 *  solaris-cc — Solaris with no window (R-SVC-1, R-API-1, arstro.rule §5).
 *
 *  Seam rule: THIS FILE HOLDS NO BEHAVIOUR. It owns argv, stdin, stdout and the host's file
 *  functions — the things the core is forbidden to touch — and nothing else. Every verb is the
 *  service's grammar (`docs/API.md`), parsed by the same parser the GUI's text dispatch uses, so
 *  anything a script can do here a window can do, and the reverse.
 *
 *      solaris-cc project new song.slp --bpm 128 : strip add --kind instrument --instrument pulsar
 *      solaris-cc --script song.txt
 *      solaris-cc shell --song song.slp          # one service, many lines, undo kept (R-SVC-8)
 *      solaris-cc api --json                     # the document an agent reads first
 *
 *  Prints what each command produced on stdout; a refusal goes to stderr as `refused: line N: …`
 *  and stops the run with exit code 3 (`--keep-going` runs on and exits 3 at the end). A one-shot
 *  run that would end with UNSAVED edits says so on stderr and exits 4, unless `--discard` — an
 *  agent's work is never dropped in silence (R-SVC-8). `--watch` streams every event to stderr.
 */
#include "AudioFiles.h"
#include "VideoFiles.h"
#include "Faces.h"
#include "PluginInstance.h"
#include "Plugins.h"
#include "Machine.h"
#ifdef SOLARIS_HAVE_WASAPI
#include "AudioWasapi.h"
#endif
#ifdef SOLARIS_HAVE_PULSE
#include "AudioInPulse.h"
#include "AudioOutPulse.h"
#ifdef SOLARIS_HAVE_PIPEWIRE
#include "AudioInPipewire.h"
#include "AudioOutPipewire.h"
#endif
#ifdef SOLARIS_HAVE_ALSA
#include "AudioAlsa.h"
#include "MidiInAlsa.h"
#endif
#endif
#ifdef SOLARIS_HAVE_WINMM
#include "MidiWinmm.h"
#endif
#include "SolarisService.h"
#include "mcp/ServiceTools.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

using namespace arstro;
using namespace arstro::solaris;

namespace
{
    constexpr int kOk = 0, kUsage = 2, kRefused = 3, kUnsaved = 4;

    void usage()
    {
        std::printf(
            "solaris-cc — Solaris from a shell\n\n"
            "  solaris-cc [options] <command> [: <command> …]\n"
            "  solaris-cc [options] --script <file>      one command per line; `#` starts a comment\n"
            "  solaris-cc [options] shell [--song <file.slp>]\n"
            "                                            lines from stdin into ONE song session (undo kept);\n"
            "                                            --song opens the file, or makes it when it is not there\n"
            "  solaris-cc api [--json | --md]            every command, event, model field and device parameter\n"
            "  solaris-cc mcp                            Solaris as an MCP server on stdio (R-MCP-1)\n"
            "  solaris-cc mcp --attach <socket>          the same tools on the song open in a `solaris --control` window (R-MCP-2)\n\n"
            "Options: --watch (events to stderr) · --keep-going (run past a refusal, exit 3 at the end) ·\n"
            "         --discard (end with unsaved edits without exit 4)\n"
            "Exit: 0 ok · 2 usage · 3 a line was refused (`refused: line N: …`) · 4 unsaved edits left\n\n"
            "Examples:\n"
            "  project new song.slp --bpm 128\n"
            "  clip add --instrument pulsar --at 0 --length 16     # prints ac_1, then made: strip=… pattern=…\n"
            "  pattern steps pt_1 --pitch kick \"x...x...x...x...\"\n"
            "  notes add pt_2 \"C2@0:0.5 Eb2@1:0.5 G2@2:1:90\"\n"
            "  note add pt_3 --chord Cm7 --at 0 --length 4\n"
            "  ls : show dv_2 : pattern print pt_2\n"
            "  set dv_1.kick.tune=-2 ch_2.gain=-3\n"
            "  project save : render --out mix.wav --stems ch_2\n"
            "  transport play : wait 8 : transport stop     # hear it on the clock device\n"
            "Read docs/AGENTS.md for a whole song.\n");
        std::fputs(solaris_cli::facesUsage(), stdout); // attach, ntwb (Faces.h)
    }

    std::string quote(const std::string &s)
    {
        return s.find_first_of(" \t\"") == std::string::npos && !s.empty() ? s : "\"" + s + "\"";
    }
}

int main(int argc, char **argv)
{
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty() || args[0] == "help" || args[0] == "--help" || args[0] == "-h")
    {
        usage();
        return args.empty() ? kUsage : kOk;
    }
    // the faces that are not this loop (Faces.h): attach builds NO service, ntwb serves one to a browser
    if (args[0] == "attach") return solaris_cli::attachMain(std::vector<std::string>(args.begin() + 1, args.end()));
    if (args[0] == "mcp" && args.size() > 1)
    {
        if (args.size() == 3 && args[1] == "--attach") return solaris_cli::mcpAttachMain(args[2]); // R-MCP-2
        std::fprintf(stderr, "mcp takes nothing, or --attach <socket> — not `%s`\n", args[1].c_str());
        return kUsage;
    }
    if (args[0] == "ntwb") return solaris_cli::ntwbMain(std::vector<std::string>(args.begin() + 1, args.end()));
    bool watch = false, keepGoing = false, discard = false, shell = false;
    std::string script, song;
    auto option = [&](std::vector<std::string> &a) {
        if (a[0] == "--watch") { watch = true; a.erase(a.begin()); }
        else if (a[0] == "--keep-going") { keepGoing = true; a.erase(a.begin()); }
        else if (a[0] == "--discard") { discard = true; a.erase(a.begin()); }
        else if (a[0] == "--script" && a.size() > 1) { script = a[1]; a.erase(a.begin(), a.begin() + 2); }
        else return false;
        return true;
    };
    while (!args.empty() && args[0].rfind("--", 0) == 0 && option(args)) {}
    if (!args.empty() && args[0] == "shell")
    {
        shell = true;
        args.erase(args.begin());
        while (!args.empty())
        {
            if (args[0] == "--song" && args.size() > 1) { song = args[1]; args.erase(args.begin(), args.begin() + 2); }
            else if (!option(args)) { std::fprintf(stderr, "shell takes [--song <file.slp>] — not `%s`\n", args[0].c_str()); return kUsage; }
        }
        if (!script.empty()) { std::fprintf(stderr, "shell reads its lines from stdin — give it no --script\n"); return kUsage; }
    }

    SolarisService::Host host;
    host.decodeAudio = solaris_host::decodeAudio;
    host.writeWav = solaris_host::writeWav;
    host.writeAudio = solaris_host::writeAudio;
    host.probeVideo = solaris_host::probeVideo; // R-VIDEO-1
    host.muxVideo = solaris_host::muxVideo;
    host.listDir = solaris_host::listDir;
    host.listDevices = solaris_host::listDevices;
#ifdef SOLARIS_HAVE_PULSE
    host.audioOut = [] { return std::unique_ptr<IAudioOut>(new solaris_host::AudioOutPulse()); };
    host.audioIn = [] { return std::unique_ptr<IAudioIn>(new solaris_host::AudioInPulse()); }; // R-REC-1
#endif
#ifdef SOLARIS_HAVE_WASAPI
    host.audioOut = [] { return std::unique_ptr<IAudioOut>(new solaris_host::AudioOutWasapi()); }; // R-DEV-8: Windows
    host.audioIn = [] { return std::unique_ptr<IAudioIn>(new solaris_host::AudioInWasapi()); }; // R-REC-1
#endif
#ifdef SOLARIS_HAVE_PIPEWIRE
    host.audioOutFor = [](const std::string &d) { return d == "pipewire" ? std::unique_ptr<IAudioOut>(new solaris_host::AudioOutPipewire()) : nullptr; }; // R-DEV-9
    host.audioInFor = [](const std::string &d) { return d == "pipewire" ? std::unique_ptr<IAudioIn>(new solaris_host::AudioInPipewire()) : nullptr; }; // R-REC-1
#endif
#ifdef SOLARIS_HAVE_ALSA
    host.audioOutFor = [other = host.audioOutFor](const std::string &d) -> std::unique_ptr<IAudioOut> { // R-DEV-11
        if (d == "alsa") return std::make_unique<solaris_host::AudioOutAlsa>();
        return other ? other(d) : nullptr;
    };
    host.audioInFor = [other = host.audioInFor](const std::string &d) -> std::unique_ptr<IAudioIn> {
        if (d == "alsa") return std::make_unique<solaris_host::AudioInAlsa>();
        return other ? other(d) : nullptr;
    };
    host.usbInterface = solaris_host::usbInterface;
    host.listMidiInputs = solaris_host::listMidiInputs; // R-MIDI-2
    host.midiIn = [] { return std::unique_ptr<IMidiIn>(new solaris_host::MidiInAlsa()); };
    host.midiOut = [] { return std::unique_ptr<IMidiOut>(new solaris_host::MidiOutAlsa()); }; // R-CTRL-2: a surface's port
#endif
#ifdef SOLARIS_HAVE_WINMM
    host.listMidiInputs = solaris_host::listMidiInputsWinmm; // R-MIDI-2 on Windows
    host.midiIn = [] { return std::unique_ptr<IMidiIn>(new solaris_host::MidiInWinmm()); };
    host.midiOut = [] { return std::unique_ptr<IMidiOut>(new solaris_host::MidiOutWinmm()); }; // R-CTRL-2
#endif
    // The same settings and recents files the window uses: `settings set` here and the Settings
    // dialog are one setting.
    solaris_host::machinePaths(host.settingsPath, host.recentsPath);
    solaris_host::presetPaths(host.presetsPath, host.factoryPresetsPath); // R-PRESET-1
    solaris_host::templatePaths(host.templatesPath, host.factoryTemplatesPath); // R-PRESET-2
    host.libraryPath = solaris_host::libraryPath(); // R-PRESET-3
    host.pluginsPath = solaris_host::pluginsListPath(); // R-VST-6
    host.scanPlugins = [](const std::vector<std::string> &folders, std::vector<arstro::solaris::PluginModel> &out, std::vector<std::string> &problems, std::string &err) {
        return solaris_host::scanPlugins(folders, out, problems, err);
    };
    host.defaultPluginFolders = solaris_host::pluginSearchPath; // R-VST-12: until the user edits the list
    host.loadPlugin = solaris_host::loadPlugin; // R-VST-6: each in a process of its own
    SolarisService svc(host);
    // The event stream IS the log: a shell run with --watch shows exactly what a window would.
    svc.subscribe([watch](const Event &e) {
        if (watch || e.kind == Event::Kind::Error) std::fprintf(stderr, "%s\n", formatEvent(e).c_str());
    });

    if (!args.empty() && args[0] == "mcp")
    {
        // R-MCP-1: Solaris as a Model Context Protocol server — the same service and the same
        // dispatchText a `shell` line goes through, so an agent's line cannot differ from a
        // shell's. One session, undo kept, like `shell` (R-SVC-8).
        std::string events;
        svc.subscribe([&events](const Event &e) { events += formatEvent(e) + "\n"; });
        arstro::mcp::Server server({"solaris", "1",
            "Solaris, the Arstro DAW, driven through its own command grammar. Read solaris_api first (commands, "
            "events, model, every device parameter) and docs/AGENTS.md for a whole song. Typical loop: solaris_run "
            "\"project new song.slp --bpm 128\" -> clip add / pattern steps / notes add / set dv_1.x=... -> solaris_run "
            "\"ls\" or \"show <id>\" to check -> \"project save\" -> \"render --out mix.wav\". Every edit is one undo step."});
        arstro::mcp::TextService t;
        t.app = "solaris";
        t.runHint = "Grammar: docs/API.md and docs/AGENTS.md (e.g. `clip add --instrument pulsar --at 0 --length 16`).";
        t.runLine = [&svc](const std::string &line, std::string &out, std::string &e) {
            if (!svc.dispatchText(line, e)) return false;
            out = svc.output();
            return true;
        };
        t.takeEvents = [&events]() { std::string e; e.swap(events); return e; };
        arstro::mcp::addTextServiceTools(server, t);
        return arstro::mcp::serveStdio(server);
    }

    std::string err;
    // One line, numbered as the user wrote it: a refusal says WHERE (R-SVC-8).
    auto run = [&](const std::string &line, int number) {
        if (svc.dispatchText(line, err))
        {
            if (!svc.output().empty()) std::fputs(svc.output().c_str(), stdout);
            return true;
        }
        std::fflush(stdout);
        if (number > 0) std::fprintf(stderr, "refused: line %d: %s\n", number, err.c_str());
        else std::fprintf(stderr, "refused: --song: %s\n", err.c_str());
        return false;
    };
    // An agent's edits are never dropped in silence: a run that ends with an unsaved song says so (R-SVC-8).
    auto finish = [&](int code) {
        if (svc.project() && svc.model().dirty && !discard)
        {
            std::fprintf(stderr, "unsaved: %s has edits that were not saved — end with `project save`, or pass --discard to drop them\n",
                         svc.model().projectPath.c_str());
            if (code == kOk) code = kUnsaved;
        }
        return code;
    };

    if (shell)
    {
        // ONE service for every line, so undo, the open song and its ids last the whole session
        if (!song.empty())
        {
            const bool exists = std::filesystem::exists(song);
            if (!run((exists ? "project open " : "project new ") + quote(song), 0)) return kRefused;
        }
        const bool tty = isatty(0) && isatty(1);
        bool refused = false;
        std::string line;
        for (int n = 1;; ++n)
        {
            if (tty) { std::fputs("solaris> ", stdout); std::fflush(stdout); }
            if (!std::getline(std::cin, line)) break;
            if (line == "exit" || line == "quit") break;
            if (!run(line, n)) refused = true;
        }
        return finish(refused ? kRefused : kOk);
    }

    std::vector<std::pair<std::string, int>> lines; // the text and the line number it is reported as
    if (!script.empty())
    {
        std::ifstream f(script);
        if (!f) { std::fprintf(stderr, "cannot read %s\n", script.c_str()); return kUsage; }
        std::string l;
        for (int n = 1; std::getline(f, l); ++n) lines.emplace_back(l, n);
    }
    // ` : ` separates chained commands, so one invocation can be a whole scenario.
    int number = (int)lines.size();
    std::string cur;
    for (size_t i = 0; i <= args.size(); ++i)
    {
        if (i == args.size() || args[i] == ":")
        {
            if (!cur.empty()) lines.emplace_back(cur, ++number);
            cur.clear();
            continue;
        }
        cur += (cur.empty() ? "" : " ") + quote(args[i]);
    }
    bool refused = false;
    for (const auto &l : lines)
        if (!run(l.first, l.second))
        {
            refused = true;
            if (!keepGoing) break;
        }
    return finish(refused ? kRefused : kOk);
}
