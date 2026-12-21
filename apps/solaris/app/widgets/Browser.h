/*
 *  solaris_ui — Browser: the left panel — samples, instruments and effects, the song's sounds
 *  (R-BROWSE-1, R-BROWSE-3).
 *
 *  Four tabs — page tabs (R-FAM-5: words, the current one underlined in the accent, no box) — whose underline SLIDES
 *  between them (220 ms): **Samples** lists the sample folders
 *  from Settings, and a folder clicked is browsed (`browse <path>` — the host lists it) with a row
 *  back up; **Instruments** lists the DSP registry, instruments then effects; **Song** lists the
 *  sounds the song already plays. A row an item can be dropped from — an audio file, an instrument,
 *  an effect — is DRAGGED out: the browser keeps the gesture (Down captured) and reports the
 *  pointer's position and the drop to its owner, which knows what lies under it (`onDragMove`,
 *  `onDrop`). A double-click places the item at the playhead (`onActivate`). Dragging draws nothing
 *  here: the ghost is the owner's, drawn over everything.
 *
 *  The list TRAVELS (§1): rows are Interstellar's `AnimatedRows`, keyed by what they show — a row
 *  that arrives fades in, one that goes fades out, the rest ease to their new places — and a tab or
 *  a folder changed starts a new generation of keys, so the whole list CROSS-FADES (the old one
 *  fading where it was scrolled to). The empty-state words are a row of the same list.
 *
 *  The list scrolls (EasedScroll, one viewport rectangle). States, each in words: no sample folders
 *  yet ("Add the folders you keep samples in — Settings"); a folder that lists nothing; a song with
 *  no sounds yet.
 */
#pragma once
#include "../Theme.h"
#include "../A11y.h"
#include "AppModel.h"
#include "../../../interstellar/app/widgets/AnimatedRows.h"
#include "../../../interstellar/app/widgets/EasedScroll.h"
#include "../../../cosmo/widgets/HoverFade.h"
#include "../../../cosmo/widgets/ContextMenu.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class Browser : public artboard::Segment
    {
    public:
        static constexpr double kWidth = 234.0;   // space::u(72): Interstellar's left column
        static constexpr double kTabsH = 29.25;
        static constexpr double kTabUnderline = 2.0; // R-FAM-5: the current tab's accent underline, at the bar's foot
        enum Tab { kSamples = 0, kInstruments, kSong, kPresets, kTabs }; // R-PRESET-1: Presets last, the others where they were

        struct Item
        {
            std::string kind;   // folder | dir | up | audio | instrument | input (R-REC-3: the Audio Input) | effect | plugin (another maker's, scanned: value its id, role instrument | effect — R-VST-6) | pattern | newmidi | preset | search | favourites | clearsearch | header | empty (label + note: the words)
            std::string label, value, note;
            std::string strip;  // a pattern: the strip its newest clip plays through ("" = none) — where a drop off a track goes (R-BROWSE-4)
            std::string role;   // R-PRESET-1: a preset's — `instrument` or `effect` (its type is `value`, its name `label`)
        };

        Browser();
        void bind(const solaris::AppModel &m);
        void layout();
        void setTab(int tab);
        int tab() const { return mTab; }

        // geometry a test aims at (local)
        artboard::Rect tabRect(int t) const;
        artboard::Rect rowRect(int i) const;
        /** R-ACCESS-1: its tabs, and each row in view — a folder, a sound, an instrument, a pattern, a preset. */
        void accessibles(std::vector<A11yNode> &out);
        int rowCount() const { return (int)mRows.size(); }
        /** A row as drawn — its words in the language drawn now (R-ACCESS-2: they are kept as words, Words.h). */
        Item row(int i) const
        {
            Item it = mRows[(size_t)i];
            it.label = ::arstro::solaris_ui::shown(it.label);
            it.note = ::arstro::solaris_ui::shown(it.note);
            return it;
        }
        double tabHighlightX() const { return mTabX.value(); } // LIVE, for the slide test
        double tabHighlightW() const { return mTabW.value(); } // LIVE: tabs are as wide as their names — it eases too
        /** R-EDM-9: how much a file's audition fill shows (LIVE, eased) — 0 when it is not being heard. */
        double auditionAmount(const std::string &file) const;
        /** Row i's LIVE opacity — a test tells a cross-fade from a cut. */
        double rowAlpha(int i) const;
        // R-PRESET-3: a sound row's star (local; empty on other rows), how lit it is (LIVE, eased), the search shown
        artboard::Rect starRect(int i) const;
        double starAmount(const std::string &file) const;
        const std::string &search() const { return mSearch; }

        std::function<void(const std::string &line)> onCommand;
        std::function<void()> onOpenSettings;
        std::function<void(const Item &, artboard::Point world)> onDragMove, onDrop;
        std::function<void()> onDragCancel;
        std::function<void(const Item &)> onActivate;
        // R-BROWSE-4: the song's MIDI — its piano roll, its menu, renamed in place, an id copied
        std::function<void(const std::string &patternId)> onOpenPattern;
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> onMenu;
        std::function<void(const std::string &current, artboard::Point world, std::function<void(const std::string &)> done)> onRename;
        std::function<void(const std::string &text)> onCopy;

        void advance(double nowMs) override;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

    private:
        void rebuild();
        void navigate(); // a new list (another tab or folder): a new generation of keys — it cross-fades
        double rowY(int i) const; // row i's LIVE top in the list, before scrolling
        int rowAt(const artboard::Point &p) const;
        double listTop() const { return kTabsH + 1.0; }
        static bool draggable(const Item &i) { return i.kind == "audio" || i.kind == "instrument" || i.kind == "input" || i.kind == "effect" || i.kind == "pattern" || i.kind == "midi" || i.kind == "preset" || i.kind == "plugin"; }

        int mTab = kSamples;
        std::string mPath;                        // the folder being browsed ("" = the folder list)
        std::vector<std::string> mFolders;
        std::vector<solaris::BrowserEntry> mEntries;
        std::vector<solaris::DeviceTypeModel> mTypes;
        std::vector<solaris::PluginModel> mPlugins; // R-VST-6: the plugins the machine's scan found
        std::vector<std::pair<std::string, std::string>> mSongSounds; // label, src
        std::vector<Item> mSongMidi;                  // R-BROWSE-4: the song's patterns, as rows
        std::vector<solaris::PresetModel> mPresets;   // R-PRESET-1
        // R-PRESET-3: the library — a file's tags and star (its fill eased), the search the Samples tab shows ('' none;
        // `favourites`)
        std::map<std::string, solaris::LibraryEntry> mLib;
        struct Star { artboard::AnimatedProperty amt{0.0}; double last = -1.0; };
        mutable std::map<std::string, Star> mStars;
        std::string mSearch;
        std::vector<Item> mRows;                      // the list as it is: hit-testing, row()
        // R-EDM-9: the preview, keyed by file — its fill fades in on the row heard, out on the one left
        struct Aud { artboard::AnimatedProperty amt{0.0}; bool want = false, last = false, placed = false; double progress = 0; };
        std::map<std::string, Aud> mAud;
        std::string mAudFile;
        bool mAudPlaying = false;
        double mAudProgress = 0;
        interstellar_v1::AnimatedRows<Item> mMotion;  // the list as drawn: eased, ghosts fading
        int mGen = 0;                                 // bumped by navigate()
        double mGhostScroll = 0.0;                    // where the list a navigation left was scrolled to
        double mNowMs = 0.0;
        bool mTabInit = false;
        bool mFirstTabChosen = false; // R-UI-16: the tab the window opens on, decided once
        artboard::AnimatedProperty mTabX{0.0}, mTabW{0.0}; // the highlight's x and width (tabs are as wide as their names)
        interstellar_v1::EasedScroll mScroll;
        cosmo_v2::HoverFade mHover;
        int mPressRow = -1;
        bool mDragging = false;
        Item mDragItem;
    };
}
}
