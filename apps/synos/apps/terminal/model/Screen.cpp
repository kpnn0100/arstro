#include "Screen.h"
#include <algorithm>
#include <cstdlib>

namespace arstro
{
namespace terminal
{
    int widthOf(uint32_t c)
    {
        if (c < 0x300) return 1;
        const auto in = [c](uint32_t a, uint32_t b) { return c >= a && c <= b; };
        if (in(0x300, 0x36F) || in(0x483, 0x489) || in(0x591, 0x5BD) || in(0x610, 0x61A) || in(0x64B, 0x65F) || in(0xE31, 0xE31) || in(0xE34, 0xE3A) || in(0xE47, 0xE4E) || in(0x1AB0, 0x1AFF) || in(0x1DC0, 0x1DFF) ||
            in(0x200B, 0x200F) || in(0x2028, 0x202E) || in(0x2060, 0x2064) || in(0x20D0, 0x20FF) || in(0xFE00, 0xFE0F) || in(0xFE20, 0xFE2F) || c == 0xFEFF || in(0x1F3FB, 0x1F3FF) || in(0xE0000, 0xE0FFF))
            return 0;
        if (in(0x1100, 0x115F) || c == 0x231A || c == 0x231B || c == 0x2329 || c == 0x232A || in(0x23E9, 0x23EC) || c == 0x23F0 || c == 0x23F3 || c == 0x25FD || c == 0x25FE || c == 0x2614 || c == 0x2615 || in(0x2648, 0x2653) ||
            c == 0x267F || c == 0x2693 || c == 0x26A1 || c == 0x26AA || c == 0x26AB || c == 0x26BD || c == 0x26BE || c == 0x26C4 || c == 0x26C5 || c == 0x26CE || c == 0x26D4 || c == 0x26EA || c == 0x26F2 || c == 0x26F3 ||
            c == 0x26F5 || c == 0x26FA || c == 0x26FD || c == 0x2705 || c == 0x270A || c == 0x270B || c == 0x2728 || c == 0x274C || c == 0x274E || in(0x2753, 0x2755) || c == 0x2757 || in(0x2795, 0x2797) || c == 0x27B0 ||
            c == 0x27BF || c == 0x2B1B || c == 0x2B1C || c == 0x2B50 || c == 0x2B55 || in(0x2E80, 0x303E) || in(0x3041, 0x33FF) || in(0x3400, 0x4DBF) || in(0x4E00, 0x9FFF) || in(0xA000, 0xA4CF) || in(0xA960, 0xA97F) ||
            in(0xAC00, 0xD7A3) || in(0xF900, 0xFAFF) || in(0xFE30, 0xFE6F) || in(0xFF00, 0xFF60) || in(0xFFE0, 0xFFE6) || in(0x1F300, 0x1F64F) || in(0x1F680, 0x1F6FF) || in(0x1F7E0, 0x1F7EB) || in(0x1F900, 0x1F9FF) ||
            in(0x1FA70, 0x1FAFF) || in(0x20000, 0x3FFFD))
            return 2;
        return 1;
    }

    Screen::Screen(int cols, int rows) : mCols(std::clamp(cols, 2, 500)), mRows(std::clamp(rows, 1, 300)) { reset(); }

    void Screen::reset()
    {
        mPen = Pen{};
        mLines.assign((size_t)mRows, emptyLine());
        mOther = mLines;
        mKept.clear();
        mX = mY = mTop = mSet = mMouse = 0;
        mBottom = mRows - 1;
        mSaved[0] = mSaved[1] = Saved{};
        mAlternate = mCursorKeys = mOrigin = mInsert = mMouseSgr = mPaste = mNewLine = mDrawing[0] = mDrawing[1] = false;
        mCursorShown = mWrap = true;
        mTabs.assign((size_t)mCols, false);
        for (int i = 8; i < mCols; i += 8) mTabs[(size_t)i] = true;
        mLast = mPartial = 0;
        mWant = 0;
        mAt = At::Ground;
        mTitle.clear();
    }

    void Screen::resize(int cols, int rows)
    {
        cols = std::clamp(cols, 2, 500);
        rows = std::clamp(rows, 1, 300);
        if (cols == mCols && rows == mRows) return;
        const Pen pen = mPen;
        mPen = Pen{};
        for (std::vector<Line> *all : {&mLines, &mOther})
            for (Line &l : *all) l.resize((size_t)cols);
        const int old = mCols;
        mCols = cols;
        mTabs.resize((size_t)cols, false);
        for (int i = (old + 7) / 8 * 8; i < cols; i += 8) mTabs[(size_t)i] = i > 0;

        // The main screen gives lines to what is kept above it, and takes them back, so the cursor's line
        // stays; the other one is drawn anew by the program that has it.
        std::vector<Line> &main = mAlternate ? mOther : mLines, &other = mAlternate ? mLines : mOther;
        int &y = mAlternate ? mSaved[0].y : mY;
        while ((int)main.size() > rows)
        {
            const Line &last = main.back();
            const bool empty = std::all_of(last.begin(), last.end(), [](const Cell &c) { return c == Cell{}; });
            if (y < (int)main.size() - 1 && empty) { main.pop_back(); continue; }
            mKept.push_back(std::move(main.front()));
            ++mScrolledUp;
            main.erase(main.begin());
            --y;
        }
        while (mKept.size() > kKept) mKept.pop_front();
        while ((int)main.size() < rows)
        {
            if (mKept.empty()) { main.push_back(emptyLine()); continue; }
            Line l = std::move(mKept.back());
            mKept.pop_back();
            --mScrolledUp;
            l.resize((size_t)cols);
            main.insert(main.begin(), std::move(l));
            ++y;
        }
        other.resize((size_t)rows, emptyLine());
        mRows = rows;
        mTop = 0;
        mBottom = rows - 1;
        for (Saved &s : mSaved) { s.x = std::clamp(s.x, 0, cols - 1); s.y = std::clamp(s.y, 0, rows - 1); }
        mX = std::clamp(mX, 0, cols - 1);
        mY = std::clamp(mY, 0, rows - 1);
        mPen = pen;
    }

    std::string Screen::text(int row) const
    {
        std::string s;
        const auto add = [&s](uint32_t c) {
            if (c < 0x80) s += (char)c;
            else if (c < 0x800) { s += (char)(0xC0 | c >> 6); s += (char)(0x80 | (c & 63)); }
            else if (c < 0x10000) { s += (char)(0xE0 | c >> 12); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
            else { s += (char)(0xF0 | c >> 18); s += (char)(0x80 | (c >> 12 & 63)); s += (char)(0x80 | (c >> 6 & 63)); s += (char)(0x80 | (c & 63)); }
        };
        for (const Cell &c : mLines[(size_t)row])
        {
            if (c.look & WideTail) continue;
            add(c.cp ? c.cp : ' ');
            if (c.mark) add(c.mark);
        }
        s.erase(s.find_last_not_of(' ') + 1);
        return s;
    }

    // ── bytes ────────────────────────────────────────────────────────────────────────────────
    void Screen::feed(const char *bytes, size_t n)
    {
        for (size_t i = 0; i < n; ++i)
        {
            const uint8_t b = (uint8_t)bytes[i];
            if (mAt == At::String || mAt == At::StringEscape)
            {
                // OSC, DCS and the like end with BEL or ESC \.
                if (mAt == At::StringEscape) { mAt = At::Ground; if (mString == ']') osc(); if (b != '\\') { mAt = At::Escape; --i; } continue; }
                if (b == 0x1B) mAt = At::StringEscape;
                else if (b == 0x07 && mString == ']') { mAt = At::Ground; osc(); }
                else if (b == 0x18 || b == 0x1A) mAt = At::Ground;
                else if (mText.size() < 4096) mText += (char)b;
                continue;
            }
            if (b < 0x20)
            {
                mWant = 0;
                if (b == 0x1B) { mAt = At::Escape; mBetween = 0; }
                else if (b == 0x18 || b == 0x1A) mAt = At::Ground;
                else control(b);  // also in the middle of a sequence
                continue;
            }
            switch (mAt)
            {
            case At::Ground:
                if (b == 0x7F) break;
                if (mWant)
                {
                    if ((b & 0xC0) == 0x80) { mPartial = mPartial << 6 | (b & 0x3F); if (--mWant == 0) put(mPartial); break; }
                    mWant = 0;
                    put(0xFFFD);
                }
                if (b < 0x80) put(b);
                else if (b >= 0xC2 && b < 0xE0) { mPartial = b & 0x1F; mWant = 1; }
                else if (b >= 0xE0 && b < 0xF0) { mPartial = b & 0x0F; mWant = 2; }
                else if (b >= 0xF0 && b < 0xF5) { mPartial = b & 0x07; mWant = 3; }
                else put(0xFFFD);
                break;
            case At::Escape:
                if (b == '[') { mAt = At::Csi; mArgs.assign(1, {-1}); mPrivate = mBetween = 0; }
                else if (b == ']' || b == 'P' || b == '_' || b == '^' || b == 'X') { mAt = At::String; mString = (char)b; mText.clear(); }
                else if (b < 0x30) { mBetween = (char)b; mAt = At::Between; }
                else { mAt = At::Ground; escape((char)b); }
                break;
            case At::Between:
                if (b < 0x30) break;
                mAt = At::Ground;
                if (mBetween == '(' || mBetween == ')') mDrawing[mBetween == ')'] = b == '0';
                else if (mBetween == '#' && b == '8')
                    for (Line &l : mLines) for (Cell &c : l) { c = Cell{}; c.cp = 'E'; }
                break;
            case At::Csi:
                if (b >= '0' && b <= '9')
                {
                    int &v = mArgs.back().back();
                    v = std::min(99999, std::max(v, 0) * 10 + (b - '0'));
                }
                else if (b == ';') { if (mArgs.size() < 64) mArgs.push_back({-1}); }
                else if (b == ':') { if (mArgs.back().size() < 8) mArgs.back().push_back(-1); }
                else if (b >= 0x3C && b <= 0x3F) mPrivate = (char)b;
                else if (b < 0x30) mBetween = (char)b;
                else if (b < 0x7F) { mAt = At::Ground; csi((char)b); }
                break;
            default: break;
            }
        }
    }

    void Screen::control(uint8_t c)
    {
        switch (c)
        {
        case 0x07: ++mBells; break;
        case 0x08: mX = std::max(0, std::min(mX, mCols - 1) - 1); break;
        case 0x09:
            do { ++mX; } while (mX < mCols - 1 && !mTabs[(size_t)mX]);
            mX = std::min(mX, mCols - 1);
            break;
        case 0x0A:
        case 0x0B:
        case 0x0C: lineFeed(); if (mNewLine) mX = 0; break;
        case 0x0D: mX = 0; break;
        case 0x0E: mSet = 1; break;
        case 0x0F: mSet = 0; break;
        default: break;
        }
    }

    void Screen::put(uint32_t cp)
    {
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) cp = 0xFFFD;
        if (cp >= 0x80 && cp < 0xA0) return;
        if (mDrawing[mSet] && cp >= 0x5F && cp <= 0x7E)
        {
            static const uint16_t lines[] = {0x20, 0x25C6, 0x2592, 0x2409, 0x240C, 0x240D, 0x240A, 0xB0, 0xB1, 0x2424, 0x240B, 0x2518, 0x2510, 0x250C, 0x2514, 0x253C, 0x23BA, 0x23BB, 0x2500, 0x23BC, 0x23BD,
                                             0x251C, 0x2524, 0x2534, 0x252C, 0x2502, 0x2264, 0x2265, 0x3C0, 0x2260, 0xA3, 0xB7};
            cp = lines[cp - 0x5F];
        }
        const int w = widthOf(cp);
        if (w == 0)
        {
            int x = std::min(mX, mCols) - 1;
            if (x > 0 && mLines[(size_t)mY][(size_t)x].look & WideTail) --x;
            if (x >= 0 && mLines[(size_t)mY][(size_t)x].cp) mLines[(size_t)mY][(size_t)x].mark = cp;
            return;
        }
        // The last column is written and the cursor waits beside it: only the next letter makes a new line.
        if (mX + w > mCols)
        {
            if (mWrap) { mX = 0; lineFeed(); }
            else mX = mCols - w;
        }
        Line &l = mLines[(size_t)mY];
        const size_t x = (size_t)mX;
        if (mInsert) { l.insert(l.begin() + (long)x, (size_t)w, blank()); l.resize((size_t)mCols); }
        // Half of a wide letter cannot stay.
        if (l[x].look & WideTail && x > 0) { l[x - 1].cp = ' '; l[x - 1].look = (uint16_t)(l[x - 1].look & ~Wide); }
        const size_t after = x + (size_t)w;
        if (after < l.size() && l[after].look & WideTail) { l[after].cp = ' '; l[after].look = (uint16_t)(l[after].look & ~WideTail); }
        Cell c;
        c.cp = cp;
        c.fg = mPen.fg;
        c.bg = mPen.bg;
        c.look = (uint16_t)(mPen.look | (w == 2 ? Wide : 0));
        l[x] = c;
        if (w == 2) { c.cp = 0; c.look = (uint16_t)(mPen.look | WideTail); l[x + 1] = c; }
        mX += w;
        mLast = cp;
    }

    // ── moving ───────────────────────────────────────────────────────────────────────────────
    void Screen::up(int n)
    {
        n = std::min(n, mBottom - mTop + 1);
        for (int i = 0; i < n; ++i)
        {
            if (mTop == 0 && !mAlternate)
            {
                Line l = std::move(mLines[0]);
                while (!l.empty() && l.back() == Cell{}) l.pop_back();  // an empty end costs nothing
                l.shrink_to_fit();
                mKept.push_back(std::move(l));
                ++mScrolledUp;
                if (mKept.size() > kKept) mKept.pop_front();
            }
            mLines.erase(mLines.begin() + mTop);
            mLines.insert(mLines.begin() + mBottom, emptyLine());
        }
    }
    void Screen::down(int n)
    {
        n = std::min(n, mBottom - mTop + 1);
        for (int i = 0; i < n; ++i)
        {
            mLines.erase(mLines.begin() + mBottom);
            mLines.insert(mLines.begin() + mTop, emptyLine());
        }
    }
    void Screen::lineFeed()
    {
        if (mY == mBottom) up(1);
        else if (mY < mRows - 1) ++mY;
    }
    void Screen::moveTo(int x, int y)
    {
        const int from = mOrigin ? mTop : 0, to = mOrigin ? mBottom : mRows - 1;
        mX = std::clamp(x, 0, mCols - 1);
        mY = std::clamp(y + from, from, to);
    }
    void Screen::erase(int y, int from, int to)
    {
        Line &l = mLines[(size_t)y];
        for (int x = std::max(0, from); x < std::min(to, mCols); ++x) l[(size_t)x] = blank();
    }
    void Screen::save() { Saved &s = mSaved[mAlternate]; s = {std::min(mX, mCols - 1), mY, mPen, mOrigin, {mDrawing[0], mDrawing[1]}, mSet}; }
    void Screen::restore()
    {
        const Saved &s = mSaved[mAlternate];
        mX = s.x;
        mY = std::min(s.y, mRows - 1);
        mPen = s.pen;
        mOrigin = s.origin;
        mDrawing[0] = s.line[0];
        mDrawing[1] = s.line[1];
        mSet = s.set;
    }
    void Screen::alternateScreen(bool on)
    {
        if (on == mAlternate) return;
        std::swap(mLines, mOther);
        mAlternate = on;
        mTop = 0;
        mBottom = mRows - 1;
    }
    void Screen::clearAll() { for (int y = 0; y < mRows; ++y) erase(y, 0, mCols); }

    // ── sequences ────────────────────────────────────────────────────────────────────────────
    void Screen::escape(char c)
    {
        switch (c)
        {
        case '7': save(); break;
        case '8': restore(); break;
        case 'D': lineFeed(); break;
        case 'E': mX = 0; lineFeed(); break;
        case 'H': mTabs[(size_t)std::min(mX, mCols - 1)] = true; break;
        case 'M': if (mY == mTop) down(1); else if (mY > 0) --mY; break;
        case 'c': reset(); break;
        default: break;
        }
    }

    void Screen::osc()
    {
        const size_t semi = mText.find(';');
        if (semi == std::string::npos) return;
        const int what = std::atoi(mText.c_str());
        const std::string rest = mText.substr(semi + 1);
        if (what == 0 || what == 2) mTitle = rest.substr(0, 200);
        // "What are your colours?": a program chooses a dark or a light theme by it.
        else if (what == 10 && rest == "?") reply("\x1b]10;rgb:e6e6/e8e8/ecec\x1b\\");
        else if (what == 11 && rest == "?") reply("\x1b]11;rgb:1010/1111/1414\x1b\\");
    }

    void Screen::mode(int n, bool on, bool priv)
    {
        if (!priv)
        {
            if (n == 4) mInsert = on;
            if (n == 20) mNewLine = on;
            return;
        }
        switch (n)
        {
        case 1: mCursorKeys = on; break;
        case 6: mOrigin = on; moveTo(0, 0); break;
        case 7: mWrap = on; break;
        case 25: mCursorShown = on; break;
        case 47:
        case 1047: if (!on && mAlternate) clearAll(); alternateScreen(on); break;
        case 1048: on ? save() : restore(); break;
        case 1049:
            if (on) { save(); alternateScreen(true); clearAll(); }
            else { alternateScreen(false); restore(); }
            break;
        case 1000:
        case 1002:
        case 1003: mMouse = on ? n : 0; break;
        case 1006: mMouseSgr = on; break;
        case 2004: mPaste = on; break;
        default: break;
        }
    }

    void Screen::csi(char f)
    {
        const int n = arg(0, 1);
        if (mBetween == '$' && f == 'p' && mPrivate == '?')
        {
            const int m = arg(0, 0);
            const bool known = m == 1 || m == 6 || m == 7 || m == 25 || m == 1049 || m == 1000 || m == 1002 || m == 1003 || m == 1006 || m == 2004;
            const bool on = m == 1 ? mCursorKeys : m == 6 ? mOrigin : m == 7 ? mWrap : m == 25 ? mCursorShown : m == 1049 ? mAlternate : m == 1006 ? mMouseSgr : m == 2004 ? mPaste : mMouse == m;
            reply("\x1b[?" + std::to_string(m) + ";" + (!known ? "0" : on ? "1" : "2") + "$y");
            return;
        }
        if (mBetween == '!' && f == 'p') { mPen = Pen{}; mOrigin = mInsert = mCursorKeys = false; mCursorShown = mWrap = true; mTop = 0; mBottom = mRows - 1; return; }
        if (mBetween) return;
        if (mPrivate == '?' && (f == 'h' || f == 'l')) { for (const auto &a : mArgs) mode(a[0], f == 'h', true); return; }
        if (mPrivate == '>' && f == 'c') { reply("\x1b[>41;354;0c"); return; }
        if (mPrivate == '?' && f == 'J') mPrivate = 0;
        if (mPrivate == '?' && f == 'K') mPrivate = 0;
        if (mPrivate) return;  // keyboard protocols and the like: not spoken, and not to be taken for something else
        const int x = std::min(mX, mCols - 1);
        switch (f)
        {
        case '@':
        {
            Line &l = mLines[(size_t)mY];
            l.insert(l.begin() + x, (size_t)std::min(n, mCols - x), blank());
            l.resize((size_t)mCols);
            break;
        }
        case 'P':
        {
            Line &l = mLines[(size_t)mY];
            l.erase(l.begin() + x, l.begin() + std::min(mCols, x + n));
            l.resize((size_t)mCols, blank());
            break;
        }
        case 'A': mY = std::max(mY >= mTop ? mTop : 0, mY - n); mX = x; break;
        case 'B':
        case 'e': mY = std::min(mY <= mBottom ? mBottom : mRows - 1, mY + n); mX = x; break;
        case 'C':
        case 'a': mX = std::min(mCols - 1, x + n); break;
        case 'D': mX = std::max(0, x - n); break;
        case 'E': mY = std::min(mY <= mBottom ? mBottom : mRows - 1, mY + n); mX = 0; break;
        case 'F': mY = std::max(mY >= mTop ? mTop : 0, mY - n); mX = 0; break;
        case 'G':
        case '`': mX = std::clamp(n - 1, 0, mCols - 1); break;
        case 'H':
        case 'f': moveTo(arg(1, 1) - 1, n - 1); break;
        case 'd': moveTo(x, n - 1); break;
        case 'I': for (int i = 0; i < std::min(n, mCols); ++i) control(0x09); break;
        case 'Z':
            for (int i = 0; i < std::min(n, mCols) && mX > 0; ++i) do { mX = std::min(mX, mCols - 1) - 1; } while (mX > 0 && !mTabs[(size_t)mX]);
            mX = std::max(0, mX);
            break;
        case 'J':
        {
            const int k = arg(0, 0);
            if (k == 0) { erase(mY, x, mCols); for (int y = mY + 1; y < mRows; ++y) erase(y, 0, mCols); }
            else if (k == 1) { for (int y = 0; y < mY; ++y) erase(y, 0, mCols); erase(mY, 0, x + 1); }
            else if (k == 2) clearAll();
            else if (k == 3) mKept.clear();
            break;
        }
        case 'K':
        {
            const int k = arg(0, 0);
            erase(mY, k == 0 ? x : 0, k == 1 ? x + 1 : mCols);
            break;
        }
        case 'L':
        case 'M':
            if (mY < mTop || mY > mBottom) break;
            {
                const int top = mTop;
                const bool alternate = mAlternate;
                mTop = mY;
                mAlternate = true;  // what a program deletes is not kept above
                f == 'L' ? down(n) : up(n);
                mAlternate = alternate;
                mTop = top;
                mX = 0;
            }
            break;
        case 'X': erase(mY, x, x + n); break;
        case 'S': up(n); break;
        case 'T': if (mArgs.size() < 2) down(n); break;
        case 'b': for (int i = 0; i < std::min(n, mCols * mRows) && mLast; ++i) put(mLast); break;
        case 'c': if (arg(0, 0) == 0) reply("\x1b[?62;22c"); break;
        case 'g': if (arg(0, 0) == 3) mTabs.assign((size_t)mCols, false); else if (arg(0, 0) == 0) mTabs[(size_t)x] = false; break;
        case 'h':
        case 'l': for (const auto &a : mArgs) mode(a[0], f == 'h', false); break;
        case 'm': sgr(); break;
        case 'n':
            if (arg(0, 0) == 5) reply("\x1b[0n");
            else if (arg(0, 0) == 6) reply("\x1b[" + std::to_string(mY + 1 - (mOrigin ? mTop : 0)) + ";" + std::to_string(x + 1) + "R");
            break;
        case 'r':
        {
            const int top = n - 1, bottom = std::min(arg(1, mRows), mRows) - 1;
            if (top < bottom) { mTop = top; mBottom = bottom; moveTo(0, 0); }
            break;
        }
        case 's': save(); break;
        case 'u': restore(); break;
        default: break;
        }
    }

    void Screen::sgr()
    {
        const auto colour = [this](size_t &i, Ink &into) {
            // 38;5;n and 38;2;r;g;b, or with colons 38:5:n and 38:2:[space]:r:g:b.
            const std::vector<int> &a = mArgs[i];
            const auto v = [](int x) { return std::clamp(x, 0, 255); };
            if (a.size() > 1)
            {
                if (a[1] == 5 && a.size() > 2) into = indexed(v(a[2]));
                else if (a[1] == 2 && a.size() > 4) into = rgb(v(a[a.size() - 3]), v(a[a.size() - 2]), v(a[a.size() - 1]));
                return;
            }
            const int kind = i + 1 < mArgs.size() ? mArgs[i + 1][0] : -1;
            if (kind == 5 && i + 2 < mArgs.size()) { into = indexed(v(mArgs[i + 2][0])); i += 2; }
            else if (kind == 2 && i + 4 < mArgs.size()) { into = rgb(v(mArgs[i + 2][0]), v(mArgs[i + 3][0]), v(mArgs[i + 4][0])); i += 4; }
            else i = mArgs.size();
        };
        const auto set = [this](uint16_t bit, bool on) { mPen.look = (uint16_t)(on ? mPen.look | bit : mPen.look & ~bit); };
        for (size_t i = 0; i < mArgs.size(); ++i)
        {
            const int n = std::max(0, mArgs[i][0]);
            if (n == 0) mPen = Pen{};
            else if (n == 1) set(Bold, true);
            else if (n == 2) set(Faint, true);
            else if (n == 3) set(Italic, true);
            else if (n == 4) set(Underline, mArgs[i].size() < 2 || mArgs[i][1] != 0);
            else if (n == 7) set(Inverse, true);
            else if (n == 8) set(Hidden, true);
            else if (n == 9) set(Strike, true);
            else if (n == 21) set(Underline, true);
            else if (n == 22) { set(Bold, false); set(Faint, false); }
            else if (n == 23) set(Italic, false);
            else if (n == 24) set(Underline, false);
            else if (n == 27) set(Inverse, false);
            else if (n == 28) set(Hidden, false);
            else if (n == 29) set(Strike, false);
            else if (n >= 30 && n <= 37) mPen.fg = indexed(n - 30);
            else if (n == 38) colour(i, mPen.fg);
            else if (n == 39) mPen.fg = 0;
            else if (n >= 40 && n <= 47) mPen.bg = indexed(n - 40);
            else if (n == 48) colour(i, mPen.bg);
            else if (n == 49) mPen.bg = 0;
            else if (n == 58) { Ink none = 0; colour(i, none); }
            else if (n >= 90 && n <= 97) mPen.fg = indexed(n - 90 + 8);
            else if (n >= 100 && n <= 107) mPen.bg = indexed(n - 100 + 8);
        }
    }
}
}
