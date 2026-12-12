#include "App.h"
#include "widgets/KeyState.h"
#include <filesystem>
#include "widgets/CommandLine.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace arstro
{
namespace interstellar_v1
{
    using namespace artboard;
    using interstellar::Screen;

    namespace
    {
        constexpr double kActiveWindowMs = 700.0;   // longer than the longest tween (520 ms in cosmo)
        constexpr int kKeyBackspace = 8, kKeyEsc = 27, kKeySpace = 32, kKeyLeft = 37, kKeyRight = 39, kKeyDelete = 46;
        constexpr int kKeyComma = 188, kKeyPeriod = 190;   // R-EDT-1: Insert, Overwrite (OEM codes, as the host sends them)

    }

    const interstellar::AppModel &App::emptyModel()
    {
        static const interstellar::AppModel m;
        return m;
    }

    App::App(AppHooks hooks, double width, double height)
        : mHooks(std::move(hooks)), mW(width), mH(height), mPhysW(width), mPhysH(height)
    {
        installInterstellarAccent();   // FIRST: before any widget reads the accent

        mHome = std::make_shared<HomeScreen>();
        mHome->thumbnail = mHooks.thumbnail;
        mHome->onNewProject = [this] { if (onPickProjectToCreate) onPickProjectToCreate(); };
        mHome->onOpenProject = [this] { if (onPickProjectToOpen) onPickProjectToOpen(); };
        mHome->onSettings = [this] { openSettings(); };
        mHome->onOpenRecent = [this](int i) {
            const auto &m = mHooks.model ? mHooks.model() : emptyModel();
            std::vector<interstellar::RecentModel> rec = m.recents;
            std::stable_sort(rec.begin(), rec.end(), [](const auto &a, const auto &b) { return a.lastOpened > b.lastOpened; });
            if (i < 0 || i >= (int)rec.size()) return;
            mLoading->setProjectName(rec[i].name);   // the loading screen names what is opening
            dispatch("project open " + cmd::quote(rec[i].path));
        };
        mLoading = std::make_shared<LoadingView>();
        mEdit = std::make_shared<EditScreen>();
        mEdit->onCommand = [this](const std::string &l) { return dispatch(l); };
        mEdit->onAddFootage = [this] { if (onPickFootage) onPickFootage(); };
        mEdit->monitor()->onEmptyAction = [this] { if (onPickFootage) onPickFootage(); };   // R-UI-21d: the empty project's one button
        mEdit->onHome = [this] { requestHome(); };
        mEdit->gradeDeck()->thumbnail = mHooks.thumbnail;
        // R-CLR-4: the stills gallery
        mEdit->gradeDeck()->stillPicture = mHooks.stillPicture;
        mEdit->gradeDeck()->onStillContext = [this](const std::string &id, Point at) { openStillContext(id, at); };
        // R-DLV-3: render presets — chosen from a list, or the Deliver controls kept under a name
        mEdit->outputSpec()->onPresetMenu = [this](Rect at) {
            const auto &m = mHooks.model ? mHooks.model() : emptyModel();
            auto os = mEdit->outputSpec();
            std::vector<cosmo_v2::ContextMenu::Item> items;
            items.push_back({std::string(os->preset().empty() ? "\xE2\x80\xA2  " : "     ") + "Custom", [os] { os->setPreset(std::string()); }});
            for (const auto &p : m.renderPresets)
                items.push_back({std::string(os->preset() == p.name ? "\xE2\x80\xA2  " : "     ") + p.name, [os, n = p.name] { os->setPreset(n); }});
            mEdit->contextMenu()->open(std::move(items), at.x, at.y + at.h);
            noteActivity();
        };
        // R-DLV-2: this render's burn-ins — each item toggles one; Text… asks for its words
        mEdit->outputSpec()->onBurnMenu = [this](Rect at) {
            auto os = mEdit->outputSpec();
            static const char *names[OutputSpec::kBurns] = {"Timecode, bottom left", "Source timecode, bottom right", "Clip name, top left",
                                                            "Source name, top right", "Text\xE2\x80\xA6, top centre"};
            std::vector<cosmo_v2::ContextMenu::Item> items;
            for (int b = 0; b < OutputSpec::kBurns; ++b)
            {
                const bool on = os->burn(b) && (b != OutputSpec::BurnText || !os->burnText().empty());
                std::string label = std::string(on ? "\xE2\x80\xA2  " : "     ") + names[b];
                if (b == OutputSpec::BurnText && on) label = "\xE2\x80\xA2  Text: " + os->burnText();
                if (b == OutputSpec::BurnText) items.push_back({label, [os] { if (os->onBurnText) os->onBurnText(os->burnText()); }});
                else items.push_back({label, [os, b, on] { os->setBurn(b, !on); }});
            }
            mEdit->contextMenu()->open(std::move(items), at.x, at.y + at.h);
            noteActivity();
        };
        // R-DLV-1: the timeline's captions on this render — each way toggles; none to offer says where they come from
        mEdit->outputSpec()->onCaptionsMenu = [this](Rect at) {
            auto os = mEdit->outputSpec();
            std::vector<cosmo_v2::ContextMenu::Item> items;
            if (os->timelineCaptions() == 0)
                items.push_back({"No captions on this timeline \xE2\x80\x94 File \xE2\x80\xBA Import Captions\xE2\x80\xA6", [] {}, "", false});
            else
            {
                static const char *names[OutputSpec::kCapWays] = {"Burn into the picture", "Subtitle track (MP4, MOV, MKV)", "Sidecar .srt beside the file"};
                for (int k = 0; k < OutputSpec::kCapWays; ++k)
                {
                    const bool on = os->captionWay(k);
                    items.push_back({std::string(on ? "\xE2\x80\xA2  " : "     ") + names[k], [os, k, on] { os->setCaptionWay(k, !on); }});
                }
            }
            mEdit->contextMenu()->open(std::move(items), at.x, at.y + at.h);
            noteActivity();
        };
        mEdit->outputSpec()->onBurnText = [this](const std::string &current) {   // R-DLV-2
            mEdit->namePrompt()->show("Burn in text", "Words over every frame of this render, top centre (empty: none).", current, "Burn in",
                                      [this](const std::string &t) { mEdit->outputSpec()->setBurnText(t); });
        };
        mEdit->outputSpec()->onSavePreset = [this](const std::string &flags) {
            mEdit->namePrompt()->show("Save render preset", "These output settings, by name — in every project.", "", "Save",
                                      [this, flags](const std::string &name) {
                                          if (!name.empty()) dispatch("render preset save " + cmd::quote(name) + " " + flags);
                                      });
        };
        // R-CLR-3: the node graph — a click makes a node the Grade target, a right-click its menu
        mEdit->gradeDeck()->nodeGraph()->onSelect = [this](const std::string &bind) { dispatch("rack select " + cmd::quote(bind)); };
        mEdit->gradeDeck()->nodeGraph()->onContext = [this](const NodeGraph::Node &n, Point at) { openNodeContext(n, at); };
        mEdit->gradeDeck()->onStillActivate = [this](const std::string &id) {
            const auto b = selectedBind();
            if (!b.empty()) dispatch("still apply " + cmd::quote(id) + " " + cmd::quote(b));
        };
        mEdit->timeline()->peaksFor = mHooks.audioPeaks;   // R-AUD-7
        mEdit->onRackContext = [this](int i, Point at) { openRackContext(i, at); };
        mEdit->onCapture = [this](Rect r) { openCaptureMenu(r); };
        mEdit->monitor()->onAngle = [this](int k) { dispatch("multicam angle " + std::to_string(k)); };   // R-EDT-5
        mEdit->monitor()->onWipe = [this](double at) { dispatch("view wipe --at " + cmd::num(at)); };     // R-CLR-5
        // the image-processing stack (R-FX-5): the catalog menu and a row's menu
        // the CLIP switch in the scopes paints the monitor's overlay from the frame it shows
        mEdit->gradeInspector()->scopes()->onClipWarning = [this](bool on) {
            if (on && !mFrame.empty()) mEdit->monitor()->setClipMask(clipMaskOf(mFrame));
            mEdit->monitor()->setClipWarning(on);
        };
        mEdit->gradeInspector()->onAddEffect = [this](Rect r) { openAddEffectMenu(r); };
        mEdit->gradeInspector()->onPluginContext = [this](const std::string &id, Point w) { openPluginContext(id, w); };
        mEdit->gradeInspector()->onMarkMenu = [this](const std::string &a, Point w) { openMarkMenu(a, w); };
        // a LUT effect's file row (R-COLOR-5): the host picks the .cube, the line sets it
        mEdit->gradeInspector()->effectPanel()->onChooseFile = [this](const std::string &id, const std::string &key) {
            if (onPickLutToOpen)
                onPickLutToOpen([this, id, key](const std::string &path) { dispatch("set " + cmd::quote(id + "." + key + "=" + path)); });
        };
        // the Cut tab, like an editor (R-UI-14)
        mEdit->onDropSource = [this](const std::string &src, const std::string &track, double at) { dropSource(src, track, at); };
        mEdit->onClipContext = [this](const std::string &id, Point w) { openClipContext(id, w); };
        mEdit->onClipOpen = [this](const std::string &id) { openSongOfClip(id); };   // R-SONG-7
        mEdit->songPage()->onImport = [this] { importSong(); };
        mEdit->onKeyContext = [this](const std::string &a, double t, Point w) { openKeyContext(a, t, w); };
        mEdit->onKeyPlotContext = [this](double t, Point w) { openKeyPlotContext(t, w); };
        mEdit->onAnimateMenu = [this](Rect w) { openAnimateMenu(w); };
        mEdit->onKeyRowContext = [this](const std::string &a, Point w) { openKeyRowContext(a, w); };
        mEdit->onLaneContext = [this](const std::string &trk, double t, Point w) { openLaneContext(trk, t, w); };
        // the ref-frame slider previews in the monitor while dragged, nothing committed (R-RACK-3)
        mEdit->gradeDeck()->onPreview = [this](const std::string &bind, double t) {
            mPreviewBind = t < 0 ? std::string() : bind;
            mPreviewAt = t;
            noteActivity();
        };
        mEdit->contextMenu()->onRename = [this](const std::string &typed) {
            const std::string name = cmd::bindName(typed);
            if (!name.empty() && !mRenameTarget.empty() && name != mRenameTarget)
                dispatch("rack rename " + cmd::quote(mRenameTarget) + " " + cmd::quote(name));
            mRenameTarget.clear();
        };
        // Engine Settings: COSMO's dialog, one instance for Home and Edit (cosmo R-SETTINGS-5).
        // Each chip is a `settings set` line — the service owns and persists the values; the
        // Input row is hidden because Interstellar has no touch shell.
        mSettings = std::make_shared<cosmo_v2::SettingsDialog>(palette::primary());
        mSettings->setInputRowShown(false);
        mSettings->onUiScale = [this](int v) { dispatch("settings set uiScale=" + std::to_string(v)); };
        mSettings->onPreviewEdge = [this](int v) { dispatch("settings set previewEdge=" + std::to_string(v)); };
        mSettings->onThreads = [this](int v) { dispatch("settings set threads=" + std::to_string(v)); };
        mSettings->onCpuPercent = [this](int v) { dispatch("settings set cpuPercent=" + std::to_string(v)); };
        mSettings->onUseGpu = [this](bool on) { dispatch(std::string("settings set useGpu=") + (on ? "1" : "0")); };
        // Interstellar's own row, after cosmo's (opt-in: cosmo's dialog has none). R-PLAY-3
        mSettings->setExtraRows({{"Hardware video", "H.264 / H.265 on the video unit", {"Off", "On"}, 0,
                                  [this](int i) { dispatch(std::string("settings set hardwareVideo=") + (i ? "1" : "0")); }},
                                 {"Preview cache", "graded frames, built when idle", {"Off", "On"}, 1,   // R-PLAY-1
                                  [this](int i) { dispatch(std::string("settings set previewCache=") + (i ? "1" : "0")); }}});
        mToast = std::make_shared<cosmo_v2::Toast>();
        // the family's rule for a destructive button (R-UI-21b): outlined beside a primary, filled alone
        mEdit->confirm()->setDestructiveStyle(cosmo_v2::ConfirmDialog::DestructiveStyle::Auto);
        buildMenus();

        mRecognizer.setSink([this](const Gesture &g) {
            if (mSettings->isOpen()) { mSettings->onGesture(g); return; }   // a modal owns input
            if (mScreen == Screen::Home)
                mHome->onGesture(g);
            else if (mScreen == Screen::Edit)
                mEdit->onGesture(g);
            // Screen::Loading swallows input: the transition is not interactive
        });
        layoutAll();
    }

    void App::setSize(double width, double height)
    {
        mPhysW = std::max(1.0, width);
        mPhysH = std::max(1.0, height);
        noteActivity();
        applyLogicalSize();
    }

    // ── screen scale: cosmo's R-SCALE, as cosmo's App does it ───────────────────────────
    // The DRAWN scale eases (260 ms, the shell zoom); while it moves, the logical box and the
    // whole layout are re-derived from it every frame — deriving them once would zoom the
    // transform and leave the panels at the old size, which is worse than a snap.

    void App::setUiScale(int percent, bool animate)
    {
        if (percent == mUiScale && mScaleBound) return;
        mUiScale = percent;
        if (animate) mScaleAnim.animateTo(percent / 100.0, 260.0, Easing::EaseOutCubic, mNowMs);
        else mScaleAnim.set(percent / 100.0);
        applyLogicalSize();
    }

    void App::applyLogicalSize()
    {
        const double sc = std::max(0.25, mScaleAnim.value());
        mW = std::max(1.0, mPhysW / sc);
        mH = std::max(1.0, mPhysH / sc);
        layoutAll();
    }

    Transform App::rootTransform() const
    {
        const double sc = mScaleAnim.value();
        return Transform::scaling(sc, sc);
    }

    void App::openSettings()
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        const auto &st = m.settings;
        mSettings->setExtraSelected(0, st.hardwareVideo ? 1 : 0);
        mSettings->setExtraSelected(1, st.previewCache ? 1 : 0);
        mSettings->show(st.uiScale, mMaxUiScale, st.previewEdge, st.threads, st.cpuPercent, st.useGpu, st.gpuAvailable, false);
        noteActivity();
    }

    std::string App::selectedBind() const
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        if (m.selectedRack < 0 || m.selectedRack >= (int)m.rack.size()) return std::string();
        return m.rack[(size_t)m.selectedRack].bindName;
    }

    /** Cosmo's right-click menu on a rack node (cosmo's openEditContext, Interstellar's items).
     *  Right-clicking OUTSIDE the selection selects that node first; inside it, the selection stays,
     *  so "Group Selection" groups all of it — cosmo's rule. */
    void App::openRackContext(int i, Point at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        if (i < 0 || i >= (int)m.rack.size()) return;
        const auto n = m.rack[(size_t)i];
        if (n.bindName.empty()) return;
        const std::string b = cmd::quote(n.bindName);
        if (!n.selected) dispatch("rack select " + b);
        const auto &m2 = mHooks.model ? mHooks.model() : emptyModel();   // after the select
        std::string selection;
        int selected = 0;
        for (const auto &r : m2.rack)
            if (r.selected && !r.bindName.empty()) { selection += " " + cmd::quote(r.bindName); ++selected; }
        std::vector<cosmo_v2::ContextMenu::Item> items;
        items.push_back({"Add Footage\xE2\x80\xA6", [this] { if (onPickFootage) onPickFootage(); }});
        items.push_back({selected > 1 ? "Group Selection" : "Group", [this] { dispatch("rack group new"); }, "Ctrl+G"});
        if (n.group) items.push_back({"Ungroup", [this, b] { dispatch("rack ungroup " + b); }});
        if (!n.failed)
            items.push_back({n.bypass ? "Enable Filter" : "Disable Filter",
                             [this, name = n.bindName, on = !n.bypass] { dispatch("set " + name + ".bypass=" + (on ? "1" : "0")); }});
        items.push_back({"Rename\xE2\x80\xA6", [this, name = n.bindName] {
            mRenameTarget = name;
            mEdit->contextMenu()->enterRenameMode(name);
        }});
        if (!n.group && !n.failed) items.push_back({"Duplicate as Variant", [this, b] { dispatch("rack duplicate " + b); }, "Ctrl+D"});
        // R-MEDIA-3: a missing file, found where it is now
        if (!n.group && n.failed && n.offlineWhy.empty())
            items.push_back({"Relink\xE2\x80\xA6", [this, b, file = std::filesystem::path(n.media).filename().string()] {
                if (onPickMediaToRelink)
                    onPickMediaToRelink(file, [this, b](const std::string &p) { dispatch("media relink " + b + " " + cmd::quote(p)); });
            }});
        // R-MEDIA-2: a lighter file for the monitor
        if (!n.group && !n.failed && n.video)
        {
            bool making = false;
            for (const auto &j : m2.proxyJobs) making = making || (j.rackObj == n.rackObj && (j.state == "queued" || j.state == "running"));
            if (!making) items.push_back({n.proxy.empty() ? "Make Proxy" : "Make Proxy Again", [this, b] { dispatch("proxy make " + b); }});
            if (!n.proxy.empty() || making) items.push_back({making ? "Cancel Proxy" : "Remove Proxy", [this, b] { dispatch("proxy remove " + b); }});
        }
        if (!n.group)
        {
            // R-COLOR-2: what the source IS — the list opens in place of this menu
            std::string now = "Rec.709";
            for (const auto &c : m2.colourInputs) if (c.id == n.input) now = c.label;
            items.push_back({"Input Colour (" + now + ")\xE2\x80\xA6", [this, name = n.bindName, at] { openInputColourMenu(name, at); }});
            // R-COLOR-5/6: an input LUT in, the source's colour out
            items.push_back({n.lut.empty() ? "Input LUT\xE2\x80\xA6" : "Change Input LUT\xE2\x80\xA6", [this, name = n.bindName] {
                if (onPickLutToOpen)
                    onPickLutToOpen([this, name](const std::string &path) { dispatch("set " + cmd::quote(name + ".lut=" + path)); });
            }});
            if (!n.lut.empty()) items.push_back({"Remove Input LUT", [this, name = n.bindName] { dispatch("set " + cmd::quote(name + ".lut=none")); }});
            if (!n.failed)
                items.push_back({"Export LUT\xE2\x80\xA6", [this, name = n.bindName, b] {
                    if (onPickLutToSave)
                        onPickLutToSave(name + ".cube", [this, b](const std::string &path) { dispatch("lut export " + b + " --out " + cmd::quote(path)); });
                }});
        }
        if (!n.failed) items.push_back({"Copy Grade", [this, b] { dispatch("grade copy " + b); }});
        if (m2.hasGradeClipboard)
            items.push_back({selected > 1 ? "Paste Grade to Selection" : "Paste Grade", [this, selection] { dispatch("grade paste" + selection); }});
        if (!n.group && n.usedBy == 0) items.push_back({"Remove from Rack", [this, b] { dispatch("rack remove " + b); }});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    // ── the menu bar: the family's File · Edit · <the app's own> · View (R-UI-7 amended, R-FAMILY-0) ──
    // Every item is a command line or a host picker — the menus add no behaviour of their own. A
    // shortcut lives in the item's shortcut field (drawn in its own right-aligned column), groups are
    // divided by separators, and an item that cannot act now is disabled. Each menu is rebuilt from
    // the model when what it shows changes; the builders below are the ONE description of a menu.

    namespace
    {
        using MItem = cosmo_v2::MenuStrip::Item;
        MItem item(std::string label, std::function<void()> action, std::string shortcut = std::string(), bool enabled = true)
        {
            MItem it;
            it.label = std::move(label);
            it.action = std::move(action);
            it.shortcut = std::move(shortcut);
            it.enabled = enabled;
            return it;
        }
        const char *kBullet = "\xE2\x80\xA2  ", *kNoBullet = "     ";   // a marked row, and the indent that lines the others up
        /** A label cut to `max` bytes on a UTF-8 boundary, with U+2026. */
        std::string clipLabel(const std::string &l, size_t max = 34)
        {
            if (l.size() <= max) return l;
            size_t n = max - 3;
            while (n > 0 && ((unsigned char)l[n] & 0xC0) == 0x80) --n;
            return l.substr(0, n) + "\xE2\x80\xA6";
        }
    }

    void App::buildMenus()
    {
        auto ms = mEdit->topBar()->menus();
        for (const char *title : {"File", "Edit", "Preset", "Colour", "View"}) ms->addMenu({title, {}});
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        refreshFileMenu(m);
        refreshEditMenu(m);
        refreshPresetMenu(m);
        refreshColourMenu(m);
        refreshViewMenu(m);
    }

    /** File: the project, its media, what leaves it, and Settings… with the autosave interval
     *  (R-DLV-5) under it — the family has no Settings menu. */
    void App::refreshFileMenu(const interstellar::AppModel &m)
    {
        std::string tlName;
        for (const auto &tl : m.timelines) if (tl.id == m.currentTimeline) tlName = tl.name;
        bool offline = false;
        for (const auto &n : m.rack) offline = offline || (!n.group && n.failed);
        const int s = m.settings.autosaveSeconds;
        const std::string key = std::to_string(s) + "|" + (tlName.empty() ? "0" : "1") + (m.captions.empty() ? "0" : "1") + (offline ? "1" : "0");
        if (key == mFileMenuFor) return;
        mFileMenuFor = key;
        auto mark = [&](int v) { return std::string(s == v ? kBullet : kNoBullet); };
        std::vector<MItem> items = {
            item("New Project\xE2\x80\xA6", [this] { requestNewProject(); }, "Ctrl+N"),
            item("Open\xE2\x80\xA6", [this] { if (onPickProjectToOpen) onPickProjectToOpen(); }, "Ctrl+O"),
            MItem::sep(),
            item("Save", [this] { dispatch("project save"); }, "Ctrl+S"),
            item("Save As\xE2\x80\xA6", [this] { if (onPickSaveAs) onPickSaveAs(); }, "Ctrl+Shift+S"),
            MItem::sep(),
            item("Add Footage\xE2\x80\xA6", [this] { if (onPickFootage) onPickFootage(); }),
            // R-SONG-6: a Solaris song as a track — its whole song on main at the playhead; the clip's
            // own menu then chooses its version and section
            item("Import Song\xE2\x80\xA6", [this] { importSong(); }),
            item("Relink Media\xE2\x80\xA6", [this] { openRelinkMenu(Point(width() * 0.25, 40.0)); }, "", offline),   // R-MEDIA-3
            MItem::sep(),
            // R-XCH: a cut for another editor, and back
            item("Import Timeline\xE2\x80\xA6", [this] {
                if (onPickTimelineToImport)
                    onPickTimelineToImport([this](const std::string &p) { dispatch("interchange import " + cmd::quote(p)); });
            }),
            item("Export Timeline\xE2\x80\xA6", [this] {
                const auto &mm = mHooks.model ? mHooks.model() : emptyModel();
                std::string name;
                for (const auto &tl : mm.timelines) if (tl.id == mm.currentTimeline) name = tl.name;
                if (name.empty() || !onPickTimelineToExport) return;
                onPickTimelineToExport(name + ".fcpxml", [this, name](const std::string &p) {
                    dispatch("interchange export " + cmd::quote(name) + " --out " + cmd::quote(p));
                });
            }, "", !tlName.empty()),
            // R-DLV-1: captions — an SRT onto the open timeline, and back out
            item("Import Captions\xE2\x80\xA6", [this] {
                if (onPickCaptionsToImport)
                    onPickCaptionsToImport([this](const std::string &p) { dispatch("caption import " + cmd::quote(p)); });
            }),
            item("Export Captions\xE2\x80\xA6", [this] {
                const auto &mm = mHooks.model ? mHooks.model() : emptyModel();
                std::string name;
                for (const auto &tl : mm.timelines) if (tl.id == mm.currentTimeline) name = tl.name;
                if (name.empty() || mm.captions.empty() || !onPickCaptionsToExport) return;
                onPickCaptionsToExport(name + ".srt", [this, name](const std::string &p) {
                    dispatch("caption export " + cmd::quote(p) + " --timeline " + cmd::quote(name));
                });
            }, "", !tlName.empty() && !m.captions.empty()),
            MItem::sep(),
            item("Export Still\xE2\x80\xA6", [this] { if (onPickStillToExport) onPickStillToExport(); }),
            item("Export\xE2\x80\xA6", [this] { mEdit->setTab(EditScreen::Deliver); }),   // the Deliver tab, whose own button is Render
            MItem::sep(),
            item("Settings\xE2\x80\xA6", [this] { openSettings(); }, "Ctrl+,"),
            item(mark(60) + "Autosave Every Minute", [this] { dispatch("settings set autosave=60"); }),
            item(mark(300) + "Autosave Every 5 Minutes", [this] { dispatch("settings set autosave=300"); }),
            item(mark(0) + "Autosave Off", [this] { dispatch("settings set autosave=0"); }),
            MItem::sep(),
            item("Home", [this] { requestHome(); }),
        };
        mEdit->topBar()->menus()->setItems(kMenuFile, std::move(items));
    }

    /** Edit: Undo / Redo say WHAT ("Undo clip move shotA"), and every row that cannot act now is
     *  disabled. The actions read the model when they run, so a change of WORDS alone is relabelled
     *  in place (an open menu is neither closed nor moved by an edit landing); a change of which rows
     *  are live rebuilds the menu. Called every frame: the tab is view state, not a model revision. */
    void App::refreshEditMenu(const interstellar::AppModel &m)
    {
        const bool grade = mEdit->tab() == EditScreen::Grade;
        const interstellar::RackNodeModel *n = m.selectedRack >= 0 && m.selectedRack < (int)m.rack.size() ? &m.rack[(size_t)m.selectedRack] : nullptr;
        const bool target = n && !n->bindName.empty();
        const bool source = target && !n->group && !n->failed;
        std::string key = m.undoLabel + "|" + m.redoLabel + "|";
        for (bool b : {m.canUndo, m.canRedo, grade, target, source, target && n->group, m.hasGradeClipboard}) key += b ? '1' : '0';
        if (key == mEditMenuFor) return;
        mEditMenuFor = key;
        auto live = [this]() -> const interstellar::AppModel & { return mHooks.model ? mHooks.model() : emptyModel(); };
        auto mark = [this, live](const char *what) {
            return [this, live, what] { dispatch(std::string("mark ") + what + (mEdit->tab() == EditScreen::Cut && !live().sourceView.empty() ? " --source" : "")); };
        };
        std::vector<MItem> items = {
            item(m.canUndo ? "Undo" + (m.undoLabel.empty() ? std::string() : " " + clipLabel(m.undoLabel)) : std::string("Undo"),
                 [this, live] { if (live().canUndo) dispatch("undo"); }, "Ctrl+Z", m.canUndo),
            item(m.canRedo ? "Redo" + (m.redoLabel.empty() ? std::string() : " " + clipLabel(m.redoLabel)) : std::string("Redo"),
                 [this, live] { if (live().canRedo) dispatch("redo"); }, "Ctrl+Shift+Z", m.canRedo),
            MItem::sep(),
            item("Copy Grade", [this] { const auto b = selectedBind(); if (!b.empty()) dispatch("grade copy " + cmd::quote(b)); }, "Ctrl+C", source),
            item("Paste Grade to Selected", [this] { const auto b = selectedBind(); if (!b.empty()) dispatch("grade paste " + cmd::quote(b)); }, "Ctrl+V",
                 target && m.hasGradeClipboard),
            item("Paste Grade to All Sources", [this] { dispatch("grade paste --all"); }, "", m.hasGradeClipboard),
            MItem::sep(),
            item("Group Selection", [this] { dispatch("rack group new"); }, "Ctrl+G", target),
            item("Ungroup", [this] { const auto b = selectedBind(); if (!b.empty()) dispatch("rack ungroup " + cmd::quote(b)); }, "", target && n->group),
            item("Duplicate as Variant", [this] { const auto b = selectedBind(); if (!b.empty()) dispatch("rack duplicate " + cmd::quote(b)); }, "Ctrl+D", source),
            MItem::sep(),
            // R-EDT-1: three-point editing — on the timeline's playhead, which Grade does not have (R-UI-3)
            item("Mark In", mark("in"), "I", !grade),
            item("Mark Out", mark("out"), "O", !grade),
            item("Clear In / Out", mark("clear"), "", !grade),
            item("Insert", [this] { dispatch("edit insert"); }, ",", !grade),
            item("Overwrite", [this] { dispatch("edit overwrite"); }, ".", !grade),
        };
        auto ms = mEdit->topBar()->menus();
        const auto &old = ms->menu(kMenuEdit).items;
        bool sameRows = old.size() == items.size();
        for (size_t i = 0; sameRows && i < items.size(); ++i) sameRows = old[i].enabled == items[i].enabled && old[i].separator == items[i].separator;
        if (!sameRows) { ms->setItems(kMenuEdit, std::move(items)); return; }
        std::vector<std::string> labels;
        for (const auto &it : items) labels.push_back(it.label);
        ms->relabel(kMenuEdit, ms->menu(kMenuEdit).title, labels);
    }

    void App::requestNewProject()
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        auto pick = [this] { if (onPickProjectToCreate) onPickProjectToCreate(); };
        if (!interstellar::unsaved(m) || mScreen != interstellar::Screen::Edit) { pick(); return; }
        // the open project has unsaved edits: the Home path's question first (R-UI-7 amended)
        askUnsaved("Edits since the last save are lost if you go on without saving.", pick,
                   [this, pick] { if (dispatch("project save")) pick(); });
    }

    std::string App::unsavedTitle() const
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        return m.projectName.empty() ? std::string("Save changes to this project?") : "Save changes to \"" + m.projectName + "\"?";
    }

    /** The family's unsaved-changes dialog (R-UI-21b): ONE wording for Home, New Project and closing
     *  the window — the title names the project, the body says what is lost, Cancel · Don't save ·
     *  Save. ("Don't save" keeps its ASCII apostrophe: cosmo's dialog sizes a button by bytes.) */
    void App::askUnsaved(const std::string &lost, std::function<void()> discard, std::function<void()> save)
    {
        mEdit->confirm()->show(unsavedTitle(), lost,
                               {{"Cancel", false, false, [] {}},
                                {"Don't save", true, false, std::move(discard)},
                                {"Save", false, true, std::move(save)}});
        noteActivity();
    }

    /** View: the tabs, the view's reset, and (with a project open) the project's proxy switch
     *  (R-MEDIA-2) and the captions on the monitor (R-DLV-1), marked when on. */
    void App::refreshViewMenu(const interstellar::AppModel &m)
    {
        const int key = m.screen == interstellar::Screen::Edit ? (m.useProxies ? 2 : 1) + (m.captionsShown ? 0 : 2) : 0;
        if (key == mViewMenuFor) return;
        mViewMenuFor = key;
        std::vector<MItem> items = {
            item("Grade", [this] { mEdit->setTab(EditScreen::Grade); }, "1"),
            item("Cut", [this] { mEdit->setTab(EditScreen::Cut); }, "2"),
            item("Deliver", [this] { mEdit->setTab(EditScreen::Deliver); }, "3"),
            item("Song", [this] { openSong(mEdit->songPage()->song()); }, "4"),   // R-SONG-7
            MItem::sep(),
            item("Reset Workspace", [this] { mEdit->timeline()->resetView(); mEdit->monitor()->resetZoom(); }),   // the view, on the tab you are in (R-UI-19d)
        };
        if (key)
        {
            items.push_back(MItem::sep());
            items.push_back(item(std::string(m.useProxies ? kBullet : kNoBullet) + "Use Proxies", [this, on = !m.useProxies] { dispatch(std::string("proxy use ") + (on ? "on" : "off")); }));
            items.push_back(item(std::string(kNoBullet) + "Make Proxies for All Video", [this] { dispatch("proxy make"); }));
            // R-DLV-1: the caption under the playhead on the monitor
            items.push_back(item(std::string(m.captionsShown ? kBullet : kNoBullet) + "Show Captions",
                                 [this, on = !m.captionsShown] { dispatch(std::string("view captions ") + (on ? "on" : "off")); }));
        }
        mEdit->topBar()->menus()->setItems(kMenuView, std::move(items));
    }

    void App::refreshColourMenu(const interstellar::AppModel &m)
    {
        const bool source = m.selectedRack >= 0 && m.selectedRack < (int)m.rack.size() && !m.rack[(size_t)m.selectedRack].group &&
                            !m.rack[(size_t)m.selectedRack].bindName.empty();
        const std::string menuKey = m.workingSpace + (m.matteView ? "|matte" : "") + (source ? "|s" : "");
        if (menuKey == mColourMenuFor) return;
        mColourMenuFor = menuKey;
        // the current working space is marked with a dot; the others are indented to line up
        auto mark = [&](const char *id) { return m.workingSpace == id ? std::string(kBullet) : std::string(kNoBullet); };
        std::vector<MItem> items = {
            item(mark("rec709") + "Rec.709 Working Space", [this] { dispatch("colour working rec709"); }),
            item(mark("acescct") + "ACEScct Working Space", [this] { dispatch("colour working acescct"); }),
            MItem::sep(),
            item(std::string(kNoBullet) + "Input Colour of Selected\xE2\x80\xA6", [this] {
                const auto b = selectedBind();
                if (!b.empty()) openInputColourMenu(b, Point(width() * 0.5, 40.0));
            }, "", source),
            MItem::sep(),
            // R-CLR-4: what the monitor shows, kept with its grade
            item(std::string(kNoBullet) + "Grab Still", [this] { grabStill(); }, "Ctrl+Alt+G"),
            // R-CLR-1: the key a qualifier or a window makes, looked at
            item(std::string(m.matteView ? kBullet : kNoBullet) + "Show Matte", [this, on = !m.matteView] {
                dispatch(std::string("view matte ") + (on ? "on" : "off"));
                if (on) mEdit->setTab(EditScreen::Grade);
            }, "Shift+H"),
        };
        mEdit->topBar()->menus()->setItems(kMenuColour, std::move(items));
    }

    void App::openInputColourMenu(const std::string &bind, Point at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        std::string current = "rec709";
        bool group = false;
        for (const auto &r : m.rack)
            if (r.bindName == bind) { current = r.input; group = r.group; }
        if (group) return;
        std::vector<cosmo_v2::ContextMenu::Item> items;
        for (const auto &c : m.colourInputs)
            items.push_back({(c.id == current ? std::string("\xE2\x80\xA2  ") : std::string("     ")) + c.label,
                             [this, bind, id = c.id] { dispatch("set " + cmd::quote(bind) + ".input=" + id); }});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    void App::refreshPresetMenu(const interstellar::AppModel &m)
    {
        std::vector<std::string> names;
        for (const auto &p : m.presets) names.push_back(p.name);
        const bool target = m.selectedRack >= 0 && m.selectedRack < (int)m.rack.size() && !m.rack[(size_t)m.selectedRack].bindName.empty();
        const int state = target ? 1 : 0;
        if (names == mPresetNames && state == mPresetMenuFor) return;
        mPresetNames = names;
        mPresetMenuFor = state;
        auto ask = [this](std::function<void(const std::string &)> then) {
            mEdit->namePrompt()->show("Save preset", "The selected source's grade, saved to the library as an .apf.", "", "Save",
                                      std::move(then));
        };
        std::vector<MItem> items = {
            item("Save Preset\xE2\x80\xA6", [this, ask] {
                const auto b = selectedBind();
                if (b.empty()) return;
                ask([this, b](const std::string &name) {
                    if (!name.empty()) dispatch("preset save " + cmd::quote(name) + " --node " + cmd::quote(b));
                });
            }, "", target),
            item("Import Preset\xE2\x80\xA6", [this] { if (onPickPresetToImport) onPickPresetToImport(); }),
        };
        if (!names.empty()) items.push_back(MItem::sep());
        for (const auto &n : names)
            items.push_back(item("Apply " + n, [this, n] {
                const auto b = selectedBind();
                if (!b.empty()) dispatch("preset apply " + cmd::quote(n) + " --node " + cmd::quote(b));
            }, "", target));
        mEdit->topBar()->menus()->setItems(kMenuPreset, std::move(items));
    }

    void App::layoutAll()
    {
        for (Segment *s : std::initializer_list<Segment *>{mHome.get(), mLoading.get(), mEdit.get(), mSettings.get()})
        {
            s->x.set(0); s->y.set(0); s->width.set(mW); s->height.set(mH);
        }
        mHome->layout();
        mEdit->layout();
    }

    double App::screenOpacity(Screen s) const
    {
        switch (s)
        {
        case Screen::Home: return mHome->opacity.value();
        case Screen::Loading: return mLoading->opacity.value();
        default: return mEdit->opacity.value();
        }
    }

    Segment *App::activeRoot()
    {
        switch (mScreen)
        {
        case Screen::Home: return mHome.get();
        case Screen::Loading: return mLoading.get();
        default: return mEdit.get();
        }
    }

    bool App::dispatch(const std::string &line)
    {
        noteActivity();
        if (!mHooks.dispatch) return false;
        std::string err;
        const bool ok = mHooks.dispatch(line, err);
        // the service's own sentence, as it gave it; a refusal with no words still says what was refused
        if (!ok) say(cosmo_v2::Toast::Kind::Error, err.empty() ? "Could not run \xE2\x80\x9C" + line + "\xE2\x80\x9D." : err);
        return ok;
    }

    void App::say(cosmo_v2::Toast::Kind kind, const std::string &text)
    {
        mToast->show(kind, text);
        noteActivity();
    }

    void App::openProjectPicked(const std::string &path)
    {
        if (path.empty()) return;
        const auto slash = path.find_last_of('/');
        mLoading->setProjectName(slash == std::string::npos ? path : path.substr(slash + 1));
        dispatch("project open " + cmd::quote(path));
    }

    void App::newProjectPicked(const std::string &path)
    {
        if (path.empty()) return;
        const auto slash = path.find_last_of('/');
        mLoading->setProjectName(slash == std::string::npos ? path : path.substr(slash + 1));
        dispatch("project new " + cmd::quote(path));
    }

    void App::footagePicked(const std::vector<std::string> &paths)
    {
        if (paths.empty()) return;
        std::string line = "rack add";
        for (const auto &p : paths) line += " " + cmd::quote(p);
        dispatch(line);
    }

    void App::saveAsPicked(const std::string &path)
    {
        if (!path.empty()) dispatch("project save " + cmd::quote(path));
    }

    void App::presetImportPicked(const std::string &path)
    {
        if (!path.empty()) dispatch("preset import " + cmd::quote(path));
    }

    void App::stillExportPicked(const std::string &path)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        if (path.empty() || m.currentTimeline.empty()) return;
        dispatch("export-still --timeline " + cmd::quote(m.currentTimeline) + " --out " + cmd::quote(path) + " --at " +
                 cmd::seconds(m.playhead, m.fps > 0 ? m.fps : 24.0));
    }

    void App::frameSavePicked(const std::string &path)
    {
        if (path.empty()) return;
        dispatch("capture --out " + cmd::quote(path) + (mCaptureBind.empty() ? std::string() : " --source " + cmd::quote(mCaptureBind)));
    }

    /** What the capture button captures: the Grade target alone in Grade (what its monitor shows),
     *  the timeline at the playhead elsewhere — "" (R-UI-11). */
    std::string App::captureBind() const
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        if (mEdit->tab() != EditScreen::Grade || m.selectedRack < 0 || m.selectedRack >= (int)m.rack.size()) return std::string();
        const auto &n = m.rack[(size_t)m.selectedRack];
        return n.group || n.failed ? std::string() : n.bindName;
    }

    /** The capture button's menu (R-UI-11): cosmo's ContextMenu under the button — Copy Frame puts
     *  the full-resolution frame on the clipboard through the host, Save Frame… asks for a path. */
    void App::openCaptureMenu(Rect at)
    {
        mCaptureBind = captureBind();
        std::vector<cosmo_v2::ContextMenu::Item> items;
        if (mHooks.copyFrame)
            items.push_back({"Copy Frame", [this] {
                std::string err;
                if (!mHooks.copyFrame(mCaptureBind, err)) say(cosmo_v2::Toast::Kind::Error, err.empty() ? "Could not copy the frame." : err);
                else say(cosmo_v2::Toast::Kind::Info, "Frame copied to the clipboard.");
            }});
        items.push_back({"Save Frame\xE2\x80\xA6", [this] { if (onPickFrameToSave) onPickFrameToSave(); }});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y + at.h);
        noteActivity();
    }

    // ── the image-processing stack (R-FX-5) ──

    /** "+ Add" in the IMAGE PROCESSING list: the catalog, each item `effect add <node> --type <t>`;
     *  the new effect is selected so its parameters are what shows next. */
    void App::openAddEffectMenu(Rect at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        const std::string node = selectedBind();
        if (node.empty()) return;
        std::vector<cosmo_v2::ContextMenu::Item> items;
        for (const auto &t : m.effectTypes)
            items.push_back({t.label, [this, node, type = t.type] {
                std::set<std::string> before;
                for (const auto &e : (mHooks.model ? mHooks.model() : emptyModel()).effects) before.insert(e.id);
                if (!dispatch("effect add " + cmd::quote(node) + " --type " + type)) return;
                for (const auto &e : (mHooks.model ? mHooks.model() : emptyModel()).effects)
                    if (!before.count(e.id)) mEdit->gradeInspector()->plugins()->select(e.id);
            }});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y + at.h);
        noteActivity();
    }

    /** Right-click on a plugin row: reorder, switch, remove — Cosmo's row only switches. */
    void App::openPluginContext(const std::string &id, Point at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        std::vector<cosmo_v2::ContextMenu::Item> items;
        if (id.empty())
        {
            if (m.selectedRack < 0 || m.selectedRack >= (int)m.rack.size()) return;
            const auto &n = m.rack[(size_t)m.selectedRack];
            items.push_back({n.bypass ? "Enable Cosmo" : "Disable Cosmo", [this, b = n.bindName, on = !n.bypass] {
                dispatch("set " + cmd::quote(b + ".bypass=" + (on ? "1" : "0")));
            }});
        }
        else
        {
            const interstellar::EffectModel *e = nullptr;
            int count = 0;
            for (const auto &x : m.effects) if (x.id == id) e = &x;
            if (!e) return;
            for (const auto &x : m.effects) count += x.node == e->node;
            const std::string q = cmd::quote(id);
            if (e->order > 0) items.push_back({"Move Up", [this, q, to = e->order - 1] { dispatch("effect move " + q + " --to " + std::to_string(to)); }});
            if (e->order < count - 1) items.push_back({"Move Down", [this, q, to = e->order + 1] { dispatch("effect move " + q + " --to " + std::to_string(to)); }});
            items.push_back({e->enabled ? "Disable" : "Enable", [this, q, on = !e->enabled] { dispatch("set " + q + ".enabled=" + (on ? "1" : "0")); }});
            // R-CLR-2: a window follows what is under it, from the playhead
            if (e->type == "window.shape")
            {
                bool tracking = false;
                for (const auto &t : m.trackJobs) tracking = tracking || t.state == "queued" || t.state == "running";
                if (tracking) items.push_back({"Cancel Tracking", [this] { dispatch("track cancel"); }});
                else
                {
                    items.push_back({"Track Forward", [this, q] { dispatch("track window " + q); }});
                    items.push_back({"Track Backward", [this, q] { dispatch("track window " + q + " --back"); }});
                }
            }
            items.push_back({"Remove", [this, q] { dispatch("effect remove " + q); }});
        }
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    /** R-ANIM-2/4: a keyframe's menu — the presets, the sides typed as numbers, delete. */
    void App::openKeyContext(const std::string &address, double t, Point at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        const interstellar::AnimModel *a = nullptr;
        for (const auto &x : m.anims) if (x.address == address) a = &x;
        if (!a) return;
        const interstellar::KeyframeModel *k = nullptr;
        for (const auto &x : a->keys) if (std::fabs(x.t - t) < 5e-4) k = &x;
        if (!k) return;
        const std::string head = "key set " + cmd::quote(address) + " --at " + cmd::num(k->t);
        std::vector<cosmo_v2::ContextMenu::Item> items;
        for (const auto &p : std::vector<std::pair<const char *, const char *>>{
                 {"Linear", "linear"}, {"Ease", "ease"}, {"Ease In", "ease-in"}, {"Ease Out", "ease-out"}, {"Hold", "hold"}})
            items.push_back({p.first, [this, head, e = std::string(p.second)] { dispatch(head + " --ease " + e); }});
        if (a->owner == "rack")
            for (const auto &r : m.rack)
                if (r.rackObj == a->node)
                    items.push_back({"Edit in Grade at This Key", [this, bind = r.bindName, tt = k->t] {
                        // Grade stands on the key's source frame: what it shows there is what the key holds
                        dispatch("rack select " + cmd::quote(bind));
                        dispatch("rack frame " + cmd::quote(bind) + " --at " + cmd::num(tt));
                        setTab(0);
                    }});
        if (!a->shape)
        items.push_back({"Speed & Influence\xE2\x80\xA6", [this, head, address, kk = *k] {
            // the sides as numbers: what a speed is (units per second) and how far it reaches (%)
            mEdit->namePrompt()->showFields(
                "Keyframe at " + cmd::num(kk.t) + " s", address,
                {{"Value", cmd::num(kk.v)},
                 {"Incoming speed /s", cmd::num(kk.speedIn)}, {"Incoming influence %", cmd::num(kk.inflIn)},
                 {"Outgoing speed /s", cmd::num(kk.speedOut)}, {"Outgoing influence %", cmd::num(kk.inflOut)}},
                "Apply", [this, head, kk](const std::vector<std::string> &v) {
                    // only what was changed: a speed given makes its side a bezier, so an untouched
                    // linear side must not be sent back as "speed 0"
                    if (v.size() < 5) return;
                    const std::string was[5] = {cmd::num(kk.v), cmd::num(kk.speedIn), cmd::num(kk.inflIn), cmd::num(kk.speedOut), cmd::num(kk.inflOut)};
                    const char *flag[5] = {"value", "speed-in", "influence-in", "speed-out", "influence-out"};
                    std::string line = head;
                    for (int i = 0; i < 5; ++i)
                        if (v[(size_t)i] != was[i]) line += std::string(" --") + flag[i] + " " + v[(size_t)i];
                    if (line != head) dispatch(line);
                });
        }});
        if (KeyGraph *g = keyGraphShown())
        {
            const std::string list = g->selectionList().empty() ? address + "@" + cmd::num(k->t) : g->selectionList();
            const int n = std::max(1, g->selectionCount());
            items.push_back({n > 1 ? "Copy " + std::to_string(n) + " Keys" : std::string("Copy Key"),
                             [this, list] { dispatch("key copy --keys " + cmd::quote(list)); }, "Ctrl+C"});
        }
        items.push_back({"Delete Key", [this, address, tt = k->t] { dispatch("key remove " + cmd::quote(address) + " --at " + cmd::num(tt)); }});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    KeyGraph *App::keyGraphShown()
    {
        auto tl = mEdit->timeline();
        if (mEdit->tab() != EditScreen::Cut || !tl || tl->keyLaneAmount() < 0.5) return nullptr;
        return tl->keyLane()->graph().get();
    }

    /** R-ANIM-7: the key lane's empty plot — paste the copied keys at the playhead, here, or onto
     *  the front property. */
    void App::openAnimateMenu(Rect at, const std::string &group)
    {
        // R-ANIM-9: what the chosen clip (or, with none, Grade's source) does not animate yet — marked in
        // its default mode (an offset changes nothing on screen, R-ANIM-10), its lane easing in, curve open
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        auto kl = mEdit->timeline()->keyLane();
        std::vector<keys::Prop> all;
        for (const auto &c : m.clips)
            if (c.id == m.selectedClip && !c.audio && !c.nested) all = keys::clipProps(m, c);
        if (all.empty() && m.selectedRack >= 0 && m.selectedRack < (int)m.rack.size()) all = keys::sourceProps(m, m.rack[(size_t)m.selectedRack].rackObj);
        std::vector<std::string> groups;
        std::map<std::string, std::vector<std::pair<std::string, std::string>>> props;   // group → (label, address)
        for (const auto &p : all)
        {
            if (keys::animOf(m, p.node, p.key)) continue;
            if (!props.count(p.group)) groups.push_back(p.group);
            props[p.group].emplace_back(p.label, p.address);
        }
        auto animate = [this, kl](const std::string &address) {
            dispatch(keys::mark(address));
            kl->select(address);
        };
        std::vector<cosmo_v2::ContextMenu::Item> items;
        if (!group.empty())
            for (const auto &p : props[group]) items.push_back({p.first, [animate, a = p.second] { animate(a); }});
        else
            for (const auto &g : groups)
            {
                if (g == "Clip")   // the clip's own: listed at once
                    for (const auto &p : props[g]) items.push_back({p.first, [animate, a = p.second] { animate(a); }});
                else               // a panel or an effect: its properties as a second step, in the same place
                    items.push_back({g + "  \xE2\x80\xBA", [this, at, g] { openAnimateMenu(at, g); }});
            }
        if (items.empty()) items.push_back({all.empty() ? "Choose a clip or a source first" : "Everything here is animated", [] {}, "", false});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y + at.h);
        noteActivity();
    }

    void App::openKeyRowContext(const std::string &address, Point at)
    {
        auto kl = mEdit->timeline()->keyLane();
        std::vector<cosmo_v2::ContextMenu::Item> items;
        if (kl->selected() == address) items.push_back({"Hide Curve", [kl] { kl->closeCurve(); }});
        else items.push_back({"Show Curve", [kl, address] { kl->select(address); }});
        const int i = kl->rowOf(address);
        if (i >= 0) appendModeItems(items, address, kl->row(i).mode, kl->row(i).prop.fixedOnly);
        // the inverse of marking: the curve goes, the value it has now stays (key clear)
        items.push_back({"Remove Animation", [this, address] { dispatch("key clear " + cmd::quote(address)); }});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    void App::appendModeItems(std::vector<cosmo_v2::ContextMenu::Item> &items, const std::string &address, const std::string &mode, bool fixedOnly)
    {
        // R-ANIM-10: the mode, the current one bulleted; switching keeps the picture (`key mode`)
        // (a bullet, not a tick: the embedded Roboto has no U+2713)
        if (fixedOnly) { items.push_back({"\xE2\x80\xA2 Fixed (a shape or a clip's own)", [] {}}); return; }
        const char *tick = "\xE2\x80\xA2 ", *none = "   ";
        items.push_back({std::string(mode == "offset" ? tick : none) + "Offset \xE2\x80\x94 rides on Grade's value",
                         [this, address, mode] { if (mode != "offset") dispatch("key mode " + cmd::quote(address) + " offset"); }});
        items.push_back({std::string(mode == "fixed" ? tick : none) + "Fixed \xE2\x80\x94 the keys are the value",
                         [this, address, mode] { if (mode != "fixed") dispatch("key mode " + cmd::quote(address) + " fixed"); }});
    }

    void App::openMarkMenu(const std::string &address, Point at)
    {
        // R-ANIM-9: Grade's mark on a marked parameter — its mode, or unmark it
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        std::string mode = "offset";
        for (const auto &a : m.anims)
            if (a.address == address) mode = a.mode;
        std::vector<cosmo_v2::ContextMenu::Item> items;
        appendModeItems(items, address, mode, false);
        items.push_back({"Remove Animation", [this, address] { dispatch("key clear " + cmd::quote(address)); }});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    void App::openKeyPlotContext(double t, Point at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        if (m.keyClipboardCount <= 0) return;
        auto tl = mEdit->timeline();
        const double now = tl->keyLane()->now();   // -1: the playhead is not over a clip of the front lane's object
        std::vector<cosmo_v2::ContextMenu::Item> items;
        if (now >= 0) items.push_back({"Paste Keys at Playhead", [this, now] { dispatch("key paste --at " + cmd::num(now)); }, "Ctrl+V"});
        items.push_back({"Paste Keys Here", [this, t] { dispatch("key paste --at " + cmd::num(t)); }});
        const std::string front = tl->keyLane()->selected();
        if (m.keyClipboardCurves == 1 && !front.empty() && now >= 0)
            items.push_back({"Paste onto " + front, [this, front, now] { dispatch("key paste --to " + cmd::quote(front) + " --at " + cmd::num(now)); }});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    // ── the Cut tab, like an editor (R-UI-14) ──

    namespace
    {
        double clipLen(const interstellar::ClipModel &c) { return c.duration > 0 ? c.duration : (c.out - c.in) / std::max(1e-6, c.speed); }
    }

    /** A source dropped from the bin: `clip add` there — the rest of the source, the service's
     *  default. With no video track to land on, one is made first (two lines, two undo steps). */
    void App::dropSource(const std::string &src, const std::string &track, double at)
    {
        const auto &m0 = mHooks.model ? mHooks.model() : emptyModel();
        const double fps = m0.fps > 0 ? m0.fps : 24.0;
        std::string trk = track;
        if (trk.empty())
        {
            std::set<std::string> before;
            for (const auto &tk : m0.tracks) before.insert(tk.id);
            if (!dispatch("track add --kind video")) return;
            const auto &m1 = mHooks.model ? mHooks.model() : emptyModel();
            for (const auto &tk : m1.tracks)
                if (!tk.audio && !before.count(tk.id)) trk = tk.id;
            if (trk.empty()) return;
        }
        dispatch("clip add --track " + cmd::quote(trk) + " --src " + cmd::quote(src) + " --in 0 --at " + cmd::seconds(at, fps));
    }

    /** A fresh marker name: m1, m2 … the first one no marker has. */
    std::string App::freshMarkerName() const
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        std::set<std::string> taken;
        for (const auto &mk : m.markers) taken.insert(mk.name);
        for (int k = 1;; ++k)
        {
            const std::string n = "m" + std::to_string(k);
            if (!taken.count(n)) return n;
        }
    }

    /** Right-click on a clip: every cut operation that applies to it, each a command line. */
    void App::openClipContext(const std::string &id, Point at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        const interstellar::ClipModel *c = nullptr;
        for (const auto &x : m.clips) if (x.id == id) c = &x;
        if (!c) return;
        if (m.selectedClip != id) dispatch("clip select " + cmd::quote(id));
        const double fps = m.fps > 0 ? m.fps : 24.0;
        const std::string q = cmd::quote(id);
        const auto clip = *c;   // the menu outlives this model snapshot
        std::vector<cosmo_v2::ContextMenu::Item> items;
        if (m.playhead > clip.at + 1e-9 && m.playhead < clip.at + clipLen(clip) - 1e-9)
            items.push_back({"Split at Playhead", [this, q, t = m.playhead, fps] { dispatch("clip split " + q + " --at " + cmd::seconds(t, fps)); }, "S"});
        items.push_back({"Copy", [this, q] { dispatch("clip copy " + q); }, "Ctrl+C"});
        items.push_back({"Cut", [this, q] { if (dispatch("clip copy " + q)) dispatch("clip delete " + q); }, "Ctrl+X"});
        if (m.hasClipClipboard) items.push_back({"Paste at Playhead", [this] { dispatch("clip paste"); }, "Ctrl+V"});
        items.push_back({"Delete", [this, q] { dispatch("clip delete " + q); }, "Del"});
        items.push_back({"Ripple Delete", [this, q] { dispatch("clip delete " + q + " --ripple"); }, "Shift+Del"});
        if (clip.song)
        {
            // R-SONG-6: what the song clip plays — a version, a section of the arrangement — and the song itself
            const interstellar::SongModel *g = nullptr;
            for (const auto &x : m.songs) if (x.src == clip.src) g = &x;
            if (g)
            {
                const std::string cur = clip.version.empty() ? "main" : clip.version;
                items.push_back(cosmo_v2::ContextMenu::Item::sep());
                for (const auto &v : g->versions)
                {
                    cosmo_v2::ContextMenu::Item it{std::string(v.name == cur ? kBullet : kNoBullet) + "Version " + clipLabel(v.name, 24),
                                                   [this, q = cmd::quote(clip.id + ".version=" + v.name)] { dispatch("set " + q); }};
                    it.enabled = v.name != cur && v.problem.empty();
                    items.push_back(it);
                }
                items.push_back(cosmo_v2::ContextMenu::Item::sep());
                {
                    cosmo_v2::ContextMenu::Item it{std::string(clip.section.empty() ? kBullet : kNoBullet) + "Whole Song",
                                                   [this, q = cmd::quote(clip.id + ".section=")] { dispatch("set " + q); }};
                    it.enabled = !clip.section.empty();
                    items.push_back(it);
                }
                for (const auto &x : g->sections)
                {
                    cosmo_v2::ContextMenu::Item it{std::string(x.name == clip.section ? kBullet : kNoBullet) + "Section " + clipLabel(x.name, 24),
                                                   [this, q = cmd::quote(clip.id + ".section=" + x.name)] { dispatch("set " + q); }};
                    auto mmss = [](double t) {   // where it is in the song, as a clock reads it
                        const int whole = (int)std::lround(std::max(0.0, t));
                        char b[16];
                        std::snprintf(b, sizeof b, "%d:%02d", whole / 60, whole % 60);
                        return std::string(b);
                    };
                    it.shortcut = mmss(x.from) + "\xE2\x80\x93" + mmss(x.to);
                    it.enabled = x.name != clip.section;
                    items.push_back(it);
                }
                items.push_back(cosmo_v2::ContextMenu::Item::sep());
                {
                    cosmo_v2::ContextMenu::Item it{"Save Song", [this, q = cmd::quote(g->name)] { dispatch("song save " + q); }};
                    it.enabled = g->dirty;
                    items.push_back(it);
                }
                // R-SONG-7: the song as a whole project — here, on the Song page; or in the Solaris app itself
                items.push_back({"Edit Song", [this, id = clip.id] { openSongOfClip(id); }});
                if (onOpenInSolaris) items.push_back({"Open in Solaris", [this, p = g->path] { onOpenInSolaris(p); }});
            }
        }
        if (!clip.audio)
        {
            // a dissolve into the next clip that TOUCHES this one on its track (R-TL-4 holds the outgoing one)
            for (const auto &x : m.clips)
                if (x.track == clip.track && x.id != clip.id && std::fabs(x.at - (clip.at + clipLen(clip))) < 0.5 / fps)
                {
                    items.push_back({"Add Dissolve to Next", [this, q, b = cmd::quote(x.id)] { dispatch("transition add --between " + q + "," + b + " --dur 0.5"); }});
                    break;
                }
            for (double sp : {0.5, 1.0, 2.0})
                if (std::fabs(clip.speed - sp) > 1e-9)
                    items.push_back({"Speed " + std::to_string((int)std::lround(sp * 100)) + "%", [this, q, sp] { dispatch("clip speed " + q + " " + cmd::num(sp)); }});
            if (clip.nested)
                items.push_back({"Open Timeline " + clip.srcName, [this, s = clip.srcName] { dispatch("timeline open " + cmd::quote(s)); }});   // R-EDT-4
            else if (!clip.srcName.empty())
                items.push_back({"Show Source in Grade", [this, s = clip.srcName] { dispatch("rack select " + cmd::quote(s)); mEdit->setTab(EditScreen::Grade); }});
        }
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    /** Right-click on an empty lane: tracks, a paste or a marker at that time. */
    void App::openLaneContext(const std::string &track, double t, Point at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        const double fps = m.fps > 0 ? m.fps : 24.0;
        std::vector<cosmo_v2::ContextMenu::Item> items;
        if (m.hasClipClipboard)
            items.push_back({"Paste Here", [this, track, t, fps] {
                dispatch("clip paste --at " + cmd::seconds(t, fps) + (track.empty() ? std::string() : " --track " + cmd::quote(track)));
            }});
        items.push_back({"Add Marker Here", [this, t, fps] { dispatch("marker add " + freshMarkerName() + " --at " + cmd::seconds(t, fps)); }});
        bool video = false;
        for (const auto &tk : m.tracks) video = video || (tk.id == track && !tk.audio);
        if (video && track != m.targetTrack)
            items.push_back({"Target for Insert / Overwrite", [this, track] { dispatch("edit target " + cmd::quote(track)); }});   // R-EDT-1
        bool placeable = false;
        for (const auto &tl : m.timelines) placeable = placeable || tl.placeable;
        if (video && placeable)
            items.push_back({"Place Timeline Here\xE2\x80\xA6", [this, track, t, at] { openPlaceTimelineMenu(track, t, at); }});   // R-EDT-4
        items.push_back({"Add Video Track", [this] { dispatch("track add --kind video"); }});
        items.push_back({"Add Audio Track", [this] { dispatch("track add --kind audio"); }});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    /** R-CLR-3: a node's menu — add a serial or a parallel node, a parallel node's mix, remove one. */
    void App::openNodeContext(const NodeGraph::Node &n, Point at)
    {
        std::vector<cosmo_v2::ContextMenu::Item> items;
        const std::string b = cmd::quote(n.bind);
        if (n.kind == NodeGraph::Kind::Source || n.kind == NodeGraph::Kind::Group)
            items.push_back({"Add Serial Node After", [this, b] { dispatch("node serial " + b); }});
        if (n.kind == NodeGraph::Kind::Source) items.push_back({"Add Parallel Node", [this, b] { dispatch("node parallel " + b); }});
        if (n.kind == NodeGraph::Kind::Parallel)
            for (int pct : {100, 75, 50, 25})
                if (std::lround(n.mix * 100) != pct)
                    items.push_back({"Mix " + std::to_string(pct) + "%", [this, b, pct] { dispatch("set " + b + ".parallelMix=" + cmd::num(pct / 100.0)); }});
        if (n.kind == NodeGraph::Kind::Parallel) items.push_back({"Remove Parallel Node", [this, b] { dispatch("node remove " + b); }});
        if (n.kind == NodeGraph::Kind::Group) items.push_back({"Remove Serial Node", [this, b] { dispatch("node remove " + b); }});
        if (items.empty()) return;
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    /** R-CLR-4: Grade grabs its source's graded reference frame; Cut, the timeline at the playhead. */
    void App::grabStill()
    {
        const auto b = selectedBind();
        if (mEdit->tab() == EditScreen::Grade && !b.empty()) dispatch("still grab " + cmd::quote(b));
        else dispatch("still grab");
        mEdit->gradeDeck()->showStills(true);   // the gallery comes forward to show what was kept
    }

    /** R-CLR-4/5: a still's menu — apply its grade, wipe the monitor against it, delete it. */
    void App::openStillContext(const std::string &id, Point at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        std::string name = id;
        for (const auto &st : m.stills) if (st.id == id) name = st.name;
        std::vector<cosmo_v2::ContextMenu::Item> items;
        const auto b = selectedBind();
        if (!b.empty()) items.push_back({"Apply Grade to " + b, [this, id, b] { dispatch("still apply " + cmd::quote(id) + " " + cmd::quote(b)); }});
        if (m.wipeRef == id) items.push_back({"Stop Wipe", [this] { dispatch("view wipe off"); }});
        else items.push_back({"Wipe Against " + name, [this, id] { dispatch("view wipe " + cmd::quote(id)); }});
        items.push_back({"Delete Still", [this, id] { dispatch("still delete " + cmd::quote(id)); }});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    /** R-MEDIA-3: every offline source in one list — each found by hand, or all by searching a folder. */
    void App::openRelinkMenu(Point at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        std::vector<cosmo_v2::ContextMenu::Item> items;
        int missing = 0;
        for (const auto &n : m.rack)
        {
            if (n.group || !n.failed) continue;
            const std::string file = std::filesystem::path(n.media).filename().string();
            const std::string name = n.cosmoName.empty() ? n.bindName : n.cosmoName;
            if (!n.offlineWhy.empty())
            {
                items.push_back({name + " \xE2\x80\x94 " + n.offlineWhy, [] {}, "", false});   // nothing to locate: a decoder is missing
                continue;
            }
            ++missing;
            items.push_back({"Locate " + name + " (" + file + ")\xE2\x80\xA6", [this, b = cmd::quote(n.bindName), file] {
                if (onPickMediaToRelink)
                    onPickMediaToRelink(file, [this, b](const std::string &p) { dispatch("media relink " + b + " " + cmd::quote(p)); });
            }});
        }
        if (missing > 0)
            items.push_back({"Search a Folder for " + std::string(missing > 1 ? "All\xE2\x80\xA6" : "It\xE2\x80\xA6"), [this] {
                if (onPickFolder) onPickFolder([this](const std::string &dir) { dispatch("media relink --search " + cmd::quote(dir)); });
            }});
        if (items.empty()) items.push_back({"No media is offline", [] {}, "", false});
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    /** R-EDT-4: the timelines that can go inside this one, as a list in place of the lane menu. */
    void App::openPlaceTimelineMenu(const std::string &track, double t, Point at)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        const double fps = m.fps > 0 ? m.fps : 24.0;
        std::vector<cosmo_v2::ContextMenu::Item> items;
        for (const auto &tl : m.timelines)
            if (tl.placeable)
                items.push_back({std::string(tl.depth * 2, ' ') + tl.name, [this, track, t, fps, name = tl.name] {
                    dispatch("clip add --track " + cmd::quote(track) + " --src " + cmd::quote(name) + " --in 0 --at " + cmd::seconds(t, fps));
                }});
        if (items.empty()) return;
        mEdit->contextMenu()->open(std::move(items), at.x, at.y);
        noteActivity();
    }

    // ── R-SONG-7: the Song page — a hosted song's own window ─────────────────────────────────────

    void App::importSong()
    {
        // R-SONG-6: the whole song on main at the playhead; the clip's own menu then chooses its version and section
        if (!onPickSongToImport) return;
        onPickSongToImport([this](const std::string &p) {
            const auto &mm = mHooks.model ? mHooks.model() : emptyModel();
            dispatch("song import " + cmd::quote(p) + " --at " + cmd::seconds(mm.playhead, mm.fps > 0 ? mm.fps : 24.0));
        });
    }

    void App::openSong(const std::string &song)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        std::string name = song;
        bool hosted = false;
        for (const auto &g : m.songs) hosted = hosted || g.name == name;
        if (!hosted) name = m.songs.empty() ? std::string() : m.songs.front().name;
        auto page = mEdit->songPage();
        if (!name.empty() && name != page->song())
        {
            std::shared_ptr<EmbeddedView> v;
            const auto it = mSongViews.find(name);
            if (it != mSongViews.end()) v = it->second;
            else if (mHooks.songView) mSongViews[name] = v = mHooks.songView(name);   // a null kept too: asked once
            page->show(v, v ? name : std::string());
            page->setNoWindow(!v);
        }
        // Interstellar's transport rests while the song's own plays — one sound at a time
        if (m.playing) dispatch("pause");
        mEdit->setTab(EditScreen::Song);
        noteActivity();
    }

    void App::openSongOfClip(const std::string &clipId)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        for (const auto &c : m.clips)
        {
            if (c.id != clipId || !c.song) continue;
            const std::string stem = std::filesystem::path(c.src).stem().string();
            for (const auto &g : m.songs)
                if (g.src == c.src || std::filesystem::path(g.path).stem().string() == stem)
                {
                    // R-SONG-9: Cut keeps time with the clip the song was opened from
                    if (m.songGrid.clip != clipId) dispatch("song follow " + cmd::quote(clipId));
                    openSong(g.name);
                    return;
                }
            say(cosmo_v2::Toast::Kind::Error, "The song " + stem + " is not hosted \xE2\x80\x94 its file is offline");
            return;
        }
    }

    EmbeddedView *App::songViewUp() const
    {
        if (mScreen != Screen::Edit || mEdit->tab() != EditScreen::Song) return nullptr;
        EmbeddedView *v = mEdit->songPage()->view();
        if (!v) return nullptr;
        // a modal of Interstellar's is over the page: the input is its
        if (mSettings->isOpen() || mEdit->confirm()->isOpen() || mEdit->contextMenu()->isOpen() || mEdit->namePrompt()->isOpen()) return nullptr;
        if (mEdit->topBar()->versions()->isOpen() || mEdit->topBar()->menus()->openIndex() >= 0) return nullptr;
        return v;
    }

    std::string App::cursorName() const
    {
        EmbeddedView *v = songViewUp();
        if (v && (mSongPress || mEdit->songPage()->deviceFrame().contains(mPointerAt))) return v->cursorName();
        return "default";
    }

    void App::requestHome()
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        if (!interstellar::unsaved(m)) { dispatch("project close"); return; }
        askUnsaved("Edits since the last save are lost if you close without saving.",
                   [this] { dispatch("project close"); },
                   [this] { if (dispatch("project save")) dispatch("project close"); });
    }

    bool App::requestQuit()
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        // unsaved edits exist only with a project open — and the dialog is the Edit screen's
        if (!interstellar::unsaved(m) || mScreen != interstellar::Screen::Edit) return true;
        askUnsaved("Edits since the last save are lost if you quit without saving.",
                   [this] { dispatch("project close"); if (onQuit) onQuit(); },
                   // a refused save keeps the window: the refusal is on screen (R-UI-17a)
                   [this] { if (dispatch("project save") && onQuit) onQuit(); });
        return false;
    }

    std::string App::windowTitle() const
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        if (m.screen == interstellar::Screen::Home || (m.projectName.empty() && m.projectPath.empty())) return "Interstellar";
        std::string name = m.projectName;
        if (name.empty())
        {
            name = m.projectPath.substr(m.projectPath.find_last_of('/') + 1);
        }
        return (interstellar::unsaved(m) ? "*" : "") + name + " \xE2\x80\x94 Interstellar";
    }

    bool App::textEditing() const
    {
        Segment *f = Segment::focusedInGroup(0);
        if (!f || !f->hasFocus() || !dynamic_cast<TextBox *>(f)) return false;
        // focused AND actually on screen: every ancestor shown, and its tab page the one up
        for (const Segment *s = f; s; s = s->parent())
        {
            if (s->isFadedOut()) return false;
            if (auto *page = dynamic_cast<const FadePage *>(s); page && !page->shown()) return false;
        }
        return true;
    }

    void App::pointer(int kind, double x, double y, int button, double timeMs, bool alt, bool shift, bool ctrl)
    {
        noteActivity();
        mPointerAt = Point{x, y};
        // R-SONG-7: inside the Song page's frame the pointer is the song's window's — a press that began there stays
        // its until the release, wherever the pointer goes
        if (EmbeddedView *v = songViewUp())
        {
            const Rect f = mEdit->songPage()->deviceFrame();
            const bool inside = f.contains(Point{x, y});
            if (kind == 0 && inside && !mPointerDown) mSongPress = true;
            if (mSongPress || (inside && !mPointerDown && kind != 2))
            {
                v->pointer(kind, x - f.x, y - f.y, button, timeMs, alt, shift, ctrl);
                if (kind == 2) mSongPress = false;
                return;
            }
        }
        else if (kind == 2) mSongPress = false;
        const RawPointer::Kind k = kind == 0 ? RawPointer::Kind::Down : (kind == 2 ? RawPointer::Kind::Up : RawPointer::Kind::Move);
        if (k == RawPointer::Kind::Down) mPointerDown = true;
        RawPointer rp{};
        rp.kind = k;
        const double sc = std::max(0.25, mScaleAnim.value());
        rp.pos = Point{x / sc, y / sc};   // the host speaks pixels; the tree is laid out in logical units
        rp.button = button == 2 ? PointerButton::Right : PointerButton::Left;
        rp.timeMs = timeMs;
        rp.alt = alt; rp.shift = shift; rp.ctrl = ctrl;
        mRecognizer.feed(rp);
        if (k == RawPointer::Kind::Up) mPointerDown = false;
    }

    void App::wheel(double x, double y, double notches, bool ctrl)
    {
        noteActivity();
        if (EmbeddedView *v = songViewUp())   // R-SONG-7
        {
            const Rect f = mEdit->songPage()->deviceFrame();
            if (f.contains(Point{x, y})) { v->wheel(x - f.x, y - f.y, notches, ctrl, false, false); return; }
        }
        RawPointer rp{};
        rp.kind = RawPointer::Kind::Scroll;
        const double sc = std::max(0.25, mScaleAnim.value());
        rp.pos = Point{x / sc, y / sc};
        rp.timeMs = mNowMs;
        rp.ctrl = ctrl;
        rp.scroll = Point{0.0, -notches * shell::wheelNotchPx()};   // + notches = wheel up = toward the start
        mRecognizer.feed(rp);
    }

    bool App::key(const KeyEvent &e)
    {
        noteActivity();
        if (mScreen == Screen::Loading) return true;
        if (mSettings->isOpen()) return true;   // the modal owns the keyboard (its chips are pointer-only, as in cosmo)
        if (mScreen == Screen::Home)
        {
            // the family's accelerators work before a project is open too (R-UI-7 amended)
            if (e.type == KeyEvent::Type::Down && e.ctrl && (e.keyCode == 'N' || e.keyCode == 'O' || e.keyCode == kKeyComma))
            {
                if (e.keyCode == 'N') { if (onPickProjectToCreate) onPickProjectToCreate(); }
                else if (e.keyCode == 'O') { if (onPickProjectToOpen) onPickProjectToOpen(); }
                else openSettings();
                return true;
            }
            mHome->dispatchKey(e);
            return true;   // the launcher owns the keyboard
        }
        // Edit: a modal owns the keyboard while it is up
        if (mEdit->confirm()->isOpen()) return mEdit->confirm()->handleKey(e) || true;
        if (mEdit->contextMenu()->isOpen())   // the menu owns the keyboard: its rows (R-FAMILY-1), or its rename field
        {
            if (!mEdit->contextMenu()->menuKey(e)) mEdit->contextMenu()->dispatchKey(e);
            return true;
        }
        if (mEdit->namePrompt()->isOpen()) return mEdit->namePrompt()->handleKey(e);
        // R-SONG-7: on the Song page the keys are the song's window's first (its transport, its keymap, its Ctrl+S)
        if (EmbeddedView *v = songViewUp())
            if (v->key(e)) return true;
        auto versions = mEdit->topBar()->versions();
        if (versions->isOpen())
        {
            if (e.type == KeyEvent::Type::Down && e.keyCode == kKeyEsc) versions->close();
            return true;
        }
        // an open dropdown of the menu bar owns the keyboard: arrows, Home / End, Enter, Escape (R-FAMILY-1)
        if (auto ms = mEdit->topBar()->menus(); ms->openIndex() >= 0)
        {
            ms->menuKey(e);
            return true;
        }
        if (textEditing()) return mEdit->dispatchKey(e);
        if (e.type == KeyEvent::Type::Up && (e.keyCode == 'K' || e.keyCode == 'k')) { mKDown = false; return true; }   // R-EDT-2
        if (e.type != KeyEvent::Type::Down) return false;
        if (e.ctrl && editKey(e)) return true;

        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        const double fps = m.fps > 0 ? m.fps : 24.0;
        // R-EDT-5: Alt+1…9 switches the multicam clip under the playhead to that angle, from here
        if (e.alt && e.keyCode >= '1' && e.keyCode <= '9' && mEdit->tab() == EditScreen::Cut && !m.multicamClip.empty())
        {
            if (e.keyCode - '0' <= (int)m.multicamAngles.size()) dispatch("multicam angle " + std::to_string(e.keyCode - '0'));
            return true;
        }
        switch (e.keyCode)
        {
        case kKeySpace: dispatch(m.playing ? "pause" : "play"); return true;
        case kKeyLeft:
        case kKeyRight:
        {
            const double d = (e.keyCode == kKeyLeft ? -1.0 : 1.0) / fps;
            // the source viewer's own playhead while it shows a source (R-EDT-1)
            if (mEdit->tab() == EditScreen::Cut && !m.sourceView.empty()) dispatch("source playhead " + cmd::seconds(std::max(0.0, m.sourcePlayhead + d), fps));
            else dispatch("playhead " + cmd::seconds(m.playhead + d, fps));
            return true;
        }
        // R-EDT-2: J/K/L — K held, J and L step a frame
        case 'J': case 'L':
        {
            const bool fwd = e.keyCode == 'L';
            if (mKDown) dispatch("playhead " + cmd::seconds(std::max(0.0, m.playhead + (fwd ? 1.0 : -1.0) / fps), fps));
            else dispatch(fwd ? "shuttle forward" : "shuttle back");
            return true;
        }
        case 'K':
            mKDown = true;
            if (m.playing) dispatch("shuttle stop");
            return true;
        // R-EDT-1: marks (the source's while the viewer shows one), Insert and Overwrite
        case 'I': case 'O':
        {
            if (mEdit->tab() == EditScreen::Grade) return false;   // Grade has no playhead: the menu rows are disabled, so are their keys
            const bool src = mEdit->tab() == EditScreen::Cut && !m.sourceView.empty();
            dispatch(std::string("mark ") + (e.keyCode == 'I' ? "in" : "out") + (src ? " --source" : ""));
            return true;
        }
        case kKeyComma:
        case kKeyPeriod:
            if (mEdit->tab() == EditScreen::Grade) return false;
            dispatch(e.keyCode == kKeyComma ? "edit insert" : "edit overwrite");
            return true;
        case kKeyEsc:
            if (mEdit->tab() == EditScreen::Cut && !m.sourceView.empty()) { dispatch("source view none"); return true; }
            return false;
        case kKeyDelete:
        case kKeyBackspace:
            // Shift: RIPPLE — the gap closes (R-UI-14)
            if (mEdit->tab() == EditScreen::Cut && !m.selectedClip.empty())
            {
                dispatch("clip delete " + cmd::quote(m.selectedClip) + (e.shift ? " --ripple" : ""));
                return true;
            }
            return false;
        case 'H':
            // R-CLR-1: Shift+H — the matte, in Grade (a colourist's highlight key)
            if (e.shift && mEdit->tab() == EditScreen::Grade) { dispatch(std::string("view matte ") + (m.matteView ? "off" : "on")); return true; }
            return false;
        case 'M':
            if (mEdit->tab() == EditScreen::Cut && m.duration > 0.0)
            {
                dispatch("marker add " + freshMarkerName() + " --at " + cmd::seconds(m.playhead, fps));
                return true;
            }
            return false;
        case 'S':
            if (mEdit->tab() == EditScreen::Cut && !m.selectedClip.empty())
            {
                dispatch("clip split " + cmd::quote(m.selectedClip) + " --at " + cmd::seconds(m.playhead, fps));
                return true;
            }
            return false;
        case '1': case '2': case '3':
            mEdit->setTab(e.keyCode - '1');
            return true;
        case '4':
            openSong(mEdit->songPage()->song());   // R-SONG-7
            return true;
        default:
            return false;
        }
    }

    /** Cosmo's accelerators: Ctrl+Z / Ctrl+Shift+Z (Ctrl+Y) / Ctrl+S / Ctrl+Shift+S / Ctrl+O / Ctrl+N / Ctrl+, and
     *  Ctrl+C / Ctrl+V for a grade on the Grade tab (cosmo's Copy Settings / Paste to Selected). */
    bool App::editKey(const KeyEvent &e)
    {
        switch (e.keyCode)
        {
        case 'Z': dispatch(e.shift ? "redo" : "undo"); return true;
        case 'Y': dispatch("redo"); return true;
        case 'S':
            if (e.shift) { if (onPickSaveAs) onPickSaveAs(); }
            else dispatch("project save");
            return true;
        case 'O': if (onPickProjectToOpen) onPickProjectToOpen(); return true;
        case 'N': requestNewProject(); return true;     // R-UI-7 (amended): behind the unsaved-edits dialog
        case kKeyComma: openSettings(); return true;    // Ctrl+, — File > Settings…
        case 'G':
            if (e.alt) { grabStill(); return true; }            // R-CLR-4: Ctrl+Alt+G, Resolve's grab
            dispatch("rack group new");
            return true;                                        // Group Selection
        case 'D':
        {
            // Duplicate as Variant (R-RACK-5): the Grade target, when it is a source
            const auto &m = mHooks.model ? mHooks.model() : emptyModel();
            if (m.selectedRack < 0 || m.selectedRack >= (int)m.rack.size()) return false;
            const auto &n = m.rack[(size_t)m.selectedRack];
            if (n.group || n.failed || n.bindName.empty()) return false;
            dispatch("rack duplicate " + cmd::quote(n.bindName));
            return true;
        }
        case 'C':
        case 'V':
        case 'X':
        {
            if (mEdit->tab() == EditScreen::Cut)
            {
                // keys first, when the key lane holds a selection or the clipboard holds keys (R-ANIM-7)
                const auto &m = mHooks.model ? mHooks.model() : emptyModel();
                if (KeyGraph *g = keyGraphShown())
                {
                    if (e.keyCode == 'C' && g->selectionCount() > 0) { dispatch("key copy --keys " + cmd::quote(g->selectionList())); return true; }
                    // at the playhead on the front lane's clock — only over a clip of its object
                    if (const double now = mEdit->timeline()->keyLane()->now(); e.keyCode == 'V' && m.keyClipboardCount > 0 && now >= 0)
                    {
                        dispatch("key paste --at " + cmd::num(now));
                        return true;
                    }
                }
                // a CLIP on the Cut tab (R-TL-6): copy / cut / paste at the playhead
                if (e.keyCode == 'V') { if (!m.hasClipClipboard) return false; dispatch("clip paste"); return true; }
                if (m.selectedClip.empty()) return false;
                const std::string q = cmd::quote(m.selectedClip);
                if (dispatch("clip copy " + q) && e.keyCode == 'X') dispatch("clip delete " + q);
                return true;
            }
            if (e.keyCode == 'X' || mEdit->tab() != EditScreen::Grade) return false;
            const auto b = selectedBind();
            if (b.empty()) return false;
            dispatch(std::string(e.keyCode == 'C' ? "grade copy " : "grade paste ") + cmd::quote(b));
            return true;
        }
        default: return false;
        }
    }

    void App::bindIfStale(double nowMs)
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        // R-EDT-5: in Cut, the multicam clip under the playhead offers its angles on the monitor — every
        // frame, since a tab switch changes it without a new model
        mEdit->monitor()->setAngles(m.multicamAngles, m.multicamAngle,
                                    mEdit->tab() == EditScreen::Cut && m.sourceView.empty() && !m.multicamClip.empty());
        mEdit->monitor()->setWipe(!m.wipeRef.empty(), m.wipeVertical, m.wipeAt, m.wipeLabel);   // R-CLR-5
        {
            // R-DLV-1: the caption under the playhead, while the monitor shows the timeline
            std::string sub;
            if (m.captionsShown && m.sourceView.empty() && !m.matteView)
                for (const auto &k : m.captions)
                    if (m.playhead >= k.at - 1e-6 && m.playhead < k.at + k.dur - 1e-6) sub += (sub.empty() ? "" : "\n") + k.text;
            mEdit->monitor()->setSubtitle(sub);
        }
        refreshEditMenu(m);   // every frame: which rows are live follows the TAB too, which is not a revision
        if (mBound && m.revision == mSeenRevision)
        {
            if (m.screen == Screen::Edit) fetchFrame(m, false);   // the monitor may have resized
            return;
        }
        mBound = true;
        mSeenRevision = m.revision;
        noteActivity();
        // The screen scale follows the service's setting — whoever changed it (cosmo's R-SCALE:
        // `settings set uiScale=125` from a script resizes the window the same as the chip).
        if (m.settings.uiScale > 0 && (m.settings.uiScale != mUiScale || !mScaleBound))
        {
            setUiScale(m.settings.uiScale, mScaleBound);   // first placement sets; later ones ease
            mScaleBound = true;
        }
        refreshFileMenu(m);
        refreshPresetMenu(m);
        refreshColourMenu(m);
        refreshViewMenu(m);
        // R-DLV-6: an autosave newer than the file — the session before ended without saving; asked once
        if (m.screen == interstellar::Screen::Edit && m.recoveryAvailable)
        {
            const std::string key = m.projectPath + "|" + std::to_string(m.recoveryTime);
            if (key != mRecoveryAsked)
            {
                mRecoveryAsked = key;
                // Cosmo's dialog draws one line: the message is short on purpose (design rule R5)
                mEdit->confirm()->show("Recover unsaved changes?", "An autosave is newer than this project's file.",
                                       {{"Discard", true, false, [this] { dispatch("project recover --discard"); }},
                                        {"Recover", false, true, [this] { dispatch("project recover"); }}});
            }
        }
        // Home's recents are unknown until the service has published once (revision 0):
        // that is the loading state, drawn as skeleton cards.
        mHome->setLoading(m.revision == 0);
        mHome->bind(m);
        if (m.screen != Screen::Home && !m.projectName.empty()) mLoading->setProjectName(m.projectName);
        // R-EDT-1: in Cut, a source in the viewer takes the transport
        mEdit->transport()->setSourceMode(mEdit->tab() == EditScreen::Cut && !m.sourceView.empty());
        mEdit->bind(m, mPointerDown, nowMs);
        if (m.screen == Screen::Edit) fetchFrame(m, false);
    }

    void App::fetchFrame(const interstellar::AppModel &m, bool force)
    {
        auto mon = mEdit->monitor();
        const int edge = mon->wantedProxyEdge();
        mon->setProxyEdge(edge);
        // Grade has no transport and no playhead (R-UI-3, amended): the monitor shows the Grade
        // target ALONE, graded, at its reference frame — or at the ref-frame slider's time while it
        // is dragged (R-RACK-3). A group or no target falls through to the timeline at the playhead.
        if (mEdit->tab() == EditScreen::Grade && mHooks.renderSource && m.selectedRack >= 0 && m.selectedRack < (int)m.rack.size())
        {
            const auto &n = m.rack[(size_t)m.selectedRack];
            if (!n.group && !n.failed && !n.bindName.empty())
            {
                fetchSource(m, n, edge, force);
                return;
            }
        }
        if (mEdit->tab() == EditScreen::Cut && !m.sourceView.empty() && mHooks.renderSource)
        {
            fetchViewer(m, edge, force);
            return;
        }
        mFetchedBind.clear();
        mon->setTimecode(cmd::timecode(m.playhead, m.fps));
        std::string cap;
        for (const auto &tl : m.timelines) if (tl.id == m.currentTimeline) cap = tl.name.empty() ? tl.id : tl.name;
        if (m.width > 0 && m.height > 0) cap += (cap.empty() ? "" : "  \xC2\xB7  ") + std::to_string(m.width) + "\xC3\x97" + std::to_string(m.height);
        // playing: the size the read-ahead keeps up at (R-PLAY-2) — the paused frame is sharp again
        if (m.playing && m.playbackEdge > 0)
            cap += "  \xC2\xB7  \xE2\x96\xB6 " + (m.playbackFromCache ? std::string("cached") : std::to_string(m.playbackEdge) + " px");
        if (m.useProxies) cap += "  \xC2\xB7  proxies";   // R-MEDIA-2: said on the picture it changes
        mon->setCaption(cap);

        // is there a picture to show? (a clip under the playhead in the resolved timeline)
        bool clipHere = false;
        for (const auto &c : m.clips)
        {
            if (c.audio) continue;
            const double dur = c.duration > 0 ? c.duration : (c.out - c.in) / std::max(1e-6, c.speed);
            if (m.playhead >= c.at - 1e-9 && m.playhead < c.at + dur) { clipHere = true; break; }
        }
        // Nothing cut here: the service shows the Grade target's reference frame, graded — so
        // choosing a frame or grading before the first cut is visible. Empty only without one.
        if (!clipHere && !m.hasGradeTarget)
        {
            // R-UI-20: which empty it is — no footage at all, nothing chosen to grade, or a gap in the cut
            // …said ONCE, here in the main stage, in the family's shape (R-UI-21d): a sentence, a hint, and for
            // the empty project the one filled button
            if (m.rack.empty()) mon->setEmptyState("No footage yet.", "Add video or stills to grade and cut them.", "Add footage\xE2\x80\xA6");
            else if (mEdit->tab() == EditScreen::Grade) mon->setEmptyState("Nothing selected.", "Pick a source in the rack to grade it.");
            else mon->setEmptyState("No clip at the playhead.");
            mon->setState(Monitor::State::Empty);
            return;
        }

        const bool changed = force || m.frameSeq != mFetchedSeq || edge != mFetchedEdge || m.currentTimeline != mFetchedTimeline ||
                             std::fabs(m.playhead - mFetchedAt) > 1e-9 || m.revision != mFetchedRevision || mFetchedSource;
        if (!changed) return;
        const bool samePlace = std::fabs(m.playhead - mFetchedAt) <= 1e-9;
        const bool scrubbing = mEdit->transport()->scrubbing() || mEdit->timeline()->dragging();
        mFetchedSeq = m.frameSeq;
        mFetchedEdge = edge;
        mFetchedAt = m.playhead;
        mFetchedTimeline = m.currentTimeline;
        mFetchedRevision = m.revision;
        mFetchedSource = false;
        if (!mHooks.renderFrame || !mHooks.renderFrame(m.playhead, edge, mFrame) || mFrame.empty())
        {
            mon->setState(Monitor::State::Loading);   // a clip is there; its pixels are not (yet)
            return;
        }
        // a new picture at the SAME time is a content change (a grade, a version) and dissolves;
        // a new time is the video moving, which is its own animation (gotcha 10)
        mon->setFrame(mFrame, samePlace && !m.playing && !scrubbing);
        mon->setState(Monitor::State::Frame);
        showScopes(mFrame);
    }

    /** The Grade monitor: one source, graded, at its reference frame or the slider's preview. */
    void App::fetchSource(const interstellar::AppModel &m, const interstellar::RackNodeModel &n, int edge, bool force)
    {
        auto mon = mEdit->monitor();
        const bool previewing = mPreviewAt >= 0.0 && mPreviewBind == n.bindName;
        const double at = previewing ? mPreviewAt : n.frame;
        const double fps = n.mediaFps > 0 ? n.mediaFps : m.fps;
        mon->setTimecode(cmd::timecode(at, fps));
        std::string cap = n.bindName;
        if (n.video) cap += std::string("  \xC2\xB7  ") + (previewing ? "seek " : "ref ") + cmd::timecode(at, fps);
        if (m.sourceWidth > 0 && m.sourceHeight > 0)
            cap += "  \xC2\xB7  " + std::to_string(m.sourceWidth) + "\xC3\x97" + std::to_string(m.sourceHeight);
        if (m.useProxies && !n.proxy.empty()) cap += "  \xC2\xB7  proxy";   // R-MEDIA-2: this picture is its proxy
        if (m.matteView) cap += "  \xC2\xB7  matte";                         // R-CLR-1: the key, not the picture
        for (const auto &t : m.trackJobs)                                       // R-CLR-2: a track's progress, on the picture it moves
            if ((t.state == "queued" || t.state == "running") && t.total > 0)
                cap += "  \xC2\xB7  tracking " + std::to_string((int)(100 * t.done / t.total)) + "%";
        mon->setCaption(cap);

        const bool changed = force || !mFetchedSource || m.frameSeq != mFetchedSeq || edge != mFetchedEdge ||
                             n.bindName != mFetchedBind || std::fabs(at - mFetchedAt) > 1e-9 || m.revision != mFetchedRevision;
        if (!changed) return;
        const bool samePlace = n.bindName == mFetchedBind && std::fabs(at - mFetchedAt) <= 1e-9;
        mFetchedSource = true;
        mFetchedSeq = m.frameSeq;
        mFetchedEdge = edge;
        mFetchedAt = at;
        mFetchedBind = n.bindName;
        mFetchedRevision = m.revision;
        // previewing asks for the time itself; at rest, t < 0 = "its reference frame" (the service's
        // own value, so a commit and the model never race)
        if (!mHooks.renderSource(n.bindName, previewing ? at : -1.0, edge, mFrame) || mFrame.empty())
        {
            if (!samePlace || mon->state() != Monitor::State::Frame) mon->setState(Monitor::State::Loading);
            return;
        }
        // a grade change on the same frame dissolves; a seek is the picture moving (gotcha 10)
        mon->setFrame(mFrame, samePlace && !previewing);
        mon->setState(Monitor::State::Frame);
        showScopes(mFrame);
    }

    /** R-EDT-1: the SOURCE viewer — the viewed source, graded, at the viewer's playhead. */
    void App::fetchViewer(const interstellar::AppModel &m, int edge, bool force)
    {
        auto mon = mEdit->monitor();
        double fps = m.fps;
        for (const auto &r : m.rack) if (r.bindName == m.sourceView && r.mediaFps > 0) fps = r.mediaFps;
        const double at = m.sourcePlayhead;
        mon->setTimecode(cmd::timecode(at, fps));
        std::string cap = "SOURCE  \xC2\xB7  " + m.sourceView;
        if (m.sourceIn >= 0 || m.sourceOut >= 0)
            cap += "  \xC2\xB7  " + (m.sourceIn >= 0 ? cmd::timecode(m.sourceIn, fps) : std::string("\xE2\x80\x94")) + " \xE2\x80\x93 " +
                   (m.sourceOut >= 0 ? cmd::timecode(m.sourceOut, fps) : std::string("\xE2\x80\x94"));
        for (const auto &r : m.rack)
            if (m.useProxies && r.bindName == m.sourceView && !r.proxy.empty()) cap += "  \xC2\xB7  proxy";   // R-MEDIA-2
        mon->setCaption(cap);
        const bool changed = force || !mFetchedSource || m.frameSeq != mFetchedSeq || edge != mFetchedEdge || m.sourceView != mFetchedBind ||
                             std::fabs(at - mFetchedAt) > 1e-9 || m.revision != mFetchedRevision;
        if (!changed) return;
        const bool samePlace = m.sourceView == mFetchedBind && std::fabs(at - mFetchedAt) <= 1e-9;
        mFetchedSource = true;
        mFetchedSeq = m.frameSeq;
        mFetchedEdge = edge;
        mFetchedAt = at;
        mFetchedBind = m.sourceView;
        mFetchedRevision = m.revision;
        if (!mHooks.renderSource(m.sourceView, at, edge, mFrame) || mFrame.empty())
        {
            if (!samePlace || mon->state() != Monitor::State::Frame) mon->setState(Monitor::State::Loading);
            return;
        }
        mon->setFrame(mFrame, samePlace);
        mon->setState(Monitor::State::Frame);
        showScopes(mFrame);
    }

    /** The SCOPES of the frame the monitor shows (R-UI-15), and the monitor's clip overlay when on. */
    void App::showScopes(const interstellar::Raster &frame)
    {
        auto gi = mEdit->gradeInspector();
        gi->setScopes(scopesOf(frame));
        if (gi->scopes()->clipWarning()) mEdit->monitor()->setClipMask(clipMaskOf(frame));
    }

    bool App::needsRedraw(double nowMs) const
    {
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        if (m.revision != mPaintedRevision || m.frameSeq != mPaintedFrameSeq) return true;
        if (m.playing || m.screen == Screen::Loading) return true;
        if (mHome->opacity.isAnimating() || mLoading->opacity.isAnimating() || mEdit->opacity.isAnimating()) return true;
        for (const auto &r : m.renders) if (r.state == "running") return true;
        if (mToast->isShowing()) return true;                      // its hold ends on the clock, not on input
        for (const auto &n : m.rack) if (n.pending) return true;   // spinner cells turn
        if (mHooks.thumbnailEpoch && mHooks.thumbnailEpoch() != mThumbEpoch) return true;   // a still landed
        if (mScreen == Screen::Edit && mEdit->tab() == EditScreen::Song)   // R-SONG-7: the song's window moves on its own clock
            if (EmbeddedView *v = mEdit->songPage()->view(); v && v->needsRedraw(nowMs)) return true;
        if (mEdit->songPage()->opacity.isAnimating()) return true;
        return nowMs - mLastActivityMs < kActiveWindowMs;
    }

    void App::render(IRenderTarget &target, double nowMs)
    {
        mNowMs = nowMs;
        const auto &m = mHooks.model ? mHooks.model() : emptyModel();
        bindIfStale(nowMs);
        // Stills the host decodes off the UI thread arrive later than they were asked for: when
        // its epoch moves, the views re-ask for what they are missing (D-5, D-6).
        if (mHooks.thumbnailEpoch)
        {
            const unsigned ep = mHooks.thumbnailEpoch();
            if (ep != mThumbEpoch)
            {
                mThumbEpoch = ep;
                mHome->thumbnailsArrived();
                mHome->bind(m);
                mEdit->gradeDeck()->thumbnailsArrived();
                mEdit->gradeDeck()->bind(m);
                noteActivity();
            }
        }

        // screen cross-fade: the model says which screen; the view travels there
        const Screen want = m.screen;
        auto rootOf = [this](Screen s) -> Segment * {
            return s == Screen::Home ? (Segment *)mHome.get() : (s == Screen::Loading ? (Segment *)mLoading.get() : (Segment *)mEdit.get());
        };
        if (!mScreenInit)
        {
            for (Screen s : {Screen::Home, Screen::Loading, Screen::Edit}) rootOf(s)->opacity.set(s == want ? 1.0 : 0.0);
            mScreen = want;
            mScreenInit = true;
        }
        else if (want != mScreen)
        {
            for (Screen s : {Screen::Home, Screen::Loading, Screen::Edit})
                if (s == want || rootOf(s)->opacity.value() > 0.0)
                    rootOf(s)->opacity.animateTo(s == want ? 1.0 : 0.0, motion::kScreenFadeMs, Easing::EaseInOutCubic, nowMs);
            mScreen = want;
            noteActivity();
        }
        mRecognizer.advance(nowMs);
        const bool zooming = mScaleAnim.isAnimating();
        mScaleAnim.update(nowMs);
        if (zooming) { applyLogicalSize(); noteActivity(); }
        // R-SONG-7: the Song page's frame in device pixels follows the drawn scale; opened with no song shown, it shows
        // the first the project hosts
        mEdit->songPage()->setDeviceScale(std::max(0.25, mScaleAnim.value()));
        if (mScreen == Screen::Edit && mEdit->tab() == EditScreen::Song && !mEdit->songPage()->view() && !m.songs.empty() && mHooks.songView)
            openSong(std::string());
        const Transform rt = rootTransform();

        drawRoundedRect(target, Rect{0, 0, mPhysW, mPhysH}, 0.0, Paint::filled(palette::background()));
        target.save();
        target.setTransform(rt);
        // draw order: the outgoing layer under the incoming one; Edit is laid out every frame
        // (cosmo's convention) so geometry follows any animated property mid-tween
        for (Screen s : {Screen::Home, Screen::Loading, Screen::Edit})
        {
            Segment *r = rootOf(s);
            const bool wanted = s == mScreen;
            if (!wanted && r->opacity.value() <= 0.0 && !r->opacity.isAnimating()) continue;
            if (s == Screen::Home) mHome->layout();
            if (s == Screen::Edit) mEdit->layout();
            r->advance(nowMs);
        }
        for (Screen s : {Screen::Home, Screen::Loading, Screen::Edit})
        {
            Segment *r = rootOf(s);
            if (r->opacity.value() <= Segment::kOpacityEpsilon) continue;
            r->render(target, rt);
            r->renderOverlay(target, rt);
        }
        // The toast: top-centre under the top bar, over whichever screen is showing (R-UI-21a) — the
        // band is the whole window, so it is centred on the window, not on a column.
        mToast->x.set(0.0);
        mToast->y.set(shell::topBarH() + 9.75);
        mToast->width.set(mW);
        mToast->advance(nowMs);
        mToast->renderOverlay(target, rt);
        // Settings floats over whichever screen opened it; advanced unconditionally so its close
        // can finish (design rule §1) — it draws nothing when shut.
        mSettings->advance(nowMs);
        mSettings->renderOverlay(target, rt);
        target.restore();
        mPaintedRevision = m.revision;
        mPaintedFrameSeq = m.frameSeq;
    }
}
}
