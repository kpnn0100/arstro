/*
 *  solaris_ui — TruePositionEditor: True Position's face (R-UI-28) — the user's JUCE plugin's editor, on Artboard.
 *
 *  The user (2026-12-04): "Here is my trueposition … bring it to arstro and solaris using artboard and native dsp of
 *  arstro; the style of it is here: GyrusSpaceJuceComponent". So this is THAT editor, piece by piece, in their colours
 *  (Theme.h `gyrus::`): 1000 × 340, cards on a near-black chassis —
 *
 *    the ROOM   the XyzPad: the room as a cube in oblique projection, its hidden edges dashed, a stub of each axis's
 *               colour at the near corner, guide lines from the source to the six walls, the source a white dot and the
 *               listener (the room's centre) a teal one, the nearer drawn over the farther. Drag: left / right and down /
 *               up; with Shift, back / front. The cube's proportions are the room's own.
 *    the SIZE   three CleanSliders, one an axis in its colour — a pill outline, its fill to the thumb, the thumb a disc —
 *               the metres over each, a box icon either end (thin, then long on that axis). Ctrl: finer.
 *    the KNOBS  the LookAndFeelOfTruePosition rotary: an unlit arc, the lit arc in white, a short needle from the centre in
 *               the knob's colour; dry, wet · reverb, decay (its milliseconds beside it, on a leader) · low cut, high cut.
 *               A drag up or right turns it; Ctrl finer; a double-click its default.
 *    KEEP GAIN  the ToggleButtonText: the words themselves, orange when on.
 *
 *  Every control is a parameter of the registry's `trueposition` — its range and its taper read from there (law 2), never
 *  restated. Host-free: values through `PositionAccess` (a host's `set` lines in Solaris, its own edits in a plugin).
 *  Every value drawn is eased toward what the host holds; the one in the hand follows the pointer exactly.
 */
#pragma once
#include "../../../app/Theme.h"
#include "../../../../cosmo/widgets/HoverFade.h"
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
struct ParamSpec;
namespace solaris_ui
{
    /** What True Position's face edits, through its host. */
    struct PositionAccess
    {
        virtual ~PositionAccess() = default;
        virtual double value(const std::string &param) const = 0;                 // engineering units
        /** These values at once — ONE edit (a `set` line of them in Solaris). */
        virtual void set(const std::vector<std::pair<std::string, double>> &values) = 0;
    };

    class TruePositionEditor : public artboard::Segment
    {
    public:
        static constexpr double kWidth = 1000.0, kHeight = 340.0;
        enum Knob { Dry = 0, Wet, Reverb, Decay, LowCut, HighCut, kKnobs };

        explicit TruePositionEditor(PositionAccess &access);
        void advance(double nowMs) override;

        // ── what a test (or a host) aims at and reads — LOCAL coordinates ──
        artboard::Rect padRect() const;                    // the cube's drawing area
        artboard::Point sourcePoint() const;               // LIVE: where the source's dot is drawn
        artboard::Point listenerPoint() const;
        artboard::Point project(double x, double y, double z) const; // a point of the room (−1 … 1 each) on the pad
        artboard::Rect sizeRect(int axis) const;           // a size slider's track
        artboard::Rect sizeThumb(int axis) const;          // LIVE
        artboard::Rect knobRect(int k) const;
        artboard::Rect keepGainRect() const;
        double shown(const std::string &param) const;      // LIVE: the value drawn (eased), engineering units
        double keepGainLit() const { return mKeep.value(); }
        static const char *knobParam(int k);

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        struct Shown
        {
            artboard::AnimatedProperty v{0.0};
            double goal = 0.0;
            bool placed = false;
        };
        enum class Hold { None, Pad, Size, Knob };
        const ParamSpec *spec(const std::string &param) const;
        double norm(const std::string &param, double v) const;   // the registry's normalised 0 … 1
        double denorm(const std::string &param, double n) const;
        double live(const std::string &param) const;             // the drawn value, engineering units
        void cubeDims(double out[3], double &x0, double &y0) const; // the projection's three lengths, its front face's corner
        void paintPad(artboard::IRenderTarget &t) const;
        void paintSize(artboard::IRenderTarget &t, int axis) const;
        void paintKnob(artboard::IRenderTarget &t, int k) const;
        void paintBoxIcon(artboard::IRenderTarget &t, const artboard::Rect &r, int axis, double size) const;

        PositionAccess &mAccess;
        std::map<std::string, Shown> mShown;
        artboard::AnimatedProperty mKeep{0.0};
        double mKeepGoal = -1.0, mNowMs = 0.0;
        Hold mHold = Hold::None;
        int mHeld = -1;
        artboard::Point mLast{0, 0};
        double mPressValue = 0.0, mGrab = 0.0, mLastClickMs = -1e9;
        int mLastClick = -1;
        std::map<std::string, double> mHand;                     // a value in the hand: drawn as it is, no easing
        cosmo_v2::HoverFade mHover;
    };
}
}
