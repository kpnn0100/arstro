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
 *  Built so far: the Gate (REQ-aether-15) — its picture the level's recent history as bars against the threshold's line;
 *  and Tune (REQ-aether-18) — its picture the sung line and the corrected line over the scale's notes; its panel the key
 *  and the scale (each stepped ◀ ▶), the scale's twelve notes as keys (a click makes the scale your own), the voice's
 *  range, Amount and Retune speed BIG, Humanize and Keep vibrato as sliders, the small ones at the right;
 *  and De-ess (REQ-aether-19) — its picture an example voice's spectrum with the band it lowers (the cut is the engine's
 *  own curve, as deep as the device takes away now), the band's level beside it against the threshold; and
 *  the EQ (REQ-aether-20) — its picture the engine's own curve with its three hills marked, a gain fader over a small
 *  frequency knob for each; Compress, Warmth; and Chorus (REQ-aether-23), a send — its picture how late each copy is,
 *  under the voice, over four seconds, and where each stands from left to right; and Harmony (REQ-aether-24) — its list of voices, eight places always
 *  drawn: a voice's row its dot (sings / muted), its interval (◀ ▶, or dragged), level, pan and detune, and × to take it
 *  out; a free place "+ Add voice"; Delay (REQ-aether-25) — the voice
 *  and its echoes, as late and as loud as they are, crossing the middle line as they cross sides; Reverb (REQ-aether-26) — how
 *  its tail dies, the middle and the highs. Pictures read
 *  the device's readings while it runs; an example, dim, when there is nothing to read.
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
        enum class Kind { Mode, Tile, Power, Knob, Slider, Fader, Stepper, Chip, Seg, Switch,
                          Dot, Interval, Mini, Number, Remove, Add }; // a harmony voice's: its row's parts, and a free place
        struct Hit
        {
            Kind kind;
            artboard::Rect rect;
            std::string param;  // Mode: "mode"; Tile: none; Power: "<module>.on"
            int index = 0;      // Mode: which; Tile: the module; Seg: the choice; Chip: semitones above the key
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
        artboard::Rect controlRect(const std::string &param) const; // a knob's, a slider's, the fader's, a stepper's, a switch's
        artboard::Rect segRect(const std::string &param, int choice) const;
        artboard::Rect chipRect(int semitone) const;  // Tune's notes, 0 the key's own
        artboard::Rect placeRect(int voice) const;    // Harmony's eight places, a voice's row or "+ Add voice"
        artboard::Rect removeRect(int voice) const;   // its ×; empty while the place is free
        double rowIn(int voice) const { return mRow[(size_t)voice].value(); }     // LIVE: 0 a free place … 1 a voice's row
        double sings(int voice) const { return mSings[(size_t)voice].value(); }   // LIVE: 0 muted … 1 heard
        double lit(const std::string &param, int index) const; // LIVE: a segment's, a chip's ("tune.chip"), a switch's (index 0)
        std::string scaleText() const;                // the bar's: "C major"
        const std::vector<Hit> &hits() const { return mHits; }
        static bool built(int module);
        static const char *moduleLabel(int module);
        int selected() const { return mSelected; }
        double shown(const std::string &param) const;        // LIVE
        double modeAt() const { return mMode.value(); }      // LIVE: 0 Realtime … 1 Full
        double panelIn() const { return mPanel.value(); }                  // LIVE: 0 … 1 as a chosen module's panel fades in
        double powerLit() const { return mOn[(size_t)mSelected].value(); } // LIVE: the chosen module's
        double warmCurve(double x) const;   // LIVE: what Warmth makes of a sample −1 … 1, as drawn: its largest is 1
        double chorusDelayMs(int voice, double seconds) const; // LIVE: how late Chorus's copy is, as drawn
        double echoAt(int k) const;         // LIVE: where echo k (1 …) stands across Delay's picture, 0 … 1 (4 beats, or 2 s)
        double tailAt(double seconds, bool highs) const; // LIVE: Reverb's tail as drawn, 0 … 1
        double compCurveDb(double x) const; // LIVE: what Compress makes of a level, as drawn, dB
        double compLevel() const { return mCompLevel; } // LIVE: the level it hears, −60 … 0 dB
        double compCut() const { return mCompCut; }     // LIVE: dB it takes away
        double eqCurveDb(double hz) const; // LIVE: the EQ's curve as drawn, dB
        double deessLevel() const { return mEssLevel; } // LIVE: the band's level as its meter shows it, −60 … 0 dB
        double deessCut() const { return mEssCut; }   // LIVE: dB taken away, as drawn while the song plays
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
        void select(int module, double nowMs);
        unsigned scaleMask() const; // Tune's notes now, bit i = i semitones above the key
        int litGoal(const Hit &h) const;
        void paintGatePicture(artboard::IRenderTarget &t, const artboard::Rect &r, int bars, double alpha) const;
        void paintDeEssPicture(artboard::IRenderTarget &t, const artboard::Rect &r, double alpha, bool meter) const;
        void paintEqPicture(artboard::IRenderTarget &t, const artboard::Rect &r, double alpha, bool marks) const;
        void paintCompressPicture(artboard::IRenderTarget &t, const artboard::Rect &r, double alpha, bool meter) const;
        void paintWarmthPicture(artboard::IRenderTarget &t, const artboard::Rect &r, double alpha, bool grid) const;
        void paintChorusPicture(artboard::IRenderTarget &t, const artboard::Rect &r, double alpha, bool places) const;
        void paintTunePicture(artboard::IRenderTarget &t, const artboard::Rect &r, int points, double alpha, bool lines) const;
        double timeLit(const Hit &h) const; // Delay's note row and free time: the one that counts is lit
        void paintDelayPicture(artboard::IRenderTarget &t, const artboard::Rect &r, double alpha, bool beats) const;
        void paintReverbPicture(artboard::IRenderTarget &t, const artboard::Rect &r, double alpha, bool seconds) const;
        void paintHarmonyPicture(artboard::IRenderTarget &t, const artboard::Rect &r, double alpha) const;
        void paintVoice(artboard::IRenderTarget &t, int voice, double alpha) const;
        artboard::Rect voicePart(int voice, Kind part, int which = 0) const; // Mini: 0 the level, 1 the pan
        int voices() const;     // which places are taken, a bit each
        void addVoice();
        void removeVoice(int voice);
        double hoverOf(Kind kind, const std::string &param, int index) const;
        struct Group { const char *title; artboard::Rect rect; };

        AetherAccess &mAccess;
        std::vector<Hit> mHits;
        std::map<std::string, Shown> mShown;
        std::map<std::string, double> mHand;   // what the pointer holds
        std::map<std::string, double> mQueue;  // edits waiting for the frame
        double mLastSendMs = -1e9, mNowMs = 0.0;
        cosmo_v2::HoverFade mHover;
        std::vector<Group> mGroups;
        int mFirstControl = 0;
        std::vector<artboard::AnimatedProperty> mLit; // a hit each: a segment, a chip, a switch — lit or not, eased
        std::vector<int> mLitGoal;
        artboard::AnimatedProperty mMode{0.0}, mPanel{1.0}; // the mode's highlight; the panel fading in when chosen
        std::array<artboard::AnimatedProperty, kModules> mOn{};
        std::array<int, kModules> mOnGoal{};
        int mModeGoal = -1;
        std::array<artboard::AnimatedProperty, 8> mRow{}, mSings{}; // Harmony's places: taken, heard
        std::array<int, 8> mRowGoal{}, mSingsGoal{};
        artboard::AnimatedProperty mEcho{0.1875}, mSync{1.0}, mPing{1.0}, mTail[3]; // Delay's spacing, what times it, crossing; Reverb's tail: RT60 mid, highs, height
        double mEchoGoal = -1.0, mTailGoal[3] = {-1.0, -1.0, -1.0};
        int mSyncGoal = -1, mPingGoal = -1;
        int mListed = 0; // the places the hits were laid out for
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
        // Tune's: the sung note and the aimed one, MIDI (0 = no pitch)
        std::array<float, kHistory> mSung{}, mAim{};
        int mTuneHistory = 0;
        bool mHasPitch = false;
        double mLastTuneMs = -1e9;
        // De-ess's: the band's level and what is taken away now, dB, following the readings. A pole, not a tween: a
        // reading that changes every frame would start a tween again every frame, and it would never move
        double mEssLevel = -60.0, mEssCut = 0.0;
        bool mHasEss = false;
        bool mHasComp = false;
        double mCompLevel = -60.0, mCompCut = 0.0; // Compress's readings, followed
    };
}
}
