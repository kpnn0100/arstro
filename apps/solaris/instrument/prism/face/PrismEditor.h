/*
 *  solaris_ui — PrismEditor: Prism's face (R-UI-29) — the equaliser's bands on one plot.
 *
 *  The user picked this from four shown on a local page (docs/prism/design-options.html, option D; 2026-12-04):
 *  "Option D is nice, but add feature for kind of processing, iir or fir and if a band is too low, expand the scale to
 *  twice … also show the output audio spectrum in the background so user can see what happening". 1000 × 432:
 *
 *    the BAR    IIR | FIR (a mode picked: a segmented fill), what that means beside it; how many bands are lit.
 *    the PLOT   20 Hz … 20 kHz. Behind: the OUTPUT's spectrum (DSP REQ-prism-6), eased — quick up, slow down. The
 *               mid's curve and the side's as two tinted bodies (`prism::mid` the accent, `prism::side` a cyan); while
 *               no band parts them, one neutral line. A dot a band, its NUMBER the registry's (band 7 is
 *               `band7.gain`), its colour what it hears, ƒ beside one whose gain is bound to a formula.
 *               Double-click: a band there (the first that is off). Drag a dot: its frequency follows the pointer and
 *               its gain the pointer's TRAVEL. The wheel on a dot: its Q. The right button: the band off.
 *               The scale is ±12 dB and opens to ±24 when a band's gain passes ±12, closing a dB inside — eased; a
 *               gain dragged by travel never jumps as the scale moves under it.
 *    BESIDE     the chosen band: its frequency, gain and Q; what it hears; its shape; its addresses and what each is
 *               bound to; Remove.
 *    A VALUE    right-clicked — the band's frequency, gain, Q, what it hears, its shape, an address row, the mode —
 *               opens the parameter's menu (`PrismAccess::menu`: in Solaris the shared ParamMenu, R-WIN-3).
 *
 *  Every control is a parameter of the registry's `prism` (law 2); the curves are the DSP library's own (`Biquad::design`
 *  and `magnitudeDb` — REQ-prism-5), from the values DRAWN, so a curve eases with its dot. Host-free: `PrismAccess`.
 */
#pragma once
#include "../../../app/Theme.h"
#include "../../../../cosmo/widgets/HoverFade.h"
#include <array>
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    /** What Prism's face reads and edits, through its host. */
    struct PrismAccess
    {
        virtual ~PrismAccess() = default;
        virtual double value(const std::string &param) const = 0;                 // engineering units; a choice its index
        /** These values at once — ONE edit (a `set` line of them in Solaris). */
        virtual void set(const std::vector<std::pair<std::string, double>> &values) = 0;
        /** The output's spectrum now: `points` levels in dB at 20 Hz … 20 kHz, equal ratios. False: nothing plays. */
        virtual bool spectrum(float *db, int points) const { (void)db; (void)points; return false; }
        /** What a host calls this parameter (`dv_3.band7.gain`); the name itself where there is no such thing. */
        virtual std::string address(const std::string &param) const { return param; }
        /** A bound parameter's value as it PLAYS now (its formula's, R-MIX-16) — false when it is not bound: its own
         *  value is what plays. A band whose gain follows a side chain is drawn where the formula puts it. */
        virtual bool live(const std::string &param, double &value) const { (void)param; (void)value; return false; }
        /** A value right-clicked: the host's menu for that parameter, at a window point (R-WIN-3). */
        virtual void menu(const std::string &param, artboard::Point world) { (void)param; (void)world; }
        /** The formula it is bound to, "" for none (R-AUTO-1). */
        virtual std::string bound(const std::string &param) const { (void)param; return std::string(); }
    };

    class PrismEditor : public artboard::Segment
    {
    public:
        static constexpr double kWidth = 1000.0, kHeight = 432.0;
        static constexpr int kBands = 24, kSpectrum = 160;
        static constexpr double kNarrowDb = 12.0, kWideDb = 24.0;

        explicit PrismEditor(PrismAccess &access);
        void advance(double nowMs) override;

        // ── what a test (or a host) aims at and reads — LOCAL coordinates ──
        artboard::Rect plotRect() const;
        artboard::Rect modeRect(int mode) const;             // 0 IIR, 1 FIR
        artboard::Rect onRect() const;                       // the chosen band's switch
        artboard::Rect hearsRect(int hears) const;           // stereo, mid, side
        artboard::Rect shapeRect(int shape) const;           // the registry's six
        artboard::Rect removeRect() const;
        /** A value of the chosen band that has a menu — `field` one of freq, gain, q, hears, shape — or an address row
         *  (0 freq, 1 gain, 2 q); the mode's on the bar. */
        artboard::Rect valueRect(const std::string &field) const;
        artboard::Rect addressRect(int row) const;
        /** The parameter whose value is at `local` (`band2.gain`, `mode`), "" for none. */
        std::string paramAt(const artboard::Point &local) const;
        artboard::Point bandPoint(int band) const;           // LIVE: where band (0-based) is drawn
        double xOf(double hz) const;
        double hzAt(double x) const;
        double yOf(double db) const;                         // at the LIVE scale
        double rangeDb() const { return mRange.value(); }    // LIVE: 12 … 24
        double shownGain(int band) const { return mBand[(size_t)band].gain.value(); }   // LIVE
        double shownHz(int band) const;                                                  // LIVE
        double lit(int band) const { return mBand[(size_t)band].on.value(); }           // LIVE: 0 … 1
        double modeLit(int mode) const { return mode == 1 ? mMode.value() : 1.0 - mMode.value(); } // LIVE
        double spectrumShown(int point) const { return mSpec[(size_t)point]; }          // LIVE, dB
        double spectrumLit() const { return mSpecLit.value(); }                         // LIVE: 0 … 1
        /** LIVE: the curve drawn for the mid (side = false) or the side at `hz`, in dB. */
        double curveDb(bool side, double hz) const;
        int selected() const { return mSel; }                // 0-based, −1 none
        int litBands() const;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        struct Band
        {
            artboard::AnimatedProperty logHz{0.0}, gain{0.0}, logQ{0.0}; // the values drawn
            artboard::AnimatedProperty on{0.0}, mid{0.0}, side{0.0};     // lit; how far it is a mid band, a side band
            artboard::AnimatedProperty shapeMix{1.0}, picked{0.0};       // the old shape giving way to the new; chosen
            int shape = 0, shapeWas = 0;
            double goalHz = 0, goalGain = 0, goalQ = 0;
            int goalOn = -1, goalHears = -1, goalPicked = 0;
            bool hand = false;                                           // in the hand: drawn as it is, no easing
            double co[5] = {1, 0, 0, 0, 0}, coWas[5] = {1, 0, 0, 0, 0};  // this frame's biquad, and the old shape's while it gives way
        };
        std::string name(int band, const char *field) const;
        double value(int band, const char *field) const;
        int bandAt(const artboard::Point &p) const;
        double bandDb(int band, double hz) const;   // its eased shape, lit and all
        artboard::Color bandColour(int band) const;
        void paintPlot(artboard::IRenderTarget &t) const;
        void paintBar(artboard::IRenderTarget &t) const;
        void paintInspector(artboard::IRenderTarget &t) const;
        void addBand(double hz, double gain);

        PrismAccess &mAccess;
        std::array<Band, kBands> mBand;
        artboard::AnimatedProperty mRange{kNarrowDb}, mMode{0.0}, mSpecLit{0.0}, mPanel{0.0};
        bool mWide = false, mPlaced = false;
        int mModeGoal = -1, mPanelGoal = 0, mSel = -1, mShown = -1, mDrag = -1;
        std::array<double, kSpectrum> mSpec{}, mSpecWant{};
        double mNowMs = 0.0, mLastMs = -1.0, mSpecAt = -1e9, mLastY = 0.0;
        bool mSpecHeard = false;
        cosmo_v2::HoverFade mHover;
    };
}
}
