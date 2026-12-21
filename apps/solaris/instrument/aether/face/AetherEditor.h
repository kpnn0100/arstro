/*
 *  solaris_ui — AetherEditor: Aether's face (R-UI-39) — the Rack.
 *
 *  The user chose it of three (aether/docs/design-options-3.html, face A; round 4 = design-options-4.html, 2026-12-21):
 *  *"option A good but box will not work, every knob don't have to be same size, make big, medium, small knob and slider
 *  … some important knob need to be bigger than other"*. One fixed size, 960 × 432, top to bottom:
 *
 *    BAR      Realtime | Full (the device's `mode`) and the delay that mode costs, in ms (the engine's own number).
 *    TILES    the eleven modules in chain order, each in ITS hue (Theme.h aether::hue): name, on/off dot, a small picture,
 *             its main value, its Amount (or Send) as a bar. A module not built yet is dim and says "soon"; it takes no
 *             click, so the row never changes as modules arrive.
 *    PANEL    the chosen module: its head (name, on/off, what it does), its picture at the left, its controls laid out by
 *             importance and kind — a BIG knob for what matters most, medium knobs for the next, sliders for amounts that
 *             run from nothing to all, a fader at the right edge for its Amount / Send.
 *
 *  Built so far: the Gate (REQ-aether-15). Its picture: the level's recent history as bars against the threshold's line —
 *  from the device's readings while it runs; an example phrase, dim, when there is nothing to read.
 *
 *  A drag: the control follows the pointer; its `set` goes out at most once a frame, the newest only, and on release.
 *  A double-click: the default. The right button: the parameter's menu. A control that only works in Full is dim in
 *  Realtime, says "Full only", and takes no drag. Every value drawn eases toward the host's. Host-free: `AetherAccess`.
 */
#pragma once
#include "../../../app/Theme.h"
#include "../../../../cosmo/widgets/HoverFade.h"
#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
struct ParamSpec;
namespace solaris_ui
{
    /** What Aether's face reads and edits, through its host. */
    struct AetherAccess
    {
        virtual ~AetherAccess() = default;
        virtual double value(const std::string &param) const = 0; // engineering units; a choice its index
        virtual void set(const std::vector<std::pair<std::string, double>> &values) = 0; // ONE edit
        /** A reading of the device now ("gate.level", "gate.gain"; dB); false when there is none (a plugin). */
        virtual bool reading(const std::string &name, double &value) const { (void)name; (void)value; return false; }
        virtual void menu(const std::string &param, artboard::Point world) { (void)param; (void)world; }
    };

    class AetherEditor : public artboard::Segment
    {
    public:
        static constexpr double kWidth = 960.0, kHeight = 432.0;
        static constexpr int kModules = 11;
        enum Module { Gate = 0, Tune, DeEss, Eq, Compress, Warmth, Chorus, Harmony, Delay, Reverb, Output };
        enum class Kind { Mode, Tile, Power, Knob, Slider, Fader };
        struct Hit
        {
            Kind kind;
            artboard::Rect rect;
            std::string param;  // Mode: "mode"; Tile: none; Power: "<module>.on"
            int index = 0;      // Mode: which; Tile: the module
            int size = 0;       // Knob: 2 big, 1 medium, 0 small
            const char *label = "";
            bool fullOnly = false;
        };

        explicit AetherEditor(AetherAccess &access);
        void advance(double nowMs) override;

        // ── what a test (or a host) aims at and reads — LOCAL coordinates ──
        artboard::Rect modeRect(int which) const;   // 0 Realtime, 1 Full
        artboard::Rect tileRect(int module) const;
        artboard::Rect powerRect() const;           // the chosen module's on/off
        artboard::Rect pictureRect() const;
        artboard::Rect controlRect(const std::string &param) const; // a knob's, a slider's, the fader's
        const std::vector<Hit> &hits() const { return mHits; }
        static bool built(int module);
        static const char *moduleLabel(int module);
        int selected() const { return mSelected; }
        double shown(const std::string &param) const;        // LIVE
        double modeAt() const { return mMode.value(); }      // LIVE: 0 Realtime … 1 Full
        double powerLit() const { return mPower.value(); }   // LIVE
        double fullOnlyLit() const { return 0.35 + 0.65 * mMode.value(); } // LIVE
        std::string latencyText() const;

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
        static constexpr int kHistory = 60;
        const ParamSpec *spec(const std::string &param) const;
        double norm(const std::string &param, double v) const;
        double denorm(const std::string &param, double n) const;
        double live(const std::string &param) const;
        void layout();
        int hitAt(const artboard::Point &p) const;
        bool locked(const Hit &h) const; // Full only, in Realtime
        void flush();
        void paintGatePicture(artboard::IRenderTarget &t, const artboard::Rect &r, int bars, double alpha) const;

        AetherAccess &mAccess;
        std::vector<Hit> mHits;
        std::map<std::string, Shown> mShown;
        std::map<std::string, double> mHand;   // what the pointer holds
        std::map<std::string, double> mQueue;  // edits waiting for the frame
        double mLastSendMs = -1e9, mNowMs = 0.0;
        cosmo_v2::HoverFade mHover;
        artboard::AnimatedProperty mMode{0.0}, mPower{1.0};
        int mModeGoal = -1, mPowerGoal = -1;
        bool mPlaced = false;
        int mSelected = Gate;
        int mHeld = -1;
        double mPressNorm = 0.0;
        artboard::Point mLast{0, 0};
        // the gate's readings, remembered (newest last)
        std::array<float, kHistory> mLevel{}, mGain{};
        int mHistory = 0;
        bool mHasReading = false;
        double mLastHistoryMs = -1e9, mScroll = 0.0;
    };
}
}
