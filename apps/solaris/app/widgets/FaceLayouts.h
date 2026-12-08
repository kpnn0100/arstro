/*
 *  solaris_ui — FaceLayouts: an instrument's DESIGNED layout (R-UI-22).
 *
 *  A face is generated from the registry — every parameter a control, every group a module — and flows into
 *  whatever width it is given. An instrument that is a product of its own (Pulsar) is DESIGNED instead: its first
 *  page is a fixed composition that reads the same in every window. This file is that design and nothing else: for
 *  a type, a width, and per page the rectangle of each module (in the design's own coordinates, before any
 *  centring) with how many knobs it sets in a row. A module naming several groups is a STACK: one rectangle, a tab
 *  per group. What is inside a module is still generated; a page with no entry here still flows, at the design's
 *  width. A parameter the registry adds to a designed module appears in it with no change here.
 */
#pragma once
#include "AnalogFace.h"
#include <string>

namespace arstro
{
namespace solaris_ui
{
    /** The design for `type` into `face` (its `designWidth` and `fixed` pages); nothing for a type with none. */
    inline void applyFaceLayout(const std::string &type, AnalogFace &face)
    {
        if (type != "pulsar") return;
        // 1170 wide: 32.5 either side (a rail and the padding), 1105 of modules, 6.5 between them.
        face.designWidth = 1170.0;
        const double top = AnalogFace::kPad + AnalogFace::kBrandH, row1 = 306.0, row2 = 186.0, y2 = top + row1 + AnalogFace::kGap;
        AnalogFace::FixedPage main;
        main.page = "Main";
        main.modules = {
            // the sources, left to right as the signal is built, then the filter they pass through
            {{"sub"}, 32.5, top, 124.0, row1, 2},
            // (R-UI-35: each oscillator is a wavetable — the layer's module is gone and its width is theirs)
            {{"osc1"}, 163.0, top, 386.25, row1, 6},
            {{"osc2"}, 555.75, top, 386.25, row1, 6},
            {{"filter"}, 948.5, top, 189.0, row1, 3},
            // what shapes and moves them: the amp's own envelope; the three envelopes and three LFOs that are dragged
            // onto a knob, a tab each; the macros; how the keys behave
            {{"amp"}, 32.5, y2, 230.0, row2, 4},
            {{"env1", "env2", "env3"}, 269.0, y2, 240.0, row2, 4},
            // (R-UI-26: the row is short — the LFO's knob beside its screen, its two selectors in one row under it)
            {{"lfo1", "lfo2", "lfo3"}, 515.5, y2, 250.0, row2, 1, true},
            {{"macro"}, 772.0, y2, 180.0, row2, 2},
            {{"voice"}, 958.5, y2, 179.0, row2, 3},
        };
        face.fixed = {main};
    }
}
}
