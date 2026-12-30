#include "ContextMenu.h"
#include "TextMetrics.h"
#include "../Theme.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace arstro
{
namespace cosmo_v2
{
    using namespace artboard;

    namespace
    {
        constexpr double kItemH = 24.0;
        constexpr double kFontPx = 11.0;
        constexpr double kPadX = 11.0, kPadY = 4.0;
        constexpr double kMinW = 150.0;
        // Rename mode (DR-TREE-5): a "Rename" header row, then a light textbox below.
        constexpr double kHeaderH = 22.0;
        constexpr double kFieldH = 30.0;    // the light entry field's height once grown
        constexpr double kFieldGap = 6.0;   // header -> field vertical gap
        constexpr double kFieldMx = 8.0;    // field horizontal inset within the menu
        constexpr double kRenameW = 208.0;  // menu width in rename mode (room for a name)
        // R-FAMILY-1: the shortcut column and the separator row — MenuStrip's values.
        constexpr double kShortcutPx = 10.0;
        constexpr double kShortcutGap = 26.0;  // space::u(8)
        constexpr double kSepH = 9.75;         // space::u(3)
        constexpr int kKeyEnter = 13, kKeyEsc = 27, kKeyEnd = 35, kKeyHome = 36, kKeyLeft = 37, kKeyUp = 38,
                      kKeyRight = 39, kKeyDown = 40, kKeyDelete = 46,
                      kKeyA = 65, kKeyC = 67, kKeyV = 86, kKeyX = 88;
        constexpr double kDragScrollMs = 40.0;  // a letter at a time while a selection is dragged past the field's end
        constexpr double kCaretH = 16.0;    // the caret and the selection wash: a line of kFontPx text, centred on it
        /** The offset one whole letter before / after `at`: a code point, never a byte of one ("á" is two). */
        size_t prevLetter(const std::string &s, size_t at)
        {
            if (at == 0) return 0;
            --at;
            while (at > 0 && ((unsigned char)s[at] & 0xC0) == 0x80) --at;
            return at;
        }
        size_t nextLetter(const std::string &s, size_t at)
        {
            if (at >= s.size()) return s.size();
            ++at;
            while (at < s.size() && ((unsigned char)s[at] & 0xC0) == 0x80) ++at;
            return at;
        }
        /** A letter of a word: a double click takes a run of these. Every letter outside ASCII is one. */
        bool wordByte(char c) { return ((unsigned char)c & 0x80) || std::isalnum((unsigned char)c) || c == '_'; }
        /** What a one-line field takes from the clipboard: line ends and tabs become one space, no control characters. */
        std::string oneLine(const std::string &s)
        {
            std::string out;
            for (const char c : s)
            {
                if (c == '\n' || c == '\r' || c == '\t') { if (!out.empty() && out.back() != ' ') out += ' '; }
                else if ((unsigned char)c >= 0x20 && c != 0x7f) out += c;
            }
            if (!s.empty() && (s.back() == '\n' || s.back() == '\r') && !out.empty() && out.back() == ' ') out.pop_back();
            return out;
        }
        double clamp01(double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
    }

    void ContextMenu::open(std::vector<Item> items, double x, double y)
    {
        mItems = std::move(items);
        mX = x;
        mY = y;
        mRenaming = false;
        mRename.set(0.0);
        mCursorByKey = false;
        mMeasured = false;      // measured for the rows that were here before
        mOpen = !mItems.empty();
        if (mOpen) raise();  // topmost -> wins hit-testing over body widgets it overlaps
    }

    void ContextMenu::enterRenameMode(const std::string &currentName)
    {
        // Called by the "Rename Group" item's action (which already cleared mOpen): the
        // menu's items collapse to a "Rename" header, then the field grows below.
        mPreRenameItemsH = itemTop((int)mItems.size());  // shrink from the current list
        mOpen = true;
        mRenaming = true;
        mRenameText = currentName.empty() ? "Group" : currentName;
        mDragging = mPressed = false;
        placeCaret(mRenameText.size());
        mAnchor = 0;  // all of it selected: typing replaces it
        mFirst = 0;
        mRename.animateTo(1.0, 260.0, Easing::EaseInOutCubic, mNowMs);
        requestFocus();
        raise();
    }

    void ContextMenu::openRename(const std::string &currentName, double x, double y)
    {
        mItems.clear();          // straight to rename (no item list to collapse)
        mX = x;
        mY = y;
        mPreRenameItemsH = kHeaderH;
        mOpen = true;
        mRenaming = true;
        mRenameText = currentName.empty() ? "Group" : currentName;
        mDragging = mPressed = false;
        placeCaret(mRenameText.size());
        mAnchor = 0;  // all of it selected: typing replaces it
        mFirst = 0;
        mRename.set(0.0);
        mRename.animateTo(1.0, 260.0, Easing::EaseInOutCubic, mNowMs);
        requestFocus();
        raise();
    }

    double ContextMenu::renameContentH() const
    {
        const double amt = mRename.value();
        const double collapse = clamp01(amt * 2.0);          // items -> header, first half
        const double grow = clamp01((amt - 0.5) * 2.0);      // field grows, second half
        const double itemsH = mPreRenameItemsH + (kHeaderH - mPreRenameItemsH) * collapse;
        return itemsH + (kFieldGap + kFieldH) * grow;
    }

    double ContextMenu::itemHeight(int i) const { return mItems[(size_t)i].separator ? kSepH : kItemH; }

    double ContextMenu::itemTop(int i) const
    {
        double y = 0.0;   // with no separator: i * kItemH exactly, as before
        for (int k = 0; k < i && k < (int)mItems.size(); ++k) y += itemHeight(k);
        return y;
    }

    bool ContextMenu::hasShortcuts() const
    {
        for (const auto &it : mItems)
            if (!it.separator && !it.shortcut.empty()) return true;
        return false;
    }

    int ContextMenu::stepCursor(int from, int dir) const
    {
        const int n = (int)mItems.size();
        int i = from < 0 ? (dir > 0 ? -1 : n) : from;
        for (int tries = 0; tries < n; ++tries)
        {
            i = ((i + dir) % n + n) % n;
            if (mItems[(size_t)i].selectable()) return i;
        }
        return -1;
    }

    bool ContextMenu::menuKey(const KeyEvent &e)
    {
        if (!mOpen || mRenaming || e.type != KeyEvent::Type::Down) return false;
        auto stand = [this](int row) { mCursorByKey = true; mHover.setHovered(row); };
        switch (e.keyCode)
        {
        case kKeyDown: stand(stepCursor(mHover.hovered(), +1)); return true;
        case kKeyUp: stand(stepCursor(mHover.hovered(), -1)); return true;
        case kKeyHome: stand(stepCursor(-1, +1)); return true;
        case kKeyEnd: stand(stepCursor(-1, -1)); return true;
        case kKeyEnter:
        {
            const int i = mHover.hovered();
            if (i >= 0 && i < (int)mItems.size() && mItems[(size_t)i].selectable())
            {
                auto action = mItems[(size_t)i].action;  // copy before closing
                mOpen = false;
                mHover.clear();
                if (action) action();
            }
            return true;
        }
        case kKeyEsc: mOpen = false; return true;
        default: return false;
        }
    }

    Rect ContextMenu::menuRect() const
    {
        double w = kMinW;
        if (mRenaming)
            w = kRenameW;
        else if (!hasShortcuts())
            for (const auto &it : mItems) w = std::max(w, estimateTextWidth(it.label, kFontPx) + 2 * kPadX);
        else
        {
            // R-FAMILY-1: widest label + widest shortcut, measured in the paint; the estimate until then.
            double lw = 0.0, sw = 0.0;
            if (mMeasured) { lw = mMeasuredLabelW; sw = mMeasuredShortcutW; }
            else
                for (const auto &it : mItems)
                {
                    if (it.separator) continue;
                    lw = std::max(lw, estimateTextWidth(it.label, kFontPx));
                    sw = std::max(sw, estimateTextWidth(it.shortcut, kShortcutPx));
                }
            w = std::max(w, lw + kShortcutGap + sw + 2 * kPadX);
        }
        const double contentH = mRenaming ? renameContentH() : itemTop((int)mItems.size());
        const double h = contentH + 2 * kPadY;
        // keep it fully on-screen (nudge left/up if it would overflow the window)
        double x = std::min(mX, width.value() - w);
        double y = std::min(mY, height.value() - h);
        return Rect{std::max(0.0, x), std::max(0.0, y), w, h};
    }

    Rect ContextMenu::fieldRect() const
    {
        const Rect r = menuRect();
        const double grow = clamp01((mRename.value() - 0.5) * 2.0);
        const double top = r.y + kPadY + kHeaderH + kFieldGap * grow;
        return Rect{r.x + kFieldMx, top, r.w - 2 * kFieldMx, kFieldH * grow};
    }

    Rect ContextMenu::itemRect(int i) const
    {
        const Rect r = menuRect();
        if (i < 0 || i >= (int)mItems.size()) return Rect{r.x, r.y + kPadY + i * kItemH, r.w, kItemH};
        return Rect{r.x, r.y + kPadY + itemTop(i), r.w, itemHeight(i)};   // itemAt's arithmetic, inverted
    }

    int ContextMenu::itemAt(const Point &local) const
    {
        const Rect r = menuRect();
        if (!r.contains(local)) return -1;
        double y = r.y + kPadY;   // row by row: a separator is shorter than an item
        if (local.y < y) return -1;
        for (int i = 0; i < (int)mItems.size(); ++i)
        {
            const double h = itemHeight(i);
            if (local.y < y + h) return i;
            y += h;
        }
        return -1;
    }

    void ContextMenu::advance(double nowMs)
    {
        Segment::advance(nowMs);
        mNowMs = nowMs;
        if (mOpen != mWasOpen)  // ease the popup in on open, out on close
        {
            mWasOpen = mOpen;
            mAppear.animateTo(mOpen ? 1.0 : 0.0, mOpen ? 130.0 : 100.0, Easing::EaseOutCubic, nowMs);
        }
        if (!mOpen) mHover.clear();  // nothing hovered once closed
        mAppear.update(nowMs);
        mRename.update(nowMs);
        if (mDragging && mRenaming && nowMs - mDragStepMs >= kDragScrollMs) dragSelect();
        mHover.advance(nowMs);  // per-item hover cross-fade
    }

    void ContextMenu::placeCaret(size_t at, bool extend)
    {
        mCaret = std::min(at, mRenameText.size());
        if (!extend) mAnchor = mCaret;
        mBlinkT0 = mNowMs;  // showing at once where it went, not in the dark half of its blink
    }

    void ContextMenu::placeCaretAt(double localX, bool extend)
    {
        // The letters' edges as the last paint measured them: measuring is only valid during one.
        if (mStops.empty()) return;
        size_t best = 0;
        for (size_t i = 1; i < mStops.size(); ++i)
            if (std::fabs(mStops[i].second - localX) < std::fabs(mStops[best].second - localX)) best = i;
        placeCaret(mStops[best].first, extend);
    }

    void ContextMenu::dragSelect()
    {
        // Past an end of what is shown, the next hidden letter: the text scrolls under a held drag.
        if (mStops.empty()) return;
        const Rect f = fieldRect();
        if (mDragX > f.x + f.w && mStops.back().first < mRenameText.size())
            placeCaret(nextLetter(mRenameText, mStops.back().first), true);
        else if (mDragX < f.x && mStops.front().first > 0)
            placeCaret(prevLetter(mRenameText, mStops.front().first), true);
        else
            placeCaretAt(mDragX, true);
        mDragStepMs = mNowMs;
    }

    void ContextMenu::selectWord()
    {
        const std::string &s = mRenameText;
        size_t from = mCaret, to = mCaret;
        // The word the caret stands in or at the end of; between two that are not words, the one letter after it.
        while (from > 0 && wordByte(s[from - 1])) --from;
        while (to < s.size() && wordByte(s[to])) ++to;
        if (from == to) to = nextLetter(s, to);
        mAnchor = from;
        placeCaret(to, true);
    }

    std::string ContextMenu::renameSelection() const
    {
        return mRenameText.substr(std::min(mAnchor, mCaret), std::max(mAnchor, mCaret) - std::min(mAnchor, mCaret));
    }

    void ContextMenu::replaceText(size_t from, size_t to, const std::string &with)
    {
        if (mAnchor != mCaret) { from = std::min(mAnchor, mCaret); to = std::max(mAnchor, mCaret); }  // an edit replaces the selection
        mRenameText.replace(from, to - from, with);
        mStops.clear();  // of the text as it was
        placeCaret(from + with.size());
    }

    bool ContextMenu::handleKey(const KeyEvent &e)
    {
        if (!mRenaming) return false;  // only the rename field consumes keys
        if (e.type == KeyEvent::Type::Text && !e.text.empty())
        {
            replaceText(mCaret, mCaret, e.text);
            return true;
        }
        if (e.type == KeyEvent::Type::Down)
        {
            if (e.keyCode == 8)  // Backspace
            {
                replaceText(prevLetter(mRenameText, mCaret), mCaret, "");
                return true;
            }
            if (e.keyCode == kKeyDelete)
            {
                replaceText(mCaret, nextLetter(mRenameText, mCaret), "");
                return true;
            }
            if (e.keyCode == kKeyLeft || e.keyCode == kKeyRight || e.keyCode == kKeyHome || e.keyCode == kKeyEnd)
            {
                // Shift keeps the other end where it is; without it, out of the selection to the end the key points at.
                const bool back = e.keyCode == kKeyLeft || e.keyCode == kKeyHome;
                const bool far = e.keyCode == kKeyHome || e.keyCode == kKeyEnd;
                size_t to;
                if (far) to = back ? 0 : mRenameText.size();
                else if (mAnchor != mCaret && !e.shift) to = back ? std::min(mAnchor, mCaret) : std::max(mAnchor, mCaret);
                else to = back ? prevLetter(mRenameText, mCaret) : nextLetter(mRenameText, mCaret);
                placeCaret(to, e.shift);
                return true;
            }
            if (e.ctrl && !e.alt && e.keyCode == kKeyA)
            {
                mAnchor = 0;
                placeCaret(mRenameText.size(), true);
                return true;
            }
            if (e.ctrl && !e.alt && (e.keyCode == kKeyC || e.keyCode == kKeyX))
            {
                if (mAnchor == mCaret) return true;  // nothing selected: the clipboard keeps what it has
                Clipboard::write(renameSelection());
                if (e.keyCode == kKeyX) replaceText(mCaret, mCaret, "");
                return true;
            }
            if (e.ctrl && !e.alt && e.keyCode == kKeyV)
            {
                const std::string s = oneLine(Clipboard::read());
                if (!s.empty()) replaceText(mCaret, mCaret, s);
                return true;
            }
            if (e.keyCode == 13)  // Enter -> commit
            {
                std::string name = mRenameText;
                close();
                if (onRename && !name.empty()) onRename(name);
                return true;
            }
            if (e.keyCode == 27) { close(); return true; }  // Escape -> cancel
        }
        return true;  // swallow every other key while editing
    }

    bool ContextMenu::handleGesture(const Gesture &g, const Point &local)
    {
        if (!mOpen) return false;
        using T = Gesture::Type;
        if (mRenaming)
        {
            if (g.type == T::Down)  // the caret goes where the letters are pressed
            {
                mDragging = false;
                mPressed = fieldRect().contains(local);
                if (mPressed) placeCaretAt(local.x, g.shift);  // Shift: the selection reaches to here
                return true;
            }
            if ((g.type == T::DragStart || g.type == T::Drag) && mPressed)
            {
                mDragging = true;
                mDragX = local.x;
                if (mDragX >= fieldRect().x && mDragX <= fieldRect().x + fieldRect().w) dragSelect();  // past it: advance steps
                return true;
            }
            if (g.type == T::Drop || g.type == T::Up) mDragging = mPressed = false;
            if (g.type == T::DoubleClick && fieldRect().contains(local)) { selectWord(); return true; }
            if (g.type == T::Click || g.type == T::RightClick)
            {
                if (menuRect().contains(local)) return true;
                close();  // click-away cancels
                return true;
            }
            return true;  // modal: swallow everything else while editing
        }
        if (g.type == T::Move)  // track hovered item
        {
            int row = itemAt(local);
            if (row >= 0 && !mItems[(size_t)row].selectable()) row = -1;   // a separator / disabled row takes no hover
            // The pointer takes the cursor from the keyboard only by standing on a row (R-FAMILY-1).
            if (row >= 0 || !mCursorByKey) { mHover.setHovered(row); mCursorByKey = false; }
            return true;
        }
        if (g.type == T::Down) return true;  // consume so the press doesn't fall through
        if (g.type == T::Click || g.type == T::RightClick)
        {
            const int i = itemAt(local);
            if (i >= 0 && !mItems[(size_t)i].selectable()) return true;  // separator / disabled: nothing, and it stays open
            if (i >= 0)
            {
                auto action = mItems[i].action;  // copy before closing
                mOpen = false;
                mHover.clear();
                if (action) action();  // a "Rename Group" action re-opens us in rename mode
            }
            else
            {
                mOpen = false;  // click outside cancels
            }
            return true;
        }
        return true;  // modal: swallow everything else while open
    }

    void ContextMenu::onOverlay(IRenderTarget &t) const
    {
        const double appear = mAppear.value();
        if (!mOpen && appear <= 0.001) return;  // fully closed
        const bool shortcuts = !mRenaming && hasShortcuts();
        if (shortcuts)
        {
            // Measure BEFORE asking for the rect, so the first frame is already at the real width.
            double lw = 0.0, sw = 0.0;
            for (const auto &it : mItems)
            {
                if (it.separator) continue;
                lw = std::max(lw, t.measureText(it.label, kFontPx, font::sans()));
                if (!it.shortcut.empty()) sw = std::max(sw, t.measureText(it.shortcut, kShortcutPx, font::mono()));
            }
            mMeasuredLabelW = lw;
            mMeasuredShortcutW = sw;
            mMeasured = true;
            mShortcutRects.assign(mItems.size(), Rect{});
        }
        Rect r = menuRect();
        r.y -= (1.0 - appear) * 6.0;  // rise into place as it fades in (R-G-1)

        Color body = palette::popover(), border = palette::border();
        body.a *= appear; border.a *= appear;
        drawRoundedRect(t, r, radius::control(), Paint::filledStroked(body, border, 1.0));

        if (mRenaming)
        {
            const double amt = mRename.value();
            const double collapse = clamp01(amt * 2.0);
            const double grow = clamp01((amt - 0.5) * 2.0);

            // The original items fade out as the menu collapses to the header.
            const double itemsA = (1.0 - collapse) * appear;
            if (itemsA > 0.01)
                for (int i = 0; i < (int)mItems.size(); ++i)
                {
                    if (mItems[(size_t)i].separator) continue;   // the words fade out; a rule is not a word
                    const double y = r.y + kPadY + itemTop(i);
                    Color fg = mItems[(size_t)i].enabled ? palette::foreground() : palette::mutedForeground(); fg.a *= itemsA;
                    t.setFill(fg);
                    t.drawText(mItems[i].label, r.x + kPadX, y + kItemH * 0.5 + kFontPx * 0.35, kFontPx, font::sans());
                }

            // "Rename" header fades in as the items fade out.
            const double headerA = clamp01((amt - 0.1) / 0.4) * appear;
            if (headerA > 0.01)
            {
                Color fg = palette::mutedForeground(); fg.a *= headerA;
                t.setFill(fg);
                t.drawText(renameTitle, r.x + kPadX, r.y + kPadY + kHeaderH * 0.5 + kFontPx * 0.35, kFontPx, font::sans());
            }

            // The elegant light field grows in below the header.
            if (grow > 0.001)
            {
                Rect fr = fieldRect();
                fr.y -= (1.0 - appear) * 6.0;  // it rides the menu's rise
                Color fbg = palette::inputLight(); fbg.a *= appear;
                drawRoundedRect(t, fr, radius::control(), Paint::filled(fbg));

                const double innerPad = 8.0;
                const double innerW = fr.w - 2 * innerPad;
                // MEASURED, never estimated: the caret and the wash stand against the letters as drawn (Solaris D-34).
                const double tx = fr.x + innerPad;
                auto widthOf = [&](size_t from, size_t to) { return t.measureText(mRenameText.substr(from, to - from), kFontPx, font::sans()); };
                // A text longer than the field scrolls by whole letters, no farther than the caret needs (R5)...
                mFirst = std::min(mFirst, mCaret);
                while (mFirst < mCaret && widthOf(mFirst, mCaret) > innerW) mFirst = nextLetter(mRenameText, mFirst);
                // ...and back again when the end leaves room for more of the start.
                while (mFirst > 0 && widthOf(prevLetter(mRenameText, mFirst), mRenameText.size()) <= innerW)
                    mFirst = prevLetter(mRenameText, mFirst);
                // The letters shown, and where each one's edge is: what a press aims at.
                mStops.assign(1, {mFirst, tx});
                size_t last = mFirst;
                while (last < mRenameText.size())
                {
                    const size_t next = nextLetter(mRenameText, last);
                    const double w = widthOf(mFirst, next);
                    if (w > innerW) break;
                    last = next;
                    mStops.push_back({last, tx + w});
                }
                const std::string shown = mRenameText.substr(mFirst, last - mFirst);
                const double caretX = tx + widthOf(mFirst, mCaret) + (mCaret == mRenameText.size() ? 1.0 : -0.5);
                const double lineH = std::min(kCaretH, std::max(0.0, fr.h - 4.0));  // inside the field while it grows
                const double lineY = fr.y + (fr.h - lineH) * 0.5;
                const double ty = fr.y + fr.h * 0.5 + kFontPx * 0.35;

                const size_t selFrom = std::max(std::min(mAnchor, mCaret), mFirst), selTo = std::min(std::max(mAnchor, mCaret), last);
                if (selFrom < selTo)  // the wash behind the selected letters, as far as they are shown
                {
                    const double x0 = tx + widthOf(mFirst, selFrom) - (selFrom == mFirst ? 2.0 : 0.0);
                    const double x1 = tx + widthOf(mFirst, selTo) + (selTo == last ? 2.0 : 0.0);
                    Color sel = palette::primary(); sel.a = 0.26 * appear * grow;
                    drawRoundedRect(t, Rect{x0, lineY, x1 - x0, lineH}, radius::hairline(), Paint::filled(sel));
                }
                Color txt = palette::inputLightText(); txt.a *= appear;
                t.setFill(txt);
                t.drawText(shown, tx, ty, kFontPx, font::sans());

                // Accent caret (hidden while anything is selected), gentle blink.
                const double blink = 0.55 + 0.45 * std::cos((mNowMs - mBlinkT0) * 0.006);
                Color caret = palette::primary();
                caret.a = grow * appear * (mAnchor != mCaret ? 0.0 : blink);
                if (caret.a > 0.01)
                    drawRoundedRect(t, Rect{caretX, lineY, 1.6, lineH}, 0.0, Paint::filled(caret));
            }
            return;
        }

        for (int i = 0; i < (int)mItems.size(); ++i)
        {
            const Item &it = mItems[(size_t)i];
            const double y = r.y + kPadY + itemTop(i);
            if (it.separator)
            {
                // A hairline across the row's middle, inset like the hover wash; a filled 1 px rect
                // on a whole pixel so it is one crisp line (it rides the menu's rise, like the rows).
                Color rule = palette::border(); rule.a *= appear;
                drawRoundedRect(t, Rect{r.x + 3, std::floor(y + kSepH * 0.5), r.w - 6, 1.0}, 0.0, Paint::filled(rule));
                continue;
            }
            // Per-item hover wash: each item cross-fades independently (R-G-3). Never on a disabled row.
            const double hv = mHover.amount(i) * appear;
            if (hv > 0.001 && it.enabled)
                drawRoundedRect(t, Rect{r.x + 3, y, r.w - 6, kItemH}, radius::control(),
                                Paint::filled(palette::whiteAlpha(0.08 * hv)));
            Color fg = it.enabled ? palette::foreground() : palette::mutedForeground();
            fg.a *= appear;
            t.setFill(fg);
            t.drawText(it.label, r.x + kPadX, y + kItemH * 0.5 + kFontPx * 0.35, kFontPx, font::sans());
            if (!it.shortcut.empty())
            {
                // Right-aligned by its own measured width; mono, muted (fainter when disabled).
                const double sw = t.measureText(it.shortcut, kShortcutPx, font::mono());
                const double sx = r.x + r.w - kPadX - sw;
                Color sc = palette::mutedForeground();
                sc.a *= appear * (it.enabled ? 1.0 : 0.55);
                t.setFill(sc);
                t.drawText(it.shortcut, sx, y + kItemH * 0.5 + kShortcutPx * 0.35, kShortcutPx, font::mono());
                // Published at rest (without the rise), in the menu's own coordinates.
                mShortcutRects[(size_t)i] = Rect{sx, y + (1.0 - appear) * 6.0, sw, kItemH};
            }
        }
    }
}
}
