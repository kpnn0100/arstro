/*
 *  synos-shell — what lies over everything else: the toast, the dialog and the lock screen
 *  (R-TOAST, R-DIALOG, R-LOCK).
 *
 *  Each view remembers when it was asked for and when it began to leave; `pose()` turns those into
 *  a place and an opacity (host/Poses.h), so the compositor moves a finished picture.
 *
 *  Text can only be measured while a render target has a context, and a dialog's size depends on
 *  its text: `measure()` is called by the host with one, once, when the content changes.
 */
#pragma once
#include "../kit/TextField.h"
#include "Poses.h"
#include "Views.h"

namespace arstro
{
namespace shell
{
    class ToastView : public artboard::Segment
    {
    public:
        /** True when there is something new to measure and draw. */
        bool sync(const Toast &toast, double nowMs);
        void measure(artboard::IRenderTarget &t, double screenW);
        pose::Pose pose(double nowMs) const;
        bool visible(double nowMs) const { return pose(nowMs).alpha > 0.0; }
        static constexpr double kHeight = 44.0;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;

    private:
        Toast mToast;
        double mIn = -1.0, mOut = -1.0;
    };

    class DialogView : public artboard::Segment
    {
    public:
        explicit DialogView(Dispatch dispatch);
        /** `front` = the dialog to show, or null. True when there is something new to measure. */
        bool sync(const Dialog *front, double nowMs);
        void measure(artboard::IRenderTarget &t);
        /** `covered` = dp at the bottom that the keyboard takes when it is up. */
        void layout(double w, double h, double covered);
        /** A field's text and selection are the service's: shown again whenever they change. */
        void edit(const Dialog *front, bool focused, double nowMs);
        /** How far the whole card goes up to stand above the keyboard; the host moves the finished picture. */
        double lift() const { return mLift; }
        bool asksText() const { return mShown.asksText; }
        artboard::Rect fieldRect() const { return {mField->x.value(), mField->y.value(), mField->width.value(), mField->height.value()}; }
        pose::Pose pose(double nowMs) const;
        bool visible(double nowMs) const { return mShown.id && pose(nowMs).alpha > 0.0; }
        bool busy(double nowMs) const { return mBusy.busy(nowMs) || mScroll->moving() || mField->animating(nowMs); }
        void touched(double nowMs) { mBusy.touch(nowMs); }
        artboard::Rect card() const { return mCard; }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;

    private:
        void answer(const std::string &a);
        Dispatch mDispatch;
        Dialog mShown;
        std::shared_ptr<kit::PushButton> mOk, mCancel;
        std::shared_ptr<kit::TouchScroll> mScroll;
        std::shared_ptr<artboard::Segment> mOptions;
        std::shared_ptr<kit::TextField> mField;
        double mLift = 0;
        int mLines = 0;   // of the body, as many as there is room for
        std::vector<std::string> mBody;
        double mOkW = 0, mCancelW = 0, mMeasuredW = -1;
        artboard::Rect mCard;
        double mIn = -1.0, mOut = -1.0;
        BusyClock mBusy;
    };

    class LockView : public artboard::Segment
    {
    public:
        void sync(const std::string &time, const std::string &date, double nowMs);
        bool busy(double nowMs) const { return mBusy.busy(nowMs); }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;

    private:
        std::string mTime, mDate;
        BusyClock mBusy;
    };

    /** The near-black ground with one soft bloom of the accent, shared by the wallpaper and the lock. */
    void paintGround(artboard::IRenderTarget &t, double w, double h, double bloomX, double strength);
}
}
