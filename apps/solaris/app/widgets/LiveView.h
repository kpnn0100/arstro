/*
 *  solaris_ui — LiveView: Live acoustic (R-LIVE-4): what a player needs on a small screen while playing, nothing else.
 *  No clock, no tempo, no song map.
 *
 *  A bar (the mode's chip, CPU, Panic, the side panel's two tabs); a row for each of the model's `liveLines` — its colour,
 *  its name and what feeds it, its level, its numbers (`pins`), Mute; and along the bottom, the largest thing there, the
 *  song's macros as pads over its macro knobs as dials. A number that moves — whoever moved it — lights for two seconds.
 *  The side panel is the user's agent (the way to change what the screen has no room for) or the monitor (every level,
 *  the MIDI ports, the devices, loudness, delay, dropouts); on a window under kNarrow it slides over the rows.
 *
 *  Every control is ONE command line; which rows, which numbers and which scene is in force are the model's answers.
 *  Each target is 44 px or more, each word 11 px or more. The mode is the window's, never the song's.
 */
#pragma once
#include "AppModel.h"
#include "../A11y.h"
#include "LiveText.h"
#include "widgets/AgentPanel.h" // cosmo's, compiled in place (R-AGENT-4)
#include "../../../cosmo/widgets/ContextMenu.h"
#include "../../../cosmo/widgets/HoverFade.h"
#include "../../../interstellar/app/widgets/EasedScroll.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class LiveView : public artboard::Segment
    {
    public:
        static constexpr double kMinW = 800.0, kMinH = 480.0;
        static constexpr double kBarH = 48.0, kNarrow = 960.0, kTarget = 44.0;
        static constexpr double kHotMs = 2000.0;       // how long a moved number stays lit
        static constexpr double kAgentScale = 1.25;    // the agent's panel, drawn for a finger
        enum Part { kMode = 1, kPanic, kAgentTab, kMonitorTab, kLine, kNumber, kMute, kPad, kKnob, kMenuRow, kAsk };

        LiveView();
        /** The song as it is — when the model's revision moved. */
        void bind(const solaris::AppModel &m);
        /** What sounds now — every frame. */
        void live(const solaris::AppModel &m, double nowMs);
        void layout();
        void advance(double nowMs) override;
        /** Whether a frame drawn now would differ from the last. */
        bool wantsFrames(const solaris::AppModel &m, double nowMs) const;
        /** 1 … 6: the pads. True when it took the key. */
        bool pressKey(int keyCode);
        /** Escape: an open mode menu closes. */
        bool dismiss();
        void accessibles(std::vector<A11yNode> &out);

        arstro::cosmo_v2::AgentPanel &agent() { return *mAgent; }
        bool agentShown() const { return mSideOpen && mTab == 0; }

        std::function<bool(const std::string &line)> onCommand;
        std::function<void(const std::string &)> onNotice;
        std::function<void(const std::string &)> onAsk;     // a sentence for the agent
        std::function<void()> onEdit;                       // back to the full window
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> onMenu;
        std::function<void(const std::string &current, artboard::Point world, std::function<void(const std::string &)> done)> onRename;
        std::function<void(const std::string &text)> onCopy;

        // what a test aims at and reads (local, from the last paint; LIVE values)
        artboard::Rect rectOf(Part part, const std::string &id = std::string()) const;
        double sideAmount() const { return mSide.value(); }
        double tabAmount() const { return mTabAmt.value(); }
        double openAmount(const std::string &strip) const;   // a row's height, as drawn
        double hot(const std::string &address) const;        // how lit a number is, 0 … 1
        double numberShown(const std::string &address) const;
        double turned(const std::string &knob) const;
        double padLit(const std::string &macro) const;
        double padFlash(const std::string &macro) const;
        double level(const std::string &strip) const;        // "" the master
        const std::string &openLine() const { return mOpen; }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        void onOverlay(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        struct Number
        {
            solaris::PinModel m;
            LiveText name;
            LiveAmount now, hot, shown;
            double last = 0.0, hotAt = -1e9;
            bool seen = false, leaving = false;
        };
        struct Row
        {
            solaris::StripModel m;
            std::vector<Number> numbers;
            LiveText name, sub, mute;
            LiveAmount h, off, lines;
            double level = 0.0;
            bool leaving = false;
        };
        /** A pad's or a dial's place: it travels there when the others make room, and fades in and out. */
        struct Cell
        {
            LiveAmount x, y, w, h, a;
            bool leaving = false;
            artboard::Rect rect() const { return artboard::Rect{x.value(), y.value(), w.value(), h.value()}; }
        };
        struct Pad : Cell
        {
            solaris::MacroModel m;
            LiveText name, does, first, more, key; // what it does: in one line; in two where the pad is tall
            LiveAmount lit, rest, flash;
            long long runs = 0;
            bool fired = false;
        };
        struct Dial : Cell
        {
            solaris::KnobModel m;
            LiveText name, moves;
            LiveAmount turn;
        };
        struct Port { std::string name; long long messages = 0; double at = -1e9; bool on = true, connected = false; LiveAmount lit; };
        struct Hit { Part part; std::string id; artboard::Rect r; };

        bool send(const std::string &line) const { return onCommand && onCommand(line); }
        const Hit *hitAt(const artboard::Point &p) const;
        int hoverOf(const Hit &h) const;
        double liveOf(const std::string &address, double own) const;
        double macH() const;
        artboard::Rect padArea() const;
        artboard::Rect dialArea() const;
        double sideW() const;
        double linesW() const;                                // the rows' width: the panel pushes them, or covers them
        bool narrow() const { return width.value() < kNarrow; }
        void showTab(int tab);
        void openNumber(const std::string &address, const artboard::Point &world) const;
        void flush(double nowMs, bool now);
        void paintBar(artboard::IRenderTarget &t) const;
        void paintRows(artboard::IRenderTarget &t) const;
        void paintSide(artboard::IRenderTarget &t) const;
        void paintMonitor(artboard::IRenderTarget &t, const artboard::Rect &r, double a) const;
        void paintMacros(artboard::IRenderTarget &t) const;
        double hit(Part part, const std::string &id, const artboard::Rect &r, const artboard::Rect &within, bool live = true) const;

        std::shared_ptr<arstro::cosmo_v2::AgentPanel> mAgent;
        std::vector<solaris::BindingModel> mBindings;
        std::vector<std::pair<std::string, std::string>> mKnobNames;
        std::vector<Row> mRows;
        std::vector<Pad> mPads;
        std::vector<Dial> mDials;
        std::vector<Port> mPorts;
        std::vector<std::pair<std::string, std::string>> mInputs; // each input line and its port's name
        std::vector<std::string> mAsks;                           // sentences the agent can be sent with one tap
        std::string mOpen, mSong, mOut;
        bool mPlaced = false, mBusy = true, mSideOpen = true, mSideInit = false, mWasNarrow = false, mMenuOpen = false, mAgentReady = false;
        int mTab = 0;
        double mWasW = 0.0, mWasH = 0.0;
        mutable double mMonitorH = 0.0; // measured as it is painted: what its scroll ends at
        LiveAmount mSide, mTabAmt, mMenu, mEmptyRows, mEmptyPads, mEmptyDials, mAskAmt, mMaster, mCpu;
        double mMasterLevel = 0.0, mLiveMs = -1e9, mReadMs = -1e9;
        // read twice a second, so the figures can be read
        double mCpuNow = 0.0, mLufs = -144.0, mDelay = 0.0;
        std::map<std::string, double> mInputDb;
        long long mXruns = -1;
        cosmo_v2::HoverFade mHover;
        interstellar_v1::EasedScroll mScroll, mPadScroll, mDialScroll, mMonScroll;
        mutable std::vector<Hit> mHits;
        // the dial under the hand: it follows every move; its line goes at most once a frame's time, the newest only
        std::string mHeld;
        double mHeldAt = 0.0, mHeldFrom = 0.0, mHeldY = 0.0, mSentMs = -1e9;
        bool mUnsent = false, mDragged = false;
        int mDragScroll = 0; // the region a drag scrolls: 1 the rows, 2 the pads, 3 the dials, 4 the monitor
        double mDragY = 0.0;
    };
}
}
