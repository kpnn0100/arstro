/*
 *  synos.camera — the bar of the player (R-CAM-30): where the picture on show stands in its take, and a finger that moves it.
 *
 *  The bar follows the pictures themselves, not a clock. While a finger is on it, and until the picture it asked for is
 *  there, it shows the finger's place.
 */
#pragma once
#include "Glass.h"

namespace arstro
{
namespace camera
{
    /** "0:07.4", "1:02:03.0" */
    inline std::string placeText(double seconds)
    {
        const long tenths = std::lround(std::max(0.0, seconds) * 10.0), s = tenths / 10;
        char b[32];
        if (s >= 3600) std::snprintf(b, sizeof b, "%ld:%02ld:%02ld.%ld", s / 3600, s / 60 % 60, s % 60, tenths % 10);
        else std::snprintf(b, sizeof b, "%ld:%02ld.%ld", s / 60, s % 60, tenths % 10);
        return b;
    }

    class PlayBar : public artboard::Segment
    {
    public:
        std::function<void(CameraModel::Scrub, double seconds)> onScrub;

        /** The picture on show and the last one of the take, in seconds. */
        void show(double at, double last, double step, double nowMs)
        {
            mLast = std::max(0.0, last);
            if (!mHeld && mWish >= 0 && (std::fabs(at - mWish) <= 1.5 * step || nowMs - mWishAt > 1500.0)) mWish = -1;
            mAt = std::clamp(at, 0.0, mLast);
            mNow = nowMs;
        }
        double seconds() const { return mWish >= 0 ? mWish : mAt; }
        /** Where the finger reaches from the first to the last picture. */
        artboard::Rect track() const
        {
            const double side = ruler().measureText(placeText(mLast), kSize, font::mono()) + 14.0 + kGap;
            return {side, height.value() * 0.5 - 2.0, std::max(1.0, width.value() - 2 * side), 4.0};
        }
        void advance(double nowMs) override
        {
            if (mHeld != mWasHeld) { mWasHeld = mHeld; mGrow.animateTo(mHeld ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseOutCubic, nowMs); }
            mGrow.update(nowMs);
            artboard::Segment::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            const artboard::Rect r = track();
            const double to = std::clamp((local.x - r.x) / r.w, 0.0, 1.0) * mLast;
            const auto tell = [&](CameraModel::Scrub phase) { mWish = to; mWishAt = mNow; if (onScrub) onScrub(phase, to); };
            switch (g.type)
            {
            case T::Down: return true;
            case T::DragStart: mHeld = true; tell(CameraModel::Scrub::Begin); return true;
            case T::Drag: if (mHeld && std::fabs(to - mWish) > 1e-3) tell(CameraModel::Scrub::Move); return true;
            case T::Click:
            case T::DoubleClick:
                tell(CameraModel::Scrub::Begin);
                tell(CameraModel::Scrub::End);
                return true;
            case T::Up:
            case T::Drop:
                if (mHeld) { mHeld = false; mWishAt = mNow; if (onScrub) onScrub(CameraModel::Scrub::End, mWish); }
                return true;
            default: return mHeld;
            }
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), cy = height.value() * 0.5;
            fillRounded(t, localBounds(), look::glassRadius(), look::glass());
            const artboard::Rect r = track();
            const double side = r.x - kGap - 14.0, k = mLast > 0 ? seconds() / mLast : 0.0, x = r.x + r.w * k;
            drawLabel(t, placeText(seconds()), 14.0, cy, side + 1.0, kSize, font::mono(), palette::white());
            drawLabel(t, placeText(mLast), w - 14.0 - side, cy, side + 1.0, kSize, font::mono(), look::onGlass());
            fillRounded(t, r, radius::pill(), palette::whiteAlpha(0.24));
            if (x - r.x > 2.0) fillRounded(t, {r.x, r.y, x - r.x, r.h}, radius::pill(), palette::white());
            const double d = 14.0 + 8.0 * mGrow.value();
            fillRounded(t, {x - d * 0.5, cy - d * 0.5, d, d}, radius::pill(), palette::white());
        }

    private:
        static constexpr double kSize = 13.0, kGap = 16.0;
        double mAt = 0, mLast = 0, mWish = -1, mWishAt = 0, mNow = 0;
        bool mHeld = false, mWasHeld = false;
        artboard::Property mGrow{0.0};
    };
}
}
