/*
 *  Pulsar — the window (P-UI-1…8): the instrument's face over its deck.
 *
 *  Platform-free: a host feeds it pointer and key input, a size and a render target each frame (GTK in
 *  `linux_main.cpp`, a Cairo image in the tests). Neither half is Pulsar's own code: the FACE is Solaris's
 *  InstrumentEditor — the very editor the VST3 plugin shows — and the DECK under it (wheels, keybed, the preset browser,
 *  Init / Save / Save As) is Solaris's PulsarDeck, the one Solaris's own window draws (R-UI-25, P-UI-7). What this class
 *  adds is the engine behind them: every act of the deck is the engine's (`set`, `note`, `setTempo`, `loadPreset`), and
 *  a preset saved is a file in the user's folder — the one Solaris's `preset save` writes.
 */
#pragma once
#include "PulsarEngine.h"
#include "InstrumentEditor.h"
#include "PulsarCompact.h"
#include "pulsar/face/PulsarDeck.h"
#include "pulsar/face/PulsarLab.h"
#include <array>
#include <functional>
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
        bool factory = false;   // shipped (P-UI-8: Save writes a copy under another name)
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
        static constexpr double kDeckH = solaris_ui::PulsarDeck::kDeckH;
        static constexpr double kPanelW = solaris_ui::PulsarDeck::kPanelW;
        static constexpr int kFirstNote = solaris_ui::PulsarDeck::kFirstNote;
        static constexpr int kKeys = solaris_ui::PulsarDeck::kKeys;
        static constexpr int kWhites = solaris_ui::PulsarDeck::kWhites;

        /** `userDir`: where Save writes (the user's own presets); "" — Save refuses, saying so. `compact`: the layout it
         *  opens in (P-UI-10). */
        PulsarApp(PulsarEngine &engine, std::vector<Preset> presets, std::string userDir = std::string(), bool compact = false);
        ~PulsarApp();
        // ── P-UI-10: the layout. Full — the face over its deck, 1170 × 672; Compact — a small touch screen's, 800 × 480
        //    (PulsarCompact). Chosen from the gear (on the nameplate; in the compact bar): the app changes what it draws
        //    and tells its host, which sizes the window and remembers the choice. The preset playing stays.
        bool compact() const { return mCompact; }
        void setCompact(bool compact);
        std::function<void(bool compact)> onLayout;
        PulsarCompact &compactView() { return *mCompactView; }
        /** P-UI-11: the compact layout IS the lab face's compact one (Solaris R-UI-37) — drawn and driven directly. */
        solaris_ui::PulsarLab &lab() { return *mLab; }
        artboard::Rect gearRect() const;                 // the full window's gear
        LayoutSheet &sheet() { return mCompact ? mCompactView->sheet() : mSheet; }
        double layoutAmount() const { return mLayoutFade.value(); }   // LIVE: a layout arriving
        void preferredSize(double &w, double &h);
        void setSize(double w, double h);
        double width() const { return mW; }
        double height() const { return mH; }

        /** kind 0 press, 1 move, 2 release; button 0 left, 2 right. */
        void pointer(int kind, double x, double y, int button, double timeMs, bool shift = false, bool ctrl = false);
        void wheel(double x, double y, double notches, double timeMs);
        /** A key by its character, case kept (see PulsarDeck::key). True when it was Pulsar's. */
        bool key(int ch, bool down);
        void render(artboard::IRenderTarget &t, double nowMs);

        // ── what a test aims at and reads ──
        solaris_ui::InstrumentEditor &editor() { return *mEditor; }
        solaris_ui::PulsarDeck &deck() { return *mDeck; }
        artboard::Rect keyRect(int note) const { return mDeck->keyRect(note); }
        artboard::Rect presetKey(int dir) const { return mDeck->presetKey(dir); }
        artboard::Rect saveRect(int which) const { return mDeck->saveRect(which); }
        artboard::Rect wheelRect(int which) const { return mDeck->wheelRect(which); }
        double wheelValue(int which) const { return mDeck->wheelValue(which); }
        int preset() const { return mDeck->preset(); }
        const std::string &presetName() const { return mDeck->presetName(); }
        const std::string &lastError() const { return mDeck->lastError(); }
        int octave() const { return mDeck->octave(); }
        bool held(int note) const { return mDeck->held(note); }
        double pressAmount(int note) const { return mDeck->pressAmount(note); }
        bool stepPreset(int dir) { return mDeck->stepPreset(dir); }
        bool browserOpen() const { return mDeck->browserOpen(); }
        double browserAmount() const { return mDeck->browserAmount(); }
        void openBrowser(bool open) { mDeck->openBrowser(open); }
        int categoryCount() const { return mDeck->categoryCount(); }
        const std::string &categoryName(int k) const { return mDeck->categoryName(k); }
        int category() const { return mDeck->category(); }
        int categorySize(int k) const { return mDeck->categorySize(k); }
        artboard::Rect browserRect() const { return mDeck->browserRect(); }
        artboard::Rect categoryRect(int k) const { return mDeck->categoryRect(k); }
        artboard::Rect presetRowRect(int row) const { return mDeck->presetRowRect(row); }
        std::string presetRowName(int row) const { return mDeck->presetRowName(row); }
        bool loadPreset(int index) { return mDeck->loadPreset(index); }
        void setTempo(double bpm) { mEngine.setTempo(bpm); }

    private:
        class Access;
        class Host;
        double editorH() const { return mH - kDeckH; }
        void place();

        PulsarEngine &mEngine;
        std::unique_ptr<Access> mAccess;
        std::unique_ptr<Host> mHost;
        std::unique_ptr<solaris_ui::InstrumentEditor> mEditor;
        std::unique_ptr<solaris_ui::PulsarDeck> mDeck;
        std::unique_ptr<PulsarCompact> mCompactView;
        std::unique_ptr<solaris_ui::PulsarLab> mLab;
        std::vector<double> mLabValues; // what the lab was last bound to
        void bindLab();
        LayoutSheet mSheet;
        bool mCompact = false;
        double mFullW = 1170.0, mFullH = 780.0;
        artboard::AnimatedProperty mLayoutFade{1.0};
        double mNowMs = 0.0;
        double mW = 1170.0, mH = 780.0 + kDeckH;
        bool mInEditor = false;
    };
}
}
