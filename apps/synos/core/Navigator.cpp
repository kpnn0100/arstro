#include "Navigator.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace shell
{
    void Navigator::velocity(double &vx, double &vy) const
    {
        vx = vy = 0.0;
        if (mSamples.size() < 2) return;
        const TouchSample &last = mSamples.back();
        // The oldest sample still inside the window: a finger that stopped before lifting has
        // only near-identical samples in it, so its speed reads as zero — which is exactly how
        // "pause, then lift" is told from "flick".
        const TouchSample *first = &last;
        for (auto it = mSamples.rbegin(); it != mSamples.rend(); ++it)
        {
            if (last.tMs - it->tMs > gesture::kVelocityWindowMs) break;
            first = &*it;
        }
        const double dt = (last.tMs - first->tMs) / 1000.0;
        if (dt <= 1e-4) return;
        vx = (last.x - first->x) / dt;
        vy = (last.y - first->y) / dt;
    }

    GestureResult Navigator::decide(double w, double h) const
    {
        (void)w;
        double vx, vy;
        velocity(vx, vy);
        const double up = -mGesture.dy;
        switch (mGesture.kind)
        {
        case GestureKind::Home:
            if (up < gesture::kMinTravel) return GestureResult::Cancelled;
            if (mNavAtDown == NavState::Home) return GestureResult::Recents;  // nothing to go home from
            if (mNavAtDown == NavState::Recents) return GestureResult::Home;
            if (-vy > gesture::kFlingSpeed) return GestureResult::Home;
            if (up > h * gesture::kHomeFraction) return GestureResult::Home;
            if (up > h * gesture::kRecentsFraction) return GestureResult::Recents;
            return GestureResult::Cancelled;
        case GestureKind::Back:
            return std::fabs(mGesture.dx) >= gesture::kBackCommit ? GestureResult::Back
                                                                  : GestureResult::Cancelled;
        case GestureKind::ShadeOpen:
            if (vy > gesture::kShadeFling) return GestureResult::ShadeOpened;
            if (vy < -gesture::kShadeFling) return GestureResult::Cancelled;
            return mGesture.progress >= gesture::kShadeCommit ? GestureResult::ShadeOpened
                                                              : GestureResult::Cancelled;
        case GestureKind::ShadeClose:
            if (-vy > gesture::kShadeFling) return GestureResult::ShadeClosed;
            if (vy > gesture::kShadeFling) return GestureResult::Cancelled;
            return mGesture.progress >= gesture::kShadeCommit ? GestureResult::ShadeClosed
                                                              : GestureResult::Cancelled;
        case GestureKind::Unlock:
            // A tap opens it as well as a swipe: with no code to enter, the lock only guards
            // against a sleeve, and a sleeve drags sideways or down.
            if (std::hypot(mGesture.dx, mGesture.dy) < gesture::kSlop) return GestureResult::Unlocked;
            if (-vy > gesture::kShadeFling) return GestureResult::Unlocked;
            if (vy > gesture::kShadeFling) return GestureResult::Cancelled;
            return mGesture.progress >= gesture::kUnlockCommit ? GestureResult::Unlocked : GestureResult::Cancelled;
        default:
            return GestureResult::Cancelled;
        }
    }

    void Navigator::finish()
    {
        mPressed = false;
        mCandidate = GestureKind::None;
        mGesture = GestureModel{};
        mSamples.clear();
    }

    void Navigator::hold(double tMs, Feed &out)
    {
        mGesture.progress = mDrifted ? 0.0 : std::clamp((tMs - mDownT) / gesture::kLeaveHoldMs, 0.0, 1.0);
        mGesture.hint = mGesture.progress >= 1.0 ? GestureResult::Home : GestureResult::Cancelled;
        if (mGesture.progress < 1.0) return;
        out.ended = true;
        out.result = GestureResult::Home;
        finish();
        mSwallow = true;  // the finger is still down, and Home must not get the end of this press
    }

    Navigator::Feed Navigator::tick(double tMs)
    {
        Feed out;
        if (mGesture.kind == GestureKind::Leave)
        {
            out.consumed = true;
            hold(tMs, out);
        }
        return out;
    }

    Navigator::Feed Navigator::feed(const TouchSample &s, const SystemState &state)
    {
        const NavState nav = state.nav;
        const double w = state.w, h = state.h;
        Feed out;
        if (s.kind == TouchSample::Kind::Down)
        {
            mPressed = true;
            mDownX = s.x;
            mDownY = s.y;
            mNavAtDown = nav;
            mSamples.clear();
            mSamples.push_back(s);
            mGesture = GestureModel{};
            mEdge = 0;
            mDownT = s.tMs;
            mSwallow = mDrifted = false;
            // Two presses belong to the system from the first sample, because nothing under them may
            // have it: any press on the lock screen, and Live mode's bottom bar inside an app.
            const bool leave = !state.locked && !state.modal && state.live && !state.shadeOpen &&
                               nav == NavState::App && s.y >= h - gesture::kBottomZone;
            if (state.locked || leave)
            {
                mCandidate = GestureKind::None;
                mGesture.kind = leave ? GestureKind::Leave : GestureKind::Unlock;
                mGesture.startX = s.x;
                mGesture.startY = s.y;
                out.claimedNow = out.consumed = true;
                return out;
            }
            if (state.modal) { mCandidate = GestureKind::None; return out; }
            // One candidate per press, most specific zone first. The shade outranks the rest
            // while it is open: it covers the whole screen, so nothing under it may be reached.
            if (state.shadeOpen)
            {
                double from = h - gesture::kShadeCloseZone;
                if (state.shadeExtent > 0.0) from = std::min(from, state.shadeExtent - gesture::kShadeHandle);
                mCandidate = s.y >= from ? GestureKind::ShadeClose : GestureKind::None;
            }
            else if (s.y <= gesture::kTopZone)
                mCandidate = GestureKind::ShadeOpen;
            else if (s.y >= h - gesture::kBottomZone)
                mCandidate = GestureKind::Home;
            else if (nav == NavState::App && (s.x <= gesture::kSideZone || s.x >= w - gesture::kSideZone))
            {
                mCandidate = GestureKind::Back;
                mEdge = s.x <= gesture::kSideZone ? -1 : 1;
            }
            else
                mCandidate = GestureKind::None;
            return out;
        }
        if (mSwallow)
        {
            out.consumed = true;
            if (s.kind == TouchSample::Kind::Up || s.kind == TouchSample::Kind::Cancel) mSwallow = false;
            return out;
        }
        if (!mPressed) return out;
        if (state.held && mGesture.kind == GestureKind::None) mCandidate = GestureKind::None;

        mSamples.push_back(s);
        if (mSamples.size() > 64) mSamples.erase(mSamples.begin());
        const double dx = s.x - mDownX, dy = s.y - mDownY;

        if (mGesture.kind == GestureKind::None && mCandidate != GestureKind::None &&
            s.kind == TouchSample::Kind::Move)
        {
            // Claim only on travel in the gesture's own direction, and only when that direction
            // dominates — a sideways scroll that starts on the bottom edge stays the app's.
            bool claim = false;
            switch (mCandidate)
            {
            case GestureKind::Home:
            case GestureKind::ShadeClose: claim = -dy > gesture::kSlop && -dy > std::fabs(dx); break;
            case GestureKind::ShadeOpen: claim = dy > gesture::kSlop && dy > std::fabs(dx); break;
            case GestureKind::Back: claim = dx * -mEdge > gesture::kSlop && std::fabs(dx) > std::fabs(dy); break;
            default: break;
            }
            if (claim)
            {
                mGesture.kind = mCandidate;
                mGesture.startX = mDownX;
                mGesture.startY = mDownY;
                mGesture.edge = mEdge;
                out.claimedNow = true;
            }
        }

        if (mGesture.kind != GestureKind::None)
        {
            out.consumed = true;
            mGesture.dx = dx;
            mGesture.dy = dy;
            if (mGesture.kind == GestureKind::Leave)
            {
                mDrifted = mDrifted || std::hypot(dx, dy) > gesture::kLeaveDrift;
                if (s.kind != TouchSample::Kind::Cancel)
                {
                    const bool last = s.kind == TouchSample::Kind::Up;
                    hold(s.tMs, out);
                    if (out.ended) { mSwallow = !last; return out; }
                }
            }
            double p = mGesture.progress;
            switch (mGesture.kind)
            {
            case GestureKind::Home: p = -dy / (h * gesture::kHomeFraction); break;
            case GestureKind::Back: p = std::fabs(dx) / gesture::kBackCommit; break;
            case GestureKind::ShadeOpen: p = dy / (h * 0.6); break;
            case GestureKind::ShadeClose: p = -dy / (h * 0.6); break;
            case GestureKind::Unlock: p = -dy / h; break;
            default: break;
            }
            mGesture.progress = std::clamp(p, 0.0, 1.0);
            if (mGesture.kind != GestureKind::Leave) mGesture.hint = decide(w, h);
        }

        if (s.kind == TouchSample::Kind::Up || s.kind == TouchSample::Kind::Cancel)
        {
            if (mGesture.kind != GestureKind::None)
            {
                out.ended = true;
                out.result = s.kind == TouchSample::Kind::Up ? decide(w, h) : GestureResult::Cancelled;
            }
            finish();
        }
        return out;
    }
}
}
