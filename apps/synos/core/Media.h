/*
 *  synos-shell — Media: what the shell says about sound, picture and time (R-HOME-5, R-BAR-2).
 *
 *  Pure functions from the model to words. Home's cards and the status bar both read them, so the
 *  two cannot disagree, and a test can check the words without drawing anything.
 */
#pragma once
#include "Model.h"
#include <string>

namespace arstro
{
namespace shell
{
    struct CardText
    {
        std::string value;     // the large line
        std::string detail;    // the small line under it
        std::string badge;     // top right, "" = none
        bool quiet = false;    // the service is not there: said calmly, in the muted colour
        bool alert = false;    // the badge is a warning
    };

    CardText audioCard(const Model &m);
    CardText videoCard(const Model &m);
    CardText clockCard(const Model &m);

    /** "48k · 64 · 5.3 ms", without the latency when `brief`; "" when sound is not running. */
    std::string audioStatus(const Model &m, bool brief);
    /** "3 drop-outs"; "" when there was none. */
    std::string dropoutStatus(const Model &m);
    /** "120.0 BPM" while the clock plays; "" otherwise. */
    std::string tempoStatus(const Model &m);
    /** "04:07", or "1:04:07" from an hour on. */
    std::string elapsedText(double seconds);
    /** Beats in a bar, from "6/8": 1 to 16. */
    int beatsPerBar(const std::string &signature);

    /** A musical position and the moment it was true. */
    struct BeatAnchor
    {
        double atMs = 0;
        int bar = 1, beat = 1;
        double quarters = 0;     // quarter notes since the beginning, for the part of a beat
        double bpm = 0;          // quarter notes per minute
        std::string signature = "4/4";
    };
    /** Where the music is at `nowMs`: the anchor carried forward, so nobody has to ask per beat. */
    void beatAt(const BeatAnchor &a, double nowMs, int &bar, int &beat);
}
}
