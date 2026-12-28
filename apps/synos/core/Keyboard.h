/*
 *  synos-shell — Keyboard: the keyboard on the screen, without the screen (R-KEYB-1..6).
 *
 *  Its layouts as data, where every key stands for a given size, and what a finger on it means: which
 *  key, when a hold opens the other letters, how fast backspace repeats, when it is up. It lives in the
 *  core, like the system gestures, so all of it is tested by text lines and no view decides anything.
 *
 *  Pure: time arrives with a touch or a tick, and what was typed is returned, not sent.
 *  Lengths are dp. A key's place is measured from the sheet's own upper left corner.
 */
#pragma once
#include "TextEdit.h"
#include <string>
#include <vector>

namespace arstro
{
namespace shell
{
    namespace keyb
    {
        // The accepted page's sizes (docs/synos/design.html).
        constexpr double kShort = 520.0;              // a screen this low, or lower, has the smaller keys
        constexpr double kKeyH = 48.0, kKeyHShort = 42.0;
        constexpr double kGap = 6.0, kPadX = 8.0, kPadTop = 10.0;
        constexpr double kPadBottom = 26.0, kPadBottomShort = 22.0;
        constexpr double kKeyMax = 84.0, kWideMax = 126.0;
        constexpr double kWideScreen = 720.0;         // from here on the bottom row has room for more
        constexpr double kRiseMs = 360.0, kLeaveMs = 280.0;

        constexpr double kHoldMs = 400.0;             // resting on a letter opens its other letters
        constexpr double kCell = 48.0;                // one of those letters
        constexpr double kCellPad = 6.0;
        constexpr double kDoubleTapMs = 350.0;        // two taps on shift lock it
        constexpr double kRepeatDelayMs = 420.0, kRepeatFirstMs = 120.0, kRepeatLastMs = 32.0, kRepeatFaster = 0.86;

        /** The pause before the n-th repeat (0 = the first): shorter each time, to a limit. */
        double repeatPause(int n);
        inline double height(double screenH)
        {
            return screenH <= kShort ? kPadTop + 4 * (kKeyHShort + kGap) + kPadBottomShort : kPadTop + 4 * (kKeyH + kGap) + kPadBottom;
        }
        /** The capital of one letter, for every letter the layouts have. */
        std::string upper(const std::string &letter);
    }

    enum class KeyLayer { Letters, Symbols, More, Number };
    enum class KeyShift { Off, Once, Locked };
    enum class KeyboardPhase { Hidden, Rising, Shown, Leaving };
    enum class KeyRole { Char, Space, Shift, Backspace, Enter, Letters, Symbols, More, Layout, Hide };

    /** What a key's other letters are: up to three rows, the one nearest the finger first, words
     *  separated by spaces. The first word is what is chosen when the finger does not slide. */
    struct KeyOthers
    {
        const char *key;
        const char *rows[3];
    };
    /** A layout is this and nothing else. In `rows` ^ is shift and < is backspace. */
    struct KeyLayout
    {
        const char *id, *name, *tag;  // "vi", "Tiếng Việt", what its key says
        const char *rows[3];
        std::vector<KeyOthers> others;
    };
    const std::vector<KeyLayout> &keyLayouts();
    const KeyLayout *keyLayout(const std::string &id);  // null = no such one

    struct Key
    {
        KeyRole role = KeyRole::Char;
        std::string text;   // what it types, in small letters; else what it says
        double x = 0, y = 0, w = 0, h = 0;
    };

    /** The other letters while they are open. Cell (row, col) is `row` cells up and `col` cells to the
     *  right of the first one, or to the left when `mirrored`, so the first is always over the finger. */
    struct KeyPopup
    {
        bool open = false, mirrored = false;
        std::vector<std::vector<std::string>> rows;
        int row = 0, col = 0;
        double x = 0, y = 0, w = 0, h = 0;  // on the screen
        double cellX(int c) const { return mirrored ? x + w - keyb::kCellPad - (c + 1) * keyb::kCell : x + keyb::kCellPad + c * keyb::kCell; }
        double cellY(int r) const { return y + h - keyb::kCellPad - (r + 1) * keyb::kCell; }
    };

    struct KeyboardModel
    {
        KeyboardPhase phase = KeyboardPhase::Hidden;
        KeyLayer layer = KeyLayer::Letters;
        KeyShift shift = KeyShift::Off;
        bool hardware = false;  // somebody types on real keys: this one stays away
        double height = 0;
        std::vector<Key> keys;  // of the layer that is on
        // A finger on it. Like a gesture in flight, not in the dump.
        int pressed = -1;
        unsigned presses = 0;   // counts them, so a view sees two quick ones on one key
        KeyPopup popup;
        bool up() const { return phase == KeyboardPhase::Rising || phase == KeyboardPhase::Shown; }
        /** What a key says now: a letter as shift has it. */
        std::string label(const Key &k) const;
    };

    /** What a key did. `text` for Char and Space. */
    struct KeyAct
    {
        KeyRole role;
        std::string text;
    };

    class Keyboard
    {
    public:
        Keyboard() { rebuild(); }
        const KeyboardModel &model() const { return mModel; }
        void setScreen(double w, double h);
        void setLayout(const std::string &id);
        const char *layout() const { return mLayout->id; }
        /** Another field: its layer, no shift, its enter key. */
        void setField(text::Kind kind, text::Enter enter);
        void show();
        void hide();
        void setHardware(bool on) { mModel.hardware = on; }

        /** A touch in screen dp. What it typed is added to `acts`. */
        void down(double x, double y, double tMs, std::vector<KeyAct> &acts);
        void move(double x, double y, double tMs);
        void up(double x, double y, double tMs, std::vector<KeyAct> &acts);
        void cancel();
        bool pressed() const { return mModel.pressed >= 0; }
        /** Time passes: a hold, a repeat, the end of a rise. True when something changed. */
        bool tick(double tMs, std::vector<KeyAct> &acts);
        /** Shift counts as well: a second tap on it locks it only if time did not pass. */
        bool needsTick() const { return pressed() || mModel.shift == KeyShift::Once || mModel.phase == KeyboardPhase::Rising || mModel.phase == KeyboardPhase::Leaving; }

        /** The key called `name` on the layer that is on ("a", "shift", "enter", …). False = none. */
        bool press(const std::string &name, double tMs, std::vector<KeyAct> &acts);

    private:
        void rebuild();
        void act(const Key &k, double tMs, std::vector<KeyAct> &acts);
        void type(const std::string &text, std::vector<KeyAct> &acts);
        void setLayer(KeyLayer l);
        int keyAt(double x, double y) const;
        void openPopup();
        const KeyOthers *others(const Key &k) const;

        KeyboardModel mModel;
        const KeyLayout *mLayout = &keyLayouts().front();
        double mW = 1280, mH = 800;
        text::Kind mKind = text::Kind::Plain;
        text::Enter mEnter = text::Enter::Done;
        double mPhaseAt = -1;           // when the phase began; < 0 = its first tick has not come
        double mPressAt = 0, mNextRepeat = 0, mShiftAt = -1e9;
        int mRepeats = 0;
        double mX = 0, mY = 0, mOpenX = 0, mOpenY = 0;
    };

    inline const char *layerName(KeyLayer l)
    {
        static const char *n[] = {"letters", "symbols", "more", "number"};
        return n[(int)l];
    }
    inline const char *shiftName(KeyShift s) { return s == KeyShift::Off ? "off" : s == KeyShift::Once ? "once" : "locked"; }
    inline const char *phaseName(KeyboardPhase p)
    {
        static const char *n[] = {"hidden", "rising", "shown", "leaving"};
        return n[(int)p];
    }
    /** A key that does something, by the name `keyboard key` takes. "" for a letter. */
    const char *roleName(KeyRole r);
}
}
