/*
 *  synos-video — Monitor: exposure and focus numbers, measured once for every front end (R-VIDEO-17).
 *  Measured on the scaled-down picture BEFORE the look: they describe the signal, not the LUT.
 */
#pragma once
#include "Frame.h"
#include "synosvideo/Preview.h"

namespace arstro
{
namespace video
{
    struct Analysis
    {
        uint64_t frame = 0;
        uint8_t hist[kHistBins] = {};                  // share per 1/128 of the range, sqrt scaled to 0..255
        uint8_t wave[kWaveLevels * kWaveColumns] = {}; // row 0 = black; column = a slice of the width
        float mean = 0;                                // % of the range
        float black = 0, white = 0;                    // % of the picture under 1 % / over 99 %
        float zebra = 0;                               // % of the picture over the zebra level
        float bands[6] = {};                           // % of the picture in each false colour band
        float focus = 0;                               // mean edge strength, 0..100: compare, do not read
        float peaking = 0;                             // % of the picture that peaking would mark
    };
    struct Band { float from, to; uint32_t rgb; const char *name; };
    /** The controller's table (monitor.py), so a colour means the same everywhere. */
    extern const Band kBands[6];

    void analyze(const Picture &p, double zebraLevel, Analysis &out);

    enum class Overlay { Off, FalseColor, Zebra, Peaking };
    /** Draw on `shown`; the levels come from `signal`, the picture before the look. */
    void drawOverlay(Overlay o, const Picture &signal, double zebraLevel, uint64_t frame, Picture &shown);
}
}
