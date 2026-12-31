/*
 *  synos kit — TextField: one line a person types into (R-TEXT-1..4). The page's field: 48 dp high, a dark
 *  well, an accent ring while it has the focus.
 *
 *  An app creates it, places it and reads `text()`; the SDK and the shell do the rest: a tap takes the
 *  focus, the keyboard rises, what is typed arrives through type() and key(), and a TouchScroll around
 *  the field brings it above the keyboard.
 *
 *      auto name = std::make_shared<kit::TextField>();
 *      name->placeholder = "Device name";
 *      name->onChange = [&](const std::string &s) { … };
 *      name->onEnter  = [&] { save(name->text()); };
 *
 *  Text can be measured only while there is something to draw on, so the place of every letter is noted
 *  during onPaint and a finger reads the notes.
 */
#pragma once
#include "../core/TextEdit.h"
#include "Widgets.h"
#include <vector>

namespace arstro
{
namespace kit
{
    class TextField : public artboard::Segment
    {
    public:
        using Kind = text::Kind;    // Plain, Password, Number, Email, Url, Terminal
        using Enter = text::Enter;  // Done, Next, Search, Go: the word on the enter key

        std::string placeholder;
        Enter enter = Enter::Done;
        bool clearButton = true;
        /** Show a password as it is, for a button beside the field. It is told to nobody even so. */
        bool showPassword = false;
        /** With Enter::Next: the field that the enter key goes to. */
        std::weak_ptr<TextField> next;
        /** The person changed the text. Never called for setText(). */
        std::function<void(const std::string &)> onChange;
        /** The enter key. The field has let go of the focus already, unless `next` took it. */
        std::function<void()> onEnter;
        std::function<void(bool)> onFocus;

        TextField() { height.set(metric::touchTarget()); }
        ~TextField() override
        {
            if (InputFocus::get().field == this) InputFocus::get().field = nullptr;
        }

        const std::string &text() const { return mEdit.text; }
        void setText(const std::string &s) { if (s != mEdit.text) { mEdit.set(s); changed(); } }
        void setKind(Kind k) { mEdit.kind = k; changed(); }
        Kind kind() const { return mEdit.kind; }
        /** In letters (code points). 0 = no limit. */
        void setMaxLength(int n) { mEdit.maxLength = n; }
        const arstro::text::TextEdit &edit() const { return mEdit; }

        bool focused() const { return mOn; }
        /** Take the focus and ask for the keyboard, as a tap does. */
        void focus()
        {
            InputFocus &f = InputFocus::get();
            if (!mManaged)
            {
                if (f.field && f.field != this) static_cast<TextField *>(f.field)->blur();
                f.field = this;
                ++f.asked;
                ++f.reveal;
            }
            setOn(true);
        }
        void blur()
        {
            InputFocus &f = InputFocus::get();
            if (f.field == this) f.field = nullptr;
            setOn(false);
        }

        // ── what the SDK calls ───────────────────────────────────────────────────────────────
        virtual void type(const std::string &utf8)
        {
            if (mEdit.insert(utf8)) edited();
            touch();
        }
        virtual void key(const std::string &name)
        {
            if (name == "enter" || name == "tab")
            {
                const std::shared_ptr<TextField> to = next.lock();
                if (to && (name == "tab" || enter == Enter::Next)) to->focus();
                else if (name == "tab") return;
                else blur();
                if (name == "enter" && onEnter) onEnter();
                return;
            }
            bool known = false;
            if (mEdit.key(name, known)) edited();
            else changed();
            touch();
        }
        /** Where it was last drawn, in pixels of the app's buffer. */
        artboard::Rect screenRect() const { return {mScreen.e, mScreen.f, width.value() * mScreen.a, height.value() * mScreen.d}; }
        bool drawn() const { return mDrawn; }
        /** It moves by itself now (the caret's beat, an edge of the text sliding): keep drawing. */
        bool animating(double nowMs) const { return mOn && (nowMs - mTouched < kBlinkFor || mDragging || mScroll.isMoving(0.3)); }

        // ── what the shell's dialog uses: the text is the service's, not this object's ───────
        /** Show this text and selection; a finger's choice goes to `onSelect`, a tap to `onAsk`. */
        void show(const arstro::text::TextEdit &e, bool on)
        {
            mManaged = true;
            if (e.text != mEdit.text || e.anchor != mEdit.anchor || e.caret != mEdit.caret || e.kind != mEdit.kind) { mEdit = e; changed(); touch(); }
            setOn(on);
        }
        std::function<void(size_t anchor, size_t caret)> onSelect;
        std::function<void()> onAsk, onClear;

        // ── for a test ───────────────────────────────────────────────────────────────────────
        double caretX() const { return at(mEdit.caret) + inset() - mScroll.value(); }
        double scrolled() const { return mScroll.value(); }
        double focusAmount() const { return mOnAmount.value(); }
        artboard::Rect clearRect() const { return {width.value() - kClear, 0, kClear, height.value()}; }
        /** The caret's opacity `ms` after it was last moved: lit at first, then a slow even beat, then lit. */
        static double caretAlpha(double ms)
        {
            if (ms < 0.0 || ms >= kBlinkFor || artboard::reducedMotion()) return 1.0;
            return 0.5 + 0.5 * std::cos(ms / kBlink * 2.0 * M_PI);
        }
        static constexpr double kBlink = 1100.0, kBlinkFor = 11 * kBlink;

        void render(artboard::IRenderTarget &t, const artboard::Transform &parent) const override
        {
            mScreen = parent.mul(localTransform());
            mDrawn = true;
            artboard::Segment::render(t, parent);
        }

        void advance(double nowMs) override
        {
            const double dt = mNow < 0 ? 0.0 : std::min(0.05, (nowMs - mNow) / 1000.0);
            mNow = nowMs;
            if (mTouchNow) { mTouched = nowMs; mTouchNow = false; }
            ease(mOnAmount, mOn, mOnWas, nowMs);
            ease(mHint, mEdit.text.empty(), mHintWas, nowMs);
            ease(mClear, clearable(), mClearWas, nowMs);
            // Held past an edge, the selection walks on, one letter at a time.
            if (mDragging && nowMs - mWalked > 45.0 && (mDragX < inset() || mDragX > textRight()))
            {
                mWalked = nowMs;
                bool known;
                mEdit.key(mDragX < inset() ? "shift-left" : "shift-right", known);
                changed();
                selected();
            }
            // The caret is always inside; a text that has become short enough comes back.
            const double room = std::max(8.0, textRight() - inset()), x = at(mEdit.caret), end = mStops.empty() ? 0.0 : mStops.back().second;
            double want = mScroll.target();
            if (x - want > room - 2.0) want = x - room + 2.0;
            if (x < want) want = x;
            want = std::clamp(want, 0.0, std::max(0.0, end + 2.0 - room));
            mScroll.setTarget(want);
            mScroll.advance(dt, 30.0);
            artboard::Segment::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            if (!enabled) return false;
            switch (g.type)
            {
            case T::Down: mDownOnClear = clearable() && clearRect().contains(local); return true;
            case T::DragStart:
                if (mDownOnClear) return true;
                if (!mOn) take();
                mEdit.anchor = nearest(toLocal(g.start).x);
                mDragging = true;
                drag(local.x);
                return true;
            case T::Drag:
                if (mDragging) drag(local.x);
                return true;
            case T::Up:
            case T::Drop: mDragging = false; return true;
            case T::Click:
            case T::DoubleClick:
                if (mDownOnClear && clearRect().contains(local))
                {
                    if (mManaged) { if (onClear) onClear(); }
                    else { mEdit.set(""); edited(); focus(); touch(); }
                    return true;
                }
                take();
                mEdit.anchor = mEdit.caret = nearest(local.x);
                changed();
                touch();
                selected();
                return true;
            default: return false;
            }
        }

        void onPaint(artboard::IRenderTarget &t) const override
        {
            const artboard::Rect b = localBounds();
            const double on = mOnAmount.value(), cy = b.h * 0.5, size = type::body(), ring = metric::ring();
            const bool dots = mEdit.kind == Kind::Password && !showPassword;
            if (mStale || dots != mDots) measure(t, size, dots);
            fillRounded(t, b, radius::chip(), mix(surface::field(), palette::primary(), on));
            fillRounded(t, {ring, ring, b.w - 2 * ring, b.h - 2 * ring}, radius::chip() - ring, surface::field());
            const double left = inset(), right = textRight(), x0 = left - mScroll.value();
            if (mHint.value() > 0.0)
                drawLabel(t, placeholder, left, cy, right - left, size, font::sans(), withAlpha(palette::mutedForeground(), mHint.value()));
            t.save();
            t.clipRect(left - 1.0, 0, right - left + 2.0, b.h);
            if (mEdit.selected())
                fillRounded(t, {x0 + at(mEdit.from()), cy - 12.0, at(mEdit.to()) - at(mEdit.from()), 24.0}, 3.0,
                            withAlpha(palette::primary(), 0.25 + 0.15 * on));
            if (dots)
                for (size_t i = 0; i + 1 < mStops.size(); ++i)
                    fillRounded(t, {x0 + mStops[i].second + 1.5, cy - 3.5, 7.0, 7.0}, radius::pill(), palette::foreground());
            else if (!mEdit.text.empty())
            {
                t.setFill(palette::foreground());
                t.drawText(mEdit.text, x0, type::baseline(cy, size), size, font::sans(), 0.0);
            }
            if (on > 0.0)
                fillRounded(t, {x0 + at(mEdit.caret) - 0.5, cy - 10.0, 2.0, 20.0}, 1.0, withAlpha(palette::primary(), on * caretAlpha(mNow - mTouched)));
            t.restore();
            if (mClear.value() > 0.0)
            {
                const artboard::Rect c = clearRect();
                drawIcon(t, icons::kClose, {c.x + c.w * 0.5 - 8.0, cy - 8.0, 16.0, 16.0}, withAlpha(palette::secondaryForeground(), mClear.value()));
            }
        }

    private:
        static constexpr double kClear = 44.0;
        double inset() const { return 14.0; }
        double textRight() const { return std::max(inset() + 8.0, width.value() - (clearButton && mOn ? kClear : inset())); }
        bool clearable() const { return clearButton && mOn && !mEdit.text.empty(); }

        void changed() { mStale = true; }
        void touch() { mTouchNow = true; if (InputFocus::get().field == this) ++InputFocus::get().reveal; }
        void edited()
        {
            changed();
            if (onChange) onChange(mEdit.text);
        }
        void selected() { if (mManaged && onSelect) onSelect(mEdit.anchor, mEdit.caret); }
        void take()
        {
            if (mManaged) { if (onAsk) onAsk(); }
            else focus();
        }
        void setOn(bool on)
        {
            if (on == mOn) return;
            mOn = on;
            if (on) touch();
            else mDragging = false;
            if (onFocus) onFocus(on);
        }
        void drag(double x)
        {
            mDragX = x;
            mEdit.caret = nearest(std::clamp(x, inset(), textRight()));
            touch();
            selected();
        }
        static void ease(artboard::Property &p, bool want, bool &was, double nowMs)
        {
            if (want != was) p.animateTo(want ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutCubic, nowMs);
            was = want;
            p.update(nowMs);
        }

        /** Note where each letter begins: (byte, x). The last entry is the end of the text. */
        void measure(artboard::IRenderTarget &t, double size, bool dots) const
        {
            mStops.clear();
            const std::string &s = mEdit.text;
            size_t n = 0;
            for (size_t i = 0;; i = arstro::text::stepAfter(s, i), ++n)
            {
                mStops.push_back({i, dots ? 10.0 * (double)n : i ? t.measureText(s.substr(0, i), size, font::sans()) : 0.0});
                if (i >= s.size()) break;
            }
            mStale = false;
            mDots = dots;
        }
        double at(size_t byte) const
        {
            double x = 0.0;
            for (const auto &s : mStops)
                if (s.first <= byte) x = s.second;
            return x;
        }
        /** The letter boundary nearest to a finger at `x`. */
        size_t nearest(double x) const
        {
            const double in = x - inset() + mScroll.value();
            size_t best = 0;
            double least = 1e18;
            for (const auto &s : mStops)
                if (std::fabs(s.second - in) < least && s.first <= mEdit.text.size()) { least = std::fabs(s.second - in); best = s.first; }
            return best;
        }

        arstro::text::TextEdit mEdit;
        bool mManaged = false, mOn = false, mDragging = false, mDownOnClear = false, mTouchNow = false;
        bool mOnWas = false, mHintWas = true, mClearWas = false;
        artboard::Property mOnAmount{0.0}, mHint{1.0}, mClear{0.0};
        artboard::Spring mScroll{0.0};
        double mDragX = 0.0, mNow = -1.0, mTouched = -1e9, mWalked = 0.0;
        mutable bool mStale = true, mDots = false, mDrawn = false;
        mutable std::vector<std::pair<size_t, double>> mStops;
        mutable artboard::Transform mScreen;
    };
}
}
