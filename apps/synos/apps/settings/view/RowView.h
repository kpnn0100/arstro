/*
 *  synos.settings — RowView: one Row, drawn. Title, second line, what stands at the right, and for the
 *  wider kinds one control under them. It shows what the model says and hands every tap to `onAction`;
 *  it decides nothing (R-SET-20).
 */
#pragma once
#include "Controls.h"
#include <ostream>

namespace arstro
{
namespace settings
{
    class RowView : public Pressable
    {
    public:
        explicit RowView(const Row &r) : mRow(r)
        {
            switch (r.kind)
            {
            case Row::Kind::Choice: mControl = std::make_shared<ChoiceControl>(); break;
            case Row::Kind::Chips: mControl = std::make_shared<ChipsControl>(); break;
            case Row::Kind::Slider: mControl = std::make_shared<RangeControl>(); break;
            case Row::Kind::Stepper: mControl = std::make_shared<StepperControl>(); break;
            case Row::Kind::Swatches: mControl = std::make_shared<SwatchControl>(); break;
            default: break;
            }
            if (mControl)
            {
                mControl->onPick = [this](const std::string &v) { if (onAction) onAction(mRow, v); };
                addChild(mControl);
            }
            for (size_t i = 0; i < r.stats.size(); ++i) mStats.emplace_back();
            if (r.kind == Row::Kind::Button)
            {
                mMore = std::make_shared<IconButton>(kit::icons::kSetTrash);
                mMore->onTap = [this] { if (onAction && !leaving && !mRow.moreLine.empty()) onAction(mRow, kMore); };
                addChild(mMore);
            }
            if (r.kind == Row::Kind::Keys) for (int i = 0; i < 128; ++i) mKeys.emplace_back();
            show(r, false);
        }

        std::function<void(const Row &, const std::string &)> onAction;
        /** The value of an action that is the second button of a row. */
        static constexpr const char *kMore = "\x01more";
        bool compact = false;    // a 5 inch screen: smaller figures
        bool first = true;       // no line above it
        bool leaving = false;    // its row is gone from the page: it fades out

        const Row &row() const { return mRow; }
        const Control *control() const { return mControl.get(); }

        /** Same kind and same number of figures, so this view can go on showing `r`. */
        bool fits(const Row &r) const { return r.kind == mRow.kind && r.stats.size() == mStats.size(); }

        void show(const Row &r, bool animate)
        {
            mRow = r;
            mOnGoal = strengthOf(r);
            if (!animate) { mOnApplied = mOnGoal; mOn.set(mOnGoal); mLive.set(r.enabled ? 1.0 : 0.0); mLiveApplied = r.enabled; mTitle.placeNext(); mSub.placeNext(); mValue.placeNext(); for (FadeText &s : mStats) s.placeNext(); }
            if (!r.pending) mWaited = -1.0;
            enabled = !leaving && r.enabled;
            if (mControl) { mControl->show(r, animate); mControl->enabled = r.enabled; }
            if (mMore)
            {
                mMore->enabled = mMore->visible = !leaving && !r.moreLine.empty();
                mMore->opacity.set(r.enabled ? 1.0 : look::disabled());
                if (!r.enabled) mMore->enabled = false;
            }
            if (!mKeys.empty())
            {
                for (Key &k : mKeys) k.goal = 0.0;
                for (const auto &n : r.notes) if (n.first >= 0 && n.first < 128) mKeys[(size_t)n.first].goal = 0.45 + 0.55 * n.second / 127.0;
                if (!animate) for (Key &k : mKeys) { k.on.set(k.goal); k.applied = k.goal; }
            }
            words();
        }

        void advance(double nowMs) override
        {
            if (mRow.pending && mWaited < 0) mWaited = nowMs;
            if (mRow.pending && nowMs - mWaited > 400.0 && !mSaysWaiting) { mSaysWaiting = true; words(); }
            if (mOnGoal != mOnApplied) { mOnApplied = mOnGoal; mOn.animateTo(mOnGoal, motion::fade(), artboard::Easing::EaseInOutCubic, nowMs); }
            if (mRow.enabled != mLiveApplied) { mLiveApplied = mRow.enabled; mLive.animateTo(mRow.enabled ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            mOn.update(nowMs);
            mLive.update(nowMs);
            if (mRow.kind == Row::Kind::Bar) { if (!mBarPlaced) { mBar.set(mRow.number); mBarPlaced = true; } else if (mRow.number != mBarGoal) mBar.animateTo(mRow.number, mRow.lively ? 90.0 : motion::move(), mRow.lively ? artboard::Easing::EaseOutCubic : artboard::Easing::EaseInOutCubic, nowMs); mBarGoal = mRow.number; mBar.update(nowMs); }
            for (Key &k : mKeys)
            {
                // Down at once, so eye and ear agree; up a little slower.
                if (k.goal != k.applied) { k.on.animateTo(k.goal, k.goal > k.applied ? 40.0 : motion::fade(), artboard::Easing::EaseOutCubic, nowMs); k.applied = k.goal; }
                k.on.update(nowMs);
            }
            mTitle.advance(nowMs);
            mSub.advance(nowMs);
            mValue.advance(nowMs);
            for (FadeText &s : mStats) s.advance(nowMs);
            Pressable::advance(nowMs);
        }

        /** Its height at this width, and the place of what is inside. Text is measured, so this runs with a
         *  render target, at the beginning of a frame. */
        double arrange(artboard::IRenderTarget &t, double w)
        {
            const double pad = space::pad(), inner = std::max(0.0, w - 2 * pad);
            switch (mRow.kind)
            {
            case Row::Kind::Stats:
            {
                const int n = (int)mStats.size();
                mColumns = std::max(1, std::min(n, (int)(w / 116.0)));
                if (n == 4 && mColumns == 3) mColumns = 2;  // two and two, not three and a lonely one
                return kStatH * std::ceil((double)n / mColumns);
            }
            case Row::Kind::Text: return 12.0 + mSub.height(t, inner, type::label(), 19.0) + 12.0;
            case Row::Kind::Code:
            {
                mCode.clear();
                for (const std::string &l : mRow.lines)
                    for (std::string &part : wrapText(t, l, inner - 24.0, type::caption(), font::mono(), 6)) mCode.push_back(std::move(part));
                return 12.0 + (mRow.title.empty() ? 0.0 : 26.0) + 20.0 + 19.0 * (double)mCode.size() + 12.0;
            }
            default: break;
            }
            const double sub = mSub.text().empty() ? 0.0 : mSub.height(t, subWidth(t, w), look::subSize(), look::subLine());
            if (wide())
            {
                const double top = 12.0 + 20.0 + sub + space::gap(), ch = mRow.kind == Row::Kind::Bar ? 12.0 : mRow.kind == Row::Kind::Keys ? (compact ? 64.0 : 88.0) : mControl->measure(t, inner);
                mControlH = ch;
                mControlTop = top;
                if (mControl) place(*mControl, pad, top, inner, ch);
                return top + ch + 12.0;
            }
            const double h = std::max(metric::rowH(), 12.0 + 20.0 + sub + 12.0);
            if (mMore)
            {
                (void)trailing(t, w);  // it measures the button beside it
                place(*mMore, w - pad - mButtonW - 4.0 - metric::touchTarget(), (h - metric::touchTarget()) * 0.5, metric::touchTarget(), metric::touchTarget());
            }
            if (mControl) place(*mControl, w - pad - StepperControl::wide(), (h - metric::touchTarget()) * 0.5, StepperControl::wide(), metric::touchTarget());
            return h;
        }

        bool held() const { return mControl && mControl->held(); }
        /** What is shown and where, in the coordinates of the screen (R-SET-21). */
        void trace(std::ostream &out, const std::string &page) const
        {
            const artboard::Point o = origin();
            out << "row page=" << page << " id=" << svc::quoteValue(mRow.id) << " x=" << (int)o.x << " y=" << (int)o.y << " w=" << (int)width.value() << " h=" << (int)height.value()
                << " title=" << svc::quoteValue(mRow.title) << " value=" << svc::quoteValue(valueForTrace()) << " shows=" << svc::quoteValue(mRow.value) << " enabled=" << (mRow.enabled ? "true" : "false")
                << " pending=" << (mRow.pending ? "true" : "false") << " sub=" << svc::quoteValue(mRow.sub) << " error=" << svc::quoteValue(mRow.error) << "\n";
            if (mRow.kind == Row::Kind::Button)
            {
                out << "part page=" << page << " row=" << svc::quoteValue(mRow.id) << " value=\"\" x=" << (int)(o.x + width.value() - space::pad() - mButtonW) << " y=" << (int)o.y << " w=" << (int)mButtonW << " h=" << (int)height.value() << "\n";
                if (!mRow.moreLine.empty())
                    out << "part page=" << page << " row=" << svc::quoteValue(mRow.id) << " value=more x=" << (int)(o.x + mMore->x.value()) << " y=" << (int)(o.y + mMore->y.value()) << " w=" << (int)mMore->width.value() << " h=" << (int)mMore->height.value() << "\n";
            }
            if (!mControl) return;
            const double cx = o.x + mControl->x.value(), cy = o.y + mControl->y.value();
            const size_t n = mRow.kind == Row::Kind::Stepper ? 2 : mRow.kind == Row::Kind::Slider ? 1 : mRow.options.size();
            for (size_t i = 0; i < n; ++i)
            {
                const artboard::Rect r = mControl->partRect(i);
                out << "part page=" << page << " row=" << svc::quoteValue(mRow.id) << " value=" << svc::quoteValue(i < mRow.options.size() ? mRow.options[i].value : i ? "+" : mRow.kind == Row::Kind::Stepper ? "-" : "")
                    << " x=" << (int)(cx + r.x) << " y=" << (int)(cy + r.y) << " w=" << (int)r.w << " h=" << (int)r.h << "\n";
            }
        }
        /** Set by the page each frame: where this row's corner is on the screen. */
        artboard::Point onScreen{};

    protected:
        void tapped() override
        {
            if (!onAction || leaving) return;
            if (mRow.kind == Row::Kind::Switch) onAction(mRow, strengthOf(mRow) > 0.0 ? "false" : "true");
            else if (mRow.kind == Row::Kind::Radio) onAction(mRow, "true");
            else if (mRow.kind == Row::Kind::Button) onAction(mRow, "");
        }
        bool hitTestSelf(const artboard::Point &p) const override
        {
            if (mRow.kind == Row::Kind::Button) return p.x >= width.value() - space::pad() - mButtonW && p.x <= width.value() && p.y >= 0 && p.y <= height.value();
            return (mRow.kind == Row::Kind::Switch || mRow.kind == Row::Kind::Radio) && localBounds().contains(p);
        }

        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), h = height.value(), pad = space::pad(), a = 1.0 - (1.0 - look::disabled()) * (1.0 - mLive.value());
            if (mRow.kind != Row::Kind::Button) fillRounded(t, localBounds(), 0.0, palette::whiteAlpha(0.06 * pressAmount()));
            if (mRow.kind == Row::Kind::Stats) { paintStats(t); return; }
            if (!first) fillRounded(t, {pad, 0, w - 2 * pad, 1.0}, 0.0, surface::hairline());
            if (mRow.kind == Row::Kind::Text) { mSub.drawLines(t, pad, 12.0, w - 2 * pad, type::label(), 19.0, 1.0); return; }
            if (mRow.kind == Row::Kind::Code) { paintCode(t); return; }
            if (wide())
            {
                const double readW = mRow.value.empty() ? 0.0 : std::min(w * 0.4, mValue.lineWidth(t, type::label(), face()));
                mTitle.drawLine(t, pad, 22.0, w - 2 * pad - readW - (readW > 0 ? pad : 0), type::body(), font::sans(), a);
                if (readW > 0) mValue.drawLine(t, w - pad - readW, 22.0, readW, type::label(), face(), a, Align::Right);
                mSub.drawLines(t, pad, 32.0, subWidth(t, w), look::subSize(), look::subLine(), 1.0);
                if (mRow.kind == Row::Kind::Bar)
                {
                    fillRounded(t, {pad, mControlTop, w - 2 * pad, 10.0}, radius::pill(), palette::whiteAlpha(0.08));
                    const double full = w - 2 * pad, v = std::clamp(mBar.value(), 0.0, 1.0);
                    if (mRow.centred)
                    {
                        const double a0 = std::min(v, 0.5) * full, a1 = std::max(v, 0.5) * full;
                        fillRounded(t, {pad + a0 - 5.0 * (1.0 - (a1 - a0) / full), mControlTop, std::max(10.0, a1 - a0), 10.0}, radius::pill(), palette::primary());
                    }
                    else fillRounded(t, {pad, mControlTop, std::max(10.0, full * v), 10.0}, radius::pill(), palette::primary());
                }
                if (mRow.kind == Row::Kind::Keys) paintKeys(t, pad, mControlTop, w - 2 * pad, mControlH);
                return;
            }
            const double cy = h * 0.5, x = textX(), trail = trailing(t, w), tw = std::max(0.0, w - pad - trail - (trail > 0 ? pad : 0) - x);
            if (mRow.kind == Row::Kind::Check) paintMark(t, cy);
            else if (const icons::IconPath *i = iconNamed(mRow.icon))
            {
                fillRounded(t, {pad, cy - 20.0, 40.0, 40.0}, radius::chip(), surface::tile());
                drawIcon(t, *i, {pad + 9.0, cy - 11.0, 22.0, 22.0}, withAlpha(palette::secondaryForeground(), a));
            }
            const double sub = mSub.text().empty() ? 0.0 : mSub.height(t, tw, look::subSize(), look::subLine()), top = cy - (20.0 + sub) * 0.5;
            mTitle.drawLine(t, x, top + 10.0, tw, type::body(), font::sans(), a);
            mSub.drawLines(t, x, top + 20.0, tw, look::subSize(), look::subLine(), 1.0);
            paintTrailing(t, w, cy, a);
        }

    private:
        static constexpr double kStatH = 66.0, kSwitchW = 52.0, kSwitchH = 32.0, kRadio = 22.0;

        static void place(artboard::Segment &s, double x, double y, double w, double h) { s.x.set(x); s.y.set(y); s.width.set(w); s.height.set(h); }
        /** 1 for on, dimmed while the asked value waits, 0 for off. */
        static double strengthOf(const Row &r)
        {
            if (r.kind != Row::Kind::Switch && r.kind != Row::Kind::Radio && r.kind != Row::Kind::Button) return 0.0;
            if (r.kind == Row::Kind::Button) return r.pending ? 1.0 : 0.0;
            const bool on = r.pending ? r.wanted == "true" : r.on;
            return !on ? 0.0 : r.pending ? 0.6 : 1.0;
        }
        /** The control stands under the words. */
        bool wide() const { return mRow.kind == Row::Kind::Bar || mRow.kind == Row::Kind::Keys || (mControl && mRow.kind != Row::Kind::Stepper); }
        const char *face() const { return mRow.mono ? font::monoMedium() : font::sans(); }
        double textX() const
        {
            if (mRow.kind == Row::Kind::Check) return space::pad() + 22.0 + 14.0;
            return space::pad() + (iconNamed(mRow.icon) ? 40.0 + space::pad() : 0.0);
        }
        double trailing(artboard::IRenderTarget &t, double w) const
        {
            switch (mRow.kind)
            {
            case Row::Kind::Switch: return kSwitchW;
            case Row::Kind::Radio: return kRadio;
            case Row::Kind::Stepper: return StepperControl::wide();
            case Row::Kind::Button: mButtonW = std::max(72.0, t.measureText(mRow.value, type::body(), font::sansMedium()) + 40.0); return mButtonW + (mRow.moreLine.empty() ? 0.0 : metric::touchTarget() + 4.0);
            default: return mRow.value.empty() ? 0.0 : std::min(w * 0.4, mValue.lineWidth(t, type::label(), face()));
            }
        }
        double subWidth(artboard::IRenderTarget &t, double w) const
        {
            if (wide()) return w - 2 * space::pad();
            const double trail = trailing(t, w);
            return std::max(40.0, w - space::pad() - trail - (trail > 0 ? space::pad() : 0) - textX());
        }

        void words()
        {
            if (!mRow.pending) mSaysWaiting = false;
            mTitle.set(mRow.title, palette::foreground());
            mValue.set(mRow.value, palette::secondaryForeground());
            if (!mRow.error.empty()) mSub.set(mRow.error, look::error());
            else if (mSaysWaiting) mSub.set("Waiting for " + std::string(mRow.to == "shell" ? "the shell" : "synos-" + mRow.to) + "\xE2\x80\xA6", look::muted());
            else mSub.set(mRow.sub, mRow.kind == Row::Kind::Text ? palette::secondaryForeground() : look::muted());
            for (size_t i = 0; i < mStats.size(); ++i) mStats[i].set(mRow.stats[i].first, palette::foreground());
        }
        std::string valueForTrace() const
        {
            const std::string v = currentValue(mRow);
            if (!v.empty()) return v;
            std::string s = mRow.value;
            for (const auto &p : mRow.stats) s += (s.empty() ? "" : " | ") + p.first;
            return s;
        }
        artboard::Point origin() const { return onScreen; }

        /** The 88 keys of a piano. A key that is down has the accent, stronger the harder it was struck. */
        void paintKeys(artboard::IRenderTarget &t, double x, double y, double w, double h) const
        {
            constexpr int kLow = 21, kHigh = 108, kWhite = 52;
            const auto black = [](int n) { const int k = n % 12; return k == 1 || k == 3 || k == 6 || k == 8 || k == 10; };
            const double kw = w / kWhite;
            for (const bool blacks : {false, true})
            {
                int white = 0;
                for (int n = kLow; n <= kHigh; ++n)
                {
                    const bool b = black(n);
                    const double kx = x + kw * white;
                    if (!b) ++white;
                    if (b != blacks) continue;
                    const double on = mKeys[(size_t)n].on.value();
                    const artboard::Rect r = b ? artboard::Rect{kx - kw * 0.32, y, kw * 0.64, h * 0.6} : artboard::Rect{kx + 0.5, y, kw - 1.0, h};
                    fillRounded(t, r, std::min(3.0, kw * 0.25), mix(b ? artboard::Color::hex(0x16181D) : artboard::Color::hex(0xC9CCD3), palette::primary(), on));
                    // Every C has a dot, so a hand can be found on the picture.
                    if (!b && n % 12 == 0) fillRounded(t, {kx + kw * 0.5 - 1.5, y + h - 8.0, 3.0, 3.0}, 1.5, artboard::Color::hex(n == 60 ? 0x16181D : 0x7A7E88));
                }
            }
        }
        void paintMark(artboard::IRenderTarget &t, double cy) const
        {
            const Tone n = mRow.tone;
            const icons::IconPath &i = n == Tone::Good ? icons::kCheck : n == Tone::Warn ? icons::kSetWarn : n == Tone::Bad ? icons::kClose : icons::kInfo;
            const artboard::Color c = n == Tone::Good ? palette::success() : n == Tone::Warn ? palette::warning() : n == Tone::Bad ? palette::destructive() : look::muted();
            drawIcon(t, i, {space::pad(), cy - 11.0, 22.0, 22.0}, c);
        }
        void paintTrailing(artboard::IRenderTarget &t, double w, double cy, double a) const
        {
            const double right = w - space::pad(), on = mOn.value();
            if (mRow.kind == Row::Kind::Switch)
            {
                const artboard::Rect track{right - kSwitchW, cy - kSwitchH * 0.5, kSwitchW, kSwitchH};
                fillRounded(t, track, radius::pill(), withAlpha(mix(palette::switchBackground(), palette::primary(), on), a));
                // The thumb goes all the way at the tap; only the colour waits for the service.
                fillRounded(t, {track.x + 4.0 + 20.0 * std::min(1.0, on / 0.6), track.y + 4.0, 24.0, 24.0}, radius::pill(), withAlpha(palette::white(), a));
            }
            else if (mRow.kind == Row::Kind::Radio)
            {
                const double cx = right - kRadio * 0.5;
                roundedRectPath(t, {cx - 10.0, cy - 10.0, 20.0, 20.0}, radius::pill());
                t.setStroke(withAlpha(mix(look::radioOff(), palette::primary(), on), a), metric::ring());
                t.strokePath();
                const double d = 10.0 * (0.3 + 0.7 * on);
                fillRounded(t, {cx - d * 0.5, cy - d * 0.5, d, d}, radius::pill(), withAlpha(palette::primary(), on * a));
            }
            else if (mRow.kind == Row::Kind::Button)
            {
                const double k = 1.0 - 0.03 * pressAmount(), bw = mButtonW * k, bh = 44.0 * k;
                const artboard::Rect b{right - mButtonW + (mButtonW - bw) * 0.5, cy - bh * 0.5, bw, bh};
                fillRounded(t, b, radius::chip(), palette::whiteAlpha(0.10 * pressAmount()));
                roundedRectPath(t, {b.x + 0.5, b.y + 0.5, b.w - 1.0, b.h - 1.0}, radius::chip());
                t.setStroke(palette::whiteAlpha(0.13 * a), 1.0);
                t.strokePath();
                mValue.drawLine(t, b.x + 8.0, cy, b.w - 16.0, type::body(), font::sansMedium(), a * (1.0 - 0.5 * on), Align::Center);
            }
            else if (mRow.kind != Row::Kind::Stepper && !mRow.value.empty())
            {
                const double vw = trailing(t, w);
                mValue.drawLine(t, right - vw, cy, vw, type::label(), face(), a, Align::Right);
            }
        }
        void paintStats(artboard::IRenderTarget &t) const
        {
            const double cw = width.value() / mColumns;
            fillRounded(t, localBounds(), 0.0, look::well());
            fillRounded(t, {0, 0, width.value(), 1.0}, 0.0, surface::hairline());
            for (size_t i = 0; i < mStats.size(); ++i)
            {
                const double x = cw * (double)(i % (size_t)mColumns), y = kStatH * (double)(i / (size_t)mColumns);
                if (i % (size_t)mColumns) fillRounded(t, {x, y, 1.0, kStatH}, 0.0, surface::hairline());
                if (y > 0) fillRounded(t, {x, y, cw, 1.0}, 0.0, surface::hairline());
                mStats[i].drawLine(t, x + space::pad(), y + 26.0, cw - space::pad() - 4.0, compact ? 16.0 : type::title(), font::monoMedium(), 1.0);
                drawLabel(t, mRow.stats[i].second, x + space::pad(), y + 47.0, cw - space::pad() - 4.0, type::caption(), font::sans(), look::muted());
            }
        }
        void paintCode(artboard::IRenderTarget &t) const
        {
            const double pad = space::pad(), w = width.value(), top = 12.0 + (mRow.title.empty() ? 0.0 : 26.0);
            if (!mRow.title.empty()) mTitle.drawLine(t, pad, 22.0, w - 2 * pad, type::label(), font::sans(), 1.0);
            fillRounded(t, {pad, top, w - 2 * pad, 20.0 + 19.0 * (double)mCode.size()}, radius::chip(), look::track());
            double cy = top + 10.0 + 9.5;
            for (const std::string &l : mCode) { drawLabel(t, l, pad + 12.0, cy, w - 2 * pad - 24.0, type::caption(), font::mono(), palette::secondaryForeground()); cy += 19.0; }
        }

        Row mRow;
        std::shared_ptr<Control> mControl;
        std::shared_ptr<IconButton> mMore;
        struct Key { artboard::Property on{0.0}; double goal = 0, applied = 0; };
        std::vector<Key> mKeys;
        FadeText mTitle, mSub, mValue;
        std::vector<FadeText> mStats;
        std::vector<std::string> mCode;
        artboard::Property mOn{0.0}, mLive{1.0}, mBar{0.0};
        double mOnGoal = 0, mOnApplied = 0, mWaited = -1.0, mControlTop = 0, mControlH = 0, mBarGoal = -1;
        mutable double mButtonW = 72.0;
        int mColumns = 1;
        bool mLiveApplied = true, mSaysWaiting = false, mBarPlaced = false;
    };
}
}
