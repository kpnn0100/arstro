#include "KeyboardView.h"
#include <cmath>

namespace arstro
{
namespace shell
{
    using namespace kit;
    using artboard::Color;
    using artboard::Rect;

    static bool same(const Rect &a, const Rect &b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }
    static bool same(const Color &a, const Color &b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }

    // ── the letter over the finger ───────────────────────────────────────────────────────────

    void KeyBubble::onPaint(artboard::IRenderTarget &t) const
    {
        const Rect b = localBounds();
        fillRounded(t, b, radius::chip(), surface::keyPressed());
        drawLabel(t, text, 0, b.h * 0.5, b.w, text.size() > 3 ? type::card() : 26.0, font::sans(), palette::foreground(), Align::Center);
    }

    // ── a held key's other letters ───────────────────────────────────────────────────────────

    void KeyOthersView::sync(const KeyboardModel &m, double nowMs)
    {
        const KeyPopup &p = m.popup;
        const bool open = mIn >= 0.0 && mOut < 0.0;
        if (!p.open)
        {
            if (open) mOut = nowMs;
            return;
        }
        if (!open)
        {
            mIn = nowMs;
            mOut = -1.0;
            mRows = p.rows;
            if (m.shift != KeyShift::Off && m.layer == KeyLayer::Letters)
                for (auto &row : mRows)
                    for (std::string &s : row) s = keyb::upper(s);
            x.set(p.x);
            y.set(p.y);
            width.set(p.w);
            height.set(p.h);
            mX.reset(p.cellX(p.col) - p.x);
            mY.reset(p.cellY(p.row) - p.y);
            mBusy.touch(nowMs, 50.0);
        }
        mPopup = p;
        mX.setTarget(p.cellX(p.col) - p.x);
        mY.setTarget(p.cellY(p.row) - p.y);
    }

    void KeyOthersView::advance(double nowMs)
    {
        const double dt = mLast < 0 ? 0.0 : std::min(0.05, (nowMs - mLast) / 1000.0);
        mLast = nowMs;
        if (mX.isMoving(0.1) || mY.isMoving(0.1)) mBusy.touch(nowMs, 50.0);
        mX.advance(dt, 40.0);
        mY.advance(dt, 40.0);
    }

    void KeyOthersView::onPaint(artboard::IRenderTarget &t) const
    {
        const Rect b = localBounds();
        fillRounded(t, b, radius::key() + keyb::kCellPad, palette::whiteAlpha(0.16));
        fillRounded(t, {1, 1, b.w - 2, b.h - 2}, radius::key() + keyb::kCellPad - 1, surface::toast());
        fillRounded(t, {mX.value(), mY.value(), keyb::kCell, keyb::kCell}, radius::key(), palette::primary());
        for (size_t r = 0; r < mRows.size(); ++r)
            for (size_t c = 0; c < mRows[r].size(); ++c)
                drawLabel(t, mRows[r][c], mPopup.cellX((int)c) - mPopup.x, mPopup.cellY((int)r) - mPopup.y + keyb::kCell * 0.5, keyb::kCell, 22.0,
                          font::sans(), palette::foreground(), Align::Center);
    }

    // ── the sheet ────────────────────────────────────────────────────────────────────────────

    bool KeyboardView::Item::operator==(const Item &o) const
    {
        return same(at, o.at) && text == o.text && icon == o.icon && same(color, o.color);
    }

    void KeyboardView::build(const KeyboardModel &m, std::vector<Item> &plates, std::vector<Item> &words) const
    {
        for (const Key &k : m.keys)
        {
            Item plate, word;
            plate.at = word.at = {k.x, k.y, k.w, k.h};
            plate.color = surface::key();
            word.color = k.role == KeyRole::Char ? palette::foreground() : palette::secondaryForeground();
            if (k.role == KeyRole::Shift && m.shift != KeyShift::Off)
            {
                plate.color = m.shift == KeyShift::Locked ? palette::primary() : surface::keyPressed();
                word.color = palette::white();
            }
            if (k.role == KeyRole::Enter) { plate.color = palette::primary(); word.color = palette::white(); }
            word.icon = k.role == KeyRole::Hide;
            word.letter = k.role == KeyRole::Char;
            word.text = word.icon ? "hide" : m.label(k);
            plates.push_back(plate);
            words.push_back(word);
        }
    }

    void KeyboardView::merge(std::vector<Item> &have, std::vector<Item> want, bool atOnce)
    {
        if (atOnce) have.clear();
        for (Item &h : have) h.wanted = false;
        for (Item &w : want)
        {
            const auto it = std::find(have.begin(), have.end(), w);
            if (it != have.end()) { it->wanted = true; continue; }
            w.alpha = atOnce ? 1.0 : 0.0;
            have.push_back(w);
        }
    }

    void KeyboardView::bubble(const KeyboardModel &m, double screenH, double nowMs)
    {
        const bool wanted = m.pressed >= 0 && !m.popup.open && m.keys[m.pressed].role == KeyRole::Char;
        if (wanted && m.pressed == mPressed && m.presses == mCount) return;
        // The one before leaves; a very quick tap still shows its letter long enough to be read.
        for (auto &b : mBubbles)
            if (b->in >= 0.0 && b->out < 0.0) b->out = std::max(nowMs, b->in + pose::kBubbleStay);
        if (!wanted) return;
        KeyBubble *use = nullptr;
        for (auto &b : mBubbles)
            if (b->in < 0.0 || (b->out >= 0.0 && nowMs - b->out >= pose::kFade)) { use = b.get(); break; }
        if (!use)
        {
            if (mBubbles.size() >= 8) return;
            mBubbles.push_back(std::make_unique<KeyBubble>());
            use = mBubbles.back().get();
        }
        const Key &k = m.keys[m.pressed];
        const double w = std::min(std::max(k.w, KeyBubble::kMinWidth), 84.0);
        use->text = m.label(k);
        use->width.set(w);
        use->height.set(KeyBubble::kHeight);
        use->x.set(std::clamp(k.x + (k.w - w) * 0.5, 4.0, std::max(4.0, width.value() - w - 4.0)));
        use->y.set(screenH - m.height + k.y - KeyBubble::kHeight - 8.0);
        use->in = nowMs;
        use->out = -1.0;
        use->stale = true;
    }

    void KeyboardView::sync(const KeyboardModel &m, double screenW, double nowMs)
    {
        const bool seen = pose(nowMs).alpha > 0.0;
        if (m.up() != mUp)
        {
            mFrom = pose(nowMs);
            mAt = nowMs;
            mUp = m.up();
        }
        const bool resized = width.value() != screenW || height.value() != m.height;
        width.set(screenW);
        height.set(m.height);
        std::vector<Item> plates, words;
        build(m, plates, words);
        const auto differs = [](const std::vector<Item> &have, const std::vector<Item> &want) {
            size_t n = 0;
            for (const Item &h : have) n += h.wanted;
            if (n != want.size()) return true;
            for (const Item &w : want)
            {
                const auto it = std::find(have.begin(), have.end(), w);
                if (it == have.end() || !it->wanted) return true;
            }
            return false;
        };
        if (resized || differs(mPlates, plates) || differs(mWords, words))
        {
            merge(mPlates, plates, !seen || resized);
            merge(mWords, words, !seen || resized);
            mBusy.touch(nowMs, motion::dissolve() + 50.0);
        }
        bubble(m, y.value() + m.height, nowMs);
        mOthers.sync(m, nowMs);
        if (m.pressed != mPressed || m.presses != mCount)
        {
            for (Press &p : mPresses)
                if (p.down)
                {
                    p.down = false;
                    p.amount.animateTo(0.0, motion::fade(), artboard::Easing::EaseOutCubic, nowMs);
                }
            if (m.pressed >= 0)
            {
                const Key &k = m.keys[m.pressed];
                const Rect at{k.x, k.y, k.w, k.h};
                auto it = std::find_if(mPresses.begin(), mPresses.end(), [&](const Press &p) { return same(p.at, at); });
                if (it == mPresses.end()) it = mPresses.insert(mPresses.end(), Press{at});
                it->down = true;
                it->amount.animateTo(1.0, motion::press(), artboard::Easing::EaseOutCubic, nowMs);
            }
            mPressed = m.pressed;
            mCount = m.presses;
            mBusy.touch(nowMs, motion::fade() + 50.0);
        }
    }

    void KeyboardView::advance(double nowMs)
    {
        const double step = mLast < 0 ? 0.0 : std::min(50.0, nowMs - mLast) / motion::dissolve();
        mLast = nowMs;
        for (std::vector<Item> *all : {&mPlates, &mWords})
        {
            for (Item &i : *all) i.alpha = std::clamp(i.alpha + (i.wanted ? step : -step), 0.0, 1.0);
            all->erase(std::remove_if(all->begin(), all->end(), [](const Item &i) { return !i.wanted && i.alpha <= 0.0; }), all->end());
        }
        for (Press &p : mPresses) p.amount.update(nowMs);
        mPresses.erase(std::remove_if(mPresses.begin(), mPresses.end(), [](const Press &p) { return !p.down && p.amount.value() <= 0.0; }), mPresses.end());
        mOthers.advance(nowMs);
        artboard::Segment::advance(nowMs);
    }

    double KeyboardView::pressed(const Rect &at) const
    {
        for (const Press &p : mPresses)
            if (same(p.at, at)) return p.amount.value();
        return 0.0;
    }

    void KeyboardView::onPaint(artboard::IRenderTarget &t) const
    {
        const Rect b = localBounds();
        const double r = radius::tile();
        t.save();
        t.clipRect(0, 0, b.w, b.h);
        fillRounded(t, {0, 0, b.w, b.h + r}, r, surface::sheet());  // round above only
        t.restore();
        // A pressed key gets smaller about its own middle, and lighter.
        const auto placed = [&](const Rect &a, double k) { return Rect{a.x + a.w * (1 - k) * 0.5, a.y + a.h * (1 - k) * 0.5, a.w * k, a.h * k}; };
        for (const Item &i : mPlates)
        {
            const double p = pressed(i.at);
            const Color c = mix(i.color, same(i.color, surface::key()) ? surface::keyPressed() : mix(i.color, palette::white(), 0.2), p);
            fillRounded(t, placed(i.at, 1.0 - 0.05 * p), radius::key(), withAlpha(c, i.alpha));
        }
        for (const Item &i : mWords)
        {
            const double k = 1.0 - 0.05 * pressed(i.at), cy = i.at.y + i.at.h * 0.5;
            const Color c = withAlpha(i.color, i.alpha);
            if (i.icon) drawIcon(t, icons::kChevronDown, {i.at.x + i.at.w * 0.5 - 11.0 * k, cy - 11.0 * k, 22.0 * k, 22.0 * k}, c);
            else drawLabel(t, i.text, i.at.x, cy, i.at.w, (i.letter && i.text.size() <= 3 ? 18.0 : 14.0) * k, font::sans(), c, Align::Center);
        }
    }
}
}
