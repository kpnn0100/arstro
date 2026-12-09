/*
 *  solaris_ui — PulsarLab: Pulsar's face as a lab instrument (R-UI-36; REQ-pulsar-19). ONE page, read left to right:
 *
 *      01 SOURCES (two oscillators, the sub, the noise) · 02 FILTER · 03 AMP · 04 MODULATION (envelopes, LFOs, the
 *      keys' velocity and pitch, the macros as a list) — and under them 05 EFFECTS (a rack: add, remove, switch, drag to
 *      reorder; the chosen one beside it with its picture) and 06 CONTROL (what moves the control last touched: its
 *      sources and amounts, the same as an equation, its range).
 *
 *  The user accepted it on localhost (docs/lab-design.html, 2026-12-08): flat, hairlines, mono numerals, short
 *  lower-case parameter names; a level is orange and last; a source has one colour per kind — envelopes amber, LFOs
 *  cyan, macros violet, the keys green — and draws an outer arc on every dial it moves.
 *
 *  Nothing here keeps a value or makes a sound: every act is ONE `set` line through the host (law 13), every value is
 *  drawn eased from the model (law 14), and a route is a slot of the device's own matrix (`mod1` … `mod32`) — the
 *  right-click, the drop of a source and the equation are three ways to write the same three parameters.
 */
#pragma once
#include "../../../app/Theme.h"
#include "AppModel.h"
#include "PulsarDeck.h" // PulsarHost, PulsarPreset: where presets come from and go
#include "../../../../cosmo/widgets/ContextMenu.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    /** Where the face's acts go — Solaris's window fills these (DevicePanel); a plugin's editor may. */
    struct PulsarLabHost
    {
        /** `name=value name=value …` of this device — ONE edit. */
        std::function<void(const std::string &assignments)> set;
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> menu;
        /** A line of text asked for at `world`, begun at `current`; `done` with what was typed ("" = cancelled). */
        std::function<void(const std::string &current, artboard::Point world, std::function<void(const std::string &)> done)> ask;
        /** The host's own items for a parameter's menu (copy its address, automation, a formula, a MIDI control) — added
         *  under the face's. */
        std::function<std::vector<cosmo_v2::ContextMenu::Item>(const std::string &param, artboard::Point world)> more;
        std::function<void(artboard::Point world)> presets;
        /** The player's own name for a parameter (a macro's) — "" takes it away (Solaris: `device label`). */
        std::function<void(const std::string &param, const std::string &name)> label;
    };

    class PulsarLab : public artboard::Segment
    {
    public:
        static constexpr double kW = 1180.0, kH = 640.0;   // its one size
        static constexpr int kSlots = 32;                   // the device's routes
        static constexpr double kTurnPx = 160.0;            // a drag this far is the whole turn; Shift is five times finer

        explicit PulsarLab(PulsarLabHost host);
        // ── R-UI-37: the COMPACT layout — the same instrument for a small touch screen (800 × 480): one SECTION at a
        //    time from a rail in the signal's order, controls a finger's size, and a strip under them that is 06 Control:
        //    the control last touched, a fine step either way, and MOD — a sheet of sources to tap on or off, each with
        //    its amount. No right-click, no dragged source, no typing: the same routes, written by taps. Set once.
        static constexpr double kCompactW = 800.0, kCompactH = 480.0;
        void setCompact(bool compact);
        bool compact() const { return mCompact; }
        double designW() const { return mCompact ? kCompactW : kW; }
        double designH() const { return mCompact ? kCompactH : kH; }
        std::string section() const { return mTab; }                  // osc1 · osc2 · sub · filter · amp · mod · macro · fx
        void showSection(const std::string &id);
        artboard::Rect sectionRect(const std::string &id) const;      // its key on the rail
        artboard::Rect nudgeRect(int dir) const;
        artboard::Rect modRect() const;                               // the strip's MOD key
        bool sheetOpen() const { return mSheetOn; }
        double sheetAmount() const { return mSheet.value(); }          // LIVE
        artboard::Rect toggleRect(const std::string &source) const;   // a source's chip on the sheet
        artboard::Rect rackMoveRect(const std::string &slot, int dir) const;
        artboard::Rect layoutRect() const;                            // back to the full face (a host that has one)
        std::function<void()> onFullLayout;
        /** A host with no scene of its own (the standalone app) draws and drives the face directly: the whole face
         *  scaled into `w` × `h`, a pointer by kind (0 press · 1 move · 2 release) in that host's coordinates. */
        void renderInto(artboard::IRenderTarget &t, double w, double h, double nowMs);
        void pointerIn(int kind, double x, double y, int button, double w, double h, double timeMs);
        void wheelIn(double x, double y, double notches, double w, double h);
        /** Where its presets come from and go (Solaris's: `preset load` / `preset save`); none: the bar says so. */
        void setPresets(PulsarHost *presets) { mPresetHost = presets; reloadPresets(); }
        void reloadPresets();
        // ── presets (R-UI-36a): a bar — previous · the name (it opens the browser) · next · Save · Save As — and a
        //    browser of FOLDERS and the presets in the one chosen. A step moves within the playing preset's folder, in
        //    the order the browser lists it, and stops at its ends. Save writes over the user's own; the default and a
        //    shipped preset are never written over — Save is Save As for them, and Save As refuses their names.
        std::string presetName() const { return mPresetName; }
        /** What plays was chosen elsewhere (a host's other layout): shown, and found in the list by its name. */
        void setPresetName(const std::string &name) { mPreset = -1; mPresetName = name; mPresetError.clear(); reloadPresets(); }
        std::string presetError() const { return mPresetError; }
        artboard::Rect presetStepRect(int dir) const;
        artboard::Rect presetNameRect() const;
        artboard::Rect saveRect(int which) const;                      // 0 Save · 1 Save As
        bool browserOpen() const { return mBrowserOn; }
        double browserAmount() const { return mBrowser.value(); }      // LIVE
        int folderCount() const { return (int)mCats.size(); }
        std::string folderName(int k) const { return k >= 0 && k < (int)mCats.size() ? mCats[(size_t)k] : std::string(); }
        int folder() const { return mCat; }
        std::vector<std::string> folderPresets(int k) const;           // in the order listed
        artboard::Rect folderRect(int k) const;
        artboard::Rect presetRowRect(const std::string &name) const;   // empty: not in the folder shown (or scrolled away)
        bool stepPreset(int dir);
        bool savePreset();                                             // false: it asked for a name instead (Save As)
        bool saveAs(const std::string &name);                          // false: refused, `presetError` says why
        /** `bindings`: the song's formulas and automations — a parameter one decides is drawn where it PLAYS and takes no drag. */
        void bind(const solaris::DeviceModel &d, const std::vector<solaris::BindingModel> &bindings = {});
        double litAmount(const std::string &param) const;             // LIVE: the last change's light (R-WIN-2)
        std::string readout(const std::string &param) const;          // what it says under its name: its value, or its binding
        void advance(double nowMs) override;

        // ── what a test aims at and reads (LOCAL to the face) ──
        artboard::Rect controlRect(const std::string &param) const;   // a dial's cell, the cutoff's slider; empty: not shown
        double shownPos(const std::string &param) const;              // LIVE: where it is drawn, 0 … 1 of its travel
        std::string selected() const { return mSel; }
        artboard::Rect sourceRect(const std::string &source) const;   // "env 2", "lfo 1", "macro 3", "vel", "pitch"
        int routeCount(const std::string &param) const;               // the sources moving it
        std::string equation(const std::string &param) const;         // "env1*0.30 + lfo1*0.20"
        bool setEquation(const std::string &param, const std::string &text); // false: not understood (`equationError`)
        std::string equationError() const { return mEqError; }
        artboard::Rect equationRect() const;
        int macroCount() const;
        artboard::Rect addMacroRect() const;
        artboard::Rect macroBarRect(int k) const;                     // 1 … count
        artboard::Rect macroNameRect(int k) const;                    // its name: tapped, it is typed (R-INST-19)
        std::string macroName(int k) const;
        double macroScroll() const { return mMacroS.at.value(); }     // LIVE: the list's rows scrolled, eased
        static constexpr double kSendMs = 33.0;                       // a drag's lines are this far apart at least
        std::vector<std::string> rack() const;                        // the slots in the rack, in the signal's order
        artboard::Rect rackRowRect(const std::string &slot) const;
        artboard::Rect rackSwitchRect(const std::string &slot) const;
        artboard::Rect rackRemoveRect(const std::string &slot) const;
        artboard::Rect addEffectRect() const;
        std::string effectShown() const { return mFxSel; }
        artboard::Rect helpRect() const;
        double helpAmount() const { return mHelp.value(); }            // LIVE: the tutorial's opacity
        artboard::Rect voiceRect() const;
        double voiceAmount() const { return mVoice.value(); }
        artboard::Rect envTabRect(int k) const;                       // 0 … 2
        artboard::Rect lfoTabRect(int k) const;
        artboard::Rect lfoScreenRect() const;
        artboard::Rect syncRect() const;
        artboard::Rect choiceRect(const std::string &param, int k) const; // a key of a row of choices (the filter's type)
        artboard::Rect stepRect(const std::string &param, int dir) const; // a picker's step (an oscillator's wave)
        bool draggingSource() const { return !mSrcDrag.empty(); }
        /** A control's menu at `world` (a host whose right-click arrives its own way): it is selected, then asked. */
        void openMenuFor(const std::string &param, artboard::Point world) { mSel = param; layout(); openMenu(param, world); }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        struct Prm
        {
            solaris::ParamModel spec;
            double pos = 0.0, posLast = 0.0;         // where it is going, 0 … 1 of its travel
            artboard::AnimatedProperty shown{0.0};   // … and where it is DRAWN
            bool placed = false;
            bool bound = false, litLast = false;     // a formula or an automation decides it; it was the last change
            artboard::AnimatedProperty lit{0.0};
        };
        struct Hit
        {
            enum Kind { Dial, Slider, Step, Name, Choice, EnvTab, LfoTab, Chip, MacroBar, AddMacro, LfoScreen, Sync, RackRow, RackSwitch, RackRemove,
                        AddEffect, TermBar, TermRemove, Equation, Help, Voice, Presets, PresetStep, Save, SaveAs, Folder, PresetRow, MacroName,
                        Tab, Nudge, Sheet, Toggle, RackMove, Layout } kind;
            artboard::Rect r;
            artboard::Rect clip{};   // a row of a list that scrolls: drawn and taken only inside this (empty: everywhere)
            std::string a;      // a parameter, a source, a slot
            int i = 0;
        };
        struct Term { int slot; std::string source; double amount; };

        const Prm *prm(const std::string &name) const;
        Prm *prm(const std::string &name);
        double value(const std::string &name, double fallback = 0.0) const;      // the model's
        double live(const std::string &name, double fallback = 0.0) const;       // as DRAWN, engineering units
        int choice(const std::string &name) const;
        std::string choiceName(const std::string &name) const;
        std::vector<Term> terms(const std::string &param) const;
        bool routable(const std::string &param) const;
        void route(const std::string &param, const std::string &source);         // the first free slot, one line
        void layout();
        void layoutCompact();
        void paintCompact(artboard::IRenderTarget &t) const;
        void moveInRack(const std::string &slot, const std::string &before, bool after);
        void add(Hit::Kind k, const artboard::Rect &r, const std::string &a = std::string(), int i = 0, const artboard::Rect &clip = artboard::Rect{})
        {
            Hit h{k, r, {}, a, i};
            h.clip = clip;
            mInto->push_back(std::move(h));
        }
        /** A list's scroll: where it is going (rows) and where it is DRAWN — a wheel eases the rows, never jumps them. */
        struct Scroll { int to = 0; artboard::AnimatedProperty at{0.0}; };
        void wheel(Scroll &s, int step);
        void queue(const std::string &assignments);                              // a drag's line: the newest, sent a frame at most
        void flush();
        const Hit *hitAt(const artboard::Point &p, bool sourcesOnly = false) const;
        const Hit *find(Hit::Kind k, const std::string &a, int i = 0) const;
        void send(const std::string &assignments) { flush(); if (mHost.set) mHost.set(assignments); }
        void openMenu(const std::string &param, artboard::Point world);
        std::vector<std::string> voiceParams() const;                            // what the page does not show: the VOICE sheet's
        // painting
        void paintDial(artboard::IRenderTarget &t, const Hit &h) const;
        void paintOsc(artboard::IRenderTarget &t, const std::string &osc, const artboard::Rect &r) const;
        void paintFilter(artboard::IRenderTarget &t, const artboard::Rect &r) const;
        void paintEnv(artboard::IRenderTarget &t, const std::string &prefix, const artboard::Rect &r, const artboard::Color &c) const;
        void paintLfo(artboard::IRenderTarget &t, const artboard::Rect &r) const;
        void paintFx(artboard::IRenderTarget &t, const std::string &slot, const artboard::Rect &r, bool mini) const;
        void paintControl(artboard::IRenderTarget &t) const;
        void paintHelp(artboard::IRenderTarget &t) const;
        void paintVoice(artboard::IRenderTarget &t) const;
        std::vector<artboard::Point> lfoPoints(int k) const;

        // where the page's larger things are — the LAYOUT's (the lab's page, or the compact one's section)
        artboard::Rect mPlot{532.0, 72.0, 296.0, 78.0}, mCutoff{532.0, 150.0, 296.0, 16.0}, mLfoScreen{852.0, 242.0, 234.0, 92.0}, mSync{1094.0, 320.0, 74.0, 14.0};
        artboard::Rect mMacroList{852.0, 362.0, 316.0, 84.0}, mRackList{0.0, 482.0, 250.0, 154.0}, mBrowserR{268.0, 37.0, 430.0, 312.0}, mVoiceSheet{300.0, 46.0, 580.0, 262.0};
        artboard::Rect mPrev{268.0, 7.0, 24.0, 26.0}, mName{292.0, 7.0, 176.0, 26.0}, mNext{468.0, 7.0, 24.0, 26.0}, mSaveR{500.0, 7.0, 48.0, 26.0}, mSaveAsR{552.0, 7.0, 64.0, 26.0};
        double mMacroRowH = 21.0, mRackRowH = 22.0, mFolderW = 150.0, mBrowseRow = 22.0;
        PulsarLabHost mHost;
        PulsarHost *mPresetHost = nullptr;
        std::vector<PulsarPreset> mPresets;
        std::vector<std::string> mCats;
        std::string mPresetName = "Init", mPresetError;
        int mPreset = -1, mCat = 0;
        bool mBrowserOn = false;
        artboard::AnimatedProperty mBrowser{0.0};
        std::vector<int> inFolder(int k) const;
        bool loadPreset(int index);
        void paintBrowser(artboard::IRenderTarget &t) const;
        std::map<std::string, Prm> mP;
        std::vector<std::string> mOrder;             // the parameters in the model's order
        std::vector<solaris::TableModel> mTables;
        std::vector<Hit> mHits, mOver;                // the page's; and what is OVER it now (the browser, the voice sheet)
        std::vector<Hit> *mInto = &mHits;
        size_t mBar = 0;                              // the first hits are the top bar's: they answer under any sheet
        std::map<std::string, std::vector<Term>> mRoutes; // the routes by what they move — read once a bind, not a frame
        std::map<std::string, std::string> mLabels;   // R-INST-19: the player's names (a macro's)
        Scroll mMacroS, mRackS, mPresetS;
        bool mCompact = false, mSheetOn = false;
        std::string mTab = "osc1";
        artboard::AnimatedProperty mSheet{0.0};
        artboard::Rect mSheetR{};
        Scroll *mListDrag = nullptr;                  // a list held by a finger: it scrolls with it
        double mListDragY = 0.0, mListDragAt = 0.0, mListRowH = 1.0;
        bool mListMoved = false;
        // the direct driver's state (renderInto / pointerIn)
        bool mDown = false, mMoved = false;
        artboard::Point mDownAt{};
        double mLastClickMs = -1e9;
        std::string mPending;                         // a drag's newest line, not sent yet
        double mSentAt = -1e9;
        std::string mSel = "filter.cutoff", mFxSel, mEqError, mLastChanged;
        int mEnvTab = 0, mLfoTab = 0;
        bool mModLfo = false; // 04's one screen shows the envelope chosen, or the LFO chosen (the tab clicked last)
        bool mHelpOn = false, mVoiceOn = false;
        artboard::AnimatedProperty mHelp{0.0}, mVoice{0.0}, mDropLight{0.0};
        double mNow = 0.0;
        // the hand
        std::string mDrag;                           // a dial or slider held
        Hit::Kind mDragKind = Hit::Dial;
        int mDragI = 0;
        artboard::Rect mDragRect;
        double mPressY = 0.0, mPressPos = 0.0;
        std::string mSent, mSrcPress, mSrcDrag, mSrcTarget, mRowDrag, mRowTarget;
        artboard::Point mSrcAt{};
        int mPoint = -1;                             // an LFO's point held
    };
}
}
