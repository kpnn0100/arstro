#include "Settings.h"
#include "Strings.h"
#include <cstdlib>
#include <sstream>

namespace arstro
{
namespace solaris
{
    std::string Settings::text() const
    {
        std::ostringstream o;
        o << "sampleRate = " << sampleRate << "\n";
        o << "bufferSize = " << bufferSize << "\n";
        o << "output = " << output << "\n";
        o << "input = " << input << "\n";
        for (const auto &f : folders) o << "folder = " << f << "\n";
        for (const auto &p : ports) o << "port." << p.first << " = " << p.second << "\n";
        if (pluginFoldersSet) // R-VST-12: the user's list, even an empty one
        {
            o << "pluginFolders = custom\n";
            for (const auto &f : pluginFolders) o << "pluginFolder = " << f << "\n";
        }
        o << "metronome = " << (metronome ? "on" : "off") << "\n";
        o << "metronomeLevel = " << metronomeLevel << "\n";
        o << "auditionLevel = " << auditionLevel << "\n";
        o << "newBpm = " << newBpm << "\n";
        o << "newSig = " << newSig << "\n";
        o << "reducedMotion = " << (reducedMotion ? "on" : "off") << "\n";
        o << "uiScale = " << uiScale << "\n";                          // R-ACCESS-1
        o << "highContrast = " << (highContrast ? "on" : "off") << "\n";
        o << "language = " << language << "\n";                       // R-ACCESS-2
        o << "showIds = " << (showIds ? "on" : "off") << "\n";
        o << "agent = " << agent << "\n";                              // R-AGENT-2
        if (!agentArgs.empty()) o << "agentArgs = " << agentArgs << "\n";
        if (!agentSkills.empty()) o << "agentSkills = " << agentSkills << "\n";
        if (agentAllowAll) o << "agentAllowAll = on\n";
        o << "autosave = " << (autosave > 0 ? std::to_string(autosave) : std::string("off")) << "\n";
        o << "driver = " << driver << "\n";
        o << "midiInputs = " << midiInputs << "\n";
        o << "surface = " << surface << "\n";                            // R-CTRL-2
        if (!surfacePort.empty()) o << "surfacePort = " << surfacePort << "\n";
        o << "threads = " << threads << "\n";                            // R-PERF-2
        o << "cpuPercent = " << cpuPercent << "\n";                      // R-PERF-4
        o << "recordQuantize = " << recordQuantize << "\n";
        o << "countIn = " << countIn << "\n";
        for (const auto &k : keys) o << "key." << k.first << " = " << k.second << "\n";
        for (const auto &m : maps) o << "map." << m.first << " = " << m.second << "\n";
        for (const auto &m : midiPorts)
        {
            o << "midiport." << m.name << " = transpose=" << m.transpose << " low=" << m.low << " high=" << m.high << " channel=" << m.channel
              << " on=" << (m.on ? 1 : 0) << "\n";
            for (const auto &f : m.from) o << "midiport." << m.name << ".from = " << f << "\n";
        }
        return o.str();
    }

    Settings Settings::parse(const std::string &text)
    {
        Settings s;
        std::istringstream in(text);
        std::string line;
        auto trim = [](std::string v) {
            const auto a = v.find_first_not_of(" \t\r");
            if (a == std::string::npos) return std::string();
            return v.substr(a, v.find_last_not_of(" \t\r") - a + 1);
        };
        while (std::getline(in, line))
        {
            const auto eq = line.find('=');
            if (eq == std::string::npos || line[0] == ';' || line[0] == '#') continue;
            const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
            if (k == "sampleRate") { const int r = std::atoi(v.c_str()); if (r >= 8000 && r <= 192000) s.sampleRate = r; }
            else if (k == "bufferSize") { const int b = std::atoi(v.c_str()); if (b >= 32 && b <= 8192) s.bufferSize = b; }
            else if (k == "output") s.output = v;
            else if (k == "input") s.input = v;
            else if (k == "folder" && !v.empty()) s.folders.push_back(v);
            else if (k == "pluginFolders") s.pluginFoldersSet = v == "custom";                                  // R-VST-12
            else if (k == "pluginFolder" && !v.empty()) { s.pluginFolders.push_back(v); s.pluginFoldersSet = true; }
            else if (k.rfind("port.", 0) == 0 && k.size() > 5) s.ports.emplace_back(k.substr(5), v);
            else if (k == "metronome") s.metronome = v == "on";
            else if (k == "metronomeLevel") { const double d = std::atof(v.c_str()); if (d >= -40 && d <= 6) s.metronomeLevel = d; }
            else if (k == "auditionLevel") { const double d = std::atof(v.c_str()); if (d >= -40 && d <= 6) s.auditionLevel = d; }
            else if (k == "newBpm") { const double b = std::atof(v.c_str()); if (b >= 20 && b <= 999) s.newBpm = b; }
            else if (k == "newSig" && !v.empty()) s.newSig = v;
            else if (k == "reducedMotion") s.reducedMotion = v == "on";
            else if (k == "uiScale") { const int u = std::atoi(v.c_str()); if (u == 75 || u == 90 || u == 100 || u == 125 || u == 150 || u == 175 || u == 200) s.uiScale = u; } // R-ACCESS-1
            else if (k == "highContrast") s.highContrast = v == "on";
            else if (k == "language" && (v == "auto" || solaris_strings::known(v))) s.language = v; // R-ACCESS-2
            else if (k == "showIds") s.showIds = v == "on";
            else if (k == "agent") { if (!v.empty()) s.agent = v; } // R-AGENT-2
            else if (k == "agentArgs") s.agentArgs = v;
            else if (k == "agentSkills") s.agentSkills = v;
            else if (k == "agentAllowAll") s.agentAllowAll = v == "on";
            else if (k == "autosave") { const int a = v == "off" ? 0 : std::atoi(v.c_str()); if (a == 0 || (a >= 1 && a <= 3600)) s.autosave = a; }
            else if (k == "driver") { if (v == "pulse" || v == "pipewire" || v == "alsa" || v == "web") s.driver = v; }
            else if (k == "midiInputs") { if (!v.empty()) s.midiInputs = v; }
            else if (k == "surface") { if (v == "none" || v == "mcu" || v == "hui") s.surface = v; } // R-CTRL-2
            else if (k == "surfacePort") s.surfacePort = v;
            else if (k == "cpuPercent") { const int n = std::atoi(v.c_str()); if (n >= 1 && n <= 100 && v == std::to_string(n)) s.cpuPercent = n; } // R-PERF-4
            else if (k == "threads") { const int n = std::atoi(v.c_str()); if (v == "auto" || (n >= 1 && n <= 16 && v == std::to_string(n))) s.threads = v; } // R-PERF-2
            else if (k == "recordQuantize") { if (v == "off" || v == "1/4" || v == "1/8" || v == "1/16" || v == "1/32") s.recordQuantize = v; }
            else if (k == "countIn") { const int b = std::atoi(v.c_str()); if (b >= 0 && b <= 4) s.countIn = b; }
            else if (k.rfind("key.", 0) == 0 && k.size() > 4) s.keys.emplace_back(k.substr(4), v); // checked when used (keysOf)
            else if (k.rfind("map.", 0) == 0 && k.size() > 4) s.maps.emplace_back(k.substr(4), v); // R-CTRL-1: checked when used
            else if (k.rfind("midiport.", 0) == 0 && k.size() > 9) // R-MIDI-4
            {
                std::string name = k.substr(9);
                const bool from = name.size() > 5 && name.compare(name.size() - 5, 5, ".from") == 0;
                if (from) name.resize(name.size() - 5);
                MidiRoute *r = nullptr;
                for (auto &m : s.midiPorts)
                    if (m.name == name) r = &m;
                if (!r) { s.midiPorts.push_back(MidiRoute()); r = &s.midiPorts.back(); r->name = name; }
                if (from) { if (!v.empty()) r->from.push_back(v); continue; }
                std::istringstream words(v);
                std::string w;
                while (words >> w)
                {
                    const auto e = w.find('=');
                    if (e == std::string::npos) continue;
                    const std::string f = w.substr(0, e);
                    const int n = std::atoi(w.c_str() + e + 1);
                    if (f == "transpose" && n >= -60 && n <= 60) r->transpose = n;
                    else if (f == "low" && n >= 0 && n <= 127) r->low = n;
                    else if (f == "high" && n >= 0 && n <= 127) r->high = n;
                    else if (f == "channel" && n >= 0 && n <= 16) r->channel = n;
                    else if (f == "on") r->on = n != 0;
                }
            }
        }
        return s;
    }

    std::string Settings::portDevice(const std::string &portName) const
    {
        for (const auto &p : ports)
            if (p.first == portName) return p.second.substr(0, p.second.rfind(':'));
        return std::string();
    }
}
}
