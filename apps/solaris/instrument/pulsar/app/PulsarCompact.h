/*
 *  Pulsar — the COMPACT layout (P-UI-10): the instrument on a small touch screen, 800 × 480.
 *
 *  The user's pick (2026-12-03) of four proposals (`docs/compact-options.html`): B "Perform" — and "remove the piano, for
 *  small touch screen there will be midi connect to it". So there is NO keybed and there are no wheels here: the notes,
 *  the bend and the modulation come from a MIDI keyboard. What the screen holds:
 *
 *    the bar     PULSAR · the preset between two steps (its name opens the browser) · PLAY · EDIT · the level · a gear
 *    PLAY        a touch pad — cutoff across, resonance up — and eight large knobs: what a player reaches for
 *    EDIT        every parameter of the registry, a module at a time: eight tabs along the bottom, the tab's groups in
 *                a row under the bar, the group's switches and knobs filling the screen
 *    the browser the folders at the left, the folder's presets at the right (dragged to scroll), Save and Save As New
 *    the gear    Layout — Full · Compact, and the tempo
 *
 *  Sized for a finger: nothing pressed is under 40 px, a knob is turned by dragging up or down ANYWHERE on its cell (a
 *  second tap within a moment sets it back to its default), a long choice is a display with a step either side that is
 *  also dragged sideways. Generated from the registry (law 2): a parameter the library adds tomorrow is a knob in its
 *  group with no code here; only the grouping of the groups into tabs is a table (`kGroups`), and a group it does not
 *  name lands on a last tab, MORE.
 *
 *  Platform-free, as PulsarApp is. It keeps no sound and no preset of its own: values are the engine's, the presets the
 *  deck's (so the preset playing stays when the layout changes). Drawn at 800 × 480 scaled to the window, centred.
 */
#pragma once
#include "PulsarEngine.h"
#include "pulsar/face/PulsarDeck.h"
#include <functional>
#include <string>
#include <vector>

namespace arstro
{
namespace pulsar
{
    /** The gear's sheet, the same in either layout: Layout — Full · Compact, and the tempo. */
    class LayoutSheet
    {
    public:
        static constexpr double kW = 312.0, kH = 160.0;
        bool open() const { return mOpen; }
        void setOpen(bool open) { mOpen = open; }
        double amount() const { return mFade.value(); }
        /** Its top right corner and its scale (1 in the full window). */
        void place(double right, double top, double k) { mRight = right; mTop = top; mK = k; }
        artboard::Rect rect() const;
        artboard::Rect layoutKey(int which) const;  // 0 Full · 1 Compact
        artboard::Rect tempoKey(int dir) const;     // −1 slower · +1 faster
        /** A press while it is open: 0 Full, 1 Compact, 2 slower, 3 faster, 4 inside (nothing), −1 outside (it shuts). */
        int press(const artboard::Point &p);
        void render(artboard::IRenderTarget &t, double nowMs, bool compactNow, double bpm);

    private:
        bool mOpen = false, mLast = false;
        artboard::AnimatedProperty mFade{0.0};
        double mRight = 0.0, mTop = 0.0, mK = 1.0;
    };
    /** A gear, drawn (no font has one): `lit` 0 … 1. */
    void drawGear(artboard::IRenderTarget &t, const artboard::Rect &r, double lit);

    class PulsarCompact
    {
    public:
        static constexpr double kDesignW = 800.0, kDesignH = 480.0;
        enum Screen { Play = 0, Edit = 1 };

        PulsarCompact(PulsarEngine &engine, solaris_ui::PulsarDeck &deck);
        void setSize(double w, double h);
        /** kind 0 press, 1 move, 2 release. */
        void pointer(int kind, double x, double y, int button, double timeMs);
        void wheel(double x, double y, double notches);
        void render(artboard::IRenderTarget &t, double nowMs);
        /** The gear's choices are the owner's to carry out. */
        std::function<void(bool compact)> onLayout;

        // ── what a test aims at and reads (window coordinates) ──
        double scale() const { return mK; }
        int screen() const { return mScreen.next >= 0 ? mScreen.next : mScreen.cur; }   // where it is, or is going
        void setScreen(int s);
        double screenAmount() const { return mScreen.fade.value(); }                    // LIVE: the content's opacity
        artboard::Rect screenKey(int which) const;       // 0 PLAY · 1 EDIT
        artboard::Rect presetKey(int dir) const;         // −1 previous · 0 the name · +1 next
        artboard::Rect gearRect() const;
        LayoutSheet &sheet() { return mSheet; }
        // PLAY
        artboard::Rect padRect() const;                  // the surface a finger moves on
        artboard::Point padDot() const;                  // LIVE: where its light is drawn
        static constexpr int kPlayKnobs = 8;
        artboard::Rect playKnobRect(int i) const;
        std::string playKnobParam(int i) const;
        double playKnobTurn(int i) const;                // LIVE 0 … 1
        // EDIT
        int tabCount() const { return (int)mTabs.size(); }
        std::string tabTitle(int k) const { return mTabs[(size_t)k].title; }
        artboard::Rect tabRect(int k) const;
        int tab() const { return mPageTab; }
        int groupCount() const { return (int)mTabs[(size_t)mPageTab].groups.size(); }   // of the tab shown
        std::string groupPrefix(int g) const;
        artboard::Rect groupRect(int g) const;
        int group() const { return mPageGroup; }
        void showGroup(int tab, int group, bool eased = true);
        double pageAmount() const { return mPage.fade.value(); }
        int controlCount() const { return (int)mCtls.size(); }
        std::string controlParam(int i) const;
        int controlIndex(const std::string &param) const;   // on the page shown; −1
        bool controlIsKnob(int i) const { return mCtls[(size_t)i].kind == Ctl::Knob; }
        bool controlIsStep(int i) const { return mCtls[(size_t)i].kind == Ctl::Step; }
        artboard::Rect controlRect(int i) const;         // the whole cell
        artboard::Rect choiceRect(int i, int choice) const;  // a switch's key
        artboard::Rect stepRect(int i, int dir) const;   // a long choice's −1 / +1
        double knobTurn(const std::string &param) const; // LIVE 0 … 1
        // the browser
        bool browserOpen() const { return mBrowser; }
        void openBrowser(bool open);
        double browserAmount() const { return mBrowserFade.value(); }
        int category() const { return mCat; }
        artboard::Rect categoryRect(int k) const;
        artboard::Rect presetRowRect(int row) const;
        std::string presetRowName(int row) const;
        artboard::Rect saveRect(int which) const;        // 0 Save · 1 Save As New
        artboard::Rect listRect() const;

    private:
        struct Group { std::string prefix, name; std::vector<int> params; int power = -1; };
        struct Tab { std::string title; std::vector<int> groups; };
        struct Ctl
        {
            enum Kind { Knob, Keys, Step } kind = Knob;
            int param = 0;
            double x = 0, y = 0, w = 0, h = 0, keyW = 0;   // design units
        };
        struct PlayKnob { const char *label; int param = -1, on = -1; };
        /** One thing shown at a time, changed through its opacity: the one leaving fades out, the one arriving in. */
        struct Swap
        {
            int cur = 0, next = -1;
            artboard::AnimatedProperty fade{1.0};
            bool leaving = false;
            void to(int n, double nowMs, bool eased);
            bool update(double nowMs);                  // true the frame `cur` became `next`
        };
        enum class Hold { None, PlayKnob, Knob, Pad, Step, List };

        artboard::Rect D(double x, double y, double w, double h) const { return artboard::Rect{mOx + x * mK, mOy + y * mK, w * mK, h * mK}; }
        double u(double v) const { return v * mK; }
        const ParamSpec &spec(int p) const { return mEngine.type().params[(size_t)p]; }
        double turnOf(int p) const;                      // the engine's value as a knob's turn
        void setTurn(int p, double turn);
        double playTurn(int i) const;
        void setPlayTurn(int i, double turn);
        std::string text(int p, double turn) const;      // a knob's readout at a turn
        void layoutPage();
        void follow(double nowMs);                       // every drawn value toward the engine's, eased
        std::vector<int> rows() const { return mDeck.presetsIn(mCat); }
        double listMax() const;
        void saveAsNew();
        void bar(artboard::IRenderTarget &t);
        void play(artboard::IRenderTarget &t);
        void edit(artboard::IRenderTarget &t);
        void browser(artboard::IRenderTarget &t);

        PulsarEngine &mEngine;
        solaris_ui::PulsarDeck &mDeck;
        double mW = kDesignW, mH = kDesignH, mK = 1.0, mOx = 0.0, mOy = 0.0, mNowMs = 0.0;
        std::vector<Group> mGroups;
        std::vector<Tab> mTabs;
        Swap mScreen, mPage;                             // mPage's key: tab * 100 + group
        int mPageTab = 0, mPageGroup = 0;
        std::vector<int> mTabGroup;                      // the group last shown, per tab
        std::vector<Ctl> mCtls;
        std::vector<artboard::AnimatedProperty> mShown;  // per parameter: a knob's turn, a choice's index
        std::vector<double> mGoal;
        PlayKnob mPlay[kPlayKnobs];
        artboard::AnimatedProperty mPlayShown[kPlayKnobs], mPadX{0.0}, mPadY{0.0}, mTabAt{0.0};
        double mMeter = 0.0, mMeterMs = 0.0;
        int mTabGoal = -1;
        double mPlayGoal[kPlayKnobs] = {}, mPadGoalX = -1.0, mPadGoalY = -1.0;
        int mCutoff = -1, mRes = -1, mFilterMode = -1;
        Hold mHold = Hold::None;
        int mHeld = -1;                                  // a play knob, a control, or a parameter
        double mPressX = 0.0, mPressY = 0.0, mPressTurn = 0.0, mPressScroll = 0.0;
        int mPressChoice = 0, mLastTap = -1;
        double mLastTapMs = -1e9;
        bool mMoved = false;
        LayoutSheet mSheet;
        bool mBrowser = false, mBrowserLast = false;
        artboard::AnimatedProperty mBrowserFade{0.0};
        int mCat = 0;
        double mListScroll = 0.0;                        // design units
    };
}
}
