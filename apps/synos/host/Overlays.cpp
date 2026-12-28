#include "Overlays.h"
#include <cmath>

namespace arstro
{
namespace shell
{
    using namespace kit;
    using artboard::Color;
    using artboard::Rect;

    static double since(double at, double nowMs) { return at < 0.0 ? -1.0 : nowMs - at; }

    void paintGround(artboard::IRenderTarget &t, double w, double h, double bloomX, double strength)
    {
        roundedRectPath(t, {0, 0, w, h}, 0);
        t.setLinearFill(0, 0, 0, h, surface::wallpaperTop(), surface::wallpaperBottom());
        t.fillPath();
        const Color a = palette::primary();
        roundedRectPath(t, {0, 0, w, h}, 0);
        t.setRadialFill(w * bloomX, -h * 0.05, std::max(w, h) * 0.62, Color{a.r, a.g, a.b, strength}, Color{a.r, a.g, a.b, 0.0});
        t.fillPath();
    }

    // ── ToastView ────────────────────────────────────────────────────────────────────────────

    bool ToastView::sync(const Toast &toast, double nowMs)
    {
        if (toast.id == 0)
        {
            if (mIn >= 0.0 && mOut < 0.0) mOut = nowMs;
            return false;
        }
        if (toast.id == mToast.id) return false;
        mToast = toast;
        mIn = nowMs;
        mOut = -1.0;
        return true;
    }

    void ToastView::measure(artboard::IRenderTarget &t, double screenW)
    {
        const double text = t.measureText(mToast.text, type::body(), font::sans());
        width.set(std::min(screenW - 2 * space::margin(), std::ceil(text) + 2 * 18.0 + 1.0));
        height.set(kHeight);
    }

    pose::Pose ToastView::pose(double nowMs) const { return pose::toast(since(mIn, nowMs), since(mOut, nowMs)); }

    void ToastView::onPaint(artboard::IRenderTarget &t) const
    {
        const Rect b = localBounds();
        fillRounded(t, b, radius::chip(), surface::toast());
        if (mToast.kind != "info")
        {
            // A bar down the left edge, cut to the toast's own corners.
            t.save();
            roundedRectPath(t, b, radius::chip());
            t.clipPath();
            fillRounded(t, {0, 0, 4.0, b.h}, 0.0, mToast.kind == "error" ? palette::destructive() : palette::warning());
            t.restore();
        }
        drawLabel(t, mToast.text, 18.0, b.h * 0.5, b.w - 36.0, type::body(), font::sans(), palette::foreground());
    }

    // ── DialogView ───────────────────────────────────────────────────────────────────────────

    DialogView::DialogView(Dispatch dispatch) : mDispatch(std::move(dispatch))
    {
        mOk = std::make_shared<PushButton>();
        mCancel = std::make_shared<PushButton>();
        mScroll = std::make_shared<TouchScroll>();
        mOptions = std::make_shared<artboard::Segment>();
        mScroll->setContent(mOptions);
        mOk->onTap = [this] { answer("ok"); };
        mCancel->onTap = [this] { answer("cancel"); };
        mField = std::make_shared<TextField>();
        mField->onSelect = [this](size_t anchor, size_t caret) {
            if (mOut < 0.0) mDispatch("text select " + std::to_string(anchor) + " " + std::to_string(caret));
        };
        mField->onAsk = [this] { if (mOut < 0.0) mDispatch("keyboard show"); };
        mField->onClear = [this] {
            if (mOut >= 0.0) return;
            mDispatch("text select 0 " + std::to_string(mField->text().size()));
            mDispatch("keyboard key backspace");
        };
        addChild(mScroll);
        addChild(mField);
        addChild(mCancel);
        addChild(mOk);
    }

    void DialogView::answer(const std::string &a)
    {
        if (mShown.id && mOut < 0.0) mDispatch("dialog answer " + std::to_string(mShown.id) + " " + a);
    }

    bool DialogView::sync(const Dialog *front, double nowMs)
    {
        const int want = front ? front->id : 0;
        if (mShown.id && want != mShown.id)
        {
            if (mOut < 0.0) { mOut = nowMs; return false; }
            if (nowMs - mOut < pose::kDialogOut) return false;  // the last one leaves before the next arrives
            mShown = Dialog{};
        }
        if (!want || mShown.id == want) return false;
        mShown = *front;
        mIn = nowMs;
        mOut = -1.0;
        mMeasuredW = -1.0;
        mOk->label = mShown.ok;
        mOk->look = mShown.danger ? PushButton::Look::Danger : PushButton::Look::Primary;
        mCancel->label = mShown.cancel;
        mOptions->clearChildren();
        for (size_t i = 0; i < mShown.options.size(); ++i)
        {
            auto b = std::make_shared<PushButton>();
            b->label = mShown.options[i];
            b->leading = true;
            const std::string n = std::to_string(i + 1);
            b->onTap = [this, n] { answer(n); };
            mOptions->addChild(b);
        }
        mField->placeholder = mShown.placeholder;
        mField->visible = mShown.asksText;
        mScroll->resetToTop();
        mBusy.touch(nowMs);
        return true;
    }

    void DialogView::measure(artboard::IRenderTarget &t)
    {
        mMeasuredW = std::min(metric::dialogMax(), width.value() - 2 * space::margin());
        const double inner = mMeasuredW - 2 * space::margin();
        mBody = wrapText(t, mShown.body, inner, type::body(), font::sans(), 6);
        const double most = (inner - space::gap()) * 0.5;
        mOkW = std::clamp(PushButton::widthFor(t, mShown.ok), 80.0, most);
        mCancelW = std::clamp(PushButton::widthFor(t, mShown.cancel), 80.0, most);
    }

    void DialogView::edit(const Dialog *front, bool focused, double nowMs)
    {
        if (!mShown.asksText) { mField->show(mShown.edit, false); return; }
        const text::TextEdit &e = front && front->id == mShown.id ? front->edit : mShown.edit;
        const text::TextEdit &had = mField->edit();
        if (e.text != had.text || e.caret != had.caret || e.anchor != had.anchor || focused != mField->focused()) mBusy.touch(nowMs, 400.0);
        mShown.edit = e;
        mField->show(e, focused);
    }

    void DialogView::layout(double w, double h, double covered)
    {
        width.set(w);
        height.set(h);
        const double pad = space::margin(), line = 22.0, row = metric::touchTarget() + space::gap();
        const double cw = std::min(metric::dialogMax(), w - 2 * pad);
        double y = pad + 26.0 + space::gap();
        const double fieldH = mShown.asksText ? metric::touchTarget() + space::gap() : 0.0;
        // Above a keyboard on a low screen there is room for less of the text.
        size_t lines = mBody.size();
        if (mShown.asksText)
            lines = std::min(lines, (size_t)std::max(1.0, std::floor((h - covered - y - 2 * space::gap() - fieldH - metric::touchTarget() - pad - 4.0) / line)));
        mLines = (int)lines;
        if (lines) y += (double)lines * line + space::gap();
        const double fieldY = y;
        y += fieldH;
        y += space::gap();
        const size_t n = mShown.options.size();
        const double buttons = metric::touchTarget() + pad;
        const double listH = n ? (double)n * row - space::gap() : 0.0;
        // A long list scrolls inside the card, so the buttons are always on the screen.
        const double room = h - 2 * space::pad() - y - buttons - space::pad();
        const double shown = n ? std::max(row, std::min(listH, room)) : 0.0;
        const double ch = y + shown + (n ? space::pad() : 0.0) + buttons;
        mCard = {std::floor((w - cw) * 0.5), std::floor((h - ch) * 0.5), cw, ch};
        // In the middle of what the keyboard leaves, and always clear of it.
        mLift = mShown.asksText ? mCard.y - std::max(4.0, std::floor((h - covered - ch) * 0.5)) : 0.0;
        mField->x.set(mCard.x + pad);
        mField->y.set(mCard.y + fieldY);
        mField->width.set(cw - 2 * pad);
        mScroll->x.set(mCard.x + pad);
        mScroll->y.set(mCard.y + y);
        mScroll->width.set(cw - 2 * pad);
        mScroll->height.set(shown);
        mScroll->setContentHeight(listH);
        mOptions->width.set(cw - 2 * pad);
        mOptions->height.set(listH);
        for (size_t i = 0; i < mOptions->children().size(); ++i)
        {
            artboard::Segment &b = *mOptions->children()[i];
            b.x.set(0);
            b.y.set((double)i * row);
            b.width.set(cw - 2 * pad);
            b.height.set(metric::touchTarget());
        }
        const double by = mCard.y + ch - pad - metric::touchTarget();
        const double right = mCard.x + cw - pad;
        const bool choice = n > 0;
        mOk->visible = !choice;
        mOk->x.set(right - mOkW);
        mCancel->x.set(right - mCancelW - (choice ? 0.0 : mOkW + space::gap()));
        mOk->width.set(mOkW);
        mCancel->width.set(mCancelW);
        for (PushButton *b : {mOk.get(), mCancel.get()}) { b->y.set(by); b->height.set(metric::touchTarget()); }
    }

    pose::Pose DialogView::pose(double nowMs) const { return pose::dialog(since(mIn, nowMs), since(mOut, nowMs)); }

    bool DialogView::handleGesture(const artboard::Gesture &g, const artboard::Point &local)
    {
        // A tap beside the card means "not now".
        if (g.type == artboard::Gesture::Type::Click && !mCard.contains(local)) answer("cancel");
        return true;
    }

    void DialogView::onPaint(artboard::IRenderTarget &t) const
    {
        const double pad = space::margin();
        fillRounded(t, mCard, radius::sheet(), palette::popover());
        double y = mCard.y + pad + 13.0;
        drawLabel(t, mShown.title, mCard.x + pad, y, mCard.w - 2 * pad, type::title(), font::sansSemiBold(), palette::foreground());
        y += 13.0 + space::gap() + 11.0;
        for (int i = 0; i < mLines; ++i)
        {
            const std::string l = i + 1 == mLines && mLines < (int)mBody.size() ? mBody[i] + " …" : mBody[i];
            drawLabel(t, l, mCard.x + pad, y, mCard.w - 2 * pad + 1.0, type::body(), font::sans(), palette::secondaryForeground());
            y += 22.0;
        }
    }

    // ── LockView ─────────────────────────────────────────────────────────────────────────────

    void LockView::sync(const std::string &time, const std::string &date, double nowMs)
    {
        if (time == mTime && date == mDate) return;
        mTime = time;
        mDate = date;
        mBusy.touch(nowMs, 50.0);
    }

    void LockView::onPaint(artboard::IRenderTarget &t) const
    {
        const double w = width.value(), h = height.value(), tw = w - 2 * space::margin();
        paintGround(t, w, h, 0.5, 0.16);
        const double size = h <= metric::shortScreen() ? 64.0 : type::displayLock();
        const double cy = h * 0.5 - size * 0.45;
        drawLabel(t, mTime, space::margin(), cy, tw, size, displayFont(), palette::foreground(), Align::Center, -0.03 * size);
        drawLabel(t, mDate, space::margin(), cy + size * 0.5 + 22.0, tw, type::body(), font::sans(), palette::secondaryForeground(), Align::Center);
        drawLabel(t, "Swipe up or tap to open", space::margin(), cy + size * 0.5 + 82.0, tw, type::label(), font::sans(),
                  palette::mutedForeground(), Align::Center);
    }
}
}
