// The service's host on this machine — its codecs, devices, paths and plugins — for every front end that runs Solaris
// here: the GTK window (linux_main.cpp) and the browser face (web_main.cpp). One copy, so the two never drift.
#include "ServiceHost.h"
#include "AudioFiles.h"
#include "VideoFiles.h"
#include "Machine.h"
#include "PluginInstance.h"
#include "Plugins.h"
#ifdef SOLARIS_HAVE_WASAPI
#include "AudioWasapi.h"
#endif
#ifdef SOLARIS_HAVE_WINMM
#include "MidiWinmm.h"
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

namespace arstro
{
namespace solaris_host
{

solaris::SolarisService::Host desktopServiceHost()
{
    solaris::SolarisService::Host h;
    h.decodeAudio = solaris_host::decodeAudio;
    h.writeWav = solaris_host::writeWav;
    h.writeAudio = solaris_host::writeAudio;
    h.probeVideo = solaris_host::probeVideo; // R-VIDEO-1
    h.muxVideo = solaris_host::muxVideo;
    h.listDir = solaris_host::listDir;
    h.listDevices = solaris_host::listDevices;
#ifdef SOLARIS_HAVE_PULSE
    h.audioOut = [] { return std::unique_ptr<solaris::IAudioOut>(new solaris_host::AudioOutPulse()); };
    h.audioIn = [] { return std::unique_ptr<solaris::IAudioIn>(new solaris_host::AudioInPulse()); }; // R-REC-1
#endif
#ifdef SOLARIS_HAVE_WASAPI
    h.audioOut = [] { return std::unique_ptr<solaris::IAudioOut>(new solaris_host::AudioOutWasapi()); }; // R-DEV-8: Windows
    h.audioIn = [] { return std::unique_ptr<solaris::IAudioIn>(new solaris_host::AudioInWasapi()); }; // R-REC-1
#endif
#ifdef SOLARIS_HAVE_PIPEWIRE
    h.audioOutFor = [](const std::string &d) { return d == "pipewire" ? std::unique_ptr<solaris::IAudioOut>(new solaris_host::AudioOutPipewire()) : nullptr; }; // R-DEV-9
    h.audioInFor = [](const std::string &d) { return d == "pipewire" ? std::unique_ptr<solaris::IAudioIn>(new solaris_host::AudioInPipewire()) : nullptr; }; // R-REC-1
#endif
#ifdef SOLARIS_HAVE_ALSA
    // R-DEV-11: the sound card itself, beside whatever named driver there is
    h.audioOutFor = [other = h.audioOutFor](const std::string &d) -> std::unique_ptr<solaris::IAudioOut> {
        if (d == "alsa") return std::make_unique<solaris_host::AudioOutAlsa>();
        return other ? other(d) : nullptr;
    };
    h.audioInFor = [other = h.audioInFor](const std::string &d) -> std::unique_ptr<solaris::IAudioIn> {
        if (d == "alsa") return std::make_unique<solaris_host::AudioInAlsa>();
        return other ? other(d) : nullptr;
    };
    h.usbInterface = solaris_host::usbInterface;
#endif
    h.liveLines = true; // R-MIDI-6: a window — its live lines sound while the song is stopped
#ifdef SOLARIS_HAVE_ALSA
    h.listMidiInputs = solaris_host::listMidiInputs; // R-MIDI-2
    h.midiIn = [] { return std::unique_ptr<solaris::IMidiIn>(new solaris_host::MidiInAlsa()); };
    h.midiOut = [] { return std::unique_ptr<solaris::IMidiOut>(new solaris_host::MidiOutAlsa()); }; // R-CTRL-2: a surface's port
#endif
#ifdef SOLARIS_HAVE_WINMM
    h.listMidiInputs = solaris_host::listMidiInputsWinmm; // R-MIDI-2 on Windows
    h.midiIn = [] { return std::unique_ptr<solaris::IMidiIn>(new solaris_host::MidiInWinmm()); };
    h.midiOut = [] { return std::unique_ptr<solaris::IMidiOut>(new solaris_host::MidiOutWinmm()); }; // R-CTRL-2
#endif
    solaris_host::machinePaths(h.settingsPath, h.recentsPath); // the same files solaris-cc uses
    solaris_host::presetPaths(h.presetsPath, h.factoryPresetsPath); // R-PRESET-1
    solaris_host::templatePaths(h.templatesPath, h.factoryTemplatesPath); // R-PRESET-2
    h.libraryPath = solaris_host::libraryPath(); // R-PRESET-3
    h.pluginsPath = solaris_host::pluginsListPath(); // R-VST-6
    h.scanPlugins = [](const std::vector<std::string> &folders, std::vector<arstro::solaris::PluginModel> &out, std::vector<std::string> &problems, std::string &err) {
        return solaris_host::scanPlugins(folders, out, problems, err);
    };
    h.defaultPluginFolders = solaris_host::pluginSearchPath; // R-VST-12: until the user edits the list
    h.loadPlugin = solaris_host::loadPlugin; // R-VST-6: each in a process of its own
    return h;
}
}
}
