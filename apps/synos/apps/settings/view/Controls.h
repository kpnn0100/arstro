/*
 *  synos.settings — the controls the design's settings use and the kit does not have.
 *
 *  A few values side by side, many values as chips, a range on a line, a number with - and +, the
 *  accent dots, and words that cross-fade. They live here because one app uses them; when a second
 *  one does, they move to kit/Widgets.h.
 *
 *  All of them show TWO things (R-SET-6, R-SET-8): the value the service has, and the value that was
 *  asked and not yet confirmed. The highlight goes to the asked value at the tap, dimmed; it fills when
 *  the service agrees, and travels back when it does not.
 */
#pragma once
#include "Widgets.h"
#include "Icons.h"
#include "../model/Row.h"
#include <vector>

namespace arstro
{
namespace settings
{
    using namespace arstro::kit;

    /** Surfaces and sizes of the design's settings that are not tokens of the kit. */
    namespace look
    {
        inline artboard::Color track() { return artboard::Color::hex(0x0E0E10); }      // the well of a choice
        inline artboard::Color highlight() { return artboard::Color::hex(0x34353A); }  // the chosen part of it
        inline artboard::Color group() { return palette::whiteAlpha(0.045); }
        inline artboard::Color well() { return artboard::Color::hex(0x191919); }       // the strip of numbers
        inline artboard::Color radioOff() { return artboard::Color::hex(0x555555); }
        inline artboard::Color muted() { return artboard::Color::hex(0x7E7E7E); }      // the design's small text
        inline artboard::Color error() { return artboard::Color::hex(0xF08A84); }
        inline double choiceRadius() { return 14.0; }
        inline double choiceInner() { return 10.0; }
        inline constexpr double waiting() { return 0.45; }   // the highlight of a value nobody confirmed yet
        inline constexpr double disabled() { return 0.45; }
        inline constexpr double subSize() { return 12.5; }
        inline constexpr double subLine() { return 17.0; }
    }

    /** Words that change by cross-fading, never in one frame. Wrapped to a width when it is painted. */
    class FadeText
    {
    public:
        void set(const std::string &s, const artboard::Color &c)
        {
            if (s == mNew && c.r == mInk.r && c.g == mInk.g && c.b == mInk.b) return;
            if (!mPlaced) { mNew = s; mInk = c; mPlaced = true; return; }
            mOld = mNew;
            mOldInk = mInk;
            mNew = s;
            mInk = c;
            mStart = true;
            mMix.set(0.0);
        }
        void placeNext() { mPlaced = false; mMix.set(1.0); mStart = false; mOld.clear(); }
        const std::string &text() const { return mNew; }
        void advance(double nowMs)
        {
            if (mStart) { mStart = false; mMix.animateTo(1.0, motion::dissolve(), artboard::Easing::Linear, nowMs); }
            mMix.update(nowMs);
        }
        void drawLine(artboard::IRenderTarget &t, double x, double cy, double w, double size, const char *face, double alpha, Align align = Align::Left) const
        {
            const double k = mMix.value();
            if (k < 1.0) drawLabel(t, mOld, x, cy, w, size, face, withAlpha(mOldInk, alpha * (1.0 - k)), align);
            drawLabel(t, mNew, x, cy, w, size, face, withAlpha(mInk, alpha * k), align);
        }
        void drawLines(artboard::IRenderTarget &t, double x, double y, double w, double size, double lead, double alpha) const
        {
            const double k = mMix.value();
            const auto each = [&](const std::string &s, artboard::Color c) {
                double cy = y + lead * 0.5;
                for (const std::string &l : lines(t, s, w, size)) { drawLabel(t, l, x, cy, w, size, font::sans(), c); cy += lead; }
            };
            if (k < 1.0) each(mOld, withAlpha(mOldInk, alpha * (1.0 - k)));
            each(mNew, withAlpha(mInk, alpha * k));
        }
        double height(artboard::IRenderTarget &t, double w, double size, double lead) const { return lead * (double)lines(t, mNew, w, size).size(); }
        double lineWidth(artboard::IRenderTarget &t, double size, const char *face) const { return t.measureText(mNew, size, face); }

    private:
        static std::vector<std::string> lines(artboard::IRenderTarget &t, const std::string &s, double w, double size)
        {
            std::vector<std::string> out;
            size_t i = 0;
            while (i < s.size())
            {
                const size_t e = std::min(s.find('\n', i), s.size());
                for (std::string &l : wrapText(t, s.substr(i, e - i), w, size, font::sans(), 6)) out.push_back(std::move(l));
                i = e + 1;
            }
            return out;
        }
        std::string mOld, mNew;
        artboard::Color mInk{}, mOldInk{};
        artboard::Property mMix{1.0};
        bool mPlaced = false, mStart = false;
    };

    /** A control inside a row. `show` gives it the row; a tap comes back through `onPick`. */
    class Control : public artboard::Segment
    {
    public:
        std::function<void(const std::string &)> onPick;
        /** `animate` is false for the first placement only. */
        virtual void show(const Row &r, bool animate) = 0;
        /** The height it needs at this width. */
        virtual double measure(artboard::IRenderTarget &, double) { return metric::touchTarget(); }
        /** The place of option `i`, for the trace (R-SET-21). */
        virtual artboard::Rect partRect(size_t) const { return localBounds(); }
        virtual bool held() const { return false; }

    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }
        static bool isTap(const artboard::Gesture &g) { return g.type == artboard::Gesture::Type::Click || g.type == artboard::Gesture::Type::DoubleClick; }
        static bool isPress(const artboard::Gesture &g)
        {
            using T = artboard::Gesture::Type;
            return g.type == T::Down || g.type == T::Up || g.type == T::Drop;
        }
        void pick(const std::string &v) { if (onPick) onPick(v); }
    };

    /** Where a highlight goes: to the asked value while one waits, else to the service's own. */
    struct Target
    {
        int index = -1;
        bool waiting = false;
        static Target of(const Row &r)
        {
            Target t;
            const std::string &v = r.pending ? r.wanted : r.current;
            for (size_t i = 0; i < r.options.size(); ++i)
                if (r.options[i].value == v) t.index = (int)i;
            t.waiting = r.pending;
            return t;
        }
    };

    /** A few values side by side. The highlight slides to the chosen one. */
    class ChoiceControl : public Control
    {
    public:
        void show(const Row &r, bool animate) override
        {
            mOptions = r.options;
            mWanted = Target::of(r);
            if (!animate || !mPlaced)
            {
                mApplied = mWanted;
                if (mWanted.index >= 0) mPos.set(mWanted.index);
                mShown.set(strength(mWanted));
                mPlaced = true;
            }
        }
        artboard::Rect partRect(size_t i) const override
        {
            const double w = (width.value() - 2 * space::half()) / std::max<size_t>(1, mOptions.size());
            return {space::half() + w * (double)i, 0, w, height.value()};
        }
        double position() const { return mPos.value(); }
        double strengthNow() const { return mShown.value(); }

        void advance(double nowMs) override
        {
            if (mWanted.index != mApplied.index || mWanted.waiting != mApplied.waiting)
            {
                if (mWanted.index >= 0 && mWanted.index != mApplied.index)
                {
                    if (mShown.value() <= 0.0) mPos.set(mWanted.index);  // it was not seen: nowhere to travel from
                    else mPos.animateTo(mWanted.index, motion::fade(), artboard::Easing::EaseInOutCubic, nowMs);
                }
                mShown.animateTo(strength(mWanted), motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
                mApplied = mWanted;
            }
            mPos.update(nowMs);
            mShown.update(nowMs);
            Control::advance(nowMs);
        }

    protected:
        static double strength(const Target &t) { return t.index < 0 ? 0.0 : t.waiting ? look::waiting() : 1.0; }

        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            if (isPress(g)) return true;
            if (!isTap(g) || mOptions.empty()) return false;
            const double w = (width.value() - 2 * space::half()) / (double)mOptions.size();
            const int i = std::clamp((int)((local.x - space::half()) / std::max(1.0, w)), 0, (int)mOptions.size() - 1);
            if (mOptions[(size_t)i].enabled) pick(mOptions[(size_t)i].value);
            return true;
        }

        void onPaint(artboard::IRenderTarget &t) const override
        {
            fillRounded(t, localBounds(), look::choiceRadius(), look::track());
            const double w = (width.value() - 2 * space::half()) / std::max<size_t>(1, mOptions.size()), h = height.value(), pos = mPos.value(), k = mShown.value();
            fillRounded(t, {space::half() + w * pos, space::half(), w, h - 2 * space::half()}, look::choiceInner(), withAlpha(look::highlight(), k));
            for (size_t i = 0; i < mOptions.size(); ++i)
            {
                const double near = std::clamp(1.0 - std::fabs(pos - (double)i), 0.0, 1.0) * k;
                const artboard::Color ink = mix(palette::secondaryForeground(), palette::white(), near);
                drawLabel(t, mOptions[i].label, space::half() + w * (double)i + 3.0, h * 0.5, w - 6.0, type::label(), font::sans(),
                          withAlpha(ink, mOptions[i].enabled ? 1.0 : look::disabled()), Align::Center);
            }
        }

    private:
        std::vector<Option> mOptions;
        Target mWanted, mApplied;
        artboard::Property mPos{0.0}, mShown{0.0};
        bool mPlaced = false;
    };

    /** Many values, wrapped over as many lines as they need. The chosen chip fills with the accent. */
    class ChipsControl : public Control
    {
    public:
        void show(const Row &r, bool animate) override
        {
            // The same value keeps its own fade when the list around it changes.
            std::vector<Chip> next;
            const std::string &v = r.pending ? r.wanted : r.current;
            for (const Option &o : r.options)
            {
                Chip c;
                c.option = o;
                bool fresh = true;
                for (const Chip &old : mChips)
                    if (old.option.value == o.value) { c = old; c.option = o; fresh = false; }
                c.goal = o.value != v ? 0.0 : r.pending ? look::waiting() : 1.0;
                if (!animate || fresh) { c.on.set(c.goal); c.applied = c.goal; }
                next.push_back(c);
            }
            mChips = std::move(next);
        }
        double measure(artboard::IRenderTarget &t, double w) override
        {
            double x = 0, y = 0;
            for (Chip &c : mChips)
            {
                const double cw = std::min(w, t.measureText(c.option.label, type::label(), font::sans()) + 28.0);
                if (x > 0 && x + cw > w) { x = 0; y += metric::touchTarget(); }
                c.box = {x, y, cw, metric::touchTarget()};
                x += cw + space::gap();
            }
            return y + metric::touchTarget();
        }
        artboard::Rect partRect(size_t i) const override { return i < mChips.size() ? mChips[i].box : artboard::Rect{}; }
        void advance(double nowMs) override
        {
            for (Chip &c : mChips)
            {
                if (c.goal != c.applied) { c.applied = c.goal; c.on.animateTo(c.goal, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
                c.on.update(nowMs);
            }
            Control::advance(nowMs);
        }

    protected:
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            if (isPress(g)) return true;
            if (!isTap(g)) return false;
            for (const Chip &c : mChips)
                if (c.box.contains(local) && c.option.enabled) { pick(c.option.value); break; }
            return true;
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            for (const Chip &c : mChips)
            {
                const artboard::Rect b{c.box.x, c.box.y + 6.0, c.box.w, c.box.h - 12.0};  // 36 dp seen, 48 dp to touch
                const double on = c.on.value(), a = c.option.enabled ? 1.0 : look::disabled();
                fillRounded(t, b, radius::chip(), withAlpha(mix(surface::tile(), withAlpha(palette::primary(), 0.34), on), a));
                drawLabel(t, c.option.label, b.x + 8.0, b.y + b.h * 0.5, b.w - 16.0, type::label(), font::sans(), withAlpha(mix(palette::secondaryForeground(), palette::white(), on), a), Align::Center);
            }
        }

    private:
        struct Chip
        {
            Option option;
            artboard::Rect box{};
            artboard::Property on{0.0};
            double goal = 0, applied = 0;
        };
        std::vector<Chip> mChips;
    };

    /** The kit's slider on a thin line, for any range; the finger sends at most one value in 50 ms and
     *  always the last one. */
    class RangeControl : public Control
    {
    public:
        RangeControl()
        {
            mSlider = std::make_shared<Line>();
            mSlider->onChange = [this](double v) { mDragged = v; mUnsent = true; };
            addChild(mSlider);
        }
        void show(const Row &r, bool) override
        {
            mMin = r.min;
            mMax = r.max;
            mDecimals = r.decimals;
            mSlider->icon = iconNamed(r.icon);
            // While a value waits the thumb stays where the finger left it.
            const double v = r.pending ? std::atof(r.wanted.c_str()) : r.number;
            if (!mUnsent) mSlider->setValue(mMax > mMin ? (v - mMin) / (mMax - mMin) : 0.0);
        }
        bool held() const override { return mSlider->dragging(); }
        double valueShown() const { return mMin + mSlider->shownValue() * (mMax - mMin); }
        void advance(double nowMs) override
        {
            mSlider->x.set(0);
            mSlider->y.set(0);
            mSlider->width.set(width.value());
            mSlider->height.set(height.value());
            mSlider->enabled = enabled;
            if (mUnsent && (nowMs - mSentAt >= 50.0 || !mSlider->dragging()))
            {
                mUnsent = false;
                mSentAt = nowMs;
                pick(formatNumber(mMin + mDragged * (mMax - mMin), mDecimals));
            }
            Control::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &) const override { return false; }  // the slider inside takes the touch

    private:
        class Line : public TouchSlider
        {
        public:
            Line() : TouchSlider(icons::kVolume) {}
            const icons::IconPath *icon = nullptr;

        protected:
            double lead() const { return icon ? 36.0 : 0.0; }
            double travel() const override { return width.value() - lead() - kThumb; }
            void onPaint(artboard::IRenderTarget &t) const override
            {
                const double cy = height.value() * 0.5, g = metric::glyph(), v = shownValue(), x = lead();
                if (icon) drawIcon(t, *icon, {0, cy - g * 0.5, g, g}, palette::secondaryForeground());
                fillRounded(t, {x, cy - 3.0, width.value() - x, 6.0}, radius::pill(), palette::whiteAlpha(0.10));
                fillRounded(t, {x, cy - 3.0, kThumb * 0.5 + v * travel(), 6.0}, radius::pill(), palette::primary());
                const double d = kThumb * (1.0 + 0.2 * TouchSlider::held()), cx = x + kThumb * 0.5 + v * travel();
                fillRounded(t, {cx - d * 0.5, cy - d * 0.5, d, d}, radius::pill(), palette::white());
            }

        private:
            static constexpr double kThumb = 24.0;
        };
        std::shared_ptr<Line> mSlider;
        double mMin = 0, mMax = 1, mDragged = 0, mSentAt = -1e9;
        int mDecimals = 0;
        bool mUnsent = false;
    };

    /** A number between - and +. A held button goes on by itself, after a moment. */
    class StepperControl : public Control
    {
    public:
        static constexpr double kNumberW = 84.0;
        static double wide() { return 2 * metric::touchTarget() + kNumberW; }
        bool held() const override { return mPressed != 0; }
        void show(const Row &r, bool) override
        {
            mRow = r;
            if (!mPressed) mValue = std::atof((r.pending ? r.wanted : currentValue(r)).c_str());
            mText.set(formatNumber(mValue, r.decimals), r.pending ? palette::secondaryForeground() : palette::foreground());
        }
        artboard::Rect partRect(size_t i) const override { return {i == 0 ? 0.0 : width.value() - metric::touchTarget(), 0, metric::touchTarget(), height.value()}; }
        void advance(double nowMs) override
        {
            if (mPressed)
            {
                if (mNext < 0) mNext = nowMs + 400.0;
                else if (nowMs >= mNext) { mNext = nowMs + 80.0; mRepeated = true; step(mPressed); }
            }
            for (const int i : {0, 1})
            {
                const int on = mPressed == (i ? 1 : -1);
                if (on != mPressSeen[i]) mPress[i].animateTo(on, on ? motion::press() : motion::fade(), artboard::Easing::EaseOutCubic, nowMs);
                mPressSeen[i] = on;
                mPress[i].update(nowMs);
            }
            mText.advance(nowMs);
            Control::advance(nowMs);
        }

    protected:
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            const int side = local.x < metric::touchTarget() ? -1 : local.x > width.value() - metric::touchTarget() ? 1 : 0;
            if (g.type == T::Down) { mPressed = side; mNext = -1.0; mRepeated = false; return true; }
            if (g.type == T::Up || g.type == T::Drop || g.type == T::DragStart) { mPressed = 0; return g.type != T::DragStart; }
            if (!isTap(g)) return false;
            if (side && !mRepeated) step(side);
            return true;
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double h = height.value(), g = metric::glyph();
            for (const size_t i : {0, 1})
            {
                const artboard::Rect b = partRect(i);
                fillRounded(t, b, radius::chip(), mix(surface::tile(), surface::tilePressed(), mPress[i].value()));
                drawIcon(t, i ? icons::kAdd : icons::kSetMinus, {b.x + (b.w - g) * 0.5, (h - g) * 0.5, g, g}, palette::foreground());
            }
            mText.drawLine(t, metric::touchTarget(), h * 0.5, width.value() - 2 * metric::touchTarget(), type::body(), font::monoMedium(), 1.0, Align::Center);
        }

    private:
        void step(int way)
        {
            const double v = std::clamp(mValue + way * mRow.step, mRow.min, mRow.max);
            if (v == mValue) return;
            mValue = v;
            pick(formatNumber(v, mRow.decimals));
        }
        Row mRow;
        FadeText mText;
        double mValue = 0, mNext = -1.0;
        int mPressed = 0, mPressSeen[2] = {0, 0};
        artboard::Property mPress[2];
        bool mRepeated = false;
    };

    /** The accent colours as dots; the chosen one wears a ring that travels to a new choice. A colour that
     *  is none of them (set from elsewhere) has no ring. */
    class SwatchControl : public Control
    {
    public:
        void show(const Row &r, bool animate) override
        {
            const std::string v = r.pending ? r.wanted : r.current;
            mWanted = -1;
            for (int i = 0; i < accents::count(); ++i)
                if (parseColor(v, {}).r == colour(i).r && parseColor(v, {}).g == colour(i).g && parseColor(v, {}).b == colour(i).b) mWanted = i;
            if (!animate || !mPlaced)
            {
                mApplied = mWanted;
                if (mWanted >= 0) mPos.set(mWanted);
                mRing.set(mWanted >= 0 ? 1.0 : 0.0);
                mPlaced = true;
            }
        }
        artboard::Rect partRect(size_t i) const override { return {centre((int)i) - metric::touchTarget() * 0.5, 0, metric::touchTarget(), height.value()}; }
        void advance(double nowMs) override
        {
            if (mWanted != mApplied)
            {
                if (mWanted >= 0)
                {
                    if (mRing.value() <= 0.0) mPos.set(mWanted);
                    else mPos.animateTo(mWanted, motion::move(), artboard::Easing::EaseInOutCubic, nowMs);
                }
                mRing.animateTo(mWanted >= 0 ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
                mApplied = mWanted;
            }
            mPos.update(nowMs);
            mRing.update(nowMs);
            Control::advance(nowMs);
        }

    protected:
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            if (isPress(g)) return true;
            if (!isTap(g)) return false;
            pick(accents::at(std::clamp((int)std::lround((local.x - centre(0)) / kPitch), 0, accents::count() - 1)).hex);
            return true;
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double cy = height.value() * 0.5, d = metric::swatch(), pos = mPos.value(), ring = mRing.value();
            for (int i = 0; i < accents::count(); ++i) fillRounded(t, {centre(i) - d * 0.5, cy - d * 0.5, d, d}, radius::pill(), colour(i));
            if (ring <= 0.0) return;
            const double rd = d + 6.0, cx = centre(0) + kPitch * pos;
            roundedRectPath(t, {cx - rd * 0.5, cy - rd * 0.5, rd, rd}, radius::pill());
            t.setStroke(withAlpha(palette::white(), ring), metric::ring());
            t.strokePath();
        }

    private:
        static constexpr double kPitch = 52.0;
        static artboard::Color colour(int i) { return parseColor(accents::at(i).hex, palette::primary()); }
        double centre(int i) const { return 20.0 + kPitch * i; }
        artboard::Property mPos{0.0}, mRing{0.0};
        int mWanted = -1, mApplied = -1;
        bool mPlaced = false;
    };
}
}
