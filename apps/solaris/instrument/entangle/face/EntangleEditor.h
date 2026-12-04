/*
 *  solaris_ui — EntangleEditor: Entangle's face (R-UI-31) — the reverb's decay field.
 *
 *  The user picked option A of four shown on a local page (instrument/entangle/docs/design-options.html, 2026-12-04):
 *  *"option A good but make the UI smaller in width and put all knob to the left in 2 column"*. 760 × 330:
 *
 *    LEFT   six knobs in two columns — Size, Diffusion · Width, Modulation · Dry, Wet. A drag up turns one up (Shift:
 *           finer), a double-click its default, the right button its parameter menu.
 *    FIELD  time across (0 … the tail's length), frequency up (20 Hz … 20 kHz): the brightness is how loud the tail still is
 *           there — the engine's own RT60 at each frequency (`Entangle::rt60At`), less the wet cuts. A line where each
 *           frequency reaches −60 dB. Handles on it: pre-delay (across), decay (the 1 kHz point, across), bass (the
 *           100 Hz point, across), damping (up and down), low cut and high cut (up and down, dashed lines). A
 *           double-click on a handle: its default; the right button: its menu.
 *
 *  Every control is a parameter of the device `entangle` (law 2) — ranges and tapers read from its type; every value
 *  drawn eases toward the host's, the one in the hand follows the pointer. Host-free: `EntangleAccess`.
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
    /** What Entangle's face reads and edits, through its host. */
    struct EntangleAccess
    {
        virtual ~EntangleAccess() = default;
        virtual double value(const std::string &param) const = 0; // engineering units
        /** These values at once — ONE edit (a `set` line of them in Solaris). */
        virtual void set(const std::vector<std::pair<std::string, double>> &values) = 0;
        /** A control right-clicked: the host's menu for that parameter, at a window point. */
        virtual void menu(const std::string &param, artboard::Point world) { (void)param; (void)world; }
    };

    class EntangleEditor : public artboard::Segment
    {
    public:
        static constexpr double kWidth = 760.0, kHeight = 330.0, kKnobsW = 196.0;
        static constexpr int kKnobs = 6, kHandles = 6, kCols = 140, kRows = 64;
        enum Handle { PreDelay = 0, Decay, Bass, Damping, LowCut, HighCut };

        explicit EntangleEditor(EntangleAccess &access);
        ~EntangleEditor() override;
        void advance(double nowMs) override;

        // ── what a test (or a host) aims at and reads — LOCAL coordinates ──
        artboard::Rect knobRect(int k) const;
        artboard::Rect fieldRect() const;
        artboard::Point handlePoint(int h) const;             // LIVE
        double spanS() const;                                 // LIVE: the time axis's length
        double xOfTime(double s) const;                       // LIVE
        double yOfHz(double hz) const;
        double hzAtY(double y) const;
        double shown(const std::string &param) const;         // LIVE: the value drawn (eased), engineering units
        double rt60(double hz) const;                         // LIVE: the field's RT60 there, from the values drawn
        static const char *knobParam(int k);
        static const char *handleParam(int h);
        int fieldRevision() const { return mFieldRev; }       // how many times the field's picture was recomputed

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
        const ParamSpec *spec(const std::string &param) const;
        double norm(const std::string &param, double v) const;
        double denorm(const std::string &param, double n) const;
        double live(const std::string &param) const;
        int knobAt(const artboard::Point &p) const;
        int handleAt(const artboard::Point &p) const;
        void computeField();
        void paintKnob(artboard::IRenderTarget &t, int k) const;
        void paintField(artboard::IRenderTarget &t) const;

        EntangleAccess &mAccess;
        std::map<std::string, Shown> mShown;
        std::map<std::string, double> mHand;
        cosmo_v2::HoverFade mHover;
        int mHeldKnob = -1, mHeldHandle = -1;
        double mPressNorm = 0.0, mNowMs = 0.0, mLastClickMs = -1e9;
        artboard::Point mLast{0, 0};
        // the field's picture: recomputed when a value drawn moves, uploaded to the target when it changed
        std::vector<uint8_t> mPixels;
        std::string mFieldKey;
        int mFieldRev = 0;
        mutable int mImageId = 0, mImageRev = -1;
        mutable const artboard::IRenderTarget *mImageTarget = nullptr;
    };
}
}
