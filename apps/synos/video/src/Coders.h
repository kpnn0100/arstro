/*
 *  synos-video — Coders: what this machine can code with, and the exact command lines (R-VIDEO-14).
 *  Every trap of a coder lives here and nowhere else. The builders are plain functions of a plan, so a
 *  test reads the command line for a board it does not have.
 */
#pragma once
#include "Arh.h"
#include "Process.h"

namespace arstro
{
namespace video
{
    struct CoderRow
    {
        std::string name;    // libx264, mpph265enc, magicyuv, ...
        std::string codec;   // h264 | h265 | magicyuv | ffv1
        std::string engine;  // software | rockchip
        bool available = false;
        std::string reason;  // why not
        std::string note;    // its known limits
    };
    struct Coders
    {
        bool ffmpeg = false;
        std::string ffmpegReason;
        std::vector<CoderRow> rows;
        const CoderRow *find(const std::string &codec, const std::string &engine) const;
        /** The coder for a wish: codec auto|h264|h265, engine auto|software|rockchip. Null with a reason. */
        const CoderRow *pick(const std::string &codec, const std::string &engine, std::string &error) const;
    };
    /** Runs `ffmpeg -encoders`, and `gst-inspect-1.0` when the Rockchip coder's device is there. */
    Coders detectCoders();

    struct EncodePlan
    {
        std::string coder = "libx264";       // a CoderRow name
        Layout layout;                        // what the source delivers
        int fpsN = 30, fpsD = 1;
        double bitrate = 0;                   // Mbit/s; 0 = constant quality (libx264/libx265)
        bool live = true;                     // while recording: speed over size
        std::string container = "mov";        // mov | mkv | mp4
        std::string timecode;                 // "" = none
        std::string cube;                     // the look to burn in, a .cube file
        int height = 0;                       // scale down to this many rows; 0 = as it is
        AudioFormat audio;                    // comes in on descriptor 3
        std::string out;
        std::string input;                    // a coded file to read; "" = frames on standard input
        bool inputFull = false, input709 = true, inputRgb = false;
    };
    /** Frames go in as planarName(layout.pix), re-laid by toPlanar(). */
    Argv encodeCommand(const EncodePlan &p);
    /** The pixel layout encodeCommand() expects on standard input. */
    std::string encodeInput(const EncodePlan &p);
    std::string containerExtension(const std::string &container);

    struct LosslessPlan { std::string codec, planar, timecode, out; int width = 0, height = 0, fpsN = 30, fpsD = 1; AudioFormat audio; };
    Argv losslessCommand(const LosslessPlan &p);
}
}
