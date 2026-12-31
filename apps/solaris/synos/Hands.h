/*
 *  Hands — what fingers mean to an app made for a mouse (R-SYNOS-2). No window, no app: samples in, calls out.
 *
 *      a tap             a click where it landed              one finger that moves   a drag, from where it landed
 *      a finger that rests   the right button (its menu)      … over a page           scrolls it, and it runs on
 *      two fingers       scroll, up-down or sideways, and it runs on; apart or together: zoom about their middle
 *
 *  The press is held back until it is known what it is: an app that got it at once would have begun to turn a knob
 *  by the time the second finger lands. `direct` gives it at once, for a screen whose own hands know (Live).
 */
#pragma once
#include "Touch.h"
#include <cmath>
#include <functional>
#include <vector>

namespace arstro
{
namespace solaris_synos
{
    class Hands
    {
    public:
        static constexpr double kRestMs = 500.0;      // a finger that stays this long is the right button
        static constexpr double kDecide = 10.0;       // dp two fingers move before it is known what they do
        static constexpr double kZoomRatio = 1.18;    // the gap grown by this much is one step of the wheel

        std::function<void(int kind, double x, double y, int button, double ms)> pointer; // App::pointer's
        std::function<void(double x, double y, double dp, bool ctrl, bool sideways)> wheel; // dp > 0: toward the start
        std::function<bool(double x, double y)> scrolls; // a page is under it: App::fingerScrolls
        std::function<bool()> direct;

        /** phase: 0 down, 1 move, 2 up, 3 taken away by the system. */
        void finger(int phase, int id, double x, double y, double ms)
        {
            if (id != 0 && id != 1) return;
            Tip &f = mTip[id];
            if (phase == 0)
            {
                mRun.stop();
                f = {true, x, y, x, y};
                if (id == 0) first(x, y, ms);
                else if (mTip[0].on && (mMode == Mode::Wait || mMode == Mode::Scroll)) startTwo();
                return;
            }
            if (!f.on) return;
            if (phase == 3) { cancel(ms); return; }
            const double dx = x - f.x, dy = y - f.y;
            f.x = x;
            f.y = y;
            if (mMode == Mode::Two) two(ms);
            else if (id == 0) one(dx, dy, ms);
            if (phase != 2) return;
            f.on = false;
            if (mMode == Mode::Two || mMode == Mode::Scroll)
            {
                // Let go: it runs on, unless the fingers had stopped, or what they did was a zoom.
                if (!mZoom && mAxis) mRun.fling(speed(ms));
                mMode = Mode::Done;
            }
            else if (id == 0)
            {
                if (mMode == Mode::Wait) pointer(0, f.x0, f.y0, 0, mDownMs);
                if (mMode == Mode::Wait || mMode == Mode::Drag) { pointer(2, mMode == Mode::Wait ? f.x0 : x, mMode == Mode::Wait ? f.y0 : y, 0, ms); leave(ms); }
                mMode = Mode::Done;
            }
        }

        /** Once a beat: the rest that becomes a right click, and what still runs on. True while something is under way. */
        bool advance(double ms)
        {
            const double dt = mLast < 0 ? 0.0 : std::min(0.05, (ms - mLast) / 1000.0);
            mLast = ms;
            if (mMode == Mode::Wait && ms - mDownMs >= kRestMs)
            {
                mMode = Mode::Done;
                pointer(0, mTip[0].x0, mTip[0].y0, 2, ms);
                pointer(2, mTip[0].x0, mTip[0].y0, 2, ms);
            }
            if (mRun.moving()) wheel(mAtX, mAtY, mRun.step(dt), false, mAxis == 1);
            return mMode == Mode::Wait || mRun.moving();
        }

        /** The screen is somebody else's now. */
        void cancel(double ms)
        {
            if (mMode == Mode::Drag) { pointer(2, mTip[0].x, mTip[0].y, 0, ms); leave(ms); } // where it is, not far outside: a clip must not fly off
            mTip[0].on = mTip[1].on = false;
            mMode = Mode::Done;
            mRun.stop();
        }

    private:
        enum class Mode { Done, Wait, Drag, Scroll, Two };
        struct Tip { bool on = false; double x = 0, y = 0, x0 = 0, y0 = 0; };
        struct Sample { double ms, d; };

        void first(double x, double y, double ms)
        {
            mDownMs = ms;
            mAxis = 0;
            mZoom = false;
            mTrail.clear();
            mMode = Mode::Wait;
            if (direct && direct()) { mMode = Mode::Drag; pointer(0, x, y, 0, ms); }
        }
        void one(double dx, double dy, double ms)
        {
            const Tip &f = mTip[0];
            if (mMode == Mode::Wait)
            {
                const double X = f.x - f.x0, Y = f.y - f.y0;
                if (std::hypot(X, Y) <= kit::TouchInput::kSlop) return;
                if (std::fabs(Y) >= std::fabs(X) && scrolls && scrolls(f.x0, f.y0))
                {
                    mMode = Mode::Scroll;
                    mAtX = f.x0;
                    mAtY = f.y0;
                    mAxis = 2;
                    pan(Y, ms);
                    return;
                }
                mMode = Mode::Drag;
                pointer(0, f.x0, f.y0, 0, mDownMs);
                pointer(1, f.x, f.y, 0, ms);
            }
            else if (mMode == Mode::Drag) pointer(1, f.x, f.y, 0, ms);
            else if (mMode == Mode::Scroll) pan(dy, ms);
            (void)dx;
        }
        double gap() const { return std::max(8.0, std::hypot(mTip[1].x - mTip[0].x, mTip[1].y - mTip[0].y)); }
        void startTwo()
        {
            mMode = Mode::Two;
            mAxis = 0;
            mZoom = false;
            mTrail.clear();
            mMidX = mAtX = 0.5 * (mTip[0].x + mTip[1].x);
            mMidY = mAtY = 0.5 * (mTip[0].y + mTip[1].y);
            mGap = gap();
        }
        void two(double ms)
        {
            const double mx = 0.5 * (mTip[0].x + mTip[1].x), my = 0.5 * (mTip[0].y + mTip[1].y), g = gap();
            if (!mAxis && !mZoom)
            {
                const double X = mx - mMidX, Y = my - mMidY, G = std::fabs(g - mGap) * 0.5;
                if (std::max(G, std::hypot(X, Y)) < kDecide) return;
                mZoom = G > std::hypot(X, Y);
                if (!mZoom) mAxis = std::fabs(X) > std::fabs(Y) ? 1 : 2;
            }
            if (mZoom)
            {
                for (; g > mGap * kZoomRatio; mGap *= kZoomRatio) wheel(mAtX, mAtY, 40.0, true, false);
                for (; g < mGap / kZoomRatio; mGap /= kZoomRatio) wheel(mAtX, mAtY, -40.0, true, false);
                return;
            }
            pan(mAxis == 1 ? mx - mMidX : my - mMidY, ms);
            mMidX = mx;
            mMidY = my;
        }
        void pan(double d, double ms)
        {
            mTrail.push_back({ms, d});
            if (d != 0.0) wheel(mAtX, mAtY, d, false, mAxis == 1);
        }
        /** dp a second over the last 100 ms; 0 for fingers that had stopped. */
        double speed(double ms) const
        {
            double sum = 0.0, from = ms;
            for (const Sample &s : mTrail)
                if (ms - s.ms <= 100.0) { sum += s.d; from = std::min(from, s.ms); }
            const double v = ms - from < 8.0 ? 0.0 : sum / (ms - from) * 1000.0;
            return std::fabs(v) < kit::TouchInput::kFlingFrom ? 0.0 : v;
        }
        /** A finger that left hovers over nothing. */
        void leave(double ms) { pointer(1, -100.0, -100.0, 0, ms); }

        Tip mTip[2];
        Mode mMode = Mode::Done;
        double mDownMs = 0, mLast = -1, mAtX = 0, mAtY = 0, mMidX = 0, mMidY = 0, mGap = 1;
        int mAxis = 0; // 1 sideways, 2 up and down
        bool mZoom = false;
        std::vector<Sample> mTrail;
        kit::Momentum mRun;
    };
}
}
