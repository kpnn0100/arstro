/*
 *  synos.camera — what floats on the picture (docs/synos/camera-full.html, option A): words on glass, the buttons at both
 *  sides, the large round button, the scopes, the sound levels and the sheet that comes from the left.
 *
 *  Each is a Segment that stands where Screen.h says and knows nothing of the others. Glass is a dark fill
 *  (look::glass()); nothing here blurs.
 */
#pragma once
#include "CameraIcons.h"
#include "Gallery.h"
#include "synosvideo/Preview.h"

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

    /** Words on glass: first the ones that count, then the quieter ones, then a number that has gone wrong. */
    class GlassPill : public artboard::Segment
    {
    public:
        struct Words
        {
            std::string strong, quiet;
            bool number = false;  // `strong` is a number
            bool warn = false;    // `quiet` is something to look at
        };
        bool dot = false;         // the mark of a take, before the words
        double dotAlpha = 1.0;

        GlassPill() { inputTransparent = true; }
        void show(const Words &w) { mWords = w; }
        const Words &words() const { return mWords; }
        static double measure(const Words &w, bool dot = false)
        {
            const double a = ruler().measureText(w.strong, kStrong, face(w)), b = ruler().measureText(w.quiet, kQuiet, font::mono());
            return std::ceil(2 * kPad + (dot ? kDot : 0.0) + a + (a > 0 && b > 0 ? 8.0 : 0.0) + b) + 1.0;
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), cy = height.value() * 0.5;
            if (w < 2 * kPad) return;
            fillRounded(t, localBounds(), radius::key(), look::glass());
            t.clipRect(0, 0, w, height.value());  // while its width follows the words
            double x = kPad;
            if (dot) { fillRounded(t, {x, cy - 4.5, 9.0, 9.0}, radius::pill(), withAlpha(signal::recording(), dotAlpha)); x += kDot; }
            const double end = w - kPad + 1.0, a = std::min(ruler().measureText(mWords.strong, kStrong, face(mWords)) + 0.5, end - x);
            drawLabel(t, mWords.strong, x, cy, a, kStrong, face(mWords), palette::white());
            if (a > 0.5) x += a + 8.0;
            if (end - x > 12.0) drawLabel(t, mWords.quiet, x, cy, end - x, kQuiet, font::mono(), mWords.warn ? palette::warning() : look::onGlass());
        }

    private:
        static constexpr double kPad = 11.0, kDot = 17.0, kStrong = 14.0, kQuiet = 12.0;
        static const char *face(const Words &w) { return w.number ? font::monoMedium() : font::sansMedium(); }
        Words mWords;
    };

    /** One of the four at the left. */
    class GlassButton : public Pressable
    {
    public:
        explicit GlassButton(const icons::IconPath &icon) : mIcon(&icon), mNext(&icon) {}
        /** Another picture on the same button: the old one dissolves into it. */
        void setIcon(const icons::IconPath &icon) { mNext = &icon; }
        void advance(double nowMs) override
        {
            if (mNext != mIcon && !mTurn.isAnimating() && !mTurning) { mTurning = true; mTurn.set(0.0); mTurn.animateTo(1.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); mTo = mNext; }
            mTurn.update(nowMs);
            if (mTurning && !mTurn.isAnimating()) { mIcon = mTo; mTurning = false; }
            Pressable::advance(nowMs);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const artboard::Rect b = localBounds();
            fillRounded(t, b, look::glassRadius(), look::glass());
            if (pressAmount() > 0) fillRounded(t, b, look::glassRadius(), palette::whiteAlpha(0.14 * pressAmount()));
            const double g = 24.0 * (1.0 - 0.08 * pressAmount()), k = mTurning ? mTurn.value() : 0.0;
            const artboard::Rect at{(b.w - g) * 0.5, (b.h - g) * 0.5, g, g};
            drawIcon(t, *mIcon, at, palette::whiteAlpha(1.0 - k), 1.8);
            if (k > 0) drawIcon(t, *mTo, at, palette::whiteAlpha(k), 1.8);
        }

    private:
        const icons::IconPath *mIcon, *mNext, *mTo = nullptr;
        artboard::Property mTurn{0.0};
        bool mTurning = false;
    };

    /** Words on a glass button: the marker. */
    class GlassWord : public Pressable
    {
    public:
        explicit GlassWord(std::string label) : mLabel(std::move(label)) {}
        void setLabel(const std::string &s) { mLabel = s; }
        double wide() const { return std::ceil(ruler().measureText(mLabel, type::body(), font::sansMedium())) + 32.0; }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const artboard::Rect b = localBounds();
            fillRounded(t, b, look::glassRadius(), look::glass());
            if (pressAmount() > 0) fillRounded(t, b, look::glassRadius(), palette::whiteAlpha(0.14 * pressAmount()));
            drawLabel(t, mLabel, 0, b.h * 0.5, b.w, type::body(), font::sansMedium(), palette::white(), Align::Center);
        }

    private:
        std::string mLabel;
    };

    /** Photo, Video, Raw, one under the other; the highlight travels. Its three parts stand where Screen.h says. */
    class ModeColumn : public artboard::Segment
    {
    public:
        std::function<void(int)> onPick;
        bool locked = false;

        void show(int mode) { mWanted = mode; }
        void advance(double nowMs) override
        {
            if (!mPlaced) { mPlaced = true; mApplied = mWanted; mPos.set(mWanted); }
            if (mWanted != mApplied) { mApplied = mWanted; mPos.animateTo(mWanted, 220.0, artboard::Easing::EaseInOutCubic, nowMs); }
            if (locked != mWasLocked) { mWasLocked = locked; mDim.animateTo(locked ? 0.45 : 1.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            mPos.update(nowMs);
            mDim.update(nowMs);
            artboard::Segment::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            if (g.type != T::Click && g.type != T::DoubleClick) return g.type == T::Down || g.type == T::Up || g.type == T::Drop;
            if (!locked && onPick) onPick(std::clamp((int)((local.y - 4.0) / look::press()), 0, 2));
            return true;
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            static const char *const names[3] = {"Photo", "Video", "Raw"};
            const double w = width.value(), dim = mDim.value();
            fillRounded(t, localBounds(), look::glassRadius(), look::glass());
            fillRounded(t, {4.0, 4.0 + look::press() * mPos.value(), w - 8.0, look::press()}, look::choiceInner(), palette::whiteAlpha(0.16 * dim));
            for (int i = 0; i < 3; ++i)
            {
                const double near = std::clamp(1.0 - std::fabs(mPos.value() - i), 0.0, 1.0);
                drawLabel(t, names[i], 4.0, 4.0 + look::press() * (i + 0.5), w - 8.0, 14.0, font::sansMedium(), withAlpha(mix(look::onGlass(), palette::white(), near), dim), Align::Center);
            }
        }

    private:
        artboard::Property mPos{0.0}, mDim{1.0};
        int mWanted = 0, mApplied = 0;
        bool mPlaced = false, mWasLocked = false;
    };

    /** The large button: a disc to record, white for a photo; a square to stop. */
    class Shutter : public Pressable
    {
    public:
        void show(bool recording, bool photo, bool on) { mRecording = recording; mPhoto = photo; mActive = on; }
        double stopAmount() const { return mOn.value(); }
        void advance(double nowMs) override
        {
            const auto go = [&](artboard::Property &p, double &goal, double to, double ms, artboard::Easing e) {
                if (goal != to) { goal = to; p.animateTo(to, ms, e, nowMs); }
                p.update(nowMs);
            };
            go(mOn, mOnGoal, mRecording, 260.0, artboard::Easing::EaseInOutCubic);
            go(mWhite, mWhiteGoal, mPhoto, motion::fade(), artboard::Easing::EaseInOutSine);
            go(mDim, mDimGoal, mActive ? 1.0 : 0.5, motion::fade(), artboard::Easing::EaseInOutSine);
            Pressable::advance(nowMs);
        }

    protected:
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            if (!mActive && (g.type == T::Click || g.type == T::DoubleClick)) return true;  // it stays a control
            return Pressable::handleGesture(g, local);
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double d = width.value(), c = d * 0.5, k = 1.0 - 0.05 * pressAmount(), on = mOn.value(), a = mDim.value();
            const auto disc = [&](double size, double r, const artboard::Color &colour) { fillRounded(t, {c - size * 0.5, c - size * 0.5, size, size}, r, colour); };
            disc(d * k, radius::pill(), artboard::Color{0, 0, 0, 0.45});
            roundedRectPath(t, {c - (d * k - 4.0) * 0.5, c - (d * k - 4.0) * 0.5, d * k - 4.0, d * k - 4.0}, radius::pill());
            t.setStroke(palette::whiteAlpha(a), 4.0);
            t.strokePath();
            // One fades and shrinks while the other fades and grows: each evenly, and neither changes its shape.
            const double full = d * 0.74 * k * (1.0 - 0.5 * on), square = d * 0.37 * k * (0.5 + 0.5 * on);
            disc(full, radius::pill(), withAlpha(mix(signal::recording(), palette::white(), mWhite.value()), a * (1.0 - on)));
            disc(square, square * 0.23, withAlpha(signal::recording(), a * on));
        }

    private:
        artboard::Property mOn{0.0}, mWhite{0.0}, mDim{1.0};
        double mOnGoal = 0, mWhiteGoal = 0, mDimGoal = 1;
        bool mRecording = false, mPhoto = false, mActive = true;
    };

    /** The newest take, small: the way into the gallery. */
    class GalleryButton : public Pressable
    {
    public:
        ~GalleryButton() override { drop(mOld); drop(mNow); }
        void show(const std::string &file) { mWanted = file; }
        void advance(double nowMs) override
        {
            if (mWanted != mFile && !mMix.isAnimating())
            {
                mFile = mWanted;
                drop(mOld);
                mOld = mNow;
                mNow = mFile.empty() ? nullptr : loadPicture(mFile);
                mMix.set(0.0);
                mMix.animateTo(1.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
            }
            mMix.update(nowMs);
            Pressable::advance(nowMs);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), k = 1.0 - 0.05 * pressAmount(), m = mMix.value();
            const artboard::Rect b{w * (1 - k) * 0.5, w * (1 - k) * 0.5, w * k, w * k};
            const auto one = [&](cairo_surface_t *s) {
                if (s) { paintCovering(t, s, b, radius::chip()); return; }
                fillRounded(t, b, radius::chip(), look::glass());
                drawIcon(t, icons::kCamGallery, {(w - 24.0) * 0.5, (w - 24.0) * 0.5, 24.0, 24.0}, palette::white(), 1.8);
            };
            if (m < 1.0) { one(mOld); t.pushLayer(m); one(mNow); t.popLayer(); }
            else one(mNow);
            roundedRectPath(t, {b.x + 1.0, b.y + 1.0, b.w - 2.0, b.h - 2.0}, radius::chip() - 1.0);
            t.setStroke(palette::whiteAlpha(0.8), 2.0);
            t.strokePath();
        }

    private:
        static void drop(cairo_surface_t *s) { if (s) cairo_surface_destroy(s); }
        std::string mWanted, mFile;
        cairo_surface_t *mOld = nullptr, *mNow = nullptr;
        artboard::Property mMix{1.0};
    };

    /** A tool that is only looked at. It comes up a short way while it fades, and goes down while it fades. */
    class Readout : public artboard::Segment
    {
    public:
        Readout() { inputTransparent = true; }

    protected:
        void lift(artboard::IRenderTarget &t) const
        {
            auto *cairo = dynamic_cast<artboard::CairoTarget *>(&t);
            if (cairo && opacity.value() < 1.0 && !artboard::reducedMotion()) cairo_translate(cairo->context(), 0.0, 8.0 * (1.0 - opacity.value()));
        }
    };

    class Scope : public Readout
    {
    public:
        enum class Kind { Histogram, Waveform };
        Scope(Kind k, const video::PreviewScopes &s) : mKind(k), mScopes(&s) {}
        cairo_surface_t *wave = nullptr;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            lift(t);
            const double p = measure::kScopePad, w = width.value() - 2 * p, h = height.value() - 2 * p;
            fillRounded(t, localBounds(), radius::chip(), look::glass());
            if (mKind == Kind::Histogram)
            {
                const double dx = w / (video::kHistBins - 1);
                t.beginPath();
                t.moveTo(p, p + h);
                for (int i = 0; i < video::kHistBins; ++i) t.lineTo(p + dx * i, p + h - mScopes->hist[i] / 255.0 * h);
                t.lineTo(p + w, p + h);
                t.closePath();
                t.setFill(palette::whiteAlpha(0.8));
                t.fillPath();
                return;
            }
            auto *cairo = dynamic_cast<artboard::CairoTarget *>(&t);
            if (!cairo || !wave) return;
            cairo_t *c = cairo->context();
            cairo_save(c);
            cairo_translate(c, p, p);
            cairo_scale(c, w / video::kWaveColumns, h / video::kWaveLevels);  // a plot, not a picture
            cairo_set_source_rgb(c, 0x7f / 255.0, 0xdc / 255.0, 0x8c / 255.0);
            cairo_mask_surface(c, wave, 0, 0);
            cairo_restore(c);
        }

    private:
        Kind mKind;
        const video::PreviewScopes *mScopes;
    };

    /** Left and right: they jump up with the sound and fall evenly. */
    class Meters : public Readout
    {
    public:
        explicit Meters(const video::PreviewScopes &s) : mScopes(&s) {}
        void advance(double nowMs) override
        {
            const double dt = mLast < 0 ? 0.0 : std::min(100.0, nowMs - mLast);
            mLast = nowMs;
            for (int i = 0; i < 2; ++i) mLevel[i] = std::max(look::level(mScopes->audioPeak[i]), mLevel[i] - 0.0012 * dt);
            Readout::advance(nowMs);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            lift(t);
            const double h = height.value();
            for (int i = 0; i < 2; ++i)
            {
                const double x = 13.0 * i, v = std::clamp(mLevel[i], 0.0, 1.0) * h;
                roundedRectPath(t, {x, 0, 8.0, h}, 4.0);
                t.save();
                t.clipPath();
                fillRounded(t, {x, 0, 8.0, h}, 0, artboard::Color{0.08, 0.08, 0.09, 0.92});
                const auto part = [&](double from, double to, const artboard::Color &c) {
                    const double top = std::min(v, to * h);
                    if (top > from * h) fillRounded(t, {x, h - top, 8.0, top - from * h}, 0, c);
                };
                part(0.0, 0.62, palette::success());
                part(0.62, 0.86, palette::warning());
                part(0.86, 1.0, palette::destructive());
                t.restore();
            }
        }

    private:
        const video::PreviewScopes *mScopes;
        double mLast = -1, mLevel[2] = {0, 0};
    };

    class Legend : public Readout
    {
    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            lift(t);
            fillRounded(t, localBounds(), radius::chip(), look::glass());
            for (int i = 0; i < 6; ++i)
            {
                const look::Band &b = look::band(5 - i);
                const double cy = 8.0 + 17.0 * (i + 0.5);
                fillRounded(t, {10.0, cy - 5.0, 10.0, 10.0}, 3.0, artboard::Color::hex(b.rgb));
                drawLabel(t, b.name, 27.0, cy, width.value() - 34.0, type::caption(), font::sans(), palette::white());
            }
        }
    };

    /** Under the shell's own clock, which it draws over every app in light letters: on a white picture they would be lost. */
    class TopShade : public artboard::Segment
    {
    public:
        TopShade() { inputTransparent = true; }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), solid = height.value() * 0.55, h = height.value();
            const artboard::Color dark{0, 0, 0, 0.62};
            fillRounded(t, {0, 0, w, solid}, 0, dark);
            t.beginPath();
            t.moveTo(0, solid);
            t.lineTo(w, solid);
            t.lineTo(w, h);
            t.lineTo(0, h);
            t.closePath();
            t.setLinearFill(0, solid, 0, h, dark, withAlpha(dark, 0.0));
            t.fillPath();
        }
    };

    /** The red frame of a take, around the whole screen and over the dark band, so its upper edge is as red as the others. */
    class TallyFrame : public artboard::Segment
    {
    public:
        TallyFrame() { inputTransparent = true; }
        double amount = 0;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            if (amount <= 0) return;
            const double w = width.value(), h = height.value();
            t.beginPath();
            t.moveTo(1.5, 1.5);
            t.lineTo(w - 1.5, 1.5);
            t.lineTo(w - 1.5, h - 1.5);
            t.lineTo(1.5, h - 1.5);
            t.closePath();
            t.setStroke(withAlpha(signal::recording(), amount), 3.0);
            t.strokePath();
        }
    };

    /**
     *  A sheet from the left over the live picture: its name, a line of words and its rows, all of it in one scroller. It slides
     *  36 dp and fades; leaving, it is gone before it has stopped (arstro.rule.animation, rule 3).
     */
    class SheetView : public artboard::Segment
    {
    public:
        explicit SheetView(std::string title) : mBody(std::make_shared<Body>())
        {
            mBody->title = std::move(title);
            mScroll = std::make_shared<TouchScroll>();
            mScroll->setContent(mBody);
            addChild(mScroll);
            opacity.set(0.0);
            x.set(-kSlide);
            enabled = false;
        }
        void setAbout(const std::string &s) { mBody->about.set(s); }
        void add(const std::shared_ptr<artboard::Segment> &s) { mBody->addChild(s); }
        /** How far down the words reach, for a sheet of this inner width. */
        double head(double inner) const { return 38.0 + 18.0 * (double)linesOf(mBody->about.text(), inner, type::label()).size() + 8.0; }

        void setOpen(bool on, double nowMs)
        {
            if (on == mOpen) return;
            mOpen = on;
            enabled = on;
            if (on && isFadedOut()) mScroll->resetToTop();
            const bool still = artboard::reducedMotion();
            if (still) x.set(0.0);
            else x.animateTo(on ? 0.0 : -kSlide, on ? 280.0 : 240.0, on ? artboard::Easing::EaseOutCubic : artboard::Easing::EaseInCubic, nowMs);
            opacity.animateTo(on ? 1.0 : 0.0, kFade, artboard::Easing::EaseInOutSine, nowMs);
        }
        bool open() const { return mOpen; }
        TouchScroll &scroller() { return *mScroll; }
        /** `inset`: what the shell draws over at the top; `contentH`: the rows; `pad`: the margin at the sides. */
        void arrange(double w, double h, double inset, double insetBottom, double pad, double contentH)
        {
            width.set(w);
            height.set(h);
            mScroll->x.set(pad);
            mScroll->y.set(inset);
            mScroll->width.set(w - pad - 4.0);  // the bar stands in the margin
            mScroll->height.set(h - inset);
            mBody->inner = w - 2 * pad;
            mBody->width.set(w - pad - 4.0);
            mBody->height.set(contentH + insetBottom + 12.0);
            mScroll->setContentHeight(contentH + insetBottom + 12.0);
        }
        static constexpr double kSlide = 36.0, kFade = 220.0;

    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), h = height.value();
            // It begins further left than it stands, so that no gap opens beside it while it slides.
            fillRounded(t, {-kSlide, 0, w + kSlide, h}, 0, look::sheet());
            fillRounded(t, {w - 1.0, 0, 1.0, h}, 0, surface::hairline());
        }

    private:
        class Body : public artboard::Segment
        {
        public:
            std::string title;
            FadeText about;
            double inner = 300;
            void advance(double nowMs) override { about.advance(nowMs); artboard::Segment::advance(nowMs); }

        protected:
            void onPaint(artboard::IRenderTarget &t) const override
            {
                drawLabel(t, title, 0, 22.0, inner, type::title(), font::sansMedium(), palette::white());
                about.paint([&](const std::string &s, double a) {
                    double y = 38.0 + 9.0;
                    for (const std::string &l : linesOf(s, inner, type::label())) { drawLabel(t, l, 0, y, inner + 1.0, type::label(), font::sans(), withAlpha(look::small(), a)); y += 18.0; }
                });
            }
        };
        std::shared_ptr<Body> mBody;
        std::shared_ptr<TouchScroll> mScroll;
        bool mOpen = false;
    };
}
}
