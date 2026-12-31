/*
 *  synos.terminal — TerminalView: a Screen, drawn, with a finger and the keyboard on it (R-TERM-3..5).
 *
 *  It is a text field to the SDK, of the kind `terminal`: a tap takes the focus and raises the keyboard, and
 *  what is typed comes as text and as named keys. It holds no text; the program at the other end does.
 */
#pragma once
#include "TextField.h"
#include "model/Keys.h"
#include "model/Screen.h"

namespace arstro
{
namespace terminal
{
    class TerminalView : public kit::TextField
    {
    public:
        Screen *screen = nullptr;
        double size = 13.0;          // of the letters, dp
        double pixel = 1.0;          // pixels per dp: the grid stands on whole pixels
        std::function<void(const std::string &)> onBytes;
        std::function<void()> onTouched;
        Held held;                   // Ctrl and Alt of the key row, for the next key only
        std::function<void()> onHeldUsed;

        TerminalView() { setKind(Kind::Terminal); clearButton = false; }

        double cellW() const { return mCellW > 0 && mCellFor == size ? mCellW : size * 0.6; }
        double cellH() const { return std::max(1.0, std::round(size * 1.32 * pixel)) / pixel; }
        int colsIn(double w) const { return std::max(20, (int)((w - 2 * kPad) / cellW())); }
        int rowsIn(double h) const { return std::max(4, (int)((h - 2 * kPad) / cellH())); }

        double scrolled() const { return mOffset; }
        /** Another shell is shown. */
        void fresh() { mOffset = 0; mGlide = false; mMomentum.stop(); mSeen = screen ? screen->scrolledUp() : 0; }

        void type(const std::string &utf8) override
        {
            if (held.ctrl || held.alt)
            {
                send(bytesFor(utf8, held, false));
                used();
            }
            else send(utf8);
        }
        void key(const std::string &name) override
        {
            Held h = held;
            const std::string k = takeHeld(name, h);
            send(bytesFor(k, h, screen && screen->cursorKeys()));
            used();
        }

        void advance(double nowMs) override
        {
            const double dt = mLast < 0 ? 0.0 : std::min(0.05, (nowMs - mLast) / 1000.0);
            mLast = nowMs;
            if (screen)
            {
                // Who reads old lines stays at them while new ones come in below.
                const long up = screen->scrolledUp();
                if (mOffset > 0.5 && up > mSeen && !mGlide) mOffset += (double)(up - mSeen) * shownH();
                mSeen = up;
                if (!mHeldDown)
                {
                    if (mGlide) { mOffset += (0.0 - mOffset) * (1.0 - std::exp(-18.0 * dt)); if (mOffset < 0.5) { mOffset = 0; mGlide = false; } }
                    else if (wheels()) roll(mMomentum.step(dt));
                    else mOffset += mMomentum.step(dt);
                }
                const double most = (double)screen->kept().size() * shownH();
                if (screen->alternate()) mOffset = 0;
                if (mOffset <= 0.0 || mOffset >= most) { mOffset = std::clamp(mOffset, 0.0, most); if (!wheels()) mMomentum.stop(); }
                if (!mHeldDown && (mGlide || mMomentum.moving())) kit::Momentum::keepDrawing(nowMs);
            }
            artboard::Segment::advance(nowMs);
        }

    protected:
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            if (!enabled) return false;
            switch (g.type)
            {
            case T::Down: mMomentum.stop(); mGlide = false; mDragging = false; return true;
            case T::DragStart: mDragging = mHeldDown = true; mY = g.start.y; [[fallthrough]];
            case T::Drag:
                if (!mDragging || !screen) return true;
                if (wheels()) roll(g.pos.y - mY);
                else mOffset = std::clamp(mOffset + g.pos.y - mY, 0.0, (double)screen->kept().size() * shownH());
                mY = g.pos.y;
                return true;
            case T::Fling: mMomentum.fling(g.velocity.y); return true;
            case T::Up:
            case T::Drop: mHeldDown = mDragging = false; return true;
            case T::Click:
            case T::DoubleClick:
                if (onTouched) onTouched();
                if (screen && screen->mouse() && focused()) click(local);
                focus();
                return true;
            default: return false;
            }
        }

        void onPaint(artboard::IRenderTarget &t) const override
        {
            using namespace kit;
            if (mCellFor != size)
            {
                mCellW = t.measureText(std::string(64, 'M'), size, font::mono()) / 64.0;
                mCellFor = size;
            }
            if (!screen) return;
            const double k = shrink(), fs = size * k, cw = cellW() * k, ch = shownH(), W = width.value(), H = height.value();
            t.save();
            t.clipRect(0, 0, W, H);
            // The last line that says something stands above the keyboard, whatever the screen's height.
            const double top = kPad - lift() + mOffset;
            const long kept = (long)screen->kept().size();
            const long from = std::max(mOffset > 0.0 ? -kept : 0L, (long)std::floor(-top / ch)), to = std::min((long)screen->rows() - 1, (long)std::ceil((H - top) / ch));
            for (long r = from; r <= to; ++r)
            {
                const Line &l = r < 0 ? screen->kept()[(size_t)(kept + r)] : screen->line((int)r);
                paintLine(t, l, snap(top + (double)r * ch), cw, ch, fs);
            }
            if (screen->cursorShown())
            {
                const artboard::Rect c{kPad + screen->cursorX() * cw, snap(top + screen->cursorY() * ch), cw, ch};
                if (focused())
                {
                    fillRounded(t, c, 2.0, palette::primary());
                    const Cell &under = screen->line(screen->cursorY())[(size_t)screen->cursorX()];
                    if (under.cp > ' ') letter(t, under, c.x, c.y, cw, fs, palette::white());
                }
                else
                {
                    roundedRectPath(t, {c.x + 0.5, c.y + 0.5, c.w - 1.0, c.h - 1.0}, 2.0);
                    t.setStroke(palette::whiteAlpha(0.5), 1.0);
                    t.strokePath();
                }
            }
            t.restore();
            const double most = (double)kept * ch;
            if (mOffset > 0.0 && most > 0.0)
            {
                const double bar = std::max(32.0, H * H / (H + most));
                fillRounded(t, {W - 5.0, 4.0 + (H - 8.0 - bar) * (1.0 - mOffset / most), 3.0, bar}, radius::pill(), palette::whiteAlpha(0.25));
            }
        }

    private:
        static constexpr double kPad = 8.0;

        double snap(double v) const { return std::round(v * pixel) / pixel; }
        /** Somebody else made it wider than this screen: smaller letters, so whole lines are seen. */
        double shrink() const { return screen ? std::min(1.0, std::max(0.4, (width.value() - 2 * kPad) / (screen->cols() * cellW()))) : 1.0; }
        double shownH() const { const double k = shrink(); return k >= 1.0 ? cellH() : std::max(1.0, std::round(cellH() * k * pixel)) / pixel; }
        double lift() const
        {
            int last = screen->rows() - 1;
            if (!screen->alternate())
                while (last > screen->cursorY() && std::all_of(screen->line(last).begin(), screen->line(last).end(), [](const Cell &c) { return c.cp <= ' ' && !c.bg; })) --last;
            return std::max(0.0, (last + 1) * shownH() + 2 * kPad - height.value());
        }

        void send(const std::string &bytes)
        {
            if (bytes.empty() || !onBytes) return;
            onBytes(bytes);
            mMomentum.stop();
            if (mOffset > 0.0) mGlide = true;  // back to where the letters appear
        }
        void used()
        {
            if (!held.ctrl && !held.alt) return;
            held = Held{};
            if (onHeldUsed) onHeldUsed();
        }

        // ── a finger for a program that scrolls by itself ────────────────────────────────────
        bool wheels() const { return screen && (screen->alternate() || screen->mouse()); }
        void roll(double dy)
        {
            mRolled += dy;
            const double step = shownH() * (screen->mouse() ? 3.0 : 1.0);  // one turn of a wheel is three lines
            std::string out;
            while (std::fabs(mRolled) >= step)
            {
                const bool up = mRolled > 0;
                mRolled += up ? -step : step;
                if (!screen->mouse()) out += bytesFor(up ? "up" : "down", {}, screen->cursorKeys());
                else if (screen->mouseSgr()) out += std::string("\x1b[<") + (up ? "64" : "65") + ";" + std::to_string(screen->cols() / 2) + ";" + std::to_string(screen->rows() / 2) + "M";
                else break;
            }
            if (!out.empty() && onBytes) onBytes(out);
        }
        void click(const artboard::Point &p)
        {
            if (!screen->mouseSgr() || !onBytes) return;
            const int x = (int)((p.x - kPad) / (cellW() * shrink())), y = (int)((p.y - kPad + lift()) / shownH());
            if (x < 0 || y < 0 || x >= screen->cols() || y >= screen->rows()) return;
            const std::string at = ";" + std::to_string(x + 1) + ";" + std::to_string(y + 1);
            onBytes("\x1b[<0" + at + "M\x1b[<0" + at + "m");
        }

        // ── colours ──────────────────────────────────────────────────────────────────────────
        static artboard::Color colour(Ink i, const artboard::Color &otherwise)
        {
            using artboard::Color;
            if (!i) return otherwise;
            if (i >> 24 == 2) return Color::hex(i & 0xFFFFFF);
            static const uint32_t base[16] = {0x24262C, 0xE5534B, 0x57AB5A, 0xD9A343, 0x5B8DEF, 0xB083F0, 0x39B5C4, 0xC9CCD3, 0x6B7080, 0xF47067, 0x7CC97F, 0xF0C060, 0x82AAFF, 0xCBA6F7, 0x5FD3E0, 0xF2F3F5};
            const int n = (int)(i & 255);
            if (n < 16) return Color::hex(base[n]);
            if (n >= 232) { const uint32_t g = (uint32_t)(8 + 10 * (n - 232)); return Color::hex(g << 16 | g << 8 | g); }
            const auto part = [](int v) { return (uint32_t)(v ? 55 + 40 * v : 0); };
            return Color::hex(part((n - 16) / 36) << 16 | part((n - 16) / 6 % 6) << 8 | part((n - 16) % 6));
        }
        static bool sameLook(const Cell &a, const Cell &b) { return a.fg == b.fg && a.bg == b.bg && ((a.look ^ b.look) & ~(Wide | WideTail)) == 0; }
        /** Letters the kit's fixed-width face has. The others are drawn one by one in the system's. */
        static bool inFace(uint32_t c)
        {
            return c < 0x250 || (c >= 0x370 && c < 0x530) || (c >= 0x1E00 && c < 0x2000) || (c >= 0x2010 && c < 0x2060) || (c >= 0x20A0 && c < 0x20C0) || (c >= 0x2190 && c < 0x219A) || (c >= 0x2200 && c < 0x2266) ||
                   (c >= 0x2500 && c < 0x25A0) || c == 0x25A0 || c == 0x25B2 || c == 0x25B6 || c == 0x25BC || c == 0x25C0 || c == 0x25C6 || c == 0x25CB || c == 0x25CF || c == 0x2713 || (c >= 0xE0A0 && c < 0xE0B4);
        }

        static void utf8(uint32_t c, std::string &s) { arstro::text::encode(c, s); }
        void letter(artboard::IRenderTarget &t, const Cell &c, double x, double y, double, double fs, const artboard::Color &ink) const
        {
            std::string s;
            utf8(c.cp, s);
            if (c.mark) utf8(c.mark, s);
            t.setFill(ink);
            t.drawText(s, x, y + 1.02 * fs, fs, inFace(c.cp) ? (c.look & Bold ? kit::font::monoMedium() : kit::font::mono()) : "monospace", 0.0);
        }
        /** The blocks of U+2580 to U+259F are areas, not letters: drawn as such they meet without a seam. */
        static bool block(artboard::IRenderTarget &t, uint32_t c, double x, double y, double w, double h, const artboard::Color &ink)
        {
            using kit::fillRounded;
            if (c < 0x2580 || c > 0x259F) return false;
            if (c == 0x2580) fillRounded(t, {x, y, w, h * 0.5}, 0, ink);
            else if (c <= 0x2588) { const double k = h * (c - 0x2580) / 8.0; fillRounded(t, {x, y + h - k, w, k}, 0, ink); }
            else if (c <= 0x258F) fillRounded(t, {x, y, w * (0x2590 - c) / 8.0, h}, 0, ink);
            else if (c == 0x2590) fillRounded(t, {x + w * 0.5, y, w * 0.5, h}, 0, ink);
            else if (c <= 0x2593) fillRounded(t, {x, y, w, h}, 0, kit::withAlpha(ink, ink.a * 0.25 * (c - 0x2590)));
            else if (c == 0x2594) fillRounded(t, {x, y, w, h / 8.0}, 0, ink);
            else if (c == 0x2595) fillRounded(t, {x + w * 7.0 / 8.0, y, w / 8.0, h}, 0, ink);
            else
            {
                static const int quarters[] = {4, 8, 1, 13, 9, 7, 11, 2, 6, 14};  // 1 upper left, 2 upper right, 4 lower left, 8 lower right
                const int q = quarters[c - 0x2596];
                for (int i = 0; i < 4; ++i) if (q >> i & 1) fillRounded(t, {x + (i & 1) * w * 0.5, y + (i >> 1) * h * 0.5, w * 0.5, h * 0.5}, 0, ink);
            }
            return true;
        }

        void paintLine(artboard::IRenderTarget &t, const Line &l, double y, double cw, double ch, double fs) const
        {
            using namespace kit;
            const artboard::Color paper = surface::appBackground(), words = palette::foreground();
            const size_t n = std::min(l.size(), (size_t)screen->cols());
            for (size_t i = 0; i < n;)
            {
                size_t e = i + 1;
                while (e < n && sameLook(l[i], l[e])) ++e;
                const Cell &c = l[i];
                artboard::Color ink = colour(c.fg, words), back = colour(c.bg, paper);
                if (c.look & Inverse) std::swap(ink, back);
                if (c.bg || c.look & Inverse)
                {
                    const double x0 = snap(kPad + (double)i * cw), x1 = snap(kPad + (double)e * cw);
                    fillRounded(t, {x0, y, x1 - x0, ch}, 0.0, back);
                }
                if (c.look & Faint) ink = mix(back, ink, 0.6);
                if (!(c.look & Hidden))
                {
                    std::string run;
                    size_t start = i;
                    const auto flush = [&](size_t at) {
                        if (run.find_first_not_of(' ') != std::string::npos)
                        {
                            t.setFill(ink);
                            t.drawText(run, kPad + (double)start * cw, y + 1.02 * fs, fs, c.look & Bold ? font::monoMedium() : font::mono(), 0.0);
                        }
                        run.clear();
                        start = at;
                    };
                    for (size_t x = i; x < e; ++x)
                    {
                        const Cell &one = l[x];
                        if (one.look & WideTail) { flush(x + 1); continue; }
                        const double px = kPad + (double)x * cw;
                        if (block(t, one.cp, snap(px), y, snap(px + cw) - snap(px), ch, ink)) { flush(x + 1); continue; }
                        if (one.cp && (one.mark || one.look & Wide || !inFace(one.cp))) { flush(x + 1); letter(t, one, px, y, cw, fs, ink); start = x + 1; continue; }
                        utf8(one.cp ? one.cp : ' ', run);
                    }
                    flush(e);
                    if (c.look & Underline) fillRounded(t, {kPad + (double)i * cw, y + ch - 2.0, (double)(e - i) * cw, 1.0}, 0, ink);
                    if (c.look & Strike) fillRounded(t, {kPad + (double)i * cw, y + ch * 0.52, (double)(e - i) * cw, 1.0}, 0, ink);
                }
                i = e;
            }
        }

        kit::Momentum mMomentum;
        double mOffset = 0, mY = 0, mRolled = 0, mLast = -1;
        long mSeen = 0;
        bool mDragging = false, mHeldDown = false, mGlide = false;
        mutable double mCellW = 0, mCellFor = 0;
    };
}
}
