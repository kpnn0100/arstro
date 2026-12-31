/*
 *  synos-shell — Machine: what the kernel tells about the battery and about things that are plugged in
 *  (R-BAR-6, R-PLUG-1..4). Files under /sys and /proc and nothing else: no daemon has to run for it.
 */
#pragma once
#include "../core/Model.h"
#include <map>
#include <string>
#include <vector>

namespace arstro
{
namespace shell
{
    /** /sys/class/power_supply: every battery of the machine itself, as one. A mouse's is not. */
    BatteryState readBattery(const std::string &root);

    /** Something that can carry sound, MIDI or a picture. A web camera with a microphone is one of these. */
    struct Plugged
    {
        std::string key;    // where it is connected; the same for all parts of one USB device
        std::string name;
        bool sound = false, midi = false, picture = false;
        /** "Sound and MIDI" */
        std::string what() const;
    };
    std::vector<Plugged> readPlugged(const std::string &root);

    /** Tells what has come since it began to look. What is there at the start is not news. */
    class PlugWatch
    {
    public:
        /** The devices that arrived. One is told when all its parts have stood still for `kSettleMs`. */
        std::vector<Plugged> look(const std::vector<Plugged> &now, double nowMs);
        static constexpr double kSettleMs = 700.0;

    private:
        struct Fresh { Plugged seen; double since; };
        std::map<std::string, Plugged> mKnown;
        std::map<std::string, Fresh> mFresh;
        bool mStarted = false;
    };
}
}
