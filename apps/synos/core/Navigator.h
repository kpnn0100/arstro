/*
 *  synos-shell — Navigator: the system gestures (R-GEST-1..6).
 *
 *  The one place that decides whether a touch belongs to the system or to whatever is under the
 *  finger. It lives in the core, not in a view, because a second front end would otherwise have
 *  to re-derive "how far is far enough to go home" and would answer differently.
 *
 *  A press in an edge zone is only a CANDIDATE: it is still delivered to the app, exactly as a
 *  tap there must be. Once the finger has travelled past the slop in the gesture's direction
 *  the Navigator CLAIMS the touch; the host then cancels it in the app and every later sample
 *  is the system's. That is Android's contract, and it is what keeps the bottom 24dp of an app
 *  tappable.
 *
 *  Pure: no clock of its own (time arrives on each sample), no model access. The service feeds
 *  it and applies the result.
 */
#pragma once
#include "Model.h"
#include <vector>

namespace arstro
{
namespace shell
{
    struct TouchSample
    {
        enum class Kind { Down, Move, Up, Cancel };
        Kind kind = Kind::Down;
        double x = 0.0, y = 0.0;  // dp
        double tMs = 0.0;
    };

    /** The thresholds, named so the API document and the tests read the same numbers (dp, dp/s). */
    namespace gesture
    {
        constexpr double kBottomZone = 24.0;    // press here to start Home
        constexpr double kSideZone = 20.0;      // press here (inside an app) to start Back
        constexpr double kTopZone = 32.0;       // press here to pull the shade down
        constexpr double kShadeCloseZone = 72.0;// with the shade open: press here to push it up
        constexpr double kSlop = 10.0;          // travel before a candidate is claimed
        constexpr double kBackCommit = 56.0;    // sideways travel that means Back
        constexpr double kMinTravel = 28.0;     // less than this is never a decision
        constexpr double kFlingSpeed = 700.0;   // upward speed that means Home from an app
        constexpr double kRecentsFraction = 0.12;  // of the screen height: pause here for Recents
        constexpr double kHomeFraction = 0.45;     // of the screen height: this far is Home anyway
        constexpr double kShadeCommit = 0.4;       // of the shade travel
        constexpr double kShadeFling = 500.0;
        constexpr double kVelocityWindowMs = 90.0;
        constexpr double kLeaveHoldMs = 600.0;  // Live mode: rest on the bottom bar this long to leave an app
        constexpr double kLeaveDrift = 24.0;    // ... without moving further than this
        constexpr double kUnlockCommit = 0.3;   // of the travel that lifts the lock screen
        constexpr double kShadeHandle = 40.0;   // the strip at an open panel's lower end that a finger pushes up
    }

    /** What the screen is showing when a finger lands: it decides which gestures exist. */
    struct SystemState
    {
        NavState nav = NavState::Home;
        bool shadeOpen = false, live = false, locked = false;
        bool modal = false;        // a dialog is open: nothing under it can be reached
        bool held = false;         // the finger is choosing a letter: the rest of this press is no gesture
        double shadeExtent = 0;    // dp; 0 = the whole screen
        double w = 0, h = 0;       // the screen, dp
    };

    class Navigator
    {
    public:
        struct Feed
        {
            bool claimedNow = false;  // this sample turned a candidate into a system gesture
            bool consumed = false;    // the sample belongs to the system; do not deliver it
            bool ended = false;       // the gesture finished on this sample
            GestureResult result = GestureResult::Cancelled;
        };

        Feed feed(const TouchSample &s, const SystemState &state);
        /** Time passed with no new sample. Only a hold can end on it: a resting finger sends nothing. */
        Feed tick(double tMs);

        const GestureModel &gesture() const { return mGesture; }
        bool active() const { return mGesture.kind != GestureKind::None; }

    private:
        GestureResult decide(double w, double h) const;
        void velocity(double &vx, double &vy) const;
        /** The Leave hold at `tMs`: fills `out` when it is complete. */
        void hold(double tMs, Feed &out);
        void finish();

        GestureKind mCandidate = GestureKind::None;
        GestureModel mGesture;
        NavState mNavAtDown = NavState::Home;
        int mEdge = 0;
        double mDownX = 0.0, mDownY = 0.0;
        double mDownT = 0.0;
        bool mPressed = false;
        bool mSwallow = false;  // the gesture is over and the finger still down: the rest is the system's too
        bool mDrifted = false;  // Leave: the finger moved away, so this press cannot complete
        std::vector<TouchSample> mSamples;  // the recent window, for the release velocity
    };
}
}
