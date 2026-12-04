/*
 *  solaris_ui — PulsarDeck: what Pulsar adds under its face, ONE copy for every place it is played (R-UI-25; Pulsar P-UI-7).
 *
 *  The user (2026-12-03): "apply exact standalone pulsar and drum factory to solaris, maybe make solaris use same pulsar
 *  and drum factory source". So the deck — the two wheels and the keybed — the preset browser filed in folders (P-UI-6),
 *  the nameplate's preset steps, Init, Save and Save As (P-UI-8), the octave and tempo keys and the level are THIS class,
 *  drawn the same in the standalone Pulsar (apps/solaris/instrument/pulsar/app's PulsarApp: its engine behind the host) and in Solaris's window
 *  (DevicePanel: the song's device behind the host, every act one command line). Nothing here makes sound or keeps a
 *  value: every act is the host's.
 *
 *  Coordinates are the owner's: the face sits at `faceOffset` in them, the deck strip runs from `top` for `kDeckH`, the
 *  whole width `W`; the browser opens under the nameplate's preset bar, over the face.
 */
#pragma once
#include "../../../app/Theme.h"
#include <array>
#include <functional>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class AnalogFace;

    /** A preset as a browser files it. `text` is the file's (a host that loads by name leaves it empty). */
    struct PulsarPreset
    {
        std::string name, text, category; // category "" → "User"; "Init" the default's own folder
        bool factory = false;             // shipped: Save writes a copy under another name
        bool init = false;                // the default (P-UI-8): every value the instrument's own; never written over
        static std::string categoryOf(const std::string &text);
    };

    /** Where the deck's acts go: an engine of its own (the standalone) or the song's device (Solaris). */
    struct PulsarHost
    {
        virtual ~PulsarHost() = default;
        virtual void note(int pitch, int velocity) = 0;       // velocity 0: let go
        virtual void bend(double amount) { (void)amount; }    // −1 … 1
        virtual void mod(double amount) { (void)amount; }     // 0 … 1
        virtual double tempo() const { return 120.0; }
        virtual void setTempo(double bpm) { (void)bpm; }
        virtual double level() const { return 0.0; }          // the last heard peak, 0 … 1
        /** Every preset, the default first. */
        virtual std::vector<PulsarPreset> presets() const = 0;
        /** Load one; `shown` the name to show (a file may name itself). False: `err` says why, nothing changed. */
        virtual bool loadPreset(const PulsarPreset &p, std::string &shown, std::string &err) = 0;
        /** Save what plays now as the user's preset `name` (over one of that name only with `replace`). */
        virtual bool savePreset(const std::string &name, bool replace, std::string &err) = 0;
        /** A host with its own way to ask for a name (Solaris's rename field) asks and calls `done` (empty: cancelled);
         *  false: the deck takes the name itself, typed into the nameplate. */
        virtual bool askName(const std::string &suggest, std::function<void(const std::string &)> done) { (void)suggest; (void)done; return false; }
        /** The name to show before any preset is loaded here. */
        virtual std::string startName() const { return "Init"; }
    };

    class PulsarDeck
    {
    public:
        static constexpr double kDeckH = 104.0;   // u(32): the strip under the face — two wheels and the keybed
        static constexpr double kPanelW = 156.5;  // the wheels' box and the gap after it, left of the keybed
        static constexpr int kFirstNote = 36;     // C2 at the keybed's left
        static constexpr int kKeys = 49;          // four octaves and the C over them
        static constexpr int kWhites = 29;
        static constexpr double kCheek = 22.75;   // the face's cheek (AnalogFace::kCheekW): the deck's are the same boards
        static constexpr double kPad = 9.75;

        explicit PulsarDeck(PulsarHost &host);
        /** The face it serves — its nameplate's steps, name, Save, Save As, status and level become the deck's. */
        void attach(AnalogFace *face);
        /** Where things are this frame: the width, the deck's top, the face's offset in the owner's coordinates. */
        void setGeometry(double W, double top, double faceX, double faceY);
        /** Read the host's presets again (after a save, a folder that changed). */
        void reloadPresets();

        /** kind 0 press, 1 move, 2 release; button 0 left. True: the deck or its browser took it (the face did not). */
        bool pointer(int kind, double x, double y, int button, double timeMs);
        bool wheel(double x, double y, double notches);
        /** A key by its character, case kept: the computer keys play, Z/X the octave, , / . the presets, - / = the
         *  tempo; while a name is typed (Save As) the key is the name's — 8 erases, 13 saves, 27 lets go. */
        bool key(int ch, bool down);
        void render(artboard::IRenderTarget &t, double nowMs);

        // ── what a test (or the owner) aims at and reads ──
        bool contains(double x, double y) const;      // the deck strip, or the open browser
        artboard::Rect keyRect(int note) const;
        artboard::Rect wheelRect(int which) const;    // 0 pitch, 1 mod
        artboard::Rect presetKey(int dir) const;      // the nameplate's −1 / 0 / +1, in the owner's coordinates
        artboard::Rect saveRect(int which) const;     // 0 Save · 1 Save As, in the owner's coordinates
        double wheelValue(int which) const { return which == 0 ? mBend.value() : mMod; }
        int preset() const { return mPreset; }
        const std::string &presetName() const { return mPresetName; }
        const std::string &lastError() const { return mError; }
        int octave() const { return mOctave; }
        bool held(int note) const { return note >= 0 && note < 128 && mHeld[(size_t)note] > 0; }
        double pressAmount(int note) const;
        bool stepPreset(int dir);
        bool loadPreset(int index);
        const std::vector<PulsarPreset> &presetList() const { return mPresets; }
        bool save();                                   // P-UI-8: over the user's own; the default or a factory's: Save As
        void saveAs();                                 // a name asked (or typed into the nameplate)
        /** Save As under a name the owner already has (Pulsar's compact layout names a copy itself: no keys to type on). */
        bool saveAsName(const std::string &name) { return commitName(name); }
        /** The presets of folder `k`, as indexes into `presetList()`. */
        std::vector<int> presetsIn(int k) const { return inCategory(k); }
        bool naming() const { return mNaming; }
        const std::string &draft() const { return mDraft; }
        bool browserOpen() const { return mBrowser; }
        double browserAmount() const { return mBrowserFade.value(); }
        void openBrowser(bool open);
        int categoryCount() const { return (int)mCats.size(); }
        const std::string &categoryName(int k) const { return mCats[(size_t)k]; }
        int category() const { return mCat; }
        int categorySize(int k) const;
        artboard::Rect browserRect() const;
        artboard::Rect categoryRect(int k) const;
        artboard::Rect presetRowRect(int row) const;
        std::string presetRowName(int row) const;

    private:
        void deck(artboard::IRenderTarget &t, double nowMs);
        void browser(artboard::IRenderTarget &t, double nowMs);
        void hold(int note, int velocity);
        void release(int note);
        int keyAt(double x, double y) const;
        double keysX() const;
        double whiteW() const;
        double faceLeft() const;                       // the face's design origin, in the owner's coordinates
        double faceRight() const;
        std::vector<int> inCategory(int k) const;
        bool commitName(const std::string &name);

        PulsarHost &mHost;
        AnalogFace *mFace = nullptr;
        double mW = 1170.0, mTop = 780.0, mFaceX = 0.0, mFaceY = 0.0;
        std::vector<PulsarPreset> mPresets;
        int mPreset = -1, mOctave = 4;
        std::string mPresetName = "Init", mError;
        bool mNaming = false;
        std::string mDraft;
        std::array<int, 128> mHeld{};
        std::array<artboard::AnimatedProperty, kKeys> mPress;
        std::array<bool, kKeys> mPressLast{};
        int mPointerNote = -1, mWheel = -1;
        artboard::AnimatedProperty mBend{0.0};
        double mMod = 0.0;
        std::array<int, 128> mKeyNote;
        artboard::AnimatedProperty mMeter{0.0};
        std::vector<std::string> mCats;
        bool mBrowser = false, mBrowserLast = false;
        artboard::AnimatedProperty mBrowserFade{0.0};
        int mCat = 0;
        double mListScroll = 0.0, mNowMs = 0.0;
    };
}
}
