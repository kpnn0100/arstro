/*
 *  solaris_ui — VenturiEditor: Venturi's face (R-UI-32) — the compressor's curve, tall and small.
 *
 *  The user picked C3 "Tall" of four small Curve variants (instrument/venturi/docs/design-options.html, 2026-12-05):
 *  *"C3 nice, implement it add to solaris too"*. 218 × 344, top to bottom:
 *
 *    NUMBERS   Threshold · Ratio · Knee — the curve's three, each dragged up / down (Shift finer).
 *    CURVE     input across, output up (−54 … 0 dB): the static curve (`Venturi::curveDb` — the engine's own), its three
 *              handles (threshold where the knee starts, the knee's end, ratio at 0 dB), the signal's dot riding it, the
 *              reduction a bar down its right edge. Nothing written on it.
 *    KNOBS     Attack · Release · Makeup · Mix.
 *    SC HP     the side chain's high-pass — dim while the side chain is off.
 *    SWITCHES  Auto (makeup) · Side chain · RMS.
 *
 *  A double-click: a control's default; the right button: its parameter menu. Every control is a parameter of the device
 *  `venturi` (law 2); every value drawn eases toward the host's; the one in the hand follows the pointer. The level and
 *  the reduction are the device's readings (live while the song plays). Host-free: `VenturiAccess`.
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
    /** What Venturi's face reads and edits, through its host. */
    struct VenturiAccess
    {
        virtual ~VenturiAccess() = default;
        virtual double value(const std::string &param) const = 0; // engineering units; a choice its index
        virtual void set(const std::vector<std::pair<std::string, double>> &values) = 0;
        /** A reading of the device now — "reduction" or "level", dB; false when there is none (stopped, a plugin). */
        virtual bool reading(const std::string &name, double &value) const { (void)name; (void)value; return false; }
        virtual void menu(const std::string &param, artboard::Point world) { (void)param; (void)world; }
    };

    class VenturiEditor : public artboard::Segment
    {
    public:
        static constexpr double kWidth = 218.0, kHeight = 344.0;
        static constexpr int kNumbers = 3, kKnobs = 4, kSwitches = 3, kHandles = 3;
        enum Handle { Threshold = 0, Knee, Ratio };

        explicit VenturiEditor(VenturiAccess &access);
        void advance(double nowMs) override;

        // ── what a test (or a host) aims at and reads — LOCAL coordinates ──
        artboard::Rect numberRect(int n) const;   // threshold, ratio, knee
        artboard::Rect plotRect() const;          // the curve's square
        artboard::Rect meterRect() const;         // the reduction's bar
        artboard::Rect knobRect(int k) const;     // attack, release, makeup, mix
        artboard::Rect scRect() const;            // the side chain's high-pass
        artboard::Rect switchRect(int s) const;   // auto, sidechain, detector
        artboard::Point handlePoint(int h) const; // LIVE
        double shown(const std::string &param) const; // LIVE
        double shownReduction() const { return mReduction.value(); } // LIVE, dB ≤ 0
        double scLit() const { return mSc.value(); }                // LIVE: 0.35 … 1
        double switchLit(int s) const { return mSwitch[(size_t)s].value(); } // LIVE
        static const char *numberParam(int n);
        static const char *knobParam(int k);
        static const char *switchParam(int s);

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
        double curve(double x) const; // the curve at the values drawn
        std::string paramAt(const artboard::Point &p, bool &isSwitch) const;
        int handleAt(const artboard::Point &p) const;

        VenturiAccess &mAccess;
        std::map<std::string, Shown> mShown;
        std::map<std::string, double> mHand;
        cosmo_v2::HoverFade mHover;
        artboard::AnimatedProperty mReduction{0.0}, mLevel{-54.0}, mSc{0.35};
        std::vector<artboard::AnimatedProperty> mSwitch = std::vector<artboard::AnimatedProperty>(3);
        std::vector<int> mSwitchGoal = std::vector<int>(3, -1);
        int mScGoal = -1;
        bool mPlaced = false;
        std::string mHeld;      // a number or a knob in the hand
        int mHeldHandle = -1;
        double mPressNorm = 0.0;
        artboard::Point mLast{0, 0};
    };
}
}
