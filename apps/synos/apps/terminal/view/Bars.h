/* synos.terminal — Bars: the tabs above the screen and the row of keys that a touch keyboard lacks. */
#pragma once
#include "Widgets.h"
#include <map>

namespace arstro
{
namespace terminal
{
    /** One shell. It has a way to close it while it is the one that is open. */
    class Tab : public kit::Pressable
    {
    public:
        std::string title;
        bool open = false, leaving = false;
        std::function<void()> onClose;
        static constexpr double kClose = 40.0;

        void advance(double nowMs) override
        {
            if (open != mWas) { mWas = open; mOn.animateTo(open ? 1.0 : 0.0, kit::motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            mOn.update(nowMs);
            Pressable::advance(nowMs);
        }

    protected:
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            if (g.type == artboard::Gesture::Type::Click && open && local.x > width.value() - kClose) { if (onClose) onClose(); return true; }
            return Pressable::handleGesture(g, local);
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            using namespace kit;
            const double w = width.value(), h = height.value(), on = mOn.value();
            fillRounded(t, {0, 4.0, w, h - 8.0}, radius::chip(), mix(palette::whiteAlpha(0.04 + 0.06 * pressAmount()), palette::whiteAlpha(0.12), on));
            drawLabel(t, title, 14.0, h * 0.5, w - 28.0 - (kClose - 14.0) * on, type::label(), font::sansMedium(), mix(palette::secondaryForeground(), palette::white(), on));
            drawIcon(t, icons::kClose, {w - 27.0, h * 0.5 - 7.0, 14.0, 14.0}, withAlpha(palette::secondaryForeground(), on));
        }

    private:
        artboard::Property mOn{0.0};
        bool mWas = false;
    };

    /** A word that is a button: "Aa". */
    class WordButton : public kit::Pressable
    {
    public:
        std::string word;
    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            using namespace kit;
            fillRounded(t, localBounds(), radius::pill(), palette::whiteAlpha(0.10 * pressAmount()));
            drawLabel(t, word, 0, height.value() * 0.5, width.value(), type::body(), font::sansMedium(), palette::foreground(), Align::Center);
        }
    };

    class KeyRow : public artboard::Segment
    {
    public:
        /** A named key, or one letter. */
        std::function<void(const std::string &)> onKey;
        std::function<void(bool ctrl, bool alt)> onHold;
        bool ctrl = false, alt = false;

        static constexpr double kH = 48.0;

        struct Key { const char *word, *key; bool again; };
        /** The first ones are the ones that a narrow screen shows. */
        static const std::vector<Key> &all()
        {
            static const std::vector<Key> v{{"Esc", "escape", false}, {"Tab", "tab", false}, {"Ctrl", "ctrl", false}, {"Alt", "alt", false}, {"\xE2\x86\x90", "left", true}, {"\xE2\x86\x91", "up", true},
                                            {"\xE2\x86\x93", "down", true}, {"\xE2\x86\x92", "right", true}, {"|", "|", false}, {"/", "/", false}, {"-", "-", false}, {"~", "~", false},
                                            {"PgUp", "page-up", true}, {"PgDn", "page-down", true}, {"Home", "home", false}, {"End", "end", false}};
            return v;
        }
        size_t count() const { return std::clamp((size_t)(width.value() / 56.0), (size_t)4, all().size()); }
        artboard::Rect rect(size_t i) const { const double w = (width.value() - 8.0) / (double)count(); return {4.0 + w * (double)i + 2.0, 4.0, w - 4.0, kH - 8.0}; }

        void advance(double nowMs) override
        {
            mPress.resize(all().size());
            for (size_t i = 0; i < mPress.size(); ++i)
            {
                One &p = mPress[i];
                const std::string k = all()[i].key;
                const double goal = (int)i == mDown ? 1.0 : (k == "ctrl" && ctrl) || (k == "alt" && alt) ? 0.8 : 0.0;
                if (goal != p.goal) { p.goal = goal; p.at.animateTo(goal, goal > 0 ? kit::motion::press() : kit::motion::fade(), artboard::Easing::EaseOutCubic, nowMs); }
                p.at.update(nowMs);
            }
            // A held arrow walks on.
            if (mDown >= 0 && all()[(size_t)mDown].again)
            {
                if (mNext < 0) mNext = nowMs + 420.0;
                else if (nowMs >= mNext) { mNext = nowMs + 45.0; if (onKey) onKey(all()[(size_t)mDown].key); }
                kit::Momentum::keepDrawing(nowMs);
            }
            artboard::Segment::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            if (g.type == T::Down)
            {
                mDown = -1;
                for (size_t i = 0; i < count(); ++i) { const artboard::Rect r = rect(i); if (local.x >= r.x - 2.0 && local.x < r.x + r.w + 2.0) mDown = (int)i; }
                mNext = -1;
                if (mDown < 0) return true;
                const std::string k = all()[(size_t)mDown].key;
                if (k == "ctrl" || k == "alt") { (k == "ctrl" ? ctrl : alt) ^= true; if (onHold) onHold(ctrl, alt); }
                else if (onKey) onKey(k);
            }
            else if (g.type == T::Up || g.type == T::Drop || g.type == T::Click) mDown = -1;
            return true;
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            using namespace kit;
            for (size_t i = 0; i < count() && i < mPress.size(); ++i)
            {
                const artboard::Rect r = rect(i);
                const std::string k = all()[i].key;
                const bool holds = (k == "ctrl" && ctrl) || (k == "alt" && alt);
                const bool sign = k.size() == 1 || (unsigned char)all()[i].word[0] > 127;
                const double on = mPress[i].at.value();
                fillRounded(t, r, radius::chip(), mix(palette::whiteAlpha(0.06), holds ? palette::primary() : palette::whiteAlpha(0.22), on));
                drawLabel(t, all()[i].word, r.x, r.y + r.h * 0.5, r.w, sign ? type::body() : type::label(), sign ? font::monoMedium() : font::sansMedium(),
                          mix(palette::secondaryForeground(), palette::white(), on), Align::Center);
            }
        }

    private:
        struct One { artboard::Property at{0.0}; double goal = 0; };
        std::vector<One> mPress;
        int mDown = -1;
        double mNext = -1;
    };
}
}
