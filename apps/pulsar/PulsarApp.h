/*
 *  Pulsar — the window (P-UI-1…5): the instrument's face over a deck with its keys.
 *
 *  Platform-free: a host feeds it pointer and key input, a size and a render target each frame (GTK in
 *  `linux_main.cpp`, a Cairo image in the tests). The FACE is not Pulsar's own code: it is Solaris's
 *  InstrumentEditor — the panel generated from the registry, in its Hardware skin (Solaris R-UI-19) — the very
 *  editor the VST3 plugin shows, so the standalone, the plugin and Solaris's window are one instrument. What this
 *  class adds is the DECK under it, drawn as the same machine: a display naming the preset, keys that step through
 *  the presets, the tempo and the octave, a level meter, and a keybed played with the pointer or the computer's
 *  keys. Every control only calls the engine (`set`, `note`, `setTempo`, `loadPreset`): nothing here makes sound.
 */
#pragma once
#include "PulsarEngine.h"
#include "InstrumentEditor.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace pulsar
{
    struct Preset
    {
        std::string name, text; // Solaris's preset text (`PulsarEngine::loadPreset`)
        std::string category;   // its `category = …` line: the folder the browser files it under ("" → "User")
        /** The `category` a preset's text names; "User" when it names none. */
        static std::string categoryOf(const std::string &text)
        {
            const auto at = text.find("\ncategory");
            if (at == std::string::npos) return "User";
            const auto eq = text.find('=', at), end = text.find('\n', at + 1);
            if (eq == std::string::npos || (end != std::string::npos && eq > end)) return "User";
            std::string v = text.substr(eq + 1, end == std::string::npos ? std::string::npos : end - eq - 1);
            const auto a = v.find_first_not_of(" \t\r"), b = v.find_last_not_of(" \t\r");
            return a == std::string::npos ? "User" : v.substr(a, b - a + 1);
        }
    };

    class PulsarApp
    {
    public:
        static constexpr double kDeckH = 104.0;   // u(32): the strip under the face — two wheels and the keybed
        static constexpr double kPanelW = 156.5;  // the wheels' box and the gap after it, left of the keybed
        static constexpr int kFirstNote = 36;     // C2 at the keybed's left
        static constexpr int kKeys = 49;          // four octaves and the C over them
        static constexpr int kWhites = 29;

        PulsarApp(PulsarEngine &engine, std::vector<Preset> presets);
        ~PulsarApp();
        /** What a host should open the window at: the face's own size and the deck under it. */
        void preferredSize(double &w, double &h);
        void setSize(double w, double h);
        double width() const { return mW; }
        double height() const { return mH; }

        /** kind 0 press, 1 move, 2 release; button 0 left, 2 right. */
        void pointer(int kind, double x, double y, int button, double timeMs, bool shift = false, bool ctrl = false);
        void wheel(double x, double y, double notches, double timeMs);
        /** A computer key by its character (lower case): the two rows A … L and W … P play an octave and a half from
         *  the deck's octave; Z and X move the octave; , and . step the presets. True when it was Pulsar's. */
        bool key(int ch, bool down);
        void render(artboard::IRenderTarget &t, double nowMs);

        // ── what a test aims at and reads ──
        solaris_ui::InstrumentEditor &editor() { return *mEditor; }
        artboard::Rect keyRect(int note) const;       // a key of the keybed, in the window
        artboard::Rect presetKey(int dir) const;      // −1 previous, +1 next: the steps of the face's preset bar
        artboard::Rect wheelRect(int which) const;    // 0 the pitch wheel, 1 the mod wheel
        double wheelValue(int which) const { return which == 0 ? mBend.value() : mMod; } // LIVE: −1 … 1, 0 … 1
        int preset() const { return mPreset; }        // −1: none loaded (the instrument's defaults)
        const std::string &presetName() const { return mPresetName; }
        const std::string &lastError() const { return mError; }
        int octave() const { return mOctave; }
        bool held(int note) const { return note >= 0 && note < 128 && mHeld[(size_t)note] > 0; }
        double pressAmount(int note) const;           // LIVE: a key's travel, eased back up on release
        bool stepPreset(int dir);                     // false: no presets, or the one it stepped to was refused
        // ── P-UI-6: the preset browser — the name clicked opens a list filed in folders by category ──
        bool browserOpen() const { return mBrowser; }
        double browserAmount() const { return mBrowserFade.value(); }   // LIVE: its opacity
        void openBrowser(bool open);
        int categoryCount() const { return (int)mCats.size(); }
        const std::string &categoryName(int k) const { return mCats[(size_t)k]; }
        int category() const { return mCat; }
        int categorySize(int k) const;
        artboard::Rect browserRect() const;
        artboard::Rect categoryRect(int k) const;
        artboard::Rect presetRowRect(int row) const;  // the row-th preset of the folder shown (scrolled)
        std::string presetRowName(int row) const;
        bool loadPreset(int index);                   // by its place in the whole list
        void setTempo(double bpm) { mEngine.setTempo(bpm); }

    private:
        class Access;
        void deck(artboard::IRenderTarget &t, double nowMs);
        void hold(int note, int velocity);
        void release(int note);
        int keyAt(double x, double y) const;
        double editorH() const { return mH - kDeckH; }
        double keysX() const;
        double whiteW() const;

        PulsarEngine &mEngine;
        std::vector<Preset> mPresets;
        std::unique_ptr<Access> mAccess;
        std::unique_ptr<solaris_ui::InstrumentEditor> mEditor;
        double mW = 1170.0, mH = 780.0 + kDeckH, mNowMs = 0.0;
        int mPreset = -1, mOctave = 4;                 // the octave of the computer keys' "A" (C4)
        std::string mPresetName = "Init", mError;
        std::array<int, 128> mHeld{};                  // how many hands hold each note (a pointer, a key)
        std::array<artboard::AnimatedProperty, kKeys> mPress;
        std::array<bool, kKeys> mPressLast{};
        int mPointerNote = -1;                         // the note the pointer holds on the keybed
        void browser(artboard::IRenderTarget &t, double nowMs);
        std::vector<int> inCategory(int k) const;      // the presets of a folder, by index
        std::vector<std::string> mCats;                // the folders, in name order
        bool mBrowser = false, mBrowserLast = false;
        artboard::AnimatedProperty mBrowserFade{0.0};
        int mCat = 0;
        double mListScroll = 0.0;
        int mWheel = -1;                               // a wheel in the hand: 0 pitch, 1 mod
        artboard::AnimatedProperty mBend{0.0};         // the pitch wheel: the hand's while held, sprung back to 0 when let go
        double mMod = 0.0;
        bool mInEditor = false;
        std::array<int, 128> mKeyNote;                 // a computer key's note while it is down (−1: up)
        artboard::AnimatedProperty mMeter{0.0};        // the nameplate's level, eased toward what the engine last heard
    };
}
}
