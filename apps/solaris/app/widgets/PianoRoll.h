/*
 *  solaris_ui — PianoRoll: a pattern's notes, edited — the content of a piano-roll window
 *  (R-ROLL-1…5, R-EDM-6).
 *
 *  A VIEW of the pattern (R-INST-3): every edit is the pattern's own grammar — `note add`,
 *  `note move` (one line per gesture: moved, resized or re-velocitied), `note delete`,
 *  `pattern quantize`, `set <pt>.length=` — so every clip playing it changes (R-CLIP-3) and a script
 *  can do all of it.
 *
 *  Notes mode: the keys on the left (C named with its octave, C4 = 60; a kit's keys named by its
 *  pads — the registry's note names), the beat grid (bars stronger), the notes in their strip's
 *  colour (brighter the louder), the velocity lane below, the pattern's end as a handle. A click
 *  adds a note of the last length at the snapped beat; a note dragged follows the pointer (its beat
 *  snapped) and lands as one `note move`; its right edge resizes it; a double-click or a right-click
 *  deletes it; a velocity stem dragged sets it. Steps mode: a row per pad (or per pitch in use),
 *  sixteen steps a bar; a click toggles a note. Snap 1/4, 1/8, 1/16 (default), 1/32 or off.
 *
 *  Its play (R-ROLL-6): the ▶ at the toolbar's start loops the roll's clip — the one it was opened from,
 *  else the pattern's first in time — with the song sounding there (`transport play --clip`, ONE line);
 *  ■ (the same button, while that clip loops) stops it. The playhead is drawn where the clip is heard
 *  and kept in view, the grid following it a page at a time, eased. A pattern on no track has nothing to
 *  sound through: the ▶ is dimmed.
 *
 *  It sounds (R-ROLL-7): a note added, a note pressed, each pitch row a dragged note enters, a Steps cell
 *  turned on and a key pressed (or swept) are heard through the clip's track — `note preview <ch> <pitch>`,
 *  a line beside the edit's own, never in undo. The pressed key is lit while held.
 *
 *  A selection (R-ROLL-8, the view's): a click on a note selects it (Shift+click adds or removes it),
 *  Ctrl+drag on the grid draws a box, Ctrl+A takes every note, Escape lets go; the selection is lit. Done
 *  to it, each ONE line: dragged, the whole selection moves with the pointer and lands as `notes move`;
 *  ↑/↓ transpose it (Shift: an octave), ←/→ move it a snap step; Delete removes it (`notes delete`);
 *  Ctrl+D lays a copy right after it (its span, rounded up to the snap) and Ctrl+C / Ctrl+V copy it and
 *  paste it, here or in another roll, at the same beats (`notes add`) — the copy becomes the selection.
 *  The keys reach the roll the pointer last pressed in (`App`).
 *
 *  The lane below (R-MIDI-3): Vel | Bend | Mod beside it choose what it shows — the notes' velocities, or the pattern's
 *  pitch-wheel or mod-wheel lane, a curve through its points (linear between, held at the ends). On a lane: a click
 *  adds a point at the snapped beat and the height's value (`expr add`), a point dragged up or down lands its value
 *  (`expr add` at its beat), a double-click removes it (`expr delete`) — each ONE line. The choice is the view's.
 *  Chance (R-ROLL-11): each note's odds as a stem, dragged as velocity is (`note move --chance`); a note drawn fainter
 *  the less it sounds.
 *
 *  The note tools (R-ROLL-11), each ONE line, on the selection when there is one, else the pattern: Scale ▾ locks the
 *  pattern (`pattern scale`; Change key… the key) and dims the rows off it; Chord ▾ makes a click stamp that chord, its root
 *  the row clicked (`note add --chord`); Tools ▾ humanises, makes legato, arpeggiates (at the snap), sets the chance
 *  (`notes set`); Quantize… offers the grooves. The menus list what the model publishes (`chords`, `scales`, `grooves`).
 *
 *  Nothing snaps on screen (§1): notes are keyed by (pitch, beat) and fade in and out; zoom and
 *  scroll ease; the mode switch cross-fades; the dragged note is the pointer's; the playhead fades in
 *  and out with the play.
 */
#pragma once
#include "../Cursor.h"
#include "../Theme.h"
#include "AppModel.h"
#include "../../../interstellar/app/widgets/EasedScroll.h"
#include "../../../cosmo/widgets/ContextMenu.h"
#include "../../../cosmo/widgets/HoverFade.h"
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class PianoRoll : public artboard::Segment
    {
    public:
        static constexpr double kToolH = 29.25;   // space::u(9): a row of the toolbar
        static constexpr double kBarH = 58.5;     // space::u(18): the toolbar — ▶, snap, mode; then the tools (R-ROLL-11)
        static constexpr double kKeysW = 58.5;    // space::u(18)
        static constexpr double kNoteH = 13.0;    // space::u(4): a pitch row
        static constexpr double kStepH = 22.75;   // space::u(7): a step row
        static constexpr double kVelH = 65.0;     // space::u(20): the lane below — four tabs beside it (R-ROLL-11)
        enum Mode { Notes = 0, Steps = 1 };
        enum Lane { LaneVelocity = 0, LaneBend, LaneMod, LaneChance }; // R-MIDI-3, R-ROLL-11: what the lane below shows
        static constexpr int kLanes = 4;

        explicit PianoRoll(std::string patternId);
        const std::string &pattern() const { return mPattern; }
        /** The clip the roll was opened from (R-ROLL-6) — its ▶ loops it; '' = the pattern's first in time. */
        void setClip(const std::string &ac) { mClipWanted = ac; }
        const std::string &clip() const { return mClip; }  // as resolved ('' = the pattern is on no track)
        /** ▶ / ■ — the roll's play (also Space with the roll in front). False: nothing to play. */
        bool togglePlay();
        bool looping() const { return mLooping; }           // its clip is the one the transport plays from (R-ROLL-6)
        artboard::Rect playRect() const;
        /** R-ROLL-6 amended ("don't auto loop the midi"): the roll's play goes on into the song; this key — the view's,
         *  off when a roll opens — makes it loop its clip instead. */
        artboard::Rect loopRect() const;
        bool loopPlay() const { return mLoopPlay; }
        /** R-ROLL-17: the notes a right-button drag has passed over, going when it is let go. */
        int erasing() const { return (int)mErase.size(); }
        double playheadBeat() const { return mHeadBeat; }   // in the pattern (−1: not heard here)
        double playheadAlpha() const { return mHeadAlpha.value(); } // LIVE
        artboard::Rect keyRect(int pitch) const;            // a key on the left (R-ROLL-7: pressed, it sounds)
        // R-ROLL-8: the selection (the view's) and what is done to it
        bool selected(int pitch, double at) const;
        int selectionCount() const { return (int)mSel.size(); }
        double selectAmount(int pitch, double at) const;   // a note's selection light, LIVE
        artboard::Rect boxRect() const;                     // the box being drawn (empty when none)
        /** A keyboard action (R-SET-4: `roll.selectAll`, `roll.up` …) while this roll has the keys — the App looks the
            combo up in the model's keymap; true when the roll took it (a selection's actions need a selection). */
        bool action(const std::string &id);
        /** R-UI-14: the cursor a drag in hand keeps, and the one the grip under `local` wants (a note's end, the
         *  pattern's end handle: ↔; a velocity bar: ↕) — the zones a press takes. */
        Cursor dragCursor() const;
        Cursor cursorAt(const artboard::Point &local) const;
        /** The note clipboard every roll shares (Ctrl+C in one, Ctrl+V in any). */
        void setClipboard(std::shared_ptr<std::vector<solaris::NoteModel>> c) { mClipboard = std::move(c); }
        double keyLit(int pitch) const;                     // a pressed key's light, LIVE
        bool present() const { return mPresent; }
        std::string title() const;

        void bind(const solaris::AppModel &m);
        void layout();
        void advance(double nowMs) override;
        void setMode(Mode m) { mMode = m; }
        Mode mode() const { return mMode; }
        void setSnap(double beats) { mSnap = beats; }
        double snap() const { return mSnap; }

        // geometry (local), as DRAWN
        double beatToX(double b) const;
        double xToBeat(double x) const;
        double pitchToY(int p) const;   // a pitch row's top
        int yToPitch(double y) const;
        artboard::Rect gridRect() const;
        artboard::Rect velRect() const;
        // R-MIDI-3: the lane below — which, its tabs, a point of it (local, as drawn), its LIVE value; the cross-fade
        void setLane(Lane l) { mLane = l; }
        Lane lane() const { return mLane; }
        artboard::Rect laneTabRect(int l) const;
        artboard::Rect exprPointRect(const std::string &lane, double at) const;
        double exprLive(const std::string &lane, double at) const; // −1000: no such point
        double laneAmount(int l) const { return l >= 0 && l < kLanes ? mLaneAmt[l].value() : 0.0; }
        double exprValueAt(double y) const;             // the value a height in the lane means, for the lane shown
        artboard::Rect noteRect(int pitch, double at) const;
        double noteAlpha(int pitch, double at) const;   // LIVE
        artboard::Rect heldRect() const;                 // the note in a drag, where the POINTER has it (empty when none)
        std::string keyLabel(int pitch) const { return noteName(pitch); }
        artboard::Rect snapRect(int i) const;            // 0 1/4 · 1 1/8 · 2 1/16 · 3 1/32 · 4 Off
        artboard::Rect modeRect(int m) const;
        artboard::Rect quantizeRect() const;
        artboard::Rect lengthRect() const;               // R-ROLL-10: the length a click makes, and its menu
        double clickLength() const { return mLengthChoice > 0 ? mLengthChoice : mLastLength; }
        /** R-ROLL-14: what a click makes besides its length — the last selected note's velocity and chance. */
        int clickVel() const { return mModelVel; }
        double clickChance() const { return mModelChance; }
        /** R-ROLL-12: LIVE — how much the note (or selection) in hand is a COPY (Shift held): the originals shown, a "+". */
        double copyAmount() const { return mCopyAmt.value(); }
        /** R-ROLL-13: an Alt+wheel turn in hand — not yet sent (it is, once the wheel rests or another gesture comes). */
        bool wheelPending() const { return mWheelLastMs >= 0.0; }
        static constexpr double kWheelRestMs = 400.0;
        void setLengthChoice(double beats) { mLengthChoice = beats; } // 0 = the last length (the default)
        static std::string lengthName(double beats);     // 1/16, 1/4, 1/1 … or "1.75 beats"
        // R-ROLL-11: the note tools — the pattern's scale (rows off it dimmed, eased), a chord a click stamps, the tools
        artboard::Rect scaleRect() const;
        artboard::Rect chordRect() const;
        artboard::Rect toolsRect() const;
        void setChord(bool on, const std::string &quality = std::string()) { mChordOn = on; mChord = quality; }
        bool chordOn() const { return mChordOn; }
        const std::string &chord() const { return mChord; }   // a `chords` name: "" major, "m7" …
        double rowOut(int pitch) const;                  // LIVE: 0 in the scale (or none) … 1 off it
        double noteVel(int pitch, double at) const;      // LIVE: a note's velocity as drawn (−1: no such note)
        double noteChance(int pitch, double at) const;   // LIVE: … its chance
        artboard::Rect endRect() const;                  // the pattern's end handle
        int stepRows() const { return (int)mStepPitches.size(); }
        int stepRowPitch(int r) const { return r >= 0 && r < stepRows() ? mStepPitches[(size_t)r] : -1; }
        artboard::Rect stepCell(int row, int step) const;
        double modeAmount() const { return mModeAmt.value(); } // 0 Notes … 1 Steps, LIVE
        /** A right-click at a window point: on a note it deletes it (true). */
        bool contextClick(artboard::Point world);

        std::function<bool(const std::string &line)> onCommand;
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> onMenu;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        struct NoteLive
        {
            solaris::NoteModel n;
            artboard::AnimatedProperty alpha{0.0};
            double aLast = 0;
            artboard::AnimatedProperty sel{0.0};    // R-ROLL-8: its selection light
            bool selLast = false;
            artboard::AnimatedProperty vel{0.0}, chance{1.0}; // R-ROLL-11: a change made elsewhere (humanise, a groove, `notes set`) eases in
            int velLast = -1;
            double chanceLast = -1.0;
            bool placed = false, gone = false, instant = false;
        };
        enum class Drag { None, Move, Resize, Velocity, End, Keys, MoveSel, Box, Expr, Chance, Erase };
        /** R-MIDI-3: a lane point as drawn — keyed by (lane, beat), its value eased, fading in and out. */
        struct ExprLive
        {
            std::string lane;
            double at = 0, value = 0, last = 0;
            artboard::AnimatedProperty v{0.0}, alpha{0.0};
            bool placed = false, gone = false;
        };
        const char *laneName() const { return mLane == LaneBend ? "bend" : "cc1"; }
        bool wheelLane() const { return mLane == LaneBend || mLane == LaneMod; }
        std::string notesFlag() const;                  // R-ROLL-11: ` --notes "<selection>"`, or "" (the whole pattern)
        double exprY(double value) const;               // the lane shown: a value's height
        const ExprLive *exprAtPoint(const artboard::Point &p) const;
        static std::string key(int pitch, double at);
        const NoteLive *noteAt(const artboard::Point &p, bool &edge) const;
        std::string noteName(int pitch) const;
        double snapped(double beat) const;
        void send(const std::string &line) { if (onCommand) onCommand(line); }
        void preview(int pitch, int vel, double length);    // R-ROLL-7: heard through the clip's track
        void track(const artboard::Point &local);           // a gesture in flight, where the pointer has it (D-6: also at release)
        bool sendOk(const std::string &line) { return onCommand ? onCommand(line) : false; }
        std::string tokens(const std::vector<solaris::NoteModel> &ns, double by = 0.0, int semi = 0, bool full = false) const;
        std::vector<solaris::NoteModel> selectedNotes() const;
        void moveSelection(double by, int semi);             // ONE `notes move`; the selection follows on success
        void addSelected(const std::vector<solaris::NoteModel> &ns); // ONE `notes add`; what landed is the selection
        void paintNotes(artboard::IRenderTarget &t, double a) const;
        // R-ROLL-15: a stem or an end dragged on a note of the selection moves the whole selection
        bool mGroup = false;
        void followGroup();
        bool groupSend(Drag d);
        // a pressed note's sound, held back until it is sure the press is no delete (user request 2026-12-03)
        struct Pending { int pitch = 60, vel = 100; double length = 0.25, atMs = 0; bool on = false; } mPending;
        void firePending();
        static constexpr double kPressHeardMs = 260.0;
        double lengthEnd(const solaris::NoteModel &n) const; // R-ROLL-16: where a stem's length line stops
        void lengthLine(artboard::IRenderTarget &t, const solaris::NoteModel &n, double x, double top, artboard::Color c) const;
        void paintSteps(artboard::IRenderTarget &t, double a) const;

        std::string mPattern;
        std::string mClipWanted, mClip;             // R-ROLL-6
        std::string mClipTrack;                     // R-ROLL-7: the strip it sounds through ('' = none)
        std::set<std::string> mSel;                 // R-ROLL-8: selected notes, by key
        std::shared_ptr<std::vector<solaris::NoteModel>> mClipboard;
        artboard::Point mBoxA{0, 0}, mBoxB{0, 0};
        bool mBoxAdd = false;
        double mSelDBeat = 0;                       // a selection dragged: where the pointer has it
        artboard::Point mPressPt{0, 0};             // where the press was (D-6: a release elsewhere is a drag, however short)
        bool mSwallowClick = false;                 // … and the Click the recognizer still sends after it is not a click
        int mSelDSemi = 0;
        int mHeardPitch = -1, mKeyPitch = -1;       // the last pitch a drag sounded; the key held
        artboard::AnimatedProperty mKeyLight{0.0};
        int mKeyLitPitch = -1;
        bool mKeyLastHeld = false;
        double mClipAt = 0, mClipLen = 0;
        bool mPlaying = false, mLooping = false, mHeadLast = false;
        double mHeadBeat = -1;
        artboard::AnimatedProperty mHeadAlpha{0.0};
        bool mPresent = false;
        solaris::PatternModel mModel;
        std::vector<solaris::NoteNameModel> mNames; // the instrument's named keys
        int mColour = 0;
        std::string mStripName;
        std::vector<NoteLive> mNotes;               // keyed by (pitch, beat); ghosts fading out
        std::vector<int> mStepPitches;
        Mode mMode = Notes;
        double mSnap = 0.25, mLastLength = 0.25;
        double mLengthChoice = 0.0;                 // R-ROLL-10: 0 = the last length; else this, in beats
        artboard::AnimatedProperty mModeAmt{0.0}, mPpb{48.0}, mEnd{4.0};
        double mPpbTarget = 48.0, mNotesPpb = 48.0, mEndLast = -1, mNowMs = 0;
        bool mModeInit = false, mModeLast = false, mScrolledIn = false, mEver = false;
        interstellar_v1::EasedScroll mScrollX, mScrollY;
        cosmo_v2::HoverFade mHover;
        // a gesture in flight
        Drag mDrag = Drag::None;
        std::string mPressKey;
        // R-ROLL-12: Shift held while a note or the selection is dragged — let go, it is copied there
        bool mCopyHeld = false;
        bool mLoopPlay = false;                     // R-ROLL-6 amended: its play loops its clip (off: it plays on)
        std::set<std::string> mErase;               // R-ROLL-17: keys swept by the right button
        artboard::Point mEraseAt{0, 0};             // … where the sweep last was
        bool mSwallowRight = false;                 // … and the RightClick the recognizer may send after it
        void sweep(const artboard::Point &from, const artboard::Point &to);
        /** A note made or moved is heard — unless the song plays (R-ROLL-7 amended 2026-12-03): then it only lands. */
        void previewEdit(int pitch, int vel, double length) { if (!mPlaying) preview(pitch, vel, length); }
        artboard::AnimatedProperty mCopyAmt{0.0};
        double mCopyLast = 0.0;
        void copyNotes(const std::vector<solaris::NoteModel> &ns, double by, int semi); // ONE `notes add`; the copies selected
        // R-ROLL-14: the model note — the one last pressed (its key while it lasts); its values, kept when it goes
        std::string mModelKey;
        int mModelVel = 100;
        double mModelChance = 1.0;
        void takeModel(const std::string &k);
        std::string clickAttrs() const;             // " --length <l>[ --vel <v>][ --chance <c>]" for a note a click makes
        // R-ROLL-13: an Alt+wheel turn — the notes it works on (keys), its lane ("vel", "chance", or an expression
        // lane), how far it has turned (notches, a touchpad's fractions summed); ONE line once it rests
        std::vector<std::string> mWheelKeys;
        std::string mWheelLane;
        double mWheelTurn = 0.0;
        double mWheelLastMs = -1.0;                 // the last notch (−1: no turn in hand)
        int wheelNotches() const;                   // whole notches turned (up +)
        bool wheelTurn(const artboard::Gesture &g, const artboard::Point &local);
        void showWheel();                           // the turn's values on the notes and points drawn (eased by advance)
        void commitWheel();
        std::vector<std::pair<double, double>> wheelPoints() const; // an expression lane's points the turn sets (beat, value)
        solaris::NoteModel mPressNote;
        double mGrabBeat = 0, mGrabPitch = 0;
        solaris::NoteModel mLive;                   // the dragged note, as the pointer has it
        double mLiveEnd = 0;
        // R-MIDI-3: the lane below
        Lane mLane = LaneVelocity;
        artboard::AnimatedProperty mLaneAmt[kLanes] = {artboard::AnimatedProperty{1.0}, artboard::AnimatedProperty{0.0}, artboard::AnimatedProperty{0.0},
                                                       artboard::AnimatedProperty{0.0}};
        int mLaneLast = 0;
        std::vector<ExprLive> mExpr;
        double mExprPressAt = 0, mExprLiveValue = 0;
        std::string mExprPressLane;
        // R-ROLL-11: the tools — what the model offers, the chord a click stamps, the scale's rows (per pitch class, eased)
        std::vector<solaris::VocabModel> mChords, mScales, mGrooves;
        bool mChordOn = false;
        std::string mChord;
        artboard::AnimatedProperty mScaleOut[12];
        double mScaleWant[12] = {};
        bool mScalePlaced = false;
    };
}
}
