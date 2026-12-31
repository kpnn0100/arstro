/*
 *  synos.settings — Icons: a row's icon name -> the drawing. The kit's icons, and the design's that the
 *  kit does not have yet (icons/set_*.svg, made into tables by the kit's own generator).
 */
#pragma once
#include "SettingsIcons.h"
#include "GeneratedIcons.h"
#include <map>
#include <string>

namespace arstro
{
namespace settings
{
    /** nullptr when there is none of that name. */
    inline const kit::icons::IconPath *iconNamed(const std::string &name)
    {
        using namespace kit::icons;
        static const std::map<std::string, const IconPath *> all{
            {"speaker", &kSetSpeaker}, {"usb", &kSetUsb},   {"hdmi", &kSetHdmi},   {"cam", &kSetCam},   {"keys", &kSetKeys},         {"midi", &kSetMidi},
            {"net", &kSetNet},         {"disk", &kSetDisk}, {"agent", &kSetAgent}, {"mic", &kSetMic},   {"terminal", &kSetTerminal}, {"live", &kLive},
            {"display", &kDisplay},    {"apps", &kApps},    {"info", &kInfo},      {"wifi", &kWifi},    {"bluetooth", &kBluetooth},  {"clock", &kClock},
            {"brightness", &kBrightness}, {"trash", &kSetTrash}};
        const auto i = all.find(name);
        return i == all.end() ? nullptr : i->second;
    }
}
}
