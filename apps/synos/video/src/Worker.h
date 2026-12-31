/*
 *  synos-video — Worker: one job, in its own process (R-VIDEO-7, R-VIDEO-8). The service starts itself again as
 *  `synos-video --worker "<record>"`; the worker feeds and watches the coder and reports in records on its
 *  standard output:
 *
 *      progress phase=copy|check|export frames=<n> total=<n> fps=<f>
 *      note text=<t>             something worth showing: a repair, skipped damage
 *      copied frames=<n> bytes=<n>
 *      checked ok=<bool> frames=<n> audio_bytes=<n> detail=<t>
 *      failed error=<t>          and exit code 1
 */
#pragma once
#include "svc/Codec.h"
#include <functional>

namespace arstro
{
namespace video
{
    /** Is argv a worker's? Then run it and give its exit code. Call it first in main(). */
    bool workerMain(int argc, char **argv, int &code);

    struct Check { bool ok = false; uint64_t frames = 0, audioBytes = 0; std::string detail; };
    /** The words that make ffmpeg write each picture once, as this version of it wants them. */
    std::vector<std::string> keepFrames();
    using Report = std::function<void(uint64_t frames, uint64_t total)>;
    /** Decode `copy` and compare it with `raw`, byte for byte, every frame and every audio sample. */
    Check checkCopy(const std::string &raw, const std::string &copy, const Report &report);
}
}
