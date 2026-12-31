/*
 *  synos.terminal — Screen: what a program's output looks like (R-TERM-3). An xterm of 256 and true colours:
 *  bytes in, a grid of cells out, with what scrolled away kept above it. No window, no socket, no clock.
 */
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace arstro
{
namespace terminal
{
    /** 0: the default. 1<<24 | n: colour n of 256. 2<<24 | rgb: this colour. */
    using Ink = uint32_t;
    inline Ink indexed(int n) { return 1u << 24 | (uint32_t)n; }
    inline Ink rgb(int r, int g, int b) { return 2u << 24 | (uint32_t)(r & 255) << 16 | (uint32_t)(g & 255) << 8 | (uint32_t)(b & 255); }

    enum : uint16_t { Bold = 1, Faint = 2, Italic = 4, Underline = 8, Inverse = 16, Hidden = 32, Strike = 64, Wide = 128, WideTail = 256 };

    struct Cell
    {
        uint32_t cp = 0;    // 0: nothing was written here
        uint32_t mark = 0;  // a combining mark on it
        Ink fg = 0, bg = 0;
        uint16_t look = 0;
        bool operator==(const Cell &o) const { return cp == o.cp && mark == o.mark && fg == o.fg && bg == o.bg && look == o.look; }
    };
    using Line = std::vector<Cell>;

    /** How many cells a code point takes: 0, 1 or 2. */
    int widthOf(uint32_t cp);

    class Screen
    {
    public:
        static constexpr size_t kKept = 3000;  // lines above the screen

        Screen(int cols = 80, int rows = 24);
        void feed(const char *bytes, size_t n);
        void feed(const std::string &s) { feed(s.data(), s.size()); }
        /** Everything as after switching it on. */
        void reset();
        void resize(int cols, int rows);

        int cols() const { return mCols; }
        int rows() const { return mRows; }
        const Line &line(int row) const { return mLines[(size_t)row]; }
        const std::deque<Line> &kept() const { return mKept; }
        /** Lines that ever went up, so a reader who looks at old ones can stay where they are. */
        long scrolledUp() const { return mScrolledUp; }
        int cursorX() const { return mX >= mCols ? mCols - 1 : mX; }
        int cursorY() const { return mY; }
        bool cursorShown() const { return mCursorShown; }
        bool alternate() const { return mAlternate; }
        bool cursorKeys() const { return mCursorKeys; }  // arrows send ESC O
        int mouse() const { return mMouse; }             // 0 none, 1000 clicks, 1002 drags, 1003 all
        bool mouseSgr() const { return mMouseSgr; }
        bool paste() const { return mPaste; }
        const std::string &title() const { return mTitle; }
        unsigned bells() const { return mBells; }
        /** The text of a row without the empty end, for a test. */
        std::string text(int row) const;

        /** An answer the program asked for ("where is the cursor?"). Null: nobody answers. */
        std::function<void(const std::string &)> onReply;

    private:
        struct Pen { Ink fg = 0, bg = 0; uint16_t look = 0; };
        struct Saved { int x = 0, y = 0; Pen pen; bool origin = false, line[2] = {false, false}; int set = 0; };

        void put(uint32_t cp);
        void control(uint8_t c);
        void escape(char c);
        void csi(char final);
        void osc();
        void sgr();
        void mode(int n, bool on, bool priv);
        Cell blank() const { Cell c; c.bg = mPen.bg; return c; }
        Line emptyLine() const { return Line((size_t)mCols, blank()); }
        void erase(int y, int from, int to);
        void lineFeed();
        void up(int n);
        void down(int n);
        void moveTo(int x, int y);
        void save();
        void restore();
        void alternateScreen(bool on);
        void clearAll();
        void reply(const std::string &s) { if (onReply) onReply(s); }
        int arg(size_t i, int otherwise) const { return i < mArgs.size() && mArgs[i][0] > 0 ? mArgs[i][0] : otherwise; }

        int mCols, mRows;
        std::vector<Line> mLines, mOther;
        std::deque<Line> mKept;
        long mScrolledUp = 0;
        int mX = 0, mY = 0, mTop = 0, mBottom = 0;  // the scrolling region, both inside
        Pen mPen;
        Saved mSaved[2];
        bool mAlternate = false, mCursorShown = true, mCursorKeys = false, mOrigin = false, mWrap = true, mInsert = false, mMouseSgr = false, mPaste = false, mNewLine = false;
        int mMouse = 0;
        bool mDrawing[2] = {false, false};
        int mSet = 0;
        std::vector<bool> mTabs;
        uint32_t mLast = 0;
        std::string mTitle;
        unsigned mBells = 0;

        enum class At { Ground, Escape, Between, Csi, String, StringEscape } mAt = At::Ground;
        char mBetween = 0, mPrivate = 0, mString = 0;
        std::vector<std::vector<int>> mArgs;
        std::string mText;
        uint32_t mPartial = 0;
        int mWant = 0;
    };
}
}
