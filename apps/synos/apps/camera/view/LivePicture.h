/*
 *  synos.camera — the live picture and what is drawn over it (R-CAM-3, R-CAM-4, R-CAM-6, R-CAM-8).
 *
 *  The service publishes B G R A pixels in shared memory, which is what Cairo draws from. So a frame is copied out
 *  once when it is new and drawn from there: no conversion and no work on a pixel. (Artboard's own
 *  registerImage() takes R G B A and converts every pixel, which is right for a photo and wrong for 30 pictures
 *  a second; that is why this one view asks for the Cairo context.)
 *
 *  Zebra, peaking and false colour are already in the service's picture. Guides, safe areas, the grid, the scopes and
 *  the tally are drawn here, from the numbers the service gives.
 */
#pragma once
#include "Controls.h"
#include "synosvideo/Preview.h"
#include <cairo/cairo.h>

namespace arstro
{
namespace camera
{
    namespace look
    {
        /** The service's false colour bands (R-VIDEO-17), named for the legend; from black to white. */
        struct Band { uint32_t rgb; const char *name; };
        inline const Band &band(int i)
        {
            static const Band all[6] = {{0x7b2cbf, "Black, no detail"}, {0x1e5bff, "Near black"}, {0x2ecc40, "Middle grey"},
                                        {0xff7eb6, "Skin"}, {0xffdc00, "Near white"}, {0xff2a2a, "White, no detail"}};
            return all[i];
        }
    }

    /** Words in a dark pill on the picture; the pill makes room by travelling, never by a jump. */
    class Pill
    {
    public:
        void set(const std::string &s) { mText.set(s); mGoal = s.empty() ? 0.0 : 1.0; if (!s.empty()) mLast = s; }
        void advance(double nowMs)
        {
            if (mGoal != mApplied) { mApplied = mGoal; mShown.animateTo(mGoal, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            const double w = mLast.empty() ? 0.0 : ruler().measureText(mLast, type::caption(), font::monoMedium());
            if (mW == 0.0) mWidth.set(w);
            else if (w != mW) mWidth.animateTo(w, motion::fade(), artboard::Easing::EaseInOutCubic, nowMs);
            mW = w;
            mShown.update(nowMs);
            mWidth.update(nowMs);
        }
        static constexpr double kH = 24.0;
        double wide() const { return mWidth.value() + 18.0; }
        double alpha() const { return mShown.value(); }
        /** `lead`: room kept on the left, for a mark the caller draws. */
        void paint(artboard::IRenderTarget &t, double x, double y, double maxW, double lead = 0) const
        {
            const double a = mShown.value(), w = std::min(maxW, wide() + lead);
            if (a <= 0.0) return;
            fillRounded(t, {x, y, w, kH}, look::pillRadius(), withAlpha(look::onPicture(), a));
            drawLabel(t, mLast, x + 9.0 + lead, y + kH * 0.5, w - 17.0 - lead, type::caption(), font::monoMedium(), palette::whiteAlpha(a));
        }

    private:
        FadeText mText;
        std::string mLast;
        double mGoal = 0, mApplied = 0, mW = 0;
        artboard::Property mShown{0.0}, mWidth{0.0};
    };

    class LivePicture : public artboard::Segment
    {
    public:
        bool narrow = false;      // the numbers stand on the picture, because the side has no room for them
        ~LivePicture() override { drop(); if (mWave) cairo_surface_destroy(mWave); }

        void show(const Live &l)
        {
            if (l.previewPath != mPath) { mPath = l.previewPath; mReader.close(); mTryAt = 0; }
            mLive = l;
            mSource.set(l.source);
            mClock.set(l.recording ? l.elapsed + "  " + l.clock : l.clock);
            mLook.set(l.look);
            mStats.set(narrow ? l.stats[1].value + " dropped \xC2\xB7 " + (l.stats[2].value == "\xE2\x80\x93" ? "" : l.stats[2].value + " \xC2\xB7 ") + l.stats[3].value + " left" : "");
        }
        /** While the picture is looked at: keep the source running and fetch what is new. What happened? */
        enum class Pumped { Nothing, Picture, Turned };  // Turned: the picture came or stopped, so the veil travels
        Pumped pump(double nowMs)
        {
            const bool was = mFreshAt >= 0 && nowMs - mFreshAt < kStaleMs, got = fetch(nowMs), wasShown = mShownFresh;
            mShownFresh = got || was;
            return mShownFresh != wasShown ? Pumped::Turned : got ? Pumped::Picture : Pumped::Nothing;
        }
        void flash() { mFlashAt = -2; }
        unsigned frames() const { return mFrames; }
        const float *audio() const { return mScopes.audioPeak; }
        /** Where the picture itself stands in this view: whole, centred, in its own proportions. */
        artboard::Rect pictureRect() const
        {
            const double w = width.value(), h = height.value();
            if (mW <= 0 || mH <= 0) return {0, 0, w, h};
            const double k = std::min(w / mW, h / mH), pw = std::round(mW * k), ph = std::round(mH * k);
            return {std::floor((w - pw) * 0.5), std::floor((h - ph) * 0.5), pw, ph};
        }

        void advance(double nowMs) override
        {
            const bool fresh = mFreshAt >= 0 && nowMs - mFreshAt < kStaleMs;
            const std::string why = !mLive.blocked.empty() ? mLive.blocked : fresh ? "" : "Waiting for the picture\xE2\x80\xA6";
            if (!why.empty()) mWhy = why;
            fade(mVeil, !why.empty(), nowMs, 1.0, 400.0);
            fade(mTally, mLive.recording && mLive.tally, nowMs);
            fade(mDot, mLive.recording, nowMs);
            fade(mGrid, mLive.grid, nowMs);
            fade(mSafe, mLive.safe, nowMs);
            fade(mHist, mLive.histogram, nowMs);
            fade(mWaveOn, mLive.waveform, nowMs);
            fade(mSound, mLive.sound, nowMs);
            fade(mLegend, mLive.overlay == "false_color", nowMs);
            fade(mGuide, mLive.guide > 0, nowMs);
            if (mLive.guide > 0 && mLive.guide != mRatioGoal)
            {
                if (mGuide.p.value() <= 0.01) mRatio.set(mLive.guide);  // it was not seen: nowhere to travel from
                else mRatio.animateTo(mLive.guide, look::reflow(), artboard::Easing::EaseInOutCubic, nowMs);
                mRatioGoal = mLive.guide;
            }
            mRatio.update(nowMs);
            if (mFlashAt == -2) mFlashAt = nowMs;
            const double f = mFlashAt < 0 ? 1.0 : (nowMs - mFlashAt) / 450.0;
            mFlash = f >= 1.0 ? 0.0 : 0.5 - 0.5 * std::cos(2.0 * M_PI * f);  // even in and out
            for (Pill *p : {&mSource, &mClock, &mLook, &mStats}) p->advance(nowMs);
            for (int i = 0; i < 2; ++i) mLevel[i] = std::max(look::level(mScopes.audioPeak[i]), mLevel[i] - 0.0012 * std::min(100.0, nowMs - mLast));
            mLast = nowMs;
            artboard::Segment::advance(nowMs);
        }
        double tallyAmount() const { return mTally.p.value(); }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const artboard::Rect box = localBounds(), p = pictureRect();
            const double r = radius::tile();
            fillRounded(t, box, r, artboard::Color{0, 0, 0, 1});
            t.save();
            // The round corners cost a mask over the whole picture, so they are cut only where the picture reaches them.
            if (p.x < r * 0.3 && p.y < r * 0.3) { roundedRectPath(t, box, r); t.clipPath(); }
            else t.clipRect(0, 0, box.w, box.h);
            paintFrame(t, p);
            if (mVeil.p.value() > 0) paintVeil(t, box);
            paintGuides(t, p);
            if (mFlash > 0) { t.setFill(palette::whiteAlpha(0.7 * mFlash)); rect(t, p); t.fillPath(); }
            t.restore();

            // ── words and scopes ──
            const double m = 12.0;
            const double clockW = mClock.wide() + 16.0 * mDot.p.value();
            mSource.paint(t, m, m, box.w - clockW - 3 * m);
            mClock.paint(t, box.w - m - clockW, m, clockW, 16.0 * mDot.p.value());
            if (mDot.p.value() > 0) fillRounded(t, {box.w - m - clockW + 9.0, m + 7.0, 10.0, 10.0}, radius::pill(), withAlpha(signal::recording(), mDot.p.value()));
            double bottom = box.h - m - Pill::kH;
            mStats.paint(t, m, bottom, box.w - 2 * m);
            if (mStats.alpha() > 0) bottom -= (Pill::kH + 6.0) * mStats.alpha();
            const bool scopes = mHist.p.value() > 0 || mWaveOn.p.value() > 0;
            mLook.paint(t, m, bottom, box.w - 2 * m - (scopes && !narrow ? kHistW + 8.0 + kWaveW * mWaveOn.p.value() : 0.0));
            paintScopes(t, box.w - m, narrow ? bottom - (mLook.alpha() > 0 ? Pill::kH + 6.0 : 0.0) + Pill::kH : box.h - m);
            if (mSound.p.value() > 0) paintSound(t, m, bottom - 8.0 - kSoundH - (mLook.alpha() > 0 ? 0.0 : -Pill::kH - 8.0));
            if (mLegend.p.value() > 0) paintLegend(t, m, m + Pill::kH + 8.0);

            if (mTally.p.value() > 0)
            {
                roundedRectPath(t, {1.5, 1.5, box.w - 3.0, box.h - 3.0}, r - 1.5);
                t.setStroke(withAlpha(signal::recording(), mTally.p.value()), 3.0);
                t.strokePath();
            }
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
        static constexpr double kHistW = 132.0, kHistH = 60.0, kWaveW = 160.0, kSoundH = 96.0;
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
            const auto &lines = linesOf(mWhy, std::min(420.0, box.w - 2 * space::margin()), type::body());
            double y = box.h * 0.5 - 11.0 * (double)(lines.size() - 1);
            for (const std::string &l : lines) { drawLabel(t, l, 0, y, box.w, type::body(), font::sans(), withAlpha(palette::foreground(), a), Align::Center); y += 22.0; }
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
        /** The histogram at the right edge, the waveform beside it; both end at `bottom`. */
        void paintScopes(artboard::IRenderTarget &t, double right, double bottom) const
        {
            const double h = mHist.p.value(), w = mWaveOn.p.value();
            if (h > 0)
            {
                const double x = right - kHistW, y = bottom - kHistH;
                fillRounded(t, {x, y, kHistW, kHistH}, look::pillRadius(), withAlpha(look::onPicture(), h));
                t.beginPath();
                t.moveTo(x + 2.0, bottom);
                for (int i = 0; i < video::kHistBins; ++i) t.lineTo(x + 2.0 + i, bottom - mScopes.hist[i] / 255.0 * (kHistH - 6.0));
                t.lineTo(x + 1.0 + video::kHistBins, bottom);
                t.closePath();
                t.setFill(palette::whiteAlpha(0.75 * h));
                t.fillPath();
            }
            if (w > 0)
            {
                const double x = right - kWaveW - (kHistW + 8.0) * h, y = bottom - kHistH;
                fillRounded(t, {x, y, kWaveW, kHistH}, look::pillRadius(), withAlpha(look::onPicture(), w));
                auto *cairo = dynamic_cast<artboard::CairoTarget *>(&t);
                if (!cairo || !mWave) return;
                cairo_t *c = cairo->context();
                cairo_save(c);
                cairo_translate(c, x + 4.0, y + 3.0);
                cairo_scale(c, (kWaveW - 8.0) / video::kWaveColumns, (kHistH - 6.0) / video::kWaveLevels);  // a plot, not a picture
                const artboard::Color k = signal::video();
                cairo_set_source_rgba(c, k.r, k.g, k.b, w);
                cairo_mask_surface(c, mWave, 0, 0);
                cairo_restore(c);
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
        void paintSound(artboard::IRenderTarget &t, double x, double y) const
        {
            const double a = mSound.p.value();
            fillRounded(t, {x, y, 30.0, kSoundH}, look::pillRadius(), withAlpha(look::onPicture(), a));
            for (int i = 0; i < 2; ++i)
            {
                const double h = kSoundH - 16.0, v = mLevel[i] * h, bx = x + 8.0 + i * 8.0;
                fillRounded(t, {bx, y + 8.0, 6.0, h}, 3.0, palette::whiteAlpha(0.12 * a));
                if (v > 6.0) fillRounded(t, {bx, y + 8.0 + h - v, 6.0, v}, 3.0, withAlpha(mLevel[i] > 0.98 ? palette::destructive() : palette::success(), a));
            }
        }
        void paintLegend(artboard::IRenderTarget &t, double x, double y) const
        {
            const double a = mLegend.p.value();
            fillRounded(t, {x, y, 132.0, 6 * 17.0 + 10.0}, look::pillRadius(), withAlpha(look::onPicture(), a));
            for (int i = 0; i < 6; ++i)
            {
                const look::Band &b = look::band(5 - i);
                const double cy = y + 13.5 + 17.0 * i;
                fillRounded(t, {x + 9.0, cy - 5.0, 10.0, 10.0}, 3.0, withAlpha(artboard::Color::hex(b.rgb), a));
                drawLabel(t, b.name, x + 26.0, cy, 102.0, type::micro(), font::sans(), palette::whiteAlpha(a));
            }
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
        double mLast = 0, mTryAt = 0, mFreshAt = -1, mFlashAt = -1, mFlash = 0, mRatioGoal = 0, mLevel[2] = {0, 0};
        Live mLive;
        Pill mSource, mClock, mLook, mStats;
        Fade mVeil, mTally, mDot, mGrid, mSafe, mHist, mWaveOn, mSound, mLegend, mGuide;
        artboard::Property mRatio{16.0 / 9};
    };
}
}
