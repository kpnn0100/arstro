/*
 *  synos kit — Touch: what a finger's movement means, once for the shell and every app (R-KIT-7).
 *
 *  TouchInput is the gesture recogniser with synos' own numbers, and the one place that decides whether a
 *  finger was still moving when it left. Momentum is what a scroller does with that: it runs on and slows
 *  down. Anything that scrolls uses both, so everything in synos runs on alike.
 */
#pragma once
#include "artboard/artboard.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace arstro
{
namespace kit
{
    /** The recogniser for a finger: no double click, 8 dp of slop, and a speed for every scroll that is let go. */
    class TouchInput
    {
    public:
        static constexpr double kSlop = 8.0;        // dp: a fingertip wobbles more than a mouse
        static constexpr double kFlingFrom = 40.0;  // dp/s: slower than this is a finger that had stopped

        TouchInput()
        {
            mRec.setDoubleClickMs(0.0);  // touch has no double-click: every tap is a tap
            mRec.setDragThreshold(kSlop);
            mRec.setFlingVelocityThreshold(kFlingFrom);
        }
        TouchInput(const TouchInput &) = delete;
        TouchInput &operator=(const TouchInput &) = delete;
        void setSink(artboard::GestureRecognizer::Sink sink)
        {
            mSink = std::move(sink);
            mRec.setSink([this](const artboard::Gesture &g) {
                using T = artboard::Gesture::Type;
                if (mLeaving && g.type != T::Fling) mLate.push_back(g);
                else if (mSink) mSink(g);
            });
        }
        void advance(double nowMs) { mRec.advance(nowMs); }
        void feed(const artboard::RawPointer &p)
        {
            if (p.kind == artboard::RawPointer::Kind::Up && p.pos.x > -1e6)
            {
                // The recogniser forgets old samples only when a new one comes. A finger that rested and
                // then left sends none, so its place is told once more: it had stopped, and nothing runs on.
                artboard::RawPointer rest = p;
                rest.kind = artboard::RawPointer::Kind::Move;
                mRec.feed(rest);
            }
            // The recogniser tells Up, Drop, Fling. A segment lets go of the child under the finger at Up, so
            // the fling would stay at the root and never reach a scroller inside a page. It goes first here.
            mLeaving = p.kind == artboard::RawPointer::Kind::Up;
            mRec.feed(p);
            mLeaving = false;
            std::vector<artboard::Gesture> late;
            late.swap(mLate);
            for (const artboard::Gesture &g : late) if (mSink) mSink(g);
        }

    private:
        artboard::GestureRecognizer mRec;
        artboard::GestureRecognizer::Sink mSink;
        std::vector<artboard::Gesture> mLate;
        bool mLeaving = false;
    };

    /** Something the finger let go of: it runs on and slows down. One axis. */
    class Momentum
    {
    public:
        static constexpr double kFriction = 2.6;    // per second: a flick of 1000 dp/s runs on for 385 dp
        static constexpr double kStop = 6.0;        // dp/s: slower than this cannot be seen to move
        static constexpr double kMost = 6000.0;     // dp/s

        bool moving() const { return mSpeed != 0.0; }
        double speed() const { return mSpeed; }
        void stop() { mSpeed = 0.0; }
        void fling(double speed)
        {
            // A touch the system takes away is released far outside; that is a leap, not a flick.
            mSpeed = std::fabs(speed) > 1e5 ? 0.0 : std::clamp(speed, -kMost, kMost);
        }
        /** How far it goes in `dt` seconds. The same way whatever the frame rate. */
        double step(double dt)
        {
            if (mSpeed == 0.0) return 0.0;
            const double k = std::exp(-kFriction * dt), by = mSpeed * (1.0 - k) / kFriction;
            mSpeed *= k;
            if (std::fabs(mSpeed) < kStop) mSpeed = 0.0;
            return by;
        }

        /** A scroller that moves by itself says so each frame, and the SDK draws until none does. Without
         *  it an app stops drawing a moment after the last touch, with the list still on its way. */
        static void keepDrawing(double nowMs) { last() = nowMs; }
        static bool drawing(double nowMs) { return last() >= nowMs; }

    private:
        static double &last()
        {
            static double at = -1e300;
            return at;
        }
        double mSpeed = 0.0;
    };
}
}
