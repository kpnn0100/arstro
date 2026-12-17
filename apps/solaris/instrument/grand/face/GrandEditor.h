/*
 *  solaris_ui — GrandEditor: Grand's face (R-UI-38, REQ-grand-15) — "Night".
 *
 *  The user chose K "Night" of the third round (instrument/grand/docs/design-options-3.html, 2026-12-17: *"i choose
 *  Night, implement it"*), after *"it too cluttered, can you make it simpler but the visual is more stunning, only show
 *  simple adjustment in the main, the other need to open detail"*. 940 × 540:
 *
 *    THE PICTURE  the piano seen from the keys, its lid off: 88 strings of light running away into the dark, the bridges,
 *                 a line of hammers under them, the dampers over them, two microphones on their stands. A string that
 *                 sounds burns and shakes; its sound runs through the board as rings from where it meets the bridge; the
 *                 strings no damper holds, that answer it, glow. A key clicked is struck (nearer its front edge: harder).
 *    SIX DIALS    Tone (the felt's hardness) · Dynamics · Sustain · Resonance · Pedal · Volume — dragged up and down.
 *    DETAILS      a sheet over the right side with every value of the instrument and the microphones' five, each a row
 *                 dragged left and right. The picture stays drawn under it; only the sheet's own area takes its input.
 *
 *  What a value does is seen: the hammers move along the strings with the strike point and widen with their mass, the
 *  dampers rise with the pedal, the microphones stand where they listen and as high, the rings last as the board rings.
 *  Which strings ring and which answer are the ENGINE's (the device's readings, live while the song plays); where there
 *  are none (stopped, a plugin) a struck key is drawn by the instrument's laws, simplified.
 *
 *  A double-click: a value's default; the right button: its parameter menu. Every control is a parameter of the device
 *  `grand` (law 2); every value drawn eases toward the host's; the one in the hand follows the pointer, its `set` sent
 *  at most once a frame. Host-free: `GrandAccess`.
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
    /** What Grand's face reads and edits, through its host. */
    struct GrandAccess
    {
        virtual ~GrandAccess() = default;
        virtual double value(const std::string &param) const = 0; // engineering units
        virtual void set(const std::vector<std::pair<std::string, double>> &values) = 0; // ONE edit
        /** A reading of the device now ("key", "strikes", "contact", "force", "sounding.low" …); false when there is
         *  none (a plugin's editor). */
        virtual bool reading(const std::string &name, double &value) const { (void)name; (void)value; return false; }
        virtual void menu(const std::string &param, artboard::Point world) { (void)param; (void)world; }
        /** A key of the picture pressed (velocity 1 … 127) or let go (0), where the host can play it. */
        virtual void note(int key, int velocity) { (void)key; (void)velocity; }
    };

    class GrandEditor : public artboard::Segment
    {
    public:
        static constexpr double kWidth = 940.0, kHeight = 540.0, kSheetW = 392.0;
        static constexpr int kDials = 6, kLowKey = 21, kHighKey = 108, kKeys = 88;

        explicit GrandEditor(GrandAccess &access);
        void advance(double nowMs) override;

        // ── what a test (or a host) aims at and reads — LOCAL coordinates ──
        static const char *dialParam(int d);
        artboard::Rect dialRect(int d) const;
        artboard::Rect detailsRect() const;                  // the Details / Close word
        artboard::Rect sheetRect() const;                    // LIVE: where the sheet is now
        artboard::Rect rowRect(const std::string &param) const; // a row of the sheet, where it is now; empty when unknown
        artboard::Point micPoint(int m) const;               // LIVE: a microphone's head (0 left, 1 right)
        artboard::Point keyPoint(int key) const;             // the middle of a key
        artboard::Point hammerPoint(int key) const;          // LIVE: where its hammer meets its strings
        double damperLift() const;                           // LIVE: 0 on the strings … 1 clear, as the pedal holds them
        double sheetOpen() const { return mSheet.value(); }  // LIVE: 0 shut … 1 open
        bool sheetWanted() const { return mSheetOpen; }
        double shown(const std::string &param) const;        // LIVE
        int struckKey() const { return mKey; }
        double stringLit(int key) const;                     // LIVE: 0 … 1, how brightly a string burns
        double stringAnswers(int key) const;                 // LIVE: 0 … 1, how brightly it glows in sympathy
        bool live() const { return mLive; }                  // the device's readings are being read
        /** Something on the picture still moves: a host keeps drawing frames. */
        bool animating() const;
        std::string readout() const;                         // the line under the name

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        enum class Kind { None, Dial, Details, Row, Mic, Key };
        struct Hit
        {
            Kind kind = Kind::None;
            artboard::Rect r;
            std::string param;
            int index = 0;
        };
        struct Shown
        {
            artboard::AnimatedProperty v{0.0};
            double goal = 0.0;
            bool placed = false;
        };
        const ParamSpec *spec(const std::string &param) const;
        double norm(const std::string &param, double v) const;
        double denorm(const std::string &param, double n) const;
        double val(const std::string &param) const;
        void layout();
        Hit hitAt(const artboard::Point &p) const;
        void edit(const std::string &param, double v);
        void edit2(const std::string &a, double va, const std::string &b, double vb);
        void flush();
        void strike(int key, int velocity, bool local);
        double law(int key, double seconds) const; // a struck key's level by the instrument's laws, 0 … 1
        double strikeAt(int key) const;            // where along its strings the hammer meets them, 0 … 1
        void paintPiano(artboard::IRenderTarget &t) const;
        void paintDials(artboard::IRenderTarget &t) const;
        void paintSheet(artboard::IRenderTarget &t) const;

        GrandAccess &mAccess;
        std::map<std::string, Shown> mShown;
        std::map<std::string, double> mHand;      // the values in the hand: drawn as held
        std::map<std::string, double> mQueued;    // their `set`, not yet sent
        double mSentMs = -1e9;
        cosmo_v2::HoverFade mHover;
        std::vector<Hit> mPage, mSheetHits;       // the page's controls; the sheet's, over them
        artboard::AnimatedProperty mSheet{0.0};
        bool mSheetOpen = false;
        Hit mHeld;
        double mPressNorm = 0.0;
        double mMicDy = 0.0;
        artboard::Point mLast{0, 0};
        int mDownKey = -1;
        // the picture's state
        double mNow = 0.0, mPrev = -1.0;
        int mKey = 60;
        double mStruckMs = -1e12, mLetGoMs = -1e12;
        bool mLocal = false, mLive = false;
        double mStrikes = -1.0, mContact = 0.0, mForce = 0.0;
        std::array<double, kKeys> mSince{}, mLit{}, mAnswer{};
        std::array<bool, kKeys> mOn{};
    };
}
}
