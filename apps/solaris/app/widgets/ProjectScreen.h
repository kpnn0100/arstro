/*
 *  solaris_ui — ProjectScreen: the song (R-UI-3, R-BROWSE-3, R-LANE-1).
 *
 *  The SongBar on top; the Browser on the left; the Timeline in the centre with the MixerDock docked
 *  under it (R-UI-3: docked, not a screen of its own, so a clip and its strip are in view together).
 *  The dock's height is the view's: its top edge dragged follows the pointer; its chevron folds it
 *  down to its tab bar and back, eased; and it gives way before the lanes do — the lanes keep at
 *  least `kLanesFloor`, so a short window shrinks the dock (eased) rather than the lanes to nothing.
 *
 *  This class owns what crosses widgets: a DRAG from the browser to the lanes. The browser reports
 *  the pointer; this asks the timeline what lies under it (a lane, a beat — or below the last lane:
 *  a new one), shows the timeline's drop hint and a ghost of the item over everything, and on
 *  release turns the drop into ONE command line (R-BROWSE-3):
 *
 *    a sample      → `clip add --src "<file>" --at <beat> [--lane <ln>]`  (its own strip, R-MIX-2)
 *    an instrument → `clip add --instrument <type> --at <beat> --length 4 [--lane <ln>]`
 *    an effect     → said: it goes on a strip's rack (the dock's "+ Effect")
 *
 *  A double-click in the browser does the same at the playhead, on a new lane.
 */
#pragma once
#include "../Theme.h"
#include "AppModel.h"
#include "Browser.h"
#include "widgets/AgentPanel.h" // cosmo's, compiled in place (R-AGENT-4)
#include "FloatWindow.h"
#include "MixerDock.h"
#include "SongBar.h"
#include "SessionView.h"
#include "Timeline.h"
#include <functional>
#include <memory>

namespace arstro
{
namespace solaris_ui
{
    class ProjectScreen : public artboard::Segment
    {
    public:
        ProjectScreen();
        void bind(const solaris::AppModel &m);
        std::vector<solaris::StripModel> mModelStrips; // R-LANE-5: the strips, for a track header's instrument
        void layout();
        SongBar &bar() { return *mBar; }
        Browser &browser() { return *mBrowser; }
        Timeline &timeline() { return *mTimeline; }
        /** R-UI-14: the pointer's shape at a world point — a resize in hand first (wherever the pointer is), then the
         *  window over the point, then the dock's top edge, then the lanes. */
        Cursor cursorAt(const artboard::Point &world) const;
        MixerDock &dock() { return *mDock; }
        /** Frames wanted beyond the App's after-input window (D-32): the lanes' and the dock's longer animations. */
        bool wantsFrames() const;
        WindowLayer &windows() { return *mWindows; }
        /** A right-click, offered before anyone else: a window's parameter row takes it (R-WIN-3). */
        bool contextClick(artboard::Point world) { return mWindows->contextClick(world); }
        static constexpr double kLanesFloor = 130.0;  // space::u(40): the lanes never shrink below this
        /** R-UI-3 (amended 2026-11-17): until its top edge is dragged the dock is min(kDockMost, kDockShare × the window's
         *  height) — 429 px left three lanes at 1024 × 640; dragged, it is the user's height. */
        static constexpr double kDockMost = 429.0;    // space::u(132)
        static constexpr double kDockShare = 0.45;
        bool dockDragged() const { return mDockDragged; }
        double dockHeight() const { return mDockH.value(); } // LIVE
        void setDockOpen(bool open) { mDockOpen = open; }
        bool dockOpen() const { return mDockOpen; }
        /** R-LAUNCH-1: View › Session — the grid cross-fades into the lanes' place, and back. */
        void setSessionOpen(bool open) { mSessionOpen = open; }
        bool sessionOpen() const { return mSessionOpen; }
        double sessionAmount() const { return mSessionAmt.value(); } // LIVE: 0 the lanes … 1 the grid
        SessionView &session() { return *mSession; }
        /** View › Browser: the left panel folds away (its width eased) and comes back. */
        void setBrowserOpen(bool open) { mBrowserOpen = open; }
        bool browserOpen() const { return mBrowserOpen; }
        double browserWidth() const { return mBrowserW.value(); } // LIVE
        /** R-AGENT-4: the user's agent, docked on the right. Closed until View › Agent; folds by its
         *  WIDTH like the browser, and everything left of it reads the live width. */
        static constexpr double kAgentW = 324.0;
        arstro::cosmo_v2::AgentPanel &agent() { return *mAgent; }
        void setAgentOpen(bool open) { mAgentOpen = open; }
        bool agentOpen() const { return mAgentOpen; }
        double agentWidth() const { return mAgentW.value(); } // LIVE
        /** The pointer is down somewhere: a gesture in flight outranks the model (the device panel). */
        void setInteracting(bool on) { mInteracting = on; }

        /** Dispatch a line; true when the service took it (the App's dispatch, which toasts a refusal). */
        std::function<bool(const std::string &line)> onCommand;
        std::function<void(const std::string &)> onNotice;
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> onMenu;
        /** R-DEV-10: this machine's audio devices as they are NOW (`devices list`, then the model's) — for a menu of them. */
        std::function<std::vector<solaris::DeviceInfo>()> onDevices;
        std::function<void(const std::string &current, artboard::Point world, std::function<void(const std::string &)> done)> onRename;
        /** A text for the host's clipboard (R-UI-11): an address, a value, an id — the App hands it to the host. */
        std::function<void(const std::string &text)> onCopy;
        /** View › Show IDs (R-UI-11): the model's `settings.showIds`, EASED here once for every widget that draws ids. */
        double idsAmount() const { return mIds.value(); }

        /** The ghost's live opacity (a test tells a fade from a cut). */
        double ghostAmount() const { return mGhost.value(); }

        void advance(double nowMs) override;
        /** R-BROWSE-5: files dropped from OUTSIDE the app at `world` — each audio file (and each .mid) one `clip add` /
         *  `pattern import` line, as the browser's own drop: on the lanes at the pointer's beat (the first on the lane
         *  under it, the others each a new lane), anywhere else at the playhead on a new lane. Returns how many it
         *  took; `refused` gets the names it could not use. */
        int dropFiles(const std::vector<std::string> &paths, const artboard::Point &world, std::vector<std::string> *refused = nullptr);

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        void onOverlay(artboard::IRenderTarget &t) const override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        bool place(const Browser::Item &item, double beat, int row);
        bool overLanes(const artboard::Point &world, double &beat, int &row) const;
        double dockTarget() const;

        std::shared_ptr<SongBar> mBar;
        std::shared_ptr<Browser> mBrowser;
        std::shared_ptr<Timeline> mTimeline;
        std::shared_ptr<SessionView> mSession; // R-LAUNCH-1
        bool mSessionOpen = false, mSessionLast = false;
        artboard::AnimatedProperty mSessionAmt{0.0};
        std::shared_ptr<MixerDock> mDock;
        std::shared_ptr<WindowLayer> mWindows;
        double mDockWant = kDockMost;      // what the user last dragged it to (in force once mDockDragged)
        bool mDockDragged = false;         // R-UI-3 amended: until then the dock is its share of the window
        bool mDockOpen = true, mDockInit = false, mInteracting = false;
        double mDockLast = 0.0;
        artboard::AnimatedProperty mDockH{0.0};
        bool mBrowserOpen = true, mBrowserInit = false, mBrowserLast = true;
        artboard::AnimatedProperty mBrowserW{0.0};
        std::shared_ptr<arstro::cosmo_v2::AgentPanel> mAgent;
        bool mAgentOpen = false, mAgentInit = false, mAgentLast = false;
        artboard::AnimatedProperty mAgentW{0.0};
        double mNowMs = 0.0, mPosition = 0.0;
        artboard::AnimatedProperty mIds{0.0};
        bool mIdsWant = false, mIdsLast = false, mIdsInit = false;
        artboard::AnimatedProperty mGhost{0.0};
        bool mGhostWanted = false;
        artboard::Point mGhostAt{0, 0};
        std::string mGhostLabel;
    };
}
}
