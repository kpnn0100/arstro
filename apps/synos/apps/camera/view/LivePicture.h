/*
 *  synos.camera — the live picture and what is drawn over it (R-CAM-3, R-CAM-4, R-CAM-6, R-CAM-8).
 *
 *  The service publishes B G R A pixels in shared memory, which is what Cairo draws from. So a frame is copied out
 *  once when it is new and drawn from there: no conversion and no work on a pixel. (Artboard's own
 *  registerImage() takes R G B A and converts every pixel, which is right for a photo and wrong for 30 pictures
 *  a second; that is why this one view asks for the Cairo context.)
 *
 *  Zebra, peaking and false colour are already in the service's picture. Guides, safe areas, the grid, the scopes and
 *  how far the tally has come are here; what stands on glass is in Glass.h.
 */
#pragma once
#include "Controls.h"
#include "synosvideo/Preview.h"
#include <cairo/cairo.h>

namespace arstro
{
namespace camera
{
    class LivePicture : public artboard::Segment
    {
    public:
        std::function<void(double x, double y)> onTouch;  // a tap that no control took
        double wordsFrom = 0, wordsTo = 0;                // what is free of controls, for the words of the veil
        ~LivePicture() override { drop(); if (mWave) cairo_surface_destroy(mWave); }

        void show(const Live &l)
        {
            if (l.previewPath != mPath) { mPath = l.previewPath; mReader.close(); mTryAt = 0; }
            mLive = l;
        }
        /** While the picture is looked at: keep the source running and fetch what is new. What happened? */
        enum class Pumped { Nothing, Picture, Turned };  // Turned: the picture came or stopped, so the veil travels
        Pumped pump(double nowMs)
        {
            const bool was = mFreshAt >= 0 && nowMs - mFreshAt < kStaleMs, got = fetch(nowMs), wasShown = mShownFresh;
            mShownFresh = got || was;
            return mShownFresh != wasShown ? Pumped::Turned : got ? Pumped::Picture : Pumped::Nothing;
        }
        /** A take is on show, not the source: its number of the picture is seen(), and none is late (R-CAM-29). */
        void setPlaying(bool on, bool loading) { mPlaying = on; mLoading = on && loading; }
        int64_t seen() const { return (int64_t)mInfo.captured; }
        void flash() { mFlashAt = -2; }
        unsigned frames() const { return mFrames; }
        const video::PreviewScopes &scopes() const { return mScopes; }
        cairo_surface_t *wave() const { return mWave; }
        /** Fill the screen or show the whole frame; the first one is just there, later ones are a move (R-CAM-24). */
        void setFit(Fit f) { mFit = f; }
        double wholeAmount() const { return mWhole.value(); }
        /** The picture hides everything behind it: nobody has to paint there. */
        bool covers() const
        {
            const artboard::Rect p = pictureRect();
            return mFrame && p.x <= 0 && p.y <= 0 && p.x + p.w >= width.value() && p.y + p.h >= height.value();
        }
        /** Where the picture itself stands in this view; past the edges when it fills the screen. */
        artboard::Rect pictureRect() const { return camera::pictureRect(width.value(), height.value(), mW, mH, mWhole.value()); }

        void advance(double nowMs) override
        {
            const bool fresh = mFreshAt >= 0 && nowMs - mFreshAt < kStaleMs;
            if (!mLoading) mLoadingAt = nowMs;
            const std::string why = mPlaying ? (nowMs - mLoadingAt > 700.0 ? "Opening the take\xE2\x80\xA6" : "") : !mLive.blocked.empty() ? mLive.blocked : fresh ? "" : "Waiting for the picture\xE2\x80\xA6";
            if (!why.empty()) mWhy = why;
            fade(mVeil, !why.empty(), nowMs, 1.0, 400.0);
            fade(mTally, !mPlaying && mLive.recording && mLive.tally, nowMs);
            fade(mGrid, !mPlaying && mLive.grid, nowMs);
            fade(mSafe, !mPlaying && mLive.safe, nowMs);
            fade(mGuide, !mPlaying && mLive.guide > 0, nowMs);
            if (mLive.guide > 0 && mLive.guide != mRatioGoal)
            {
                if (mGuide.p.value() <= 0.01) mRatio.set(mLive.guide);  // it was not seen: nowhere to travel from
                else mRatio.animateTo(mLive.guide, look::reflow(), artboard::Easing::EaseInOutCubic, nowMs);
                mRatioGoal = mLive.guide;
            }
            mRatio.update(nowMs);
            if (!mFitted || mFit != mFitGoal)
            {
                const double to = mFit == Fit::Whole ? 1.0 : 0.0;
                if (mFitted && mFrame) mWhole.animateTo(to, motion::move(), artboard::Easing::EaseInOutCubic, nowMs);
                else mWhole.set(to);
                mFitGoal = mFit;
                mFitted = true;
            }
            mWhole.update(nowMs);
            if (mFlashAt == -2) mFlashAt = nowMs;
            const double f = mFlashAt < 0 ? 1.0 : (nowMs - mFlashAt) / 450.0;
            mFlash = f >= 1.0 ? 0.0 : 0.5 - 0.5 * std::cos(2.0 * M_PI * f);  // even in and out
            artboard::Segment::advance(nowMs);
        }
        double tallyAmount() const { return mTally.p.value(); }

    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            if (g.type != T::Click && g.type != T::DoubleClick) return g.type == T::Down || g.type == T::Up || g.type == T::Drop;
            if (onTouch) onTouch(local.x, local.y);
            return true;
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const artboard::Rect box = localBounds(), p = pictureRect();
            if (!covers()) fillRounded(t, box, 0, artboard::Color{0, 0, 0, 1});
            t.save();
            t.clipRect(0, 0, box.w, box.h);
            paintFrame(t, p);
            if (mVeil.p.value() > 0) paintVeil(t, box);
            paintGuides(t, p);
            if (mFlash > 0) { t.setFill(palette::whiteAlpha(0.7 * mFlash)); rect(t, p); t.fillPath(); }
            t.restore();
        }

    private:
        bool fetch(double nowMs)
        {
            if (!mReader.isOpen())
            {
                if (mPath.empty() || nowMs < mTryAt) return false;
                mTryAt = nowMs + 500.0;
                if (!mReader.open(mPath)) return false;
                mInfo = {};
            }
            mReader.wantFrames();
            if (!mReader.read(mPixels, mInfo)) return false;
            if (!mFrame || mInfo.width != mW || mInfo.height != mH || mPixels.data() != mData)
            {
                drop();
                mW = mInfo.width;
                mH = mInfo.height;
                mData = mPixels.data();
                // Rows have no padding and 4 bytes a pixel, which is Cairo's own stride for this format.
                mFrame = cairo_image_surface_create_for_data(mData, CAIRO_FORMAT_RGB24, mW, mH, mW * 4);
            }
            else cairo_surface_mark_dirty(mFrame);
            mFreshAt = nowMs;
            ++mFrames;
            mReader.scopes(mScopes);
            if (mLive.waveform) makeWave();
            return true;
        }
        static constexpr double kStaleMs = 1500.0;
        struct Fade { artboard::Property p{0.0}; double goal = 0; };
        static void fade(Fade &f, bool on, double nowMs, double to = 1.0, double ms = 200.0)
        {
            const double goal = on ? to : 0.0;
            if (goal != f.goal) { f.goal = goal; f.p.animateTo(goal, ms, artboard::Easing::EaseInOutSine, nowMs); }
            f.p.update(nowMs);
        }
        static void rect(artboard::IRenderTarget &t, const artboard::Rect &r)
        {
            t.beginPath();
            t.moveTo(r.x, r.y);
            t.lineTo(r.x + r.w, r.y);
            t.lineTo(r.x + r.w, r.y + r.h);
            t.lineTo(r.x, r.y + r.h);
            t.closePath();
        }
        void drop() { if (mFrame) cairo_surface_destroy(mFrame); mFrame = nullptr; }

        void paintFrame(artboard::IRenderTarget &t, const artboard::Rect &p) const
        {
            auto *cairo = dynamic_cast<artboard::CairoTarget *>(&t);
            if (!mFrame || !cairo) return;
            cairo_t *c = cairo->context();
            cairo_save(c);
            cairo_rectangle(c, p.x, p.y, p.w, p.h);
            cairo_clip(c);
            cairo_translate(c, p.x, p.y);
            cairo_scale(c, p.w / mW, p.w / mW);  // one factor for both ways: never stretched
            cairo_set_source_surface(c, mFrame, 0, 0);
            cairo_pattern_set_filter(cairo_get_source(c), CAIRO_FILTER_BILINEAR);
            cairo_pattern_set_extend(cairo_get_source(c), CAIRO_EXTEND_PAD);
            cairo_paint(c);
            cairo_restore(c);
        }
        void paintVeil(artboard::IRenderTarget &t, const artboard::Rect &box) const
        {
            const double a = mVeil.p.value();
            t.setFill(artboard::Color{0, 0, 0, 0.72 * a});
            rect(t, box);
            t.fillPath();
            const auto &lines = linesOf(mWhy, std::min(420.0, wordsTo - wordsFrom), type::body());
            double y = box.h * 0.5 - 11.0 * (double)(lines.size() - 1);
            for (const std::string &l : lines) { drawLabel(t, l, wordsFrom, y, wordsTo - wordsFrom, type::body(), font::sans(), withAlpha(palette::foreground(), a), Align::Center); y += 22.0; }
        }
        void line(artboard::IRenderTarget &t, double x0, double y0, double x1, double y1, double a) const
        {
            t.beginPath();
            t.moveTo(x0, y0);
            t.lineTo(x1, y1);
            t.setStroke(palette::whiteAlpha(a), 1.0);
            t.strokePath();
        }
        void frameLine(artboard::IRenderTarget &t, const artboard::Rect &r, double a) const
        {
            rect(t, {r.x + 0.5, r.y + 0.5, r.w - 1.0, r.h - 1.0});
            t.setStroke(palette::whiteAlpha(a), 1.0);
            t.strokePath();
        }
        void paintGuides(artboard::IRenderTarget &t, const artboard::Rect &p) const
        {
            artboard::Rect g = p;  // what the frame guide leaves
            if (mGuide.p.value() > 0)
            {
                const double k = mRatio.value(), w = std::min(p.w, p.h * k), h = w / k;
                g = {p.x + (p.w - w) * 0.5, p.y + (p.h - h) * 0.5, w, h};
                t.setFill(artboard::Color{0, 0, 0, 0.5 * mGuide.p.value()});
                for (const artboard::Rect &r : {artboard::Rect{p.x, p.y, p.w, g.y - p.y}, artboard::Rect{p.x, g.y + g.h, p.w, p.y + p.h - g.y - g.h},
                                                artboard::Rect{p.x, g.y, g.x - p.x, g.h}, artboard::Rect{g.x + g.w, g.y, p.x + p.w - g.x - g.w, g.h}})
                    if (r.w > 0.5 && r.h > 0.5) { rect(t, r); t.fillPath(); }
                frameLine(t, g, 0.55 * mGuide.p.value());
            }
            if (mSafe.p.value() > 0)
                for (const double part : {0.9, 0.8})
                    frameLine(t, {g.x + g.w * (1 - part) * 0.5, g.y + g.h * (1 - part) * 0.5, g.w * part, g.h * part}, (part > 0.85 ? 0.6 : 0.4) * mSafe.p.value());
            if (mGrid.p.value() > 0)
                for (int i = 1; i < 3; ++i)
                {
                    const double x = std::round(g.x + g.w * i / 3) + 0.5, y = std::round(g.y + g.h * i / 3) + 0.5, a = 0.4 * mGrid.p.value();
                    line(t, x, g.y, x, g.y + g.h, a);
                    line(t, g.x, y, g.x + g.w, y, a);
                }
        }
        void makeWave()
        {
            if (!mWave) mWave = cairo_image_surface_create(CAIRO_FORMAT_A8, video::kWaveColumns, video::kWaveLevels);
            uint8_t *to = cairo_image_surface_get_data(mWave);
            const int stride = cairo_image_surface_get_stride(mWave);
            for (int y = 0; y < video::kWaveLevels; ++y)  // the page's first row is black, a drawing's is the top
                std::memcpy(to + (size_t)y * (size_t)stride, mScopes.wave + (video::kWaveLevels - 1 - y) * video::kWaveColumns, video::kWaveColumns);
            cairo_surface_mark_dirty(mWave);
        }
        video::PreviewReader mReader;
        video::PreviewInfo mInfo;
        video::PreviewScopes mScopes;
        std::vector<uint8_t> mPixels;
        uint8_t *mData = nullptr;
        cairo_surface_t *mFrame = nullptr, *mWave = nullptr;
        int mW = 0, mH = 0;
        unsigned mFrames = 0;
        std::string mPath, mWhy;
        bool mShownFresh = false;
        double mTryAt = 0, mFreshAt = -1, mFlashAt = -1, mFlash = 0, mRatioGoal = 0;
        Fit mFit = Fit::Fill, mFitGoal = Fit::Fill;
        bool mFitted = false, mPlaying = false, mLoading = false;
        double mLoadingAt = 0;
        Live mLive;
        Fade mVeil, mTally, mGrid, mSafe, mGuide;
        artboard::Property mRatio{16.0 / 9}, mWhole{0.0};
    };
}
}
