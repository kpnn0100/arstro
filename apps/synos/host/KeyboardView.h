/*
 *  synos-shell — the keyboard as it is drawn (R-KEYB-1..8). What stands where, what a key says and what
 *  a finger does is core/Keyboard; here is only the picture and how it moves.
 *
 *  Three kinds of picture, so that a press redraws little: the sheet with its keys, the letter over the
 *  finger, and the other letters of a held key. The compositor moves all of them.
 */
#pragma once
#include "../core/Keyboard.h"
#include "Poses.h"
#include "Views.h"

namespace arstro
{
namespace shell
{
    /** The letter over the finger: above it, or the finger would hide what it types. */
    class KeyBubble : public artboard::Segment
    {
    public:
        static constexpr double kHeight = 56.0, kMinWidth = 52.0;
        std::string text;
        double in = -1.0, out = -1.0;
        bool stale = true;
        pose::Pose pose(double nowMs) const { return pose::keyBubble(in < 0 ? -1 : nowMs - in, out < 0 ? -1 : nowMs - out); }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
    };

    /** A held key's other letters; the lit cell travels to where the finger points. */
    class KeyOthersView : public artboard::Segment
    {
    public:
        void sync(const KeyboardModel &m, double nowMs);
        void advance(double nowMs) override;
        bool busy(double nowMs) const { return mBusy.busy(nowMs); }
        pose::Pose pose(double nowMs) const { return pose::keyBubble(mIn < 0 ? -1 : nowMs - mIn, mOut < 0 ? -1 : nowMs - mOut); }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;

    private:
        std::vector<std::vector<std::string>> mRows;
        KeyPopup mPopup;
        artboard::Spring mX{0.0}, mY{0.0};
        double mIn = -1.0, mOut = -1.0, mLast = -1.0;
        BusyClock mBusy;
    };

    class KeyboardView : public artboard::Segment
    {
    public:
        void sync(const KeyboardModel &m, double screenW, double nowMs);
        void advance(double nowMs) override;
        /** Something on the sheet changes: draw it again. */
        bool busy(double nowMs) const { return mBusy.busy(nowMs); }
        pose::KeyboardPose pose(double nowMs) const { return pose::keyboard(mFrom, mUp, nowMs - mAt); }
        const std::vector<std::unique_ptr<KeyBubble>> &bubbles() const { return mBubbles; }
        KeyOthersView &others() { return mOthers; }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;

    private:
        /** A key's plate or its word. One that is on both layers stays as it is; the rest dissolve. */
        struct Item
        {
            artboard::Rect at;
            std::string text;     // "" = a plate
            bool icon = false, letter = false;
            artboard::Color color;
            double alpha = 0.0;
            bool wanted = true;
            bool operator==(const Item &o) const;
        };
        struct Press
        {
            artboard::Rect at;
            artboard::Property amount{0.0};
            bool down = true;
        };
        void build(const KeyboardModel &m, std::vector<Item> &plates, std::vector<Item> &words) const;
        static void merge(std::vector<Item> &have, std::vector<Item> want, bool atOnce);
        double pressed(const artboard::Rect &at) const;
        void bubble(const KeyboardModel &m, double screenH, double nowMs);

        std::vector<Item> mPlates, mWords;
        std::vector<Press> mPresses;
        std::vector<std::unique_ptr<KeyBubble>> mBubbles;
        KeyOthersView mOthers;
        int mPressed = -1;
        unsigned mCount = 0;
        bool mUp = false;
        pose::KeyboardPose mFrom;
        double mAt = 0.0, mLast = -1.0;
        artboard::Color mAccent;
        BusyClock mBusy;
    };
}
}
