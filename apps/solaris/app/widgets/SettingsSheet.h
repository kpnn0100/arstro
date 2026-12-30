/*
 *  solaris_ui — SettingsSheet: the machine's settings, in cosmo's modal style (R-SET-1, R-SET-5, R-SET-6).
 *
 *  Cosmo's modal LOOK — the scrim, the popover card, the 150/120 ms fade, the Done button — around a RAIL
 *  of sections (Audio, Playback, New songs, Sample folders, Interface, Keyboard) and ONE page, the chosen
 *  section's (R-SET-5): a section clicked cross-fades its page in while the rail's highlight slides to
 *  it, and a page taller than the card scrolls on its own. A setting that is one value of a list is a
 *  combo box — Artboard's `ComboBox`, its field drawn here so a value arriving from the model
 *  cross-fades (`SettingCombo`); an on/off setting is a toggle whose knob eases (`SettingToggle`)
 *  (R-SET-6). The sample folders and the keymap (R-SET-4) are lists, drawn by their pages: a key chip
 *  clicked LISTENS for the next key (Escape cancels, Backspace removes it), "+" listens for one more,
 *  Reset gives every changed action its defaults.
 *
 *  Every control is a command line (`onCommand`): `settings set output=<id>`, `folder add <path>`,
 *  `settings set key.<action>=…` — the sheet holds no setting of its own; it draws `AppModel::settings`
 *  and `devices` when they change, so a change made from a shell shows on its page too.
 *
 *  Drawn in the normal pass (the App renders it after the screens): its own paint, then the pages and
 *  their controls; an open combo's list in the overlay pass, over everything. The self-drawn parts
 *  are MEASURED, so their boxes are computed in the paint — measurement is only valid during a render
 *  (design rule R5) — and kept for the next hit test.
 */
#pragma once
#include "../../../cosmo/widgets/ContextMenu.h"
#include "../Theme.h"
#include "../A11y.h"
#include "../Words.h"
#include "AppModel.h"
#include "MidiPortsView.h"
#include "../../../interstellar/app/widgets/EasedScroll.h"
#include "../../../cosmo/widgets/HoverFade.h"
#include "../../../../core/Artboard/src/ui/concrete/ComboBox.h"
#include "../../../../core/Artboard/src/ui/concrete/ToggleSwitch.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    /** Artboard's ComboBox — its behaviour (the list, its scroll, a pick) untouched — with the field drawn
     *  in cosmo's tokens and its label CROSS-FADED when the value changes, whoever changed it (FR-41). */
    class SettingCombo : public artboard::ComboBox
    {
    public:
        SettingCombo();
        void advance(double nowMs) override;
        /** Close the list (a click elsewhere, Escape, the sheet closing) — as a click on the field does. */
        void close();
        /** LIVE: how far the label has cross-faded to the value it shows now (1 = settled). */
        double labelAmount() const { return mFade.value(); }
        const std::string &shown() const { return mTo; }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;

    private:
        std::string mFrom, mTo;
        artboard::AnimatedProperty mFade{1.0};
        bool mPlaced = false;
    };

    /** Artboard's ToggleSwitch, its knob drawn here from an eased copy of `on()` — so a value set from the
     *  model (`setOn`) slides like a click does (design rule §1). */
    class SettingToggle : public artboard::ToggleSwitch
    {
    public:
        SettingToggle();
        void advance(double nowMs) override;
        double amount() const { return mKnob.value(); } // LIVE: 0 off … 1 on

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;

    private:
        artboard::AnimatedProperty mKnob{0.0};
        double mLast = -1.0;
        bool mPlaced = false;
    };

    class SettingsSheet : public artboard::Segment
    {
    public:
        enum Row { kOutput = 0, kInput, kRate, kBuffer, kMetronome, kClickLevel, kPreviewLevel, kNewBpm, kNewSig, kMotion, kAutosave, kDriver, kMidiIn, kRecQuant, kCountIn,
                   kSurface, kSurfacePort, kUiScale, kContrast, kLanguage, kCpu, kThreads, kRows }; // kSurface…: R-CTRL-2, the MIDI page; kUiScale, kContrast: R-ACCESS-1; kLanguage: R-ACCESS-2
        enum Section { kAudio = 0, kPlayback, kNewSongs, kFolders, kInterface, kKeyboard, kMidi, kPlugins, kSections }; // kMidi: R-CTRL-1; kPlugins: R-VST-12
        static constexpr double kCardW = 900.0, kCardH = 700.0; // at most (R-UI-18: it was a fixed 720 × 520, its hints cut off)
        /** The sheet's card (local): min(kCardW, the window − kMargin) × min(kCardH, the window − kMargin), centred (R-UI-18). */
        artboard::Rect card() const { return cardRect(); }
        static constexpr double kMargin = 64.0;                 // … and the window less this, each way
        static constexpr double kRailW = 164.0;   // the sections' column
        static constexpr double kPad = 24.0;
        static constexpr double kChipH = 26.0;    // the keymap's chips, "Add folder…"
        static constexpr double kRowH = 56.0;     // a setting: its name and note on the left, its control on the right
        static constexpr double kComboW = 220.0, kControlH = 28.0;

        SettingsSheet();
        void bind(const solaris::AppModel &m);
        void show();
        void close();
        bool isOpen() const { return mOpen && !mClosing; }
        /** The LIVE eased appearance (0 shut … 1 open) — what a test reads to tell a fade from a cut. */
        double appearAmount() const { return mAppear.value(); }

        std::function<void(const std::string &line)> onCommand;
        std::function<void()> onAddFolder;
        /** R-VST-12: "Add folder…" on the Plugins page — the host's folder picker, then `plugins folder add`. */
        std::function<void()> onAddPluginFolder;
        /** R-DEV-1: the menu a port's device field opens (the app's context menu, over the sheet). */
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> onMenu;
        /** R-MIDI-4: a named MIDI port's name typed (the app's rename field, over the sheet). */
        std::function<void(const std::string &current, artboard::Point world, std::function<void(const std::string &)> done)> onRename;
        /** R-MIDI-4: the MIDI page's devices and named ports; `midiPortRect` in window coordinates, scrolled to when hidden. */
        const MidiPortsView &midiPorts() const { return mMidiPorts; }
        artboard::Rect midiPortRect(MidiPortsView::Part part, const std::string &owner = std::string()) const;

        // R-SET-5: the sections — geometry in window coordinates, from the last layout
        void showSection(int s); // as a click on the rail
        int section() const { return mSection; }
        artboard::Rect railRect(int s) const;
        double pageAmount(int s) const;            // LIVE: a page's opacity in the cross-fade
        double railHighlightY() const { return mRailY.value(); } // LIVE: the highlight's top
        static const char *sectionTitle(int s);
        /** R-SET-7: a page's segments, their titles in order (English keys); the segment a row is under ("" none);
         *  the page a row is on (−1 none). */
        static std::vector<std::string> segments(int section);
        static std::string segmentOf(int row);
        static int sectionOf(int row);

        // R-SET-6: the controls
        artboard::Rect controlRect(int row) const; // the combo's field or the toggle
        /** R-ACCESS-1: the sections (tabs), the shown page's rows — a combo stepped through its choices (Enter: the next),
         *  ONE `settings set` line a step; a toggle, its click — and Done. */
        void accessibles(std::vector<A11yNode> &out);
        int optionCount(int row) const;
        std::string optionLabel(int row, int i) const;
        artboard::Rect optionRect(int row, int i) const; // a row of the OPEN list
        bool comboOpen(int row) const;
        double labelAmount(int row) const;         // LIVE: a combo's label cross-fade (1 = settled)
        std::string shownValue(int row) const;     // the label a combo shows now
        double toggleAmount(int row) const;        // LIVE: a toggle's knob
        std::string rowNote(int row) const;        // the line under a setting's name (R-CTRL-2: a surface's, connected or why), in the language drawn
        /** R-ACCESS-2: the combos' choices in the language drawn now (their words kept; the App calls it each paint pass). */
        void relabel();
        double surfaceNoteAmount() const { return mSurfNoteFade.value(); } // LIVE: the surface's note cross-fading to its new text

        // geometry, from the last paint (a test renders a frame first)
        artboard::Rect doneRect() const { return mDone; }
        artboard::Rect addFolderRect() const { return mAddFolder; }
        artboard::Rect folderRemoveRect(int i) const { return i >= 0 && i < (int)mRemove.size() ? mRemove[(size_t)i] : artboard::Rect{}; }
        /** R-VST-12, the Plugins page — from the last paint: "Add folder…", a folder's ×, "Scan now". */
        artboard::Rect addPluginFolderRect() const { return mAddPluginFolder; }
        artboard::Rect pluginFolderRemoveRect(const std::string &path) const;
        artboard::Rect scanRect() const { return mScan; }
        /** LIVE: a plugin folder's row presence (it grows in when added and shrinks out when removed). */
        double pluginFolderAmount(const std::string &path) const;
        /** LIVE: "Scanning…" shown (0 … 1) — the scan is sent only once it has been painted whole (R2). */
        double scanningAmount() const { return mScanFade.value(); }
        /** The status line under the list ("Plugins found: N", and what could not be read). */
        std::string pluginStatus() const { return mPluginStatus; }
        /** R-CTRL-1, the MIDI page: mapping `i`'s remove (`settings.mappings[i]`), from the last paint. */
        artboard::Rect mapRemoveRect(int i) const { return i >= 0 && i < (int)mMapRemove.size() ? mMapRemove[(size_t)i] : artboard::Rect{}; }
        /** LIVE: a mapping row's presence — it grows in when made and shrinks out when forgotten (keyed by its control). */
        double mapRowAmount(const std::string &cc) const;
        /** R-DEV-1/5, the Audio page's PORTS — keyed by port name: its device field (window coordinates, the last
         *  paint), its row's presence (LIVE), the device it shows, its line and that line's cross-fade (LIVE, 1 settled). */
        artboard::Rect portFieldRect(const std::string &port) const;
        double portRowAmount(const std::string &port) const;
        std::string portDeviceLabel(const std::string &port) const;
        std::string portNote(const std::string &port) const;
        double portNoteAmount(const std::string &port) const;
        /** Scroll (eased) the CURRENT page so a rect from the last paint is inside it. */
        void revealRect(const artboard::Rect &r);

        // R-SET-4, the Keyboard page — geometry from the last paint; `i` indexes the action's keys in the model
        artboard::Rect keyChipRect(const std::string &action, int i) const;
        artboard::Rect keyAddRect(const std::string &action) const;
        artboard::Rect keyResetRect() const { return mKeyReset; }
        /** The action a click is listening for ("" when none) and the slot the next key lands in. */
        const std::string &listeningFor() const { return mListenAction; }
        int listeningSlot() const { return mListenSlot; }
        /** LIVE, eased: a slot's listening look, and a combo chip's presence (it grows in and shrinks out). */
        double listenAmount(const std::string &action, int slot) const;
        double keyChipAmount(const std::string &action, const std::string &combo) const;

        void advance(double nowMs) override;
        bool handleKey(const artboard::KeyEvent &e) override;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &) const override { return mOpen && !mClosing; }

    private:
        class Page; // a section's page: clipped, cross-faded, its own scroll; painted by `paintPage`
        friend class Page;
        struct Chip
        {
            std::string label, value; // label: words (`say`) or data (a device's name) — shown in the language drawn
        };
        struct KeyChipLive
        {
            std::string combo;
            artboard::AnimatedProperty amt{0.0};
            bool gone = false, placed = false;
            double last = -1.0;
        };
        struct KeyRowLive
        {
            std::string id;
            std::vector<KeyChipLive> chips;     // the model's keys in order, and the ones leaving where they were
            artboard::AnimatedProperty changed{0.0}; // not its defaults: a dot beside it
            bool placed = false;
            double last = -1.0;
        };
        struct Eased
        {
            artboard::AnimatedProperty p{0.0};
            double last = 0.0;
        };

        artboard::Rect cardRect() const;
        artboard::Rect pageRect() const;
        void layoutPages();
        void paintPage(artboard::IRenderTarget &t, int s, const Page &page) const;
        void paintRows(artboard::IRenderTarget &t, int s, double w, double oy) const;
        void paintFolders(artboard::IRenderTarget &t, double w, double oy, double px, double py) const;
        void paintKeyboard(artboard::IRenderTarget &t, double w, double oy, double px, double py) const;
        void paintMidi(artboard::IRenderTarget &t, double w, double oy, double px, double py) const;
        void paintPlugins(artboard::IRenderTarget &t, double w, double oy, double px, double py) const; // R-VST-12
        std::string current(int row) const; // the row's setting, as its options' values spell it
        std::string rowWords(int row) const; // the line under a setting's name, as words (Words.h)
        void closeCombos();
        bool anyComboOpen() const;
        int hoverId(const artboard::Point &p) const;
        void listen(const std::string &action, int slot);
        void stopListening() { mListenAction.clear(); mListenSlot = -1; }
        const solaris::KeyActionModel *keyModel(const std::string &id) const;
        static std::string slotKey(const std::string &action, int slot) { return action + "#" + std::to_string(slot); }

        std::vector<Chip> mChips[kRows];       // a combo's options: what it shows, what it sends
        std::shared_ptr<SettingCombo> mCombos[kRows];
        std::shared_ptr<SettingToggle> mToggles[kRows];
        std::vector<std::shared_ptr<Page>> mPages;
        bool mBound = false;
        std::string mLabelsLang;                // R-ACCESS-2: the language the combos' choices were last shown in
        std::vector<std::string> mFolders;
        std::string mOutput, mInput;
        int mRate = 48000, mBuffer = 256;
        double mLatencyMs = 0;
        solaris::SettingsModel mSettings;
        solaris::SurfaceModel mSurface; // R-CTRL-2: connected, or why not
        std::string mSurfNote, mSurfNoteOld; // … its note, and the one it cross-fades from
        artboard::AnimatedProperty mSurfNoteFade{1.0};
        bool mSurfNotePlaced = false;

        bool mOpen = false, mClosing = false, mShowWanted = false, mCloseWanted = false;
        double mNowMs = 0.0;
        artboard::AnimatedProperty mAppear{0.0};
        int mSection = kAudio;
        bool mSectionPlaced = false;
        artboard::AnimatedProperty mRailY{0.0};
        double mRailLast = -1.0;
        cosmo_v2::HoverFade mHover;
        // measured in the last paint
        mutable std::vector<artboard::Rect> mRemove;
        mutable std::vector<artboard::Rect> mMapRemove; // R-CTRL-1
        mutable std::vector<std::string> mMapRemoveCc;   // … whose each is
        struct MapRow
        {
            solaris::MapModel m;
            artboard::AnimatedProperty amount{0.0};
            bool fresh = true, leaving = false;
        };
        std::vector<MapRow> mMapRows;                    // the model's, and the forgotten ones still shrinking
        // R-DEV-1/5: the song's ports — keyed by name; a removed one stays to shrink out
        struct PortRow
        {
            solaris::PortModel p;
            std::string device, label, note, noteOld, noteWant;
            int channel = 0;
            artboard::AnimatedProperty amount{0.0}, noteFade{1.0};
            bool fresh = true, leaving = false, notePlaced = false;
        };
        std::vector<PortRow> mPortRows;
        bool mPortsPlaced = false;
        std::vector<solaris::DeviceInfo> mDevices;
        mutable std::vector<std::pair<std::string, artboard::Rect>> mPortFields; // from the last paint, window coordinates
        void paintPorts(artboard::IRenderTarget &t, double w, double oy, double px, double py) const;
        void openPortMenu(const PortRow &r, const artboard::Point &world);
        bool mMapPlaced = false;
        artboard::Point onMidiPage(const artboard::Point &p) const;
        double mMidiAsked = -1e9; // when the MIDI page last asked what is plugged in
        MidiPortsView mMidiPorts;                                       // R-MIDI-4: above the MIDI page's rows
        double pageLead(int s) const { return s == kMidi ? mMidiPorts.height() : 0.0; } // … which begin under it
        mutable artboard::Rect mDone, mAddFolder;
        // R-VST-12: the plugin folders, keyed by path — a removed one stays to shrink out; the scan, sent once shown
        struct PluginFolderRow
        {
            std::string path;
            artboard::AnimatedProperty amount{0.0};
            bool fresh = true, leaving = false;
        };
        std::vector<PluginFolderRow> mPluginRows;
        bool mPluginRowsPlaced = false, mPluginDefault = true;
        std::vector<std::string> mPluginProblems;
        size_t mPluginCount = 0;
        std::string mPluginStatus, mPluginStatusOld;
        artboard::AnimatedProperty mPluginStatusFade{1.0};
        bool mPluginStatusPlaced = false;
        bool mScanWanted = false;
        mutable bool mScanShown = false;           // the last paint drew "Scanning…" whole
        artboard::AnimatedProperty mScanFade{0.0};
        mutable artboard::Rect mAddPluginFolder, mScan;
        mutable std::vector<std::pair<std::string, artboard::Rect>> mPluginRemove;

        // R-SET-4
        std::vector<KeyRowLive> mKeyRows;
        bool mKeysEver = false;
        std::string mListenAction;
        int mListenSlot = -1;
        std::map<std::string, Eased> mListen;  // "<action>#<slot>" → its listening look
        Eased mResetLive;
        bool mResetPlaced = false;
        mutable std::map<std::string, std::vector<artboard::Rect>> mKeyChipRects;
        mutable std::map<std::string, artboard::Rect> mKeyAddRects;
        mutable artboard::Rect mKeyReset;
    };
}
}
