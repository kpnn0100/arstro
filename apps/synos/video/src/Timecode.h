/*
 *  synos-video — Timecode: SMPTE labels at a take's rate (R-VIDEO-18), counted as the controller counts:
 *  drop frame (`;`) at 29.97 and 59.94, 23.976 counted at 24.
 */
#pragma once
#include "Json.h"

namespace arstro
{
namespace video
{
    struct Timecode
    {
        int64_t frames = 0;   // since 00:00:00:00
        int fpsN = 30, fpsD = 1;

        int base() const;     // frames per second as counted
        bool drop() const;
        std::string label() const;
        Timecode plus(int64_t n) const { return {frames + n, fpsN, fpsD}; }
        /** The controller's member "timecode": {"tc","frames","rate","base","drop","wallclock"}. */
        Json json(double wall) const;
        static bool fromJson(const Json &j, Timecode &out);
        /** "10:11:12:13"; the separator before the frames may be ':' or ';'. */
        static bool parse(const std::string &label, int fpsN, int fpsD, Timecode &out, std::string &error);
        /** Local time of day at `wall` seconds since the epoch. */
        static Timecode ofDay(double wall, int fpsN, int fpsD);
    };
    /** "29.97" -> 30000/1001. */
    bool parseRate(const std::string &text, int &n, int &d);
    std::string rateText(int n, int d);
}
}
