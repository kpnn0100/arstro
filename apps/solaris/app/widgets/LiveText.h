/*
 *  solaris_ui — LiveText: a line of text that CROSS-FADES when it changes, whoever changed it (arstro.rule.design §1),
 *  and the small chip the MIDI ports and the macros are made of (R-MIDI-4, R-CTRL-3).
 *  What it holds is words (Words.h) or data; `shown` turns it into the language drawn.
 */
#pragma once
#include "../Theme.h"
#include "../Words.h"
#include "../../../interstellar/app/widgets/TextFit.h"
#include <algorithm>
#include <string>

namespace arstro
{
namespace solaris_ui
{
    inline artboard::Color faded(artboard::Color c, double a) { c.a *= a; return c; }

    class LiveText
    {
    public:
        void set(const std::string &s) { mWant = s; }
        const std::string &text() const { return mWant; }
        double amount() const { return mFade.value(); } // LIVE: how far the new text has come (1 = settled)
        void advance(double nowMs)
        {
            if (!mPlaced) { mNow = mWant; mPlaced = true; }
            else if (mWant != mNow)
            {
                mOld = mNow;
                mNow = mWant;
                mFade.set(0.0);
                mFade.animateTo(1.0, motion::kCrossFadeMs, artboard::Easing::EaseOutCubic, nowMs);
            }
            mFade.update(nowMs);
        }
        /** Drawn at (x, baseline of centre cy) in `room`; `align` 0 left, 0.5 centred. */
        void draw(artboard::IRenderTarget &t, double x, double cy, double room, double px, const char *family, artboard::Color c, double align = 0.0) const
        {
            namespace textfit = interstellar_v1::textfit;
            auto one = [&](const std::string &s, double a) {
                if (a <= 0.001 || s.empty() || room <= 4.0) return;
                const std::string fit = textfit::ellipsize(t, ::arstro::solaris_ui::shown(s), room, px, family);
                t.setFill(faded(c, a));
                t.drawText(fit, x + (room - t.measureText(fit, px, family)) * align, textfit::baseline(cy, px), px, family);
            };
            one(mOld, mFade.value() < 1.0 ? 1.0 - mFade.value() : 0.0);
            one(mNow, mFade.value());
        }

    private:
        std::string mWant, mNow, mOld;
        artboard::AnimatedProperty mFade{1.0};
        bool mPlaced = false;
    };

    /** A value on its way: set the first time, eased after. */
    struct LiveAmount
    {
        artboard::AnimatedProperty p{0.0};
        double last = 0.0;
        bool placed = false;
        void to(double want, double ms, double nowMs)
        {
            if (!placed || (ms <= 0.0 && want != last)) { p.set(want); placed = true; } // under the hand: no tween
            else if (want != last) p.animateTo(want, ms, artboard::Easing::EaseOutCubic, nowMs);
            last = want;
            p.update(nowMs);
        }
        double value() const { return p.value(); }
    };

    /** A chip: its field, brighter under the pointer, in `lit` (0…1) of the accent or of `litColour`. */
    inline void drawChipField(artboard::IRenderTarget &t, const artboard::Rect &r, double hover, double lit, double a, const artboard::Color &litColour)
    {
        using namespace artboard;
        drawRoundedRect(t, r, radius::control(),
                        Paint::filledStroked(faded(lerpColor(palette::input(), litColour, 0.85 * lit), a),
                                             faded(lerpColor(palette::border(), litColour, std::max(lit, 0.6 * hover)), a), 1.0));
    }
    inline artboard::Color chipInk(double hover, double lit)
    {
        return artboard::lerpColor(artboard::lerpColor(palette::secondaryForeground(), palette::foreground(), hover), palette::white(), lit);
    }
}
}
