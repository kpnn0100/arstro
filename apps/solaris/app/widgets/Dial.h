/*
 *  solaris_ui — Dial: the 270° arc a macro knob is drawn with, for the Macro Knobs window and the Live screen (R-CTRL-4).
 */
#pragma once
#include "../Theme.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace solaris_ui
{
namespace dial
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kArc0 = 0.75 * kPi, kArcSpan = 1.5 * kPi; // from seven o'clock round to five

    inline void arc(artboard::IRenderTarget &t, double cx, double cy, double r, double from, double to, const artboard::Color &c, double w)
    {
        if (std::fabs(to - from) < 1e-4) return;
        const int n = std::max(2, (int)std::ceil(std::fabs(to - from) / (kPi / 48.0)));
        t.setStroke(c, w);
        t.beginPath();
        for (int k = 0; k <= n; ++k)
        {
            const double a = from + (to - from) * k / n;
            if (k == 0) t.moveTo(cx + r * std::cos(a), cy + r * std::sin(a));
            else t.lineTo(cx + r * std::cos(a), cy + r * std::sin(a));
        }
        t.strokePath();
    }
}
}
}
