/*
 *  synos.camera — the rows of a sheet and their controls: a few values side by side, many as chips, a range
 *  on a line, a switch, a button, a level, a text (R-CAM-8, R-CAM-10).
 *
 *  A row shows a camera::Row and gives a touch back through `onPick`. It holds no value of its own, except what a
 *  finger is moving at that moment. The design's sizes that are not kit tokens are named in `look`.
 */
#pragma once
#include "../model/Screen.h"
#include "Parts.h"
#include "TextField.h"
#include "adapter/native/CairoTarget.h"
#include <cairo/cairo.h>
#include <ostream>

namespace arstro
{
namespace camera
{
    using namespace arstro::kit;
    using parts::FadeText;

    namespace look
    {
        inline artboard::Color track() { return surface::field(); }                       // the well of a choice
        inline artboard::Color highlight() { return artboard::Color::hex(0x34353A); }     // the chosen part of it
        // Glass is a dark fill: nothing here blurs, so it is darker than the design's, whose blur did part of the work.
        // A test holds every pair of words and glass to 4.5 : 1 with pure white behind it (R-CAM-28).
        inline artboard::Color glass() { return artboard::Color{16 / 255.0, 16 / 255.0, 18 / 255.0, 0.76}; }
        inline artboard::Color sheet() { return artboard::Color{16 / 255.0, 16 / 255.0, 18 / 255.0, 0.88}; }
        inline artboard::Color onGlass() { return artboard::Color::hex(0xD6D6D6); }       // the quieter words on glass
        inline artboard::Color small() { return artboard::Color::hex(0xB0B0B0); }         // the small words on a sheet
        inline constexpr double press() { return 56.0; }                                  // nothing to press is smaller (R-CAM-27)
        inline double glassRadius() { return 14.0; }
        inline double choiceRadius() { return 14.0; }
        inline double choiceInner() { return 10.0; }
        inline double pillRadius() { return 8.0; }
        inline constexpr double waiting() { return 0.45; }    // the highlight of a value nobody confirmed yet
        inline constexpr double disabled() { return 0.45; }
        inline constexpr double subSize() { return 12.5; }
        inline constexpr double subLine() { return 17.0; }
        inline constexpr double chipH() { return 48.0; }      // seen; 56 to touch
        inline constexpr double reflow() { return 260.0; }
        /** Under a bar or a line: from silence to full scale. */
        inline double level(double dbfs) { return std::clamp((dbfs + 60.0) / 60.0, 0.0, 1.0); }
    }

    /** Text can be measured in layout too: the fonts are in the process, no page is needed. */
    inline artboard::CairoTarget &ruler()
    {
        struct Held
        {
            cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1);
            cairo_t *c = cairo_create(s);
            artboard::CairoTarget t{c};
        };
        static Held *h = new Held;  // for the life of the process, like the fonts it uses
        return h->t;
    }
    /** A word that is wider than a line (a path in a reason) goes on on the next one: the kit's wrapText would cut its end
     *  off, and a reason is shown whole (R-CAM-11). */
    inline std::string broken(const std::string &s, double w, double size)
    {
        std::string out, word;
        const auto wide = [&](const std::string &x) { return ruler().measureText(x, size, font::sans()) > w; };
        for (size_t i = 0; i <= s.size();)
        {
            if (i == s.size() || s[i] == ' ') { out += word; if (i < s.size()) out += ' '; word.clear(); ++i; continue; }
            size_t n = 1;
            while (i + n < s.size() && ((unsigned char)s[i + n] & 0xC0) == 0x80) ++n;  // a whole letter
            const std::string letter = s.substr(i, n);
            if (!word.empty() && wide(word + letter)) { out += word + ' '; word.clear(); }
            word += letter;
            i += n;
        }
        return out;
    }
    /** Words on as many lines as they need; '\n' begins a new one. Remembered: a page asks every frame. */
    inline const std::vector<std::string> &linesOf(const std::string &s, double w, double size, size_t most = 12)
    {
        static std::map<std::string, std::vector<std::string>> known;
        if (known.size() > 600) known.clear();
        const auto had = known.emplace(std::to_string((int)w) + "/" + std::to_string(size) + "/" + std::to_string(most) + "/" + s, std::vector<std::string>());
        std::vector<std::string> &out = had.first->second;
        if (!had.second) return out;
        size_t i = 0;
        while (i < s.size())
        {
            const size_t e = std::min(s.find('\n', i), s.size());
            for (std::string &l : wrapText(ruler(), broken(s.substr(i, e - i), w, size), w, size, font::sans(), most)) out.push_back(std::move(l));
            i = e + 1;
        }
        return out;
    }

    class Control : public artboard::Segment
    {
    public:
        std::function<void(const std::string &)> onPick;
        virtual void show(const Row &r, bool animate) = 0;
        virtual double measure(double) { return look::press(); }
        /** Where option `i` stands, for the trace (R-CAM-17). */
        virtual artboard::Rect part(size_t) const { return localBounds(); }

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

    /** A few values side by side; the highlight travels to the chosen one, dim until the service agrees. */
    class ChoiceControl : public Control
    {
    public:
        void show(const Row &r, bool animate) override
        {
            mOptions = r.options;
            mWanted = -1;
            for (size_t i = 0; i < mOptions.size(); ++i) if (mOptions[i].value == r.current) mWanted = (int)i;
            mStrength = mWanted < 0 ? 0.0 : r.pending ? look::waiting() : 1.0;
            if (animate && mPlaced) return;
            mPlaced = true;
            mPos.set(std::max(0, mWanted));
            mShown.set(mStrength);
            mApplied = mWanted;
            mStrengthApplied = mStrength;
        }
        artboard::Rect part(size_t i) const override { return {4.0 + cell() * (double)i, 0, cell(), height.value()}; }
        double position() const { return mPos.value(); }
        double strength() const { return mShown.value(); }
        void advance(double nowMs) override
        {
            if (mWanted != mApplied)
            {
                mApplied = mWanted;
                if (mWanted >= 0) mPos.animateTo(mWanted, 220.0, artboard::Easing::EaseInOutCubic, nowMs);
            }
            if (mStrength != mStrengthApplied)
            {
                mStrengthApplied = mStrength;
                mShown.animateTo(mStrength, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
            }
            mPos.update(nowMs);
            mShown.update(nowMs);
            Control::advance(nowMs);
        }

    protected:
        double cell() const { return (width.value() - 8.0) / (double)std::max<size_t>(1, mOptions.size()); }
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            if (isPress(g)) return true;
            if (!isTap(g) || mOptions.empty()) return false;
            const size_t i = (size_t)std::clamp((int)((local.x - 4.0) / std::max(1.0, cell())), 0, (int)mOptions.size() - 1);
            if (mOptions[i].enabled) pick(mOptions[i].value);
            return true;
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double h = height.value(), pos = mPos.value(), k = mShown.value();
            fillRounded(t, localBounds(), look::choiceRadius(), look::track());
            fillRounded(t, {4.0 + cell() * pos, 4.0, cell(), h - 8.0}, look::choiceInner(), withAlpha(look::highlight(), k));
            for (size_t i = 0; i < mOptions.size(); ++i)
            {
                const double near = std::clamp(1.0 - std::fabs(pos - (double)i), 0.0, 1.0) * k;
                drawLabel(t, mOptions[i].label, 4.0 + cell() * (double)i + 3.0, h * 0.5, cell() - 6.0, type::label(), font::sans(),
                          withAlpha(mix(look::onGlass(), palette::white(), near), mOptions[i].enabled ? 1.0 : look::disabled()), Align::Center);
            }
        }

    private:
        std::vector<Option> mOptions;
        int mWanted = -1, mApplied = -1;
        double mStrength = 0, mStrengthApplied = 0;
        bool mPlaced = false;
        artboard::Property mPos{0.0}, mShown{0.0};
    };

    /** Many values on as many lines as they need. */
    class ChipsControl : public Control
    {
    public:
        void show(const Row &r, bool animate) override
        {
            std::vector<Chip> next;
            for (const Option &o : r.options)
            {
                Chip c;
                bool fresh = true;
                for (const Chip &old : mChips) if (old.option.value == o.value) { c = old; fresh = false; }
                c.option = o;
                c.goal = o.value != r.current ? 0.0 : r.pending ? look::waiting() : 1.0;
                if (fresh || !animate) { c.on.set(c.goal); c.applied = c.goal; }
                next.push_back(c);
            }
            mChips = std::move(next);
        }
        double measure(double w) override
        {
            double x = 0, y = 0;
            for (Chip &c : mChips)
            {
                const double cw = std::min(w, std::max(look::press(), ruler().measureText(c.option.label, type::label(), font::sans()) + 28.0));
                if (x > 0 && x + cw > w + 0.5) { x = 0; y += look::press(); }
                c.box = {x, y, cw, look::press()};
                x += cw + 8.0;
            }
            return y + look::press();
        }
        artboard::Rect part(size_t i) const override { return i < mChips.size() ? mChips[i].box : artboard::Rect{}; }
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
                if (c.box.contains(local) && c.option.enabled) { const std::string v = c.option.value; pick(v); break; }
            return true;
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            for (const Chip &c : mChips)
            {
                const artboard::Rect b{c.box.x, c.box.y + (c.box.h - look::chipH()) * 0.5, c.box.w, look::chipH()};
                const double on = c.on.value(), a = c.option.enabled ? 1.0 : look::disabled();
                fillRounded(t, b, radius::chip(), withAlpha(mix(palette::whiteAlpha(0.08), palette::primary(), on), a));
                drawLabel(t, c.option.label, b.x + 6.0, b.y + b.h * 0.5, b.w - 12.0, type::label(), font::sans(),
                          withAlpha(mix(look::onGlass(), palette::white(), on), a), Align::Center);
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

    /** The kit's slider on a thin line, for any range. The thumb is the finger's while it moves. */
    class RangeControl : public Control
    {
    public:
        RangeControl()
        {
            mLine = std::make_shared<Line>();
            mLine->onChange = [this](double at) {
                const std::string v = textAt(at);
                if (v == mSent) return;
                mSent = v;
                pick(v);
            };
            addChild(mLine);
        }
        void show(const Row &r, bool) override
        {
            mRow = r;
            if (!mLine->dragging()) mSent.clear();
            mLine->setValue(place(r.number));
        }
        /** The value `at` 0..1 of the travel, as the service takes it. */
        std::string textAt(double at) const
        {
            const double v = mRow.log ? mRow.min * std::pow(mRow.max / mRow.min, at) : mRow.min + at * (mRow.max - mRow.min);
            char b[32];
            std::snprintf(b, sizeof b, mRow.step >= 1 ? "%.0f" : mRow.step >= 0.1 ? "%.1f" : "%.2f", std::round(v / mRow.step) * mRow.step);
            return std::atof(b) == 0 ? "0" : b;
        }
        void advance(double nowMs) override
        {
            mLine->width.set(width.value());
            mLine->height.set(height.value());
            Control::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &) const override { return false; }  // the line inside takes the touch

    private:
        double place(double v) const
        {
            if (mRow.max <= mRow.min) return 0;
            return mRow.log ? std::log(std::max(v, mRow.min) / mRow.min) / std::log(mRow.max / mRow.min) : (v - mRow.min) / (mRow.max - mRow.min);
        }
        class Line : public TouchSlider
        {
        public:
            Line() : TouchSlider(icons::kVolume) {}  // its icon is not drawn

        protected:
            double travel() const override { return width.value() - kThumb; }
            void onPaint(artboard::IRenderTarget &t) const override
            {
                const double cy = height.value() * 0.5, v = shownValue();
                fillRounded(t, {0, cy - 3.0, width.value(), 6.0}, radius::pill(), palette::whiteAlpha(0.10));
                fillRounded(t, {0, cy - 3.0, kThumb * 0.5 + v * travel(), 6.0}, radius::pill(), palette::primary());
                const double d = kThumb * (1.0 + 0.2 * held()), cx = kThumb * 0.5 + v * travel();
                fillRounded(t, {cx - d * 0.5, cy - d * 0.5, d, d}, radius::pill(), palette::white());
            }

        private:
            static constexpr double kThumb = 24.0;
        };
        std::shared_ptr<Line> mLine;
        Row mRow;
        std::string mSent;
    };

    /** The kit's text field; its text goes to the service when the keyboard's enter key or another place is touched. */
    class FieldControl : public Control
    {
    public:
        FieldControl()
        {
            mField = std::make_shared<kit::TextField>();
            mField->clearButton = false;
            mField->height.set(look::press());  // the kit's own is 48
            mField->onFocus = [this](bool on) { if (!on && mField->text() != mShown) pick(mField->text()); };
            addChild(mField);
        }
        void show(const Row &r, bool) override
        {
            mShown = r.value;
            mField->placeholder = r.placeholder;
            mField->setMaxLength(r.maxLength);
            mField->setKind(r.digits ? kit::TextField::Kind::Number : kit::TextField::Kind::Plain);
            if (!mField->focused()) mField->setText(r.value);
        }
        void advance(double nowMs) override
        {
            mField->width.set(width.value());
            mField->enabled = enabled;
            Control::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &) const override { return false; }

    private:
        std::shared_ptr<kit::TextField> mField;
        std::string mShown;
    };

    /**
     *  One row: a title, small words under it, and its control beside or below them. A switch and a button are
     *  touched anywhere on the row.
     */
    class RowView : public Pressable
    {
    public:
        std::function<void(const std::string &row, const std::string &value)> onPick;
        double target = 0;       // the height it needs, from arrange()
        double goal = 0;         // where the panel wants it
        bool first = false;      // no line above it
        double levels[2] = {-120, -120};  // dBFS, from the picture's page

        explicit RowView(const Row &r) : mRow(r)
        {
            using K = Row::Kind;
            if (r.kind == K::Choice) mControl = std::make_shared<ChoiceControl>();
            else if (r.kind == K::Chips) mControl = std::make_shared<ChipsControl>();
            else if (r.kind == K::Slider) mControl = std::make_shared<RangeControl>();
            else if (r.kind == K::Field) mControl = std::make_shared<FieldControl>();
            if (mControl)
            {
                mControl->onPick = [this](const std::string &v) { if (onPick) onPick(mRow.id, v); };
                addChild(mControl);
            }
        }
        const Row &row() const { return mRow; }

        void show(const Row &r, bool animate)
        {
            mRow = r;
            mSub.set(r.sub);
            mValue.set(r.value);
            enabled = r.enabled;
            if (mControl) { mControl->enabled = r.enabled; mControl->show(r, animate); }
            const bool on = r.current == "true";
            if (!animate) { mOn.set(on); mOnGoal = on; mDim.set(r.enabled ? 1.0 : look::disabled()); mBright = r.enabled; }
            mOnWanted = on;
        }
        /** Work out the height for this width and place the control. */
        void arrange(double w)
        {
            using K = Row::Kind;
            const double inner = w;
            double right = 0;
            if (mRow.kind == K::Switch) right = kSwitchW;
            else if (mRow.kind == K::Buffer || mRow.kind == K::Sound) right = 80.0;
            else if (mRow.kind == K::Button) right = ruler().measureText(mRow.value, type::label(), font::sansMedium()) + 32.0;
            else if (mRow.kind == K::Text) right = std::min(inner * 0.55, ruler().measureText(mRow.value, type::label(), font::mono()) + 1.0);
            mRight = right;
            mSubW = std::max(40.0, inner - (right > 0 ? right + 12.0 : 0.0));
            const double words = 20.0 + look::subLine() * (double)linesOf(mRow.sub, mSubW, look::subSize()).size();
            if (!mControl) { target = std::max(64.0, words + 24.0); return; }
            const double top = 12.0 + words + (mRow.kind == K::Slider ? 0.0 : space::gap()), h = mControl->measure(inner);
            mControl->x.set(0.0);
            mControl->y.set(top);
            mControl->width.set(inner);
            mControl->height.set(h);
            target = top + h + (mRow.kind == K::Slider ? 4.0 : mRow.kind == K::Chips ? 6.0 : 12.0);
        }
        void trace(std::ostream &out, const char *page) const
        {
            const artboard::Transform w = worldTransform();
            const auto line = [&](const std::string &what, const std::string &id, const std::string &value, const artboard::Rect &r, bool on) {
                out << what << " page=" << page << " id=" << svc::quoteValue(id) << " value=" << svc::quoteValue(value) << " x=" << std::lround(w.e + r.x) << " y=" << std::lround(w.f + r.y)
                    << " w=" << std::lround(r.w) << " h=" << std::lround(r.h) << " enabled=" << (on ? "true" : "false") << "\n";
            };
            const bool switched = mRow.kind == Row::Kind::Switch || mRow.kind == Row::Kind::Choice || mRow.kind == Row::Kind::Chips;
            line("row", mRow.id, switched ? mRow.current : mRow.value, localBounds(), mRow.enabled);
            if (!mControl) return;
            for (size_t i = 0; i < std::max<size_t>(1, mRow.options.size()); ++i)
            {
                artboard::Rect r = mControl->part(i);
                r.x += mControl->x.value();
                r.y += mControl->y.value();
                line("part", mRow.id, mRow.options.empty() ? "" : mRow.options[i].value, r, mRow.enabled && (mRow.options.empty() || mRow.options[i].enabled));
            }
        }

        void advance(double nowMs) override
        {
            if (mOnWanted != mOnGoal) { mOnGoal = mOnWanted; mOn.animateTo(mOnWanted ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutCubic, nowMs); }
            if (mRow.enabled != mBright) { mBright = mRow.enabled; mDim.animateTo(mBright ? 1.0 : look::disabled(), motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            mOn.update(nowMs);
            mDim.update(nowMs);
            if (mControl) mControl->opacity.set(mDim.value());
            mSub.advance(nowMs);
            mValue.advance(nowMs);
            const double dt = mLast < 0 ? 0 : std::min(0.1, (nowMs - mLast) / 1000.0);
            mLast = nowMs;
            const double goal[2] = {mRow.kind == Row::Kind::Buffer ? mRow.number : look::level(levels[0]), look::level(levels[1])};
            // A level jumps up with the sound and falls evenly, as meters do.
            for (int i = 0; i < 2; ++i) mLevel[i] = std::max(goal[i], mLevel[i] - dt * 1.2);
            Pressable::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &p) const override
        {
            return (mRow.kind == Row::Kind::Switch || mRow.kind == Row::Kind::Button) && localBounds().contains(p);
        }
        void tapped() override
        {
            if (!onPick) return;
            if (mRow.kind == Row::Kind::Switch) onPick(mRow.id, mRow.current == "true" ? "false" : "true");
            else if (mRow.kind == Row::Kind::Button) onPick(mRow.id, "");
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            using K = Row::Kind;
            const double w = width.value(), a = mDim.value(), x = 0.0, press = pressAmount();
            const double h = height.value();
            if (!first) fillRounded(t, {x, 0, w - 2 * x, 1.0}, 0.0, surface::hairline());
            const double words = 20.0 + look::subLine() * (double)linesOf(mRow.sub, mSubW, look::subSize()).size();
            const double top = mControl ? 12.0 : (h - words) * 0.5, end = w - x;
            const bool beside = mRow.kind == K::Slider || mRow.kind == K::Chips;  // the value in use, on the title's line
            const double valueW = beside ? ruler().measureText(mRow.value, type::label(), font::mono()) + 1.0 : 0.0;
            drawLabel(t, mRow.title, x, top + 10.0, (beside ? end - x - valueW - 8.0 : mSubW), type::body(), font::sans(), withAlpha(palette::foreground(), a));
            mSub.paint([&](const std::string &s, double k) {
                double y = top + 20.0 + look::subLine() * 0.5;
                for (const std::string &l : linesOf(s, mSubW, look::subSize()))
                {
                    drawLabel(t, l, x, y, mSubW + 1.0, look::subSize(), font::sans(), withAlpha(look::small(), k));  // the reason of a dimmed row is not dimmed
                    y += look::subLine();
                }
            });
            const artboard::Color ink = withAlpha(look::onGlass(), a);
            const double cy = h * 0.5;
            if (beside) drawLabel(t, mRow.value, end - valueW, top + 10.0, valueW, type::label(), font::mono(), ink, Align::Right);
            else if (mRow.kind == K::Text)
                mValue.paint([&](const std::string &s, double k) { drawLabel(t, s, end - mRight, cy, mRight, type::label(), font::mono(), withAlpha(ink, k), Align::Right); });
            else if (mRow.kind == K::Switch)
            {
                const double on = mOn.value(), d = kSwitchH - 8.0;
                fillRounded(t, {end - kSwitchW, cy - kSwitchH * 0.5, kSwitchW, kSwitchH}, radius::pill(), withAlpha(mix(palette::switchBackground(), palette::primary(), on), a));
                fillRounded(t, {end - kSwitchW + 4.0 + (kSwitchW - d - 8.0) * on, cy - d * 0.5, d, d}, radius::pill(), withAlpha(palette::white(), a));
            }
            else if (mRow.kind == K::Button)
            {
                const double k = 1.0 - 0.03 * press, bw = mRight * k, bh = 44.0 * k;
                fillRounded(t, {end - mRight * 0.5 - bw * 0.5, cy - bh * 0.5, bw, bh}, radius::chip(), withAlpha(palette::whiteAlpha(0.07 + 0.07 * press), a));
                drawLabel(t, mRow.value, end - mRight, cy, mRight, type::label(), font::sansMedium(), withAlpha(palette::foreground(), a), Align::Center);
            }
            else if (mRow.kind == K::Buffer || mRow.kind == K::Sound)
            {
                const int lines = mRow.kind == K::Sound ? 2 : 1;
                for (int i = 0; i < lines; ++i)
                {
                    const double y = cy - 3.0 + (lines == 2 ? (i ? 5.0 : -5.0) : 0.0), v = std::clamp(mLevel[i], 0.0, 1.0);
                    fillRounded(t, {end - 80.0, y, 80.0, 6.0}, radius::pill(), palette::whiteAlpha(0.10));
                    // Shorter than it is high it would be a dot that pops: then there is nothing to show.
                    const bool high = mRow.kind == K::Buffer ? v > 0.8 : v > 0.98;
                    if (v * 80.0 > 6.0) fillRounded(t, {end - 80.0, y, 80.0 * v, 6.0}, radius::pill(), withAlpha(high ? palette::destructive() : palette::success(), a));
                }
            }
        }

    private:
        static constexpr double kSwitchW = 52.0, kSwitchH = 32.0;
        Row mRow;
        std::shared_ptr<Control> mControl;
        FadeText mSub, mValue;
        double mRight = 0, mSubW = 100, mLast = -1, mLevel[2] = {0, 0};
        artboard::Property mOn{0.0}, mDim{1.0};
        bool mOnWanted = false, mOnGoal = false, mBright = true;
    };

    /**
     *  The rows of one sheet, one under the other. Rows that stay move to their new place, rows
     *  that come fade in there, rows that go fade while the others close the gap.
     */
    class PanelView : public artboard::Segment
    {
    public:
        std::function<void(const std::string &row, const std::string &value)> onPick;

        /** `loose`: no finger is on the screen, so rows may come and go. */
        void show(const std::vector<Row> &rows, double w, bool loose, double nowMs)
        {
            std::string keys;
            for (const Row &r : rows) keys += r.id + std::to_string((int)r.kind) + " ";
            const bool placed = !mRows.empty();
            if (keys != mKeys && (loose || !placed))
            {
                std::vector<std::shared_ptr<RowView>> next;
                for (const Row &r : rows)
                {
                    std::shared_ptr<RowView> v;
                    for (auto &old : mRows) if (old && old->row().id == r.id && old->row().kind == r.kind) v = std::move(old);
                    if (!v)
                    {
                        v = std::make_shared<RowView>(r);
                        v->onPick = [this](const std::string &id, const std::string &value) { if (onPick) onPick(id, value); };
                        v->show(r, false);
                        v->y.set(-1.0);  // not placed
                        if (placed) { v->opacity.set(0.0); v->opacity.animateTo(1.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
                    }
                    next.push_back(std::move(v));
                }
                for (auto &old : mRows)
                    if (old)
                    {
                        old->opacity.animateTo(0.0, 160.0, artboard::Easing::EaseInOutSine, nowMs);
                        old->enabled = false;
                        old->inputTransparent = true;
                        mLeaving.push_back(old);
                    }
                mRows = std::move(next);
                mKeys = keys;
                adopt();
            }
            double y = 0;
            for (size_t i = 0; i < mRows.size(); ++i)
            {
                RowView &v = *mRows[i];
                for (const Row &r : rows) if (r.id == v.row().id && r.kind == v.row().kind) v.show(r, true);
                v.arrange(w);
                v.first = i == 0;
                v.width.set(w);
                v.height.set(v.target);
                if (v.y.value() < 0 || !placed) v.y.set(y);
                else if (v.goal != y) v.y.animateTo(y, look::reflow(), artboard::Easing::EaseInOutCubic, nowMs);
                v.goal = y;
                y += v.target;
            }
            width.set(w);
            if (!placed) height.set(y);
            else if (mHeight != y) height.animateTo(y, look::reflow(), artboard::Easing::EaseInOutCubic, nowMs);
            mHeight = y;
        }
        void levels(const float *db) { for (auto &r : mRows) { r->levels[0] = db[0]; r->levels[1] = db[1]; } }
        void advance(double nowMs) override
        {
            artboard::Segment::advance(nowMs);
            // They stay children, unseen, until the next change of rows: a finger may be on a control now.
            mLeaving.erase(std::remove_if(mLeaving.begin(), mLeaving.end(), [](const auto &r) { return r->isFadedOut(); }), mLeaving.end());
        }
        const std::vector<std::shared_ptr<RowView>> &rows() const { return mRows; }

    private:
        void adopt()
        {
            clearChildren();
            for (auto &r : mLeaving) addChild(r);
            for (auto &r : mRows) addChild(r);
        }
        std::vector<std::shared_ptr<RowView>> mRows, mLeaving;
        std::string mKeys;
        double mHeight = 0;
    };
}
}
