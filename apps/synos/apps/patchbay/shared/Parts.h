/*
 *  Shared by Patchbay and Monitor — the few pieces the kit does not have: a text that cross-fades when
 *  it changes, tabs with a travelling underline, and the calm words of a page with nothing to show.
 *
 *  They live here because these two apps are the only users today; a third one moves them to
 *  kit/Widgets.h unchanged. They keep the kit's rules: a setter records intent and `advance` starts the
 *  tween, nothing is stretched, a setter never fires its own callback, no target is under 48 dp.
 */
#pragma once
#include "Widgets.h"
#include <array>
#include <vector>

namespace arstro
{
namespace parts
{
    using namespace arstro::kit;

    /*
     *  Text that is too wide, shortened by whole characters. The kit's own `ellipsize` takes the last byte
     *  and stops in the middle of a two-byte character ("85 °C", "é"): that is no longer UTF-8, cairo gives
     *  up on it and everything drawn after it in the frame is lost. These two are used instead of
     *  `drawLabel` and `wrapText` until the kit is right.
     */
    inline std::string fitted(artboard::IRenderTarget &t, const std::string &s, double w, double size, const char *family, double tracking = 0.0)
    {
        if (t.measureText(s, size, family, tracking) <= w) return s;
        size_t end = s.size();
        while (end > 0)
        {
            do --end;
            while (end > 0 && ((unsigned char)s[end] & 0xC0) == 0x80);   // back to the character's first byte
            const std::string cut = s.substr(0, end) + "\xE2\x80\xA6";
            if (t.measureText(cut, size, family, tracking) <= w) return cut;
        }
        return "";
    }
    inline void words(artboard::IRenderTarget &t, const std::string &s, double x, double cy, double w, double size, const char *family,
                      const artboard::Color &c, Align align = Align::Left, double tracking = 0.0)
    {
        if (c.a > 0.0 && w > 0.0) drawLabel(t, fitted(t, s, w, size, family, tracking), x, cy, w, size, family, c, align, tracking);
    }
    inline std::vector<std::string> wrapped(artboard::IRenderTarget &t, const std::string &s, double w, double size, const char *family, size_t most)
    {
        std::vector<std::string> lines;
        std::string line;
        for (size_t i = 0; i < s.size();)
        {
            const size_t e = std::min(s.find(' ', i), s.size());
            const std::string word = s.substr(i, e - i), joined = line.empty() ? word : line + " " + word;
            if (!line.empty() && t.measureText(joined, size, family) > w)
            {
                if (lines.size() + 1 == most)
                {
                    lines.push_back(fitted(t, line + " " + s.substr(i), w, size, family));
                    return lines;
                }
                lines.push_back(fitted(t, line, w, size, family));
                line = word;
            }
            else line = joined;
            i = e + 1;
        }
        if (!line.empty()) lines.push_back(fitted(t, line, w, size, family));
        return lines;
    }

    /** One value in words: a new one dissolves in over the old one. */
    class FadeText
    {
    public:
        void set(const std::string &s) { mWanted = s; }
        const std::string &text() const { return mWanted; }
        void advance(double nowMs)
        {
            mMix.update(nowMs);
            if (mWanted == mNew || mMix.isAnimating()) return;   // a change in mid-fade waits for its end
            mOld = mNew;
            mNew = mWanted;
            mMix.set(0.0);
            if (mPlaced) mMix.animateTo(1.0, motion::dissolve(), artboard::Easing::Linear, nowMs);
            else mMix.set(1.0);                                   // the first text arrives with its page
            mPlaced = true;
        }
        /** Draw both texts with `draw(text, alpha)`. */
        template <class F> void paint(F &&draw) const
        {
            const double k = mMix.value();
            if (k < 1.0 && !mOld.empty()) draw(mOld, 1.0 - k);
            if (!mNew.empty()) draw(mNew, k);
        }
        void label(artboard::IRenderTarget &t, double x, double cy, double w, double size, const char *family, const artboard::Color &c,
                   Align align = Align::Left) const
        {
            paint([&](const std::string &s, double a) { words(t, s, x, cy, w, size, family, withAlpha(c, a), align); });
        }

    private:
        std::string mWanted, mNew, mOld;
        artboard::Property mMix{1.0};
        bool mPlaced = false;
    };

    /** Names on a row; the accent underline travels to the chosen one. */
    class Tabs : public artboard::Segment
    {
    public:
        explicit Tabs(std::vector<std::string> labels) : mLabels(std::move(labels)), mW(mLabels.size(), 64.0) {}
        std::function<void(int)> onSelect;

        void select(int i) { mWanted = i; }
        double position() const { return mPos.value(); }

        void advance(double nowMs) override
        {
            if (mWanted != mApplied)
            {
                mApplied = mWanted;
                mPos.animateTo(mWanted, motion::move(), artboard::Easing::EaseInOutCubic, nowMs);
            }
            mPos.update(nowMs);
            artboard::Segment::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            if (g.type == T::Down || g.type == T::Up || g.type == T::Drop) return true;
            if (g.type != T::Click && g.type != T::DoubleClick) return false;
            double x = 0.0;
            for (size_t i = 0; i < mLabels.size(); ++i)
            {
                if (local.x >= x && local.x < x + mW[i] && (int)i != mWanted)
                {
                    mWanted = (int)i;
                    if (onSelect) onSelect((int)i);
                    break;
                }
                x += mW[i];
            }
            return true;
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            // Text can only be measured while drawing; a finger cannot land before the first drawing.
            double x = 0.0, h = height.value(), left = 0.0, w = 0.0;
            for (size_t i = 0; i < mLabels.size(); ++i)
            {
                const double text = t.measureText(mLabels[i], type::body(), font::sansMedium());
                mW[i] = std::max(metric::touchTarget(), text + 2.0 * space::pad());
                const double near = std::clamp(1.0 - std::fabs(mPos.value() - (double)i), 0.0, 1.0);
                words(t, mLabels[i], x, h * 0.5, mW[i], type::body(), font::sansMedium(), mix(palette::secondaryForeground(), palette::white(), near), Align::Center);
                left += near * (x + (mW[i] - text) * 0.5);
                w += near * text;
                x += mW[i];
            }
            fillRounded(t, {left, h - 6.0, w, 2.0}, 1.0, palette::primary());
        }

    private:
        std::vector<std::string> mLabels;
        mutable std::vector<double> mW;
        artboard::Property mPos{0.0};
        int mWanted = 0, mApplied = 0;
    };

    /** A page with nothing to show says why, in the middle, quietly. */
    class Message : public artboard::Segment
    {
    public:
        Message() { inputTransparent = true; }
        void set(const std::string &title, const std::string &text) { mTitle.set(title); mText.set(text); }
        void advance(double nowMs) override
        {
            mTitle.advance(nowMs);
            mText.advance(nowMs);
            artboard::Segment::advance(nowMs);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = std::min(width.value() - 2.0 * space::margin(), 440.0), x = (width.value() - w) * 0.5, cy = height.value() * 0.45;
            mTitle.label(t, x, cy - 16.0, w, type::title(), font::sansMedium(), palette::foreground(), Align::Center);
            mText.paint([&](const std::string &s, double a) {
                double y = cy + 14.0;
                for (const std::string &l : wrapped(t, s, w, type::label(), font::sans(), 4))
                {
                    words(t, l, x, y, w, type::label(), font::sans(), withAlpha(palette::secondaryForeground(), a), Align::Center);
                    y += 20.0;
                }
            });
        }

    private:
        FadeText mTitle, mText;
    };
}
}
