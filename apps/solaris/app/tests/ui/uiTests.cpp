// solaris_ui tests — the assembled App over the REAL service: clicks at the geometry the widgets
// publish, asserting the command lines that went out and the model that came back, and that every
// transition is a tween — a LIVE value caught between its ends, never only the end (design rule §1).
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "pulsar/face/PulsarLab.h"
#include "../Rig.h"
#include "../../KeyInput.h"
#include "KeyCombo.h"
#include "../../widgets/AnalogFace.h"
#include "../../widgets/AutomationPanel.h"
#include "../../widgets/SettingsSheet.h"
#include "../../widgets/DevicePanel.h"
#include "drumfactory/face/DrumFactoryEditor.h"
#include "trueposition/face/TruePositionEditor.h"
#include "prism/face/PrismEditor.h"
#include "entangle/face/EntangleEditor.h"
#include "venturi/face/VenturiEditor.h"
#include "aether/face/AetherEditor.h"
#include "grand/face/GrandEditor.h"
#include "pulsar/face/PulsarDeck.h"
#include "../../widgets/LoudnessPanel.h"
#include "../../widgets/MacroPanel.h"
#include "../../widgets/KnobPanel.h"
#include "../../widgets/ParamMenu.h"
#include "../../widgets/VideoPanel.h"
#include "../../widgets/ParamMenu.h"
#include "../../widgets/PianoRoll.h"
#include "../../../../cosmo/widgets/SliderRow.h"
#include "WordsScan.h"
#include "Strings.h"
#include <set>
#include <sstream>
using arstro::solaris_ui::Timeline;
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <string>
#include <thread>

namespace
{
    int passed = 0;
    void pass(const char *n)
    {
        std::printf("[PASS] %s\n", n);
        ++passed;
    }
    bool contains(const std::string &s, const std::string &p) { return s.find(p) != std::string::npos; }
    /** A song-bar menu's row by its label (R-FAM-1: a separator is a row too, so a position is not a name), or -1. */
    int rowOf(arstro::cosmo_v2::MenuStrip &ms, int menu, const std::string &label)
    {
        for (int i = 0; i < (int)ms.menu(menu).items.size(); ++i)
            if (ms.menu(menu).items[(size_t)i].label == label) return i;
        return -1;
    }
    bool sentLine(const sltest::Rig &r, const std::string &line)
    {
        for (const auto &l : r.sent)
            if (l == line) return true;
        return false;
    }
    const arstro::solaris::ClipModel *clipModel(const sltest::Rig &r, const std::string &id)
    {
        for (const auto &c : r.svc->model().clips)
            if (c.id == id) return &c;
        return nullptr;
    }
    // R-AUTO-14: an automation's first clip, and its track's row (the lanes in their order — no folded group here)
    std::string autoClipOf(const sltest::Rig &r, const std::string &au)
    {
        for (const auto &c : r.svc->model().clips)
            if (c.automation == au) return c.id;
        return std::string();
    }
    int autoTrackRow(const sltest::Rig &r, const std::string &au)
    {
        std::vector<arstro::solaris::LaneModel> ls = r.svc->model().lanes;
        std::stable_sort(ls.begin(), ls.end(), [](const auto &a, const auto &b) { return a.order < b.order; });
        for (size_t i = 0; i < ls.size(); ++i)
            if (ls[i].automation == au) return (int)i;
        return -1;
    }
}

static void test_new_song_cross_fades_from_home()
{
    sltest::Rig r("ui-new", 1280, 800);
    r.settle();
    bool asked = false;
    r.app->onPickSongToCreate = [&] { asked = true; r.app->newSongPicked(r.song("First")); };
    r.click(r.app->home().actionRect(0));
    r.frame();
    assert(asked && sentLine(r, "project new " + r.song("First") + ".slp")); // a picked name gains .slp when it has none
    // mid-way through the cross-fade both screens are partly visible — a tween, not a cut
    bool between = false;
    for (int i = 0; i < 20; ++i)
    {
        r.frame();
        const double p = r.app->screenOpacity("project");
        if (p > 0.05 && p < 0.95) between = true;
    }
    assert(between);
    r.settle();
    assert(r.app->screen() == "project" && r.app->screenOpacity("project") == 1.0 && r.app->screenOpacity("home") == 0.0);
    pass("New song: the picker's path becomes `project new`, and Home cross-fades to the song (a tween, caught mid-way)");
}

static void test_settings_combos_send_lines_and_ease()
{
    using arstro::solaris_ui::SettingsSheet;
    sltest::Rig r("ui-settings", 1280, 800);
    r.settle();
    r.app->openSettings();
    assert(sentLine(r, "devices list"));
    r.frame();
    r.frame();
    auto &s = r.app->settings();
    const double mid = s.appearAmount();
    assert(mid > 0.0 && mid < 1.0);                                       // the fade, caught
    r.settle();
    assert(s.isOpen() && s.appearAmount() == 1.0 && s.section() == SettingsSheet::kAudio);
    assert(s.optionCount(SettingsSheet::kOutput) == 4 && s.shownValue(SettingsSheet::kOutput) == "System default"); // + three outputs
    // a combo clicked drops its list; a row picked is ONE line, and the label cross-fades to it
    r.click(s.controlRect(SettingsSheet::kOutput));
    r.settle();
    assert(s.comboOpen(SettingsSheet::kOutput) && s.optionLabel(SettingsSheet::kOutput, 3) == "Scarlett 2i2 USB");
    r.click(s.optionRect(SettingsSheet::kOutput, 3));
    assert(sentLine(r, "settings set output=usb_interface") && r.svc->model().settings.output == "usb_interface");
    assert(!s.comboOpen(SettingsSheet::kOutput));
    double first = 0.0;
    for (int k = 0; k < 20 && first == 0.0; ++k) { r.frame(); first = s.labelAmount(SettingsSheet::kOutput); }
    assert(first > 0.0 && first < 1.0);                                   // the label cross-fades, caught
    r.settle();
    assert(s.labelAmount(SettingsSheet::kOutput) == 1.0 && s.shownValue(SettingsSheet::kOutput) == "Scarlett 2i2 USB");
    r.click(s.controlRect(SettingsSheet::kBuffer));
    r.settle();
    r.click(s.optionRect(SettingsSheet::kBuffer, 1));                    // 128 samples
    assert(sentLine(r, "settings set bufferSize=128") && r.svc->model().settings.bufferSize == 128);
    r.settle();
    // R-DEV-9: the driver, a combo on the Audio page — ONE line, the label cross-fading to it
    assert(s.shownValue(SettingsSheet::kDriver) == "PulseAudio" && SettingsSheet::sectionOf(SettingsSheet::kDriver) == SettingsSheet::kAudio);
    // R-SET-7: a page in titled segments — Devices then Engine; a segment's title takes room over its first row; the
    // keyboard's MIDI input sits on the MIDI page
    {
        const auto segs = SettingsSheet::segments(SettingsSheet::kAudio);
        assert(segs.size() == 2 && segs[0] == "Devices" && segs[1] == "Engine");
        assert(SettingsSheet::segmentOf(SettingsSheet::kOutput) == "Devices" && SettingsSheet::segmentOf(SettingsSheet::kDriver) == "Devices");
        assert(SettingsSheet::segmentOf(SettingsSheet::kBuffer) == "Engine" && SettingsSheet::segmentOf(SettingsSheet::kNewBpm).empty());
        assert(SettingsSheet::sectionOf(SettingsSheet::kMidiIn) == SettingsSheet::kMidi && SettingsSheet::segmentOf(SettingsSheet::kMidiIn) == "Keyboard");
        assert(SettingsSheet::segmentOf(SettingsSheet::kCountIn) == "Recording" && SettingsSheet::segmentOf(SettingsSheet::kAutosave) == "Files");
        const double rowStep = s.controlRect(SettingsSheet::kInput).y - s.controlRect(SettingsSheet::kOutput).y;
        assert(std::abs((s.controlRect(SettingsSheet::kDriver).y - s.controlRect(SettingsSheet::kInput).y) - rowStep) < 0.01); // in a segment: a row apart
        assert(s.controlRect(SettingsSheet::kRate).y - s.controlRect(SettingsSheet::kDriver).y > rowStep + 20.0);              // across one: the title between
    }
    s.revealRect(s.controlRect(SettingsSheet::kDriver)); // the page may be shorter than its rows
    r.settle();
    r.click(s.controlRect(SettingsSheet::kDriver));
    r.settle();
    assert(s.comboOpen(SettingsSheet::kDriver));
    r.click(s.optionRect(SettingsSheet::kDriver, 1));
    assert(sentLine(r, "settings set driver=pipewire") && r.svc->model().settings.driver == "pipewire");
    first = 0.0;
    for (int k = 0; k < 20 && first == 0.0; ++k) { r.frame(); first = s.labelAmount(SettingsSheet::kDriver); }
    assert(first > 0.0 && first < 1.0);
    r.settle();
    assert(s.shownValue(SettingsSheet::kDriver) == "PipeWire \xE2\x80\x94 low latency");
    // a setting changed from a shell shows here too, eased: the sheet draws the model
    r.cmd("settings set sampleRate=96000");
    first = 0.0;
    for (int k = 0; k < 20 && first == 0.0; ++k) { r.frame(); first = s.labelAmount(SettingsSheet::kRate); }
    assert(first > 0.0 && first < 1.0);
    r.settle();
    assert(s.shownValue(SettingsSheet::kRate) == "96 kHz");
    r.key(27);                                                            // Escape closes, eased
    r.frame();
    r.frame();
    assert(s.appearAmount() < 1.0 && s.appearAmount() > 0.0);
    r.settle();
    assert(!s.isOpen());
    pass("Settings (R-SET-6): a choice is a combo box — its list drops, a row is a `settings set` line, its label cross-fades, a shell's change shows eased; Escape fades the sheet shut");
}

static void test_settings_in_pages()
{
    // R-SET-5: a rail of sections beside ONE page; a section clicked cross-fades its page in, the highlight slides
    using arstro::solaris_ui::SettingsSheet;
    sltest::Rig r("ui-settings-pages", 1280, 800);
    r.settle();
    r.app->openSettings();
    r.settle();
    auto &s = r.app->settings();
    assert(s.pageAmount(SettingsSheet::kAudio) == 1.0 && s.pageAmount(SettingsSheet::kPlayback) == 0.0);
    const double y0 = s.railHighlightY();
    r.click(s.railRect(SettingsSheet::kPlayback));
    assert(s.section() == SettingsSheet::kPlayback);
    double in = 0.0;
    for (int k = 0; k < 20 && in == 0.0; ++k) { r.frame(); in = s.pageAmount(SettingsSheet::kPlayback); }
    assert(in > 0.0 && in < 1.0 && s.pageAmount(SettingsSheet::kAudio) > 0.0 && s.pageAmount(SettingsSheet::kAudio) < 1.0); // a cross-fade, caught
    assert(s.railHighlightY() > y0 && s.railHighlightY() < s.railRect(SettingsSheet::kPlayback).y);                     // the highlight on its way
    r.settle();
    assert(s.pageAmount(SettingsSheet::kAudio) == 0.0 && s.railHighlightY() == s.railRect(SettingsSheet::kPlayback).y);
    // a hidden page's controls take no click: where Audio's Output combo was, nothing opens
    assert(!s.comboOpen(SettingsSheet::kOutput));
    // an on/off is a toggle: clicked, one line; set from a shell, its knob eases there too
    r.click(s.controlRect(SettingsSheet::kMetronome));
    assert(sentLine(r, "settings set metronome=on") && r.svc->model().settings.metronome);
    r.settle();
    r.cmd("settings set metronome=off");
    double knob = 1.0;
    for (int k = 0; k < 20 && knob == 1.0; ++k) { r.frame(); knob = s.toggleAmount(SettingsSheet::kMetronome); }
    assert(knob > 0.0 && knob < 1.0);
    r.settle();
    assert(s.toggleAmount(SettingsSheet::kMetronome) == 0.0);
    // a value its list lacks is still shown, as an entry of its own
    r.cmd("settings set newBpm=137");
    r.click(s.railRect(SettingsSheet::kNewSongs));
    r.settle();
    assert(s.shownValue(SettingsSheet::kNewBpm) == "137 bpm (set elsewhere)");
    // Escape with a list open closes the list, not the sheet
    r.click(s.controlRect(SettingsSheet::kNewSig));
    r.settle();
    assert(s.comboOpen(SettingsSheet::kNewSig));
    r.key(27);
    r.settle();
    assert(!s.comboOpen(SettingsSheet::kNewSig) && s.isOpen());
    // the sheet opens again on the page it was left on
    r.key(27);
    r.settle();
    r.app->openSettings();
    r.settle();
    assert(s.section() == SettingsSheet::kNewSongs && s.pageAmount(SettingsSheet::kNewSongs) == 1.0);
    pass("Settings in pages (R-SET-5): a rail of sections, one page cross-faded in as the highlight slides; a toggle eases set from a shell; a value its list lacks is shown; Escape closes an open list first");
}

static void test_settings_folders()
{
    sltest::Rig r("ui-folders", 1280, 800);
    r.cmd("folder add /music/Samples");
    r.cmd("folder add /music/Loops");
    r.settle();
    r.app->openSettings();
    r.settle();
    r.click(r.app->settings().railRect(arstro::solaris_ui::SettingsSheet::kFolders)); // its page (R-SET-5)
    r.settle();
    r.app->settings().revealRect(r.app->settings().folderRemoveRect(0)); // the page scrolls (R6): bring it in first
    r.settle();
    r.click(r.app->settings().folderRemoveRect(0));
    assert(sentLine(r, "folder remove /music/Samples") && r.svc->model().settings.folders == std::vector<std::string>{"/music/Loops"});
    r.app->onPickFolder = [](std::function<void(const std::string &)> done) { done("/music/One Shots"); };
    r.settle();
    r.app->settings().revealRect(r.app->settings().addFolderRect()); // the sheet scrolls (R6): bring the button in first
    r.settle();
    r.click(r.app->settings().addFolderRect());
    assert(sentLine(r, "folder add \"/music/One Shots\"") && r.svc->model().settings.folders.size() == 2);
    r.app->onPickFolder = [](std::function<void(const std::string &)> done) { done("/nowhere"); };
    r.settle(); // the list grew: the button moved down a row — aim at where it is NOW
    r.app->settings().revealRect(r.app->settings().addFolderRect());
    r.settle();
    r.click(r.app->settings().addFolderRect());
    r.frame();
    assert(contains(r.app->toastText(), "cannot list /nowhere"));          // a refusal is SAID
    pass("Settings: remove and add sample folders as `folder` lines; a folder that cannot be listed is a toast, not silence");
}

static void test_settings_plugin_folders()
{
    // R-VST-12: the Plugins page — a folder added (the host's picker, ONE line) grows in; "Scan now" shows "Scanning…"
    // whole BEFORE the scan is sent; what it found is said; a folder's × is ONE line and the row shrinks out
    using arstro::solaris_ui::SettingsSheet;
    sltest::Rig r("ui-plugin-folders", 1280, 800);
    r.settle();
    r.app->openSettings();
    r.settle();
    auto &s = r.app->settings();
    r.click(s.railRect(SettingsSheet::kPlugins));
    r.settle();
    assert(s.pluginStatus() == "Plugins found: 0");
    r.app->onPickFolder = [](std::function<void(const std::string &)> done) { done("/music/My VST3"); };
    r.click(s.addPluginFolderRect());
    assert(sentLine(r, "plugins folder add \"/music/My VST3\"") && r.svc->model().settings.pluginFolders == std::vector<std::string>{"/music/My VST3"});
    double grow = 0.0;
    for (int k = 0; k < 20 && grow == 0.0; ++k) { r.frame(); grow = s.pluginFolderAmount("/music/My VST3"); }
    assert(grow > 0.0 && grow < 1.0); // caught growing in, not placed
    r.settle();
    // Scan now: the label cross-fades to "Scanning…", and only once that is drawn whole is the line sent
    r.click(s.scanRect());
    assert(!sentLine(r, "plugins scan"));
    r.frame();
    assert(!sentLine(r, "plugins scan") && s.scanningAmount() > 0.0 && s.scanningAmount() < 1.0);
    for (int k = 0; k < 30 && !sentLine(r, "plugins scan"); ++k) r.frame();
    assert(sentLine(r, "plugins scan") && r.svc->model().plugins.size() == 2);
    r.settle();
    assert(s.pluginStatus() == "Plugins found: 2" && s.scanningAmount() == 0.0);
    // removed: one line, the row shrinks out
    r.click(s.pluginFolderRemoveRect("/music/My VST3"));
    assert(sentLine(r, "plugins folder remove \"/music/My VST3\"") && r.svc->model().settings.pluginFolders.empty());
    double shrink = 1.0;
    for (int k = 0; k < 20 && shrink == 1.0; ++k) { r.frame(); shrink = s.pluginFolderAmount("/music/My VST3"); }
    assert(shrink > 0.0 && shrink < 1.0);
    r.settle();
    assert(s.pluginFolderAmount("/music/My VST3") == 0.0);
    pass("Settings › Plugins (R-VST-12): a folder added grows in, removed shrinks out, each ONE line; Scan now sends `plugins scan` only once \"Scanning…\" is drawn whole; what it found said");
}

static void test_song_bar_and_keys()
{
    sltest::Rig r("ui-bar", 1280, 800, false);                             // no output device: Play is refused
    r.cmd("project new " + r.song("Bar") + ".slp --name Bar");
    r.cmd("strip add --kind instrument --instrument drumfactory");
    r.settle();
    assert(r.svc->model().dirty);
    r.click(r.app->project().bar().hitRect(1));                           // Play: this rig has no output
    r.pump(200.0);
    assert(sentLine(r, "transport play") && contains(r.app->toastText(), "cannot play audio"));
    assert(r.app->toastAmount() > 0.5);
    r.click(r.app->project().bar().hitRect(2));                           // Save
    assert(sentLine(r, "project save") && !r.svc->model().dirty);
    r.key(32);                                                            // Space = play/stop
    assert(r.sent.back() == "transport play");
    r.key('S', true);                                                     // Ctrl+S
    assert(r.sent.back() == "project save");
    // undo / redo from the keyboard are the service's lines (R-EDM-1)
    r.key('Z', true);
    r.key('Y', true);
    assert(sentLine(r, "undo") && sentLine(r, "redo"));
    pass("Song bar: Play, Save, Space and Ctrl+S are command lines; a refused play is a toast with the service's reason");
}

static void test_home_unsaved_confirm_and_recents()
{
    sltest::Rig r("ui-home", 1280, 800);
    r.cmd("project new " + r.song("Keep") + ".slp --name Keep");
    r.cmd("project close");
    r.cmd("project new " + r.song("Draft") + ".slp --name Draft");
    r.cmd("strip add --kind bus");
    r.settle();
    r.click(r.app->project().bar().hitRect(0));                           // Home, unsaved → asked
    r.settle();
    assert(r.app->confirm().isOpen() && r.app->screen() == "project");
    r.app->confirm().activate(1);                                         // Don't save
    r.settle();
    assert(r.app->screen() == "home" && sentLine(r, "project close"));
    assert(r.app->home().cardCount() == 2);
    r.click(r.app->home().cardLive(1), 2);                                // right-click: forget it
    r.settle();
    assert(r.app->home().cardCount() == 1 && sentLine(r, "recents remove " + r.song("Keep") + ".slp"));
    r.click(r.app->home().cardLive(0));                                   // open the other
    r.settle();
    assert(r.app->screen() == "project" && r.svc->model().projectName == "Draft");
    pass("Home: unsaved changes ask first (Don't save closes); a card opens its song, right-click forgets it");
}

using sltest::cx;
using sltest::cy;
using sltest::world;

static void test_browser_tabs_and_sample_drag()
{
    sltest::Rig r("ui-browse", 1280, 800);
    r.cmd("folder add /music/Samples");
    r.cmd("project new " + r.song("Browse") + ".slp --bpm 120");
    r.settle();
    auto &b = r.app->project().browser();
    auto &tl = r.app->project().timeline();
    // the tab highlight SLIDES
    const double x0 = b.tabHighlightX();
    r.click(world(b, b.tabRect(1)));
    r.frame();
    r.frame();
    const double mid = b.tabHighlightX();
    assert(mid > x0 && mid < b.tabRect(1).x);
    r.settle();
    assert(b.tab() == 1 && b.row(1).value == "pulsar" && b.row(1).label == "Pulsar");
    // back to Samples: the folder from Settings, browsed by a click
    r.click(world(b, b.tabRect(0)));
    r.settle();
    assert(b.rowCount() == 3 && b.row(0).kind == "folder" && b.row(1).kind == "search" && b.row(2).kind == "favourites"); // R-PRESET-3 under it
    r.click(world(b, b.rowRect(0)));
    r.settle();
    assert(sentLine(r, "browse /music/Samples"));
    int kick = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).label == "808 kick.wav") kick = i;
    assert(kick > 0);
    // drag it onto the lanes, at beat 4 (no lanes yet: below the last = a new one)
    const artboard::Rect from = world(b, b.rowRect(kick));
    const double toX = world(tl, artboard::Rect{tl.beatToX(4.0), 0, 0, 0}).x + 2.0;
    const double toY = world(tl, artboard::Rect{0, Timeline::kRulerH + 20.0, 0, 0}).y;
    r.drag(cx(from), cy(from), toX, toY, 8, false);
    assert(r.app->project().ghostAmount() > 0.0);                          // the ghost follows the pointer
    r.app->pointer(2, toX, toY, 0, r.now);
    r.settle();
    assert(sentLine(r, "clip add --src \"/music/Samples/808 kick.wav\" --at 4 --lane new"));   // below the last lane (R-BROWSE-3)
    const auto &m = r.svc->model();
    assert(m.clips.size() == 1 && m.clips[0].at == 4.0 && m.strips.size() == 2 && m.lanes.size() == 1); // its own strip, a new lane
    assert(r.app->project().ghostAmount() == 0.0);
    pass("Browser: the tab highlight slides; a sample folder is browsed; a sample dragged to the lanes is `clip add` at the drop beat");
}

static void test_a_lane_is_an_instruments_track()
{
    // R-LANE-3: an instrument's lane is its TRACK — named by it, its instrument under its name; a clip dragged
    // onto another track plays through that one; the lane's menu makes a track (fading in), a plain lane, or copies its id
    sltest::Rig r("ui-tracks", 1280, 800);
    r.cmd("project new " + r.song("Tracks") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                 // ch_2, ln_1, ac_1
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");                 // ch_3, ln_2, ac_2
    r.cmd("lane add Ideas");                                                // ln_3, plain
    r.cmd("set ch_2.name=Bass");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &menu = r.app->menu();
    assert(tl.rowLabel(0) == "Bass" && tl.trackLabel("ln_1") == "Pulsar" && tl.trackAmount("ln_1") == 1.0); // renamed with its strip (D-2)
    assert(tl.trackLabel("ln_2") == "Drum Factory" && tl.trackAmount("ln_3") == 0.0);
    // the bass's clip dragged onto the drums' track: ONE `clip move`, and it plays through the drums now
    const artboard::Rect clip = world(tl, tl.clipRect("ac_1"));
    const artboard::Rect row1 = world(tl, tl.rowRect(1));
    r.drag(clip.x + 12.0, cy(clip), clip.x + 12.0, cy(row1), 6);
    assert(sentLine(r, "clip move ac_1 --lane ln_2"));
    r.frame();
    assert(tl.clipHueAmount("ac_1") < 1.0);                                // its colour eases to the drums' — caught mid-ease
    r.settle();
    const auto *ac1 = &r.svc->model().clips[0];
    for (const auto &c : r.svc->model().clips)
        if (c.id == "ac_1") ac1 = &c;
    assert(ac1->track == "ch_3" && ac1->lane == "ln_2" && tl.clipHueAmount("ac_1") == 1.0);
    // the plain lane's menu: Track of ▸ Bass — and its instrument's line fades in
    const artboard::Rect head = world(tl, artboard::Rect{0, tl.rowRect(2).y, Timeline::kHeaderW, tl.rowRect(2).h});
    r.click(cx(head), cy(head), 2);
    r.settle();
    assert(menu.isOpen() && menu.item(0).label == "Rename\xE2\x80\xA6" && menu.item(1).label.rfind("Track of", 0) == 0 && menu.item(menu.itemCount() - 1).label == "Copy ID"); // R-LANE-9 first
    r.click(menu.itemRect(1));
    r.settle();
    int bass = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Bass") bass = i;
    assert(bass >= 0);
    r.click(menu.itemRect(bass));
    r.frame();
    r.frame();
    assert(sentLine(r, "set ln_3.strip=ch_2") && tl.trackAmount("ln_3") > 0.0 && tl.trackAmount("ln_3") < 1.0);
    r.settle();
    assert(tl.trackAmount("ln_3") == 1.0 && tl.trackLabel("ln_3") == "Pulsar" && tl.rowLabel(2) == "Ideas");
    // …and Plain Lane again: it fades out
    r.click(cx(head), cy(head), 2);
    r.settle();
    int plain = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Plain Lane") plain = i;
    assert(plain >= 0);
    r.click(menu.itemRect(plain));
    r.frame();
    r.frame();
    assert(sentLine(r, "set ln_3.strip=none") && tl.trackAmount("ln_3") > 0.0 && tl.trackAmount("ln_3") < 1.0);
    r.settle();
    assert(tl.trackAmount("ln_3") == 0.0);
    // an instrument dragged from the browser onto a track gets a lane of its own (it cannot play through another's)
    auto &b = r.app->project().browser();
    r.click(world(b, b.tabRect(1)));
    r.settle();
    const artboard::Rect from = world(b, b.rowRect(1));                     // Pulsar
    const double toX = world(tl, artboard::Rect{tl.beatToX(8.0), 0, 0, 0}).x + 2.0;
    r.drag(cx(from), cy(from), toX, cy(world(tl, tl.rowRect(0))), 8);
    r.settle();
    assert(sentLine(r, "clip add --instrument pulsar --at 8 --length 4 --lane new"));
    pass("Tracks: an instrument's lane is named by it and names its instrument; a clip dragged onto another track plays through it (its colour easing); Track of ▸ / Plain Lane fade the line in and out; a browser drop onto a track gets its own lane (R-LANE-3)");
}

static void test_midi_clips_are_made_looped_moved_and_listed()
{
    // R-CLIP-6…8, R-BROWSE-4: a MIDI clip made on its track, looped by its end, moved between tracks; the song's
    // MIDI list dragged in
    sltest::Rig r("ui-midi", 1280, 800);
    r.cmd("project new " + r.song("Midi") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                 // ch_2, ln_1, pt_1, ac_1
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");                 // ch_3, ln_2, pt_2, ac_2
    r.cmd("set ch_2.name=Bass");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &menu = r.app->menu();
    auto &wl = r.app->project().windows();
    const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
    auto clipOf = [&](const std::string &id) {
        const auto &cs = r.svc->model().clips;
        for (size_t i = 0; i < cs.size(); ++i)
            if (cs[i].id == id) return &cs[i];
        return static_cast<decltype(&cs[0])>(nullptr);
    };
    const double step = tl.snapStep();
    // a double-click on the Bass track's empty space: a one-bar MIDI clip there, on the snap step — one line
    const double rowY = cy(world(tl, tl.rowRect(0)));
    r.click(tw.x + tl.beatToX(8.1), rowY);
    r.click(tw.x + tl.beatToX(8.1), rowY);
    r.settle();
    assert(sentLine(r, "clip add --lane ln_1 --at " + Timeline::beatText(std::round(8.1 / step) * step) + " --length 4"));
    assert(clipOf("ac_3") && clipOf("ac_3")->track == "ch_2" && clipOf("ac_3")->lane == "ln_1" && clipOf("ac_3")->pattern == "pt_3");
    // …and its menu offers the same
    r.click(tw.x + tl.beatToX(14.1), rowY, 2);
    r.settle();
    assert(menu.isOpen() && menu.itemCount() == 1 && menu.item(0).label == "New MIDI Clip");
    r.click(tw.x + tl.beatToX(30.0), cy(world(tl, tl.rowRect(1))) + 4.0 * Timeline::kRowH); // a press outside closes it
    r.settle();
    assert(!menu.isOpen());
    // ac_1's right edge dragged: its length is the pointer's while held (nothing said), ONE line on release, staying
    const artboard::Rect c1 = world(tl, tl.clipRect("ac_1"));
    const size_t before = r.sent.size();
    r.drag(c1.right() - 2.0, cy(c1), tw.x + tl.beatToX(9.9), cy(c1), 6, false);
    const double want = std::round(9.9 / step) * step;
    assert(tl.resizing() && tl.clipLengthLive("ac_1") == want && r.sent.size() == before);
    r.app->pointer(2, tw.x + tl.beatToX(9.9), cy(c1), 0, r.now);
    r.frame();
    assert(r.sent.size() == before + 1 && r.sent.back() == "set ac_1.length=" + Timeline::beatText(want));
    assert(tl.clipLengthLive("ac_1") == want);                              // where it was let go
    r.settle();
    assert(clipOf("ac_1")->length == want);                                 // the pattern (4 beats) repeats in it
    // a shell's length EASES (nothing snaps)
    r.cmd("set ac_1.length=6");
    r.frame();
    r.frame();
    assert(tl.clipLengthLive("ac_1") < want && tl.clipLengthLive("ac_1") > 6.0);
    r.settle();
    assert(tl.clipLengthLive("ac_1") == 6.0);
    // ac_3 dragged onto the drums' track: it plays through the drums
    const artboard::Rect c3 = world(tl, tl.clipRect("ac_3"));
    r.drag(c3.x + 10.0, cy(c3), c3.x + 10.0, cy(world(tl, tl.rowRect(1))), 6);
    r.settle();
    assert(sentLine(r, "clip move ac_3 --lane ln_2") && clipOf("ac_3")->track == "ch_3");
    // the Song tab: MIDI first — New MIDI, then each pattern with its length, notes and who plays it
    auto &b = r.app->project().browser();
    r.click(world(b, b.tabRect(2)));
    r.settle();
    assert(b.row(0).kind == "header" && b.row(0).label == "MIDI" && b.row(1).kind == "newmidi");
    int p1 = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).value == "pt_1") p1 = i;
    assert(p1 > 1 && b.row(p1).kind == "pattern" && contains(b.row(p1).note, "1 bar") && contains(b.row(p1).note, "Bass"));
    // New MIDI: one `pattern new`, its row growing in
    r.click(world(b, b.rowRect(1)));
    r.frame();
    r.frame();
    assert(sentLine(r, "pattern new --name \"MIDI 4\""));
    int p4 = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).value == "pt_4") p4 = i;
    assert(p4 > 0 && b.rowAlpha(p4) > 0.0 && b.rowAlpha(p4) < 1.0 && contains(b.row(p4).note, "unplayed"));
    r.settle();
    // dragged onto the Bass track: a clip of it there, playing through the bass
    const artboard::Rect from = world(b, b.rowRect(p4));
    r.drag(cx(from), cy(from), tw.x + tl.beatToX(12.0) + 2.0, rowY, 8);
    r.settle();
    assert(sentLine(r, "clip add --pattern pt_4 --lane ln_1 --at 12"));
    // pt_1 dropped below the last lane: through the instrument its newest clip plays through, on a new track for it
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).value == "pt_1") p1 = i;
    const artboard::Rect f1 = world(b, b.rowRect(p1));
    const double below = cy(world(tl, tl.rowRect(1))) + 2.0 * Timeline::kRowH;
    r.drag(cx(f1), cy(f1), tw.x + tl.beatToX(16.0) + 2.0, below, 8);
    r.settle();
    assert(sentLine(r, "clip add --pattern pt_1 --strip ch_2 --at 16 --lane new"));
    // a pattern nothing plays, dropped off a track: a notice, nothing sent
    r.cmd("pattern new --name Loose");                                      // pt_5
    r.settle();
    int p5 = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).value == "pt_5") p5 = i;
    const size_t n5 = r.sent.size();
    const artboard::Rect f5 = world(b, b.rowRect(p5));
    r.drag(cx(f5), cy(f5), tw.x + tl.beatToX(20.0) + 2.0, below + 2.0 * Timeline::kRowH, 8);
    r.settle();
    assert(r.sent.size() == n5 && contains(r.app->toastText(), "nothing plays it yet"));
    // a double-click: its piano roll; a right-click: its menu
    r.click(world(b, b.rowRect(p1)));
    r.click(world(b, b.rowRect(p1)));
    r.settle();
    assert(wl.isOpen("roll:pt_1"));
    r.click(cx(world(b, b.rowRect(p5))), cy(world(b, b.rowRect(p5))), 2);
    r.settle();
    assert(menu.isOpen() && menu.itemCount() == 5 && menu.item(0).label.rfind("Rename", 0) == 0 && menu.item(4).label == "Delete");
    r.click(menu.itemRect(4));
    r.settle();
    assert(sentLine(r, "pattern delete pt_5"));
    pass("MIDI clips: a double-click on a track makes one there (its menu too); an end dragged is the pointer's, one `set .length` on release, a shell's eases; moved onto another track it plays through it; the Song tab lists the MIDI, New MIDI grows in, a pattern dropped on a track or below plays through the right instrument, unplayed off a track says so, a double-click opens its roll (R-CLIP-6…8, R-BROWSE-4)");
}

static void test_grands_window_is_its_face()
{
    // R-UI-38 (the user, 2026-12-17: "i choose Night, implement it"; before it: "only show simple adjustment in the main,
    // the other need to open detail"): Grand's window is its face — the piano seen from the keys, six dials under it, and
    // every other value in a sheet that Details slides over the right side. A dial dragged is `set` lines; a value moves
    // the picture (the hammers along the strings, the dampers off them, eased); a key clicked is struck — a preview of
    // the note, its string burning; a microphone dragged is its two values in ONE line; the sheet takes what is under it
    using arstro::solaris_ui::GrandEditor;
    sltest::Rig r("ui-grand", 1440, 900);
    r.cmd("project new " + r.song("Piano") + ".slp --bpm 120");
    r.cmd("clip add --instrument grand --at 0 --length 4");
    r.settle();
    std::string dv, strip;
    for (const auto &s : r.svc->model().strips)
        for (const auto &x : s.devices)
            if (x.type == "grand") { dv = x.id; strip = s.id; }
    assert(!dv.empty());
    auto &wl = r.app->project().windows();
    wl.openDevice(dv);
    r.settle();
    auto *p = wl.devicePanel(dv);
    GrandEditor *e = p ? p->grand() : nullptr;
    assert(e && wl.window("dev:" + dv)->width.value() >= GrandEditor::kWidth && e->scaleX.value() == 1.0);
    assert(contains(wl.window("dev:" + dv)->title(), "Grand by arstro"));
    assert(p->readingsH() == 0.0 && e->y.value() == p->headerH());
    auto get = [&](const std::string &param) {
        for (const auto &s : r.svc->model().strips)
            for (const auto &x : s.devices)
                if (x.id == dv)
                    for (const auto &pm : x.params)
                        if (pm.name == param) return pm.value;
        return -99.0;
    };
    auto at = [&](artboard::Point q) { const auto w = world(*e, artboard::Rect{q.x, q.y, 0, 0}); return artboard::Point{w.x, w.y}; };
    auto sentSince = [&](size_t from, const std::string &what) {
        int n = 0;
        for (size_t i = from; i < r.sent.size(); ++i) n += contains(r.sent[i], what) ? 1 : 0;
        return n;
    };
    // the main face: the keys over the six dials, in a row, inside the face; the sheet shut
    for (int d = 0; d < GrandEditor::kDials; ++d)
        assert(e->dialRect(d).y == e->dialRect(0).y && e->dialRect(d).y > e->keyPoint(21 + d * 17).y && e->dialRect(d).bottom() <= GrandEditor::kHeight);
    assert(e->dialRect(0).x >= 0.0 && e->dialRect(5).right() <= GrandEditor::kWidth && e->sheetOpen() == 0.0);
    assert(e->keyPoint(21).x < e->keyPoint(60).x && e->keyPoint(60).x < e->keyPoint(108).x); // the bass at the left
    assert(e->micPoint(0).x < e->micPoint(1).x && contains(e->readout(), "C4") && contains(e->readout(), "3 strings"));
    r.write(r.dir + "/grand.png");
    // Tone dragged up: a harder felt, `set` lines
    const artboard::Rect d0 = world(*e, e->dialRect(0));
    size_t n0 = r.sent.size();
    r.drag(cx(d0), cy(d0), cx(d0), cy(d0) - 40.0, 4);
    r.settle();
    assert(sentSince(n0, "set " + dv + ".hammer.hardness=") >= 1 && get("hammer.hardness") > 1.5);
    // a double-click: its default
    r.click(cx(d0), cy(d0));
    r.click(cx(d0), cy(d0));
    r.settle();
    assert(get("hammer.hardness") == 1.0);
    // a value moves the picture, eased: the strike point takes the hammers along the strings; the pedal lifts the dampers
    const double hy = e->hammerPoint(60).y;
    r.cmd("set " + dv + ".hammer.strike=2");
    r.frame();
    r.frame();
    const double midY = e->hammerPoint(60).y;
    r.settle();
    assert(e->hammerPoint(60).y < hy - 3.0 && midY < hy && midY > e->hammerPoint(60).y); // farther from the keys, on its way
    assert(e->damperLift() == 0.0);
    r.cmd("set " + dv + ".pedal.sustain=1");
    r.pump(90.0);
    assert(e->damperLift() > 0.0 && e->damperLift() < 1.0);
    r.settle();
    assert(e->damperLift() == 1.0);
    // a key pressed is struck: a preview of the note through its strip, its string burning; let go: released
    const artboard::Point k60 = at(e->keyPoint(64));
    n0 = r.sent.size();
    r.app->pointer(1, k60.x, k60.y, 0, r.now);
    r.app->pointer(0, k60.x, k60.y, 0, r.now);
    r.pump(120.0);
    assert(sentSince(n0, "note preview " + strip + " 64 ") == 1 && e->struckKey() == 64 && e->stringLit(64) > 0.5 && e->stringLit(65) == 0.0);
    assert(e->animating() && contains(e->readout(), "E4"));
    r.write(r.dir + "/grand-struck.png");
    r.app->pointer(2, k60.x, k60.y, 0, r.now);
    r.frame();
    assert(sentSince(n0, "note release " + strip) == 1);
    // a microphone dragged by its head: its two values, ONE line a step
    const artboard::Point m0 = at(e->micPoint(0));
    const double a0 = get("mic.lalong"), c0 = get("mic.lacross");
    n0 = r.sent.size();
    r.drag(m0.x, m0.y, m0.x + 60.0, m0.y - 30.0, 6);
    r.settle();
    bool both = false;
    for (size_t i = n0; i < r.sent.size(); ++i) both |= contains(r.sent[i], dv + ".mic.lacross=") && contains(r.sent[i], dv + ".mic.lalong=");
    assert(both && get("mic.lalong") > a0 + 0.02 && get("mic.lacross") > c0 + 0.02);
    assert(std::fabs(at(e->micPoint(0)).x - (m0.x + 60.0)) < 3.0 && std::fabs(at(e->micPoint(0)).y - (m0.y - 30.0)) < 3.0); // it stands where it was put
    // Details: the sheet slides over the right side, eased; the picture stays under it
    r.click(world(*e, e->detailsRect()));
    r.frame();
    r.frame();
    assert(e->sheetWanted() && e->sheetOpen() > 0.0 && e->sheetOpen() < 1.0);
    r.settle();
    assert(e->sheetOpen() == 1.0 && e->sheetRect().x == GrandEditor::kWidth - GrandEditor::kSheetW);
    for (const char *prm : {"hammer.knock", "string.bloom", "board.width", "pedal.damper", "tune", "mic.height", "mic.racross"})
    {
        const artboard::Rect row = e->rowRect(prm);
        assert(row.w > 100.0 && row.x >= e->sheetRect().x && row.right() <= GrandEditor::kWidth && row.bottom() <= GrandEditor::kHeight);
    }
    r.write(r.dir + "/grand-details.png");
    // a row dragged right: more; the microphones' height is one of them
    const artboard::Rect bloom = world(*e, e->rowRect("string.bloom"));
    r.drag(cx(bloom), cy(bloom), cx(bloom) + 50.0, cy(bloom), 4);
    r.settle();
    assert(get("string.bloom") > 1.5);
    const artboard::Rect hi = world(*e, e->rowRect("mic.height"));
    const double headY = e->micPoint(0).y;
    r.drag(cx(hi), cy(hi), cx(hi) + 80.0, cy(hi), 4);
    r.settle();
    assert(get("mic.height") > 0.15 && e->micPoint(0).y < headY - 10.0); // the stands rise
    // the sheet takes what is under it: the Pedal dial there does not move
    const artboard::Rect d4 = world(*e, e->dialRect(4));
    assert(e->dialRect(4).x > e->sheetRect().x);
    r.drag(cx(d4), cy(d4), cx(d4), cy(d4) + 40.0, 4);
    r.settle();
    assert(get("pedal.sustain") == 1.0);
    // the right button on a row: its parameter menu
    r.click(world(*e, e->rowRect("board.ring")), 2);
    r.settle();
    bool automation = false;
    for (int i = 0; i < r.app->menu().itemCount(); ++i) automation |= r.app->menu().item(i).label == "Create Automation";
    assert(r.app->menu().isOpen() && automation);
    r.click(5.0, 890.0);
    r.settle();
    // Close: shut again, and the dial is the dial's
    r.click(world(*e, e->detailsRect()));
    r.settle();
    assert(!e->sheetWanted() && e->sheetOpen() == 0.0);
    r.drag(cx(d4), cy(d4), cx(d4), cy(d4) + 60.0, 4);
    r.settle();
    assert(get("pedal.sustain") < 0.8);
    pass("Grand (R-UI-38): its window its face, Night — the keys over six dials, no readings band; a dial dragged is `set` lines, a double-click its default; the strike point moves the hammers and the pedal lifts the dampers, eased; a key pressed is a note preview and its string burns; a microphone dragged is its two values in one line; Details slides a sheet of every value over the right, takes what is under it, and shuts");
}

static void test_files_dropped_from_outside_become_sample_strips()
{
    // R-BROWSE-5 (user request 2026-12-21: "drag and drop audio (wav, mp3) directly into timeline should auto create an
    // sample channel"): files the machine's file manager lets go over the lanes — each audio file ONE `clip add --src`
    // line: its own sample strip, a clip at the pointer's beat; a second file its own lane; over an instrument's track a
    // new lane (it cannot play through it); a file that is no sound is refused in words; on Home nothing is made
    sltest::Rig r("ui-filedrop", 1440, 900);
    assert(r.app->dropFiles({"/music/Samples/808 kick.wav"}, 700.0, 400.0) == 0 && r.sent.empty()); // no song: nothing
    r.cmd("project new " + r.song("Drop") + ".slp --bpm 120");
    r.settle();
    auto &tl = r.app->project().timeline();
    const double x4 = world(tl, artboard::Rect{tl.beatToX(4.0), 0, 0, 0}).x + 2.0;
    const double y0 = world(tl, artboard::Rect{0, Timeline::kRulerH + 20.0, 0, 0}).y;
    // a .wav and an .MP3 together at beat 4: two lines, two strips, two lanes, both at beat 4
    assert(r.app->dropFiles({"/music/Samples/808 kick.wav", "/music/Samples/vox take.MP3"}, x4, y0) == 2);
    r.settle();
    assert(sentLine(r, "clip add --src \"/music/Samples/808 kick.wav\" --at 4 --lane new"));
    assert(sentLine(r, "clip add --src \"/music/Samples/vox take.MP3\" --at 4 --lane new"));
    {
        const auto &m = r.svc->model();
        int samples = 0;
        for (const auto &s : m.strips) samples += s.kind == "audio" ? 1 : 0;
        assert(m.clips.size() == 2 && m.clips[0].at == 4.0 && m.clips[1].at == 4.0 && samples == 2 && m.lanes.size() == 2);
        assert(m.clips[0].lane != m.clips[1].lane);
    }
    // the same file again, onto its own lane at beat 8: the same strip (R-MIX-2), that lane
    const std::string lane0 = tl.rowLane(0);
    const double x8 = world(tl, artboard::Rect{tl.beatToX(8.0), 0, 0, 0}).x + 2.0;
    assert(r.app->dropFiles({"/music/Samples/808 kick.wav"}, x8, y0) == 1);
    r.settle();
    assert(sentLine(r, "clip add --src \"/music/Samples/808 kick.wav\" --at 8 --lane " + lane0));
    {
        const auto &m = r.svc->model();
        int samples = 0;
        for (const auto &s : m.strips) samples += s.kind == "audio" ? 1 : 0;
        assert(m.clips.size() == 3 && samples == 2 && m.lanes.size() == 2);
    }
    // a file that is no sound: nothing sent, said in words; away from the lanes (the song bar): at the playhead, a new lane
    const size_t n0 = r.sent.size();
    assert(r.app->dropFiles({"/home/me/notes.txt"}, x4, y0) == 0 && r.sent.size() == n0);
    assert(r.app->dropFiles({"/music/Samples/clap.wav"}, 700.0, 10.0) == 1); // over the song bar
    r.settle();
    assert(sentLine(r, "clip add --src /music/Samples/clap.wav --at 0 --lane new"));
    r.write(r.dir + "/filedrop.png");
    pass("Files dropped from outside (R-BROWSE-5): each audio file one `clip add --src` — its own sample strip, a clip at the pointer's beat, a second file its own lane; the same file again reuses its strip; a file that is no sound sends nothing; off the lanes it lands at the playhead; with no song nothing is made");
}

static void test_aethers_window_is_its_rack()
{
    // R-UI-39 (user, 2026-12-21: "option A good but box will not work … make big, medium, small knob and slider"; "implement
    // gate"): Aether's window is the Rack at its one size — the mode's two buttons, the eleven tiles in chain order (only
    // the Gate built: the others take no click), the Gate's panel: Threshold the BIG knob, three medium, two sliders, the
    // Amount fader. A knob dragged is `set` lines (at most one a frame) and stays where it was let go; Full is one `set`,
    // the bar's delay reads 120 ms and Look-ahead wakes, eased; the on/off switch; a double-click the default; the menu.
    using arstro::solaris_ui::AetherEditor;
    sltest::Rig r("ui-aether", 1440, 900);
    r.cmd("project new " + r.song("Vocal") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");      // ch_2
    r.cmd("device add ch_2 --type aether");
    r.settle();
    std::string dv;
    for (const auto &s : r.svc->model().strips)
        if (s.id == "ch_2")
            for (const auto &x : s.devices)
                if (x.type == "aether") dv = x.id;
    assert(!dv.empty());
    auto &wl = r.app->project().windows();
    wl.openDevice(dv);
    r.settle();
    auto *p = wl.devicePanel(dv);
    AetherEditor *e = p ? p->aether() : nullptr;
    assert(e && wl.window("dev:" + dv)->width.value() == AetherEditor::kWidth + 2.0);
    assert(wl.window("dev:" + dv)->title() == "Aether by arstro \xE2\x80\x94 on Pulsar");
    assert(p->readingsH() == 0.0 && e->y.value() == p->headerH());
    auto get = [&](const std::string &param) {
        for (const auto &s : r.svc->model().strips)
            for (const auto &x : s.devices)
                if (x.id == dv)
                    for (const auto &pm : x.params)
                        if (pm.name == param) return pm.value;
        return -99.0;
    };
    // the Rack: bar, tiles in one row inside the face, the panel under them; sizes by importance
    assert(e->modeRect(0).bottom() <= e->tileRect(0).y && e->tileRect(0).y == e->tileRect(10).y && e->tileRect(10).right() <= AetherEditor::kWidth &&
           e->tileRect(0).bottom() <= e->powerRect().y && e->powerRect().bottom() <= e->pictureRect().y && e->pictureRect().bottom() <= AetherEditor::kHeight);
    const artboard::Rect thr = e->controlRect("gate.threshold"), att = e->controlRect("gate.attack"), amt = e->controlRect("gate.amount");
    assert(thr.w > att.w && amt.right() <= AetherEditor::kWidth && amt.h > amt.w && e->controlRect("gate.range").w > 3.0 * e->controlRect("gate.range").h);
    for (const auto &h : e->hits()) assert(h.rect.x >= 0.0 && h.rect.right() <= AetherEditor::kWidth && h.rect.bottom() <= AetherEditor::kHeight);
    assert(AetherEditor::built(AetherEditor::Gate) && e->selected() == AetherEditor::Gate && e->latencyText() == "10 ms" && e->scaleText() == "C major");
    r.write(r.dir + "/aether.png");
    // a tile not built yet takes no click: the Gate stays chosen, nothing is sent
    size_t n0 = r.sent.size();
    for (int m = 1; m < AetherEditor::kModules; ++m)
        if (!AetherEditor::built(m)) { r.click(world(*e, e->tileRect(m))); r.settle(); assert(e->selected() == AetherEditor::Gate && r.sent.size() == n0); }
    // the big knob dragged up: a higher threshold; `set` lines, fewer than the pointer's steps (one a frame at most); it
    // stays where the pointer let go — no ease back
    const artboard::Rect k = world(*e, thr);
    n0 = r.sent.size();
    r.drag(cx(k), k.y + 53.0, cx(k), k.y + 53.0 - 60.0, 12, false);
    const double held = e->shown("gate.threshold");
    r.drag(cx(k), k.y + 53.0 - 60.0, cx(k), k.y + 53.0 - 60.0, 1);
    size_t lines = 0;
    for (size_t i = n0; i < r.sent.size(); ++i) lines += contains(r.sent[i], "set " + dv + ".gate.threshold=") ? 1 : 0;
    assert(lines >= 1 && lines <= 13 && held > -45.0 + 15.0);
    r.frame();
    assert(std::fabs(e->shown("gate.threshold") - held) < 1e-9);
    r.settle();
    assert(std::fabs(get("gate.threshold") - held) < 1e-6 && std::fabs(e->shown("gate.threshold") - held) < 1e-9);
    // a shell's value eases there
    r.cmd("set " + dv + ".gate.threshold=-60");
    r.frame();
    r.frame();
    const double mid = e->shown("gate.threshold");
    assert(mid > -60.0 && mid < held);
    r.settle();
    assert(std::fabs(e->shown("gate.threshold") + 60.0) < 1e-9);
    // Look-ahead is Full only: in Realtime it is dim and takes no drag
    const artboard::Rect la = world(*e, e->controlRect("gate.lookahead"));
    n0 = r.sent.size();
    r.drag(la.x + 20.0, la.y + 32.0, la.x + 120.0, la.y + 32.0, 4);
    r.settle();
    assert(r.sent.size() == n0 && get("gate.lookahead") == 3.0 && e->fullOnlyLit() == 0.35);
    // Full: ONE `set`; the highlight slides, Look-ahead wakes, eased; the bar's delay is the engine's 120 ms
    r.click(world(*e, e->modeRect(1)));
    r.frame();
    r.frame();
    assert(get("mode") == 1.0 && r.sent.back() == "set " + dv + ".mode=1" && e->modeAt() > 0.0 && e->modeAt() < 1.0);
    r.settle();
    assert(e->modeAt() == 1.0 && e->fullOnlyLit() == 1.0 && e->latencyText() == "120 ms");
    r.drag(la.x + 20.0, la.y + 32.0, la.x + 120.0, la.y + 32.0, 4);
    r.settle();
    assert(get("gate.lookahead") > 3.0);
    // a slider (Range) dragged left: a deeper range; the Amount fader dragged up: more
    const artboard::Rect rg = world(*e, e->controlRect("gate.range"));
    r.drag(rg.x + 0.6 * rg.w, rg.y + 32.0, rg.x + 0.6 * rg.w - 80.0, rg.y + 32.0, 4);
    const artboard::Rect am = world(*e, amt);
    r.drag(cx(am), cy(am), cx(am), cy(am) - 40.0, 4);
    r.settle();
    assert(get("gate.range") < -24.0 && get("gate.amount") > 0.6);
    r.write(r.dir + "/aether-full.png");
    // the on/off switch: off, eased; a double-click on a knob: its default; the right button: the parameter's menu
    r.click(world(*e, e->powerRect()));
    r.frame();
    r.frame();
    assert(get("gate.on") == 0.0 && e->powerLit() > 0.0 && e->powerLit() < 1.0);
    r.settle();
    assert(e->powerLit() == 0.0);
    r.write(r.dir + "/aether-off.png");
    r.click(world(*e, e->powerRect()));
    const artboard::Rect ak = world(*e, att);
    r.drag(cx(ak), ak.y + 53.0, cx(ak), ak.y + 13.0, 4);
    r.settle();
    assert(get("gate.attack") > 1.5 && get("gate.on") == 1.0);
    r.click(cx(ak), ak.y + 53.0);
    r.click(cx(ak), ak.y + 53.0);
    r.settle();
    assert(std::fabs(get("gate.attack") - 1.0) < 1e-9);
    r.click(cx(ak), ak.y + 53.0, 2);
    r.settle();
    bool automation = false;
    for (int i = 0; i < r.app->menu().itemCount(); ++i) automation |= r.app->menu().item(i).label == "Create Automation";
    assert(r.app->menu().isOpen() && automation);
    r.click(5.0, 890.0);
    r.settle();
    // ── Tune (REQ-aether-18, user 2026-12-21: "tune need to select key and scale type"; "ok, next implement tune") ──
    // its tile chosen: the panel is Tune's, fading in; nothing is sent
    n0 = r.sent.size();
    r.click(world(*e, e->tileRect(AetherEditor::Tune)));
    r.frame();
    assert(e->selected() == AetherEditor::Tune && r.sent.size() == n0 && e->panelIn() < 1.0);
    r.settle();
    assert(e->panelIn() == 1.0 && e->controlRect("gate.threshold").w == 0.0);
    // sizes by importance: Amount and Retune speed big, Transpose medium, Ref A small; twelve notes in a row; no empty edge
    const artboard::Rect ta = e->controlRect("tune.amount"), tt = e->controlRect("tune.transpose"), tf = e->controlRect("tune.reference");
    assert(ta.w > tt.w && tt.h > tf.h && e->chipRect(11).right() > e->chipRect(0).right() && e->chipRect(0).y == e->chipRect(11).y);
    double right = 0.0;
    for (const auto &h : e->hits())
    {
        assert(h.rect.x >= 0.0 && h.rect.right() <= AetherEditor::kWidth && h.rect.bottom() <= AetherEditor::kHeight);
        right = std::max(right, h.rect.right());
    }
    assert(right > AetherEditor::kWidth - 40.0);
    // C major lit: C D E F G A B in, the five others out
    for (int i = 0; i < 12; ++i) assert(e->lit("tune.chip", i) == ((0xAB5 >> i) & 1 ? 1.0 : 0.0));
    r.write(r.dir + "/aether-tune.png");
    // the key stepped on (the right half): C → C#, one `set`; back (the left half) wraps B ← C
    const artboard::Rect ky = world(*e, e->controlRect("tune.key"));
    r.click(ky.right() - 10.0, cy(ky));
    r.settle();
    assert(r.sent.back() == "set " + dv + ".tune.key=1" && e->scaleText() == "C# major");
    r.click(ky.x + 10.0, cy(ky));
    r.settle();
    r.click(ky.x + 10.0, cy(ky));
    r.settle();
    assert(get("tune.key") == 11.0 && e->scaleText() == "B major");
    r.cmd("set " + dv + ".tune.key=0");
    // the scale stepped on: minor; its notes re-light, eased
    const artboard::Rect sc = world(*e, e->controlRect("tune.scale"));
    r.click(sc.right() - 10.0, cy(sc));
    r.frame();
    r.frame();
    assert(get("tune.scale") == 1.0 && e->lit("tune.chip", 3) > 0.0 && e->lit("tune.chip", 3) < 1.0);
    r.settle();
    assert(e->scaleText() == "C minor" && e->lit("tune.chip", 3) == 1.0 && e->lit("tune.chip", 4) == 0.0);
    // a note clicked: the scale becomes the user's own — minor's notes with E added — in ONE line
    n0 = r.sent.size();
    r.click(world(*e, e->chipRect(4)));
    r.settle();
    assert(r.sent.size() == n0 + 1 && contains(r.sent.back(), ".tune.scale=9") && contains(r.sent.back(), ".tune.note4=1") && contains(r.sent.back(), ".tune.note3=1"));
    assert(get("tune.scale") == 9.0 && get("tune.note4") == 1.0 && get("tune.note3") == 1.0 && get("tune.note1") == 0.0 && e->lit("tune.chip", 4) == 1.0 && e->scaleText() == "C custom");
    // the key's own note cannot be taken out
    n0 = r.sent.size();
    r.click(world(*e, e->chipRect(0)));
    r.settle();
    assert(r.sent.size() == n0);
    r.write(r.dir + "/aether-tune-custom.png");
    // Voice: a row of four, one `set`, lit eased; Keep formant a switch; Tracking is Full only (we are in Full: it takes)
    r.click(world(*e, e->segRect("tune.range", 3)));
    r.frame();
    r.frame();
    assert(get("tune.range") == 3.0 && e->lit("tune.range", 3) > 0.0 && e->lit("tune.range", 3) < 1.0);
    r.settle();
    assert(e->lit("tune.range", 3) == 1.0 && e->lit("tune.range", 0) == 0.0);
    r.click(world(*e, e->controlRect("tune.formant")));
    r.settle();
    assert(get("tune.formant") == 0.0 && e->lit("tune.formant", 0) == 0.0);
    r.click(world(*e, e->segRect("tune.tracking", 0)));
    r.settle();
    assert(get("tune.tracking") == 0.0);
    r.click(world(*e, e->modeRect(0)));
    r.settle();
    n0 = r.sent.size();
    r.click(world(*e, e->segRect("tune.tracking", 1)));
    r.settle();
    assert(r.sent.size() == n0 && get("tune.tracking") == 0.0 && e->latencyText() == "10 ms");
    // Amount, the big knob, dragged up: more, and it stays; Keep vibrato, a slider, dragged left: less
    const artboard::Rect tk = world(*e, ta);
    r.drag(cx(tk), tk.y + 53.0, cx(tk), tk.y + 13.0, 6);
    const artboard::Rect vb = world(*e, e->controlRect("tune.vibrato"));
    r.drag(vb.x + 0.7 * vb.w, vb.y + 26.0, vb.x + 0.7 * vb.w - 90.0, vb.y + 26.0, 4);
    r.settle();
    assert(get("tune.amount") > 0.7 && std::fabs(e->shown("tune.amount") - get("tune.amount")) < 1e-9 && get("tune.vibrato") < 70.0);
    // Tune's own switch: off, eased — the Gate's stays on
    r.click(world(*e, e->powerRect()));
    r.frame();
    r.frame();
    assert(get("tune.on") == 0.0 && get("gate.on") == 1.0 && e->powerLit() > 0.0 && e->powerLit() < 1.0);
    r.settle();
    r.click(world(*e, e->powerRect()));
    r.settle();
    r.write(r.dir + "/aether-tune-realtime.png");
    // ── De-ess (REQ-aether-19) ── its tile opens its panel, fading; nothing sent; Frequency is the big one
    n0 = r.sent.size();
    r.click(world(*e, e->tileRect(AetherEditor::DeEss)));
    r.frame();
    assert(e->selected() == AetherEditor::DeEss && r.sent.size() == n0 && e->panelIn() < 1.0);
    r.settle();
    const artboard::Rect df = e->controlRect("deess.frequency"), dt = e->controlRect("deess.threshold"), da = e->controlRect("deess.amount");
    assert(df.h > dt.h && da.h > da.w && da.right() > AetherEditor::kWidth - 40.0 && e->controlRect("tune.amount").w == 0.0);
    for (const auto &h : e->hits()) assert(h.rect.x >= 0.0 && h.rect.right() <= AetherEditor::kWidth && h.rect.bottom() <= AetherEditor::kHeight);
    r.write(r.dir + "/aether-deess-realtime.png");
    // Look-ahead asleep in Realtime, awake in Full
    const artboard::Rect dl = world(*e, e->controlRect("deess.lookahead"));
    r.drag(dl.x + 60.0, dl.y + 32.0, dl.x + 160.0, dl.y + 32.0, 4);
    r.settle();
    assert(r.sent.size() == n0 && get("deess.lookahead") == 2.0);
    r.click(world(*e, e->modeRect(1)));
    r.settle();
    r.drag(dl.x + 60.0, dl.y + 32.0, dl.x + 160.0, dl.y + 32.0, 4);
    r.settle();
    assert(get("deess.lookahead") > 2.0);
    // the big knob dragged up: a higher band, staying where it was let go; the wide band and Listen, each ONE `set`, eased
    const artboard::Rect dk = world(*e, df);
    r.drag(cx(dk), dk.y + 53.0, cx(dk), dk.y + 23.0, 6);
    r.settle();
    assert(get("deess.frequency") > 7500.0 && std::fabs(e->shown("deess.frequency") - get("deess.frequency")) < 1e-9);
    r.click(world(*e, e->segRect("deess.band", 1)));
    r.frame();
    r.frame();
    assert(r.sent.back() == "set " + dv + ".deess.band=1" && e->lit("deess.band", 1) > 0.0 && e->lit("deess.band", 1) < 1.0);
    r.settle();
    r.write(r.dir + "/aether-deess-wide.png");
    r.click(world(*e, e->segRect("deess.band", 0)));
    r.click(world(*e, e->controlRect("deess.listen")));
    r.frame();
    r.frame();
    assert(get("deess.listen") == 1.0 && e->lit("deess.listen", 0) > 0.0 && e->lit("deess.listen", 0) < 1.0);
    r.settle();
    r.click(world(*e, e->controlRect("deess.listen")));
    r.settle();
    assert(get("deess.listen") == 0.0 && get("deess.band") == 0.0);
    r.write(r.dir + "/aether-deess-full.png");
    // its own switch; the others keep theirs
    r.click(world(*e, e->powerRect()));
    r.settle();
    assert(get("deess.on") == 0.0 && get("tune.on") == 1.0 && get("gate.on") == 1.0);
    r.click(world(*e, e->powerRect()));
    r.settle();
    // the song playing: the picture's cut is what the device takes away now, eased; stopped, the example again
    r.cmd("note add pt_1 --pitch 84 --at 0 --length 4");
    r.cmd("set " + dv + ".deess.threshold=-60 " + dv + ".deess.frequency=3000 " + dv + ".tune.on=0");
    assert(e->deessCut() == 0.0);
    r.cmd("transport play --from 0");
    for (int i = 0; i < 80 && (e->deessCut() < 4.0 || e->deessLevel() < -50.0); ++i) { r.cmd("wait 0.02"); r.frame(); }
    std::printf("    De-ess playing: the band at %.1f dB, %.1f dB taken away\n", e->deessLevel(), e->deessCut());
    assert(e->deessCut() >= 4.0 && e->deessCut() <= 4.8 + 1e-9 && e->deessLevel() >= -50.0); // range 8 × amount 0.6 at most
    r.write(r.dir + "/aether-deess-live.png");
    r.cmd("transport stop");
    r.settle();
    assert(e->deessCut() == 0.0 && e->deessLevel() == -60.0);
    pass("Aether's De-ess (REQ-aether-19): its tile opens its panel; Frequency the big knob; split / wide, Listen, its own switch, eased; Look-ahead Full only; playing, the picture's cut is the device's");
    // ── the EQ (REQ-aether-20) ── three gain faders over small frequency knobs, the low cut; we are in Full
    r.click(world(*e, e->tileRect(AetherEditor::Eq)));
    r.frame();
    assert(e->selected() == AetherEditor::Eq && e->panelIn() < 1.0);
    r.settle();
    const artboard::Rect eb = e->controlRect("eq.bodygain"), ef = e->controlRect("eq.body"), ec = e->controlRect("eq.lowcut");
    assert(eb.h > 2.0 * ef.h && eb.bottom() <= ef.y + 0.5 && ec.h > ef.h && e->controlRect("eq.airgain").x > e->controlRect("eq.presencegain").x);
    for (const auto &h : e->hits()) assert(h.rect.x >= 0.0 && h.rect.right() <= AetherEditor::kWidth && h.rect.bottom() <= AetherEditor::kHeight);
    // the curve drawn is the engine's: the presence's hill, −3 dB (and a little of the body's skirt) at the low cut
    assert(std::fabs(e->eqCurveDb(3200.0) - 2.7) < 0.4 && e->eqCurveDb(90.0) < -2.0 && e->eqCurveDb(45.0) < -20.0);
    r.write(r.dir + "/aether-eq.png");
    // the body's gain dragged up: `set` lines, the curve follows the hand
    const artboard::Rect ew = world(*e, eb);
    r.drag(cx(ew), ew.y + 80.0, cx(ew), ew.y + 50.0, 6);
    r.settle();
    assert(get("eq.bodygain") > 5.0 && std::fabs(e->shown("eq.bodygain") - get("eq.bodygain")) < 1e-9 && e->eqCurveDb(220.0) > 5.0);
    // a shell's value eases the curve there
    r.cmd("set " + dv + ".eq.presencegain=-12");
    r.frame();
    r.frame();
    assert(e->eqCurveDb(3200.0) < 2.0 && e->eqCurveDb(3200.0) > -11.0);
    r.settle();
    r.click(world(*e, e->segRect("eq.slope", 2)));
    r.frame();
    r.frame();
    assert(r.sent.back() == "set " + dv + ".eq.slope=2" && e->lit("eq.slope", 2) > 0.0 && e->lit("eq.slope", 2) < 1.0);
    r.settle();
    r.click(world(*e, e->controlRect("eq.linear")));
    r.settle();
    assert(get("eq.linear") == 1.0 && e->lit("eq.linear", 0) == 1.0);
    r.write(r.dir + "/aether-eq-full.png");
    r.click(world(*e, e->modeRect(0)));
    r.settle();
    n0 = r.sent.size();
    r.click(world(*e, e->controlRect("eq.linear"))); // Full only
    r.settle();
    assert(r.sent.size() == n0 && get("eq.linear") == 1.0);
    r.write(r.dir + "/aether-eq-realtime.png");
    pass("Aether's EQ (REQ-aether-20): its tile opens its panel; a gain fader over a frequency knob a hill; the curve is the engine's and follows the hand, a shell's value eased; the slope's row; Linear phase Full only");
    // ── Compress (REQ-aether-21) ── the curve, Threshold and Ratio big; we are in Realtime
    r.click(world(*e, e->tileRect(AetherEditor::Compress)));
    r.frame();
    assert(e->selected() == AetherEditor::Compress && e->panelIn() < 1.0);
    r.settle();
    for (const auto &h : e->hits()) assert(h.rect.x >= 0.0 && h.rect.right() <= AetherEditor::kWidth && h.rect.bottom() <= AetherEditor::kHeight);
    assert(e->controlRect("comp.threshold").w > e->controlRect("comp.attack").w && e->controlRect("comp.amount").h > 200.0);
    // the curve drawn is the engine's: 12 dB over at 3:1, 55 % of it, is 2.1:1; nothing under the knee
    assert(std::fabs(e->compCurveDb(-8.0) - (-20.0 + 12.0 / 2.1)) < 0.01 && std::fabs(e->compCurveDb(-40.0) + 40.0) < 1e-9);
    r.write(r.dir + "/aether-comp.png");
    // the ratio dragged up: `set` lines, the curve follows the hand
    const artboard::Rect rw = world(*e, e->controlRect("comp.ratio"));
    r.drag(cx(rw), rw.y + 60.0, cx(rw), rw.y + 10.0, 6);
    r.settle();
    assert(get("comp.ratio") > 4.0 && std::fabs(e->shown("comp.ratio") - get("comp.ratio")) < 1e-9 && e->compCurveDb(-8.0) < -15.0);
    // a shell's value eases the curve there
    r.cmd("set " + dv + ".comp.threshold=-40");
    r.frame();
    r.frame();
    assert(e->shown("comp.threshold") < -20.0 && e->shown("comp.threshold") > -40.0);
    r.settle();
    r.click(world(*e, e->segRect("comp.style", 2)));
    r.frame();
    r.frame();
    assert(r.sent.back() == "set " + dv + ".comp.style=2" && e->lit("comp.style", 2) > 0.0 && e->lit("comp.style", 2) < 1.0);
    r.settle();
    n0 = r.sent.size();
    const artboard::Rect lw = world(*e, e->controlRect("comp.lookahead")); // Full only
    r.drag(cx(lw), cy(lw), cx(lw) + 40.0, cy(lw), 4);
    r.settle();
    assert(r.sent.size() == n0);
    // the song plays: the dot leaves the corner and the bar hangs down, followed
    r.cmd("transport play --from 0");
    double cut = 0.0, heard = -60.0;
    bool shot = false;
    for (int i = 0; i < 400; ++i)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        r.frame();
        cut = std::max(cut, e->compCut());
        heard = std::max(heard, e->compLevel());
        if (!shot && e->compCut() > 3.0) { r.write(r.dir + "/aether-comp-playing.png"); shot = true; }
    }
    r.cmd("transport stop");
    r.settle();
    std::printf("    Compress playing: heard %.1f dB, %.1f dB taken away\n", heard, cut);
    assert(cut > 3.0 && heard > -40.0 && heard < 0.5 && e->compCut() == 0.0);
    pass("Aether's Compress (REQ-aether-21): its tile opens its panel; the curve is the engine's and follows the hand, a shell's value eased; the style's row; Look-ahead Full only; the level and the reduction move while the song plays");
    // ── Warmth (REQ-aether-22) ── Drive the biggest knob there is; its curve; we are in Realtime
    r.click(world(*e, e->tileRect(AetherEditor::Warmth)));
    r.frame();
    assert(e->selected() == AetherEditor::Warmth && e->panelIn() < 1.0);
    r.settle();
    for (const auto &h : e->hits()) assert(h.rect.x >= 0.0 && h.rect.right() <= AetherEditor::kWidth && h.rect.bottom() <= AetherEditor::kHeight);
    assert(e->controlRect("warm.drive").h > 180.0 && e->controlRect("warm.amount").h > 200.0);
    const double gentle = e->warmCurve(0.5) - 0.5;
    assert(gentle > 0.02 && std::fabs(e->warmCurve(1.0)) <= 1.0 + 1e-9);
    r.write(r.dir + "/aether-warm-realtime.png");
    // Drive dragged up: `set` lines, the curve bends with the hand
    const artboard::Rect vw = world(*e, e->controlRect("warm.drive"));
    r.drag(cx(vw), vw.y + 90.0, cx(vw), vw.y + 30.0, 6);
    r.settle();
    assert(get("warm.drive") > 10.0 && std::fabs(e->shown("warm.drive") - get("warm.drive")) < 1e-9 && e->warmCurve(0.5) - 0.5 > gentle + 0.05);
    // a shell's value eases it there
    r.cmd("set " + dv + ".warm.amount=1");
    r.frame();
    r.frame();
    assert(e->shown("warm.amount") > 0.3 && e->shown("warm.amount") < 1.0);
    r.settle();
    // the tube: ONE `set`, eased, its curve lopsided
    r.click(world(*e, e->segRect("warm.type", 1)));
    r.frame();
    r.frame();
    assert(r.sent.back() == "set " + dv + ".warm.type=1" && e->lit("warm.type", 1) > 0.0 && e->lit("warm.type", 1) < 1.0);
    r.settle();
    assert(std::fabs(e->warmCurve(1.0) + e->warmCurve(-1.0)) > 0.2);
    // Oversampling asleep in Realtime, awake in Full
    n0 = r.sent.size();
    r.click(world(*e, e->segRect("warm.oversampling", 2)));
    r.settle();
    assert(r.sent.size() == n0);
    r.click(world(*e, e->modeRect(1)));
    r.settle();
    r.click(world(*e, e->segRect("warm.oversampling", 2)));
    r.settle();
    assert(get("warm.oversampling") == 2.0);
    r.write(r.dir + "/aether-warm-full.png");
    r.click(world(*e, e->modeRect(0)));
    r.settle();
    pass("Aether's Warmth (REQ-aether-22): its tile opens its panel; the curve is the engine's and bends with the hand, a shell's value eased; the type's row, the tube lopsided; Oversampling Full only");
    // ── Chorus (REQ-aether-23) ── the first send: Rate and Depth big, its Send the fader; how late each copy is, drawn
    r.click(world(*e, e->tileRect(AetherEditor::Chorus)));
    r.frame();
    assert(e->selected() == AetherEditor::Chorus && e->panelIn() < 1.0);
    r.settle();
    for (const auto &h : e->hits()) assert(h.rect.x >= 0.0 && h.rect.right() <= AetherEditor::kWidth && h.rect.bottom() <= AetherEditor::kHeight);
    assert(e->controlRect("chorus.rate").h > 180.0 && e->controlRect("chorus.depth").h > 180.0 && e->controlRect("chorus.send").h > 200.0);
    auto swing = [&] { double lo = 1e9, hi = -1e9; for (int i = 0; i < 400; ++i) { const double d = e->chorusDelayMs(0, 0.01 * i); lo = std::min(lo, d); hi = std::max(hi, d); } return hi - lo; };
    const double shallow = swing();
    assert(shallow > 1.0);
    r.write(r.dir + "/aether-chorus.png");
    // Depth dragged up: `set` lines, the copies swing wider with the hand
    const artboard::Rect hw = world(*e, e->controlRect("chorus.depth"));
    r.drag(cx(hw), hw.y + 90.0, cx(hw), hw.y + 30.0, 6);
    r.settle();
    assert(get("chorus.depth") > 55.0 && std::fabs(e->shown("chorus.depth") - get("chorus.depth")) < 1e-9 && swing() > 1.4 * shallow);
    // six copies: ONE `set`, eased
    r.click(world(*e, e->segRect("chorus.voices", 2)));
    r.frame();
    r.frame();
    assert(r.sent.back() == "set " + dv + ".chorus.voices=2" && e->lit("chorus.voices", 2) > 0.0 && e->lit("chorus.voices", 2) < 1.0);
    // a shell's value eases the copies there
    r.cmd("set " + dv + ".chorus.delay=30");
    r.frame();
    r.frame();
    assert(e->shown("chorus.delay") > 14.0 && e->shown("chorus.delay") < 30.0);
    r.settle();
    const artboard::Rect sd = world(*e, e->controlRect("chorus.send"));
    r.drag(cx(sd), sd.y + 140.0, cx(sd), sd.y + 90.0, 5);
    r.settle();
    assert(get("chorus.send") > 0.4);
    r.write(r.dir + "/aether-chorus-six.png");
    pass("Aether's Chorus (REQ-aether-23), the first send: its tile opens its panel; each copy drawn as late as the engine plays it, swinging wider with the hand, a shell's value eased; the voices' row; the Send fader");
    // ── Harmony (REQ-aether-24) ── a list of voices the user adds and removes, eight places always drawn
    r.click(world(*e, e->tileRect(AetherEditor::Harmony)));
    r.frame();
    assert(e->selected() == AetherEditor::Harmony && e->panelIn() < 1.0);
    r.settle();
    auto inside = [&] {
        for (const auto &h : e->hits()) assert(h.rect.x >= 0.0 && h.rect.right() <= AetherEditor::kWidth && h.rect.bottom() <= AetherEditor::kHeight);
        for (size_t i = 0; i < e->hits().size(); ++i) // nothing over anything
            for (size_t j = i + 1; j < e->hits().size(); ++j)
            {
                const auto &a = e->hits()[i].rect, &b = e->hits()[j].rect;
                assert(a.right() <= b.x + 1e-6 || b.right() <= a.x + 1e-6 || a.bottom() <= b.y + 1e-6 || b.bottom() <= a.y + 1e-6);
            }
    };
    inside();
    assert(e->controlRect("harmony.v2.interval").w > 80.0 && e->controlRect("harmony.v3.interval").w == 0.0 && e->controlRect("harmony.send").h > 200.0 && e->rowIn(1) == 1.0 && e->rowIn(2) == 0.0);
    // the power, then "+ Add voice": ONE `set` — the first interval of the usual ones nobody sings yet — and the row fades in
    r.click(world(*e, e->placeRect(5))); // whichever free place: it takes the first
    r.frame();
    r.frame();
    assert(r.sent.back() == "set " + dv + ".harmony.on=1 " + dv + ".harmony.v3.on=1 " + dv + ".harmony.v3.interval=-3 " + dv + ".harmony.v3.level=-8 " + dv + ".harmony.v3.pan=-45 " + dv + ".harmony.v3.detune=0");
    assert(e->rowIn(2) > 0.0 && e->rowIn(2) < 1.0);
    r.settle();
    inside();
    assert(get("harmony.on") == 1.0 && e->rowIn(2) == 1.0 && e->controlRect("harmony.v3.interval").w > 80.0);
    r.write(r.dir + "/aether-harmony.png");
    // the interval: a step up by its right arrow, and dragged further; it stops at two octaves
    const artboard::Rect iv = world(*e, e->controlRect("harmony.v3.interval"));
    r.click(iv.right() - 8.0, cy(iv));
    r.settle();
    assert(r.sent.back() == "set " + dv + ".harmony.v3.interval=-2" && get("harmony.v3.interval") == -2.0);
    r.drag(cx(iv), cy(iv), cx(iv) + 180.0, cy(iv), 8);
    r.settle();
    assert(get("harmony.v3.interval") == 14.0);
    // its pan follows the hand
    const artboard::Rect pn = world(*e, e->controlRect("harmony.v3.pan"));
    r.drag(cx(pn), cy(pn), cx(pn) + 20.0, cy(pn), 5);
    r.settle();
    assert(get("harmony.v3.pan") > 0.0 && std::fabs(e->shown("harmony.v3.pan") - get("harmony.v3.pan")) < 1e-9);
    // its dot: muted, and still in the list
    r.click(world(*e, e->controlRect("harmony.v1.on")));
    r.frame();
    r.frame();
    assert(get("harmony.v1.on") == 2.0 && e->sings(0) > 0.0 && e->sings(0) < 1.0 && e->rowIn(0) == 1.0);
    r.settle();
    r.write(r.dir + "/aether-harmony-muted.png");
    // × on the first: the later ones move up, in ONE edit, and undo brings it back whole
    const size_t before = r.sent.size();
    r.click(world(*e, e->removeRect(0)));
    r.frame();
    r.frame();
    assert(r.sent.size() == before + 1 && get("harmony.v1.on") == 1.0 && get("harmony.v1.interval") == 4.0 && get("harmony.v2.interval") == 14.0 && get("harmony.v3.on") == 0.0);
    assert(e->rowIn(2) > 0.0 && e->rowIn(2) < 1.0);
    r.settle();
    assert(e->removeRect(2).w == 0.0);
    r.cmd("undo");
    r.settle();
    assert(get("harmony.v1.on") == 2.0 && get("harmony.v1.interval") == 2.0 && get("harmony.v2.interval") == 4.0 && get("harmony.v3.on") == 1.0);
    // all eight: every place a row, no more to add
    for (int i = 3; i < 8; ++i) { r.click(world(*e, e->placeRect(i))); r.settle(); }
    inside();
    for (int i = 0; i < 8; ++i) assert(e->rowIn(i) == 1.0);
    r.write(r.dir + "/aether-harmony-eight.png");
    pass("Aether's Harmony (REQ-aether-24): eight places, a voice's row or + Add voice; one added in one line, fading in; its interval stepped and dragged; pan under the hand; muted yet listed; removed in one edit, the later ones moving up; undo; all eight fit");
    // ── Delay (REQ-aether-25) ── the song's time in notes, or a free one; Feedback the big knob
    r.click(world(*e, e->tileRect(AetherEditor::Delay)));
    r.frame();
    assert(e->selected() == AetherEditor::Delay && e->panelIn() < 1.0);
    r.settle();
    inside();
    assert(e->controlRect("delay.feedback").h > 150.0 && e->controlRect("delay.send").h > 200.0 && get("delay.on") == 0.0);
    r.click(world(*e, e->powerRect()));
    r.settle();
    assert(get("delay.on") == 1.0 && std::fabs(e->echoAt(1) - 0.1875) < 1e-9 && std::fabs(e->echoAt(4) - 0.75) < 1e-9); // 1/8 dotted of a bar
    r.write(r.dir + "/aether-delay.png");
    // a quarter: one `set`, the echoes sliding apart
    r.click(world(*e, e->segRect("delay.note", 3)));
    r.frame();
    r.frame();
    assert(r.sent.back() == "set " + dv + ".delay.note=3" && e->echoAt(1) > 0.1875 && e->echoAt(1) < 0.25);
    r.settle();
    assert(std::fabs(e->echoAt(1) - 0.25) < 1e-9);
    // the free time dragged: it is the time from then on — sync off in the same line
    const artboard::Rect ft = world(*e, e->controlRect("delay.time"));
    r.drag(cx(ft), ft.y + 32.0, cx(ft) + 30.0, ft.y + 32.0, 6);
    r.settle();
    assert(get("delay.sync") == 0.0 && get("delay.time") > 375.0 && std::fabs(e->echoAt(1) - get("delay.time") / 2000.0) < 1e-9 && e->lit("delay.sync", 0) == 0.0);
    bool together = false;
    for (const auto &l : r.sent) together = together || (contains(l, ".delay.sync=0") && contains(l, ".delay.time="));
    assert(together);
    r.click(world(*e, e->controlRect("delay.pingpong")));
    r.settle();
    assert(get("delay.pingpong") == 0.0);
    r.write(r.dir + "/aether-delay-free.png");
    // a note clicked: the song's time again, one line
    r.click(world(*e, e->segRect("delay.note", 1)));
    r.settle();
    assert(r.sent.back() == "set " + dv + ".delay.sync=1 " + dv + ".delay.note=1" && get("delay.sync") == 1.0 && get("delay.note") == 1.0);
    const artboard::Rect fk = world(*e, e->controlRect("delay.feedback"));
    r.drag(cx(fk), fk.y + 80.0, cx(fk), fk.y + 30.0, 6);
    r.settle();
    assert(get("delay.feedback") > 60.0 && std::fabs(e->shown("delay.feedback") - get("delay.feedback")) < 1e-9);
    pass("Aether's Delay (REQ-aether-25): its tile opens its panel; a note is one line, the echoes sliding to it; a free time dragged turns the sync off in the same line, a note clicked turns it on again; Ping-pong; Feedback under the hand");
    // ── Reverb (REQ-aether-26) ── which room, how large, how long; Quality Full only
    r.click(world(*e, e->tileRect(AetherEditor::Reverb)));
    r.frame();
    assert(e->selected() == AetherEditor::Reverb && e->panelIn() < 1.0);
    r.settle();
    inside();
    r.click(world(*e, e->powerRect()));
    r.settle();
    const double at1s = e->tailAt(1.0, false);
    assert(get("reverb.on") == 1.0 && at1s > 0.0 && e->tailAt(0.0, false) == 0.0 && e->tailAt(1.0, true) < at1s); // the highs die sooner
    const size_t nq = r.sent.size();
    r.click(world(*e, e->segRect("reverb.quality", 0))); // asleep in Realtime
    r.settle();
    assert(r.sent.size() == nq);
    r.write(r.dir + "/aether-reverb.png");
    r.click(world(*e, e->segRect("reverb.type", 2)));
    r.frame();
    r.frame();
    assert(r.sent.back() == "set " + dv + ".reverb.type=2" && e->lit("reverb.type", 2) > 0.0 && e->lit("reverb.type", 2) < 1.0);
    r.settle();
    const double hall = e->tailAt(1.0, false);
    const artboard::Rect dck = world(*e, e->controlRect("reverb.decay"));
    r.drag(cx(dck), dck.y + 70.0, cx(dck), dck.y + 30.0, 6);
    r.settle();
    assert(get("reverb.decay") > 3.0 && e->tailAt(1.0, false) > 1.2 * hall);
    r.cmd("set " + dv + ".mode=full");
    r.settle();
    r.click(world(*e, e->segRect("reverb.quality", 0)));
    r.settle();
    assert(get("reverb.quality") == 0.0);
    r.write(r.dir + "/aether-reverb-hall.png");
    r.cmd("set " + dv + ".mode=realtime");
    r.settle();
    pass("Aether's Reverb (REQ-aether-26): its tile opens its panel; the tail drawn as long as it rings, its highs shorter; the type's row; Decay under the hand; Quality Full only");
    // back to the Gate: its panel again
    r.click(world(*e, e->tileRect(AetherEditor::Gate)));
    r.settle();
    assert(e->selected() == AetherEditor::Gate && e->controlRect("gate.threshold").w > 0.0 && e->controlRect("tune.amount").w == 0.0);
    pass("Aether's Tune (REQ-aether-18): its tile opens its panel, fading; key and scale stepped, wrapping; the notes light with the scale, eased; a note clicked is a custom scale in one line; the key's own stays; Voice, Keep formant, Tracking (Full only); the big knob and a slider; its own switch");
    pass("Aether (R-UI-39): its window the Rack, one size, no readings band; eleven tiles, the unbuilt take no click; the big knob dragged is `set` lines (one a frame at most) and stays put; a shell's value eases; Look-ahead is Full only; Full is one `set`, the delay reads 120 ms; a slider, the fader, the on/off switch, a double-click, the menu");
}

static void test_venturis_window_is_its_face()
{
    // R-UI-32 (user request 2026-12-05: "C3 nice, implement it add to solaris too"): Venturi's window is its face, C3 Tall —
    // the three numbers over the curve, four knobs under it, the side chain's high-pass, three switches; a number dragged is
    // ONE `set` line a step; the threshold handle dragged moves the threshold; a switch clicked toggles it; the side chain's
    // row brightens, eased; a double-click its default; the right button its parameter menu; no readings band above it
    using arstro::solaris_ui::VenturiEditor;
    sltest::Rig r("ui-venturi", 1440, 900);
    r.cmd("project new " + r.song("Comp") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");      // ch_2
    r.cmd("device add ch_2 --type venturi");
    r.settle();
    std::string dv;
    for (const auto &s : r.svc->model().strips)
        if (s.id == "ch_2")
            for (const auto &x : s.devices)
                if (x.type == "venturi") dv = x.id;
    assert(!dv.empty());
    auto &wl = r.app->project().windows();
    wl.openDevice(dv);
    r.settle();
    auto *p = wl.devicePanel(dv);
    VenturiEditor *e = p ? p->venturi() : nullptr;
    assert(e && wl.window("dev:" + dv)->width.value() >= VenturiEditor::kWidth && wl.window("dev:" + dv)->width.value() < 300.0);
    assert(wl.window("dev:" + dv)->title() == "Venturi by arstro \xE2\x80\x94 on Pulsar");
    assert(p->readingsH() == 0.0 && e->y.value() == p->headerH());
    auto get = [&](const std::string &param) {
        for (const auto &s : r.svc->model().strips)
            for (const auto &x : s.devices)
                if (x.id == dv)
                    for (const auto &pm : x.params)
                        if (pm.name == param) return pm.value;
        return -99.0;
    };
    // C3's order, top to bottom: numbers, the curve, the knobs, the side chain's row, the switches
    assert(e->numberRect(0).bottom() <= e->plotRect().y && e->plotRect().bottom() <= e->knobRect(0).y &&
           e->knobRect(0).bottom() <= e->scRect().y + 0.5 && e->scRect().bottom() <= e->switchRect(0).y && e->switchRect(0).bottom() <= VenturiEditor::kHeight);
    assert(e->knobRect(0).y == e->knobRect(3).y && e->knobRect(3).right() <= VenturiEditor::kWidth);
    r.write(r.dir + "/venturi.png");
    // the ratio's number dragged up: a higher ratio, one `set` line a step
    const artboard::Rect n1 = world(*e, e->numberRect(1));
    size_t n0 = r.sent.size();
    r.drag(cx(n1), cy(n1), cx(n1), cy(n1) - 40.0, 4);
    r.settle();
    bool line = false;
    for (size_t i = n0; i < r.sent.size(); ++i) line |= contains(r.sent[i], "set " + dv + ".ratio=");
    assert(line && get("ratio") > 4.0);
    // the threshold handle dragged left: a lower threshold; a shell's value eases there
    auto at = [&](artboard::Point q) { const auto w = world(*e, artboard::Rect{q.x, q.y, 0, 0}); return artboard::Point{w.x, w.y}; };
    const double t0 = get("threshold");
    const artboard::Point h = at(e->handlePoint(VenturiEditor::Threshold));
    r.drag(h.x, h.y, h.x - 30.0, 6);
    r.settle();
    assert(get("threshold") < t0 - 3.0);
    r.cmd("set " + dv + ".threshold=-6");
    r.frame();
    r.frame();
    const double mid = e->shown("threshold");
    assert(mid < -6.0 && mid > get("threshold") - 100.0 && mid != -6.0); // on its way
    r.settle();
    assert(std::fabs(e->shown("threshold") + 6.0) < 1e-9);
    // a knob (Attack) dragged up: a longer attack
    const artboard::Rect k0 = world(*e, e->knobRect(0));
    r.drag(cx(k0), cy(k0), cx(k0), cy(k0) - 30.0, 4);
    r.settle();
    assert(get("attack") > 10.0);
    // the Side chain switch: on; its row brightens, eased
    assert(e->scLit() < 0.5);
    r.click(world(*e, e->switchRect(1)));
    r.frame();
    r.frame();
    assert(get("sidechain") == 1.0 && e->scLit() > 0.35 && e->scLit() < 1.0);
    r.settle();
    assert(e->scLit() == 1.0 && e->switchLit(1) == 1.0);
    // a double-click on a knob: its default; the right button: its parameter menu
    r.click(cx(k0), cy(k0));
    r.click(cx(k0), cy(k0));
    r.settle();
    assert(get("attack") == 10.0);
    r.click(world(*e, e->knobRect(3)), 2);
    r.settle();
    bool automation = false;
    for (int i = 0; i < r.app->menu().itemCount(); ++i) automation |= r.app->menu().item(i).label == "Create Automation";
    assert(r.app->menu().isOpen() && automation);
    r.click(5.0, 890.0);
    r.settle();
    r.write(r.dir + "/venturi-after.png");
    pass("Venturi (R-UI-32): its window its face, C3 Tall, under 300 wide, no readings band; a number dragged is `set` lines; the threshold handle moves the threshold; a shell's value eases; a knob dragged; the Side chain switch lights its row, eased; a double-click its default; the right button its parameter menu");
}

static void test_entangles_window_is_its_face()
{
    // R-UI-31 (user request 2026-12-04: "option A good but make the UI smaller in width and put all knob to the left in 2
    // column, implement the vst3 and add to solaris"): Entangle's window is its face — six knobs in two columns on the left,
    // the decay field on the right; a knob dragged up is ONE `set` line a step; a handle dragged moves its parameter and the
    // field is drawn again from the values, eased; a double-click its default; the right button its parameter menu
    using arstro::solaris_ui::EntangleEditor;
    sltest::Rig r("ui-entangle", 1440, 900);
    r.cmd("project new " + r.song("Verb") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");      // ch_2
    r.cmd("device add ch_2 --type entangle");
    r.settle();
    std::string dv;
    for (const auto &s : r.svc->model().strips)
        if (s.id == "ch_2")
            for (const auto &x : s.devices)
                if (x.type == "entangle") dv = x.id;
    assert(!dv.empty());
    auto &wl = r.app->project().windows();
    wl.openDevice(dv);
    r.settle();
    auto *p = wl.devicePanel(dv);
    EntangleEditor *e = p ? p->entangle() : nullptr;
    assert(e && wl.window("dev:" + dv)->width.value() >= EntangleEditor::kWidth && wl.window("dev:" + dv)->width.value() < 800.0);
    assert(wl.window("dev:" + dv)->title() == "Entangle by arstro \xE2\x80\x94 on Pulsar");
    auto get = [&](const std::string &param) {
        for (const auto &s : r.svc->model().strips)
            for (const auto &x : s.devices)
                if (x.id == dv)
                    for (const auto &pm : x.params)
                        if (pm.name == param) return pm.value;
        return -99.0;
    };
    // the knobs: two columns, three rows, all left of the field
    for (int k = 0; k < EntangleEditor::kKnobs; ++k)
        assert(e->knobRect(k).right() <= e->fieldRect().x + 0.5 && (k % 2 == 0 ? e->knobRect(k).x < e->knobRect(k + 1).x : true));
    assert(e->knobRect(0).y == e->knobRect(1).y && e->knobRect(2).y > e->knobRect(0).y && e->knobRect(4).y > e->knobRect(2).y);
    const int rev0 = e->fieldRevision();
    r.write(r.dir + "/entangle.png");
    // a knob (Size) dragged up: its parameter up, one `set` line a step
    const artboard::Rect k0 = world(*e, e->knobRect(0));
    size_t n0 = r.sent.size();
    r.drag(cx(k0), cy(k0), cx(k0), cy(k0) - 40.0, 4);
    r.settle();
    bool line = false;
    for (size_t i = n0; i < r.sent.size(); ++i) line |= contains(r.sent[i], "set " + dv + ".size=");
    assert(line && get("size") > 60.0);
    // the decay handle dragged right: a longer decay; the field drawn again; a shell's value eases there
    auto at = [&](artboard::Point q) { const auto w = world(*e, artboard::Rect{q.x, q.y, 0, 0}); return artboard::Point{w.x, w.y}; };
    const double d0 = get("decay");
    const artboard::Point h = at(e->handlePoint(EntangleEditor::Decay));
    r.drag(h.x, h.y, h.x + 60.0, 6);
    r.settle();
    assert(get("decay") > d0 && e->fieldRevision() > rev0);
    r.cmd("set " + dv + ".decay=6");
    r.frame();
    r.frame();
    assert(e->shown("decay") > d0 && e->shown("decay") < 6.0); // on its way
    r.settle();
    assert(std::fabs(e->shown("decay") - 6.0) < 1e-9 && std::fabs(e->rt60(1000.0) - 6.0) / 6.0 < 0.1);
    // the damping handle dragged down: a lower damping frequency
    const double dm0 = get("damping");
    const artboard::Point dh = at(e->handlePoint(EntangleEditor::Damping));
    r.drag(dh.x, dh.y, dh.x, dh.y + 30.0, 4);
    r.settle();
    assert(get("damping") < dm0);
    // a double-click on a knob: its default; the right button: its parameter menu
    r.click(cx(k0), cy(k0));
    r.click(cx(k0), cy(k0));
    r.settle();
    assert(get("size") == 60.0);
    r.click(world(*e, e->knobRect(5)), 2);
    r.settle();
    bool automation = false;
    for (int i = 0; i < r.app->menu().itemCount(); ++i) automation |= r.app->menu().item(i).label == "Create Automation";
    assert(r.app->menu().isOpen() && automation);
    r.click(5.0, 890.0);
    r.settle();
    r.write(r.dir + "/entangle-after.png");
    pass("Entangle (R-UI-31): its window its face, under 800 wide — six knobs in two columns left of the decay field; a knob dragged is `set` lines; the decay handle lengthens the decay and the field is drawn again; a shell's value eases; the damping handle moves damping; a double-click its default; the right button its parameter menu");
}

static void test_prisms_window_is_its_face()
{
    // R-UI-29 (user request 2026-12-04: "Option D is nice, but add feature for kind of processing, iir or fir and if a
    // band is too low, expand the scale to twice … also show the output audio spectrum in the background"): Prism's
    // window is its face — a double-click lights the first band that is off, ONE `set` line; a dot dragged: its
    // frequency the pointer's, its gain the pointer's travel; past ±12 dB the scale opens to ±24, eased, and the gain
    // does not jump; the wheel its Q; what it hears and its shape picked beside it; IIR | FIR; a bound gain marked ƒ;
    // the output's spectrum behind the curve while it plays; the right button puts a band out
    using arstro::solaris_ui::PrismEditor;
    sltest::Rig r("ui-prism", 1440, 900);
    r.cmd("project new " + r.song("Prism") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");      // ch_2, dv_1, pt_1
    r.cmd("device add ch_2 --type prism");
    r.settle();
    std::string dv, pt;
    for (const auto &s : r.svc->model().strips)
        if (s.id == "ch_2")
            for (const auto &x : s.devices)
                if (x.type == "prism") dv = x.id;
    assert(!dv.empty());
    auto &wl = r.app->project().windows();
    wl.openDevice(dv);
    r.settle();
    auto *p = wl.devicePanel(dv);
    PrismEditor *e = p ? p->prism() : nullptr;
    assert(e && wl.window("dev:" + dv)->width.value() >= PrismEditor::kWidth);
    auto get = [&](const std::string &param) {
        for (const auto &s : r.svc->model().strips)
            for (const auto &x : s.devices)
                if (x.id == dv)
                    for (const auto &pm : x.params)
                        if (pm.name == param) return pm.value;
        return -99.0;
    };
    auto at = [&](double lx, double ly) { const auto w = world(*e, artboard::Rect{lx, ly, 0, 0}); return artboard::Point{w.x, w.y}; };
    auto dot = [&](int b) { const auto q = e->bandPoint(b); return at(q.x, q.y); };
    assert(e->litBands() == 0 && e->selected() == -1 && e->rangeDb() == 12.0 && e->spectrumLit() == 0.0);
    r.write(r.dir + "/prism-empty.png");
    // a double-click at 1 kHz, +6 dB: band 1 there — the first that is off — in ONE line; it grows in, never pops
    const artboard::Point c0 = at(e->xOf(1000.0), e->yOf(6.0));
    size_t n0 = r.sent.size();
    r.click(c0.x, c0.y);
    r.click(c0.x, c0.y);
    r.frame();
    r.frame();
    assert(e->lit(0) > 0.0 && e->lit(0) < 1.0); // mid-tween
    r.settle();
    bool one = false;
    for (size_t i = n0; i < r.sent.size(); ++i) one |= contains(r.sent[i], dv + ".band1.on=") && contains(r.sent[i], dv + ".band1.freq=") && contains(r.sent[i], dv + ".band1.gain=");
    assert(one && get("band1.on") == 1.0 && std::fabs(get("band1.freq") - 1000.0) < 15.0 && std::fabs(get("band1.gain") - 6.0) < 0.2 && get("band2.on") == 0.0);
    assert(e->selected() == 0 && e->lit(0) == 1.0 && e->litBands() == 1);
    assert(std::fabs(e->curveDb(false, get("band1.freq")) - get("band1.gain")) < 0.01 && std::fabs(e->curveDb(true, get("band1.freq")) - get("band1.gain")) < 0.01); // stereo: both
    // dragged left and up: its frequency is the pointer's, its gain the pointer's travel (40 px of a ±12 scale)
    artboard::Point d0 = dot(0);
    const double g0 = get("band1.gain"), perPx = 12.0 / (0.5 * e->plotRect().h - 14.0);
    const double x200 = at(e->xOf(200.0), 0).x;
    // taken 5 px under its centre: it does not jump to the pointer — it moves as far as the pointer does
    r.drag(d0.x, d0.y + 5.0, x200, d0.y - 35.0, 6, false);
    assert(std::fabs(dot(0).x - x200) < 1.0 && std::fabs(dot(0).y - (d0.y - 40.0)) < 1.0); // x the pointer's, y its travel
    r.app->pointer(2, x200, d0.y - 35.0, 0, r.now);
    r.settle();
    assert(std::fabs(get("band1.freq") - 200.0) < 3.0 && std::fabs(get("band1.gain") - (g0 + 40.0 * perPx)) < 0.05 && e->rangeDb() == 12.0);
    // dragged past +12 dB: the scale opens to ±24 — eased, caught mid-way — and the gain never jumps as it moves
    d0 = dot(0);
    r.drag(d0.x, d0.y, d0.x, d0.y - 60.0, 6, false);
    const double held = get("band1.gain");
    assert(held > 12.0);
    bool between = false;
    for (int k = 0; k < 40; ++k) { r.frame(); between |= e->rangeDb() > 12.5 && e->rangeDb() < 23.5; }
    assert(between && get("band1.gain") == held);
    r.app->pointer(2, d0.x, d0.y - 60.0, 0, r.now);
    r.settle();
    assert(e->rangeDb() == 24.0 && get("band1.gain") == held);
    r.write(r.dir + "/prism-wide.png");
    // a value set from a shell eases there; a dB inside ±12 the scale closes again
    r.cmd("set " + dv + ".band1.gain=5");
    r.frame();
    r.frame();
    assert(e->shownGain(0) > 5.0 && e->shownGain(0) < held && e->rangeDb() > 12.0); // on its way
    r.settle();
    assert(e->shownGain(0) == 5.0 && e->rangeDb() == 12.0);
    // the wheel on the dot: its Q — up narrows it
    d0 = dot(0);
    const double q0 = get("band1.q");
    r.app->wheel(d0.x, d0.y, 1.0, false, false, false);
    r.settle();
    const double q1 = get("band1.q");
    r.app->wheel(d0.x, d0.y, -2.0, false, false, false);
    r.settle();
    assert(q1 != q0 && (get("band1.q") - q1) * (q1 - q0) < 0.0);
    // beside the plot: it hears the SIDE — the mid's curve lets go of it, eased; its shape a low shelf
    r.click(world(*e, e->hearsRect(2)));
    r.frame();
    r.frame();
    const double f = get("band1.freq");
    assert(get("band1.hears") == 2.0 && e->curveDb(false, f) > 0.05 && e->curveDb(false, f) < 4.95); // the mid on its way down
    r.settle();
    assert(std::fabs(e->curveDb(false, f)) < 1e-6 && std::fabs(e->curveDb(true, f) - 5.0) < 0.01);
    r.click(world(*e, e->shapeRect(1)));
    r.settle();
    assert(get("band1.shape") == 1.0 && sentLine(r, "set " + dv + ".band1.shape=1"));
    // IIR | FIR: one line; the fill crosses, eased
    assert(get("mode") == 0.0 && e->modeLit(0) == 1.0);
    r.click(world(*e, e->modeRect(1)));
    r.frame();
    r.frame();
    assert(get("mode") == 1.0 && e->modeLit(1) > 0.0 && e->modeLit(1) < 1.0);
    r.settle();
    assert(e->modeLit(1) == 1.0 && sentLine(r, "set " + dv + ".mode=1"));
    // a second band by a double-click: band 2; its gain bound to a formula — ƒ beside its dot and in its addresses
    const artboard::Point c1 = at(e->xOf(3000.0), e->yOf(-4.0));
    r.click(c1.x, c1.y);
    r.click(c1.x, c1.y);
    r.settle();
    assert(get("band2.on") == 1.0 && e->selected() == 1 && e->litBands() == 2);
    r.cmd("set " + dv + ".band2.gain==0-3");
    r.settle();
    bool mark = false, address = false, formula = false;
    for (const auto &w : r.wordsOf(*e))
    {
        mark |= w.text == "\xC6\x92";
        address |= w.text == dv + ".band2.gain";
        formula |= contains(w.text, "0-3");
    }
    assert(mark && address && formula && std::fabs(e->shownGain(1) + 3.0) < 1e-9 && get("band2.gain") != -3.0); // drawn where the formula puts it
    r.frame(); // wordsOf painted the face at the origin: a clean frame before the picture
    bool header = false; // R-UI-30: the panel's header names it arstro's, on its strip — words, not a template
    for (const auto &w : r.wordsOf(*p)) header |= w.text == "Prism by arstro \xC2\xB7 on Pulsar";
    r.frame();
    assert(header);
    r.write(r.dir + "/prism.png");
    // a value right-clicked: its parameter's menu — the shared one (R-WIN-3). Band 2's bound gain offers Clear Binding,
    // which is ONE line; the mode's (a choice) offers no formula
    auto &menu = r.app->menu();
    auto itemAt = [&](const std::string &label) {
        for (int i = 0; i < menu.itemCount(); ++i)
            if (menu.item(i).label == label) return i;
        return -1;
    };
    auto mid = [](const artboard::Rect &q) { return artboard::Point{q.x + 0.5 * q.w, q.y + 0.5 * q.h}; };
    assert(e->paramAt(mid(e->valueRect("gain"))) == "band2.gain" && e->paramAt(mid(e->addressRect(0))) == "band2.freq" && e->paramAt(mid(e->modeRect(1))) == "mode");
    r.click(world(*e, e->valueRect("gain")), 2);
    r.settle();
    assert(menu.isOpen() && itemAt("Create Automation") >= 0 && itemAt("Formula\xE2\x80\xA6") >= 0 && itemAt("Copy Address") >= 0);
    r.write(r.dir + "/prism-menu.png");
    const int clear = itemAt("Clear Binding");
    assert(clear >= 0);
    r.click(menu.itemRect(clear));
    r.settle();
    assert(!menu.isOpen() && sentLine(r, "bind clear " + dv + ".band2.gain"));
    r.click(world(*e, e->valueRect("q")), 2);
    r.settle();
    const int reset = itemAt("Reset to Default");
    assert(menu.isOpen() && reset >= 0);
    r.click(menu.itemRect(reset));
    r.settle();
    assert(sentLine(r, "set " + dv + ".band2.q=0.7071") && std::fabs(get("band2.q") - 0.7071) < 1e-9);
    r.click(world(*e, e->valueRect("shape")), 2);
    r.settle();
    assert(menu.isOpen() && itemAt("Formula\xE2\x80\xA6") < 0 && itemAt("Reset to Default") >= 0); // a choice: no formula
    r.click(5.0, 890.0);
    r.settle();
    r.click(world(*e, e->modeRect(0)), 2);
    r.settle();
    assert(menu.isOpen() && itemAt("Copy Address") >= 0);
    r.click(5.0, 890.0);
    r.settle();
    assert(!menu.isOpen() && get("band2.on") == 1.0); // a menu dismissed: nothing changed, the band still there
    r.cmd("set " + dv + ".band2.gain==0-3");                 // bound again, for what follows
    r.settle();
    // while it plays: what comes out is drawn behind the curve — it rises, eased; stopped, it sinks away
    r.cmd("notes add pt_1 \"C3@0:4 E3@0:4 G3@0:4\"");
    r.cmd("transport play");
    bool rising = false, heard = false;
    for (int k = 0; k < 200 && !heard; ++k)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        r.frame();
        rising |= e->spectrumLit() > 0.0 && e->spectrumLit() < 1.0;
        double top = -200.0;
        for (int i = 0; i < PrismEditor::kSpectrum; ++i) top = std::max(top, e->spectrumShown(i));
        heard = e->spectrumLit() == 1.0 && top > -60.0;
    }
    assert(rising && heard);
    r.write(r.dir + "/prism-playing.png");
    r.cmd("transport stop");
    r.pump(1500.0);
    assert(e->spectrumLit() == 0.0);
    // the right button on a dot: that band out — it shrinks away, eased; the other stays
    const artboard::Point d1 = dot(1);
    r.click(d1.x, d1.y, 2);
    r.frame();
    r.frame();
    assert(get("band2.on") == 0.0 && e->lit(1) > 0.0 && e->lit(1) < 1.0);
    r.settle();
    assert(e->lit(1) == 0.0 && e->litBands() == 1 && e->selected() == -1 && get("band1.on") == 1.0);
    // Remove, beside the plot: the chosen band out
    const artboard::Point d2 = dot(0);
    r.click(d2.x, d2.y);
    r.settle();
    assert(e->selected() == 0);
    r.click(world(*e, e->removeRect()));
    r.settle();
    assert(get("band1.on") == 0.0 && e->litBands() == 0 && e->selected() == -1);
    pass("Prism (R-UI-29): its window its face — a double-click lights the first band off in one line (grown in); a dot dragged: frequency the pointer's, gain its travel; past +12 dB the scale opens to ±24 eased and the gain holds; a shell's value eases, the scale closes; the wheel its Q; hears and shape beside it (the mid's curve lets go, eased); IIR | FIR; a bound gain marked ƒ with its address; a value right-clicked opens its parameter menu (Clear Binding, Reset to Default, no formula for a choice); the output's spectrum while it plays; the right button and Remove put a band out");
}

static void test_true_positions_window_is_the_plugins_face()
{
    // R-UI-28 (user request 2026-12-04: "bring it to arstro and solaris using artboard … the style of it is
    // GyrusSpaceJuceComponent"): True Position in Solaris's "+ Effect" menu; its window the user's plugin's face — the
    // cube pad, the room's sliders, the knobs, Keep gain — each gesture `set` lines of its parameters; a value set from a
    // shell eases there
    using arstro::solaris_ui::TruePositionEditor;
    sltest::Rig r("ui-truepos", 1440, 900);
    r.cmd("project new " + r.song("Room") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");      // ch_2, dv_1
    r.settle();
    // the dock's "+ Effect" offers it — the registry's one effect
    auto &d = r.app->project().dock();
    r.click(world(d, d.chipRect("ch_2", 1)));
    r.settle();
    auto &menu = r.app->menu();
    int at = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "True Position") at = i;
    assert(menu.isOpen() && at >= 0);
    r.click(menu.itemRect(at));
    r.settle();
    assert(sentLine(r, "device add ch_2 --type trueposition"));
    std::string dv;
    for (const auto &s : r.svc->model().strips)
        if (s.id == "ch_2")
            for (const auto &x : s.devices)
                if (x.type == "trueposition") dv = x.id;
    assert(!dv.empty());
    auto &wl = r.app->project().windows();
    wl.openDevice(dv);
    r.settle();
    auto *p = wl.devicePanel(dv);
    TruePositionEditor *e = p ? p->position() : nullptr;
    assert(e && wl.window("dev:" + dv)->width.value() >= TruePositionEditor::kWidth);
    auto get = [&](const std::string &param) {
        for (const auto &s : r.svc->model().strips)
            for (const auto &x : s.devices)
                if (x.id == dv)
                    for (const auto &pm : x.params)
                        if (pm.name == param) return pm.value;
        return -99.0;
    };
    // the defaults, as the plugin's: a 2 m room, the source at 0.6 each way — the white dot where the cube puts it
    const auto s0 = e->sourcePoint(), w0 = e->project(0.6, 0.6, 0.6);
    assert(std::fabs(s0.x - w0.x) < 1e-6 && std::fabs(s0.y - w0.y) < 1e-6);
    r.write(r.dir + "/true-position.png");
    // the pad: dragged left and down, the source follows the pointer exactly — ONE `set` line a step, x and y together
    const artboard::Rect pad = world(*e, e->padRect());
    auto dot = [&] { const auto w = world(*e, artboard::Rect{e->sourcePoint().x, e->sourcePoint().y, 0, 0}); return artboard::Point{w.x, w.y}; };
    const artboard::Point sp = dot();
    const size_t n0 = r.sent.size();
    r.drag(sp.x, sp.y, sp.x - 60.0, sp.y + 40.0, 6, false);
    const auto held = dot();
    assert(std::fabs(held.x - (sp.x - 60.0)) < 1.0 && std::fabs(held.y - (sp.y + 40.0)) < 1.0); // the dot is the pointer's
    r.app->pointer(2, sp.x - 60.0, sp.y + 40.0, 0, r.now);
    r.settle();
    bool both = false;
    for (size_t i = n0; i < r.sent.size(); ++i) both |= contains(r.sent[i], dv + ".source.x=") && contains(r.sent[i], dv + ".source.y=");
    assert(both && get("source.x") < 0.6 && get("source.y") < 0.6 && std::fabs(get("source.z") - 0.6) < 1e-9);
    // Shift: back and front
    const double z0 = get("source.z");
    const auto sp2 = dot();
    r.drag(sp2.x, sp2.y, sp2.x + 30.0, sp2.y - 30.0, 4, true, true);
    r.settle();
    assert(get("source.z") > z0);
    (void)pad;
    // a room slider: the width dragged to the right; its thumb follows, the cube grows wide
    const artboard::Rect th = world(*e, e->sizeThumb(0)), tr = world(*e, e->sizeRect(0));
    r.drag(cx(th), cy(th), cx(th) + 0.25 * tr.w, cy(th), 6);
    r.settle();
    assert(get("room.x") > 10.0 && get("room.y") == 2.0);
    // a knob: dragged up, the reverb turns up; double-clicked, its default
    const artboard::Rect k = world(*e, e->knobRect(TruePositionEditor::Reverb));
    r.drag(cx(k), cy(k), cx(k), cy(k) - 40.0, 4);
    r.settle();
    assert(get("reverb.mix") > 0.65);
    r.app->pointer(1, cx(k), cy(k), 0, r.now);
    r.app->pointer(0, cx(k), cy(k), 0, r.now);
    r.app->pointer(2, cx(k), cy(k), 0, r.now + 20.0);
    r.app->pointer(0, cx(k), cy(k), 0, r.now + 60.0);
    r.app->pointer(2, cx(k), cy(k), 0, r.now + 80.0);
    r.settle();
    assert(std::fabs(get("reverb.mix") - 0.5) < 1e-9);
    // Keep gain: one click, on — its words light orange, eased (caught on the way)
    r.click(world(*e, e->keepGainRect()));
    r.frame();
    r.frame();
    assert(get("keepgain") == 1.0 && e->keepGainLit() > 0.0 && e->keepGainLit() < 1.0);
    r.settle();
    assert(e->keepGainLit() == 1.0);
    // a value set from a shell (an agent, undo) EASES there — never a jump
    r.cmd("set " + dv + ".cut.low=2000");
    r.frame();
    r.frame();
    const double mid = e->shown("cut.low");
    assert(mid > 200.0 && mid < 2000.0);
    r.settle();
    assert(std::fabs(e->shown("cut.low") - 2000.0) < 1e-6);
    r.write(r.dir + "/true-position-moved.png");
    pass("True Position (R-UI-28): in the dock's + Effect menu; its window the plugin's face — the source dot where the cube puts it, dragged (Shift: back / front) as `set` lines of its parameters, the room's width by its slider, a knob turned and double-clicked home, Keep gain lit (eased); a shell's value eases there");
}

static void test_drum_factorys_window_draws_through_the_grammar()
{
    // R-INST-15, R-UI-24 in Solaris's window: Drum Factory's own face; the sound it draws is the service's; a kick
    // clicked is ONE `device draw` line, kept as a file beside the song, undone as one; Ctrl+wheel zooms there too
    using arstro::solaris_ui::DrumFactoryEditor;
    sltest::Rig r("ui-drum", 1440, 900);
    r.cmd("project new " + r.song("Drums") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4"); // ch_2, dv_1
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openDevice("dv_1");
    r.settle();
    auto *p = wl.devicePanel("dv_1");
    DrumFactoryEditor *d = p ? p->drum() : nullptr;
    assert(d && d->working().size() == 43200 && d->root() == 33);   // the device's own first kick, 0.9 s at 48 kHz, on A1
    assert(wl.window("dev:dv_1")->width.value() >= DrumFactoryEditor::kWidth);
    const size_t n0 = r.sent.size();
    r.click(world(*d, d->kickRect(1)));
    r.settle();
    int draws = 0;
    for (size_t k = n0; k < r.sent.size(); ++k) draws += r.sent[k].rfind("device draw dv_1 --data ", 0) == 0 ? 1 : 0;
    std::string file;
    for (const auto &st : r.svc->model().strips)
        for (const auto &dv : st.devices)
            if (dv.id == "dv_1") file = dv.sample;
    assert(draws == 1 && file.find("Drums-dv_1-drawn-1.wav") != std::string::npos);
    assert(d->root() == 36 && d->working().size() == 15840);        // Punchy House, 330 ms, on C2 — read back from its file
    // one undo: the sound and the root it came with, both back
    r.cmd("undo");
    r.settle();
    assert(d->root() == 33 && d->working().size() == 43200 && d->waveAmount() == 1.0);
    // Ctrl+wheel through the App zooms at the pointer; the wheel alone moves along
    const artboard::Rect w = world(*d, d->waveRect());
    const double span = d->viewSpan();
    r.app->wheel(w.x + w.w * 0.5, w.y + 40.0, 2.0, true, false, false);
    r.frame();
    assert(std::fabs(d->viewSpan() - span / 1.5625) < 1e-6);
    pass("Drum Factory in Solaris (R-INST-15, R-UI-24): its own face; the device's sound drawn; a kick clicked is ONE `device draw` line kept beside the song and read back; one undo restores sound and root; Ctrl+wheel zooms");
}

static void test_pulsars_window_is_the_standalones()
{
    // R-UI-25 (user request 2026-12-03: "apply exact standalone pulsar and drum factory to solaris, maybe make solaris use
    // same pulsar and drum factory source"): Pulsar's window is the standalone's own code — the face whole, its deck of
    // wheels and keys under it, the nameplate's presets with Init, Save and Save As; each act one line of the grammar
    sltest::Rig r("ui-pulsarwin", 1440, 1000);
    r.cmd("project new " + r.song("PulsarWin") + ".slp --bpm 128");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                // ch_2, dv_1
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openDevice("dv_1");
    r.settle();
    auto &p = *wl.devicePanel("dv_1");
    auto *deck = p.pulsarDeck();
    assert(deck && p.headerH() == 0.0 && deck->presetName() == "Init");
    // R-UI-26: one size — no corner to resize it by; short enough for a laptop (the second row no taller than it needs)
    assert(wl.window("dev:dv_1")->fixedSize() && wl.window("dev:dv_1")->height.value() < 720.0);
    const artboard::Rect win = world(p, artboard::Rect{0, 0, p.width.value(), p.height.value()});
    const artboard::Rect k60 = world(p, deck->keyRect(60));
    assert(k60.w > 0.0 && k60.bottom() <= win.bottom() + 0.5);               // the keybed in the window, under the face
    // a key: held, the note heard through the strip; let go, released
    const size_t mark = r.sent.size();
    r.app->pointer(0, cx(k60), k60.bottom() - 6.0, 0, r.now);
    r.frame();
    assert(deck->held(60) && r.sent.size() > mark && r.sent.back().rfind("note preview ch_2 60 --vel ", 0) == 0 && contains(r.sent.back(), "--length 16"));
    r.app->pointer(2, cx(k60), k60.bottom() - 6.0, 0, r.now);
    r.frame();
    assert(!deck->held(60) && r.sent.back() == "note release ch_2");
    // the status line: the song's tempo
    // Init: the default, first — loaded, every value the registry's
    r.cmd("set dv_1.filter.cutoff=900");
    r.settle();
    assert(deck->loadPreset(0) && sentLine(r, "preset load dv_1 \"Init\"") && r.svc->project()->rack("ch_2")->devices[0].params.empty());
    // Save on Init: a name asked (the rename field), ONE `preset save`
    r.click(world(p, deck->saveRect(0)));
    r.settle();
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "Glow";
    for (int k = 0; k < 12; ++k) r.key(8);
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(sentLine(r, "preset save dv_1 \"Glow\"") && deck->presetName() == "Glow");
    r.write("pulsar-in-solaris");
    pass("Pulsar's window is the standalone's (R-UI-25): no header, its face and deck; a key held is `note preview … --length 16`, let go `note release`; Init loads the defaults in one line; Save on Init asks a name and saves it in one line");
}

static void test_pulsars_face_is_a_machine()
{
    // R-UI-19 in Solaris's window: Pulsar's face is the same generated panel — every gesture still ONE line — drawn as
    // hardware, in a window that opens with room for it
    sltest::Rig r("ui-machine", 1440, 900);
    r.cmd("project new " + r.song("Machine") + ".slp --bpm 150");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                // ch_2, dv_1
    r.settle();
    auto &wl = r.app->project().windows();
    using Face = arstro::solaris_ui::AnalogFace;
    wl.openDevice("dv_1");
    r.settle();
    auto &p = *wl.devicePanel("dv_1");
    auto *f = p.face();
    assert(f && f->hardware() && f->brand == "Pulsar" && f->sectionCount() == 39 && f->pageCount() == 4);
    assert(wl.window("dev:dv_1")->width.value() >= 1100.0);                  // a machine's width
    assert(f->sectionRect(0).x == Face::kPad + Face::kCheekW && f->sectionRect(0).y + f->scroll == Face::kPad + Face::kBrandH);
    // a knob is the pointer's while held, and each step that moved it one line
    p.reveal("filter.cutoff");
    r.settle();
    const artboard::Rect cut = world(*f, f->dialRect(f->controlIndex("filter.cutoff")));
    const size_t n = r.sent.size();
    r.drag(cx(cut), cy(cut), cx(cut), cy(cut) + 40.0, 4);
    r.settle();
    assert(r.sent.size() > n && contains(r.sent.back(), "set dv_1.filter.cutoff="));
    double cutoff = 0.0;
    for (const auto &st : r.svc->model().strips)
        for (const auto &d : st.devices)
            if (d.id == "dv_1")
                for (const auto &pm : d.params)
                    if (pm.name == "filter.cutoff") cutoff = pm.value;
    assert(cutoff < 20000.0 && cutoff > 20.0);
    // R-UI-20: a tab is the view's — no line — and its page fades in; a `reveal` brings a parameter's page
    const size_t before = r.sent.size();
    r.click(world(*f, f->tabRect(2)));
    r.frame();
    r.frame();
    assert(f->page() == 2 && f->pageAmount() < 1.0 && r.sent.size() == before);
    r.settle();
    assert(f->pageAmount() == 1.0 && f->sectionRect(0).w <= 0.0);
    // a selector's step is one line — and a name with a space goes quoted, so the grammar takes it (D-31).
    // (LFO 2 is the second tab of the LFOs' stack on Main: `reveal` brings its page AND its tab — R-UI-22)
    p.reveal("lfo2.sync");
    r.settle();
    const int sync = f->controlIndex("lfo2.sync");
    assert(f->isSelector(sync) && f->page() == 0 && f->stepRect(sync, 1).w > 0.0);
    r.click(world(*f, f->stepRect(sync, 1)));
    r.settle();
    assert(sentLine(r, "set dv_1.lfo2.sync=\"4 bars\"") && f->valueText("lfo2.sync") == "4 bars");
    // a slot's key: one line; its lamp slides there — caught on its way
    p.reveal("reverb.on");
    r.settle();
    assert(f->page() == 3);
    // R-UI-22 in Solaris's grammar: Env 1's badge dragged onto the resonance is ONE line of three assignments
    p.reveal("filter.res");
    r.settle();
    int env1 = -1;
    for (int k = 0; k < f->sectionCount(); ++k)
        if (f->sectionPrefix(k) == "env1") env1 = k;
    const artboard::Rect badge = world(*f, f->sourceRect(env1)), resKnob = world(*f, f->dialRect(f->controlIndex("filter.res")));
    const size_t lines = r.sent.size();
    r.drag(cx(badge), cy(badge), cx(resKnob), cy(resKnob), 6);
    r.settle();
    assert(r.sent.size() == lines + 1 && sentLine(r, "set dv_1.mod1.source=\"env 1\" dv_1.mod1.dest=filter.res dv_1.mod1.amount=0.5"));
    assert(f->modSlotOf("filter.res") == 1 && f->valueText("mod1.source") == "env 1");
    p.reveal("reverb.on"); // back to the rack for its key
    r.settle();
    r.click(world(*f, f->keyRect(f->controlIndex("reverb.on"), 1)));
    r.frame();
    r.frame();
    assert(sentLine(r, "set dv_1.reverb.on=on") && f->lightLive("reverb.on") > 0.0 && f->lightLive("reverb.on") < 1.0);
    r.settle();
    assert(f->lightLive("reverb.on") == 1.0);
    // a shell's change turns a rack knob there, eased
    const double mix0 = f->turnLive("reverb.mix");
    r.cmd("set dv_1.reverb.mix=0.9");
    r.frame();
    r.frame();
    assert(f->turnLive("reverb.mix") > mix0 && f->turnLive("reverb.mix") < 0.9);
    r.settle();
    assert(std::fabs(f->turnLive("reverb.mix") - 0.9) < 1e-9);
    pass("Pulsar's face is a machine (R-UI-19): hardware between its cheeks under its nameplate, in a window 1100+ wide; a knob dragged and a rack key clicked are one line each; a lamp and a shell's change caught mid-tween");
}

static void test_an_instruments_face_is_an_analog_panel()
{
    // R-UI-12 in Solaris's window: modules titled by the registry, knobs and switches, screens; every value eased; the
    // parameter menu on a knob; a bound knob names its binding and takes no drag; the modules wrap; an effect keeps its list
    sltest::Rig r("ui-face", 1440, 900);
    r.cmd("project new " + r.song("Face") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                 // ch_2, dv_1
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openDevice("dv_1");
    r.settle();
    auto &p = *wl.devicePanel("dv_1");
    auto *f = p.face();
    assert(f && f->sectionCount() > 0);
    assert(wl.window("dev:dv_1")->width.value() >= 800.0);                   // opened wide enough for its modules
    // a shell's change turns the knob there — caught mid-turn — and lights it
    const double res0 = f->turnLive("filter.res");
    r.cmd("set dv_1.filter.res=0.9");
    r.frame();
    r.frame();
    assert(f->turnLive("filter.res") > res0 && f->turnLive("filter.res") < 0.9);
    r.settle();
    assert(std::fabs(f->turnLive("filter.res") - 0.9) < 1e-9 && f->litAmount("filter.res") == 1.0);
    // the wave's selector (R-UI-35: shapes, then tables — too many for keys): a step is the next choice — one line; the
    // light slides there
    const int wi = f->controlIndex("osc1.wave");
    assert(f->isSelector(wi));
    r.click(world(*f, f->stepRect(wi, 1)));                                     // pulse (saw · pulse · triangle · sine · the tables)
    r.settle();
    assert(sentLine(r, "set dv_1.osc1.wave=pulse"));
    r.click(world(*f, f->stepRect(wi, 1)));                                     // triangle
    r.frame();
    r.frame();
    assert(sentLine(r, "set dv_1.osc1.wave=triangle") && f->lightLive("osc1.wave") > 1.0 && f->lightLive("osc1.wave") < 2.0);
    r.settle();
    assert(f->lightLive("osc1.wave") == 2.0 && f->valueText("osc1.wave") == "triangle");
    // a knob double-clicked: its default — scrolled into view first, as a hand would
    r.cmd("set dv_1.volume=-3");
    wl.devicePanel("dv_1")->reveal("volume");
    r.settle();
    const artboard::Rect vol = world(*f, f->dialRect(f->controlIndex("volume")));
    r.click(cx(vol), cy(vol));
    r.click(cx(vol), cy(vol));
    r.settle();
    // (the face's control order is its modules', not the registry's: the parameter is found by name)
    double volume = 0.0;
    for (const auto &pm : r.svc->model().strips[0].devices[0].params)
        if (pm.name == "volume") volume = pm.value;
    assert(sentLine(r, "set dv_1.volume=-12") && volume == -12.0);
    // its menu on a right-click (R-WIN-3): Create Automation binds it (its page brought first: Pulsar's face has four)
    p.reveal("filter.cutoff");
    r.settle();
    const artboard::Rect cut = world(*f, f->dialRect(f->controlIndex("filter.cutoff")));
    r.click(cx(cut), cy(cut), 2);
    r.settle();
    auto &menu = r.app->menu();
    int create = -1;
    for (int k = 0; k < menu.itemCount(); ++k)
        if (menu.item(k).label == "Create Automation") create = k;
    assert(menu.isOpen() && create >= 0);
    r.click(menu.itemRect(create));
    r.settle();
    // bound: it names its binding under its knob and takes no drag (its menu clears it)
    assert(contains(f->valueText("filter.cutoff"), "au_1"));
    const size_t n = r.sent.size();
    r.drag(cx(cut), cy(cut), cx(cut), cy(cut) - 40.0, 5);
    r.settle();
    assert(r.sent.size() == n);
    pass("an instrument's window is its analog face (Pulsar's): a shell's change turns a knob (mid-turn) and lights it; a key slides its light; a double-click is the default; the menu binds a knob, which then names its binding and takes no drag (R-UI-12)");
}

static void test_instrument_drop_and_clip_drag()
{
    sltest::Rig r("ui-drop", 1280, 800);
    r.cmd("project new " + r.song("Drop") + ".slp --bpm 120");
    r.cmd("lane add Beats");
    r.cmd("lane add Bass");
    r.settle();
    auto &b = r.app->project().browser();
    auto &tl = r.app->project().timeline();
    r.click(world(b, b.tabRect(1)));
    r.settle();
    int drums = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).value == "drumfactory") drums = i;
    const artboard::Rect from = world(b, b.rowRect(drums));
    const artboard::Rect lane0 = world(tl, tl.rowRect(0));
    r.drag(cx(from), cy(from), world(tl, artboard::Rect{tl.beatToX(2.0), 0, 0, 0}).x + 2.0, cy(lane0));
    r.settle();
    assert(sentLine(r, "clip add --instrument drumfactory --at 2 --length 4 --lane ln_1"));   // one drop, one line (R-BROWSE-3)
    assert(!sentLine(r, "strip add --kind instrument --instrument drumfactory"));
    bool made = false;
    for (const auto &st : r.svc->model().strips) made |= st.id == r.svc->model().clips[0].track && st.kind == "instrument";
    assert(made);
    // drag that clip: +2 beats, down a lane — it follows the pointer exactly, then `clip move`
    const artboard::Rect c0 = world(tl, tl.clipRect("ac_1"));
    const artboard::Rect lane1 = world(tl, tl.rowRect(1));
    const double dx = 2.0 * tl.pxPerBeat();
    r.drag(c0.x + 10.0, cy(c0), c0.x + 10.0 + dx, cy(lane1), 8, false);
    const artboard::Rect mid = world(tl, tl.clipRect("ac_1"));
    assert(std::fabs(mid.x - (c0.x + dx)) < 1.0 && std::fabs(cy(mid) - cy(lane1)) < 1.0);
    r.app->pointer(2, c0.x + 10.0 + dx, cy(lane1), 0, r.now);
    r.settle();
    assert(sentLine(r, "clip move ac_1 --at 4 --lane ln_2"));
    assert(r.svc->model().clips[0].at == 4.0 && r.svc->model().clips[0].lane == "ln_2");
    const artboard::Rect after = world(tl, tl.clipRect("ac_1"));
    assert(std::fabs(after.x - mid.x) < 1.0);                           // where it was dropped: nothing jumps
    // R-LANE-1: a lane moved from a shell (`lane move`) slides to its row with its clips — caught mid-tween
    const double row1 = cy(world(tl, tl.clipRect("ac_1")));
    r.cmd("lane move ln_2 --to 0");
    r.frame();
    r.frame();
    const double moving = cy(world(tl, tl.clipRect("ac_1")));
    r.settle();
    const double row0 = cy(world(tl, tl.clipRect("ac_1")));
    assert(row0 < row1 - 1.0 && moving < row1 - 0.01 && moving > row0 + 0.01);
    assert(r.svc->model().lanes[0].id == "ln_2" && r.svc->model().lanes[0].order == 0);
    pass("An instrument dropped on a lane is ONE `clip add --instrument` — a strip and its clip; a clip dragged follows the pointer and lands as `clip move`; a lane moved slides with its clips");
}

static void test_lists_travel_when_the_song_changes_shape()
{
    sltest::Rig r("ui-travel", 1280, 800);
    r.cmd("project new " + r.song("Travel") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");
    r.settle();
    auto &b = r.app->project().browser();
    auto &tl = r.app->project().timeline();
    assert(tl.clipAlpha("ac_1") == 1.0);                 // there when the song opened: placed, not faded in
    // a clip arriving from a shell fades in: the first frame it shows, it is not yet whole
    r.cmd("clip add --instrument pulsar --at 4 --length 4");
    double first = 0;
    for (int k = 0; k < 20 && first == 0; ++k) { r.frame(); first = tl.clipAlpha("ac_2"); }
    assert(first > 0.0 && first < 1.0);
    r.settle();
    assert(tl.clipAlpha("ac_2") == 1.0);
    // a clip moved from a shell EASES there
    const double x0 = tl.clipRect("ac_1").x;
    r.cmd("clip move ac_1 --at 8");
    r.frame();
    r.frame();
    const double xm = tl.clipRect("ac_1").x;
    r.settle();
    const double x1 = tl.clipRect("ac_1").x;
    assert(x1 > x0 && xm > x0 && xm < x1);
    // a strip's colour set from a shell: its clips CROSS-FADE to it
    r.cmd("set ch_2.colour=7");
    r.frame();
    r.frame();
    assert(tl.clipHueAmount("ac_1") > 0.0 && tl.clipHueAmount("ac_1") < 1.0);
    r.settle();
    assert(tl.clipHueAmount("ac_1") == 1.0);
    // a lane removed above: the one below SLIDES up; the removed clip fades where it was and takes no input
    const double y0 = tl.rowRect(1).y;
    r.cmd("lane delete ln_1 --with-clips");
    r.frame();
    r.frame();
    const double ym = tl.rowRect(0).y, ghost = tl.clipAlpha("ac_1");
    assert(tl.clipRect("ac_1").w == 0.0 && ghost > 0.0 && ghost < 1.0);
    r.settle();
    const double y1 = tl.rowRect(0).y;
    assert(ym < y0 && ym > y1 && tl.clipAlpha("ac_1") == 0.0);
    // the browser: a tab switched CROSS-FADES its list (from Samples — with no sample folder it opened on Instruments, R-UI-16)
    b.setTab(0);
    r.settle();
    r.click(world(b, b.tabRect(1)));
    double fa = 0;
    for (int k = 0; k < 20 && fa == 0; ++k) { r.frame(); fa = b.rowAlpha(1); }
    assert(fa > 0.0 && fa < 1.0);
    r.settle();
    assert(b.rowAlpha(1) == 1.0);
    pass("Lists travel (§1): a clip from a shell fades in, a `clip move` eases, a lane removed slides the next up, a tab cross-fades");
}

static void test_an_instrument_track_is_armed_from_its_header()
{
    // R-MIDI-2: an instrument track's header has an arm button — ONE `strip arm` line; it lights red, eased; again, disarmed
    sltest::Rig r("ui-arm", 1280, 800);
    r.cmd("project new " + r.song("Arm") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");     // ch_2 on its own track
    r.settle();
    auto &tl = r.app->project().timeline();
    int row = -1;
    for (int i = 0; i < tl.rowCount(); ++i)
        if (tl.rowTrack(i) == "ch_2") row = i;
    assert(row >= 0 && tl.armRect(row).w > 0.0 && tl.armAmount("ch_2") == 0.0);
    r.click(world(tl, tl.armRect(row)));
    assert(r.sent.back() == "strip arm ch_2" && r.svc->model().armed == "ch_2");
    r.frame();
    r.frame();
    assert(tl.armAmount("ch_2") > 0.0 && tl.armAmount("ch_2") < 1.0); // it lights, eased
    r.settle();
    assert(tl.armAmount("ch_2") == 1.0);
    r.click(world(tl, tl.armRect(row)));
    assert(r.sent.back() == "strip arm none" && r.svc->model().armed.empty());
    r.settle();
    assert(tl.armAmount("ch_2") == 0.0);
    // the plain rows have none
    for (int i = 0; i < tl.rowCount(); ++i)
        if (tl.rowTrack(i).empty()) assert(tl.armRect(i).w == 0.0);
    // Record, beside Play: nothing armed — refused, the toast says what to do
    auto &bar = r.app->project().bar();
    using arstro::solaris_ui::SongBar;
    r.click(world(bar, bar.hitRect(SongBar::kRecord)));
    r.settle();
    assert(r.sent.back() == "transport record" && contains(r.app->toastText(), "arm a strip first"));
    // armed: recording, lit red (eased); again, the stop that lands the take
    r.click(world(tl, tl.armRect(row)));
    r.settle();
    r.click(world(bar, bar.hitRect(SongBar::kRecord)));
    assert(r.sent.back() == "transport record" && r.svc->model().transport.recording);
    r.frame();
    r.frame();
    assert(bar.recordAmount() > 0.0 && bar.recordAmount() < 1.0);
    r.settle();
    assert(bar.recordAmount() == 1.0);
    r.click(world(bar, bar.hitRect(SongBar::kRecord)));
    assert(r.sent.back() == "transport stop" && !r.svc->model().transport.recording);
    r.settle();
    assert(bar.recordAmount() == 0.0);
    pass("Arm and Record (R-MIDI-2): an instrument track's header arms its strip in ONE `strip arm` line, lit red (eased); again, "
         "`strip arm none`; plain rows have no button; Record beside Play is `transport record` (refused, toasted, with nothing "
         "armed), lit while recording, and again the `transport stop` that lands the take");
}

static void test_the_export_sheet_is_one_render_line()
{
    // R-EXPORT-1: File › Export… — a combo a choice, the rows that do not apply greyed (eased) and inert, and Export…
    // the host's save dialog, then ONE render line
    sltest::Rig r("ui-export", 1280, 800);
    r.cmd("project new " + r.song("Mixdown") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    std::string asked, suggested;
    r.app->onPickSave = [&](const std::string &title, const std::string &s, std::function<void(const std::string &)> done) {
        asked = title;
        suggested = s;
        done(r.dir + "/Mixdown out" + s.substr(s.rfind('.')));
    };
    auto &ms = r.app->project().bar().menus();
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    assert(ms.menu(0).items[10].label == "Export\xE2\x80\xA6"); // after "Export Mix as WAV…" (R-FAM-6)
    r.click(world(ms, ms.itemRect(0, 10)));
    r.frame();
    r.frame();
    auto &ex = r.app->exportSheet();
    assert(ex.isOpen() && ex.appearAmount() > 0.0 && ex.appearAmount() < 1.0); // it fades in
    r.settle();
    using ES = arstro::solaris_ui::ExportSheet;
    assert(ex.rowAmount(ES::kBits) == 1.0 && ex.rowAmount(ES::kQuality) == 0.0 && ex.flags() == "--format wav --bits 24");
    auto pick = [&](int row, int i) {
        r.click(ex.controlRect(row));
        r.settle();
        assert(ex.comboOpen(row));
        r.click(ex.optionRect(row, i));
    };
    // MP3: its quality comes up and the bit depth greys — eased, caught mid-way
    pick(ES::kFormat, 2);
    r.frame();
    r.frame();
    assert(ex.rowAmount(ES::kQuality) > 0.0 && ex.rowAmount(ES::kQuality) < 1.0 && ex.rowAmount(ES::kBits) > 0.0);
    r.settle();
    assert(ex.rowAmount(ES::kBits) == 0.0 && ex.flags() == "--format mp3 --kbps 320");
    r.click(ex.controlRect(ES::kBits)); // a greyed row takes no click
    r.settle();
    assert(!ex.comboOpen(ES::kBits));
    // 44.1 kHz, 192 kbps, −14 LUFS (its ceiling comes up with it), a stem per strip
    pick(ES::kRate, 1);
    r.settle();
    pick(ES::kQuality, 1);
    r.settle();
    assert(ex.rowAmount(ES::kCeiling) == 0.0);
    pick(ES::kLoudness, 3);
    r.settle();
    assert(ex.rowAmount(ES::kCeiling) == 1.0);
    r.click(ex.controlRect(ES::kStems));
    r.settle();
    const std::string want = "--format mp3 --rate 44100 --kbps 192 --normalize -14 --ceiling -1 --stems all";
    assert(ex.flags() == want);
    r.click(ex.exportRect());
    r.settle();
    assert(!ex.isOpen() && asked == "Export the mix" && suggested == "Mixdown.mp3");
    assert(r.sent.back() == "render --out \"" + r.dir + "/Mixdown out.mp3\" " + want);
    assert(contains(r.app->toastText(), "no mp3 writer")); // this rig's host has no encoders: the service's own sentence
    assert(r.app->toastIsRefusal() && r.app->renderAmount() == 0.0 && !r.app->renderPending()); // R-RENDER-4: refused — an error, the modal gone
    // a choice the format cannot take moves: 32-bit float, then FLAC — 24-bit, its label cross-fading there
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    r.click(world(ms, ms.itemRect(0, rowOf(ms, 0, "Export\xE2\x80\xA6"))));
    r.settle();
    pick(ES::kFormat, 0);
    r.settle();
    pick(ES::kBits, 2);
    r.settle();
    assert(ex.flags() == "--format wav --rate 44100 --bits 32f --normalize -14 --ceiling -1 --stems all");
    pick(ES::kFormat, 1);
    r.frame();
    r.frame();
    assert(ex.shownValue(ES::kBits) == "24-bit");
    r.settle();
    assert(ex.flags() == "--format flac --rate 44100 --bits 24 --normalize -14 --ceiling -1 --stems all");
    r.key(27);
    r.settle();
    assert(!ex.isOpen());
    // R-EXPORT-2 (user request 2026-12-04: "should be able to select a range of a song to export"): the Range row —
    // the whole song, the loop region, each marker's section, in bars; its choice is `--from` / `--to`, its name in the file's
    assert(ex.optionCount(ES::kRange) == 1 && ex.optionLabel(ES::kRange, 0) == "The whole song");
    r.cmd("marker add Drop --at 16 --length 16");                     // bars 5 – 9
    r.cmd("marker add Intro --at 0");                                 // a point: its section runs to the next marker
    r.cmd("transport loop 4 12");                                     // bars 2 – 4
    r.settle();
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    r.click(world(ms, ms.itemRect(0, rowOf(ms, 0, "Export\xE2\x80\xA6"))));
    r.settle();
    assert(ex.optionCount(ES::kRange) == 4 && ex.controlRect(ES::kRange).y < ex.controlRect(ES::kFormat).y); // first: what the rest is of
    assert(ex.optionLabel(ES::kRange, 1) == "The loop region \xE2\x80\x94 bars 2 \xE2\x80\x93 4");
    assert(ex.optionLabel(ES::kRange, 2) == "Intro \xE2\x80\x94 bars 1 \xE2\x80\x93 5" && ex.optionLabel(ES::kRange, 3) == "Drop \xE2\x80\x94 bars 5 \xE2\x80\x93 9");
    pick(ES::kRange, 3);
    r.settle();
    const std::string drop = "--format flac --from 16 --to 32 --rate 44100 --bits 24 --normalize -14 --ceiling -1 --stems all";
    assert(ex.flags() == drop);
    r.click(ex.exportRect());
    r.settle();
    assert(suggested == "Mixdown - Drop.flac" && r.sent.back() == "render --out \"" + r.dir + "/Mixdown out.flac\" " + drop);
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    r.click(world(ms, ms.itemRect(0, rowOf(ms, 0, "Export\xE2\x80\xA6"))));
    r.settle();
    assert(ex.shownValue(ES::kRange) == "Drop \xE2\x80\x94 bars 5 \xE2\x80\x93 9");       // as it was left
    pick(ES::kRange, 1);
    r.settle();
    assert(contains(ex.flags(), "--from 4 --to 12"));
    r.key(27);
    r.settle();
    pass("Export (R-EXPORT-1): File › Export… fades in; MP3 brings its quality up and greys the bit depth (eased, inert); rate, "
         "quality, loudness (its ceiling with it) and stems make ONE render line after the host's save dialog; FLAC moves a float "
         "depth to 24-bit; Escape closes. Range (R-EXPORT-2): the whole song, the loop region and each marker's section in bars, `--from` / `--to`, the section in the file's name");
}

static void test_meters_and_the_loudness_window()
{
    // R-METER-2: an RMS core, a held line and a clip light on every meter; R-METER-1: the master's LUFS chip opens
    // the Loudness window — every number the model's, eased
    sltest::Rig r("ui-meters", 1280, 800);
    r.cmd("project new " + r.song("Meters") + ".slp --bpm 120");
    for (int k = 0; k < 4; ++k) r.cmd("clip add --src tone.wav --at " + std::to_string(k) + " --length 1"); // its strip: a 382 Hz sine at 0.4
    const std::string ch = r.svc->model().clips.front().track;  // on the first mixer, the page shown
    r.cmd("set " + ch + ".gain=12");                             // ×4: over full scale
    r.settle();
    auto &d = r.app->project().dock();
    const auto S = [&r, ch]() -> const arstro::solaris::StripModel & {
        for (const auto &s : r.svc->model().strips)
            if (s.id == ch) return s;
        assert(false);
        return r.svc->model().strips[0];
    };
    assert(S().id == ch && d.clipAmount(ch) == 0.0 && d.lufsLive() == -70.0);
    r.cmd("transport play");
    bool lit = false;
    for (int k = 0; k < 200 && !lit; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); lit = S().clip; }
    assert(lit && r.svc->model().transport.masterClip);
    r.frame();
    assert(d.clipAmount(ch) > 0.0 && d.clipAmount(ch) < 1.0);   // the light comes up, eased
    for (int k = 0; k < 110; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); } // ≈ 0.45 s of audio (the rig plays at a quarter speed)
    assert(d.clipAmount(ch) == 1.0 && d.clipAmount("master") == 1.0);
    assert(d.rmsLive(ch, 0) > 0.5 && d.rmsLive(ch, 0) < d.meterLive(ch, 0));  // the RMS core under the peak
    assert(d.holdLive(ch, 0) >= d.meterLive(ch, 0) - 0.02);
    assert(r.svc->model().loudness.integrated > -143.0);
    // the clip light clicked: ONE line, every light out — eased
    r.cmd("set " + ch + ".gain=0");
    for (int k = 0; k < 10; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
    r.click(world(d, d.clipRect(ch)));
    assert(r.sent.back() == "meters clear" && !S().clip && !r.svc->model().transport.masterClip);
    r.frame();
    r.frame();
    assert(d.clipAmount(ch) > 0.0 && d.clipAmount(ch) < 1.0);
    for (int k = 0; k < 20; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
    assert(d.clipAmount(ch) == 0.0);
    for (int k = 0; k < 110; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
    r.cmd("transport stop");
    r.settle();
    // stopped, the loudness stays to be read: the master's chip shows the integrated, caught up
    const auto &L = r.svc->model().loudness;
    assert(L.integrated > -143.0 && std::fabs(d.lufsLive() - std::max(-70.0, L.integrated)) < 1e-6);
    r.click(world(d, d.loudnessRect()));
    auto &wl = r.app->project().windows();
    r.frame();
    r.frame();
    assert(wl.isOpen("loudness") && wl.window("loudness")->appearAmount() > 0.0 && wl.window("loudness")->appearAmount() < 1.0);
    r.settle();
    auto &lp = *wl.loudnessPanel();
    using LP = arstro::solaris_ui::LoudnessPanel;
    assert(std::fabs(lp.readingLive(LP::Integrated) - L.integrated) < 1e-6 && lp.readingShown(LP::Integrated) == 1.0);
    assert(std::fabs(lp.readingLive(LP::TruePeak) - L.truePeak) < 1e-6 && std::fabs(lp.readingLive(LP::Correlation) - L.correlation) < 1e-6);
    int loudest = 0;
    for (int b = 1; b < LP::kBands; ++b)
        if (lp.bandLive(b) > lp.bandLive(loudest)) loudest = b;
    assert(loudest == 25 || loudest == 26);                      // 382 Hz: between the 354 and 397 Hz bands
    // Reset: ONE line; the integrated fades to "—" (caught mid-fade), the master's chip with it
    r.click(world(lp, lp.resetRect()));
    assert(r.sent.back() == "meters clear" && r.svc->model().loudness.integrated == -144.0);
    r.frame();
    r.frame();
    assert(lp.readingShown(LP::Integrated) > 0.0 && lp.readingShown(LP::Integrated) < 1.0);
    r.settle();
    assert(lp.readingShown(LP::Integrated) == 0.0 && lp.readingShown(LP::Momentary) == 0.0);
    pass("Meters (R-METER-1/2): over full scale the clip lights come up eased and latch; a click on one is `meters clear` and they go out eased; "
         "the RMS core sits under the peak and the held line above it; stopped, the master's chip shows the integrated LUFS, caught up; it "
         "opens the Loudness window (fading in) whose readings and 1/6-octave bands are the model's; Reset is one line and the numbers fade to —");
}

static void test_mixer_dock_strips()
{
    // 1280 × 900: the dock's share of the window (R-UI-3 amended, 45 %) is then 405 px — a whole strip in view, its
    // route chip too (at 800 the share is 360 and the strip's foot is reached by the dock's own scroll)
    sltest::Rig r("ui-mixer", 1280, 900);
    r.cmd("project new " + r.song("Mix") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");  // ch_2
    r.cmd("clip add --instrument pulsar --at 0 --length 4");  // ch_3
    r.settle();
    auto &d = r.app->project().dock();
    using arstro::solaris_ui::MixerDock;
    const auto S = [&r](const std::string &id) -> const arstro::solaris::StripModel & { // by id: the model lists strips in processing order
        for (const auto &s : r.svc->model().strips)
            if (s.id == id) return s;
        assert(false);
        return r.svc->model().strips[0];
    };
    // a fader dragged follows the pointer EXACTLY, and every step is `set ch_2.gain=…`
    const artboard::Rect f = world(d, d.faderRect("ch_2"));
    const auto thumbY = [&](double pos) { return f.bottom() - 6.0 - pos * (f.h - 12.0); };
    r.drag(f.x + f.w * 0.36, thumbY(d.faderLive("ch_2")), f.x + f.w * 0.36, thumbY(d.faderLive("ch_2")) + 30.0, 6, false);
    const double held = d.faderLive("ch_2");
    assert(std::fabs(thumbY(held) - (thumbY(MixerDock::faderPos(0.0)) + 30.0)) < 0.5);   // under the pointer, not easing after it
    bool sent = false;
    for (const auto &l : r.sent) sent |= l.rfind("set ch_2.gain=-", 0) == 0;
    assert(sent && S("ch_2").gain < -1.0);
    r.app->pointer(2, f.x + f.w * 0.36, thumbY(held), 0, r.now);
    r.settle();
    assert(std::fabs(d.faderLive("ch_2") - held) < 0.01);                                   // let go: it stays
    // a gain set from a shell TRAVELS there
    r.cmd("set ch_3.gain=-12");
    r.frame();
    r.frame();
    const double mid = d.faderLive("ch_3");
    assert(mid < MixerDock::faderPos(0.0) - 0.01 && mid > MixerDock::faderPos(-12.0) + 0.01);
    r.settle();
    assert(std::fabs(d.faderLive("ch_3") - MixerDock::faderPos(-12.0)) < 1e-6);
    // mute: a line, and the fill eases
    r.click(world(d, d.muteRect("ch_3")));
    assert(sentLine(r, "set ch_3.mute=true"));
    r.frame();
    r.frame();
    assert(d.muteAmount("ch_3") > 0.0 && d.muteAmount("ch_3") < 1.0);
    r.settle();
    assert(d.muteAmount("ch_3") == 1.0);
    // where it goes: the menu offers exactly the service's targets
    r.click(world(d, d.outRect("ch_3")));
    r.settle();
    auto &menu = r.app->menu();
    assert(menu.isOpen() && menu.itemCount() == (int)S("ch_3").targets.size() + 1 && menu.item(menu.itemCount() - 1).label == "New Output\xE2\x80\xA6"); // … then R-DEV-10's New Output…
    int master = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label.rfind("Master", 0) == 0) master = i;
    r.click(menu.itemRect(master));
    r.settle();
    assert(sentLine(r, "route ch_3 --to master") && S("ch_3").out == "master");
    // tabs: the highlight SLIDES, the pages CROSS-FADE
    const double hx0 = d.tabHighlightX();
    r.click(world(d, d.tabRect(1)));
    r.frame();
    r.frame();
    assert(d.tabHighlightX() > hx0 && d.tabHighlightX() < d.tabRect(1).x);
    assert(d.pageAmount(1) > 0.0 && d.pageAmount(1) < 1.0 && d.pageAmount(0) > 0.0);
    r.settle();
    assert(d.pageAmount(1) == 1.0 && d.pageAmount(0) == 0.0);
    // a fold: two strips feed Main on Sources — folded, their cards narrow away (eased)
    r.click(world(d, d.tabRect(0)));
    r.settle();
    r.cmd("route ch_3 --to ch_1");
    r.settle();
    r.click(world(d, d.foldRect("ch_1")));
    r.frame();
    r.frame();
    assert(d.foldAmount("ch_1") > 0.0 && d.foldAmount("ch_1") < 1.0 && d.cardRect("ch_2").w > 0.0);
    r.settle();
    assert(d.foldAmount("ch_1") == 1.0 && d.cardRect("ch_2").w == 0.0 && d.foldRect("ch_1").w == MixerDock::kStripW);
    // the dock folds down to its tabs, eased, and the lanes take the room
    const double h0 = r.app->project().dockHeight();
    r.click(world(d, d.toggleRect()));
    r.frame();
    r.frame();
    const double hm = r.app->project().dockHeight();
    assert(hm < h0 && hm > MixerDock::kTabsH);
    r.settle();
    assert(r.app->project().dockHeight() == MixerDock::kTabsH);
    pass("Mixer dock: a fader follows the pointer and sends `set`; a shell's gain travels; mute eases; the route menu is the service's targets; tabs slide and cross-fade; a fold and the dock ease");
}

static void test_the_rack_shows_its_generator_apart_and_slides()
{
    // R-FX-5b: a card's rack in two labelled sections — GENERATOR (an instrument's chip, an audio strip's clips) or INPUT
    // (what feeds a bus, the master), then EFFECTS; the generator's chip opens its instrument. R-FX-5a: the effect chips
    // are keyed — a rack changed from a shell slides them to their slots and fades them in and out, eased
    sltest::Rig r("ui-rack", 1280, 800);
    r.cmd("project new " + r.song("Rack") + ".slp --bpm 120");
    r.cmd("plugins scan");                                            // R-INST-16: the effects are another maker's
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    const std::string ch = r.svc->model().strips[0].id;
    r.cmd("device add " + ch + " --plugin \"Air Verb\"");
    r.cmd("device add " + ch + " --plugin \"Air Verb\"");
    r.cmd("clip add --src vox.wav --at 0");
    r.cmd("strip add --kind bus --name Verb");
    std::string audio, bus;
    for (const auto &st : r.svc->model().strips)
    {
        if (st.kind == "audio") audio = st.id;
        if (st.kind == "bus" && st.name == "Verb") bus = st.id;
    }
    r.cmd("send add " + ch + " --to " + bus);
    r.settle();
    auto &d = r.app->project().dock();
    auto devs = [&] { for (const auto &st : r.svc->model().strips) if (st.id == ch) return st.devices; return std::vector<arstro::solaris::DeviceModel>{}; };
    const std::string inst = devs()[0].id, eq = devs()[1].id, rev = devs()[2].id;
    std::string chName;
    for (const auto &st : r.svc->model().strips)
        if (st.id == ch) chName = st.name;
    // the sections: what each says
    assert(d.sectionTitle(ch, 0) == "Generator" && d.sectionTitle(ch, 1) == "Effects" && d.sectionTitle(audio, 0) == "Generator");
    assert(d.sectionTitle(bus, 0) == "Input" && d.sectionTitle("master", 0) == "Input");
    assert(d.generatorText(ch) == devs()[0].label && d.generatorText(audio) == "Audio clips" && contains(d.generatorText(bus), chName));
    // stacked: a title, the generator, a title, the effects — the instrument IS the generator's chip
    const artboard::Rect t0 = d.sectionRect(ch, 0), gen = d.generatorRect(ch), t1 = d.sectionRect(ch, 1), fx0 = d.chipRect(ch, 1);
    assert(gen.w > 0 && gen.x == d.chipRect(ch, 0).x && gen.y == d.chipRect(ch, 0).y);
    assert(t0.bottom() <= gen.y && gen.bottom() <= t1.y && t1.bottom() <= fx0.y);
    r.spying = true;
    r.frame();
    r.spying = false;
    auto drew = [&](const std::string &text) { for (const auto &x : r.spy.drawn) if (x.text == text) return true; return false; };
    assert(drew("GENERATOR") && drew("EFFECTS") && drew("INPUT") && drew("Audio clips"));
    // the generator's chip opens its instrument's window
    auto &wl = r.app->project().windows();
    r.click(world(d, gen));
    r.settle();
    assert(wl.isOpen("dev:" + inst));
    wl.close("dev:" + inst);
    r.settle();
    // a shell reorders the rack: the chips slide past each other, eased
    assert(d.fxSlotLive(ch, eq) == 0.0 && d.fxSlotLive(ch, rev) == 1.0 && d.fxSlotLive(ch, "+add") == 2.0);
    r.cmd("device move " + rev + " --to 1");
    r.frame();
    r.frame();
    const double se = d.fxSlotLive(ch, eq), sr = d.fxSlotLive(ch, rev);
    assert(se > 0.0 && se < 1.0 && sr > 0.0 && sr < 1.0);
    r.settle();
    assert(d.fxSlotLive(ch, rev) == 0.0 && d.fxSlotLive(ch, eq) == 1.0);
    // one more effect than the card shows: "+2 more" fades in, the second effect fades out; "+ Effect" stays
    r.cmd("device add " + ch + " --plugin \"Air Verb\"");
    r.frame();
    r.frame();
    const double am = d.fxAlphaLive(ch, "+more"), ae = d.fxAlphaLive(ch, eq);
    assert(am > 0.0 && am < 1.0 && ae > 0.0 && ae < 1.0 && d.fxSlotLive(ch, "+more") == 1.0);
    r.settle();
    assert(d.fxAlphaLive(ch, "+more") == 1.0 && d.fxAlphaLive(ch, eq) == -1.0 && d.fxSlotLive(ch, "+add") == 2.0);
    // "+2 more" is the rack's menu, every device in it
    r.click(world(d, d.chipRect(ch, 2)));
    r.settle();
    assert(r.app->menu().isOpen() && r.app->menu().itemCount() == 4);
    r.click(5.0, 790.0);
    r.settle();
    pass("The rack in two sections (R-FX-5b): GENERATOR — the instrument's chip, opening it; an audio strip's clips — or INPUT on a bus and the master, then EFFECTS; the effect chips keyed (R-FX-5a): a shell's move slides them, eased; one too many fades into \"+2 more\"");
}

static void test_a_scanned_instrument_plugin_is_offered_where_ours_are()
{
    // R-VST-6 amended (user, 2026-12-07: "i don't see serum in instruments" — Serum scanned, offered nowhere): another
    // maker's instrument the scan found is in the browser's Instruments (after ours, its maker beside it), the lanes'
    // instrument menu and the mixer's "+ Line" — each ONE line, as ours are; its effects under Effects
    using arstro::solaris_ui::Browser;
    sltest::Rig r("ui-plugin-instruments", 1280, 800);
    r.cmd("project new " + r.song("Plugins") + ".slp --bpm 120");
    r.cmd("plugins scan");                                            // the rig's: Sweet Pad (an instrument), Air Verb
    r.settle();
    auto &b = r.app->project().browser();
    b.setTab(Browser::kInstruments);
    r.settle();
    int pad = -1, verb = -1, drums = -1;
    for (int i = 0; i < b.rowCount(); ++i)
    {
        const auto it = b.row(i);
        if (it.kind == "plugin" && it.label == "Sweet Pad") { pad = i; assert(it.role == "instrument" && it.note == "Acme"); }
        if (it.kind == "plugin" && it.label == "Air Verb") { verb = i; assert(it.role == "effect"); }
        if (it.kind == "instrument" && it.label == "Drum Factory") drums = i;
    }
    assert(pad > drums && drums >= 0 && verb > pad);
    // a double-click: a new strip of it, its track, a first clip — ONE line, the drop's
    r.click(world(b, b.rowRect(pad)));
    r.click(world(b, b.rowRect(pad)));
    r.settle();
    assert(contains(r.sent.back(), "clip add --plugin 0123456789ABCDEF0123456789ABCDEF --at ") && contains(r.sent.back(), " --length 4"));
    bool made = false;
    for (const auto &s : r.svc->model().strips)
        for (const auto &d : s.devices) made |= d.type == "vst3" && s.kind == "instrument";
    assert(made);
    // the lanes' instrument menu (Song › Add Instrument…'s) and the mixer's "+ Line" name it, and send its line
    auto menu = r.app->project().timeline().instrumentMenu();
    bool inLanes = false;
    for (const auto &m : menu) inLanes |= m.label == "Sweet Pad";
    assert(inLanes);
    auto &dock = r.app->project().dock();
    r.click(world(dock, dock.addLineRect()));
    r.settle();
    int at = -1;
    for (int i = 0; i < r.app->menu().itemCount(); ++i)
        if (r.app->menu().item(i).label == "Sweet Pad") at = i;
    assert(r.app->menu().isOpen() && at >= 0);
    r.click(r.app->menu().itemRect(at));
    assert(contains(r.sent.back(), "strip add --kind instrument --plugin 0123456789ABCDEF0123456789ABCDEF --mixer "));
    r.settle();
    pass("a scanned instrument plugin (R-VST-6): in the browser's Instruments after ours with its maker, its effect under Effects; a double-click is `clip add --plugin`; the lanes' instrument menu and the mixer's + Line name it, ONE line each");
}

static void test_an_effect_is_dragged_to_its_place()
{
    // R-FX-5a: an effect's chip dragged up or down its card follows the pointer while the others make room (eased); let
    // go, ONE `device move --to`, the chip easing from where it was let go to its slot; a drag that changes nothing sends
    // nothing; the generator is never taken; dropped past the effects shown ("+2 more"), it goes to the rack's end; a
    // click still opens the effect's window
    sltest::Rig r("ui-fxdrag", 1280, 800);
    r.cmd("project new " + r.song("FxDrag") + ".slp --bpm 120");
    r.cmd("plugins scan");                                            // R-INST-16: the effects are another maker's
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    const std::string ch = r.svc->model().strips[0].id;
    r.cmd("device add " + ch + " --plugin \"Air Verb\"");
    r.cmd("device add " + ch + " --plugin \"Air Verb\"");
    r.settle();
    auto &d = r.app->project().dock();
    auto order = [&] {
        std::vector<std::string> v;
        for (const auto &st : r.svc->model().strips)
            if (st.id == ch)
                for (const auto &dv : st.devices) v.push_back(dv.id);
        return v;
    };
    const auto o0 = order();
    const std::string inst = o0[0], eq = o0[1], rev = o0[2];
    const double step = d.chipRect(ch, 2).y - d.chipRect(ch, 1).y;
    // EQ dragged 1.4 slots down: the reverb makes room as it passes, eased; nothing sent while in hand
    const size_t mark = r.sent.size();
    const artboard::Rect e = world(d, d.chipRect(ch, 1));
    r.drag(e.x + 10.0, cy(e), e.x + 10.0, cy(e) + 1.4 * step, 6, false);
    assert(d.fxDragging() && std::fabs(world(d, d.fxDragRect()).y - (e.y + 1.4 * step)) < 0.5 && r.sent.size() == mark);
    double sr = d.fxSlotLive(ch, rev);
    for (int k = 0; k < 10 && sr == 1.0; ++k) { r.frame(); sr = d.fxSlotLive(ch, rev); }
    assert(sr > 0.0 && sr < 1.0);
    r.app->pointer(2, e.x + 10.0, cy(e) + 1.4 * step, 0, r.now);
    r.frame();
    assert(r.sent.back() == "device move " + eq + " --to 2" && (order() == std::vector<std::string>{inst, rev, eq}));
    const double landed = d.fxSlotLive(ch, eq);
    assert(landed > 1.0 && landed <= 1.4 + 1e-9);                    // from where it was let go, easing to its slot
    r.settle();
    assert(d.fxSlotLive(ch, eq) == 1.0 && d.fxSlotLive(ch, rev) == 0.0);
    // dragged a little and back: the same place — nothing sent
    const size_t mark2 = r.sent.size();
    const artboard::Rect rv = world(d, d.chipRect(ch, 1));
    r.drag(rv.x + 10.0, cy(rv), rv.x + 10.0, cy(rv) - 30.0, 4, true);
    r.settle();
    assert(r.sent.size() == mark2 && (order() == std::vector<std::string>{inst, rev, eq}));
    // the generator is never taken
    const artboard::Rect gn = world(d, d.generatorRect(ch));
    r.drag(gn.x + 10.0, cy(gn), gn.x + 10.0, cy(gn) + 2.0 * step, 6, false);
    assert(!d.fxDragging());                                          // nothing in hand
    r.app->pointer(2, gn.x + 10.0, cy(gn) + 2.0 * step, 0, r.now);
    r.settle();
    assert(r.sent.size() == mark2);
    // one more than the card shows: the first effect dropped past the "+2 more" goes to the rack's end
    r.cmd("device add " + ch + " --plugin \"Air Verb\"");
    r.settle();
    const std::string comp = order()[3];
    const artboard::Rect f = world(d, d.chipRect(ch, 1));
    r.drag(f.x + 10.0, cy(f), f.x + 10.0, cy(f) + 2.0 * step, 6, true);
    r.settle();
    assert(r.sent.back() == "device move " + rev + " --to 3" && (order() == std::vector<std::string>{inst, eq, comp, rev}));
    // a click still opens its window
    r.click(world(d, d.chipRect(ch, 1)));
    r.settle();
    assert(r.app->project().windows().isOpen("dev:" + eq));
    pass("An effect dragged to its place (R-FX-5a): the chip follows the pointer, the others making room, eased; ONE `device move --to` when let go, the chip easing home from there; a drag that changes nothing sends nothing; the generator is never taken; past \"+2 more\" it goes to the end; a click still opens it");
}

static void test_mixer_matrix_effects_and_device_panel()
{
    sltest::Rig r("ui-matrix", 1280, 800);
    r.cmd("project new " + r.song("Matrix") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");  // ch_2
    r.settle();
    // + Effect with nothing scanned: our own effects alone (R-INST-16 amended: True Position, R-UI-28; Prism, R-FX-20)
    r.click(world(r.app->project().dock(), r.app->project().dock().chipRect("ch_2", r.app->project().dock().chipSlots("ch_2") - 1)));
    r.settle();
    assert(r.app->menu().isOpen() && r.app->menu().itemCount() == 5 && r.app->menu().item(4).label == "Aether" && r.app->menu().item(0).label == "True Position" && r.app->menu().item(0).enabled &&
           r.app->menu().item(1).label == "Prism" && r.app->menu().item(1).enabled && r.app->menu().item(2).label == "Entangle" && r.app->menu().item(3).label == "Venturi");
    r.click(5.0, 790.0);
    r.settle();
    r.cmd("plugins scan");
    r.settle();
    auto &d = r.app->project().dock();
    auto &menu = r.app->menu();
    // + Effect: the effects the scan found; one picked is `device add --plugin`
    r.click(world(d, d.chipRect("ch_2", d.chipSlots("ch_2") - 1)));
    r.settle();
    int reverb = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Air Verb") reverb = i;
    assert(menu.isOpen() && reverb >= 0);
    r.click(menu.itemRect(reverb));
    r.settle();
    assert(sentLine(r, "device add ch_2 --plugin FEDCBA9876543210FEDCBA9876543210") && r.svc->model().strips[0].devices.size() == 2);
    // a chip opens its device's WINDOW, fading in (R-WIN-1); its rows are the registry's parameters
    r.click(world(d, d.chipRect("ch_2", 0)));
    r.frame();
    r.frame();
    const std::string dv = r.svc->model().strips[0].devices[0].id;
    auto &wl = r.app->project().windows();
    auto *w = wl.window("dev:" + dv);
    assert(w && w->isOpen() && w->appearAmount() > 0.0 && w->appearAmount() < 1.0);
    r.settle();
    auto &p = *wl.devicePanel(dv);
    assert(p.device() == dv && p.rowCount() == (int)r.svc->model().strips[0].devices[0].params.size());
    auto *face = p.lab();                                                // Pulsar in Solaris: the lab face (R-UI-36)
    assert(face && !p.face() && face->controlRect("filter.cutoff").w > 0.0 && face->stepRect("osc1.wave", 1).w > 0.0); // a choice is a picker
    assert(w->title() == "Pulsar by arstro \xE2\x80\x94 on Pulsar"); // R-UI-30: arstro's, on the strip named after it
    // a knob dragged up is `set <dv>.<param>=…` in its unit (a log taper: cutoff moves in ratios)
    p.reveal("filter.cutoff");                                           // scroll to it when the window is short
    r.settle();
    const artboard::Rect dial = world(*face, face->controlRect("filter.res"));
    r.drag(cx(dial), dial.y + 20.0, cx(dial), dial.y - 20.0, 5);
    r.settle();
    bool cutoff = false;
    for (const auto &l : r.sent) cutoff |= l.rfind("set " + dv + ".filter.res=", 0) == 0;
    assert(cutoff);
    // Pulsar's window has the header every device's has (R-UI-36: the lab under it — no deck); another device opens a
    // second window, on top, and its header's switch bypasses it
    assert(p.headerH() > 0.0 && p.pulsarDeck() == nullptr);
    const std::string fx = r.svc->model().strips[0].devices[1].id;
    wl.openDevice(fx);                                                   // (Pulsar's window, 1100 wide, covers its chip here)
    r.settle();
    assert(wl.isOpen("dev:" + fx) && wl.isOpen("dev:" + dv) && wl.children().back().get() == wl.window("dev:" + fx));
    auto &fp = *wl.devicePanel(fx);
    r.click(world(fp, fp.bypassRect()));
    r.settle();
    assert(sentLine(r, "set " + fx + ".bypass=true") && r.svc->model().strips[0].devices[1].bypass);
    wl.close("dev:" + fx);
    wl.close("dev:" + dv);
    r.settle();
    // the matrix: an open cell adds a send; a backward one takes nothing
    r.click(world(d, d.tabRect(d.tabCount() - 1)));
    r.settle();
    assert(d.onMatrix());
    r.click(world(d, d.cellRect("ch_2", "master")));
    r.settle();
    assert(sentLine(r, "send add ch_2 --to master") && r.svc->model().strips[0].sends.size() == 1);
    const size_t before = r.sent.size();
    r.click(world(d, d.cellRect("ch_1", "ch_1")));                       // Main → itself: hatched
    r.settle();
    assert(r.sent.size() == before);
    // every route has a cell (R-MIX-9): the columns are the service's `matrix.columns` — an instrument LATER on
    // Sources is one (forward = processing order, R-MIX-4 amended), where "strips off the first mixer" had none
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");              // ch_3, after ch_2 on Sources
    r.settle();
    const auto &cols = r.svc->model().matrix.columns;
    assert(std::find(cols.begin(), cols.end(), "ch_3") != cols.end() && d.cellRect("ch_2", "ch_3").w > 0.0);
    r.click(world(d, d.cellRect("ch_2", "ch_3")));
    r.settle();
    assert(sentLine(r, "send add ch_2 --to ch_3"));
    const size_t back = r.sent.size();
    r.click(world(d, d.cellRect("ch_3", "ch_3")));                       // itself: hatched, takes nothing
    r.settle();
    assert(r.sent.size() == back);
    pass("Mixer: + Effect is what the scan found (none: said); a chip opens the device's generated window (fade), a slider is `set` in its unit, bypass, a second window on top; the matrix adds a send, and has a column for every strip a route may reach");
}

static void test_the_keys_are_the_machines()
{
    // R-SET-4: a pressed combo is looked up in the model's keymap — re-keyed from anywhere, the window follows
    using arstro::solaris_ui::keyCodeOfKeysym;
    using arstro::solaris_ui::keyTypes;
    // the host's half: the KEY pressed (its unshifted keysym), named as the keymap names it; what it types, apart
    assert(keyCodeOfKeysym('a') == 'A' && keyCodeOfKeysym('1') == '1' && keyCodeOfKeysym(0xffc2) == 116); // F5
    assert(keyCodeOfKeysym(',') == 188 && keyCodeOfKeysym(0xff52) == 38 && keyCodeOfKeysym(0xfe20) == 9 && keyCodeOfKeysym(0xffe1) == 0); // Shift_L: none
    assert(arstro::solaris::comboText(keyCodeOfKeysym(0xffc2), false, false, true) == "Shift+F5");
    assert(keyTypes('a', false, false) && keyTypes(' ', false, false) && !keyTypes('a', true, false) && !keyTypes(0x0d, false, false) && !keyTypes(0x7f, false, false));

    sltest::Rig r("ui-keys", 1280, 800);
    r.cmd("project new " + r.song("Keys") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("notes add " + pt + " \"C4@0 E4@1\"");
    r.settle();
    const auto &t = r.svc->model().transport;
    auto keyMod = [&](int code, bool shift, bool ctrl) {
        artboard::KeyEvent e;
        e.type = artboard::KeyEvent::Type::Down;
        e.keyCode = code;
        e.shift = shift;
        e.ctrl = ctrl;
        r.app->key(e);
        r.frame();
    };
    // re-keyed by a script, not the window: Space no longer plays; F5 does, and Shift+F5 stops here
    r.cmd("settings set key.transport.play=F5 key.transport.stopHere=Shift+F5");
    r.settle();
    size_t mark = r.sent.size();
    r.key(32);
    r.key(32, true);
    assert(r.sent.size() == mark && !t.playing);
    r.key(116);
    assert(r.sent.back() == "transport play" && t.playing);
    for (int k = 0; k < 20; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
    keyMod(116, true, false);
    assert(r.sent.back() == "transport stop" && !t.playing && t.position > 0.0);
    // the roll's keys, re-keyed: the roll follows
    r.cmd("settings set key.roll.up=K key.roll.selectAll=Ctrl+Shift+A key.roll.delete=Ctrl+S");
    auto &tl = r.app->project().timeline();
    auto &wl = r.app->project().windows();
    const artboard::Rect clip = world(tl, tl.clipRect(ac));
    r.click(clip.x + 12.0, cy(clip));
    r.click(clip.x + 12.0, cy(clip));
    r.settle();
    auto &roll = *wl.roll(pt);
    const artboard::Rect gw = world(roll, roll.gridRect());
    r.app->pointer(0, gw.x + 30.0, gw.y + 30.0, 0, r.now, false, false, true); // a Ctrl-press on its empty grid: the keys are its
    r.app->pointer(2, gw.x + 30.0, gw.y + 30.0, 0, r.now, false, false, true);
    r.settle();
    keyMod('A', false, true);
    assert(roll.selectionCount() == 0);                               // Ctrl+A is no longer select-all
    keyMod('A', true, true);
    assert(roll.selectionCount() == 2);
    mark = r.sent.size();
    keyMod(38, false, false);
    assert(r.sent.size() == mark);                                    // ↑ is no key now
    keyMod('K', false, false);
    assert(r.sent.back() == "notes move " + pt + " \"60@0 64@1\" --by 0 --semi 1");
    // the roll's keys shadow the song's while it has them: Ctrl+S deletes the selection; with none, it saves
    keyMod('S', false, true);
    assert(r.sent.back() == "notes delete " + pt + " \"61@0 65@1\"" && roll.selectionCount() == 0);
    keyMod('S', false, true);
    assert(r.sent.back() == "project save");
    pass("The keys are the machine's (R-SET-4): a combo is looked up in the model's keymap — re-keyed by a script, Space stops playing and F5 plays, the roll's keys follow and shadow the song's; the host names the key, not the character");
}

static void test_the_keyboard_section()
{
    // R-SET-4: the sheet's Keyboard section — a key clicked listens for the next, "+" for one more; Escape cancels,
    // Backspace removes, a key another action has is refused (and said); Reset — each ONE `settings set key.…`
    sltest::Rig r("ui-keysheet", 1280, 800);
    r.settle();
    r.key(188, true);                                                // Ctrl+Comma, from Home
    r.settle();
    auto &s = r.app->settings();
    assert(s.isOpen());
    r.click(s.railRect(arstro::solaris_ui::SettingsSheet::kKeyboard)); // its page (R-SET-5)
    r.settle();
    s.revealRect(s.keyChipRect("song.save", 0));
    r.settle();
    auto keysOf = [&](const std::string &id) {
        for (const auto &k : r.svc->model().settings.keys)
            if (k.id == id) return k.keys;
        return std::vector<std::string>{};
    };
    auto keyMod = [&](int code, bool shift, bool ctrl) {
        artboard::KeyEvent e;
        e.type = artboard::KeyEvent::Type::Down;
        e.keyCode = code;
        e.shift = shift;
        e.ctrl = ctrl;
        r.app->key(e);
        r.frame();
    };
    // a key clicked listens: its look eases in
    r.click(s.keyChipRect("transport.play", 0));
    assert(s.listeningFor() == "transport.play" && s.listeningSlot() == 0);
    double first = 0.0;
    for (int k = 0; k < 20 && first == 0.0; ++k) { r.frame(); first = s.listenAmount("transport.play", 0); }
    assert(first > 0.0 && first < 1.0);
    r.key(116);                                                      // F5
    assert(r.sent.back() == "settings set key.transport.play=F5" && keysOf("transport.play") == std::vector<std::string>{"F5"});
    assert(s.listeningFor().empty());
    double grow = 0.0, shrink = 1.0;
    for (int k = 0; k < 20 && grow == 0.0; ++k)
    {
        r.frame();
        grow = s.keyChipAmount("transport.play", "F5");
        shrink = s.keyChipAmount("transport.play", "Space");
    }
    assert(grow > 0.0 && grow < 1.0 && shrink > 0.0 && shrink < 1.0); // the new key grows in as the old shrinks out
    r.settle();
    assert(s.keyChipAmount("transport.play", "Space") == 0.0 && s.keyChipAmount("transport.play", "F5") == 1.0);
    // "+" listens for one more
    r.click(s.keyAddRect("transport.play"));
    assert(s.listeningFor() == "transport.play" && s.listeningSlot() == 1);
    keyMod(116, true, false);
    assert(r.sent.back() == "settings set \"key.transport.play=F5, Shift+F5\"" && (keysOf("transport.play") == std::vector<std::string>{"F5", "Shift+F5"}));
    r.settle();
    // a key another action of the song's keyboard has: refused by the service, the toast says which; nothing changes
    r.click(s.keyChipRect("song.save", 0));
    keyMod('D', false, true);
    assert(r.sent.back() == "settings set key.song.save=Ctrl+D" && keysOf("song.save") == std::vector<std::string>{"Ctrl+S"});
    assert(r.app->toastText().find("key.lanes.duplicate") != std::string::npos && s.isOpen());
    r.settle();
    // Escape cancels — nothing sent, the sheet stays; Backspace removes the key
    const size_t mark = r.sent.size();
    r.click(s.keyChipRect("transport.play", 1));
    r.key(27);
    assert(r.sent.size() == mark && s.isOpen() && s.listeningFor().empty());
    r.click(s.keyChipRect("transport.play", 1));                   // a second press so soon is a double-click: still a key chip's click
    r.key(8);
    r.key(8);
    assert(r.sent.back() == "settings set key.transport.play=F5" && keysOf("transport.play") == std::vector<std::string>{"F5"});
    r.settle();
    // Reset: ONE line for every changed action
    r.cmd("settings set key.roll.copy=none");
    r.settle();
    r.click(s.keyResetRect());
    assert(r.sent.back() == "settings set key.transport.play=default key.roll.copy=default");
    assert(keysOf("transport.play") == std::vector<std::string>{"Space"} && keysOf("roll.copy") == std::vector<std::string>{"Ctrl+C"});
    // not listening, Escape closes the sheet
    r.key(27);
    r.settle();
    assert(!s.isOpen());
    pass("The sheet's Keyboard section (R-SET-4): a key clicked listens (eased) for the next, \"+\" for one more; Escape cancels, Backspace removes, a key another action has is refused and said; keys grow in and shrink out; Reset is one line");
}

static void test_the_history_tree()
{
    // R-HIST-3: Edit ▸ Show History Tree… — cosmo's own view over the model's tree; a node clicked is ONE line
    sltest::Rig r("ui-history", 1280, 800);
    r.cmd("project new " + r.song("Hist") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4"); // node 1
    r.cmd("set ch_2.gain=-3");                              // node 2
    r.cmd("undo");
    r.cmd("set ch_2.pan=0.5");                              // node 3: a branch beside 2
    r.settle();
    auto &ms = r.app->project().bar().menus();
    r.click(world(ms, ms.titleRect(1)));                    // Edit
    r.settle();
    r.click(world(ms, ms.itemRect(1, 2)));                  // Show History Tree…
    auto &hv = r.app->historyView();
    assert(hv.isOpen() && hv.nodeCount() == 4 && hv.current() == 3);
    r.frame();
    r.frame();
    assert(hv.appearAmount() > 0.0 && hv.appearAmount() < 1.0); // it fades in, caught
    r.settle();
    // a node clicked: `history jump`, the view stays open, the highlight travels from the old node to the new
    const artboard::Point p = hv.nodePoint(2);
    r.click(p.x, p.y);
    assert(r.sent.back() == "history jump 2" && r.svc->model().historyCurrent == 2 && hv.isOpen());
    double lit = 0.0;
    for (int k = 0; k < 20 && lit == 0.0; ++k) { r.frame(); lit = hv.currentAmount(2); }
    assert(lit > 0.0 && lit < 1.0 && hv.currentAmount(3) > 0.0 && hv.currentAmount(3) < 1.0);
    r.settle();
    assert(hv.currentAmount(2) == 1.0 && hv.currentAmount(3) == 0.0);
    // the undo key walks the tree it shows
    r.key('Z', true);
    assert(r.sent.back() == "undo" && r.svc->model().historyCurrent == 1);
    r.settle();
    assert(hv.current() == 1);
    // an edit made elsewhere (a script) while it is open: it shows the new tree
    r.cmd("set ch_2.gain=-6");                              // node 4: a third branch under 1
    r.settle();
    assert(hv.nodeCount() == 5 && hv.current() == 4);
    // Escape closes it, eased; any other key does nothing while it is open
    const size_t mark = r.sent.size();
    r.key(32);
    assert(r.sent.size() == mark);
    r.key(27);
    r.frame();
    r.frame();
    assert(!hv.isOpen() && hv.appearAmount() > 0.0 && hv.appearAmount() < 1.0);
    r.settle();
    assert(hv.appearAmount() == 0.0);
    pass("The history tree (R-HIST-3): Edit ▸ Show History Tree… opens cosmo's view over the model's tree, eased; a node clicked is ONE `history jump` and the highlight travels; the undo key walks it; a script's edit shows; Escape closes it");
}

static void test_clips_are_selected_by_a_box_and_handled_together()
{
    // R-CLIP-11: a drag on empty space draws a box — every clip it touches (MIDI, audio, automation) selected, each lit
    // eased as the box reaches it and unlit as it leaves, the box fading once let go, nothing sent; Shift/Ctrl+click adds
    // or takes out; a selected clip dragged carries the selection — ONE `clips move --by`, with Shift ONE `clips duplicate
    // --by` (the copies selected, where the pointer left them); Delete is ONE `clips delete`; Ctrl+drag draws the box from
    // on a clip; Ctrl+C / Ctrl+V paste the selection at the time bar keeping its spacing, end to end; Ctrl+D after it
    sltest::Rig r("ui-boxselect", 1280, 800);
    r.cmd("project new " + r.song("Box") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");         // ac_1: MIDI on the drums' track
    r.cmd("lane add Extra");                                        // ln_2: a plain lane
    r.cmd("clip add --src vox.wav --at 2 --length 2 --lane ln_2");  // ac_2: audio
    r.cmd("auto create ch_2.gain");                                 // au_1: its track and its clip
    r.cmd("set au_1.length=2");
    const std::string ac = autoClipOf(r, "au_1");
    r.cmd("set " + ac + ".length=2");
    r.cmd("clip move " + ac + " --at 1");
    r.cmd("clip duplicate ac_1 --at 12");
    const std::string far = r.svc->model().clips.back().id;          // no box below reaches it
    r.settle();
    auto &tl = r.app->project().timeline();
    auto sel = [&] { const auto v = tl.selectedClips(); return std::set<std::string>(v.begin(), v.end()); };
    auto join = [&] { std::string s; for (const auto &id : tl.selectedClips()) s += (s.empty() ? "" : " ") + id; return s; };
    const std::set<std::string> three{"ac_1", "ac_2", ac};
    const artboard::Rect origin = world(tl, artboard::Rect{0, 0, 0, 0});
    auto bx = [&](double beat) { return origin.x + tl.beatToX(beat); };
    const double ppb = tl.beatToX(1.0) - tl.beatToX(0.0);
    artboard::Rect c1 = world(tl, tl.clipRect("ac_1"));
    const artboard::Rect c2 = world(tl, tl.clipRect("ac_2")), c3 = world(tl, tl.clipRect(ac));
    const double yTop = cy(c1), yBot = std::max({c1.bottom(), c2.bottom(), c3.bottom()}) - 2.0;
    const size_t mark = r.sent.size();
    // the box from empty space (beat 6 on the drums' track): the clips it reaches lit, eased
    r.app->pointer(1, bx(6.0), yTop, 0, r.now);
    r.app->pointer(0, bx(6.0), yTop, 0, r.now);
    r.frame();
    r.app->pointer(1, bx(3.5), yBot, 0, r.now);
    r.frame();
    assert(tl.boxing() && tl.selectBoxRect().w > 2.0 * ppb && tl.selectBoxAmount() == 1.0);
    assert((sel() == std::set<std::string>{"ac_1", "ac_2"}));
    double lit = 0.0;
    for (int k = 0; k < 10 && lit == 0.0; ++k) { r.frame(); lit = tl.clipSelectAmount("ac_1"); }
    assert(lit > 0.0 && lit < 1.0);                                // eased in, never snapped
    r.app->pointer(1, bx(1.5), yBot, 0, r.now);
    r.frame();
    assert(sel() == three);
    r.pump(400.0);
    assert(tl.clipSelectAmount(ac) == 1.0);
    r.app->pointer(1, bx(3.5), yBot, 0, r.now);                    // back: the automation clip leaves, unlit eased
    r.frame();
    r.frame();
    assert(!tl.clipSelected(ac) && tl.clipSelectAmount(ac) > 0.0 && tl.clipSelectAmount(ac) < 1.0);
    r.app->pointer(1, bx(1.5), yBot, 0, r.now);
    r.frame();
    r.app->pointer(2, bx(1.5), yBot, 0, r.now);
    r.frame();
    assert(!tl.boxing() && tl.selectBoxAmount() > 0.0 && tl.selectBoxAmount() < 1.0); // let go: the box fades
    r.settle();
    assert(tl.selectBoxAmount() == 0.0 && tl.selectBoxRect().w == 0.0 && sel() == three && r.sent.size() == mark); // the window's
    assert(tl.clipSelectAmount("ac_1") == 1.0 && tl.clipSelectAmount(far) == 0.0);
    // Shift+click adds a clip, again takes it out; Ctrl+click the same
    const artboard::Rect c4 = world(tl, tl.clipRect(far));
    auto modClick = [&](double x, double y, bool shift, bool ctrl) {
        r.app->pointer(0, x, y, 0, r.now, false, shift, ctrl);
        r.app->pointer(2, x, y, 0, r.now + 40.0, false, shift, ctrl);
        r.pump(500.0); // never a double-click
    };
    modClick(c4.x + 12.0, cy(c4), true, false);
    assert(sel().size() == 4 && tl.selectedClip() == far);
    modClick(c4.x + 12.0, cy(c4), true, false);
    assert(sel() == three && tl.clipSelectAmount(far) == 0.0);
    modClick(c4.x + 12.0, cy(c4), false, true);
    assert(sel().size() == 4);
    modClick(c4.x + 12.0, cy(c4), false, true);
    assert(sel() == three && r.sent.size() == mark);
    // a click selects one alone; a box with Shift held adds to it
    r.click(c4.x + 12.0, cy(c4));
    r.pump(500.0);
    assert((sel() == std::set<std::string>{far}));
    r.drag(bx(6.0), yTop, bx(1.5), yBot, 6, true, true);
    assert(sel().size() == 4 && r.sent.size() == mark);
    r.settle();
    modClick(c4.x + 12.0, cy(c4), true, false);
    assert(sel() == three);
    // a selected clip dragged carries the selection — the pointer's while held — then ONE line
    r.drag(c1.x + 12.0, cy(c1), c1.x + 12.0 + 4.0 * ppb, cy(c1), 8, false);
    assert(std::fabs(world(tl, tl.clipRect("ac_2")).x - (c2.x + 4.0 * ppb)) < 0.5 && std::fabs(world(tl, tl.clipRect(ac)).x - (c3.x + 4.0 * ppb)) < 0.5);
    r.app->pointer(2, c1.x + 12.0 + 4.0 * ppb, cy(c1), 0, r.now);
    r.frame();
    assert(r.sent.back() == "clips move \"" + join() + "\" --by 4" && sel() == three);
    assert(clipModel(r, "ac_1")->at == 4.0 && clipModel(r, "ac_2")->at == 6.0 && clipModel(r, ac)->at == 5.0 && clipModel(r, far)->at == 12.0);
    r.settle();
    // with Shift: copies where it was let go, the originals staying; the copies selected, at full strength at once
    c1 = world(tl, tl.clipRect("ac_1"));
    const size_t before = r.svc->model().clips.size();
    const std::string moved = join();
    r.drag(c1.x + 12.0, cy(c1), c1.x + 12.0 + 8.0 * ppb, cy(c1), 2, false, true);
    assert(tl.copyAmount() > 0.0 && tl.copyAmount() < 1.0);
    r.settle();
    r.app->pointer(2, c1.x + 12.0 + 8.0 * ppb, cy(c1), 0, r.now, false, true);
    r.frame();
    assert(r.sent.back() == "clips duplicate \"" + moved + "\" --by 8" && r.svc->model().clips.size() == before + 3);
    assert(clipModel(r, "ac_1")->at == 4.0 && sel().size() == 3 && !sel().count("ac_1"));
    for (const auto &id : sel()) assert(tl.clipAlpha(id) == 1.0 && clipModel(r, id)->at >= 12.0);
    r.settle();
    // Delete: ONE line for them all
    const std::string copies = join();
    r.key(46);
    assert(r.sent.back() == "clips delete \"" + copies + "\"" && r.svc->model().clips.size() == before);
    r.settle();
    assert(sel().empty());
    // Ctrl+drag draws the box from ON a clip — nothing moves
    c1 = world(tl, tl.clipRect("ac_1"));
    const artboard::Rect c3b = world(tl, tl.clipRect(ac));
    const size_t mark2 = r.sent.size();
    r.app->pointer(1, c1.x + 12.0, cy(c1), 0, r.now, false, false, true);
    r.app->pointer(0, c1.x + 12.0, cy(c1), 0, r.now, false, false, true);
    r.frame();
    for (int k = 1; k <= 4; ++k)
    {
        r.app->pointer(1, c1.x + 12.0 + k * 0.5 * ppb, yBot, 0, r.now, false, false, true);
        r.frame();
    }
    assert(tl.boxing());
    r.app->pointer(2, c1.x + 12.0 + 2.0 * ppb, std::max(yBot, c3b.bottom() - 2.0), 0, r.now, false, false, true);
    r.settle();
    assert(sel() == three && r.sent.size() == mark2 && clipModel(r, "ac_1")->at == 4.0);
    // Ctrl+C the selection (nothing sent), Ctrl+V at the time bar keeping their spacing; again, end to end
    r.key('C', true);
    assert(r.sent.size() == mark2 && contains(r.app->toastText(), "3 clips copied"));
    r.cmd("transport seek 16");
    r.settle();
    const std::string copied = join();
    r.key('V', true);
    assert(r.sent.back() == "clips duplicate \"" + copied + "\" --by 12" && r.svc->model().clips.size() == before + 3);
    r.settle();
    assert(sel().size() == 3 && !sel().count("ac_1"));
    r.key('V', true);
    assert(r.sent.back() == "clips duplicate \"" + copied + "\" --by 16");
    r.settle();
    // Ctrl+D: copies of the selection after it; a click on empty space selects none
    const std::string last = join();
    r.key('D', true);
    assert(r.sent.back() == "clips duplicate \"" + last + "\"" && r.svc->model().clips.size() == before + 9);
    r.settle();
    r.click(bx(10.0), yTop);                                        // between ac_1 and the far copy
    r.settle();
    assert(sel().empty() && tl.selectedClip().empty());
    pass("Clips selected by a box (R-CLIP-11): a drag on empty space lights every clip it touches, eased, the box fading once let go; Shift/Ctrl+click adds or takes out; the selection dragged is ONE `clips move`, Shift-dropped ONE `clips duplicate`, deleted ONE `clips delete`; Ctrl+drag from a clip; Ctrl+C / Ctrl+V and Ctrl+D on the selection");
}

static void test_clips_are_copied_by_shift_drag_and_ctrl_c_v()
{
    // R-CLIP-9/10: Shift held at the drop duplicates; Ctrl+C / Ctrl+V paste at the time bar, end to end
    sltest::Rig r("ui-clipcopy", 1280, 800);
    r.cmd("project new " + r.song("Copy") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4"); // ac_1 on the drums' track (row 0)
    r.cmd("lane add Extra");                                // a plain lane (row 1)
    r.settle();
    auto &tl = r.app->project().timeline();
    auto clips = [&] { return r.svc->model().clips.size(); };
    struct { sltest::Rig &r; const arstro::solaris::ClipModel *operator()(const std::string &id) const {
        for (const auto &c : r.svc->model().clips) if (c.id == id) return &c;
        return nullptr; } } clipOf{r};
    const artboard::Rect origin = world(tl, artboard::Rect{0, 0, 0, 0});
    artboard::Rect c1 = world(tl, tl.clipRect("ac_1"));
    // Shift held: the copy look eases in while the clip is in hand (the original stays at full strength, a "+")
    const double x1 = origin.x + tl.beatToX(8.0) + 12.0;
    r.drag(c1.x + 12.0, cy(c1), x1, cy(c1), 2, false, true);
    assert(tl.copyAmount() > 0.0 && tl.copyAmount() < 1.0);
    r.settle();
    assert(tl.copyAmount() == 1.0);
    r.app->pointer(2, x1, cy(c1), 0, r.now, false, true);
    r.frame();
    assert(r.sent.back() == "clip duplicate ac_1 --at 8" && clips() == 2);
    assert(clipOf("ac_1")->at == 0.0 && clipOf("ac_2")->at == 8.0 && clipOf("ac_2")->pattern == clipOf("ac_1")->pattern); // linked
    assert(tl.selectedClip() == "ac_2" && tl.clipAlpha("ac_2") == 1.0); // where the pointer left it — not faded in
    r.settle();
    // onto another lane: one line names it
    c1 = world(tl, tl.clipRect("ac_1"));
    const artboard::Rect row1 = world(tl, tl.rowRect(1));
    const double x2 = origin.x + tl.beatToX(4.0) + 12.0;
    r.drag(c1.x + 12.0, cy(c1), x2, cy(row1), 8, true, true);
    assert(r.sent.back() == "clip duplicate ac_1 --at 4 --lane ln_2" && clipOf("ac_3")->lane == "ln_2" && clipOf("ac_1")->lane == "ln_1");
    r.settle();
    // without Shift it still moves
    c1 = world(tl, tl.clipRect("ac_3"));
    r.drag(c1.x + 12.0, cy(c1), c1.x + 12.0 + (tl.beatToX(2.0) - tl.beatToX(0.0)), cy(c1), 8, true, false);
    assert(r.sent.back() == "clip move ac_3 --at 6" && clips() == 3 && tl.copyAmount() < 1.0);
    r.settle();
    // Ctrl+C the selected clip (nothing sent), Ctrl+V at the time bar; again: right after the last copy
    c1 = world(tl, tl.clipRect("ac_1"));
    r.click(c1.x + 12.0, cy(c1));
    r.settle();
    const size_t mark = r.sent.size();
    r.key('C', true);
    assert(r.sent.size() == mark && r.app->toastText().find("Clip copied") != std::string::npos);
    r.cmd("transport seek 12");
    r.settle();
    r.key('V', true);
    assert(r.sent.back() == "clip duplicate ac_1 --at 12" && clipOf("ac_4")->at == 12.0 && clipOf("ac_4")->lane == "ln_1");
    r.settle();
    assert(tl.selectedClip() == "ac_4");
    r.key('V', true);
    assert(r.sent.back() == "clip duplicate ac_1 --at 16");
    r.cmd("transport seek 24");                             // the time bar moved: the next paste goes there
    r.settle();
    r.key('V', true);
    assert(r.sent.back() == "clip duplicate ac_1 --at 24" && clips() == 6);
    r.settle();
    // a piano roll with the keys: its Ctrl+V is the notes', never a clip's
    c1 = world(tl, tl.clipRect("ac_1"));
    r.click(c1.x + 12.0, cy(c1));
    r.click(c1.x + 12.0, cy(c1));
    r.settle();
    auto &roll = *r.app->project().windows().roll(clipOf("ac_1")->pattern);
    const artboard::Rect gw = world(roll, roll.gridRect());
    r.app->pointer(0, gw.x + 30.0, gw.y + 30.0, 0, r.now, false, false, true);
    r.app->pointer(2, gw.x + 30.0, gw.y + 30.0, 0, r.now, false, false, true);
    r.settle();
    const size_t before = r.sent.size();
    r.key('V', true);
    assert(r.sent.size() == before && clips() == 6);
    // R-CLIP-9 amended (the user, 2026-12-03: "1 shift is enough"): Shift seen once in the drag, then let go — still a copy
    {
        r.settle();
        const size_t was = clips();
        c1 = world(tl, tl.clipRect("ac_1"));
        const double x5 = origin.x + tl.beatToX(32.0) + 12.0;
        r.drag(c1.x + 12.0, cy(c1), c1.x + 60.0, cy(c1), 2, false, true);
        r.app->pointer(1, x5, cy(c1), 0, r.now, false, false);
        r.frame();
        r.settle();
        assert(tl.copyAmount() == 1.0);
        r.app->pointer(2, x5, cy(c1), 0, r.now, false, false);
        r.frame();
        assert(r.sent.back() == "clip duplicate ac_1 --at 32" && clips() == was + 1 && clipOf("ac_1")->at == 0.0);
        r.settle();
    }
    pass("Copying clips (R-CLIP-9/10): Shift held at the drop is ONE `clip duplicate --at [--lane]` — the copy look eased, the copy selected where it was let go; without Shift it moves; Ctrl+C / Ctrl+V paste at the time bar, end to end; in a roll Ctrl+V stays the notes'");
}

static void test_the_pointer_says_a_drag_resizes()
{
    // R-UI-14: over a grip that changes a size the pointer is a resize cursor — the zone a press takes — and it stays
    // while the resize is in hand; a window covers what is beneath; a modal is the arrow
    using arstro::solaris_ui::Cursor;
    assert(std::string(arstro::solaris_ui::cursorName(Cursor::ResizeH)) == "ew-resize" &&
           std::string(arstro::solaris_ui::cursorName(Cursor::ResizeDiag)) == "nwse-resize");
    sltest::Rig r("ui-cursor", 1280, 800);
    r.cmd("project new " + r.song("Cursor") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    r.cmd("notes add pt_1 \"C4@0:2\"");
    r.cmd("transport loop 12 16");
    r.settle();
    auto hover = [&](double x, double y) {
        r.app->pointer(1, x, y, 0, r.now);
        r.frame();
        return r.app->cursor();
    };
    auto &tl = r.app->project().timeline();
    // a clip's end ↔, its body the arrow
    const artboard::Rect c = world(tl, tl.clipRect("ac_1"));
    assert(hover(c.right() - 2.0, cy(c)) == Cursor::ResizeH);
    assert(hover(c.x + 20.0, cy(c)) == Cursor::Default);
    // the loop brace's ends ↔ (the lower half of the ruler, as a press takes them); its body moves it: the arrow
    const artboard::Rect br = world(tl, tl.loopRect()), ruler = world(tl, tl.rulerRect());
    const double by = ruler.y + ruler.h * 0.75;
    assert(hover(br.x, by) == Cursor::ResizeH && hover(br.right(), by) == Cursor::ResizeH);
    assert(hover(br.x + br.w * 0.5, by) == Cursor::Default);
    // a clip's end in hand: ↔ wherever the pointer goes, until it is let go
    r.app->pointer(0, c.right() - 2.0, cy(c), 0, r.now);
    r.frame();
    r.app->pointer(1, c.right() + 60.0, cy(c) + 90.0, 0, r.now);
    r.frame();
    assert(r.app->cursor() == Cursor::ResizeH);
    r.app->pointer(2, c.right() + 60.0, cy(c) + 90.0, 0, r.now);
    r.frame();
    assert(r.app->cursor() == Cursor::Default && r.sent.back().rfind("set ac_1.length=", 0) == 0);
    r.settle();
    // the dock's top edge ↕
    auto &dock = r.app->project().dock();
    const artboard::Rect d = world(dock, artboard::Rect{0, 0, dock.width.value(), dock.height.value()});
    assert(hover(d.x + 300.0, d.y + 2.0) == Cursor::ResizeV);
    assert(hover(d.x + 300.0, d.y + 40.0) == Cursor::Default);
    // a roll's window: its corner ⤡; in it a note's end ↔, the pattern's end ↔, a velocity bar ↕ — over the lanes
    const artboard::Rect c2 = world(tl, tl.clipRect("ac_1"));
    r.click(c2.x + 12.0, cy(c2));
    r.click(c2.x + 12.0, cy(c2));
    r.settle();
    auto &wl = r.app->project().windows();
    auto &roll = *wl.roll("pt_1");
    auto *win = wl.window("roll:pt_1");
    const artboard::Rect grip = world(*win, win->gripRect());
    assert(hover(cx(grip), cy(grip)) == Cursor::ResizeDiag);
    const artboard::Rect n = world(roll, roll.noteRect(60, 0.0));
    assert(hover(n.right() - 1.0, cy(n)) == Cursor::ResizeH && hover(n.x + 3.0, cy(n)) == Cursor::Default);
    const artboard::Rect end = world(roll, roll.endRect());
    assert(hover(cx(end), cy(end)) == Cursor::ResizeH);
    const artboard::Rect vel = world(roll, roll.velRect()), rw = world(roll, artboard::Rect{0, 0, 0, 0});
    assert(hover(rw.x + roll.beatToX(0.0) + 1.5, cy(vel)) == Cursor::ResizeV);
    // a window covers what is beneath it: over the window's body, never the lane's clip edge under it
    assert(hover(n.x + 3.0, cy(n)) == Cursor::Default);
    // a modal: the arrow, even over a grip beneath it
    r.app->openSettings();
    r.settle();
    assert(hover(cx(grip), cy(grip)) == Cursor::Default);
    pass("The pointer says a drag resizes (R-UI-14): ↔ a clip's end, the brace's ends, a note's end and the pattern's end; ↕ the dock's top edge and a velocity bar; ⤡ a window's corner — where a press takes them, kept while in hand; a window covers the lanes; a modal is the arrow");
}

static void test_an_automation_is_made_with_its_clip_and_sized_in_its_window()
{
    // R-AUTO-14 (O1) in the window: a fader's menu offers Create Automation — and no Create Pump (R-AUTO-13 withdrawn); the
    // one line makes the automation with its track and its clip; its window says its length, rest and clips, and the
    // Length combo (R-AUTO-12's Loop combo replaced) is ONE line, its label cross-fading
    sltest::Rig r("ui-autolength", 1280, 800);
    r.cmd("project new " + r.song("Length") + ".slp --bpm 120");
    r.cmd("clip add --src " + r.dir + "/kick.wav --at 0 --length 16");
    r.settle();
    auto &dock = r.app->project().dock();
    const std::string ch = r.svc->model().clips[0].track;
    const artboard::Rect fader = world(dock, dock.faderRect(ch));
    r.click(cx(fader), cy(fader), 2);
    r.settle();
    auto item = [&](const std::string &label) {
        for (int k = 0; k < r.app->menu().itemCount(); ++k)
            if (r.app->menu().item(k).label == label) return k;
        return -1;
    };
    assert(r.app->menu().isOpen() && item("Create Automation") >= 0 && item("Create Pump") < 0);
    r.click(r.app->menu().itemRect(item("Create Automation")));
    r.settle();
    const auto &m = r.svc->model();
    assert(sentLine(r, "auto create " + ch + ".gain") && m.automations.size() == 1 && m.automations[0].length == 16.0 && m.automations[0].clips == 1);
    bool track = false, clip = false;
    for (const auto &l : r.svc->model().lanes) track = track || (l.automation == "au_1" && l.name == r.svc->model().automations[0].name);
    for (const auto &c : r.svc->model().clips) clip = clip || (c.kind == "automation" && c.automation == "au_1" && c.at == 0.0 && c.length == 16.0);
    assert(track && clip);
    // its window: a double-click on its row's header
    auto &tl = r.app->project().timeline();
    const artboard::Rect lanes = world(tl, tl.rowRect(0));
    r.app->wheel(lanes.x + 400.0, lanes.y + 10.0, -4.0); // bring its track into view
    r.settle();
    const artboard::Rect head = world(tl, tl.rowRect(autoTrackRow(r, "au_1")));
    r.click(head.x + 30.0, cy(head));                     // a double-click on its track's header: its window
    r.click(head.x + 30.0, cy(head));
    r.settle();
    auto *ap = r.app->project().windows().automationPanel("au_1");
    assert(ap);
    std::vector<std::string> said;
    for (const auto &d : r.wordsOf(*ap)) said.push_back(d.text);
    for (const char *w : {"Length", "Rest", "Clips", "a clip longer repeats it", "before its first clip"}) assert(std::find(said.begin(), said.end(), std::string(w)) != said.end());
    auto &combo = ap->lengthCombo();
    assert(combo.shown() == "4 bars");
    const artboard::Rect field = world(*ap, ap->lengthRect());
    r.click(cx(field), cy(field));
    r.settle();
    assert(combo.isOpen());
    const auto pop = combo.popup();
    r.click(cx(field), field.y + pop.top + 2 * combo.rowHeight - combo.popupScroll() + combo.rowHeight * 0.5); // "1 beat"
    assert(r.sent.back() == "set au_1.length=1" && r.svc->model().automations[0].length == 1.0);
    double lab = 0.0;
    for (int k = 0; k < 20 && lab == 0.0; ++k) { r.frame(); lab = combo.labelAmount(); }
    assert(lab > 0.0 && lab < 1.0);
    r.settle();
    assert(combo.shown() == "1 beat");
    pass("An automation made with its clip (R-AUTO-14): a fader's menu offers Create Automation and no Create Pump; one line makes the automation, its track and its clip; its window says its length, rest and clips; the Length combo is one line, its label cross-fading");
}

static void test_a_recovered_song_is_offered()
{
    // R-SAFE-2 in the window: a song opened with an autosave newer than it — asked, Recover or the saved one
    sltest::Rig r("ui-recover", 1280, 800);
    const std::string song = r.song("Kept") + ".slp", as = song + ".autosave";
    r.cmd("project new " + song + " --bpm 120 --name Kept");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");
    r.cmd("project save");
    r.cmd("project close");
    r.settle();
    // a session that died with edits: the autosave beside the song, newer than it
    auto plant = [&](const std::string &name) {
        std::ifstream in(song);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const auto line = text.find("\nname ");                    // the header's `name = …`, whatever it says now
        assert(line != std::string::npos);
        const auto eq = text.find("= ", line), end = text.find('\n', line + 1);
        text.replace(eq + 2, end - eq - 2, name);
        std::ofstream(as) << text;
        std::filesystem::last_write_time(as, std::filesystem::last_write_time(song) + std::chrono::seconds(5));
    };
    plant("Rescued");
    r.cmd("project open " + song);
    r.settle();
    auto &cf = r.app->confirm();
    assert(cf.isOpen() && r.svc->model().projectName == "Kept");   // the saved one is open until it is answered
    assert(cf.activate(1));                                          // Recover
    r.settle();
    assert(sentLine(r, "project recover " + song) && r.svc->model().projectName == "Rescued" && r.svc->model().dirty);
    // the saved one instead: the autosave is dropped
    r.cmd("project save");
    r.cmd("project close");
    plant("Lost");
    r.cmd("project open " + song);
    r.settle();
    assert(cf.isOpen());
    assert(cf.activate(0));                                          // Open the Saved One
    r.settle();
    assert(sentLine(r, "project discard-recovery " + song) && !std::filesystem::exists(as) && r.svc->model().projectName == "Rescued");
    pass("A recovered song is offered (R-SAFE-2): opened with a newer autosave, the window asks — Recover is `project recover` (the kept edits, unsaved); Open the Saved One is `project discard-recovery`");
}

static void test_a_midi_file_dropped_on_a_track()
{
    // R-MIDI-1 in the window: a .mid in the browser, dragged onto an instrument's track, is ONE `pattern import`
    sltest::Rig r("ui-midi", 1280, 800);
    r.cmd("folder add " + r.dir);
    r.cmd("project new " + r.song("Midi") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                  // ch_2's track ln_1, pt_1
    r.cmd("notes add pt_1 \"C4@0:1 E4@1:1 G4@2:2\"");
    r.cmd("pattern export pt_1 " + r.dir + "/groove.mid");                  // a real file where the browser lists it
    r.settle();
    auto &b = r.app->project().browser();
    auto &tl = r.app->project().timeline();
    r.click(world(b, b.tabRect(0)));
    r.settle();
    r.click(world(b, b.rowRect(0)));                                         // the folder
    r.settle();
    int mid = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).label == "groove.mid") mid = i;
    assert(mid > 0 && b.row(mid).kind == "midi");
    const artboard::Rect from = world(b, b.rowRect(mid)), track = world(tl, tl.rowRect(0));
    const double toX = world(tl, artboard::Rect{tl.beatToX(4.0), 0, 0, 0}).x + 2.0;
    r.drag(cx(from), cy(from), toX, cy(track), 8, false);
    r.app->pointer(2, toX, cy(track), 0, r.now);
    r.settle();
    assert(sentLine(r, "pattern import " + r.dir + "/groove.mid --lane ln_1 --at 4"));
    const auto &m = r.svc->model();
    bool placed = false;
    for (const auto &c : m.clips)
        if (c.at == 4.0 && c.lane == "ln_1" && c.pattern != "pt_1")
            for (const auto &p : m.patterns)
                placed |= p.id == c.pattern && p.notes.size() == 3 && p.notes[2].pitch == 67 && p.notes[2].length == 2.0;
    assert(placed);
    pass("A .mid dropped on an instrument's track is ONE `pattern import --lane --at` — its notes, a clip there (R-MIDI-1)");
}

static void test_space_returns_and_ctrl_space_stays()
{
    // R-TIME-7/8: Space stops back where the time bar was put; Ctrl+Space stops where it is; the cue is marked
    sltest::Rig r("ui-cue", 1280, 800);
    r.cmd("project new " + r.song("Cue") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 16");
    r.settle();
    auto &tl = r.app->project().timeline();
    const auto &t = r.svc->model().transport;
    // the time bar put at beat 6 by a click on the ruler
    const artboard::Rect ruler = world(tl, tl.rulerRect()), origin = world(tl, artboard::Rect{0, 0, 0, 0});
    r.click(origin.x + tl.beatToX(6.0), cy(ruler));                // beatToX is from the timeline's own left edge
    r.settle();
    assert(t.position == 6.0 && t.cue == 6.0 && tl.cueAmount() == 0.0);
    r.key(32);
    assert(r.sent.back() == "transport play" && t.playing);
    double first = 0.0;                                           // the cue's mark fades in with the play
    for (int k = 0; k < 40 && first == 0.0; ++k)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        r.frame();
        first = tl.cueAmount();
    }
    assert(first > 0.0 && first < 1.0 && tl.cueBeat() == 6.0);
    for (int k = 0; k < 30; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
    assert(t.position > 6.0);
    r.key(32);                                                    // Space: back to 6
    assert(r.sent.back() == "transport stop --return" && !t.playing && t.position == 6.0);
    r.frame();
    r.frame();
    assert(tl.cueAmount() > 0.0 && tl.cueAmount() < 1.0);         // and fades out
    // Ctrl+Space: stop where it is — a temporary place: Space plays on from there, and its stop goes back to 6
    r.key(32);
    for (int k = 0; k < 30; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
    r.key(32, true);
    assert(r.sent.back() == "transport stop" && !t.playing && t.position > 6.0 && t.cue == 6.0);
    const double here = t.position;
    r.key(32);
    assert(r.sent.back() == "transport play" && t.playing && t.position > here - 0.1 && t.cue == 6.0); // heard: a latency behind, at first
    for (int k = 0; k < 20; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
    assert(tl.cueBeat() == 6.0);                                  // the mark still stands where the time bar was put
    r.key(32);
    assert(r.sent.back() == "transport stop --return" && t.position == 6.0);
    // the song bar's Stop returns too
    r.key(32, true);                                              // stopped: Ctrl+Space plays as Space does
    for (int k = 0; k < 20; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
    auto &bar = r.app->project().bar();
    r.click(world(bar, bar.hitRect(arstro::solaris_ui::SongBar::kPlay)));
    assert(r.sent.back() == "transport stop --return" && t.position == 6.0);
    pass("Space stops back where the time bar was put, Ctrl+Space stops where it is — a temporary place: the next play starts there and its Space stop still goes back to where the time bar was put; the song bar's Stop returns; the cue is marked on the ruler while playing (R-TIME-7/8)");
}

static void test_the_tempo_is_set_in_the_song_bar()
{
    sltest::Rig r("ui-tempo", 1280, 800);
    r.cmd("project new " + r.song("Tempo") + ".slp --bpm 120");
    r.settle();
    auto &bar = r.app->project().bar();
    const artboard::Rect br = world(bar, bar.hitRect(arstro::solaris_ui::SongBar::kBpm));
    // dragged up ten steps: it is the pointer's, one line per step that moved it
    const size_t mark = r.sent.size();
    r.drag(cx(br), cy(br), cx(br), cy(br) - 10.0 * arstro::solaris_ui::SongBar::kBpmStepPx, 10, false);
    assert(bar.bpmShown() == 130.0);
    std::vector<std::string> lines(r.sent.begin() + (long)mark, r.sent.end());
    // the recognizer reports a drag past its slop, so the first line may cover two steps; after it, each step its own
    assert(lines.size() >= 9 && lines.back() == "set project.bpm=130");
    for (size_t i = 1; i < lines.size(); ++i)
        assert(lines[i] == "set project.bpm=" + std::to_string(130 - (int)(lines.size() - 1 - i)));
    r.app->pointer(2, cx(br), cy(br) - 10.0 * arstro::solaris_ui::SongBar::kBpmStepPx, 0, r.now);
    r.settle();
    assert(r.svc->model().bpm == 130.0 && bar.bpmShown() == 130.0);
    // Shift: a tenth a step
    r.drag(cx(br), cy(br), cx(br), cy(br) + 4.0 * arstro::solaris_ui::SongBar::kBpmStepPx, 4, true, true);
    r.settle();
    assert(r.svc->model().bpm == 129.6 && r.sent.back() == "set project.bpm=129.6");
    // changed from elsewhere: drawn easing there, caught mid-way, never a jump
    r.cmd("set project.bpm=66");
    r.frame();
    r.frame();
    const double mid = bar.bpmShown();
    assert(mid < 129.6 && mid > 66.0);
    r.settle();
    assert(bar.bpmShown() == 66.0);
    // a double-click types one in: ONE line
    r.click(cx(br), cy(br));
    r.click(cx(br), cy(br));
    r.settle();
    auto &menu = r.app->menu();
    assert(menu.isRenaming());
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "72";
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(r.svc->model().bpm == 72.0);
    pass("The tempo is set in the song bar (R-UI-13): dragged, a bpm a step and one `set project.bpm` per step (Shift: a tenth); changed elsewhere it eases there; a double-click types one in");
}

static void test_song_bar_menus_and_settings_sections()
{
    sltest::Rig r("ui-menus", 1024, 640);
    r.cmd("project new " + r.song("Menus") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");
    r.settle();
    auto &bar = r.app->project().bar();
    auto &ms = bar.menus();
    using arstro::solaris_ui::SongBar;
    // R-FAM-1: no Settings button — the menus follow the wordmark; the transport keeps clear of them and a readable name, even at 1024
    assert(ms.x.value() == bar.hitRect(SongBar::kHome).right() + 6.0);
    assert(bar.hitRect(SongBar::kPlay).x >= ms.x.value() + ms.contentWidth() + SongBar::kNameMin);
    // File › Settings… opens the sheet
    assert(ms.menuCount() == 4 && ms.menu(0).title == "File" && ms.menu(1).title == "Edit" && ms.menu(2).title == "Song" && ms.menu(3).title == "View");
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    r.click(world(ms, ms.itemRect(0, rowOf(ms, 0, "Settings\xE2\x80\xA6"))));
    r.settle();
    assert(r.app->settings().isOpen() && ms.openIndex() == -1);
    r.key(27);
    r.settle();
    // File › Save is `project save`
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    assert(ms.openIndex() == 0);
    r.click(world(ms, ms.itemRect(0, rowOf(ms, 0, "Save"))));
    r.settle();
    assert(sentLine(r, "project save") && ms.openIndex() == -1);
    // Edit names what undo would take back, and is the `undo` line
    r.cmd("set ch_2.gain=-3");
    r.settle();
    assert(contains(ms.menu(1).items[0].label, "Undo set ch_2.gain"));
    r.click(world(ms, ms.titleRect(1)));
    r.settle();
    r.click(world(ms, ms.itemRect(1, 0)));
    r.settle();
    assert(sentLine(r, "undo") && r.svc->model().strips[0].gain == 0.0);
    // Song › Add Bus
    r.click(world(ms, ms.titleRect(2)));
    r.settle();
    r.click(world(ms, ms.itemRect(2, 1)));
    r.settle();
    assert(sentLine(r, "strip add --kind bus"));
    // Song › Quantize Clip: the selected note clip's pattern, at the lanes' snap step — one line (R-UI-3)
    r.app->project().timeline().selectClip("ac_1");
    r.settle();
    r.click(world(ms, ms.titleRect(2)));
    r.settle();
    assert(ms.menu(2).items[4].label == "Add Instrument\xE2\x80\xA6" && ms.menu(2).items[5].separator && ms.menu(2).items[6].label == "Quantize Clip"); // R-UI-16: before Quantize, a rule between
    r.click(world(ms, ms.itemRect(2, 6)));
    r.settle();
    {
        char grid[32];
        std::snprintf(grid, sizeof grid, "%.10g", std::min(4.0, std::max(1.0 / 32.0, r.app->project().timeline().snapStep())));
        assert(sentLine(r, std::string("pattern quantize pt_1 --grid ") + grid) && r.svc->model().lastError.empty());
    }
    // a press outside an open menu closes it
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    r.click(400.0, 400.0);
    r.settle();
    assert(ms.openIndex() == -1);
    // View › Hide Mixer folds the dock, eased; Hide Browser folds the browser, eased; Metronome is a setting
    auto &ps = r.app->project();
    const double dock0 = ps.dockHeight();
    r.click(world(ms, ms.titleRect(3)));
    r.settle();
    assert(ms.menu(3).items[0].label == "Hide Mixer");
    r.click(world(ms, ms.itemRect(3, 0)));
    r.frame();
    r.frame();
    assert(ps.dockHeight() < dock0 && ps.dockHeight() > arstro::solaris_ui::MixerDock::kTabsH);
    r.settle();
    assert(ps.dockHeight() == arstro::solaris_ui::MixerDock::kTabsH && ms.menu(3).items[0].label == "Show Mixer");
    r.click(world(ms, ms.titleRect(3)));
    r.settle();
    r.click(world(ms, ms.itemRect(3, 1)));
    r.frame();
    r.frame();
    assert(ps.browserWidth() > 0.0 && ps.browserWidth() < arstro::solaris_ui::Browser::kWidth);
    r.settle();
    assert(ps.browserWidth() == 0.0);
    r.click(world(ms, ms.titleRect(3)));
    r.settle();
    r.click(world(ms, ms.itemRect(3, rowOf(ms, 3, "Metronome: Off"))));
    r.settle();
    assert(sentLine(r, "settings set metronome=on") && r.svc->model().settings.metronome);
    // the settings sheet's pages: a combo's row, a toggle — each a `settings set` line
    r.app->openSettings();
    r.settle();
    using arstro::solaris_ui::SettingsSheet;
    auto &sheet = r.app->settings();
    r.click(sheet.railRect(SettingsSheet::kNewSongs));
    r.settle();
    r.click(sheet.controlRect(SettingsSheet::kNewBpm));
    r.settle();
    r.click(sheet.optionRect(SettingsSheet::kNewBpm, 4)); // 128
    r.settle();
    assert(sentLine(r, "settings set newBpm=128") && r.svc->model().settings.newBpm == 128.0);
    r.click(sheet.railRect(SettingsSheet::kInterface));
    r.settle();
    r.click(sheet.controlRect(SettingsSheet::kMotion));
    r.settle();
    assert(sentLine(r, "settings set reducedMotion=on") && artboard::reducedMotion()); // the setting reaches every primitive
    r.cmd("settings set reducedMotion=off");
    r.settle();
    assert(!artboard::reducedMotion());
    // R-UI-3 (amended): the wordmark IS Home — no Home button; a click on it asks about unsaved changes, then goes Home
    r.key(27); // the settings sheet above is still open: close it
    r.settle();
    {
        const artboard::Rect wm = world(bar, bar.hitRect(SongBar::kHome));
        assert(wm.x < 20.0 && wm.right() < ms.x.value());
        r.cmd("set project.bpm=121"); // an unsaved edit
        r.settle();
        r.click(cx(wm), cy(wm));
        r.settle();
        assert(r.app->confirm().isOpen() && r.app->screen() == "project"); // the song is unsaved: asked first
        r.key(27);
        r.settle();
        r.cmd("project save");
        r.settle();
        r.click(cx(wm), cy(wm));
        r.settle();
        assert(sentLine(r, "project close") && r.app->screen() == "home");
    }
    pass("Song bar: the wordmark is Home (no Home button, no Settings button: File \xE2\x80\xBA Settings\xE2\x80\xA6); File/Edit/Song/View are command lines (Edit names its undo); outside press closes; View folds the dock and browser, eased; new settings rows are lines");
}

static void test_device_window_lists_parameters_and_binds_them()
{
    sltest::Rig r("ui-window", 1800, 1000);                         // room for Pulsar's 1100-wide window to be dragged
    r.cmd("project new " + r.song("Window") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");        // ch_2, dv_1
    r.settle();
    auto &d = r.app->project().dock();
    auto &wl = r.app->project().windows();
    // double-clicking an instrument strip's name opens its synth's window
    const artboard::Rect card = world(d, d.cardRect("ch_2"));
    r.click(card.x + 20.0, card.y + 16.0);
    r.click(card.x + 20.0, card.y + 16.0);
    r.settle();
    assert(wl.isOpen("dev:dv_1"));
    auto &w = *wl.window("dev:dv_1");
    auto &p = *wl.devicePanel("dv_1");
    // dragged by its title, it follows the pointer exactly
    const artboard::Rect t0 = world(w, w.titleRect());
    const double x0 = w.x.value(), y0 = w.y.value();
    r.drag(t0.x + 40.0, cy(t0), t0.x - 60.0, cy(t0) + 30.0, 6);
    assert(std::fabs(w.x.value() - (x0 - 100.0)) < 0.5 && std::fabs(w.y.value() - (y0 + 30.0)) < 0.5);
    // the parameter changed last is lit — whoever changed it — and the light moves, eased
    r.cmd("set dv_1.filter.cutoff=900");
    r.frame();
    r.frame();
    const double mid = p.litAmount("filter.cutoff");
    assert(mid > 0.0 && mid < 1.0);
    r.settle();
    assert(p.litAmount("filter.cutoff") == 1.0 && r.svc->model().strips[0].devices[0].lastChanged == "filter.cutoff");
    r.cmd("set dv_1.filter.res=0.5");
    r.settle();
    assert(p.litAmount("filter.res") == 1.0 && p.litAmount("filter.cutoff") == 0.0);
    // a parameter's menu: Create Automation is ONE line, and the row then says what decides it
    int cut = -1;
    for (int i = 0; i < p.rowCount(); ++i)
        if (p.rowParam(i) == "filter.cutoff") cut = i;
    p.reveal("filter.cutoff");
    r.settle();
    const artboard::Rect row = world(p, p.rowRect(cut));
    auto &menu = r.app->menu();
    r.click(row.x + 20.0, cy(row), 2);
    r.settle();
    int create = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Create Automation") create = i;   // (R-UI-36: under the lab's own "Modulate by …")
    assert(menu.isOpen() && menu.item(0).label == "Modulate by lfo 1" && create > 0);
    r.click(menu.itemRect(create));
    r.settle();
    assert(sentLine(r, "auto create dv_1.filter.cutoff") && p.readout("filter.cutoff") == "auto au_1");
    // Formula… is cosmo's field: what is typed becomes `set <address>=<formula>`
    r.click(row.x + 20.0, cy(row), 2);
    r.settle();
    int formula = -1, clear = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
    {
        if (menu.item(i).label == "Formula\xE2\x80\xA6") formula = i;
        if (menu.item(i).label == "Clear Binding") clear = i;
    }
    assert(formula >= 0 && clear >= 0);
    r.click(menu.itemRect(formula));
    r.settle();
    assert(menu.isRenaming());
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "=au_1*2";
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(sentLine(r, "set dv_1.filter.cutoff==au_1*2") && p.readout("filter.cutoff") == "= au_1*2");
    // Clear Binding: its own number again
    r.click(row.x + 20.0, cy(row), 2);
    r.settle();
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Clear Binding") clear = i;
    r.click(menu.itemRect(clear));
    r.settle();
    assert(sentLine(r, "bind clear dv_1.filter.cutoff") && p.readout("filter.cutoff") == "900 Hz");
    // × closes it, fading; while closing it takes no input
    r.click(world(w, w.closeRect()));
    r.frame();
    r.frame();
    assert(!w.isOpen() && w.appearAmount() > 0.0 && w.appearAmount() < 1.0);
    r.settle();
    assert(w.appearAmount() == 0.0);
    pass("Device window: an instrument's name opens it; dragged by its title exactly; the last change lit and moving (eased); Create Automation / Formula / Clear Binding are lines and the row says what decides it; × fades it out");
}

static void test_automation_clips_draw_and_edit_curves()
{
    // R-AUTO-14 (with R-AUTO-6): an automation made from a shell grows in as a TRACK under its strip's and a clip on it;
    // in the clip a click adds a point, a drag follows exactly and is one move, a shell's edit eases every clip of it, a
    // point's menu shapes it, a double-click deletes it; a click in a REPEAT adds the point at its place in the cycle;
    // the clip's menu — Duplicate (linked), Make unique, Length ▸ — each one line; its track's menu deletes it
    sltest::Rig r("ui-auto", 1280, 800);
    r.cmd("project new " + r.song("Auto") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");   // ch_2, dv_1, its track ln_1
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &menu = r.app->menu();
    auto clipOf = [&](const std::string &id) -> arstro::solaris::ClipModel {
        for (const auto &c : r.svc->model().clips)
            if (c.id == id) return c;
        return arstro::solaris::ClipModel{};
    };
    r.cmd("auto create ch_2.gain");
    const std::string ac = autoClipOf(r, "au_1");
    double grow = -1;
    for (int k = 0; k < 20 && grow < 0; ++k)
    {
        r.frame();
        const double a = tl.clipAlpha(ac);
        if (a > 0.0 && a < 1.0) grow = a;
    }
    r.settle();
    assert(grow > 0.0 && tl.autoCount() == 1 && tl.autoClipRect(ac).h > 0.0 && autoTrackRow(r, "au_1") == 1); // under the synth's track
    const artboard::Rect area = world(tl, tl.autoClipRect(ac));
    assert(area.y > world(tl, tl.rowRect(1)).y && area.bottom() < world(tl, tl.rowRect(1)).bottom());
    // a click in its curve adds a point at the snapped beat and the value under the pointer
    const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
    r.click(tw.x + tl.beatToX(2.0) + 1.0, area.y + area.h * 0.25);
    r.settle();
    bool added = false;
    for (const auto &l : r.sent) added |= l.rfind("auto point add au_1 --at 2 --value ", 0) == 0;
    assert(added && r.svc->model().automations[0].points.size() == 3);
    // a point dragged follows the pointer EXACTLY; let go it is ONE `auto point move`, and stays
    const artboard::Point p1 = tl.autoPointAt(ac, 1);
    const double x3 = tl.beatToX(3.0);
    r.drag(tw.x + p1.x, tw.y + p1.y, tw.x + x3, tw.y + p1.y + 6.0, 6, false); // down: within the clip's range
    const artboard::Point held = tl.autoDragPoint();
    if (std::fabs(held.x - x3) >= 0.5 || std::fabs(held.y - (p1.y + 6.0)) >= 0.5) std::printf("    held %.2f,%.2f want %.2f,%.2f\n", held.x, held.y, x3, p1.y + 6.0);
    assert(std::fabs(held.x - x3) < 0.5 && std::fabs(held.y - (p1.y + 6.0)) < 0.5);
    assert(std::fabs(tl.autoPointAt(ac, 1).x - x3) < 0.5 && std::fabs(tl.autoPointAt(ac, 1).y - (p1.y + 6.0)) < 0.5); // drawn there, not easing after it
    r.app->pointer(2, tw.x + x3, tw.y + p1.y + 6.0, 0, r.now);
    r.settle();
    bool moved = false;
    for (const auto &l : r.sent) moved |= l.rfind("auto point move au_1 --at 2 --to 3 --value ", 0) == 0;
    assert(moved && r.svc->model().automations[0].points[1].at == 3.0);
    assert(std::fabs(tl.autoPointAt(ac, 1).x - x3) < 0.5);           // where it was let go: nothing jumps
    // a curve changed from a shell EASES there
    r.cmd("auto point move au_1 --at 3 --value -40");
    r.frame();
    r.frame();
    assert(tl.autoEase("au_1") > 0.0 && tl.autoEase("au_1") < 1.0);
    r.settle();
    assert(tl.autoEase("au_1") == 1.0);
    // right-click a point: its shapes; Hold is one line
    const artboard::Point p0 = tl.autoPointAt(ac, 0);
    r.click(tw.x + p0.x + 1.0, tw.y + p0.y, 2);
    r.settle();
    int hold = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label.rfind("Hold", 0) == 0) hold = i;
    assert(menu.isOpen() && hold >= 0);
    r.click(menu.itemRect(hold));
    r.settle();
    assert(sentLine(r, "auto point shape au_1 --at 0 --shape hold") && r.svc->model().automations[0].points[0].shape == "hold");
    // a double-click on a point deletes it
    const artboard::Point pm = tl.autoPointAt(ac, 1);
    r.click(tw.x + pm.x, tw.y + pm.y);
    r.click(tw.x + pm.x, tw.y + pm.y);
    r.settle();
    assert(sentLine(r, "auto point delete au_1 --at 3") && r.svc->model().automations[0].points.size() == 2);
    // the clip's menu, away from a point: Length ▸ 1 bar — ONE line; the clip now repeats it
    auto clipMenu = [&](const std::string &id, const std::string &label) {
        const artboard::Rect cr = world(tl, tl.autoClipRect(id));
        r.click(cr.x + cr.w * 0.6, cr.y + cr.h * 0.5, 2);
        r.settle();
        int k = -1;
        for (int i = 0; i < menu.itemCount(); ++i)
            if (menu.item(i).label.rfind(label, 0) == 0) k = i;
        if (k < 0) for (int i = 0; i < menu.itemCount(); ++i) std::printf("    menu: %s\n", menu.item(i).label.c_str());
        assert(menu.isOpen() && k >= 0);
        r.click(menu.itemRect(k));
        r.settle();
    };
    assert(r.svc->model().automations[0].length == 16.0);
    clipMenu(ac, "Length");
    int bar = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "1 bar") bar = i;
    assert(menu.isOpen() && bar >= 0);
    r.click(menu.itemRect(bar));
    r.settle();
    assert(sentLine(r, "set au_1.length=4") && r.svc->model().automations[0].length == 4.0 && clipOf(ac).length == 4.0); // its length 0: it follows
    r.cmd("set " + ac + ".length=12");                                // longer: it repeats it (as a resize would, R-CLIP-7)
    r.settle();
    // a click in its third pass adds the point at its place in the cycle — never past the first pass
    const artboard::Rect cr = world(tl, tl.autoClipRect(ac));
    r.click(tw.x + tl.beatToX(9.0) + 1.0, cr.y + cr.h * 0.5);
    r.settle();
    bool inCycle = false;
    for (const auto &l : r.sent) inCycle |= l.rfind("auto point add au_1 --at 1 --value ", 0) == 0;
    assert(inCycle);
    // Duplicate: a linked copy right after it; Make unique: its own curve, still driving ch_2.gain
    clipMenu(ac, "Duplicate");
    assert(sentLine(r, "clip duplicate " + ac) && r.svc->model().automations[0].clips == 2);
    std::string copy;
    for (const auto &c : r.svc->model().clips)
        if (c.automation == "au_1" && c.id != ac) copy = c.id;
    assert(!copy.empty() && clipOf(copy).linked == 2);
    clipMenu(copy, "Make Unique");
    assert(sentLine(r, "clip unique " + copy) && clipOf(copy).automation == "au_2" && r.svc->model().automations.size() == 2);
    // its track's menu: Delete Automation — the formulas that read it, its copy, its clips and its track go with it
    const artboard::Rect head = world(tl, tl.rowRect(autoTrackRow(r, "au_1")));
    r.click(head.x + 30.0, cy(head), 2);
    r.settle();
    int del = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Delete Automation") del = i;
    assert(menu.isOpen() && del >= 0);
    r.click(menu.itemRect(del));
    r.settle();
    assert(sentLine(r, "auto delete au_1 --unbind") && r.svc->model().automations.empty() && r.svc->model().bindings.empty() && autoTrackRow(r, "au_1") < 0);
    pass("Automation clips (R-AUTO-14, R-AUTO-6): made from a shell, a track under its strip's and a clip that grows in; in the clip a click adds, a drag follows exactly and is one move, a shell's edit eases, a point's menu shapes, a double-click deletes; a click in a repeat lands in the cycle; Length ▸, Duplicate (linked), Make unique each one line; its track's menu deletes it all");
}

static void test_automation_clips_copy_like_midi_clips()
{
    // R-AUTO-14 (R-CLIP-7/9/10): an automation clip is copied as a MIDI clip is — Shift-drag by its name is ONE `clip
    // duplicate --at`, linked; Ctrl+C / Ctrl+V pastes it at the time bar; its end dragged is the pointer's while held and
    // ONE `set <ac>.length=` (it repeats its automation further); a shell's edit eases EVERY clip of it at once
    sltest::Rig r("ui-autocopy", 1280, 800);
    r.cmd("project new " + r.song("AutoCopy") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 16");
    r.cmd("auto create ch_2.gain");
    r.cmd("set au_1.length=1");
    r.cmd("auto point move au_1 --at 0 --value -24");
    r.cmd("auto point add au_1 --at 0.5 --value 0");
    const std::string ac = autoClipOf(r, "au_1");
    r.cmd("set " + ac + ".length=4");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto clipsOf = [&] {
        std::vector<arstro::solaris::ClipModel> v;
        for (const auto &c : r.svc->model().clips)
            if (c.automation == "au_1") v.push_back(c);
        return v;
    };
    // Shift-drag by its name to beat 8: ONE duplicate there, linked
    const artboard::Rect c1 = world(tl, tl.clipRect(ac));
    const double x8 = world(tl, artboard::Rect{tl.beatToX(8.0), 0, 0, 0}).x;
    r.drag(c1.x + 12.0, c1.y + 6.0, x8 + 12.0, c1.y + 6.0, 8, true, true);
    r.settle();
    assert(sentLine(r, "clip duplicate " + ac + " --at 8") && clipsOf().size() == 2 && clipsOf()[1].linked == 2);
    const std::string copy = clipsOf()[1].id;
    // Ctrl+C on it, the time bar at 12, Ctrl+V: ONE duplicate there
    r.click(c1.x + 12.0, c1.y + 6.0);
    r.settle();
    r.key('C', true);
    r.cmd("transport seek 12");
    r.settle();
    r.key('V', true);
    r.settle();
    assert(sentLine(r, "clip duplicate " + ac + " --at 12") && clipsOf().size() == 3);
    // its end dragged two beats on: the pointer's while held, then ONE line
    const artboard::Rect c2 = world(tl, tl.clipRect(ac));
    const double twoBeats = tl.beatToX(2.0) - tl.beatToX(0.0);
    r.drag(c2.right() - 2.0, cy(c2), c2.right() - 2.0 + twoBeats, cy(c2), 8, false);
    assert(std::fabs(world(tl, tl.clipRect(ac)).right() - (c2.right() + twoBeats)) < 1.0);
    r.app->pointer(2, c2.right() - 2.0 + twoBeats, cy(c2), 0, r.now);
    r.settle();
    assert(sentLine(r, "set " + ac + ".length=6"));
    // a shell's edit to its automation: every clip of it eases there together, caught mid-way
    const double y0 = tl.autoPointAt(ac, 0).y, y1 = tl.autoPointAt(copy, 0).y;
    r.cmd("auto point move au_1 --at 0 --value -6");
    r.frame();
    r.frame();
    const double m0 = tl.autoPointAt(ac, 0).y, m1 = tl.autoPointAt(copy, 0).y;
    r.settle();
    const double e0 = tl.autoPointAt(ac, 0).y;
    assert(m0 != y0 && m0 != e0 && std::fabs((m0 - y0) - (m1 - y1)) < 1e-9);
    pass("Automation clips are copied as MIDI clips (R-AUTO-14, R-CLIP-7/9/10): Shift-drag by its name is ONE `clip duplicate --at`, linked; Ctrl+C / Ctrl+V at the time bar; its end the pointer's, then ONE `set .length=`; a shell's edit eases every clip of it together");
}

static void test_bezier_handles_and_the_automation_window()
{
    sltest::Rig r("ui-bezier", 1280, 800);
    r.cmd("project new " + r.song("Bezier") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");    // ch_2
    r.cmd("auto create ch_2.pan");                             // au_1: −1 … 1, flat at 0 from beat 0 to 16
    r.cmd("auto point add au_1 --at 4 --value 0.5");
    r.cmd("auto point add au_1 --at 8 --value -0.5");
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
    const std::string ac = autoClipOf(r, "au_1"); // R-AUTO-14: its clip, where its curve is drawn and edited
    auto lines = [&](const std::string &prefix) {
        int n = 0;
        for (const auto &l : r.sent) n += l.rfind(prefix, 0) == 0;
        return n;
    };
    auto near = [](artboard::Point a, double x, double y) { return std::fabs(a.x - x) < 0.5 && std::fabs(a.y - y) < 0.5; };
    // ── Alt-drag a point pulls out SYMMETRIC handles; the one under the pointer follows it exactly ──
    const artboard::Point p1 = tl.autoPointAt(ac, 1);
    const double hx = p1.x + 40.0, hy = p1.y - 5.0; // inside the clip's range (a pan's −1 … 1 spans ~20 px)
    const size_t before = r.sent.size();
    r.app->pointer(1, tw.x + p1.x, tw.y + p1.y, 0, r.now, true);
    r.app->pointer(0, tw.x + p1.x, tw.y + p1.y, 0, r.now, true);
    r.frame();
    for (int k = 1; k <= 6; ++k)
    {
        r.app->pointer(1, tw.x + p1.x + (hx - p1.x) * k / 6.0, tw.y + p1.y + (hy - p1.y) * k / 6.0, 0, r.now, true);
        r.frame();
    }
    assert(near(tl.autoHandleAt(ac, 1, 2), hx, hy));                 // under the pointer, not easing after it
    assert(near(tl.autoHandleAt(ac, 1, 1), 2.0 * p1.x - hx, 2.0 * p1.y - hy)); // the in-handle its mirror
    assert(near(tl.autoPointAt(ac, 1), p1.x, p1.y));                 // the point itself stays
    assert(r.sent.size() == before);                                      // nothing sent while held
    r.app->pointer(2, tw.x + hx, tw.y + hy, 0, r.now, true);
    r.frame();
    assert(r.sent.size() == before + 1 && lines("auto point shape au_1 --at 4 --shape bezier --speed-in ") == 1); // ONE line
    assert(near(tl.autoHandleAt(ac, 1, 2), hx, hy) && tl.autoEase("au_1") == 1.0); // where it was let go: nothing jumps
    r.settle();
    assert(near(tl.autoHandleAt(ac, 1, 2), hx, hy) && tl.autoEase("au_1") == 1.0);
    {
        const auto &pt = r.svc->model().automations[0].points[1];
        assert(pt.shape == "bezier" && pt.speedIn == pt.speedOut && pt.speedOut > 0.0); // pulled up and right: rising through the point
    }
    // ── a handle dragged: the opposite one MIRRORS ──
    const double h2x = hx + 14.0, h2y = hy + 10.0;
    r.drag(tw.x + hx, tw.y + hy, tw.x + h2x, tw.y + h2y, 6, false);
    assert(near(tl.autoHandleAt(ac, 1, 2), h2x, h2y) && near(tl.autoHandleAt(ac, 1, 1), 2.0 * p1.x - h2x, 2.0 * p1.y - h2y));
    r.app->pointer(2, tw.x + h2x, tw.y + h2y, 0, r.now);
    r.settle();
    assert(lines("auto point shape au_1 --at 4 --shape bezier") == 2 && near(tl.autoHandleAt(ac, 1, 2), h2x, h2y));
    // ── Alt on a handle BREAKS the symmetry: only the in-handle moves ──
    const artboard::Point in0 = tl.autoHandleAt(ac, 1, 1);
    const double i2x = in0.x - 10.0, i2y = in0.y + 12.0;
    r.app->pointer(1, tw.x + in0.x, tw.y + in0.y, 0, r.now, true);
    r.app->pointer(0, tw.x + in0.x, tw.y + in0.y, 0, r.now, true);
    r.frame();
    for (int k = 1; k <= 6; ++k)
    {
        r.app->pointer(1, tw.x + in0.x + (i2x - in0.x) * k / 6.0, tw.y + in0.y + (i2y - in0.y) * k / 6.0, 0, r.now, true);
        r.frame();
    }
    assert(near(tl.autoHandleAt(ac, 1, 1), i2x, i2y) && near(tl.autoHandleAt(ac, 1, 2), h2x, h2y));
    r.app->pointer(2, tw.x + i2x, tw.y + i2y, 0, r.now, true);
    r.settle();
    {
        const auto &pt = r.svc->model().automations[0].points[1];
        assert(lines("auto point shape au_1 --at 4 --shape bezier") == 3 && pt.speedIn != pt.speedOut); // a cusp
    }
    assert(near(tl.autoHandleAt(ac, 1, 1), i2x, i2y));
    // ── a handle a shell moves EASES there ──
    const artboard::Point o0 = tl.autoHandleAt(ac, 1, 2);
    r.cmd("auto point shape au_1 --at 4 --speed-out 0 --influence-out 80");
    r.frame();
    r.frame();
    const artboard::Point oMid = tl.autoHandleAt(ac, 1, 2);
    assert(tl.autoEase("au_1") > 0.0 && tl.autoEase("au_1") < 1.0 && std::fabs(oMid.x - o0.x) > 0.5);
    r.settle();
    const artboard::Point o1 = tl.autoHandleAt(ac, 1, 2);
    assert(std::fabs(o1.y - p1.y) < 0.5 && std::fabs(o1.x - (p1.x + 0.8 * 4.0 * tl.pxPerBeat())) < 0.5 && std::fabs(oMid.x - o1.x) > 0.5);

    // ── double-click its TRACK's header: the automation's window, fading in ──
    auto &wl = r.app->project().windows();
    const artboard::Rect row = world(tl, tl.rowRect(autoTrackRow(r, "au_1")));
    r.click(row.x + 30.0, cy(row));
    r.click(row.x + 30.0, cy(row));
    r.frame();
    r.frame();
    assert(wl.isOpen("auto:au_1") && wl.window("auto:au_1")->appearAmount() > 0.0 && wl.window("auto:au_1")->appearAmount() < 1.0);
    r.settle();
    auto &w = *wl.window("auto:au_1");
    auto &panel = *wl.automationPanel("au_1");
    const auto &am = r.svc->model().automations[0];
    // the facts, all the model's: name, id, range, made from, its points, what reads it (with the formula), now
    const std::string facts = panel.text();
    assert(contains(facts, am.name) && contains(facts, "au_1") && contains(facts, "Made from  ch_2.pan") && contains(facts, "POINTS \xC2\xB7 4"));
    assert(contains(facts, "beat 4  0.50  bezier") && contains(facts, "beat 8  -0.50  linear") && contains(facts, "ch_2.pan  =au_1"));
    assert(w.title() == "Automation \xE2\x80\x94 " + am.name && panel.nowTarget() == am.now);
    // the value at the playhead is the model's, and EASES to a seek
    r.cmd("transport seek 6");
    r.frame();
    r.frame();
    const double nowWant = r.svc->model().automations[0].now;
    assert(panel.nowTarget() == nowWant && std::fabs(panel.nowLive() - nowWant) > 1e-6);
    r.settle();
    assert(panel.nowLive() == nowWant && nowWant != 0.0);
    // its rows update eased: a point added from a shell fades its row in
    r.cmd("auto point add au_1 --at 12 --value 0.25");
    r.frame();
    r.frame();
    std::string key;
    for (const auto &k : panel.rowKeys())
        if (k.rfind("pt:12|", 0) == 0) key = k;
    assert(!key.empty() && panel.rowAlpha(key) > 0.0 && panel.rowAlpha(key) < 1.0);
    r.settle();
    assert(panel.rowAlpha(key) == 1.0);
    // Rename: cosmo's field; what is typed is ONE line, and the window and the row follow
    r.click(world(panel, panel.renameRect()));
    r.settle();
    auto &menu = r.app->menu();
    assert(menu.isRenaming());
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "Wobble";
    r.app->key(typed);
    r.key(13);
    r.frame();
    r.frame();
    assert(sentLine(r, "set au_1.name=Wobble") && r.svc->model().automations[0].name == "Wobble");
    assert(w.title() == "Automation \xE2\x80\x94 Wobble" && panel.rowAlpha("name:Wobble") > 0.0 && panel.rowAlpha("name:Wobble") < 1.0);
    r.settle();
    // × closes it; a double-click on the CURVE away from a point opens it again — and adds no point
    r.click(world(w, w.closeRect()));
    r.settle();
    assert(!wl.isOpen("auto:au_1"));
    const int adds = lines("auto point add");
    const double bx = tw.x + tl.beatToX(10.0), by = tw.y + tl.autoClipRect(ac).y + 4.0;
    r.click(bx, by);
    r.frame();
    assert(tl.autoPendingAmount() > 0.0 && lines("auto point add") == adds);   // a ghost at once; the line waits
    r.click(bx, by);
    r.settle();
    assert(wl.isOpen("auto:au_1") && lines("auto point add") == adds && r.svc->model().automations[0].points.size() == 5);
    assert(tl.autoPendingAmount() == 0.0);
    // a single click still adds — once the double-click has had its chance
    r.click(world(w, w.closeRect()));
    r.settle();
    r.click(bx, by);
    r.pump(160.0);
    assert(lines("auto point add") == adds);
    r.settle();
    assert(lines("auto point add au_1 --at 10 --value ") == 1 && r.svc->model().automations[0].points.size() == 6);
    // a double-click ON a point still deletes it
    const artboard::Point p3 = tl.autoPointAt(ac, 3);
    r.click(tw.x + p3.x, tw.y + p3.y);
    r.click(tw.x + p3.x, tw.y + p3.y);
    r.settle();
    assert(sentLine(r, "auto point delete au_1 --at 10") && r.svc->model().automations[0].points.size() == 5 && !wl.isOpen("auto:au_1"));
    pass("Bezier and the automation's window: Alt-drag pulls symmetric handles, a handle mirrors, Alt breaks it — under the pointer while held, ONE line, "
         "nothing jumps; a shell's handle eases; its track's header double-clicked opens the window (fading) with the model's facts, now eased, rows eased, Rename one line; "
         "a curve double-click opens it and adds nothing; a point double-click still deletes (R-AUTO-10, R-AUTO-11)");
}

static void test_the_rolls_lane_draws_the_wheels()
{
    // R-MIDI-3: Vel | Bend | Mod beside the roll's lane (the view's, cross-faded); on a wheel's lane a click adds a
    // point, a point dragged up or down lands its value, a double-click removes it — each ONE line; a shell's change eases
    sltest::Rig r("ui-lanes", 1280, 800);
    r.cmd("project new " + r.song("Lanes") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    const std::string pt = r.svc->model().clips[0].pattern;
    r.cmd("note add " + pt + " --pitch 60 --at 0 --length 4");
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openRoll(pt);
    r.settle();
    auto &roll = *wl.roll(pt);
    using PR = arstro::solaris_ui::PianoRoll;
    assert(roll.lane() == PR::LaneVelocity && roll.laneAmount(0) == 1.0);
    r.click(world(roll, roll.laneTabRect(PR::LaneBend)));
    r.frame();
    r.frame();
    assert(roll.lane() == PR::LaneBend && roll.laneAmount(1) > 0.0 && roll.laneAmount(1) < 1.0 && roll.laneAmount(0) > 0.0); // cross-fading
    r.settle();
    assert(roll.laneAmount(1) == 1.0 && roll.laneAmount(0) == 0.0);
    const artboard::Rect rw = world(roll, artboard::Rect{0, 0, 0, 0}), vel = world(roll, roll.velRect());
    const double top = vel.y + 6.0, h = PR::kVelH - 12.0;
    auto yOf = [&](double v) { return top + (1.0 - (v + 1.0) * 0.5) * h; }; // the bend lane: −1 at the bottom, +1 at the top
    // a click: a point at the snapped beat and the height's value
    r.click(rw.x + roll.beatToX(1.0), yOf(0.5));
    assert(sentLine(r, "expr add " + pt + " --lane bend --at 1 --value 0.5"));
    r.settle();
    assert(roll.exprLive("bend", 1.0) == 0.5);
    // dragged down: the pointer's own value while held, ONE line at release
    const artboard::Rect p = world(roll, roll.exprPointRect("bend", 1.0));
    r.drag(cx(p), cy(p), cx(p), yOf(-0.5), 6, false);
    assert(std::fabs(roll.exprLive("bend", 1.0) + 0.5) < 0.011);
    r.app->pointer(2, cx(p), yOf(-0.5), 0, r.now);
    r.settle();
    assert(sentLine(r, "expr add " + pt + " --lane bend --at 1 --value -0.5"));
    // a shell's change eases there
    r.cmd("expr add " + pt + " --lane bend --at 1 --value 0");
    r.frame();
    r.frame();
    const double mid = roll.exprLive("bend", 1.0);
    assert(mid > -0.5 && mid < 0.0);
    r.settle();
    assert(roll.exprLive("bend", 1.0) == 0.0);
    // double-clicked: gone
    const artboard::Rect q = world(roll, roll.exprPointRect("bend", 1.0));
    r.click(cx(q), cy(q));
    r.click(cx(q), cy(q));
    r.settle();
    assert(sentLine(r, "expr delete " + pt + " --lane bend --at 1"));
    // the mod wheel's lane: 0 at the bottom, 1 at the top
    r.click(world(roll, roll.laneTabRect(PR::LaneMod)));
    r.settle();
    r.click(rw.x + roll.beatToX(2.0), top + 0.25 * h);
    assert(sentLine(r, "expr add " + pt + " --lane cc1 --at 2 --value 0.75"));
    pass("the roll's lane (R-MIDI-3): Vel | Bend | Mod cross-fade; a click adds a point, a point dragged up or down lands its value, a double-click removes it — each one line; a shell's change eases");
}

static void test_the_rolls_note_tools()
{
    // R-ROLL-11: Scale ▾ locks the pattern (the rows off it dim, eased; Change key… the key), Chord ▾ makes a click stamp a
    // chord, Quantize… offers the grooves, Tools ▾ acts on the selection (else the pattern), the Chance lane's stem
    // dragged lands ONE `note move --chance`; a velocity changed elsewhere eases in
    sltest::Rig r("ui-tools", 1280, 800);
    r.cmd("project new " + r.song("Tools") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    const std::string pt = r.svc->model().clips[0].pattern;
    r.cmd("notes add " + pt + " \"C4@0:1 E4@1:1 G4@2:1\"");
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openRoll(pt);
    r.settle();
    auto &roll = *wl.roll(pt);
    using PR = arstro::solaris_ui::PianoRoll;
    auto &menu = r.app->menu();
    auto pick = [&](const std::string &label) {
        for (int i = 0; i < menu.itemCount(); ++i)
            if (menu.item(i).label == label) { r.click(menu.itemRect(i)); return true; }
        std::printf("    no menu item `%s` among %d:", label.c_str(), menu.itemCount());
        for (int i = 0; i < menu.itemCount(); ++i) std::printf(" [%s]", menu.item(i).label.c_str());
        std::printf("\n");
        return false;
    };
    // Scale ▾: No scale, the scales in C (none chosen yet), Change key… — the rows off it dim, eased
    assert(roll.rowOut(61) == 0.0);
    r.click(world(roll, roll.scaleRect()));
    r.settle();
    assert(menu.isOpen() && menu.itemCount() == 2 + (int)r.svc->model().scales.size());
    assert(pick("C minor") && sentLine(r, "pattern scale " + pt + " C minor"));
    r.frame();
    r.frame();
    const double mid = roll.rowOut(64); // E: off C minor, mid-fade
    assert(mid > 0.0 && mid < 1.0 && roll.rowOut(63) == 0.0);
    r.settle();
    assert(roll.rowOut(64) == 1.0 && roll.rowOut(61) == 1.0 && roll.rowOut(60) == 0.0);
    r.click(world(roll, roll.scaleRect()));
    r.settle();
    assert(pick("Change Key\xE2\x80\xA6"));
    r.settle();
    assert(menu.isOpen() && menu.itemCount() == 12);
    assert(pick("D minor") && sentLine(r, "pattern scale " + pt + " D minor"));
    r.settle();
    assert(roll.rowOut(64) == 0.0 && roll.rowOut(60) == 0.0 && roll.rowOut(63) == 1.0); // D E F G A A# C
    // Chord ▾ major: a click on E4 at beat 3 stamps it — in D minor, E's own triad (E G A#)
    r.click(world(roll, roll.chordRect()));
    r.settle();
    assert(pick("maj \xC2\xB7 major") && roll.chordOn() && roll.chord().empty());
    const artboard::Rect rw = world(roll, artboard::Rect{0, 0, 0, 0});
    r.click(rw.x + roll.beatToX(3.0) + 3.0, rw.y + roll.pitchToY(64) + PR::kNoteH * 0.5);
    assert(sentLine(r, "note add " + pt + " --chord E --octave 4 --at 3 --length 0.25"));
    r.settle();
    int at3 = 0;
    for (const auto &n : r.svc->model().patterns[0].notes)
        if (n.at == 3.0) at3 += n.pitch == 64 || n.pitch == 67 || n.pitch == 70;
    assert(at3 == 3);
    r.click(world(roll, roll.chordRect()));
    r.settle();
    assert(pick("Single Notes") && !roll.chordOn());
    // a velocity set by a shell eases there
    r.cmd("notes set " + pt + " \"60@0\" --vel 40");
    r.frame();
    r.frame();
    const double v = roll.noteVel(60, 0.0);
    assert(v > 40.0 && v < 100.0);
    r.settle();
    assert(roll.noteVel(60, 0.0) == 40.0);
    // the Chance lane: C4's stem dragged half way down — ONE line at release, where the pointer left it
    r.click(world(roll, roll.laneTabRect(PR::LaneChance)));
    r.settle();
    assert(roll.laneAmount(PR::LaneChance) == 1.0 && roll.laneAmount(PR::LaneVelocity) == 0.0);
    const artboard::Rect vel = world(roll, roll.velRect());
    const double bottom = vel.bottom() - 6.0, h = PR::kVelH - 12.0, x = rw.x + roll.beatToX(0.0) + 1.5;
    r.drag(x, bottom - h, x, bottom - 0.5 * h, 6);
    r.settle();
    assert(sentLine(r, "note move " + pt + " --pitch 60 --at 0 --chance 0.5") && roll.noteChance(60, 0.0) == 0.5);
    assert(r.svc->model().patterns[0].notes[0].chance == 0.5);
    // Quantize… → a groove, on the whole pattern (nothing selected)
    r.click(world(roll, roll.quantizeRect()));
    r.settle();
    assert(pick("Groove: hip-hop") && sentLine(r, "pattern quantize " + pt + " --groove hip-hop"));
    r.settle();
    // a note selected: Tools ▾ acts on it alone
    const artboard::Rect c4 = world(roll, roll.noteRect(60, 0.0));
    r.click(cx(c4), cy(c4));
    r.settle();
    assert(roll.selectionCount() == 1);
    r.click(world(roll, roll.toolsRect()));
    r.settle();
    assert(pick("Chance 100%") && sentLine(r, "notes set " + pt + " \"60@0\" --chance 1"));
    r.frame();
    r.frame();
    const double ch = roll.noteChance(60, 0.0);
    assert(ch > 0.5 && ch < 1.0); // the chance travels too
    r.settle();
    r.click(world(roll, roll.toolsRect()));
    r.settle();
    assert(pick("Legato") && sentLine(r, "pattern legato " + pt + " --notes \"60@0\""));
    r.settle();
    assert(r.svc->model().patterns[0].notes[0].length == 4.0); // alone: to the pattern's end
    r.click(world(roll, roll.toolsRect()));
    r.settle();
    assert(pick("Arpeggiate up-down") && sentLine(r, "pattern arpeggiate " + pt + " --rate 0.25 --mode updown --notes \"60@0\""));
    pass("the roll's note tools (R-ROLL-11): Scale ▾ and Change key… lock the pattern, the rows off it dim eased; Chord ▾ stamps the key's own triad; a groove from Quantize…; the Chance lane's drag one line; Tools ▾ on the selection; velocity and chance changed elsewhere ease in");
}

static void test_piano_roll_edits_the_pattern()
{
    sltest::Rig r("ui-roll", 1280, 800);
    r.cmd("project new " + r.song("Roll") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("note add " + pt + " --pitch 60 --at 0 --length 1");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &wl = r.app->project().windows();
    // a note clip double-clicked opens its pattern's roll, fading in
    const artboard::Rect clip = world(tl, tl.clipRect(ac));
    r.click(clip.x + 12.0, cy(clip));
    r.click(clip.x + 12.0, cy(clip));
    r.frame();
    r.frame();
    assert(wl.isOpen("roll:" + pt) && wl.window("roll:" + pt)->appearAmount() < 1.0);
    r.settle();
    auto &roll = *wl.roll(pt);
    assert(roll.keyLabel(60) == "C4" && roll.keyLabel(61).empty());
    const artboard::Rect rw = world(roll, artboard::Rect{0, 0, 0, 0});
    auto at = [&](double beat, int pitch) { return artboard::Point{rw.x + roll.beatToX(beat), rw.y + roll.pitchToY(pitch) + roll.kNoteH * 0.5}; };
    // a click on the grid adds a note of the last length in the cell under the pointer; it fades in
    artboard::Point c = at(1.1, 64);
    r.click(c.x, c.y);
    r.frame();
    r.frame();
    assert(sentLine(r, "note add " + pt + " --pitch 64 --at 1 --length 0.25"));
    const double fadeIn = roll.noteAlpha(64, 1.0);
    assert(fadeIn > 0.0 && fadeIn < 1.0);
    r.settle();
    assert(roll.noteAlpha(64, 1.0) == 1.0);
    // a note dragged follows the pointer (its beat snapped); let go it is ONE `note move`, where it was let go
    c = at(0.2, 60);
    const artboard::Point to = at(2.2, 62);
    r.drag(c.x, c.y, to.x, to.y, 6, false);
    const artboard::Rect held = roll.heldRect();
    assert(std::fabs(held.x - roll.beatToX(2.0)) < 0.5 && std::fabs(held.y - (roll.pitchToY(62) + 1.0)) < 0.5);
    r.app->pointer(2, to.x, to.y, 0, r.now);
    r.frame();
    assert(sentLine(r, "note move " + pt + " --pitch 60 --at 0 --to-pitch 62 --to-at 2"));
    assert(roll.noteAlpha(62, 2.0) == 1.0 && roll.noteAlpha(60, 0.0) == 0.0); // nothing re-fades, nothing jumps back
    r.settle();
    // its right edge resizes it — and the next note added takes that length
    const artboard::Rect n64 = world(roll, roll.noteRect(64, 1.0));
    r.drag(n64.right() - 2.0, cy(n64), rw.x + roll.beatToX(2.0) + 1.0, cy(n64), 6);
    r.settle();
    assert(sentLine(r, "note move " + pt + " --pitch 64 --at 1 --length 1"));
    // a velocity stem dragged to the top: one line, 127
    const artboard::Rect vel = world(roll, roll.velRect());
    r.drag(rw.x + roll.beatToX(2.0) + 1.5, vel.bottom() - 10.0, rw.x + roll.beatToX(2.0) + 1.5, vel.y + 2.0, 6);
    r.settle();
    assert(sentLine(r, "note move " + pt + " --pitch 62 --at 2 --vel 127"));
    // a double-click deletes; the note fades out where it was
    c = at(1.5, 64);
    r.click(c.x, c.y);
    r.click(c.x, c.y);
    r.frame();
    r.frame();
    assert(sentLine(r, "note delete " + pt + " --pitch 64 --at 1"));
    const double fadeOut = roll.noteAlpha(64, 1.0);
    assert(fadeOut > 0.0 && fadeOut < 1.0);
    r.settle();
    // snap 1/8, then Quantize… is a menu of lines
    r.click(world(roll, roll.snapRect(1)));
    assert(roll.snap() == 0.5);
    r.click(world(roll, roll.quantizeRect()));
    r.settle();
    auto &menu = r.app->menu();
    assert(menu.isOpen() && menu.itemCount() == 3 + (int)r.svc->model().grooves.size()); // R-ROLL-11: then the grooves
    r.click(menu.itemRect(1));
    r.settle();
    assert(sentLine(r, "pattern quantize " + pt + " --grid 0.5 --swing 0.25"));
    // the pattern's end dragged: `set <pt>.length=`; the handle stays where it was let go
    const artboard::Rect end = world(roll, roll.endRect());
    r.drag(cx(end), cy(end), rw.x + roll.beatToX(8.0), cy(end), 6);
    r.settle();
    assert(sentLine(r, "set " + pt + ".length=8") && std::fabs(roll.endRect().x + 4.875 - roll.beatToX(8.0)) < 0.5);
    assert(r.svc->model().patterns[0].length == 8.0);
    // Steps: the mode cross-fades; a cell toggles a note
    r.click(world(roll, roll.modeRect(1)));
    r.frame();
    r.frame();
    assert(roll.mode() == arstro::solaris_ui::PianoRoll::Steps && roll.modeAmount() > 0.0 && roll.modeAmount() < 1.0);
    r.settle();
    int row60 = -1;
    for (int i = 0; i < roll.stepRows(); ++i)
        if (roll.stepRowPitch(i) == 60) row60 = i;
    assert(row60 >= 0);
    r.click(world(roll, roll.stepCell(row60, 4)));
    r.settle();
    assert(sentLine(r, "note add " + pt + " --pitch 60 --at 1 --length 0.25"));
    r.click(world(roll, roll.stepCell(row60, 4)));
    r.settle();
    assert(sentLine(r, "note delete " + pt + " --pitch 60 --at 1"));
    pass("Piano roll: a note clip opens it; click adds (last length), drag follows the pointer and is one move, the edge resizes, velocity drags, double-click deletes — each note fading; snap, quantize, the end; Steps cross-fades and toggles (R-ROLL-1…5)");
}

static void test_the_roll_plays_its_clip()
{
    sltest::Rig r("ui-rollplay", 1280, 800);
    r.cmd("project new " + r.song("RollPlay") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    const std::string ac1 = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("note add " + pt + " --pitch 60 --at 0 --length 1");
    r.cmd("clip duplicate " + ac1);                                   // a linked copy at beat 4
    const std::string ac2 = r.svc->model().clips[1].id;
    r.cmd("transport loop 0 2");                                      // the song's own loop
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &wl = r.app->project().windows();
    // opened from the second clip: that clip is the roll's
    const artboard::Rect c2 = world(tl, tl.clipRect(ac2));
    r.click(c2.x + 12.0, cy(c2));
    r.click(c2.x + 12.0, cy(c2));
    r.settle();
    auto &roll = *wl.roll(pt);
    assert(roll.clip() == ac2 && roll.playheadAlpha() == 0.0);
    // its ▶: ONE line — from the clip's start, on into the song; NOT looped (R-ROLL-6 amended, the user 2026-12-03:
    // "don't auto loop the midi"); the song's own loop (0 … 2, which the clip is outside) waits
    assert(!roll.loopPlay());
    r.click(world(roll, roll.playRect()));
    assert(r.sent.back() == "transport play --clip " + ac2);
    const auto &t = r.svc->model().transport;
    assert(t.playing && t.playClip == ac2 && t.loopClip.empty() && t.loopFrom == 0.0 && t.loopTo == 0.0);
    // the playhead fades in where the clip is heard — caught mid-fade, never a snap
    double first = 0.0;
    for (int k = 0; k < 40 && first == 0.0; ++k)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        r.frame();
        first = roll.playheadAlpha();
    }
    assert(first > 0.0 && first < 1.0 && roll.playheadBeat() >= 0.0 && roll.playheadBeat() < 4.0);
    assert(roll.looping());
    // Space stops whatever plays — back where the time bar was put (R-TIME-7: here the clip's start); the song's loop comes back
    r.key(32);
    assert(r.sent.back() == "transport stop --return" && t.loopClip.empty() && t.loopFrom == 0.0 && t.loopTo == 2.0);
    assert(t.position == 4.0);
    r.settle();
    assert(roll.playheadAlpha() == 0.0 && !roll.looping());
    // the loop key beside ▶ (the view's): lit, the roll's play loops its clip — the old way, now asked for
    assert(roll.loopRect().x >= roll.playRect().right() && roll.loopRect().right() <= roll.snapRect(0).x);
    r.click(world(roll, roll.loopRect()));
    assert(roll.loopPlay());
    r.click(world(roll, roll.playRect()));
    assert(r.sent.back() == "transport play --clip " + ac2 + " --loop" && t.loopClip == ac2 && t.playClip == ac2 && t.loopFrom == 4.0 && t.loopTo == 8.0);
    r.key(32);
    assert(t.loopClip.empty() && t.playClip.empty() && t.loopTo == 2.0);
    r.click(world(roll, roll.loopRect()));
    assert(!roll.loopPlay());
    r.settle();
    // stopped, with the roll in front, Space is the roll's ▶
    r.key(32);
    assert(r.sent.back() == "transport play --clip " + ac2);
    r.key(32);
    assert(r.sent.back() == "transport stop --return");
    // a click on nothing on the lanes: nothing selected, the keys are the lanes' — Space plays the SONG, the roll still in
    // front (R-ROLL-6 amended); a press in the roll's window gives its ▶ the key back
    const artboard::Rect below = world(tl, tl.rowRect(tl.rowCount() - 1));
    r.click(world(tl, artboard::Rect{tl.beatToX(1.0), 0, 0, 0}).x, below.bottom() + 12.0);
    r.settle();
    assert(tl.selectedClip().empty() && wl.frontRoll() == &roll);
    r.key(32);
    assert(r.sent.back() == "transport play" && r.svc->model().transport.loopClip.empty());
    r.key(32);
    assert(r.sent.back() == "transport stop --return");
    r.settle();
    const auto *rw = wl.window("roll:" + pt);
    r.click(world(*rw, rw->titleRect()).x + 60.0, world(*rw, rw->titleRect()).y + 8.0);
    r.settle();
    r.key(32);
    assert(r.sent.back() == "transport play --clip " + ac2);
    r.key(32);
    assert(r.sent.back() == "transport stop --return");
    // a pattern on no track: nothing to sound through — its ▶ says nothing; Space plays the song
    r.cmd("pattern new --name Loose");
    const std::string pt2 = r.svc->model().patterns.back().id;
    r.frame();                                                        // the app has it, as the MIDI list would
    wl.openRoll(pt2);
    r.settle();
    auto &loose = *wl.roll(pt2);
    assert(loose.clip().empty() && wl.frontRoll() == &loose);
    const size_t before = r.sent.size();
    r.click(world(loose, loose.playRect()));
    assert(r.sent.size() == before);
    r.key(32);
    assert(r.sent.back() == "transport play");
    r.key(32);
    pass("The roll plays its clip (R-ROLL-6): ▶ is ONE `transport play --clip` for the clip it was opened from, playing on into the song — looped only with the loop key lit; the playhead fades in where it is heard; Space stops whatever plays and, stopped, is the front roll's ▶; the song's loop comes back; a pattern on no track has nothing to play");
}

static void test_the_roll_sounds_what_is_made()
{
    sltest::Rig r("ui-rollsound", 1280, 800);
    r.cmd("project new " + r.song("RollSound") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern, ch = r.svc->model().clips[0].track;
    r.cmd("note add " + pt + " --pitch 60 --at 0 --length 1 --vel 80");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &wl = r.app->project().windows();
    const artboard::Rect clip = world(tl, tl.clipRect(ac));
    r.click(clip.x + 12.0, cy(clip));
    r.click(clip.x + 12.0, cy(clip));
    r.settle();
    auto &roll = *wl.roll(pt);
    const artboard::Rect rw = world(roll, artboard::Rect{0, 0, 0, 0});
    auto at = [&](double beat, int pitch) { return artboard::Point{rw.x + roll.beatToX(beat), rw.y + roll.pitchToY(pitch) + roll.kNoteH * 0.5}; };
    auto previews = [&](size_t from) {
        std::vector<std::string> v;
        for (size_t i = from; i < r.sent.size(); ++i)
            if (r.sent[i].rfind("note preview ", 0) == 0) v.push_back(r.sent[i]);
        return v;
    };
    const int depth = r.svc->model().undoDepth;
    // a note made is heard through the clip's track: the edit's line, then the hearing's
    size_t mark = r.sent.size();
    const artboard::Point c = at(2.1, 64);
    r.click(c.x, c.y);
    r.settle();
    assert(r.sent[mark] == "note add " + pt + " --pitch 64 --at 2 --length 0.25");
    assert(previews(mark) == std::vector<std::string>{"note preview " + ch + " 64 --vel 100 --length 0.25"});
    assert(r.svc->model().undoDepth == depth + 1);                    // the hearing is not in undo
    // a note pressed is heard; dragged up two rows, each row it enters
    mark = r.sent.size();
    const artboard::Point n60 = at(0.3, 60), n62 = at(0.3, 62);
    r.drag(n60.x, n60.y, n62.x, n62.y, 8);
    r.settle();
    assert((previews(mark) == std::vector<std::string>{"note preview " + ch + " 60 --vel 80 --length 1", "note preview " + ch + " 61 --vel 80 --length 1",
                                                        "note preview " + ch + " 62 --vel 80 --length 1"}));
    // a key pressed sounds and is lit while held — eased in, eased out; swept, each key it enters
    mark = r.sent.size();
    const artboard::Rect k72 = world(roll, roll.keyRect(72)), k74 = world(roll, roll.keyRect(74));
    r.drag(cx(k72), cy(k72), cx(k74), cy(k74), 4, false);
    r.frame();
    const double lit = roll.keyLit(74);
    assert(lit > 0.0 && lit < 1.0);
    assert((previews(mark) == std::vector<std::string>{"note preview " + ch + " 72 --vel 100 --length 0.5", "note preview " + ch + " 73 --vel 100 --length 0.5",
                                                        "note preview " + ch + " 74 --vel 100 --length 0.5"}));
    r.settle();
    assert(roll.keyLit(74) == 1.0);
    r.app->pointer(2, cx(k74), cy(k74), 0, r.now);
    r.frame();
    r.frame();
    assert(roll.keyLit(74) > 0.0 && roll.keyLit(74) < 1.0);
    r.settle();
    assert(roll.keyLit(74) == 0.0 && r.svc->model().undoDepth == depth + 2); // keys edit nothing
    // a pattern on no track has nothing to sound through: its note is made, not heard
    r.cmd("pattern new --name Loose");
    const std::string pt2 = r.svc->model().patterns.back().id;
    r.frame();
    wl.openRoll(pt2);
    r.settle();
    auto &loose = *wl.roll(pt2);
    const artboard::Rect lw = world(loose, artboard::Rect{0, 0, 0, 0});
    mark = r.sent.size();
    r.click(lw.x + loose.beatToX(1.1), lw.y + loose.pitchToY(60) + loose.kNoteH * 0.5);
    r.settle();
    assert(r.sent.size() == mark + 1 && r.sent[mark].rfind("note add " + pt2, 0) == 0);
    pass("The roll sounds what is made (R-ROLL-7): a note added, a note pressed, each row a drag enters and each key pressed or swept is a `note preview` through the clip's track, never in undo; the key is lit while held, eased; a pattern on no track is made, not heard");
}

static void test_the_roll_copies_by_shift_drag_and_makes_notes_like_the_last()
{
    // R-ROLL-12: a note — or the selection — dragged with Shift held when let go is ONE `notes add` of copies keeping their
    // length, velocity and chance, the copy look eased in and out with Shift, the copies selected where the pointer left
    // them; without Shift it still moves. R-ROLL-14: a click makes a note like the note last pressed — its length,
    // velocity and chance — following a shell's edit of it, kept once it is gone
    sltest::Rig r("ui-rollcopy", 1280, 800);
    r.cmd("project new " + r.song("RollCopy") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("set " + pt + ".length=8");
    r.cmd("notes add " + pt + " \"C4@0:2:90 E4@1:0.5:60:0.5 G4@2:1:110\"");
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect clip = world(tl, tl.clipRect(ac));
    r.click(clip.x + 12.0, cy(clip));
    r.click(clip.x + 12.0, cy(clip));
    r.settle();
    auto &roll = *r.app->project().windows().roll(pt);
    const artboard::Rect rw = world(roll, artboard::Rect{0, 0, 0, 0});
    auto noteAt = [&](int pitch, double at) { return world(roll, roll.noteRect(pitch, at)); };
    auto cell = [&](int pitch, double at) { return artboard::Point{rw.x + roll.beatToX(at) + 3.0, rw.y + roll.pitchToY(pitch) + 6.0}; };
    auto press = [&](double x, double y, bool shift) {
        r.app->pointer(0, x, y, 0, r.now, false, shift);
        r.app->pointer(2, x, y, 0, r.now, false, shift);
        r.pump(500.0); // never a double-click
    };
    auto lastEdit = [&]() {
        for (auto it = r.sent.rbegin(); it != r.sent.rend(); ++it)
            if (it->rfind("note preview ", 0) != 0) return *it;
        return std::string();
    };
    auto note = [&](int pitch, double at) -> const arstro::solaris::NoteModel * {
        for (const auto &x : r.svc->model().patterns)
            if (x.id == pt)
                for (const auto &n : x.notes)
                    if (n.pitch == pitch && std::fabs(n.at - at) < 1e-9) return &n;
        return nullptr;
    };
    // nothing pressed yet: a click makes the defaults — the line as it always was
    artboard::Point p = cell(62, 4.0);
    press(p.x, p.y, false);
    assert(lastEdit() == "note add " + pt + " --pitch 62 --at 4 --length 0.25");
    // E4 pressed: the next click's note is like it — length, velocity, chance — and heard at its velocity
    artboard::Rect e4 = noteAt(64, 1.0);
    press(cx(e4), cy(e4), false);
    assert(roll.clickVel() == 60 && roll.clickChance() == 0.5 && roll.clickLength() == 0.5);
    p = cell(65, 5.0);
    press(p.x, p.y, false);
    assert(lastEdit() == "note add " + pt + " --pitch 65 --at 5 --length 0.5 --vel 60 --chance 0.5");
    assert(note(65, 5.0) && note(65, 5.0)->vel == 60 && note(65, 5.0)->chance == 0.5 && note(65, 5.0)->length == 0.5);
    assert(contains(r.sent.back(), "note preview ") && contains(r.sent.back(), " 65 --vel 60 "));
    // a shell's edit of it is followed; once it is gone its last values stay
    r.cmd("note move " + pt + " --pitch 64 --at 1 --vel 30 --length 1");
    r.settle();
    assert(roll.clickVel() == 30 && roll.clickLength() == 1.0);
    r.cmd("note delete " + pt + " --pitch 64 --at 1");
    r.settle();
    assert(roll.clickVel() == 30 && roll.clickChance() == 0.5 && roll.clickLength() == 1.0);
    // Shift-drag G4 two beats on: the copy look eases in, then ONE `notes add` — the original stays, the copy selected
    artboard::Rect g4 = noteAt(67, 2.0);
    const double dx2 = roll.beatToX(4.0) - roll.beatToX(2.0);
    r.drag(cx(g4), cy(g4), cx(g4) + dx2, cy(g4), 2, false, true);
    assert(roll.copyAmount() > 0.0 && roll.copyAmount() < 1.0);
    r.settle();
    assert(roll.copyAmount() == 1.0 && roll.clickVel() == 110); // pressed: the model now
    r.app->pointer(2, cx(g4) + dx2, cy(g4), 0, r.now, false, true);
    r.frame();
    assert(lastEdit() == "notes add " + pt + " \"67@4:1:110\"");
    assert(note(67, 2.0) && note(67, 4.0) && note(67, 4.0)->vel == 110 && roll.selected(67, 4.0) && roll.selectionCount() == 1);
    assert(roll.noteAlpha(67, 4.0) == 1.0); // where the pointer left it — not faded in
    r.settle();
    assert(roll.copyAmount() == 0.0);
    // R-ROLL-12 amended (the user, 2026-12-03: "1 shift is enough so if user release the shift, it still treat as
    // duplicate"): Shift let go before the drop — the copy look stays, and the drop is still a copy
    g4 = noteAt(67, 4.0);
    const double dx1 = roll.beatToX(5.0) - roll.beatToX(4.0);
    r.drag(cx(g4), cy(g4), cx(g4) + dx1 * 0.5, cy(g4), 2, false, true);
    r.settle();
    r.app->pointer(1, cx(g4) + dx1, cy(g4), 0, r.now, false, false);
    r.frame();
    r.settle();
    assert(roll.copyAmount() == 1.0);
    r.app->pointer(2, cx(g4) + dx1, cy(g4), 0, r.now, false, false);
    r.frame();
    assert(lastEdit() == "notes add " + pt + " \"67@5:1:110\"" && note(67, 4.0) && note(67, 5.0));
    r.settle();
    assert(roll.copyAmount() == 0.0);
    // … and Shift pressed only part-way through a drag begun without it makes it one too
    {
        const artboard::Rect n5 = noteAt(67, 5.0);
        const double dx = roll.beatToX(7.0) - roll.beatToX(5.0);
        r.drag(cx(n5), cy(n5), cx(n5) + dx * 0.5, cy(n5), 2, false, false);
        assert(roll.copyAmount() == 0.0);
        r.app->pointer(1, cx(n5) + dx * 0.75, cy(n5), 0, r.now, false, true);
        r.frame();
        r.app->pointer(1, cx(n5) + dx, cy(n5), 0, r.now, false, false);
        r.frame();
        r.app->pointer(2, cx(n5) + dx, cy(n5), 0, r.now, false, false);
        r.frame();
        assert(lastEdit() == "notes add " + pt + " \"67@7:1:110\"" && note(67, 5.0) && note(67, 7.0));
        r.settle();
    }
    r.cmd("note move " + pt + " --pitch 67 --at 5 --vel 70"); // the model went with the note moved
    r.settle();
    assert(roll.clickVel() == 70);
    // the selection Shift-dragged: copies of all of it, ONE line, the copies the selection
    artboard::Rect c4 = noteAt(60, 0.0);
    press(cx(c4), cy(c4), false);
    g4 = noteAt(67, 2.0);
    press(cx(g4), cy(g4), true);
    assert(roll.selectionCount() == 2);
    c4 = noteAt(60, 0.0);
    const double dx4 = roll.beatToX(4.0) - roll.beatToX(0.0), dy = roll.pitchToY(62) - roll.pitchToY(60);
    r.drag(c4.x + 6.0, cy(c4), c4.x + 6.0 + dx4, cy(c4) + dy, 4, true, true);
    assert(lastEdit() == "notes add " + pt + " \"62@4:2:90 69@6:1:110\"");
    assert(note(60, 0.0) && note(67, 2.0) && note(62, 4.0) && note(69, 6.0) && roll.selected(62, 4.0) && roll.selected(69, 6.0) && roll.selectionCount() == 2);
    r.settle();
    // the selection dragged (no Shift) moves — and the note in hand stays the model where it went
    const artboard::Rect d4 = noteAt(62, 4.0);
    const double dx1b = roll.beatToX(5.0) - roll.beatToX(4.0);
    r.drag(d4.x + 6.0, cy(d4), d4.x + 6.0 + dx1b, cy(d4), 4, true, false);
    assert(lastEdit() == "notes move " + pt + " \"62@4 69@6\" --by 1 --semi 0");
    r.cmd("note move " + pt + " --pitch 62 --at 5 --vel 45");
    r.settle();
    assert(roll.clickVel() == 45);
    pass("The roll copies by Shift-drag (R-ROLL-12): a note or the selection, ONE `notes add` keeping each copy's length, velocity and chance, the copy look eased in with Shift — once seen in a drag it stays a copy, Shift let go or not — the copies selected; without Shift it moves. A click makes a note like the note last pressed (R-ROLL-14), following a shell's edit of it, kept once it is gone");
}

static void test_a_clip_is_trimmed_from_its_left_edge()
{
    // R-CLIP-12 (user request 2026-12-04: "automation, clip, midi … should be able to shrink from left side not just from
    // right side"): the left edge in hand — the start follows the pointer on the grid, the end stays; let go, ONE
    // `clip trim`; a note clip and an automation clip alike
    sltest::Rig r("ui-trim", 1280, 800);
    r.cmd("project new " + r.song("Trim") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 4 --length 8");          // ac_1: beats 4 … 12
    r.cmd("notes add pt_1 \"C4@0:1 E4@1:1 G4@2:1 B4@3:1\"");
    r.cmd("auto create ch_2.gain");
    std::string au;
    for (const auto &c : r.svc->model().clips)
        if (c.kind == "automation") au = c.id;
    r.cmd("set " + au + ".length=8");
    r.cmd("clip move " + au + " --at 4");
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect origin = world(tl, artboard::Rect{0, 0, 0, 0});
    auto bx = [&](double b) { return origin.x + tl.beatToX(b); };
    for (const std::string id : {std::string("ac_1"), au})
    {
        const artboard::Rect c0 = world(tl, tl.clipRect(id));
        const double right = c0.right();
        double y = cy(c0); // (on an automation clip, away from a point at its start: a point there is the curve's)
        if (id == au)
        {
            const double py = world(tl, artboard::Rect{0, tl.autoPointAt(au, 0).y, 0, 0}).y;
            if (std::fabs(py - y) < 14.0) y = py + (py < y ? 14.0 : -14.0);
        }
        r.app->pointer(1, c0.x + 2.0, y, 0, r.now);
        r.frame();
        assert(r.app->cursor() == arstro::solaris_ui::Cursor::ResizeH); // the grip says so
        const size_t sent = r.sent.size();
        r.drag(c0.x + 2.0, y, bx(6.0) + 1.0, y, 6, false);
        const artboard::Rect mid = world(tl, tl.clipRect(id));
        assert(std::fabs(mid.x - bx(6.0)) < 1.0 && std::fabs(mid.right() - right) < 1.0); // the start in hand, the end where it was
        assert(r.sent.size() == sent);                                // nothing sent until it is let go
        r.app->pointer(2, bx(6.0) + 1.0, y, 0, r.now);
        r.frame();
        assert(r.sent.back() == "clip trim " + id + " --start 6");
        r.settle();
        const auto *c = [&]() -> const arstro::solaris::ClipModel * { for (const auto &x : r.svc->model().clips) if (x.id == id) return &x; return nullptr; }();
        assert(c && c->at == 6.0 && c->length == 6.0 && c->offset == 2.0);
        const artboard::Rect after = world(tl, tl.clipRect(id));
        assert(std::fabs(after.x - bx(6.0)) < 1.0 && std::fabs(after.right() - right) < 1.0);
    }
    // the right edge still takes the end
    const artboard::Rect c1 = world(tl, tl.clipRect("ac_1"));
    r.drag(c1.right() - 2.0, cy(c1), bx(10.0) - 1.0, cy(c1), 6);
    assert(r.sent.back() == "set ac_1.length=4");
    pass("A clip's left edge (R-CLIP-12): the grip shows; the start follows the pointer on the grid and the end stays; let go, ONE `clip trim --start` — a note clip and an automation clip, each begun further into what it plays; the right edge still sets the length");
}

static void test_the_dock_cards_fit_its_height()
{
    // R-MIX-21: a card is always the dock's body height. A short dock: the rack's band gives way from its foot — the sends,
    // then the effects, then the generator — every part left inside the card, a part gone takes no click; a tall dock:
    // all of it, the fader the longer
    sltest::Rig r("ui-dockfit", 1280, 1000);
    r.cmd("project new " + r.song("DockFit") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");          // ch_2
    r.cmd("strip add --kind bus --name Verb");
    r.cmd("send add ch_2 --to " + r.svc->model().strips.back().id + " --gain -6");
    r.settle();
    auto &dock = r.app->project().dock();
    const std::string ch = "ch_2";
    auto check = [&](bool rackWhole) {
        const artboard::Rect c = dock.cardRect(ch);
        assert(c.y == arstro::solaris_ui::MixerDock::kTabsH && std::fabs(c.bottom() - dock.height.value()) < 0.5);
        for (const artboard::Rect &part : {dock.faderRect(ch), dock.panRect(ch), dock.muteRect(ch), dock.soloRect(ch), dock.outRect(ch)})
            assert(part.w > 0 && part.y >= c.y && part.bottom() <= c.bottom() + 0.5);
        assert((dock.sendRect(ch, 0).w > 0) == rackWhole);
        for (int k = 0; k < 3; ++k)
        {
            const artboard::Rect chip = dock.chipRect(ch, k);
            if (chip.w > 0) assert(chip.bottom() <= dock.panRect(ch).y); // nothing of the band left lies over the pan
        }
        return dock.faderRect(ch).h;
    };
    const double tall = check(true);
    r.resize(1280, 640);                                            // the dock gives way to the lanes
    r.settle();
    assert(dock.height.value() - arstro::solaris_ui::MixerDock::kTabsH < 332.0);
    const double shortFader = check(false);
    assert(shortFader <= tall && dock.chipRect(ch, 0).w > 0);       // the generator is the last to go
    r.frame();
    r.write(r.dir + "/dock-fit-short.png");
    r.resize(1280, 1000);
    r.settle();
    check(true);
    pass("The dock's cards fit its height (R-MIX-21): a short dock hides the sends first and keeps pan, fader, M / S and the output inside the card; a tall one shows the whole rack");
}

static void test_an_instrument_is_duplicated_from_its_menu()
{
    // R-LANE-7 (user request 2026-12-03: "need option to duplicate instrument"): the track's header menu and the mixer
    // card's — a second instrument like it, ONE line, one undo
    sltest::Rig r("ui-dupinst", 1280, 800);
    r.cmd("project new " + r.song("DupInst") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                // ch_2, dv_1, ac_1
    r.cmd("set dv_1.filter.cutoff=900 dv_1.reverb.on=on ch_2.gain=-7");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");           // ch_3
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &menu = r.app->menu();
    const int rows = tl.rowCount();
    const artboard::Rect row = world(tl, tl.rowRect(0));
    r.click(row.x + 10.0, row.y + 6.0, 2);
    r.settle();
    assert(menu.isOpen());
    int dup = -1, del = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
    {
        if (menu.item(i).label == "Duplicate Instrument") dup = i;
        if (menu.item(i).label == "Delete Instrument") del = i;
    }
    assert(dup >= 0 && del == dup + 1);                                      // beside Delete, over it
    const int depth = r.svc->model().undoDepth;
    r.click(menu.itemRect(dup));
    r.settle();
    assert(sentLine(r, "strip duplicate ch_2"));
    const auto &m = r.svc->model();
    const arstro::solaris::StripModel *made = nullptr, *first = nullptr;
    for (const auto &s : m.strips)
    {
        if (s.id == "ch_2") first = &s;
        if (s.id == "ch_4") made = &s;
    }
    assert(first && made && made->kind == "instrument" && made->name == first->name + " 2" && made->gain == -7.0);
    assert(made->devices.size() == 1 && made->devices[0].id == "dv_3");                // its rack, every value
    double cutoff = 0, reverb = 0;
    for (const auto &pm : made->devices[0].params)
    {
        if (pm.name == "filter.cutoff") cutoff = pm.value;
        if (pm.name == "reverb.on") reverb = pm.value;
    }
    assert(cutoff == 900.0 && reverb == 1.0);
    assert(tl.rowCount() == rows + 1 && m.clips.size() == 2 && m.undoDepth == depth + 1);            // a track of its own; no clips copied
    r.cmd("undo");
    r.settle();
    assert(tl.rowCount() == rows && r.svc->model().strips.size() == m.strips.size());
    pass("Duplicate Instrument (R-LANE-7): a track's header menu offers it over Delete — ONE `strip duplicate`: the strip, its rack with every value, a track of its own; one undo takes it away");
}

static void test_the_right_button_erases_what_it_passes_and_an_edit_is_silent_while_playing()
{
    // R-ROLL-17 (user request 2026-12-03: "when use right click drag and drop on piano roll, delete every note it come
    // throught"); R-ROLL-7 amended (same day: "when add a note during playing, don't mute the playing, just don't play
    // the note sound")
    sltest::Rig r("ui-erase", 1280, 800);
    r.cmd("project new " + r.song("Erase") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("set " + pt + ".length=8");
    r.cmd("notes add " + pt + " \"C4@0:1 D4@1:1 E4@2:1 G4@3:1 C5@5:1\"");
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect clip = world(tl, tl.clipRect(ac));
    r.click(clip.x + 12.0, cy(clip));
    r.click(clip.x + 12.0, cy(clip));
    r.settle();
    auto &roll = *r.app->project().windows().roll(pt);
    auto noteAt = [&](int pitch, double at) { return world(roll, roll.noteRect(pitch, at)); };
    auto notes = [&] {
        for (const auto &x : r.svc->model().patterns)
            if (x.id == pt) return (int)x.notes.size();
        return -1;
    };
    auto edits = [&] {
        int n = 0;
        for (const auto &l : r.sent) n += l.rfind("note delete ", 0) == 0 || l.rfind("notes delete ", 0) == 0;
        return n;
    };
    // the right button pressed on C4 and drawn across D4 and E4 (a slanted path, fast: three reports of it)
    const artboard::Rect c4 = noteAt(60, 0.0), d4 = noteAt(62, 1.0), e4 = noteAt(64, 2.0);
    const int depth = r.svc->model().undoDepth;
    r.app->pointer(1, cx(c4), cy(c4), 0, r.now);
    r.app->pointer(0, cx(c4), cy(c4), 2, r.now);
    r.frame();
    assert(roll.erasing() == 1 && notes() == 5);                // swept, not yet gone
    r.app->pointer(1, cx(d4), cy(d4), 2, r.now);
    r.frame();
    r.frame();
    assert(roll.erasing() == 2 && roll.noteAlpha(62, 1.0) < 1.0 && roll.noteAlpha(62, 1.0) > 0.18); // going: caught on the way
    r.app->pointer(1, cx(e4), cy(e4), 2, r.now);
    r.frame();
    assert(roll.erasing() == 3 && roll.noteAlpha(67, 3.0) == 1.0);
    r.app->pointer(2, cx(e4), cy(e4), 2, r.now);
    r.frame();
    assert(sentLine(r, "notes delete " + pt + " \"60@0 62@1 64@2\"") && edits() == 1 && notes() == 2);
    assert(r.svc->model().undoDepth == depth + 1 && roll.erasing() == 0);
    for (const auto &l : r.sent) assert(l.rfind("note preview ", 0) != 0); // an eraser makes no sound
    r.settle();
    // one undo brings all three back
    r.cmd("undo");
    r.settle();
    assert(notes() == 5);
    // a right click on one note still removes it — ONE line; over nothing, nothing
    const artboard::Rect g4 = noteAt(67, 3.0);
    r.click(cx(g4), cy(g4), 2);
    r.settle();
    assert(r.sent.back() == "note delete " + pt + " --pitch 67 --at 3" && notes() == 4 && edits() == 2);
    const artboard::Rect rw = world(roll, artboard::Rect{0, 0, 0, 0});
    const double ex = rw.x + roll.beatToX(6.5), ey = rw.y + roll.pitchToY(70) + 6.0;
    r.app->pointer(0, ex, ey, 2, r.now);
    r.frame();
    r.app->pointer(1, ex + 30.0, ey, 2, r.now);
    r.frame();
    r.app->pointer(2, ex + 30.0, ey, 2, r.now);
    r.frame();
    assert(edits() == 2 && notes() == 4);
    r.settle();

    // a note made while the song plays lands and is NOT previewed; stopped, it is heard as before
    r.cmd("transport play");
    r.settle();
    assert(r.svc->model().transport.playing);
    size_t mark = r.sent.size();
    r.click(ex, ey);
    r.pump(400.0);
    assert(notes() == 5 && r.svc->model().transport.playing && r.svc->noteSwaps() == 1); // the engine kept: notes only
    for (size_t i = mark; i < r.sent.size(); ++i) assert(r.sent[i].rfind("note preview ", 0) != 0);
    // … nor one dragged to another row
    const artboard::Rect c5 = noteAt(72, 5.0);
    r.drag(cx(c5), cy(c5), cx(c5), cy(c5) + (roll.pitchToY(70) - roll.pitchToY(72)), 4, true, false);
    r.pump(400.0);
    for (size_t i = mark; i < r.sent.size(); ++i) assert(r.sent[i].rfind("note preview ", 0) != 0);
    // a key of the roll's keyboard pressed is still heard: that is asking for the sound
    r.cmd("transport stop");
    r.settle();
    mark = r.sent.size();
    r.click(ex + 60.0, ey + (roll.pitchToY(65) - roll.pitchToY(70)));
    r.pump(400.0);
    bool heard = false;
    for (size_t i = mark; i < r.sent.size(); ++i) heard |= r.sent[i].rfind("note preview ", 0) == 0;
    assert(heard);
    pass("The right button is the roll's eraser (R-ROLL-17): every note its path crosses fades as it is swept and goes at the release in ONE `notes delete`, one undo; a right click still removes one note. A note made or moved while the song plays is not previewed and the engine is kept (R-ROLL-7 amended, R-PLAY-4)");
}

static void test_an_instrument_is_deleted_from_its_menu()
{
    // R-LANE-6 (user request 2026-12-03: "right click on instrument should show delete option to delete that instrument"):
    // a track's header right-clicked — Delete Instrument: the strip, its rack and its clips, ONE line, one undo; the
    // mixer card's menu says the same for an instrument
    sltest::Rig r("ui-delinst", 1280, 800);
    r.cmd("project new " + r.song("DelInst") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                // ch_2, ac_1
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");           // ch_3, ac_2
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &menu = r.app->menu();
    const artboard::Rect row = world(tl, tl.rowRect(0));
    r.click(row.x + 10.0, row.y + 6.0, 2);
    r.settle();
    assert(menu.isOpen());
    int del = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Delete Instrument") del = i;
    assert(del >= 0 && del == menu.itemCount() - 1);                         // last, under a rule
    const int depth = r.svc->model().undoDepth;
    r.click(menu.itemRect(del));
    r.settle();
    assert(sentLine(r, "strip delete ch_2 --with-clips"));
    bool strip = false, clip = false;
    for (const auto &s : r.svc->model().strips) strip |= s.id == "ch_2";
    for (const auto &c : r.svc->model().clips) clip |= c.track == "ch_2";
    assert(!strip && !clip && r.svc->model().clips.size() == 1 && r.svc->model().undoDepth == depth + 1);
    r.cmd("undo");
    r.settle();
    strip = false;
    for (const auto &s : r.svc->model().strips) strip |= s.id == "ch_2";
    assert(strip && r.svc->model().clips.size() == 2);
    pass("Delete Instrument (R-LANE-6): a track's header menu ends with it — the instrument, its rack and its clips in ONE `strip delete --with-clips`, one undo brings them back");
}

static void test_a_selection_is_edited_together_and_a_delete_is_silent()
{
    // R-ROLL-15 (user request 2026-12-03: "when select multi note, adjust will apply for all in selected (vel, length,...)
    // when ctrl scroll at vel/bend/mod/chance adjust that value"; "when remove note, don't play audio"): a velocity stem or a
    // note's end dragged on a note of the selection moves every selected note by as much — shown while it moves, ONE
    // `notes set … --*-by` when let go; Ctrl+wheel over the lane turns it as Alt+wheel does; a double-clicked note goes
    // without a sound. R-LANE-5: a track's header opens its instrument's window
    sltest::Rig r("ui-rollgroup", 1280, 800);
    r.cmd("project new " + r.song("Group") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("notes add " + pt + " \"C4@0:1:100 E4@1:1:60 G4@2:1:80\"");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &wl = r.app->project().windows();
    // the track's header: its instrument's window (R-LANE-5) — not a clip, not M or S
    {
        const artboard::Rect row = world(tl, tl.rowRect(0));
        r.click(row.x + 10.0, row.y + 6.0);
        r.settle();
        assert(wl.isOpen("dev:dv_1"));
        auto &panel = *wl.devicePanel("dv_1");
        assert(panel.bypassRect().right() >= panel.width.value() - arstro::solaris_ui::space::padX() - 0.5); // no "Piano Roll" beside it
        wl.close("dev:dv_1");
        r.settle();
    }
    const artboard::Rect clip = world(tl, tl.clipRect(ac));
    r.click(clip.x + 12.0, cy(clip));
    r.click(clip.x + 12.0, cy(clip));
    r.settle();
    auto &roll = *wl.roll(pt);
    const artboard::Rect rw = world(roll, artboard::Rect{0, 0, 0, 0});
    auto noteAt = [&](int pitch, double at) { return world(roll, roll.noteRect(pitch, at)); };
    auto press = [&](const artboard::Rect &n, bool shift) {
        r.app->pointer(0, n.x + 4.0, cy(n), 0, r.now, false, shift);
        r.app->pointer(2, n.x + 4.0, cy(n), 0, r.now, false, shift);
        r.pump(500.0);
    };
    auto note = [&](int pitch, double at) -> arstro::solaris::NoteModel {
        for (const auto &x : r.svc->model().patterns)
            if (x.id == pt)
                for (const auto &n : x.notes)
                    if (n.pitch == pitch && std::fabs(n.at - at) < 1e-9) return n;
        return arstro::solaris::NoteModel{-1};
    };
    auto lastEdit = [&]() {
        for (auto it = r.sent.rbegin(); it != r.sent.rend(); ++it)
            if (it->rfind("note preview ", 0) != 0) return *it;
        return std::string();
    };
    press(noteAt(60, 0.0), false);
    press(noteAt(64, 1.0), true);
    assert(roll.selectionCount() == 2);
    // C4's velocity stem dragged up 20 px: E4's follows as it moves; ONE line when let go, each moved by as much
    const artboard::Rect vel = roll.velRect();
    const double sx = rw.x + roll.beatToX(0.0) + 1.5, sy = rw.y + vel.bottom() - 6.0 - (100.0 / 127.0) * (roll.kVelH - 12.0);
    const size_t mark = r.sent.size();
    r.drag(sx, sy, sx, sy - 20.0, 5, false);
    r.frame();
    const double e4Moving = roll.noteVel(64, 1.0);
    assert(e4Moving > 60.0 && r.sent.size() == mark);                   // it follows; nothing sent while in hand
    r.app->pointer(2, sx, sy - 20.0, 0, r.now);
    r.settle();
    const int by = note(60, 0.0).vel - 100;
    assert(by > 0 && note(64, 1.0).vel == 60 + by && note(67, 2.0).vel == 80);
    assert(lastEdit() == "notes set " + pt + " \"60@0 64@1\" --vel-by " + std::to_string(by));
    // C4's end dragged a beat on: both lengths grow by a beat, ONE line
    const artboard::Rect c4 = noteAt(60, 0.0);
    const double beat = roll.beatToX(1.0) - roll.beatToX(0.0);
    r.drag(c4.right() - 1.0, cy(c4), c4.right() - 1.0 + beat, cy(c4), 6);
    r.settle();
    assert(note(60, 0.0).length == 2.0 && note(64, 1.0).length == 2.0 && note(67, 2.0).length == 1.0);
    assert(contains(lastEdit(), "notes set " + pt + " ") && contains(lastEdit(), "--length-by 1"));
    // Ctrl+wheel over the lane: the selection's velocity, one notch up, sent once the wheel rests
    const int v60 = note(60, 0.0).vel, v64 = note(64, 1.0).vel;
    r.app->wheel(sx + 20.0, rw.y + vel.y + vel.h * 0.5, 1.0, true, false, false); // over the lane (C4 is at the top already)
    r.pump(600.0);
    assert(note(60, 0.0).vel == std::min(127, v60 + 4) && note(64, 1.0).vel == v64 + 4 && contains(lastEdit(), "--vel-by 4"));
    // a double-clicked note goes without a sound
    const artboard::Rect g4 = noteAt(67, 2.0);
    const size_t before = r.sent.size();
    r.click(g4.x + 4.0, cy(g4));
    r.click(g4.x + 4.0, cy(g4));
    r.pump(500.0);
    bool heard = false;
    for (size_t i = before; i < r.sent.size(); ++i) heard |= r.sent[i].rfind("note preview ", 0) == 0;
    assert(!heard && note(67, 2.0).pitch == -1);
    // … where a single press is still heard, a moment later
    const size_t m2 = r.sent.size();
    press(noteAt(60, 0.0), false);
    bool once = false;
    for (size_t i = m2; i < r.sent.size(); ++i) once |= r.sent[i].rfind("note preview ", 0) == 0;
    assert(once);
    pass("A selection edited together (R-ROLL-15): a stem dragged moves every selected velocity by as much (shown while it moves, ONE `notes set --vel-by`), an end every length (`--length-by`), Ctrl+wheel over the lane turns it; a double-clicked note goes silent, a press is still heard; a track's header opens its instrument (R-LANE-5)");
}

static void test_alt_wheel_changes_the_lane_shown()
{
    // R-ROLL-13: Alt+wheel raises or lowers what the lane shows for the selection (or the note under the pointer) —
    // each value moving with the wheel, eased; ONE line once the wheel rests, or at once when another gesture comes; a
    // turn back to where it began sends nothing. On Bend / Mod the lane moves under the notes only: outside them it is
    // as it was
    sltest::Rig r("ui-rollwheel", 1280, 800);
    r.cmd("project new " + r.song("Wheel") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("set " + pt + ".length=8");
    r.cmd("notes add " + pt + " \"C4@0:1:100 E4@1:1:60 G4@4:2:90:0.5\"");
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect clip = world(tl, tl.clipRect(ac));
    r.click(clip.x + 12.0, cy(clip));
    r.click(clip.x + 12.0, cy(clip));
    r.settle();
    auto &roll = *r.app->project().windows().roll(pt);
    auto noteAt = [&](int pitch, double at) { return world(roll, roll.noteRect(pitch, at)); };
    auto press = [&](const artboard::Rect &n, bool shift) {
        r.app->pointer(0, n.x + 4.0, cy(n), 0, r.now, false, shift);
        r.app->pointer(2, n.x + 4.0, cy(n), 0, r.now, false, shift);
        r.pump(500.0);
    };
    auto turn = [&](const artboard::Rect &over, double notches) { r.app->wheel(over.x + 4.0, cy(over), notches, false, false, true); r.frame(); };
    auto lastEdit = [&]() {
        for (auto it = r.sent.rbegin(); it != r.sent.rend(); ++it)
            if (it->rfind("note preview ", 0) != 0) return *it;
        return std::string();
    };
    auto note = [&](int pitch, double at) -> arstro::solaris::NoteModel {
        for (const auto &x : r.svc->model().patterns)
            if (x.id == pt)
                for (const auto &n : x.notes)
                    if (n.pitch == pitch && std::fabs(n.at - at) < 1e-9) return n;
        return arstro::solaris::NoteModel{-1};
    };
    auto lane = [&](const std::string &l) {
        std::vector<std::pair<double, double>> v;
        for (const auto &x : r.svc->model().patterns)
            if (x.id == pt)
                for (const auto &e : x.expr)
                    if (e.lane == l) v.push_back({e.at, e.value});
        return v;
    };
    auto valueAt = [](const std::vector<std::pair<double, double>> &v, double b) {
        if (v.empty()) return 0.0;
        if (b <= v.front().first) return v.front().second;
        for (size_t i = 1; i < v.size(); ++i)
            if (b <= v[i].first) return v[i - 1].second + (v[i].second - v[i - 1].second) * (b - v[i - 1].first) / (v[i].first - v[i - 1].first);
        return v.back().second;
    };
    // Velocity (the lane shown): C4 and E4 selected, three notches up — each its own, eased; nothing sent while it turns
    press(noteAt(60, 0.0), false);
    press(noteAt(64, 1.0), true);
    const size_t mark = r.sent.size();
    const artboard::Rect c4 = noteAt(60, 0.0);
    for (int k = 0; k < 3; ++k) turn(c4, 1.0);
    r.frame();
    assert(roll.wheelPending() && r.sent.size() == mark);
    const double v = roll.noteVel(60, 0.0);
    assert(v > 100.0 && v < 112.0);
    r.cmd("set ch_2.pan=0.1");                                     // a model arriving mid-turn: what the turn shows stays
    r.pump(200.0);
    assert(roll.wheelPending() && roll.noteVel(60, 0.0) > 110.0);
    r.pump(arstro::solaris_ui::PianoRoll::kWheelRestMs + 50.0); // the wheel rests: ONE line
    assert(!roll.wheelPending() && lastEdit() == "notes set " + pt + " \"60@0 64@1\" --vel-by 12");
    assert(note(60, 0.0).vel == 112 && note(64, 1.0).vel == 72 && note(67, 4.0).vel == 90);
    r.settle();
    assert(roll.noteVel(60, 0.0) == 112.0);
    // Chance, nothing selected: the note under the pointer, two notches down
    roll.action("roll.deselect");
    r.click(world(roll, roll.laneTabRect(arstro::solaris_ui::PianoRoll::LaneChance)));
    r.settle();
    const artboard::Rect g4 = noteAt(67, 4.0);
    turn(g4, -1.0);
    turn(g4, -1.0);
    r.pump(500.0);
    assert(lastEdit() == "notes set " + pt + " \"67@4\" --chance-by -0.1" && std::fabs(note(67, 4.0).chance - 0.4) < 1e-9);
    r.settle();
    // a turn back to where it began sends nothing; one landed by the next gesture at once
    const size_t mark2 = r.sent.size();
    turn(g4, 1.0);
    turn(g4, -1.0);
    r.pump(500.0);
    assert(r.sent.size() == mark2);
    turn(g4, 1.0);
    r.app->pointer(0, world(roll, roll.laneTabRect(arstro::solaris_ui::PianoRoll::LaneBend)).x + 4.0, world(roll, roll.laneTabRect(arstro::solaris_ui::PianoRoll::LaneBend)).y + 4.0, 0, r.now);
    assert(lastEdit() == "notes set " + pt + " \"67@4\" --chance-by 0.05");
    r.app->pointer(2, world(roll, roll.laneTabRect(arstro::solaris_ui::PianoRoll::LaneBend)).x + 4.0, world(roll, roll.laneTabRect(arstro::solaris_ui::PianoRoll::LaneBend)).y + 4.0, 0, r.now + 40.0);
    r.settle();
    assert(roll.lane() == arstro::solaris_ui::PianoRoll::LaneBend);
    // Bend, C4 and E4 selected, an empty lane, two notches up: the lane under them only, eased as it turns
    press(noteAt(60, 0.0), false);
    press(noteAt(64, 1.0), true);
    turn(c4, 1.0);
    turn(c4, 1.0);
    r.frame();
    const double b0 = roll.exprLive("bend", 0.0);
    assert(b0 > 0.05 && b0 < 0.1);
    r.pump(500.0);
    assert(lastEdit() == "expr set " + pt + " \"0:0.1 0.998958:0.1 1:0.1 1.99896:0.1 2:0\" --lane bend");
    const auto bend = lane("bend");
    assert(std::fabs(valueAt(bend, 0.5) - 0.1) < 1e-9 && std::fabs(valueAt(bend, 1.5) - 0.1) < 1e-9 && valueAt(bend, 2.0) == 0.0 && valueAt(bend, 5.0) == 0.0);
    r.settle();
    // Mod, G4 alone with points of the lane under it and after it: under it +0.05, outside it as it was
    r.cmd("expr set " + pt + " \"5:0.3 8:0.8\" --lane mod");
    r.click(world(roll, roll.laneTabRect(arstro::solaris_ui::PianoRoll::LaneMod)));
    press(noteAt(67, 4.0), false);
    const auto before = lane("cc1");
    turn(noteAt(67, 4.0), 1.0);
    r.pump(500.0);
    assert(contains(lastEdit(), "expr set " + pt + " \"") && contains(lastEdit(), "--lane mod"));
    const auto after = lane("cc1");
    for (double b : {0.0, 2.0, 3.99, 6.0, 7.0, 7.9})
        assert(std::fabs(valueAt(after, b) - valueAt(before, b)) < 1e-6); // outside the note: as it was
    for (double b : {4.0, 4.5, 5.0, 5.5, 5.99})
        assert(std::fabs(valueAt(after, b) - (valueAt(before, b) + 0.05)) < 1e-3); // under it: moved
    pass("Alt+wheel (R-ROLL-13): the lane shown for the selection or the note under the pointer — velocity and chance each the note's own, eased, ONE `notes set --vel-by | --chance-by` once the wheel rests or the next gesture comes, nothing for a turn undone; Bend / Mod ONE `expr set`, the lane moved under the notes and as it was outside them");
}

static void test_notes_copied_from_one_clips_roll_to_anothers()
{
    // D-25 (R-ROLL-8): notes copied in one MIDI clip's roll paste into ANOTHER clip's roll with Ctrl+V right after it is
    // opened from the lanes — no press inside it first, and never a clip; a press on the lanes gives the keys back to
    // them; a press on a roll's title bar (bringing it forward) gives them to that roll
    sltest::Rig r("ui-notesacross", 1280, 800);
    r.cmd("project new " + r.song("Across") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    const std::string a = r.svc->model().clips[0].id, pa = r.svc->model().clips[0].pattern, ch = r.svc->model().clips[0].track;
    r.cmd("notes add " + pa + " \"C4@0:1 E4@1:1 G4@2:2\"");
    r.cmd("clip add --strip " + ch + " --at 4.75 --length 0.75");   // left of where the rolls' windows open
    const std::string b = r.svc->model().clips.back().id, pb = r.svc->model().clips.back().pattern;
    assert(b != a && pb != pa && !pb.empty());
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &wl = r.app->project().windows();
    auto lastEdit = [&]() {
        for (auto it = r.sent.rbegin(); it != r.sent.rend(); ++it)
            if (it->rfind("note preview ", 0) != 0) return *it;
        return std::string();
    };
    auto notesOf = [&](const std::string &pt) {
        for (const auto &x : r.svc->model().patterns)
            if (x.id == pt) return x.notes.size();
        return (size_t)0;
    };
    // a clip copied on the lanes first: a Ctrl+V the lanes take would duplicate it
    const artboard::Rect ca = world(tl, tl.clipRect(a));
    r.click(ca.x + 12.0, cy(ca));
    r.settle();
    r.key('C', true);
    // A's roll, opened from its clip: its keys at once — Ctrl+A, Ctrl+C copy its notes
    r.click(ca.x + 12.0, cy(ca));
    r.click(ca.x + 12.0, cy(ca));
    r.settle();
    auto &rollA = *wl.roll(pa);
    r.key('A', true);
    assert(rollA.selectionCount() == 3);
    r.key('C', true);
    // B's roll, opened from its clip: Ctrl+V pastes the notes there — not a clip
    const artboard::Rect cb = world(tl, tl.clipRect(b));
    const arstro::solaris_ui::FloatWindow *wa = wl.window("roll:" + pa);
    assert(cb.right() < world(*wa, wa->localBounds()).x - 26.0); // the clip is not under a roll's window
    r.click(cb.x + 6.0, cy(cb));
    r.click(cb.x + 6.0, cy(cb));
    r.settle();
    auto &rollB = *wl.roll(pb);
    assert(wl.frontRoll() == &rollB);
    r.key('V', true);
    assert(lastEdit() == "notes add " + pb + " \"60@0:1:100 64@1:1:100 67@2:2:100\"" && notesOf(pb) == 3 && rollB.selectionCount() == 3);
    for (const auto &l : r.sent) assert(l.rfind("clip duplicate", 0) != 0);
    r.settle();
    // a press on the lanes' empty space: the keys are theirs — Ctrl+V is the clip copied there
    const double gap = (cb.x + ca.right()) * 0.5;
    r.click(gap, cy(ca));
    r.settle();
    r.key('V', true);
    assert(lastEdit().rfind("clip duplicate " + a + " --at ", 0) == 0);
    r.settle();
    // a press on A's title bar — behind B, it comes forward — gives A the keys
    const artboard::Rect ta = world(*wa, wa->titleRect());
    r.click(ta.right() - 60.0, ta.y + 8.0);
    r.settle();
    assert(wl.frontRoll() == &rollA);
    r.key('V', true);
    assert(lastEdit() == "notes add " + pa + " \"60@0:1:100 64@1:1:100 67@2:2:100\"");
    pass("D-25: notes copied in one clip's roll paste into another clip's roll right after it is opened from the lanes (never a clip); a press on the lanes gives them the keys; a press on a roll's title bar gives it the keys");
}

static void test_the_rolls_selection_and_what_is_done_to_it()
{
    sltest::Rig r("ui-rollsel", 1280, 800);
    r.cmd("project new " + r.song("Sel") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("set " + pt + ".length=8");
    r.cmd("notes add " + pt + " \"C4@0:2 E4@0.25:1.75 G4@0.5 C5@0.75 E5@1\"");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &wl = r.app->project().windows();
    const artboard::Rect clip = world(tl, tl.clipRect(ac));
    r.click(clip.x + 12.0, cy(clip));
    r.click(clip.x + 12.0, cy(clip));
    r.settle();
    auto &roll = *wl.roll(pt);
    const artboard::Rect rw = world(roll, artboard::Rect{0, 0, 0, 0});
    auto noteAt = [&](int pitch, double at) { return world(roll, roll.noteRect(pitch, at)); };
    auto press = [&](double x, double y, bool shift, bool ctrl) {
        r.app->pointer(0, x, y, 0, r.now, false, shift, ctrl);
        r.app->pointer(2, x, y, 0, r.now, false, shift, ctrl);
        r.frame();
    };
    auto keyMod = [&](int code, bool shift, bool ctrl) {
        artboard::KeyEvent e;
        e.type = artboard::KeyEvent::Type::Down;
        e.keyCode = code;
        e.shift = shift;
        e.ctrl = ctrl;
        r.app->key(e);
        r.frame();
    };
    auto lastEdit = [&]() {
        for (auto it = r.sent.rbegin(); it != r.sent.rend(); ++it)
            if (it->rfind("note preview ", 0) != 0) return *it;
        return std::string();
    };
    auto has = [&](const std::string &p, int pitch, double at) {
        for (const auto &x : r.svc->model().patterns)
            if (x.id == p)
                for (const auto &n : x.notes)
                    if (n.pitch == pitch && std::fabs(n.at - at) < 1e-9) return true;
        return false;
    };
    // a click selects — lit, eased in; Shift+click adds
    artboard::Rect g4 = noteAt(67, 0.5);
    press(cx(g4), cy(g4), false, false);
    r.frame();
    assert(roll.selectionCount() == 1 && roll.selected(67, 0.5));
    const double lit = roll.selectAmount(67, 0.5);
    assert(lit > 0.0 && lit < 1.0);
    press(cx(noteAt(72, 0.75)), cy(noteAt(72, 0.75)), true, false);
    press(cx(noteAt(76, 1.0)), cy(noteAt(76, 1.0)), true, false);
    r.settle();
    assert(roll.selectionCount() == 3 && roll.selectAmount(67, 0.5) == 1.0);
    // a selected note dragged carries the selection with the pointer: ONE `notes move` when let go
    const size_t mark = r.sent.size();
    g4 = noteAt(67, 0.5);
    const double dx = roll.beatToX(1.5) - roll.beatToX(0.5), dy = roll.pitchToY(69) - roll.pitchToY(67);
    r.drag(cx(g4), cy(g4), cx(g4) + dx, cy(g4) + dy, 8, false);
    for (size_t i = mark; i < r.sent.size(); ++i) assert(r.sent[i].rfind("note preview ", 0) == 0); // heard (R-ROLL-7), no edit until it lands
    r.app->pointer(2, cx(g4) + dx, cy(g4) + dy, 0, r.now);
    r.frame();
    assert(lastEdit() == "notes move " + pt + " \"67@0.5 72@0.75 76@1\" --by 1 --semi 2");
    assert(has(pt, 69, 1.5) && has(pt, 74, 1.75) && has(pt, 78, 2) && roll.selected(69, 1.5) && roll.selectionCount() == 3);
    r.settle();
    // the arrows: ↑ a semitone, Shift+↓ an octave, ← a snap step — each ONE line
    keyMod(38, false, false);
    assert(lastEdit() == "notes move " + pt + " \"69@1.5 74@1.75 78@2\" --by 0 --semi 1");
    keyMod(40, true, false);
    assert(lastEdit() == "notes move " + pt + " \"70@1.5 75@1.75 79@2\" --by 0 --semi -12");
    keyMod(37, false, false);
    assert(lastEdit() == "notes move " + pt + " \"58@1.5 63@1.75 67@2\" --by -0.25 --semi 0");
    assert(has(pt, 58, 1.25) && has(pt, 63, 1.5) && has(pt, 55, 1.75) == false && has(pt, 67, 1.75));
    // Ctrl+D: a copy right after it — its span, 1.25 to 2.0, is 0.75 (a whole number of sixteenths) — the copy selected
    keyMod('D', false, true);
    assert(lastEdit() == "notes add " + pt + " \"58@2:0.25:100 63@2.25:0.25:100 67@2.5:0.25:100\"");
    assert(has(pt, 58, 2) && roll.selected(67, 2.5) && !roll.selected(67, 1.75) && roll.selectionCount() == 3);
    // Ctrl+C here, Ctrl+V in another roll: at the same beats, selected there
    keyMod('C', false, true);
    r.cmd("pattern new --name Other --length 4");
    const std::string pt2 = r.svc->model().patterns.back().id;
    r.frame();
    wl.openRoll(pt2);
    r.settle();
    auto &other = *wl.roll(pt2);
    const artboard::Rect ow = world(other, other.gridRect());
    press(ow.x + 30.0, ow.y + 30.0, false, true);                     // a Ctrl-press on its empty grid: the keys are its
    keyMod('V', false, true);
    assert(lastEdit() == "notes add " + pt2 + " \"58@2:0.25:100 63@2.25:0.25:100 67@2.5:0.25:100\"");
    assert(has(pt2, 63, 2.25) && other.selectionCount() == 3);
    wl.close("roll:" + pt2);
    r.settle();
    // back in the first: Ctrl+A, then Delete — ONE `notes delete`
    const artboard::Rect rg = world(roll, roll.gridRect());
    press(rg.right() - 20.0, rg.bottom() - 10.0, false, true);        // a Ctrl-press on its empty grid: the keys are its again
    keyMod('A', false, true);
    const int all = roll.selectionCount();
    assert(all == 8);
    keyMod(46, false, false);
    assert(lastEdit().rfind("notes delete " + pt + " \"", 0) == 0 && roll.selectionCount() == 0);
    for (const auto &x : r.svc->model().patterns)
        if (x.id == pt) assert(x.notes.empty());
    // a Ctrl+drag draws a box selecting what it touches; Escape lets go
    r.cmd("notes add " + pt + " \"C4@0 D4@0.5 E4@1 F4@3\"");
    r.settle();
    const artboard::Rect a0 = noteAt(60, 0), a1 = noteAt(64, 1.0);
    // from just inside the grid, a row above E4 (empty there), to below C4 past E4's end
    const double bx0 = a0.x + 2.0, by0 = a1.y - 4.0, bx1 = a1.right() + 4.0, by1 = a0.bottom() + 4.0;
    r.app->pointer(0, bx0, by0, 0, r.now, false, false, true);
    for (int k = 1; k <= 6; ++k) { r.app->pointer(1, bx0 + k * (bx1 - bx0) / 6.0, by0 + k * (by1 - by0) / 6.0, 0, r.now, false, false, true); r.frame(); }
    assert(roll.boxRect().w > 0.0);
    r.app->pointer(2, a1.right() + 4.0, a0.bottom() + 4.0, 0, r.now, false, false, true);
    r.frame();
    assert(roll.selectionCount() == 3 && roll.selected(62, 0.5) && !roll.selected(65, 3));
    keyMod(27, false, false);
    assert(roll.selectionCount() == 0);
    // U-10: a Ctrl+drag that starts ON a selected note is still a box — Ctrl never moves a note
    keyMod('A', false, true);
    const size_t m2 = r.sent.size();
    const artboard::Rect c4 = noteAt(60, 0);
    r.app->pointer(0, c4.x + 3.0, cy(c4), 0, r.now, false, false, true);
    for (int k = 1; k <= 6; ++k) { r.app->pointer(1, c4.x + 3.0 + k * 10.0, cy(c4) - k * 2.0, 0, r.now, false, false, true); r.frame(); }
    r.app->pointer(2, c4.x + 63.0, cy(c4) - 12.0, 0, r.now, false, false, true);
    r.settle();
    for (size_t i = m2; i < r.sent.size(); ++i) assert(r.sent[i].rfind("notes move", 0) != 0 && r.sent[i].rfind("note move", 0) != 0);
    assert(has(pt, 60, 0) && roll.selected(60, 0) && roll.selectionCount() < 4);
    keyMod(27, false, false);
    // the keys follow the pointer: a press on the lanes, and Delete is not the roll's
    const artboard::Rect ruler = world(tl, tl.rulerRect());
    press(ruler.x + 40.0, ruler.bottom() + 200.0, false, false);     // the lanes, left of the roll's window
    keyMod('A', false, true);
    assert(roll.selectionCount() == 0);
    pass("The roll's selection (R-ROLL-8): click and Shift+click select (lit, eased); a selected note drags the selection as ONE `notes move`; ↑ ↓ (Shift: octave) ← → move it; Ctrl+D lays a copy after it; Ctrl+C / Ctrl+V paste into another roll; Ctrl+A and Delete; a Ctrl box; Escape; the keys go to the roll last pressed");
}

static void test_the_length_a_click_makes_and_a_window_resized()
{
    sltest::Rig r("ui-rolllen", 1280, 800);
    r.cmd("project new " + r.song("Len") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("note add " + pt + " --pitch 60 --at 0 --length 0.25");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &wl = r.app->project().windows();
    const artboard::Rect clip = world(tl, tl.clipRect(ac));
    r.click(clip.x + 12.0, cy(clip));
    r.click(clip.x + 12.0, cy(clip));
    r.settle();
    auto &roll = *wl.roll(pt);
    auto lastEdit = [&]() {
        for (auto it = r.sent.rbegin(); it != r.sent.rend(); ++it)
            if (it->rfind("note preview ", 0) != 0) return *it;
        return std::string();
    };
    // R-ROLL-10: the chip names the length a click makes; its menu chooses one — the view's, no line
    assert(roll.clickLength() == 0.25);
    const size_t mark = r.sent.size();
    r.click(world(roll, roll.lengthRect()));
    r.settle();
    auto &menu = r.app->menu();
    assert(menu.isOpen() && menu.itemCount() == 7 && r.sent.size() == mark);
    r.click(menu.itemRect(4));                                           // 1/4
    r.settle();
    assert(roll.clickLength() == 1.0);
    const artboard::Rect rw = world(roll, artboard::Rect{0, 0, 0, 0});
    r.click(rw.x + roll.beatToX(2.1), rw.y + roll.pitchToY(64) + roll.kNoteH * 0.5);
    r.settle();
    assert(lastEdit() == "note add " + pt + " --pitch 64 --at 2 --length 1");
    // "Last used": the length of the note last made or resized
    r.click(world(roll, roll.lengthRect()));
    r.settle();
    r.click(menu.itemRect(0));
    r.settle();
    assert(roll.clickLength() == 0.25);
    const artboard::Rect n60 = world(roll, roll.noteRect(60, 0.0));
    r.drag(n60.right() - 2.0, cy(n60), rw.x + roll.beatToX(2.0) + 1.0, cy(n60), 6);
    r.settle();
    assert(roll.clickLength() == 2.0);
    // R-WIN-5: the corner resizes the window — the pointer's, the roll laid out at the new size
    auto &w = *wl.window("roll:" + pt);
    const double w0 = w.width.value(), h0 = w.height.value(), grid0 = roll.gridRect().h;
    const artboard::Rect g = world(w, w.gripRect());
    r.drag(cx(g), cy(g), cx(g) - 150.0, cy(g) + 120.0, 6, false);
    assert(std::fabs(w.width.value() - (w0 - 150.0)) < 0.5 && std::fabs(w.height.value() - (h0 + 120.0)) < 0.5);
    r.app->pointer(2, cx(g) - 150.0, cy(g) + 120.0, 0, r.now);
    r.settle();
    assert(std::fabs(roll.gridRect().h - (grid0 + 120.0)) < 0.5);           // more rows to see
    // never smaller than the floor, never out of the layer
    const artboard::Rect g2 = world(w, w.gripRect());
    r.drag(cx(g2), cy(g2), cx(g2) - 2000.0, cy(g2) - 2000.0, 6);
    r.settle();
    assert(w.width.value() == arstro::solaris_ui::FloatWindow::kMinW && w.height.value() == arstro::solaris_ui::FloatWindow::kMinH);
    const artboard::Rect g3 = world(w, w.gripRect());
    r.drag(cx(g3), cy(g3), cx(g3) + 4000.0, cy(g3) + 4000.0, 6);
    r.settle();
    assert(w.x.value() + w.width.value() <= wl.width.value() + 0.5 && w.y.value() + w.height.value() <= wl.height.value() + 0.5);
    pass("The length a click makes is named and chosen (R-ROLL-10): the chip's menu, 'Last used' following a resize; a window resized by its corner (R-WIN-5): the pointer's, its content laid out anew, never below the floor nor out of the layer");
}

static void test_the_wheel_scrolls_sideways_with_shift()
{
    // D-5: Shift goes with the wheel through App::wheel (the window passes it, and a sideways swipe arrives as it)
    sltest::Rig r("ui-sideways", 1280, 800);
    r.cmd("project new " + r.song("Side") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 64");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("set " + pt + ".length=64");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &wl = r.app->project().windows();
    // the lanes: Shift+wheel moves time, not the rows
    const artboard::Rect ruler = world(tl, tl.rulerRect());
    const double t0 = tl.beatToX(0.0), row0 = tl.rowRect(0).y;
    r.app->wheel(ruler.x + 200.0, ruler.bottom() + 30.0, -3.0, false, true);
    r.settle();
    assert(tl.beatToX(0.0) < t0 - 1.0 && tl.rowRect(0).y == row0);
    // the roll: the same
    wl.openRoll(pt, ac);
    r.settle();
    auto &roll = *wl.roll(pt);
    const artboard::Rect g = world(roll, roll.gridRect());
    const double x0 = roll.beatToX(0.0), y60 = roll.pitchToY(60);
    r.app->wheel(cx(g), cy(g), -3.0, false, true);
    r.settle();
    assert(roll.beatToX(0.0) < x0 - 1.0 && roll.pitchToY(60) == y60);
    // and without Shift the wheel still scrolls the rows
    r.app->wheel(cx(g), cy(g), -2.0);
    r.settle();
    assert(roll.pitchToY(60) != y60);
    pass("D-5: Shift+wheel scrolls sideways — the lanes and the roll move time, not rows; the plain wheel still scrolls rows");
}

static void test_a_short_drag_lands_where_it_was_let_go()
{
    // D-6: zoomed out, a sixteenth is ~6 px — a pull shorter than the recognizer's 5 px threshold was a click
    sltest::Rig r("ui-shortdrag", 1280, 800);
    r.cmd("project new " + r.song("Short") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    const std::string ac = r.svc->model().clips[0].id, pt = r.svc->model().clips[0].pattern;
    r.cmd("notes add " + pt + " \"E4@0.25:2 G4@1.1:0.25\"");             // G4 off the grid
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openRoll(pt, ac);
    r.settle();
    auto &roll = *wl.roll(pt);
    const artboard::Rect g = world(roll, roll.gridRect());
    for (int k = 0; k < 3; ++k) r.app->wheel(cx(g), cy(g), -1.0, true); // zoomed out: 48 → ~25 px a beat
    r.settle();
    const artboard::Rect rw = world(roll, artboard::Rect{0, 0, 0, 0});
    auto lastEdit = [&]() {
        for (auto it = r.sent.rbegin(); it != r.sent.rend(); ++it)
            if (it->rfind("note preview ", 0) != 0) return *it;
        return std::string();
    };
    // E4's end pulled back one sixteenth: 4 px, under the threshold — it lands
    const artboard::Rect e4 = world(roll, roll.noteRect(64, 0.25));
    const double to = rw.x + roll.beatToX(2.0) - 1.0;
    assert(e4.right() - 2.0 - to < 5.0);
    const size_t m0 = r.sent.size();
    r.drag(e4.right() - 2.0, cy(e4), to, cy(e4), 4);
    r.settle();
    assert(lastEdit() == "note move " + pt + " --pitch 64 --at 0.25 --length 1.75");
    for (size_t i = m0; i < r.sent.size(); ++i) assert(r.sent[i].rfind("note add", 0) != 0); // and nothing else: not a click too
    // a click on the off-grid G4 moves nothing (a release where it was pressed is a click)
    const size_t mark = r.sent.size();
    const artboard::Rect g4 = world(roll, roll.noteRect(67, 1.1));
    r.click(g4.x + 2.0, cy(g4));
    r.settle();
    for (size_t i = mark; i < r.sent.size(); ++i) assert(r.sent[i].rfind("note move", 0) != 0);
    assert(roll.selected(67, 1.1));
    // D-7: a sixteenth zoomed out (~5 px) is grabbed by its body and moved, not resized: its right third is the edge
    r.cmd("note add " + pt + " --pitch 72 --at 3 --length 0.25");
    r.settle();
    const artboard::Rect c5 = world(roll, roll.noteRect(72, 3.0));
    assert(c5.w < 8.0);
    const size_t m1 = r.sent.size();
    r.drag(c5.x + 1.5, cy(c5), c5.x + 1.5, cy(c5) - 2.0 * roll.kNoteH, 6);
    r.settle();
    assert(lastEdit() == "note move " + pt + " --pitch 72 --at 3 --to-pitch 74 --to-at 3");
    for (size_t i = m1; i < r.sent.size(); ++i) assert(r.sent[i].find("--length") == std::string::npos || r.sent[i].rfind("note preview", 0) == 0);
    pass("D-6: a drag shorter than the recognizer's threshold lands where it was let go (a sixteenth pulled at ~6 px); a click moves nothing. D-7: a ~5 px note is grabbed by its body and moved");
}

static void test_a_line_added_and_sources_relinked()
{
    sltest::Rig r("ui-lines", 1280, 800);
    r.cmd("project new " + r.song("Lines") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");        // ch_2
    r.settle();
    auto &d = r.app->project().dock();
    auto &menu = r.app->menu();
    const std::string mx = r.svc->model().mixers[0].id, ac = r.svc->model().clips[0].id;
    // "+ Line" after the page's last card: a menu of an audio line, a bus and every instrument — one line each
    const artboard::Rect add0 = world(d, d.addLineRect());
    assert(add0.w > 0.0);
    r.click(add0);
    r.settle();
    assert(menu.isOpen() && menu.item(0).label == "Audio line" && menu.item(1).label == "Bus");
    int synth = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Pulsar") synth = i;
    assert(synth >= 2);
    r.click(menu.itemRect(synth));
    r.frame();
    r.frame();
    assert(sentLine(r, "strip add --kind instrument --instrument pulsar --mixer " + mx));
    std::string added;
    for (const auto &st : r.svc->model().strips)
        if (st.kind == "instrument" && st.id != "ch_2") added = st.id;
    // the new card grows in, and "+ Line" slides along with it — caught between
    const double w = d.cardRect(added).w, ax = world(d, d.addLineRect()).x;
    assert(w > 0.0 && w < arstro::solaris_ui::MixerDock::kStripW - 0.5);
    assert(ax > add0.x + 0.5 && ax < add0.x + arstro::solaris_ui::MixerDock::kStripW - 0.5);
    r.settle();
    assert(std::fabs(d.addLineRect().x - 6.5 - d.cardRect(added).right()) < 0.5); // right after the last card (two now feed Main: a group)
    // a strip's menu: "Move Its Clips to ▸" — the lines of its kind — is ONE `strip relink`
    const artboard::Rect card = world(d, d.cardRect("ch_2"));
    r.click(card.x + 20.0, card.y + 16.0, 2);
    r.settle();
    int move = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label.rfind("Move Its Clips to", 0) == 0) move = i;
    assert(menu.isOpen() && move >= 0);
    r.click(menu.itemRect(move));
    r.settle();
    assert(menu.isOpen() && menu.itemCount() == 1);              // only the other instrument line
    r.click(menu.itemRect(0));
    r.settle();
    assert(sentLine(r, "strip relink ch_2 --to " + added) && r.svc->model().clips[0].track == added);
    // a clip's menu on the lanes: "Play Through ▸" — the strips of its kind — is ONE `clip move --strip`
    auto &tl = r.app->project().timeline();
    const artboard::Rect clip = world(tl, tl.clipRect(ac));
    r.click(clip.x + 12.0, cy(clip), 2);
    r.settle();
    assert(menu.isOpen() && menu.item(0).label.rfind("Play Through", 0) == 0);
    r.click(menu.itemRect(0));
    r.settle();
    int back = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label.rfind(r.svc->model().strips[1].name, 0) == 0 && menu.item(i).label.find("now") == std::string::npos) back = i;
    assert(menu.itemCount() == 2 && back >= 0);
    r.click(menu.itemRect(back));
    r.settle();
    assert(sentLine(r, "clip move " + ac + " --strip ch_2") && r.svc->model().clips[0].track == "ch_2");
    pass("Lines: \"+ Line\" adds an audio line, a bus or any instrument to the page in one line, the card growing in and \"+ Line\" sliding along (eased); a strip's clips move to another line in one `strip relink`; a clip plays through another strip from its menu (R-MIX-13/14)");
}

static void test_a_strip_keys_a_later_compressor()
{
    sltest::Rig r("ui-key", 1280, 800);
    r.cmd("project new " + r.song("Key") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");       // ch_2, the kick
    r.cmd("clip add --instrument pulsar --at 0 --length 4");       // ch_3, the bass — later in order
    r.cmd("device add ch_3 --type compressor");
    r.settle();
    auto &d = r.app->project().dock();
    auto &menu = r.app->menu();
    // the kick's menu: "Sidechain to ▸" offers exactly the service's keyTargets; one is ONE line
    const artboard::Rect card = world(d, d.cardRect("ch_2"));
    r.click(card.x + 20.0, card.y + 16.0, 2);
    r.settle();
    int key = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label.rfind("Sidechain to", 0) == 0) key = i;
    assert(menu.isOpen() && key >= 0);
    r.click(menu.itemRect(key));
    r.settle();
    auto keyTargetsOf = [&](const std::string &id) {
        for (const auto &st : r.svc->model().strips)
            if (st.id == id) return st.keyTargets;
        return std::vector<std::string>{};
    };
    const auto targets = keyTargetsOf("ch_2");
    assert(menu.isOpen() && menu.itemCount() == (int)targets.size());
    int bassItem = -1;
    for (size_t i = 0; i < targets.size(); ++i)
        if (targets[i] == "ch_3") bassItem = (int)i;
    assert(bassItem >= 0);
    r.click(menu.itemRect(bassItem));
    r.settle();
    assert(sentLine(r, "send add ch_2 --to ch_3 --sidechain"));
    bool keyed = false;
    for (const auto &st : r.svc->model().strips)
        for (const auto &sd : st.sends) keyed |= st.id == "ch_2" && sd.sidechain;
    assert(keyed);
    // and no key back from the bass to the kick: keys only go forward in processing order
    const auto back = keyTargetsOf("ch_3");
    assert(std::find(back.begin(), back.end(), "ch_2") == back.end());
    pass("Sidechain: a strip's menu keys a later strip in one `send add --sidechain`, offering exactly the service's keyTargets (R-MIX-15)");
}

static void test_the_loop_region_on_the_ruler()
{
    sltest::Rig r("ui-loop", 1280, 800);
    r.cmd("project new " + r.song("Loop") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 16");
    r.settle();
    auto &tl = r.app->project().timeline();
    assert(tl.loopRect().w == 0.0);
    // a shell's loop: the brace fades in where it is, then MOVES eased when changed
    r.cmd("transport loop 4 8");
    r.frame();
    r.frame();
    assert(tl.loopAmount() > 0.0 && tl.loopAmount() < 1.0);
    r.settle();
    assert(tl.loopAmount() == 1.0 && std::fabs(tl.loopRect().x - tl.beatToX(4.0)) < 0.5 && std::fabs(tl.loopRect().right() - tl.beatToX(8.0)) < 0.5);
    r.cmd("transport loop 2 6");
    r.frame();
    r.frame();
    assert(tl.loopFromLive() < 4.0 && tl.loopFromLive() > 2.0);
    r.settle();
    assert(std::fabs(tl.loopFromLive() - 2.0) < 1e-9);
    // Shift-drag on the ruler: the brace is the pointer's while held; ONE line on release; it stays
    const artboard::Rect ruler = world(tl, tl.rulerRect());
    const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
    const double y = cy(ruler);
    r.drag(tw.x + tl.beatToX(9.1), y, tw.x + tl.beatToX(12.9), y, 6, false, true);
    assert(std::fabs(tl.loopRect().x - tl.beatToX(9.0)) < 0.5 && std::fabs(tl.loopRect().right() - tl.beatToX(13.0)) < 0.5);
    r.app->pointer(2, tw.x + tl.beatToX(12.9), y, 0, r.now, false, true);
    r.frame();
    assert(sentLine(r, "transport loop 9 13"));
    assert(std::fabs(tl.loopRect().x - tl.beatToX(9.0)) < 0.5); // where it was let go: nothing jumps
    r.settle();
    assert(r.svc->model().transport.loopFrom == 9.0 && r.svc->model().transport.loopTo == 13.0);
    // a click inside the brace clears it — and it fades out
    const artboard::Rect br = world(tl, tl.loopRect());
    r.click(cx(br), cy(br));
    r.frame();
    r.frame();
    assert(sentLine(r, "transport loop off") && tl.loopAmount() > 0.0 && tl.loopAmount() < 1.0);
    r.settle();
    assert(tl.loopAmount() == 0.0 && r.svc->model().transport.loopTo <= r.svc->model().transport.loopFrom);
    // a plain click on the ruler still seeks
    r.click(tw.x + tl.beatToX(3.0), y);
    r.settle();
    assert(sentLine(r, "transport seek 3"));
    pass("Loop region: a shell's loop fades in and moves eased; Shift-drag on the ruler is the pointer's, one `transport loop` on release, staying; a click inside clears it, fading; a plain click seeks (R-EDM-7)");
}

static void test_the_ruler_is_dragged()
{
    // R-TIME-6: a drag on the ruler — the playhead is the pointer's, a seek at each grid line; the loop's
    // brace moved by its body and resized by an end, ONE `transport loop` on release
    sltest::Rig r("ui-ruler-drag", 1280, 800);
    r.cmd("project new " + r.song("Scrub") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 16");
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect ruler = world(tl, tl.rulerRect());
    const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
    const double top = ruler.y + Timeline::kRulerH * 0.25, low = ruler.y + Timeline::kRulerH * 0.75;
    auto seeks = [&] {
        std::vector<std::string> out;
        for (const auto &l : r.sent)
            if (l.rfind("transport seek ", 0) == 0) out.push_back(l);
        return out;
    };
    const double step = tl.snapStep();
    assert(step > 0.0);
    // held: the playhead is EXACTLY the pointer's on the grid (not eased toward it), and the song was told
    // at every line it crossed — not once at the end
    r.drag(tw.x + tl.beatToX(1.1), top, tw.x + tl.beatToX(6.9), top, 6, false);
    assert(tl.scrubbing());
    const double want = std::round(6.9 / step) * step;
    assert(tl.playheadBeat() == want);
    const auto held = seeks();
    assert(held.size() >= 4 && held.back() == "transport seek " + Timeline::beatText(want));
    r.app->pointer(2, tw.x + tl.beatToX(6.9), top, 0, r.now);
    r.frame();
    assert(!tl.scrubbing() && seeks().size() == held.size());    // let go on the line it was on: nothing more to say
    r.frame();
    assert(tl.playheadBeat() == want && r.svc->model().transport.position == want); // nothing eases back
    // while PLAYING the playhead is still the pointer's, not the audio's
    r.cmd("transport play");
    r.pump(100.0);
    r.drag(tw.x + tl.beatToX(2.0), top, tw.x + tl.beatToX(10.2), top, 4, false);
    const double held2 = std::round(10.2 / step) * step;
    for (int k = 0; k < 6; ++k)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        r.frame();
        assert(tl.playheadBeat() == held2);
    }
    r.app->pointer(2, tw.x + tl.beatToX(10.2), top, 0, r.now);
    r.frame();
    r.cmd("transport stop");
    r.settle();
    assert(r.svc->model().transport.position >= held2);            // it played on from where it was let go
    // the loop's brace: its body moves it, its length kept — the pointer's while held, one line on release
    r.cmd("transport loop 4 8");
    r.settle();
    const size_t before = r.sent.size();
    r.drag(tw.x + tl.beatToX(5.0), low, tw.x + tl.beatToX(7.0), low, 6, false);
    assert(tl.braceDragging() && !tl.scrubbing());
    assert(std::fabs(tl.loopRect().x - tl.beatToX(6.0)) < 0.5 && std::fabs(tl.loopRect().right() - tl.beatToX(10.0)) < 0.5);
    assert(r.sent.size() == before);                                // nothing said while held
    r.app->pointer(2, tw.x + tl.beatToX(7.0), low, 0, r.now);
    r.frame();
    assert(r.sent.size() == before + 1 && r.sent.back() == "transport loop 6 10");
    assert(std::fabs(tl.loopRect().x - tl.beatToX(6.0)) < 0.5);     // where it was let go
    r.settle();
    assert(r.svc->model().transport.loopFrom == 6.0 && r.svc->model().transport.loopTo == 10.0);
    // an end resizes it; it never crosses the other end
    r.drag(tw.x + tl.beatToX(10.0), low, tw.x + tl.beatToX(12.0), low, 6);
    assert(r.sent.back() == "transport loop 6 12");
    r.settle();
    r.drag(tw.x + tl.beatToX(6.0), low, tw.x + tl.beatToX(20.0), low, 6);
    assert(r.sent.back() == "transport loop " + Timeline::beatText(12.0 - step) + " 12");
    r.settle();
    // a click is still a seek (R-TIME-5), and the playhead eases there
    r.click(tw.x + tl.beatToX(3.0), top);
    r.frame();
    assert(r.sent.back() == "transport seek 3");
    r.settle();
    assert(tl.playheadBeat() == 3.0);
    pass("The ruler dragged: the playhead is the pointer's on the grid, a seek at each line, playing or not, staying where let go; the loop's brace moved by its body and resized by an end, one `transport loop` on release; a click still seeks (R-TIME-6)");
}

static void test_a_sample_dropped_on_a_drum_loads_it()
{
    sltest::Rig r("ui-dropdrum", 1280, 800);
    r.cmd("folder add /music/Samples");
    r.cmd("project new " + r.song("Sampler") + ".slp --bpm 120");
    r.cmd("strip add --kind instrument --instrument drumfactory"); // ch_2, dv_1 — its own kick
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openDevice("dv_1");
    r.settle();
    auto &panel = *wl.devicePanel("dv_1");
    assert(panel.takesSample());
    // a sample from the browser, dragged onto the drum's window: it lights (eased), and the drop is ONE line
    auto &b = r.app->project().browser();
    r.click(world(b, b.rowRect(0)));
    r.settle();
    int kick = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).label == "808 kick.wav") kick = i;
    assert(kick > 0);
    const artboard::Rect from = world(b, b.rowRect(kick));
    const artboard::Rect win = world(*wl.window("dev:dv_1"), artboard::Rect{0, 0, wl.window("dev:dv_1")->width.value(), wl.window("dev:dv_1")->height.value()});
    r.drag(cx(from), cy(from), cx(win), cy(win), 4, false);
    assert(wl.samplerAt(artboard::Point{cx(win), cy(win)}) == "dv_1");
    r.frame();                                                       // the tween began on the last move's frame
    assert(panel.dropAmount() > 0.0 && panel.dropAmount() < 1.0);
    r.settle();
    assert(panel.dropAmount() == 1.0);
    r.app->pointer(2, cx(win), cy(win), 0, r.now);
    r.settle();
    assert(sentLine(r, "set dv_1.sample=\"/music/Samples/808 kick.wav\""));
    assert(panel.dropAmount() == 0.0);
    assert(r.svc->model().clips.empty()); // it loaded the drum; it did not place a clip
    pass("Drum Factory: a sample dragged onto its window lights it (eased) and is ONE `set <dv>.sample=` (R-EDM-8, R-INST-15)");
}

static void test_a_sound_dropped_on_an_oscillator_becomes_its_table()
{
    // R-UI-35 on the lab face (R-UI-36): a sound dragged from the browser onto an oscillator's block is ONE
    // `device table` line for THAT oscillator; the table is the song's and the oscillator plays it
    sltest::Rig r("ui-table", 1440, 900);
    r.cmd("folder add /music/Samples");
    r.cmd("project new " + r.song("Table") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                // ch_2, dv_1
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openDevice("dv_1");
    r.settle();
    auto &panel = *wl.devicePanel("dv_1");
    auto *f = panel.lab();
    assert(f && !panel.takesSample());
    // the oscillators' blocks: the first over the second (their level dials say where)
    const artboard::Rect o1 = world(*f, f->controlRect("osc1.level")), o2 = world(*f, f->controlRect("osc2.level"));
    assert(panel.tableAt(artboard::Point{o1.x - 200.0, cy(o1)}) == "osc1" && panel.tableAt(artboard::Point{o2.x - 200.0, cy(o2)}) == "osc2");
    auto &b = r.app->project().browser();
    r.click(world(b, b.rowRect(0)));
    r.settle();
    int kick = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).label == "808 kick.wav") kick = i;
    assert(kick > 0);
    const artboard::Rect from = world(b, b.rowRect(kick));
    const double tx = o2.x - 200.0, ty = cy(o2);
    r.drag(cx(from), cy(from), tx, ty, 4, false);
    assert(wl.tableAt(artboard::Point{tx, ty}) == "dv_1 osc2" && wl.samplerAt(artboard::Point{tx, ty}).empty());
    r.frame();
    assert(panel.dropAmount() > 0.0 && panel.dropAmount() < 1.0);
    r.settle();
    assert(panel.dropAmount() == 1.0);
    r.app->pointer(2, tx, ty, 0, r.now);
    r.settle();
    assert(sentLine(r, "device table dv_1 osc2 --src \"/music/Samples/808 kick.wav\""));
    assert(panel.dropAmount() == 0.0 && r.svc->model().clips.size() == 1);   // it made a table; it placed no clip
    const arstro::solaris::DeviceModel *dv = nullptr;
    for (const auto &st : r.svc->model().strips)
        for (const auto &d : st.devices)
            if (d.id == "dv_1") dv = &d;
    assert(dv && dv->tables.size() == 2 && dv->tables[1].name == "osc2" && dv->tables[1].frames > 0 && dv->tables[1].label == "808 kick");
    assert(panel.readout("osc2.wave") == "user");
    r.cmd("set dv_1.osc2.level=0.6 dv_1.osc2.position=0.5");
    r.settle();
    r.write(r.dir + "/pulsar-tables.png");
    pass("A sound dropped on an oscillator (R-UI-35, on the lab face): the window lights, the drop is ONE `device table dv_1 osc2 --src …` — the table the song's, the oscillator playing it");
}

static void test_pulsars_face_is_the_lab()
{
    // R-UI-36: Pulsar in Solaris is the lab face — one page; a control turned is one line; a source dropped on a control,
    // the right-click and the equation write the same route; macros are added; the rack is reordered; the tutorial fades
    sltest::Rig r("ui-lab", 1440, 900);
    // its presets: four shipped ones in two folders
    std::filesystem::remove_all(r.dir + "/presets");
    std::filesystem::create_directories(r.dir + "/presets/factory/pulsar");
    for (const auto &pr : {std::pair<const char *, const char *>{"Deep Sub", "Bass"}, {"Acid Line", "Bass"}, {"Wobble", "Bass"}, {"Glass", "Lead"}})
        std::ofstream(r.dir + "/presets/factory/pulsar/" + pr.first + ".slpreset") << "arstro-preset = 1\ntype = pulsar\ncategory = " << pr.second << "\nfilter.cutoff = 1800.0\n";
    r.cmd("project new " + r.song("Lab") + ".slp --bpm 140");
    r.cmd("preset list"); // the folders read afresh
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                // ch_2, dv_1
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openDevice("dv_1");
    r.settle();
    auto &panel = *wl.devicePanel("dv_1");
    auto *f = panel.lab();
    using Lab = arstro::solaris_ui::PulsarLab;
    assert(f && !panel.face() && f->width.value() == Lab::kW && f->height.value() == Lab::kH);
    auto at = [&](const artboard::Rect &rc) { return world(*f, rc); };
    auto sentPrefix = [](const sltest::Rig &rig, const std::string &pre) {
        for (const auto &l : rig.sent)
            if (l.compare(0, pre.size(), pre) == 0) return true;
        return false;
    };
    // a dial dragged up: the control is the pointer's, each step that moved it one `set` line
    const artboard::Rect lvl = at(f->controlRect("osc1.level"));
    assert(lvl.w > 0.0 && f->controlRect("osc1.position").x < f->controlRect("osc1.level").x); // level last
    const double before = f->shownPos("osc1.level");
    r.drag(cx(lvl), lvl.y + 20.0, cx(lvl), lvl.y - 12.0, 4, true);
    assert(sentPrefix(r, "set dv_1.osc1.level=") && f->shownPos("osc1.level") > before && f->selected() == "osc1.level");
    // a value set from a shell eases there — caught mid-way
    r.cmd("set dv_1.filter.res=0.9");
    r.frame();
    r.frame();
    assert(f->shownPos("filter.res") > 0.0 && f->shownPos("filter.res") < 0.9);
    r.settle();
    assert(std::fabs(f->shownPos("filter.res") - 0.9) < 1e-9);
    // the cutoff is a slider on the plot's own axis: pressed in its middle it is the middle of 20 Hz … 20 kHz (632 Hz)
    const artboard::Rect cut = at(f->controlRect("filter.cutoff"));
    r.click(cx(cut), cy(cut));
    r.settle();
    assert(std::fabs(f->shownPos("filter.cutoff") - 0.5) < 0.01 && sentPrefix(r, "set dv_1.filter.cutoff=6"));
    // the filter's type: a key of the row
    r.click(at(f->choiceRect("filter.mode", 2)));
    r.settle();
    assert(sentLine(r, "set dv_1.filter.mode=\"bandpass 12\""));
    // a source dragged onto a control: the ENV 2 tab onto the cutoff — the drop's light eases, ONE line, a route
    const artboard::Rect tab = at(f->sourceRect("env 2"));
    assert(tab.w > 0.0 && f->routeCount("filter.cutoff") == 0);
    r.drag(cx(tab), cy(tab), cx(cut), cy(cut), 5, false);
    assert(f->draggingSource());
    r.app->pointer(2, cx(cut), cy(cut), 0, r.now);
    r.settle();
    assert(sentLine(r, "set dv_1.mod1.source=\"env 2\" dv_1.mod1.dest=filter.cutoff dv_1.mod1.amount=0.4"));
    assert(f->routeCount("filter.cutoff") == 1 && f->equation("filter.cutoff") == "env2*0.40" && f->selected() == "filter.cutoff");
    // the equation: typed, it is the same three parameters — the route it had written over, a second one added
    assert(f->setEquation("filter.cutoff", "env2*0.25 + lfo1*0.1 - macro1"));
    r.settle();
    assert(f->routeCount("filter.cutoff") == 3 && f->equation("filter.cutoff") == "env2*0.25 + lfo1*0.10 - macro1*1.00");
    assert(!f->setEquation("filter.cutoff", "env2 + banana") && !f->equationError().empty() && f->routeCount("filter.cutoff") == 3);
    assert(f->setEquation("osc1.position", "vel*0.5 + pitch*0.2"));
    r.settle();
    assert(f->routeCount("osc1.position") == 2);
    // macros: four to begin with and "+ Add macro" under them, all in view; one more added — one line
    assert(f->macroCount() == 4 && f->addMacroRect().w > 0.0 && f->macroScroll() == 0.0);
    r.click(at(f->addMacroRect()));
    r.settle();
    assert(sentLine(r, "set dv_1.macro.count=5") && f->macroCount() == 5);
    r.cmd("set dv_1.macro.count=8");
    r.settle();
    assert(f->macroCount() == 8);
    {
        // nine rows now (R-UI-36e: eight in view): the wheel brings the last one in — the rows EASE a row on (R-UI-36b), caught mid-way
        const artboard::Rect m1 = at(f->macroBarRect(1));
        r.app->wheel(cx(m1), cy(m1), 1.0, false, false, false);
        r.frame();
        r.frame();
        if (f->macroScroll() == 0.0) { r.app->wheel(cx(m1), cy(m1), -2.0, false, false, false); r.frame(); r.frame(); }
        assert(f->macroScroll() > 0.0 && f->macroScroll() < 1.0);
        r.settle();
        assert(f->macroScroll() == 1.0 && f->addMacroRect().w > 0.0);
    }
    // R-INST-19: a macro's name tapped is typed — ONE `device label` line, the name the song's
    assert(f->macroName(2) == "macro 2" && f->macroNameRect(2).w > 0.0);
    r.click(at(f->macroNameRect(2)));
    r.settle();
    assert(r.app->menu().isRenaming());
    {
        artboard::KeyEvent typed;
        typed.type = artboard::KeyEvent::Type::Text;
        typed.text = "Brightness";
        r.app->key(typed);
        r.key(13);
        r.settle();
    }
    assert(sentLine(r, "device label dv_1 macro.2 \"Brightness\"") && f->macroName(2) == "Brightness");
    // R-UI-36b: a held control is the pointer's at once, and the SONG hears of it a frame at most — many moves between
    // two frames are one line (the newest), and letting go sends where it was let go
    {
        const artboard::Rect bl = at(f->controlRect("osc2.blend"));
        r.app->pointer(0, cx(bl), bl.y + 20.0, 0, r.now);
        r.frame();
        r.frame();
        r.frame();
        const size_t before = r.sent.size();
        for (int k = 1; k <= 12; ++k) r.app->pointer(1, cx(bl), bl.y + 20.0 - 2.0 * k, 0, r.now); // twelve moves, no frame between
        const double shown = f->shownPos("osc2.blend");
        assert(r.sent.size() <= before + 1 && std::fabs(shown - (0.5 + 24.0 / Lab::kTurnPx)) < 1e-9); // the dial is at the pointer NOW
        r.app->pointer(2, cx(bl), bl.y - 4.0, 0, r.now);
        r.settle();
        assert(r.sent.size() <= before + 2 && r.sent.back().rfind("set dv_1.osc2.blend=0.65", 0) == 0);
    }
    // the rack: empty; two effects put in from a shell are listed in the signal's order; the switch is one line
    assert(f->rack().empty() && f->addEffectRect().w > 0.0);
    r.cmd("set dv_1.reverb.rack=on dv_1.reverb.on=on dv_1.dist.rack=on dv_1.dist.on=on");
    r.settle();
    assert(f->rack() == (std::vector<std::string>{"dist", "reverb"}) && f->effectShown() == "dist");
    r.click(at(f->rackSwitchRect("reverb")));
    r.settle();
    assert(sentLine(r, "set dv_1.reverb.on=off dv_1.reverb.rack=on") && f->rack().size() == 2); // off, still in the rack
    // … dragged above the distortion, the reverb is first: the places written, one line
    const artboard::Rect rv = at(f->rackRowRect("reverb")), ds = at(f->rackRowRect("dist"));
    r.drag(rv.x + 60.0, cy(rv), ds.x + 60.0, cy(ds), 4, false);
    r.app->pointer(2, ds.x + 60.0, cy(ds), 0, r.now);
    r.settle();
    assert(f->rack() == (std::vector<std::string>{"reverb", "dist"}));
    r.click(at(f->rackRemoveRect("dist")));
    r.settle();
    assert(sentLine(r, "set dv_1.dist.on=off dv_1.dist.rack=off") && f->rack() == (std::vector<std::string>{"reverb"}));
    // the LFO: its sync is a slider — at its far end the shortest division; its screen pressed makes it a drawn curve
    // (R-UI-36e: 04 has ONE screen — an LFO's tab clicked shows that LFO in it, an envelope's the envelope and its four dials)
    assert(f->controlRect("env1.attack").w > 0.0 && f->controlRect("lfo1.rate").w <= 0.0);
    r.click(at(f->lfoTabRect(0)));
    r.settle();
    assert(f->controlRect("env1.attack").w <= 0.0 && f->controlRect("lfo1.rate").w > 0.0);
    const artboard::Rect sy = at(f->syncRect());
    r.click(sy.right() - 1.0, cy(sy));
    r.settle();
    assert(sentPrefix(r, "set dv_1.lfo1.sync=") && f->controlRect("lfo1.rate").w <= 0.0); // synced: no rate in Hz
    const artboard::Rect ls = at(f->lfoScreenRect());
    r.app->pointer(0, cx(ls), cy(ls), 0, r.now);
    r.frame();
    r.app->pointer(2, cx(ls), cy(ls), 0, r.now);
    r.settle();
    assert(sentPrefix(r, "set dv_1.lfo1.shape=custom dv_1.lfo1.points=4"));
    r.cmd("set dv_1.osc1.wave=harmonics dv_1.osc2.level=0.5 dv_1.osc2.wave=fold dv_1.delay.rack=on dv_1.delay.on=on dv_1.chorus.rack=on dv_1.chorus.on=on");
    r.settle();
    r.write(r.dir + "/pulsar-lab.png");
    // the tutorial: its key fades it in over the page — caught mid-way — and out
    r.click(at(f->helpRect()));
    r.frame();
    r.frame();
    assert(f->helpAmount() > 0.0 && f->helpAmount() < 1.0);
    r.settle();
    assert(f->helpAmount() == 1.0);
    r.write(r.dir + "/pulsar-lab-help.png");
    r.click(at(f->helpRect()));
    r.settle();
    assert(f->helpAmount() == 0.0);
    r.click(at(f->voiceRect()));
    r.settle();
    assert(f->voiceAmount() == 1.0 && f->controlRect("voice.glide").w > 0.0 && f->controlRect("osc1.level").w > 0.0); // the page stays under the sheet
    r.write(r.dir + "/pulsar-lab-voice.png");
    r.click(at(f->voiceRect()));
    r.settle();
    // R-UI-36a: presets — the name opens a browser of FOLDERS (the default's first) and the presets of the one chosen;
    // it fades — caught mid-way; a row is ONE `preset load`; a step is the next of THAT folder, in the listed order
    assert(f->voiceAmount() == 0.0 && !f->browserOpen() && f->presetStepRect(1).w > 0.0 && f->saveRect(0).w > 0.0 && f->saveRect(1).w > 0.0);
    r.click(at(f->presetNameRect()));
    r.frame();
    r.frame();
    assert(f->browserOpen() && f->browserAmount() > 0.0 && f->browserAmount() < 1.0);
    r.settle();
    assert(f->browserAmount() == 1.0 && f->folderCount() >= 2 && f->folderName(0) == "Init");
    int folder = -1;
    for (int k = 1; k < f->folderCount(); ++k)
        if (folder < 0 && f->folderPresets(k).size() >= 2) folder = k;
    assert(folder > 0);
    const std::vector<std::string> in = f->folderPresets(folder);
    assert(std::is_sorted(in.begin(), in.end()));                     // by name: the order a step walks
    r.click(at(f->folderRect(folder)));
    r.settle();
    assert(f->folder() == folder && f->presetRowRect(in[0]).w > 0.0);
    // the page stays under the browser — its controls drawn where they were — and nothing under it answers
    assert(f->controlRect("osc1.level").w > 0.0 && f->selected() != "sub.noise");
    {
        const artboard::Rect under = at(f->controlRect("sub.noise")); // (beside the browser, on the page)
        assert(under.w > 0.0);
    }
    r.click(at(f->presetRowRect(in[0])));
    r.settle();
    assert(sentLine(r, "preset load dv_1 \"" + in[0] + "\"") && f->presetName() == in[0] && !f->browserOpen() && f->browserAmount() == 0.0);
    r.click(at(f->presetStepRect(1)));
    r.settle();
    assert(sentLine(r, "preset load dv_1 \"" + in[1] + "\"") && f->presetName() == in[1]);
    r.click(at(f->presetStepRect(-1)));
    r.settle();
    assert(f->presetName() == in[0]);
    const size_t loads = r.sent.size();
    r.click(at(f->presetStepRect(-1)));                               // the folder's first: a step back goes nowhere
    r.settle();
    assert(f->presetName() == in[0] && r.sent.size() == loads);
    // Save on a shipped preset never writes over it: it asks for a name (Save As); the default's and a shipped
    // preset's names are refused, saying so; the user's own is saved, and Save then writes over THAT — one line each
    r.click(at(f->saveRect(0)));
    r.settle();
    assert(r.app->menu().isRenaming() && r.sent.size() == loads);
    r.key(27);
    r.settle();
    assert(!f->saveAs("Init") && !f->presetError().empty() && !f->saveAs(in[1]) && r.sent.size() == loads);
    assert(f->saveAs("Lab Test Sound"));
    r.settle();
    assert(sentLine(r, "preset save dv_1 \"Lab Test Sound\"") && f->presetName() == "Lab Test Sound" && f->presetError().empty());
    r.click(at(f->saveRect(0)));
    r.settle();
    assert(sentLine(r, "preset save dv_1 \"Lab Test Sound\" --replace"));
    r.write(r.dir + "/pulsar-lab-saved.png");
    r.click(at(f->presetNameRect()));
    r.settle();
    r.write(r.dir + "/pulsar-lab-browser.png");
    r.click(at(f->presetNameRect()));
    r.settle();
    // R-UI-36a: a window smaller than the face hides nothing — the face is scaled down to the room there is
    {
        auto &w = *wl.window("dev:dv_1");
        assert(f->scaleX.value() == 1.0);
        r.resize(1000, 620);
        r.settle();
        wl.close("dev:dv_1");
        r.settle();
        wl.openDevice("dv_1");
        r.settle();
        auto *g2 = wl.devicePanel("dv_1")->lab();
        auto &w2 = *wl.window("dev:dv_1");
        (void)w;
        const double sc = g2->scaleX.value();
        // (the rig's `world` only moves a rect: a scaled face is mapped by both its corners)
        auto scaled = [&](const artboard::Rect &rc) {
            const artboard::Point a = g2->worldTransform().apply(artboard::Point{rc.x, rc.y}), b = g2->worldTransform().apply(artboard::Point{rc.right(), rc.bottom()});
            return artboard::Rect{a.x, a.y, b.x - a.x, b.y - a.y};
        };
        const artboard::Rect all = scaled(artboard::Rect{0.0, 0.0, Lab::kW, Lab::kH});
        std::printf("    in a 1000 x 620 window: the face at %.3f, %.0f x %.0f at (%.0f, %.0f)\n", sc, all.w, all.h, all.x, all.y);
        assert(sc < 1.0 && sc > 0.5 && g2->scaleY.value() == sc);
        assert(all.x >= -0.5 && all.y >= -0.5 && all.right() <= 1000.5 && all.bottom() <= 620.5); // all of it inside the app's window
        const artboard::Rect win = world(w2, artboard::Rect{0.0, 0.0, w2.width.value(), w2.height.value()});
        assert(all.x >= win.x - 0.5 && all.right() <= win.right() + 0.5 && all.bottom() <= win.bottom() + 0.5);
        // … and a control is still where the pointer finds it
        const artboard::Rect res = scaled(g2->controlRect("filter.res"));
        r.click(cx(res), res.y + res.h * 0.3);
        r.settle();
        assert(g2->selected() == "filter.res");
        r.write(r.dir + "/pulsar-lab-small.png");
    }
    pass("Pulsar's face is the lab (R-UI-36): one page; a dial dragged is its lines and a shell's value eases in; the cutoff a slider on the plot's axis; a source dropped on a control, and the equation typed, write the same routes; a macro added; the rack listed, switched, reordered and emptied; the LFO's sync a slider and its curve drawn; the tutorial and the voice sheet fade; presets in folders, stepped within a folder in its order, Save never over the default or a shipped one; a small window scales the face, hiding nothing (R-UI-36a)");
}

static void test_a_sample_is_heard_from_the_browser()
{
    sltest::Rig r("ui-audition", 1280, 800);
    r.cmd("folder add /music/Samples");
    r.cmd("project new " + r.song("Audition") + ".slp --bpm 120");
    r.settle();
    auto &b = r.app->project().browser();
    r.click(world(b, b.rowRect(0)));
    r.settle();
    int kick = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).label == "808 kick.wav") kick = i;
    assert(kick > 0);
    const std::string file = "/music/Samples/808 kick.wav";
    // a click: heard now (ONE line, not an edit); the row's fill eases in
    r.click(world(b, b.rowRect(kick)));
    r.frame();
    r.frame();
    assert(sentLine(r, "audition \"" + file + "\"") && r.svc->model().audition.playing);
    assert(b.auditionAmount(file) > 0.0 && b.auditionAmount(file) < 1.0);
    assert(!r.svc->model().dirty);
    r.pump(600.0);                                                    // past the double-click time: a double-click PLACES it
    assert(b.auditionAmount(file) == 1.0);
    // a click on the one being heard stops it; the fill fades out
    r.click(world(b, b.rowRect(kick)));
    r.frame();
    r.frame();
    assert(sentLine(r, "audition stop") && !r.svc->model().audition.playing);
    assert(b.auditionAmount(file) > 0.0 && b.auditionAmount(file) < 1.0);
    r.settle();
    assert(b.auditionAmount(file) == 0.0);
    pass("Audition: a click on a sample hears it now (one line, not an edit), its row filling as it plays, eased in; a second click stops it, eased out (R-EDM-9)");
}

namespace
{
    int menuItem(sltest::Rig &r, const std::string &label)
    {
        auto &menu = r.app->menu();
        for (int i = 0; i < menu.itemCount(); ++i)
            if (menu.item(i).label == label) return i;
        return -1;
    }
    /** Open the right-click menu at `at` and click `label` in it. */
    void menuPick(sltest::Rig &r, const artboard::Rect &at, const std::string &label)
    {
        r.click(at, 2);
        r.settle();
        const int i = menuItem(r, label);
        if (i < 0) std::printf("    no `%s` in the menu\n", label.c_str());
        assert(r.app->menu().isOpen() && i >= 0);
        r.click(r.app->menu().itemRect(i));
    }
    double liveOf(const sltest::Rig &r, const std::string &address)
    {
        for (const auto &b : r.svc->model().bindings)
            if (b.address == address) return b.live;
        assert(false);
        return 0.0;
    }
}

static void test_the_mixers_numbers_bind_from_the_dock()
{
    // R-MIX-16: a fader, a pan, a send's level, the master — the device parameter's menu; a bound control says
    // what drives it and is DRAWN at the model's live value: eased onto a new driver, following the engine while playing
    sltest::Rig r("ui-mixbind", 1280, 800);
    r.cmd("project new " + r.song("Bind") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 16");     // ch_2
    r.cmd("clip add --instrument pulsar --at 0 --length 16");     // ch_3
    r.cmd("strip add --kind bus --name Verb");                   // ch_4
    r.cmd("send add ch_3 --to ch_4 --gain -8");                  // sd_1
    r.settle();
    using arstro::solaris_ui::MixerDock;
    auto &d = r.app->project().dock();
    auto &menu = r.app->menu();
    // a fader's menu is the parameter menu: Create Automation is ONE line, and the fader then says what drives it
    r.click(world(d, d.faderRect("ch_2")), 2);
    r.settle();
    assert(menu.isOpen() && menu.item(0).label == "Create Automation");
    for (const char *l : {"Formula\xE2\x80\xA6", "Reset to Default", "Copy Address", "Copy Value", "Copy as Formula"}) assert(menuItem(r, l) >= 0);
    assert(menuItem(r, "Clear Binding") < 0 && menuItem(r, "Rename\xE2\x80\xA6") < 0);    // not the strip's menu
    r.click(menu.itemRect(0));
    r.frame();
    r.frame();
    assert(sentLine(r, "auto create ch_2.gain"));
    const double tagMid = d.tagAmount("ch_2.gain");
    assert(tagMid > 0.0 && tagMid < 1.0);                                                  // the tag fades in
    r.settle();
    assert(d.tagText("ch_2.gain") == "auto au_1" && d.tagAmount("ch_2.gain") == 1.0);
    // Copy Address: the host's clipboard, and the app says so
    menuPick(r, world(d, d.faderRect("ch_2")), "Copy Address");
    r.settle();
    assert(!r.copied.empty() && r.copied.back() == "ch_2.gain");
    assert(r.app->toastText() == "Copied ch_2.gain" && !r.app->toastIsRefusal() && r.app->toastAmount() > 0.0);
    // Formula… on a pan: cosmo's field; what is typed is one quoted `set`, and the knob EASES to what it evaluates to
    menuPick(r, world(d, d.panRect("ch_3")), "Formula\xE2\x80\xA6");
    r.settle();
    assert(menu.isRenaming());
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "=0.25 - 0.75";
    r.app->key(typed);
    r.key(13);
    r.frame();
    r.frame();
    assert(sentLine(r, "set ch_3.pan=\"=0.25 - 0.75\"") && liveOf(r, "ch_3.pan") == -0.5);
    const double panMid = d.panLive("ch_3");
    assert(panMid < -0.01 && panMid > -0.49);                                              // a new driver: eased onto
    r.settle();
    assert(std::fabs(d.panLive("ch_3") + 0.5) < 1e-9 && d.tagAmount("ch_3.pan") == 1.0 && r.svc->model().strips.size() > 0);
    // a send's level: its menu too — Copy Value is what it shows, Copy as Formula what a formula reads it by
    menuPick(r, world(d, d.sendRect("ch_3", 0)), "Copy Value");
    r.settle();
    assert(r.copied.back() == "-8.0 dB");
    menuPick(r, world(d, d.sendRect("ch_3", 0)), "Copy as Formula");
    r.settle();
    assert(r.copied.back() == "=sd_1.gain");
    menuPick(r, world(d, d.sendRect("ch_3", 0)), "Formula\xE2\x80\xA6");
    r.settle();
    typed.text = "=au_1-4";
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(sentLine(r, "set sd_1.gain==au_1-4") && d.tagAmount("sd_1.gain") == 1.0 && d.shownValue("sd_1.gain") == -4.0);
    // the master fader
    menuPick(r, world(d, d.faderRect("master")), "Copy Address");
    r.settle();
    assert(r.copied.back() == "project.masterGain");
    // Clear Binding: its own value again, the tag fading out
    menuPick(r, world(d, d.panRect("ch_3")), "Clear Binding");
    r.frame();
    r.frame();
    assert(sentLine(r, "bind clear ch_3.pan") && d.tagAmount("ch_3.pan") > 0.0 && d.tagAmount("ch_3.pan") < 1.0);
    r.settle();
    assert(d.tagAmount("ch_3.pan") == 0.0 && d.tagText("ch_3.pan").empty());
    // playing: the bound fader FOLLOWS the engine's value, continuously (the playhead's idiom), and moves with it
    r.cmd("auto point move au_1 --at 16 --value -32");                                      // ch_2.gain ramps −2 dB a beat
    r.settle();
    assert(std::fabs(d.faderLive("ch_2") - MixerDock::faderPos(0.0)) < 1e-9);
    r.cmd("transport play");
    r.pump(300.0);                                                                           // past the catch-up
    const double before = d.faderLive("ch_2");
    int followed = 0;
    for (int k = 0; k < 12; ++k)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        r.frame();
        const double want = MixerDock::faderPos(liveOf(r, "ch_2.gain"));
        if (std::fabs(d.faderLive("ch_2") - want) > 1e-9) std::printf("    frame %d: fader %.6f, live %.6f\n", k, d.faderLive("ch_2"), want);
        assert(std::fabs(d.faderLive("ch_2") - want) < 1e-9);
        ++followed;
    }
    assert(followed == 12 && liveOf(r, "ch_2.gain") < -0.1 && d.faderLive("ch_2") < before);
    r.cmd("transport stop");
    r.settle();
    assert(std::fabs(d.faderLive("ch_2") - MixerDock::faderPos(liveOf(r, "ch_2.gain"))) < 1e-9);
    pass("Mixer numbers bind (R-MIX-16): a fader/pan/send/master right-click is the parameter menu — Create Automation, Formula… (one quoted line), Clear Binding, Copy Address/Value/as Formula to the host's clipboard (toasted); the tag fades in and out; a new driver eases; playing, the fader follows the engine's live value");
}

static void test_ids_shown_and_copied()
{
    // R-UI-11: View › Show IDs is a machine setting the ids FADE in by; Copy items on parameter rows, clips, automations
    sltest::Rig r("ui-ids", 1280, 800);
    r.cmd("project new " + r.song("Ids") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");      // ch_2, dv_1, ac_1, pt_1
    r.cmd("set dv_1.filter.cutoff=900");
    r.settle();
    auto &ps = r.app->project();
    auto &ms = ps.bar().menus();
    // View › Show IDs → `settings set showIds=on`; every id fades in together, eased (caught mid-tween)
    assert(ps.idsAmount() == 0.0);
    r.click(world(ms, ms.titleRect(3)));
    r.settle();
    int show = -1;
    for (int i = 0; i < (int)ms.menu(3).items.size(); ++i)
        if (ms.menu(3).items[(size_t)i].label == "Show IDs") show = i;
    assert(show >= 0);
    r.click(world(ms, ms.itemRect(3, show)));
    r.frame();
    r.frame();
    assert(sentLine(r, "settings set showIds=on") && r.svc->model().settings.showIds);
    const double mid = ps.idsAmount();
    assert(mid > 0.0 && mid < 1.0);
    r.settle();
    assert(ps.idsAmount() == 1.0 && ms.menu(3).items[(size_t)show].label == "Hide IDs");
    // an agent turns it off: they fade out the same way
    r.cmd("settings set showIds=off");
    r.frame();
    r.frame();
    assert(ps.idsAmount() > 0.0 && ps.idsAmount() < 1.0);
    r.settle();
    assert(ps.idsAmount() == 0.0);
    // a device parameter row: Copy Address / Value / as Formula
    auto &wl = ps.windows();
    wl.openDevice("dv_1");
    r.settle();
    auto &p = *wl.devicePanel("dv_1");
    int cut = -1;
    for (int i = 0; i < p.rowCount(); ++i)
        if (p.rowParam(i) == "filter.cutoff") cut = i;
    p.reveal("filter.cutoff");
    r.settle();
    const artboard::Rect row = world(p, p.rowRect(cut));
    menuPick(r, artboard::Rect{row.x + 10.0, row.y, 20.0, row.h}, "Copy Address");
    r.settle();
    assert(r.copied.back() == "dv_1.filter.cutoff" && r.app->toastText() == "Copied dv_1.filter.cutoff");
    menuPick(r, artboard::Rect{row.x + 10.0, row.y, 20.0, row.h}, "Copy Value");
    r.settle();
    assert(r.copied.back() == "900 Hz");
    menuPick(r, artboard::Rect{row.x + 10.0, row.y, 20.0, row.h}, "Copy as Formula");
    r.settle();
    assert(r.copied.back() == "=dv_1.filter.cutoff");
    // a choice row: no formula reads it, so no Copy as Formula; its value is its name
    int wave = -1;
    for (int i = 0; i < p.rowCount(); ++i)
        if (p.rowParam(i) == "osc1.wave") wave = i;
    p.reveal("osc1.wave");
    r.settle();
    const artboard::Rect wr = world(p, p.rowRect(wave));
    r.click(artboard::Rect{wr.x + 10.0, wr.y, 20.0, wr.h}, 2);
    r.settle();
    assert(menuItem(r, "Copy Value") >= 0 && menuItem(r, "Copy as Formula") < 0 && menuItem(r, "Create Automation") < 0);
    r.click(r.app->menu().itemRect(menuItem(r, "Copy Value")));
    r.settle();
    std::string waveText;
    for (const auto &st : r.svc->model().strips)
        for (const auto &dv : st.devices)
            for (const auto &pm : dv.params)
                if (dv.id == "dv_1" && pm.name == "osc1.wave") waveText = pm.text;
    assert(!waveText.empty() && r.copied.back() == waveText);
    wl.close("dev:dv_1");
    r.settle();
    // a clip: Copy ID
    auto &tl = ps.timeline();
    menuPick(r, world(tl, tl.clipRect("ac_1")), "Copy ID");
    r.settle();
    assert(r.copied.back() == "ac_1");
    // an automation's track (R-AUTO-14): its header's Copy ID, Copy as Formula
    r.cmd("auto create dv_1.filter.cutoff");
    r.settle();
    const artboard::Rect ar = world(tl, tl.rowRect(autoTrackRow(r, "au_1")));
    menuPick(r, artboard::Rect{ar.x + 20.0, ar.y + ar.h * 0.5 - 2.0, 4.0, 4.0}, "Copy as Formula");
    r.settle();
    assert(r.copied.back() == "=au_1");
    menuPick(r, artboard::Rect{ar.x + 20.0, ar.y + ar.h * 0.5 - 2.0, 4.0, 4.0}, "Copy ID");
    r.settle();
    assert(r.copied.back() == "au_1");
    pass("IDs (R-UI-11): View › Show IDs is `settings set showIds=…` and the ids fade in and out together (caught mid-tween); a parameter row copies its address, value and formula; a choice no formula; a clip and an automation their ids — to the host's clipboard");
}

static void test_ruler_seek_keys_and_selection()
{
    sltest::Rig r("ui-ruler", 1280, 800);
    r.cmd("project new " + r.song("Ruler") + ".slp --bpm 120");
    r.cmd("strip add --kind instrument --instrument pulsar");
    r.cmd("clip add --strip ch_2 --length 4");
    r.settle();
    auto &tl = r.app->project().timeline();
    r.click(world(tl, artboard::Rect{tl.beatToX(8.0), 4.0, 1.0, 10.0}));
    r.frame();
    r.frame();
    assert(sentLine(r, "transport seek 8"));
    assert(tl.playheadBeat() > 0.0 && tl.playheadBeat() < 8.0);        // a seek EASES the playhead
    r.settle();
    assert(tl.playheadBeat() == 8.0);
    r.click(world(tl, tl.clipRect("ac_1")));
    r.frame();
    assert(tl.selectedClip() == "ac_1");
    r.key('D', true);                                                   // Ctrl+D: a linked copy after it
    assert(sentLine(r, "clip duplicate ac_1") && r.svc->model().clips.size() == 2 && r.svc->model().clips[1].linked == 2);
    r.frame();                                                          // the model it brought: the copy selected (R-CLIP-11)
    assert(tl.selectedClip() == "ac_2");
    r.key(46);                                                          // Delete: the copy
    assert(sentLine(r, "clip delete ac_2") && r.svc->model().clips.size() == 1);
    r.settle();
    assert(tl.selectedClip().empty());                                  // the selection went with the clip
    pass("Ruler click seeks (the playhead eases); a clip selects; Ctrl+D duplicates linked, Delete removes it");
}

static void test_the_grid_follows_the_zoom()
{
    sltest::Rig r("ui-grid", 1280, 800);
    r.cmd("project new " + r.song("Grid") + ".slp --bpm 120");
    r.cmd("lane add Beats");
    r.cmd("clip add --instrument pulsar --at 2 --length 4 --lane ln_1");   // ac_1
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
    const double ry = cy(world(tl, tl.rulerRect()));
    auto rulerClick = [&](double beat) {
        r.click(tw.x + tl.beatToX(beat), ry);
        r.settle();
    };
    auto zoom = [&](int notches) { // Ctrl+wheel about beat 2 — the clip's start stays where it is
        for (int i = 0; i < std::abs(notches); ++i) r.app->wheel(tw.x + tl.beatToX(2.0), ry + 60.0, notches > 0 ? 1.0 : -1.0, true);
    };
    // the default zoom (28 px a beat): bars, beats and halves drawn, quarters barely; the step is the half you see
    assert(tl.pxPerBeat() == Timeline::kZoomPpb);
    assert(tl.gridAlpha(0) == 1.0 && tl.gridAlpha(1) == 1.0 && tl.gridAlpha(2) > 0.5 && tl.gridAlpha(3) < 0.1 && tl.gridAlpha(4) == 0.0);
    assert(tl.snapStep() == 0.5 && tl.snapLabel() == "1/8");
    rulerClick(3.3);
    assert(sentLine(r, "transport seek 3.5") && r.svc->model().transport.position == 3.5); // not 3.25: a quarter you cannot see

    // Ctrl+wheel EASES the zoom, and a level FADES with it — caught mid-fade, between its two ends (§1)
    const double q0 = tl.gridAlpha(3);
    zoom(2);                                                            // 43.75 px a beat, eased
    r.frame();
    r.frame();
    r.frame();
    const double qMid = tl.gridAlpha(3), ppbMid = tl.pxPerBeat();
    r.settle();
    const double q1 = tl.gridAlpha(3);
    assert(ppbMid > Timeline::kZoomPpb && ppbMid < tl.pxPerBeat());
    assert(q0 < qMid - 0.02 && qMid < q1 - 0.05);                      // neither popped at the end nor stuck at the start

    // four notches more (107 px a beat): the step is 1/8 of a beat, its name cross-fading on the ruler as it changes
    zoom(4);
    bool nameMid = false;
    for (int i = 0; i < 40; ++i)
    {
        r.frame();
        nameMid |= tl.snapLabelAmount() > 0.0 && tl.snapLabelAmount() < 1.0;
    }
    assert(nameMid && tl.snapLabelAmount() == 1.0);
    assert(tl.snapStep() == 0.125 && tl.snapLabel() == "1/32" && tl.gridAlpha(4) > 0.5 && tl.gridAlpha(5) < 0.5); // the step: drawn more than half
    rulerClick(5.17);
    assert(sentLine(r, "transport seek 5.125"));                      // a fixed quarter would say 5.25
    // a clip dragged lands on the same step, following the pointer exactly (on the grid) while held
    const artboard::Rect c0 = world(tl, tl.clipRect("ac_1"));
    const double dx = 1.1 * tl.pxPerBeat();
    r.drag(c0.x + 10.0, cy(c0), c0.x + 10.0 + dx, cy(c0), 8, false);
    assert(std::fabs(world(tl, tl.clipRect("ac_1")).x - (tw.x + tl.beatToX(3.125))) < 0.5);
    r.app->pointer(2, c0.x + 10.0 + dx, cy(c0), 0, r.now);
    r.settle();
    assert(sentLine(r, "clip move ac_1 --at 3.125") && r.svc->model().clips[0].at == 3.125);
    // the browser's drop too: the hint and the line on the same step
    auto &b = r.app->project().browser();
    r.click(world(b, b.tabRect(1)));
    r.settle();
    int drums = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).value == "drumfactory") drums = i;
    const artboard::Rect from = world(b, b.rowRect(drums));
    r.drag(cx(from), cy(from), tw.x + tl.beatToX(4.1), cy(world(tl, tl.rowRect(0))));
    r.settle();
    assert(sentLine(r, "clip add --instrument drumfactory --at 4.125 --length 4 --lane ln_1"));

    // the deepest zoom (14 notches; one more changes nothing): NOTHING snaps — the exact tick under the pointer
    zoom(9);
    r.settle();
    assert(tl.atDeepestZoom() && tl.snapStep() == 0.0 && tl.snapLabel() == "Off" && tl.gridAlpha(6) == 1.0);
    rulerClick(2.0 + 7.0 / 960.0);                                     // seven ticks past beat 2: on no grid line
    assert(sentLine(r, "transport seek 2.007") && r.svc->model().transport.position == 1927.0 / 960.0);

    // far out (8 notches past the default — the wheel's old floor; R-UI-33 lifted it): bars only, a click to the nearest bar
    zoom(-22);
    r.settle();
    assert(std::fabs(tl.pxPerBeat() - Timeline::kZoomPpb * std::pow(1.25, -8)) < 1e-9);
    assert(tl.gridAlpha(0) == 1.0 && tl.gridAlpha(1) == 0.0 && tl.snapStep() == 4.0 && tl.snapLabel() == "Bar");
    rulerClick(9.9);
    assert(sentLine(r, "transport seek 8") && r.svc->model().transport.position == 8.0);
    pass("The grid follows the zoom: levels fade in as they get room (caught mid-fade in an eased zoom); a ruler click, a clip drag and a drop "
         "land on the finest level you see — a bar far out, the tick at the deepest zoom (R-UI-10, R-TIME-5)");
}

/** What the rename field shows, read off the frame's own pixels: where the dark letters end, where the accent caret
 *  stands and how tall it is, and where the selection's wash ends (-1 = none seen). */
struct FieldPixels { int inkL = -1, inkR = -1, inkT = -1, inkB = -1, caretL = -1, caretR = -1, caretT = -1, caretB = -1, washR = -1; };
static FieldPixels fieldPixels(sltest::Rig &r)
{
    const artboard::Rect f = world(r.app->menu(), r.app->menu().renameFieldRect());
    FieldPixels p;
    for (int y = (int)f.y + 1; y < (int)f.bottom() - 1; ++y)
        for (int x = (int)f.x + 2; x < (int)f.right() - 1; ++x)
        {
            const uint32_t c = r.pixel(x, y);
            const int red = (c >> 16) & 255, green = (c >> 8) & 255, blue = c & 255;
            if (red > 150 && red - blue > 130) // the caret at its brightest
            {
                if (p.caretL < 0 || x < p.caretL) p.caretL = x;
                p.caretR = std::max(p.caretR, x);
                if (p.caretT < 0) p.caretT = y;
                p.caretB = y;
            }
            else if (red < 120 && green < 120 && blue < 120)
            {
                if (p.inkL < 0 || x < p.inkL) p.inkL = x;
                p.inkR = std::max(p.inkR, x);
                if (p.inkT < 0) p.inkT = y;
                p.inkB = y;
            }
            else if (red > 200 && red - blue > 25 && red - blue < 100) p.washR = std::max(p.washR, x);
        }
    return p;
}

static void test_the_caret_stands_where_the_text_ends()
{
    // D-34 (the user, 2026-12-30: "the cursor and the the text don't line up") — measured on the frame, not on the
    // widget's word for it. Every value typed in Solaris is typed in this field.
    sltest::Rig r("caret", 1440, 900);
    r.cmd("project new " + r.song("caret"));
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    auto &menu = r.app->menu();
    std::string committed;
    auto type = [&](const std::string &s) {
        artboard::KeyEvent e;
        e.type = artboard::KeyEvent::Type::Text;
        e.text = s;
        r.app->key(e);
    };
    auto bright = [&]() { // the caret breathes: the frame where it is brightest
        FieldPixels best;
        for (int k = 0; k < 80; ++k)
        {
            r.frame();
            const FieldPixels p = fieldPixels(r);
            if (p.caretL >= 0) { best = p; break; }
        }
        return best;
    };
    struct Case { const char *name, *text; };
    const Case cases[] = {{"narrow", "illicit little filli"}, {"plain", "Lead Vocal Double"}, {"wide", "WWWWMMMM"},
                          {"vietnamese", "\xC4\x90i\xE1\xBB\x87p kh\xC3\xBA" "c \xE1\xBA\xA5m \xC3\xA1p"},
                          {"formula", "lerp(-24, 6, kn_1.value)"},
                          {"long", "A name far too long for the field it is typed in, whose end must stay in sight"}};
    for (const auto &c : cases)
    {
        menu.onRename = [&](const std::string &s) { committed = s; };
        menu.openRename(c.text, 400, 300);
        r.settle();
        // all of it selected: the wash ends where the letters do
        FieldPixels p = fieldPixels(r);
        r.write(r.dir + "/" + c.name + "-selected.png");
        std::printf("    %s: selected ink %d..%d wash %d", c.name, p.inkL, p.inkR, p.washR);
        assert(p.inkR > 0 && p.washR >= p.inkR && p.washR - p.inkR <= 5);
        type(c.text); // replaces the selection
        p = bright();
        r.write(r.dir + "/" + c.name + ".png");
        std::printf("; typed ink %d..%d (y %d..%d) caret %d (y %d..%d)\n", p.inkL, p.inkR, p.inkT, p.inkB, p.caretL, p.caretT, p.caretB);
        assert(p.caretL > p.inkR && p.caretL - p.inkR <= 4);       // right after the last letter, never on it
        assert(p.caretR - p.caretL <= 2);                          // one bar
        assert(p.caretT <= p.inkT && p.caretB >= p.inkB);          // as tall as the letters …
        assert(p.caretB - p.caretT <= 18);                         // … and not a post through the field
        // Backspace takes a whole letter, whatever it takes to write it
        r.key(8);
        r.key(13);
        std::string want = c.text;
        while ((want.back() & 0xC0) == 0x80) want.pop_back();
        want.pop_back();
        assert(committed == want);
        r.settle();
    }
    // a space typed at the end moves the caret: it is a letter too
    menu.openRename("x", 400, 300);
    r.settle();
    type("Lead");
    const int before = bright().caretL;
    type("  ");
    assert(bright().caretL - before >= 4);
    r.key(27);
    r.settle();
    assert(!menu.isOpen());
    pass("the text field's caret stands right after the last letter — narrow, wide, Vietnamese, a formula, a name too long — the selection's wash ends with the letters, and Backspace takes a whole letter (D-34)");
}

static void test_the_caret_is_moved_by_a_click_and_by_the_arrows()
{
    // the user, 2026-12-30: "yes, add click and arrow keys to move the cursor"
    sltest::Rig r("caret-moves", 1440, 900);
    r.cmd("project new " + r.song("caret-moves"));
    r.settle();
    auto &menu = r.app->menu();
    std::string committed;
    menu.onRename = [&](const std::string &s) { committed = s; };
    auto type = [&](const std::string &s) {
        artboard::KeyEvent e;
        e.type = artboard::KeyEvent::Type::Text;
        e.text = s;
        r.app->key(e);
    };
    auto open = [&](const std::string &s) { menu.openRename(s, 400, 300); r.settle(); };
    auto look = [&]() { r.frame(); return fieldPixels(r); }; // the caret shows on the very next frame after a move
    const int kLeft = 37, kRight = 39, kHome = 36, kEnd = 35, kDel = 46;

    // the arrows: out of the selection, then a letter at a time; what is typed goes in there
    open("Lead Vocal");
    r.key(kRight);
    assert(menu.renameCaret() == 10);
    const FieldPixels atEnd = look();
    assert(atEnd.caretL > atEnd.inkR && atEnd.washR < 0); // nothing selected any more
    for (int k = 0; k < 5; ++k) r.key(kLeft);
    assert(menu.renameCaret() == 5);
    const FieldPixels mid = look();
    assert(mid.caretL > mid.inkL && mid.caretL < atEnd.caretL - 15);
    r.write(r.dir + "/middle.png");
    type("Big ");
    r.key(kHome);
    r.key(kLeft); // nowhere further
    assert(menu.renameCaret() == 0 && look().caretL >= 0 && look().caretL <= atEnd.inkL);
    r.key(kDel); // the letter after
    type("l");
    r.key(kEnd);
    r.key(kRight);
    type("s");
    r.key(8);
    r.key(8); // the letters before
    r.key(13);
    assert(committed == "lead Big Voca");
    r.settle();
    open("Bass"); // Home out of the selection: typing there keeps the name
    r.key(kLeft);
    type("Sub ");
    r.key(13);
    assert(committed == "Sub Bass");
    r.settle();

    // a click: between the two letters it lands between, to the nearer edge — whole Vietnamese letters
    open("\xC4\x90i\xE1\xBB\x87p kh\xC3\xBA" "c"); // Điệp khúc
    const artboard::Rect f = world(menu, menu.renameFieldRect());
    r.click(f.right() - 6, cy(f)); // past the text: its end
    const FieldPixels end = look();
    assert(menu.renameCaret() == 13 && end.caretL > end.inkR);
    r.click(f.x + 2, cy(f));
    assert(menu.renameCaret() == 0);
    int seen = 0, at = 0;
    for (int x = end.inkL; x <= end.inkR + 2; ++x)
    {
        r.now += 400.0; // each its own click, not the second half of a double one
        r.frame();
        r.click(x, cy(f));
        const int c = menu.renameCaret();
        assert(c == 0 || c == 2 || c == 3 || c == 6 || c == 7 || c == 8 || c == 9 || c == 10 || c == 12 || c == 13);
        const FieldPixels p = look();
        assert(p.caretL >= 0 && std::abs(p.caretL - x) <= 6); // the caret is where the press was
        assert(c >= at);
        if (c > at) ++seen;
        at = c;
    }
    assert(seen == 9); // every place between its nine letters was reached
    r.key(kHome);
    r.key(kRight); // over "Đ", two bytes
    r.key(kRight);
    r.key(kDel); // "ệ", three
    r.key(13);
    assert(committed == "\xC4\x90ip kh\xC3\xBA" "c");
    r.settle();

    // a text longer than the field: the caret is always in sight, and the letters stay inside
    const std::string lng = "A name far too long for the field it is typed in, whose end must stay in sight";
    open(lng);
    r.key(kEnd);
    r.key(kHome);
    FieldPixels p = look();
    r.write(r.dir + "/long-home.png");
    assert(p.caretL >= 0 && p.caretL <= p.inkL + 1 && p.inkR < f.right() - 6);
    for (size_t k = 0; k < lng.size(); ++k)
    {
        r.key(kRight);
        p = look();
        assert(menu.renameCaret() == (int)k + 1 && p.caretL >= f.x + 6 && p.caretR < f.right() - 4 && p.inkR < f.right() - 6);
    }
    for (size_t k = 0; k < 60; ++k) r.key(kLeft);
    p = look();
    assert(p.caretL >= f.x + 6);
    r.click(p.caretL + 40, cy(f)); // a click in a scrolled text
    const int c = menu.renameCaret();
    assert(c > (int)lng.size() - 60);
    type("|");
    r.key(13);
    assert(committed == lng.substr(0, (size_t)c) + "|" + lng.substr((size_t)c));
    r.settle();
    pass("the text field's caret goes where the letters are clicked and by the arrows, Home and End; typing, Backspace and Delete work there, a whole Vietnamese letter at a time; a text too long for the field scrolls with it (R-UI-40)");
}

static void test_a_part_of_the_text_is_selected_copied_and_pasted()
{
    // the user, 2026-12-30: "yes, add select part of text and copy paste"
    artboard::Clipboard::reset(); // the in-process one: never the desktop's
    sltest::Rig r("caret-select", 1440, 900);
    r.cmd("project new " + r.song("caret-select"));
    r.settle();
    auto &menu = r.app->menu();
    std::string committed;
    menu.onRename = [&](const std::string &s) { committed = s; };
    const int kLeft = 37, kRight = 39, kHome = 36, kEnd = 35, kA = 65, kC = 67, kV = 86, kX = 88;
    auto open = [&](const std::string &s) { menu.openRename(s, 400, 300); r.settle(); };
    auto type = [&](const std::string &s) {
        artboard::KeyEvent e;
        e.type = artboard::KeyEvent::Type::Text;
        e.text = s;
        r.app->key(e);
    };
    auto commit = [&]() { r.key(13); r.settle(); return committed; };

    // opened: all of it. Shift+arrows: a part of it, washed, no caret; what is typed replaces only that
    open("Lead Vocal Double");
    const artboard::Rect f = world(menu, menu.renameFieldRect());
    assert(menu.renameSelection() == "Lead Vocal Double");
    const FieldPixels all = fieldPixels(r);
    r.key(kHome);
    assert(menu.renameSelection().empty());
    for (int k = 0; k < 5; ++k) r.key(kRight);
    r.frame();
    const int vx = fieldPixels(r).caretL; // where "Vocal" starts
    for (int k = 0; k < 5; ++k) r.key(kRight, false, true);
    assert(menu.renameSelection() == "Vocal" && menu.renameCaret() == 10);
    r.frame();
    const FieldPixels part = fieldPixels(r);
    r.write(r.dir + "/part.png");
    assert(part.caretL < 0 && part.washR > vx + 15 && part.washR < all.washR - 20);
    r.key(kLeft, false, true);
    assert(menu.renameSelection() == "Voca"); // back over it: smaller
    r.key(kRight, false, true);
    r.key(kC, true); // copy leaves it as it was
    assert(menu.renameSelection() == "Vocal" && artboard::Clipboard::read() == "Vocal");
    type("Synth");
    assert(menu.renameSelection().empty() && menu.renameCaret() == 10);
    r.key(kEnd);
    type(" ");
    r.key(kV, true);
    assert(commit() == "Lead Synth Double Vocal");

    // the arrows without Shift leave a selection by its own end; Shift+Home / End reach the ends
    open("abcdef");
    r.key(kHome);
    r.key(kRight);
    r.key(kEnd, false, true);
    assert(menu.renameSelection() == "bcdef");
    r.key(kLeft);
    assert(menu.renameCaret() == 1 && menu.renameSelection().empty());
    r.key(kHome, false, true);
    assert(menu.renameSelection() == "a");
    r.key(kC, true);
    r.key(kRight);
    r.key(kC, true); // nothing selected: the clipboard keeps what it has
    assert(menu.renameCaret() == 1 && artboard::Clipboard::read() == "a");
    // cut, and select all
    r.key(kEnd, false, true);
    r.key(kX, true);
    assert(artboard::Clipboard::read() == "bcdef");
    r.key(kV, true);
    r.key(kV, true);
    assert(commit() == "abcdefbcdef");
    open("gone");
    r.key(kRight);
    r.key(kA, true);
    assert(menu.renameSelection() == "gone");
    r.key(8);
    type("new");
    assert(commit() == "new");

    // the mouse: a drag from "Vocal" to its end, a Shift+click, a double click for a word
    open("Lead Vocal Double");
    r.key(kHome);
    for (int k = 0; k < 10; ++k) r.key(kRight);
    r.frame();
    const int ve = fieldPixels(r).caretL; // where "Vocal" ends
    r.now += 400.0;
    r.drag(vx + 1, cy(f), ve + 1, cy(f));
    assert(menu.isRenaming() && menu.renameSelection() == "Vocal");
    r.now += 400.0;
    r.drag(ve + 1, cy(f), vx + 1, cy(f) + 60.0); // leftward, and off the field below: still that
    assert(menu.isRenaming() && menu.renameSelection() == "Vocal" && menu.renameCaret() == 5);
    r.now += 400.0;
    r.click(f.x + 3, cy(f));
    assert(menu.renameSelection().empty() && menu.renameCaret() == 0);
    r.now += 400.0;
    r.app->pointer(0, vx - 1, cy(f), 0, r.now, false, true);
    r.app->pointer(2, vx - 1, cy(f), 0, r.now + 40.0, false, true);
    assert(menu.renameSelection() == "Lead ");
    r.now += 400.0;
    r.click((vx + ve) / 2, cy(f));
    r.now += 100.0;
    r.click((vx + ve) / 2, cy(f));
    assert(menu.renameSelection() == "Vocal");
    r.key(kX, true);
    assert(commit() == "Lead  Double");

    // whole Vietnamese letters; lines pasted into one line
    open("\xC4\x90i\xE1\xBB\x87p kh\xC3\xBA" "c");
    r.key(kHome);
    r.key(kRight, false, true);
    r.key(kRight, false, true);
    r.key(kRight, false, true);
    assert(menu.renameSelection() == "\xC4\x90i\xE1\xBB\x87");
    artboard::Clipboard::write("one\r\ntwo\tthree\n");
    r.key(kV, true);
    assert(commit() == "one two threep kh\xC3\xBA" "c");

    // a text longer than the field: a drag held past its end scrolls and selects on, to the last letter
    const std::string lng = "A name far too long for the field it is typed in, whose end must stay in sight";
    open(lng);
    r.key(kHome);
    r.frame();
    r.now += 400.0;
    r.drag(f.x + 9, cy(f), f.right() + 30, cy(f), 8, false);
    const size_t some = menu.renameSelection().size();
    assert(some > 5 && some < lng.size());
    r.pump(300.0);
    assert(menu.renameSelection().size() > some && menu.renameSelection().size() < lng.size()); // on its way
    r.pump(4000.0);
    r.write(r.dir + "/dragged.png");
    assert(menu.renameSelection() == lng);
    r.app->pointer(2, f.right() + 30, cy(f), 0, r.now);
    r.pump(100.0);
    assert(menu.isRenaming() && menu.renameSelection() == lng); // letting go outside is not a click away
    r.key(27);
    r.settle();
    assert(!menu.isOpen() && committed == "one two threep kh\xC3\xBA" "c");
    pass("a part of the typed text is selected \xE2\x80\x94 Shift with the arrows, Home and End, a drag (scrolling past the field), Shift+click, a double click for a word, Ctrl+A \xE2\x80\x94 and copied, cut and pasted; typing replaces only what is selected (R-UI-41)");
}

static void test_markers_on_the_ruler()
{
    // R-ARR-1: the ruler's band — a marker's flag clicked seeks to it, double-clicked loops its section, dragged moves
    // it (the pointer's while held, ONE line, staying where it was let go), right-clicked renames or deletes it; a
    // right-click elsewhere on the ruler adds one; a shell's move eases there, a new one fades in
    sltest::Rig r("ui-markers", 1280, 800);
    r.cmd("project new " + r.song("Markers") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 32");
    r.cmd("marker add Intro --at 0");
    r.cmd("marker add Chorus --at 8 --length 4");
    r.settle();
    auto &tl = r.app->project().timeline();
    assert(tl.markerAlpha("mk_1") == 1.0 && tl.markerEnd("mk_1") == 8.0 && tl.markerEnd("mk_2") == 12.0);
    const artboard::Rect f = world(tl, tl.markerRect("mk_2"));
    assert(f.w > 20.0 && f.h == arstro::solaris_ui::Timeline::kMarkH);
    r.click(cx(f), cy(f));
    r.settle();
    assert(sentLine(r, "transport seek mk_2") && r.svc->model().transport.position == 8.0);
    r.click(cx(f), cy(f));
    r.click(cx(f), cy(f));
    r.settle();
    assert(sentLine(r, "transport loop mk_2") && r.svc->model().transport.loopFrom == 8.0 && r.svc->model().transport.loopTo == 12.0);
    // dragged to beat 16: the pointer's while held, then ONE line, and it stays there
    const double to = world(tl, artboard::Rect{tl.beatToX(16.0), 0, 0, 0}).x;
    r.drag(f.x + 4.0, cy(f), to + 4.0, cy(f), 6, false);
    assert(std::fabs(tl.markerBeat("mk_2") - 16.0) < 1e-9 && std::fabs(tl.markerEnd("mk_2") - 20.0) < 1e-9); // its section travels with it
    r.app->pointer(2, to + 4.0, cy(f), 0, r.now);
    r.frame();
    assert(sentLine(r, "marker move mk_2 --at 16") && tl.markerBeat("mk_2") == 16.0);
    r.settle();
    assert(r.svc->model().markers[1].at == 16.0 && tl.markerBeat("mk_2") == 16.0);
    // a shell's move eases there; a new marker fades in
    r.cmd("marker move mk_1 --at 4");
    r.frame();
    r.frame();
    const double mid = tl.markerBeat("mk_1");
    assert(mid > 0.0 && mid < 4.0);
    r.settle();
    assert(tl.markerBeat("mk_1") == 4.0);
    r.cmd("marker add Outro --at 24");
    r.frame();
    r.frame();
    const double in = tl.markerAlpha("mk_3");
    assert(in > 0.0 && in < 1.0);
    r.settle();
    // a right-click on a flag: Rename… (cosmo's field — ONE line) and Delete
    auto &menu = r.app->menu();
    const artboard::Rect f3 = world(tl, tl.markerRect("mk_3"));
    r.click(cx(f3), cy(f3), 2);
    r.settle();
    assert(menu.isOpen() && menuItem(r, "Rename\xE2\x80\xA6") >= 0 && menuItem(r, "Delete Marker") >= 0);
    r.click(menu.itemRect(menuItem(r, "Rename\xE2\x80\xA6")));
    r.settle();
    assert(menu.isRenaming());
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "Big Outro";
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(sentLine(r, "marker rename mk_3 \"Big Outro\"") && r.svc->model().markers[2].name == "Big Outro");
    r.click(cx(f3), cy(f3), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Delete Marker")));
    r.frame();
    r.frame();
    assert(sentLine(r, "marker delete mk_3"));
    const double out = tl.markerAlpha("mk_3");
    assert(out > 0.0 && out < 1.0); // fading out where it was
    r.settle();
    assert(tl.markerAlpha("mk_3") == 0.0);
    // a right-click on the ruler away from any flag: a marker there, on the grid you see
    const artboard::Rect band = world(tl, artboard::Rect{tl.beatToX(28.0), 0.0, 1.0, arstro::solaris_ui::Timeline::kMarkH});
    r.click(cx(band), cy(band), 2);
    r.settle();
    assert(menuItem(r, "Add Marker Here") >= 0);
    r.click(menu.itemRect(menuItem(r, "Add Marker Here")));
    r.settle();
    assert(sentLine(r, "marker add \"Marker 3\" --at 28") && r.svc->model().markers.size() == 3);
    pass("markers on the ruler (R-ARR-1): a flag clicked seeks, double-clicked loops its section, dragged moves it (one line, its section with it), right-clicked renames or deletes it; elsewhere adds one; a shell's move eases, a new one fades in, a deleted one fades out");
}

static void test_time_edits_from_the_ruler()
{
    // R-ARR-2: the ruler's menu — a bar of time opened where it was right-clicked, that bar taken out, the loop's span
    // taken out — each ONE line; what moves eases there
    sltest::Rig r("ui-time", 1280, 800);
    r.cmd("project new " + r.song("Time") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.cmd("clip add --strip " + r.svc->model().clips[0].track + " --pattern " + r.svc->model().clips[0].pattern + " --at 8 --length 4"); // ac_2
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &menu = r.app->menu();
    const artboard::Rect band = world(tl, artboard::Rect{tl.beatToX(5.0), 0.0, 1.0, arstro::solaris_ui::Timeline::kMarkH});
    r.click(cx(band), cy(band), 2);
    r.settle();
    assert(menuItem(r, "Insert a Bar Here") >= 0 && menuItem(r, "Delete This Bar") >= 0 && menuItem(r, "Delete the Loop's Time") < 0);
    const double x8 = tl.clipRect("ac_2").x;
    r.click(menu.itemRect(menuItem(r, "Insert a Bar Here")));
    r.frame();
    r.frame();
    assert(sentLine(r, "time insert --at 4 --length 4") && r.svc->model().clips[1].at == 12.0);
    const double mid = tl.clipRect("ac_2").x;
    assert(mid > x8 + 0.5 && mid < x8 + tl.beatToX(4.0) - tl.beatToX(0.0) - 0.5); // on its way
    r.settle();
    r.click(cx(band), cy(band), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Delete This Bar")));
    r.settle();
    assert(sentLine(r, "time delete --from 4 --to 8") && r.svc->model().clips[1].at == 8.0 && std::fabs(tl.clipRect("ac_2").x - x8) < 0.01);
    r.cmd("transport loop 8 12");
    r.settle();
    r.click(cx(band), cy(band), 2);
    r.settle();
    assert(menuItem(r, "Delete the Loop's Time") >= 0);
    r.click(menu.itemRect(menuItem(r, "Delete the Loop's Time")));
    r.settle();
    assert(sentLine(r, "time delete --from 8 --to 12") && r.svc->model().clips.size() == 1);
    pass("time edits from the ruler (R-ARR-2): Insert a bar here, Delete this bar, Delete the loop's time — each one line; the clips eased there");
}

static void test_lane_groups_on_the_timeline()
{
    // R-ARR-3: a group's chevron folds it (eased: the chevron turns, its clips travel into ONE row); a clip dragged on the
    // folded row carries the group's clips — ONE `clips move`; the folded row's menu opens it; a lane's menu puts it
    // into a group and out again
    sltest::Rig r("ui-groups", 1280, 800);
    r.cmd("project new " + r.song("Groups") + ".slp --bpm 120");
    r.cmd("lane add A");
    r.cmd("lane add B");
    r.cmd("lane add C");
    std::string a, b, c;
    for (const auto &l : r.svc->model().lanes) { if (l.name == "A") a = l.id; if (l.name == "B") b = l.id; if (l.name == "C") c = l.id; }
    r.cmd("clip add --instrument pulsar --at 0 --length 4 --lane " + a);
    const std::string c1 = r.svc->model().clips.back().id, track = r.svc->model().clips.back().track;
    r.cmd("clip add --strip " + track + " --at 4 --length 4 --lane " + b);
    const std::string c2 = r.svc->model().clips.back().id;
    r.cmd("lane group " + a + " " + b + " --name Drums");
    r.settle();
    auto &tl = r.app->project().timeline();
    assert(tl.groupToggleRect("lg_1").w > 0.0 && tl.groupTurn("lg_1") == 0.0 && tl.groupRow("lg_1") < 0);
    const double y2 = tl.clipRect(c2).y;
    // folded by its chevron: ONE line; the chevron turns and c2 travels up into the group's row, eased
    r.click(world(tl, tl.groupToggleRect("lg_1")));
    r.frame();
    r.frame();
    assert(sentLine(r, "set lg_1.folded=on") && tl.groupRow("lg_1") >= 0);
    const double turn = tl.groupTurn("lg_1"), mid = tl.clipRect(c2).y;
    assert(turn > 0.0 && turn < 1.0 && mid < y2 - 0.5 && mid > tl.clipRect(c1).y + 0.5);
    r.settle();
    {
        // one row: each lane's clips in its own band of it, so they never lie on one another
        const artboard::Rect row = tl.rowRect(tl.groupRow("lg_1")), k1 = tl.clipRect(c1), k2 = tl.clipRect(c2);
        assert(tl.groupTurn("lg_1") == 1.0 && k1.y >= row.y && k2.bottom() <= row.bottom() && k2.y >= k1.bottom() - 0.01 && k1.h < row.h * 0.5);
    }
    // a clip dragged on the folded row carries the other: the pointer's while held, then ONE line
    const artboard::Rect k1 = world(tl, tl.clipRect(c1));
    const double x0 = tl.clipRect(c2).x, dx = tl.beatToX(2.0) - tl.beatToX(0.0);
    r.drag(k1.x + 10.0, cy(k1), k1.x + 10.0 + dx, cy(k1), 6, false);
    assert(std::fabs(tl.clipRect(c2).x - (x0 + dx)) < 0.5); // carried
    r.app->pointer(2, k1.x + 10.0 + dx, cy(k1), 0, r.now);
    r.frame();
    assert(sentLine(r, "clips move \"" + c1 + " " + c2 + "\" --by 2") || sentLine(r, "clips move \"" + c2 + " " + c1 + "\" --by 2"));
    assert(std::fabs(tl.clipRect(c2).x - (x0 + dx)) < 0.5); // where it was let go
    r.settle();
    assert(r.svc->model().clips[0].at == 2.0 && r.svc->model().clips[1].at == 6.0);
    // the folded row's menu: Open group
    auto &menu = r.app->menu();
    const artboard::Rect head = world(tl, artboard::Rect{20.0, tl.rowRect(tl.groupRow("lg_1")).y + 10.0, 1.0, 1.0});
    r.click(head.x, head.y, 2);
    r.settle();
    assert(menu.isOpen() && menuItem(r, "Open Group") >= 0 && menuItem(r, "Ungroup") >= 0);
    r.click(menu.itemRect(menuItem(r, "Open Group")));
    r.settle();
    assert(sentLine(r, "set lg_1.folded=off") && tl.groupRow("lg_1") < 0 && tl.groupTurn("lg_1") == 0.0);
    // a lane's menu: into the group, and out again
    int rc = -1;
    for (int i = 0; i < tl.rowCount(); ++i)
        if (tl.rowLane(i) == c) rc = i;
    const artboard::Rect lc = world(tl, artboard::Rect{20.0, tl.rowRect(rc).y + 10.0, 1.0, 1.0});
    r.click(lc.x, lc.y, 2);
    r.settle();
    assert(menuItem(r, "New Group") >= 0 && menuItem(r, "Into Group\xE2\x80\xA6") >= 0);
    r.click(menu.itemRect(menuItem(r, "Into Group\xE2\x80\xA6")));
    r.settle();
    assert(menuItem(r, "Drums") >= 0);
    r.click(menu.itemRect(menuItem(r, "Drums")));
    r.settle();
    assert(sentLine(r, "set " + c + ".group=lg_1") && r.svc->model().groups[0].lanes.size() == 3);
    for (int i = 0; i < tl.rowCount(); ++i)
        if (tl.rowLane(i) == c) rc = i;
    const artboard::Rect lc2 = world(tl, artboard::Rect{20.0, tl.rowRect(rc).y + 10.0, 1.0, 1.0});
    r.click(lc2.x, lc2.y, 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Leave Group")));
    r.settle();
    assert(sentLine(r, "set " + c + ".group=none") && r.svc->model().groups[0].lanes.size() == 2);
    pass("lane groups on the timeline (R-ARR-3): the chevron folds and opens a group, one line, eased — the chevron turns, the clips travel into one row; a clip dragged on the folded row carries the group's clips, one `clips move`; the folded row's menu opens it; a lane's menu puts it into a group and out");
}

static void test_an_input_line_from_the_browser_and_one_key_records()
{
    // R-REC-3: "Audio Input" among the browser's instruments — placed, ONE line makes the port, the line and its lane.
    // R-REC-4: R records (the first input line armed by it), R again lands the take on the line's own lane.
    // R-DEV-10: the master's Out names its device and opens its ports' devices; an Out menu makes a new output.
    sltest::Rig r("ui-inputline", 1280, 800);
    r.cmd("project new " + r.song("InputLine") + ".slp --bpm 120");
    r.settle();
    auto &ps = r.app->project();
    auto &b = ps.browser();
    auto &menu = r.app->menu();
    b.setTab(arstro::solaris_ui::Browser::kInstruments);
    r.settle();
    int row = -1;
    for (int i = 0; i < b.rowCount(); ++i)
        if (b.row(i).kind == "input") row = i;
    assert(row >= 0 && b.row(row).label == "Audio Input");
    const artboard::Rect rr = world(b, b.rowRect(row));
    r.click(rr);
    r.click(rr);                                             // a double-click places it
    r.settle();
    assert(sentLine(r, "input add"));
    std::string in, lane;
    for (const auto &x : r.svc->model().strips) if (x.kind == "audio" && !x.input.empty()) in = x.id;
    for (const auto &l : r.svc->model().lanes) if (l.name == "Audio In") lane = l.id;
    assert(!in.empty() && !lane.empty());
    r.cmd("set " + in + ".monitor=off");
    r.settle();
    r.write(r.dir + "/input-line.png");
    auto &tl = ps.timeline();
    int ri = -1;
    for (int i = 0; i < tl.rowCount(); ++i) if (tl.rowLane(i) == lane) ri = i;
    assert(ri >= 0 && tl.rowTrack(ri) == in);                // R-REC-3: the input's lane is its TRACK
    // its device, a combo on the track's header: the machine's INPUTS, one picked ONE settings line
    const artboard::Rect dc = world(tl, tl.deviceRect(ri));
    assert(dc.w > 0 && tl.armRect(ri).w > 0);
    r.click(dc);
    r.settle();
    assert(menu.isOpen() && menuItem(r, "System default  \xC2\xB7 now") >= 0 && menuItem(r, "Brio 100 Mono") >= 0 && menuItem(r, "Scarlett 2i2 USB") < 0);
    r.click(menu.itemRect(menuItem(r, "Brio 100 Mono")));
    r.settle();
    assert(sentLine(r, "settings set \"port.Audio In=usb_mic:0\""));
    for (const auto &po : r.svc->model().ports) if (po.name == "Audio In") assert(po.device == "usb_mic" && po.deviceLabel == "Brio 100 Mono");
    // R-LANE-9: renamed from its track, the line is renamed — the mixer says the same
    const artboard::Rect head = world(tl, tl.rowRect(ri));
    r.click(head.x + 40.0, head.y + 12.0, 2);
    r.settle();
    assert(menuItem(r, "Rename\xE2\x80\xA6") == 0 && menuItem(r, "Delete Input") >= 0 && menuItem(r, "Input Device\xE2\x80\xA6") >= 0 && menuItem(r, "Delete Instrument") < 0);
    r.click(menu.itemRect(menuItem(r, "Rename\xE2\x80\xA6")));
    r.settle();
    assert(menu.isRenaming());
    {
        artboard::KeyEvent typed;
        typed.type = artboard::KeyEvent::Type::Text;
        typed.text = "Vocal";
        r.app->key(typed);
    }
    r.key(13);
    r.settle();
    assert(sentLine(r, "set " + lane + ".name=Vocal"));
    for (const auto &x : r.svc->model().strips) if (x.id == in) assert(x.name == "Vocal");
    for (const auto &l : r.svc->model().lanes) if (l.id == lane) assert(l.name == "Vocal");
    // R-REC-4: a track's header clicked is the line R records — lit, eased
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    // R-REC-6 (user: "when add input to a channel, it should have sound to the line immediately"; "it doesn't link to
    // selected instrument"): the line was armed when it was added; and a track chosen is ARMED — one `strip arm` line —
    // so its input is heard, or the keyboard plays it. Chosen while already armed, nothing is sent
    assert(r.svc->model().armed == in);
    r.cmd("strip arm none");
    r.settle();
    size_t armLines = r.sent.size();
    r.click(head.x + 40.0, head.y + 12.0);
    r.frame();
    r.frame();
    assert(sentLine(r, "strip arm " + in) && r.svc->model().armed == in);
    armLines = r.sent.size();
    r.click(head.x + 40.0, head.y + 12.0);
    assert(r.sent.size() == armLines); // already the armed one
    r.cmd("strip arm none");
    const double lit = tl.chosenAmount(in);
    assert(tl.chosenStrip() == in && lit > 0.0 && lit < 1.0); // caught mid-way
    r.settle();
    assert(tl.chosenAmount(in) == 1.0);
    r.write(r.dir + "/input-chosen.png");
    // R: record the chosen line — even with nothing armed
    assert(r.svc->model().armed.empty());
    r.key('R');
    assert(sentLine(r, "transport record --strip " + in) && r.svc->model().transport.recording && r.svc->model().armed == in);
    for (int i = 0; i < 40; ++i) r.frame();
    r.write(r.dir + "/input-recording.png");
    r.key('R');
    assert(sentLine(r, "transport stop") && !r.svc->model().transport.recording);
    r.settle();
    bool landed = false;
    for (const auto &c : r.svc->model().clips) landed |= c.track == in && c.lane == lane;
    assert(landed);
    // the master's Out: its port and the device — and the device chosen from there, ONE settings line
    auto &d = ps.dock();
    const artboard::Rect mo = world(d, d.outRect("master"));
    assert(mo.w > 0);
    r.click(mo);
    r.settle();
    assert(menu.isOpen() && menuItem(r, "Device of Main\xE2\x80\xA6") >= 0 && menuItem(r, "New Output\xE2\x80\xA6") >= 0);
    r.write(r.dir + "/master-out-menu.png");
    r.click(menu.itemRect(menuItem(r, "Device of Main\xE2\x80\xA6")));
    r.settle();
    assert(menuItem(r, "Scarlett 2i2 USB") >= 0 && menuItem(r, "System default  \xC2\xB7 now") >= 0);
    r.click(menu.itemRect(menuItem(r, "Scarlett 2i2 USB")));
    r.settle();
    bool onUsb = false;
    for (const auto &po : r.svc->model().ports) onUsb |= po.name == "Main" && po.device == "usb_interface" && po.deviceLabel == "Scarlett 2i2 USB";
    const auto &sp = r.svc->model().settings.ports;
    assert(onUsb && std::find(sp.begin(), sp.end(), std::string("Main=usb_interface:0")) != sp.end());
    r.write(r.dir + "/master-out-device.png");
    // a strip's Out: a new output on a device, made and fed in ONE line
    r.click(world(d, d.outRect(in)));
    r.settle();
    r.click(menu.itemRect(menuItem(r, "New Output\xE2\x80\xA6")));
    r.settle();
    assert(menuItem(r, "On the Default Device") >= 0 && menuItem(r, "Speakers") + menuItem(r, "Scarlett 2i2 USB") >= -1);
    r.click(menu.itemRect(menuItem(r, "On the Default Device")));
    r.settle();
    assert(sentLine(r, "output add --from " + in));
    std::string out;
    for (const auto &po : r.svc->model().ports) if (po.name == "Out") out = po.id;
    for (const auto &x : r.svc->model().strips) if (x.id == in) assert(!out.empty() && x.out == out);
    // the line's menu: Input… → Device of Audio In ▸ → the microphone
    const artboard::Rect card = world(d, d.cardRect(in));
    r.click(card.x + 20.0, card.y + 16.0, 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Input\xE2\x80\xA6")));
    r.settle();
    assert(menuItem(r, "Device of Audio In\xE2\x80\xA6") >= 0);
    r.click(menu.itemRect(menuItem(r, "Device of Audio In\xE2\x80\xA6")));
    r.settle();
    assert(menuItem(r, "Brio 100 Mono  \xC2\xB7 now") >= 0 && menuItem(r, "Scarlett 2i2 USB") < 0); // inputs only, the track's choice shown
    r.click(menu.itemRect(menuItem(r, "System default")));
    r.settle();
    bool deflt = false;
    for (const auto &po : r.svc->model().ports) deflt |= po.name == "Audio In" && po.device.empty() && po.deviceLabel == "System default";
    assert(deflt);
    // R-MIX-25: a device's chip, right-clicked — its own menu; Remove Effect is ONE line
    r.cmd("device add " + in + " --type venturi");
    r.settle();
    r.click(world(d, d.chipRect(in, 0)), 2);
    r.settle();
    assert(menuItem(r, "Open") >= 0 && menuItem(r, "Bypass") >= 0 && menuItem(r, "Remove Effect") >= 0);
    r.click(menu.itemRect(menuItem(r, "Remove Effect")));
    r.settle();
    for (const auto &x : r.svc->model().strips) if (x.id == in) assert(x.devices.empty());
    r.settle();
    r.write(r.dir + "/input-line-end.png");
    pass("an input line from the browser (R-REC-3): Audio Input placed = `input add`, its lane its TRACK — a device combo on the header (inputs only, ONE settings line), Rename… renames the line (R-LANE-9), Delete Input; a header clicked is the line R records, lit eased, and R again lands the take on its track (R-REC-4); a chip's menu removes an effect (R-MIX-25); the master's Out opens its port's device, a strip's Out makes a new output, the line's Input… picks its device (R-DEV-10)");
}

static void test_recording_audio_from_the_window()
{
    // R-REC-1: an audio line's R in the mixer — with no input, a menu of the song's input ports ("Arm with Mic": ONE line);
    // lit red, eased; R again disarms; the strip menu's Monitor…; the ruler punches the loop's span — a red line, eased
    sltest::Rig r("ui-recaudio", 1280, 800);
    r.cmd("project new " + r.song("RecAudio") + ".slp --bpm 120");
    r.cmd("port add Mic --dir in");
    r.cmd("strip add --kind audio --name Vox");
    std::string vox, bus;
    for (const auto &s : r.svc->model().strips) { if (s.name == "Vox") vox = s.id; if (s.kind == "bus" && bus.empty()) bus = s.id; }
    r.settle();
    auto &d = r.app->project().dock();
    auto &menu = r.app->menu();
    assert(d.armRect(vox).w > 0 && d.armRect(bus).w == 0.0 && d.muteRect(vox).right() <= d.soloRect(vox).x && d.soloRect(vox).right() <= d.armRect(vox).x);
    r.click(world(d, d.armRect(vox)));
    r.settle();
    assert(menu.isOpen() && menuItem(r, "Arm with Mic") >= 0);
    r.click(menu.itemRect(menuItem(r, "Arm with Mic")));
    r.frame();
    r.frame();
    assert(sentLine(r, "strip arm " + vox + " --input prt_2") && r.svc->model().armed == vox);
    const double mid = d.armAmount(vox);
    assert(mid > 0.0 && mid < 1.0);
    r.settle();
    assert(d.armAmount(vox) == 1.0);
    r.click(world(d, d.armRect(vox)));
    r.settle();
    assert(sentLine(r, "strip arm none") && d.armAmount(vox) == 0.0);
    // its menu: Monitor… → On
    const artboard::Rect card = world(d, d.cardRect(vox));
    r.click(card.x + 20.0, card.y + 16.0, 2);
    r.settle();
    assert(menuItem(r, "Monitor\xE2\x80\xA6") >= 0 && menuItem(r, "Input\xE2\x80\xA6") >= 0);
    r.click(menu.itemRect(menuItem(r, "Monitor\xE2\x80\xA6")));
    r.settle();
    assert(menuItem(r, "On") >= 0);
    r.click(menu.itemRect(menuItem(r, "On")));
    r.settle();
    assert(sentLine(r, "set " + vox + ".monitor=on"));
    for (const auto &s : r.svc->model().strips) if (s.id == vox) assert(s.monitor == "on");
    // the ruler punches the loop's span: a red line, eased in
    r.cmd("transport loop 4 8");
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect band = world(tl, artboard::Rect{tl.beatToX(5.0), 0.0, 1.0, arstro::solaris_ui::Timeline::kMarkH});
    r.click(cx(band), cy(band), 2);
    r.settle();
    assert(menuItem(r, "Punch the Loop's Span") >= 0 && menuItem(r, "Punch Off") < 0);
    r.click(menu.itemRect(menuItem(r, "Punch the Loop's Span")));
    r.frame();
    r.frame();
    assert(sentLine(r, "transport punch 4 8"));
    const double pin = tl.punchAmount();
    assert(pin > 0.0 && pin < 1.0);
    r.settle();
    assert(tl.punchAmount() == 1.0 && std::fabs(tl.punchRect().x - tl.beatToX(4.0)) < 0.01);
    pass("recording audio from the window (R-REC-1): R on an audio line — no input: the input ports offered, one line — lit red eased, again disarms; Monitor… On; the ruler punches the loop's span, a red line eased in");
}

static void test_takes_under_their_clip()
{
    // R-REC-2: a clip with three takes says so; its menu shows them — a row per take under its lane, inserted eased — the
    // last lit (the default); a drag across take 1 is ONE `clip comp`, its light crossing over eased; a double-click on
    // take 2 is that take for the whole clip; Hide takes
    sltest::Rig r("ui-takes", 1280, 800);
    const std::string path = r.song("Takes") + ".slp";
    r.cmd("project new " + path + " --bpm 120");
    r.cmd("clip add --src vox.wav --at 0");                         // half a second: a beat long
    r.cmd("set " + r.svc->model().clips[0].id + ".length=4");
    r.cmd("set " + r.svc->model().clips[0].id + ".loop=true");
    r.cmd("project save");
    std::string text;
    {
        std::ifstream f(path);
        std::stringstream ss;
        ss << f.rdbuf();
        text = ss.str();
    }
    const auto at = text.find("#aclip");
    const auto eol = text.find('\n', at);
    text.insert(eol + 1, "  #take src=a.wav\n  #take src=b.wav\n  #take src=c.wav\n");
    {
        std::ofstream f(path);
        f << text;
    }
    r.cmd("project open " + path);
    r.settle();
    auto &tl = r.app->project().timeline();
    const std::string ac = r.svc->model().clips[0].id;
    assert(r.svc->model().clips[0].takes.size() == 3 && !tl.takesShown(ac) && tl.takeRowRect(ac, 1).h == 0.0);
    const int rows = tl.rowCount();
    auto &menu = r.app->menu();
    const artboard::Rect cr = world(tl, tl.clipRect(ac));
    r.click(cr.x + 20.0, cy(cr), 2);
    r.settle();
    assert(menuItem(r, "Show Takes") >= 0);
    r.click(menu.itemRect(menuItem(r, "Show Takes")));
    r.settle();
    assert(tl.takesShown(ac) && tl.rowCount() == rows + 3 && tl.takeRowRect(ac, 3).h > 0.0);
    assert(tl.takeLit(ac, 3, 1.5) == 1.0 && tl.takeLit(ac, 1, 1.5) == 0.0); // the last plays where the comp says nothing
    // a drag across take 1, beats 1 … 2: ONE line; the light crosses over, eased
    const artboard::Rect t1 = world(tl, tl.takeRowRect(ac, 1));
    const double x1 = world(tl, artboard::Rect{tl.beatToX(1.0), 0, 0, 0}).x, x2 = world(tl, artboard::Rect{tl.beatToX(2.0), 0, 0, 0}).x;
    r.drag(x1 + 1.0, cy(t1), x2 + 1.0, cy(t1), 6);
    r.frame();
    r.frame();
    assert(sentLine(r, "clip comp " + ac + " --take 1 --from 1 --to 2"));
    const double mid = tl.takeLit(ac, 1, 1.5);
    assert(mid > 0.0 && mid < 1.0 && tl.takeLit(ac, 3, 1.5) > 0.0);
    r.settle();
    assert(tl.takeLit(ac, 1, 1.5) == 1.0 && tl.takeLit(ac, 3, 1.5) == 0.0 && tl.takeLit(ac, 3, 2.5) == 1.0);
    // a double-click on take 2: the whole clip
    const artboard::Rect t2 = world(tl, tl.takeRowRect(ac, 2));
    r.click(x2 + 40.0, cy(t2));
    r.click(x2 + 40.0, cy(t2));
    r.settle();
    assert(sentLine(r, "clip comp " + ac + " --take 2") && tl.takeLit(ac, 2, 0.5) == 1.0 && tl.takeLit(ac, 2, 3.5) == 1.0);
    // hidden again
    r.click(cr.x + 20.0, cy(cr), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Hide Takes")));
    r.settle();
    assert(!tl.takesShown(ac) && tl.rowCount() == rows);
    pass("takes under their clip (R-REC-2): Show takes inserts a row per take, the last lit; a drag across take 1 is one `clip comp`, its light crossing over eased; a double-click on take 2 the whole clip; Hide takes");
}

static void test_a_clips_fades_gain_and_edits()
{
    // R-EDIT-1: an audio clip's fade handles and gain line — dragged, the drawing is the pointer's; let go, ONE `set`;
    // moved by the model, eased. Two clips overlapping on a lane show their crossfade. The menu: Reverse (its mark eased
    // in), Consolidate the clips it runs into, Slice ▸, Split at the time bar; Ctrl+E splits the selected clip there
    sltest::Rig r("ui-clipedit", 1280, 800);
    r.cmd("project new " + r.song("Edit") + ".slp --bpm 120");
    r.cmd("clip add --src vox.wav --at 0 --length 4");              // looping half a second: 4 beats, 112 px
    r.settle();
    auto &tl = r.app->project().timeline();
    const std::string ac = r.svc->model().clips[0].id;
    auto wx = [&](double beat) { return world(tl, artboard::Rect{tl.beatToX(beat), 0, 0, 0}).x; };
    // the fade in's handle, dragged a beat: the drawing follows the pointer, then ONE line
    const artboard::Rect hi = world(tl, tl.fadeHandleRect(ac, false));
    assert(hi.w > 0 && tl.clipFadeLive(ac, false) == 0.0);
    r.drag(cx(hi), cy(hi), cx(hi) + 28.0, cy(hi), 6, false);
    assert(tl.clipFadeLive(ac, false) == 1.0 && tl.clipHeardFadeLive(ac, false) == 1.0);
    assert(!sentLine(r, "set " + ac + ".fadeIn=1"));                // not until it is let go
    r.app->pointer(2, cx(hi) + 28.0, cy(hi), 0, r.now);
    r.frame();
    assert(sentLine(r, "set " + ac + ".fadeIn=1") && r.svc->model().clips[0].fadeIn == 1.0);
    r.frame();
    assert(tl.clipFadeLive(ac, false) == 1.0);                      // where it was let go: no jump back and forth
    // moved by the model: eased
    r.cmd("set " + ac + ".fadeIn=0.5");
    r.frame();
    r.frame();
    const double easing = tl.clipFadeLive(ac, false);
    assert(easing > 0.5 && easing < 1.0);
    r.settle();
    assert(tl.clipFadeLive(ac, false) == 0.5);
    // the fade out's handle, half a beat in from the end
    const artboard::Rect ho = world(tl, tl.fadeHandleRect(ac, true));
    r.drag(cx(ho), cy(ho), cx(ho) - 14.0, cy(ho), 6);
    r.frame();
    assert(sentLine(r, "set " + ac + ".fadeOut=0.5"));
    // the gain line: up from 0 dB, louder; the line is where the pointer left it
    const artboard::Rect cr = world(tl, tl.clipRect(ac));
    const double gy = world(tl, artboard::Rect{0, tl.gainLineY(ac), 0, 0}).y;
    r.drag(wx(2.0), gy, wx(2.0), gy - 6.0, 6);
    r.frame();
    const double louder = r.svc->model().clips[0].gain;
    assert(louder > 5.0 && louder < 7.0 && tl.clipGainLive(ac) == louder);
    assert(std::fabs(world(tl, artboard::Rect{0, tl.gainLineY(ac), 0, 0}).y - (gy - 6.0)) < 0.5);
    r.cmd("set " + ac + ".gain=-6");
    r.frame();
    r.frame();
    const double g = tl.clipGainLive(ac);
    assert(g < louder && g > -6.0);
    r.settle();
    assert(std::fabs(tl.clipGainLive(ac) + 6.0) < 1e-9);
    // a clip over its end on the lane: the crossfade drawn, eased in
    r.cmd("clip add --src vox.wav --at 3 --length 2");
    std::string over;
    for (const auto &c : r.svc->model().clips)
        if (c.at == 3.0) over = c.id;
    r.frame();
    r.frame();
    const double xf = tl.clipHeardFadeLive(ac, true);
    assert(xf > 0.5 && xf < 1.0);                                   // its own 0.5 growing to the overlap's 1
    r.settle();
    assert(tl.clipHeardFadeLive(ac, true) == 1.0 && tl.clipHeardFadeLive(over, false) == 1.0 && tl.clipFadeLive(ac, true) == 0.5);
    // the menu: Reverse — its mark eased in; Consolidate the two it runs into; a loop is not sliced
    auto &menu = r.app->menu();
    r.click(cr.x + 30.0, cy(cr), 2);
    r.settle();
    assert(menuItem(r, "Reverse") >= 0 && menuItem(r, "Consolidate 2 Clips") >= 0 && menuItem(r, "Slice \xE2\x96\xB8") < 0);
    r.click(menu.itemRect(menuItem(r, "Reverse")));
    r.frame();
    r.frame();
    assert(sentLine(r, "set " + ac + ".reverse=true") && tl.clipReversedLive(ac) > 0.0 && tl.clipReversedLive(ac) < 1.0);
    r.settle();
    r.click(cr.x + 30.0, cy(cr), 2);
    r.settle();
    assert(menuItem(r, "Play Forwards") >= 0);
    r.click(menu.itemRect(menuItem(r, "Consolidate 2 Clips")));
    r.settle();
    assert(sentLine(r, "clip consolidate " + ac + " " + over));
    // a plain clip: Slice ▸ Every half beat; Split at the time bar; Ctrl+E
    r.cmd("clip add --src vox.wav --at 8");
    std::string plain;
    for (const auto &c : r.svc->model().clips)
        if (c.at == 8.0) plain = c.id;
    r.cmd("transport seek 8.5");
    r.settle();
    const artboard::Rect pr = world(tl, tl.clipRect(plain));
    r.click(cx(pr), cy(pr), 2);
    r.settle();
    assert(menuItem(r, "Split at the Time Bar") >= 0);
    r.click(menu.itemRect(menuItem(r, "Slice \xE2\x96\xB8")));
    r.settle();
    assert(menuItem(r, "At Its Hits") >= 0 && menuItem(r, "To a Kit, a Slice a Beat") >= 0);
    r.click(menu.itemRect(menuItem(r, "Every Half Beat")));
    r.settle();
    assert(sentLine(r, "clip slice " + plain + " --every 0.5") && r.svc->model().clips.size() == 3);
    r.cmd("undo");
    r.settle();
    r.click(cx(pr), cy(pr), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Split at the Time Bar")));
    r.settle();
    assert(sentLine(r, "clip split " + plain + " --at 8.5"));
    r.cmd("undo");
    r.settle();
    r.sent.clear();
    r.click(cx(pr), cy(pr));                                        // selected
    r.settle();
    r.key('E', true);
    r.settle();
    assert(sentLine(r, "clip split " + plain + " --at 8.5"));
    pass("a clip's edits (R-EDIT-1): fade handles and the gain line follow the pointer and send ONE `set` when let go; moved by the model, eased; an overlap's crossfade drawn, eased in; the menu's Reverse (eased), Consolidate 2 clips, Slice ▸ Every half beat, Split at the time bar; Ctrl+E splits there");
}

static void test_a_clip_warped_from_its_menu()
{
    // R-WARP-1: Tempo… typed is ONE `set <ac>.bpm`; Warp to the song's tempo one `set <ac>.warp=true`, its tag ("60 bpm")
    // eased in; Pitch ▸ +7 one `set <ac>.pitch=7`, the tag crossing over to "60 bpm · +7 st"; Unwarp
    sltest::Rig r("ui-warp", 1280, 800);
    r.cmd("project new " + r.song("Warp") + ".slp --bpm 120");
    r.cmd("clip add --src vox.wav --at 0 --length 4");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &menu = r.app->menu();
    const std::string ac = r.svc->model().clips[0].id;
    const artboard::Rect cr = world(tl, tl.clipRect(ac));
    auto open = [&] {
        r.click(cr.x + 30.0, cy(cr), 2);
        r.settle();
    };
    open();
    assert(menuItem(r, "Warp to the Song's Tempo") >= 0 && menuItem(r, "Tempo\xE2\x80\xA6") >= 0 && menuItem(r, "Pitch \xE2\x96\xB8") >= 0);
    r.click(menu.itemRect(menuItem(r, "Tempo\xE2\x80\xA6")));
    r.settle();
    assert(menu.isRenaming());
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "60";
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(sentLine(r, "set " + ac + ".bpm=60") && r.svc->model().clips[0].bpm == 60.0);
    open();
    r.click(menu.itemRect(menuItem(r, "Warp to the Song's Tempo")));
    r.frame();
    r.frame();
    assert(sentLine(r, "set " + ac + ".warp=true") && r.svc->model().clips[0].warp);
    const double in = tl.clipTagAlpha(ac, "60 bpm");
    assert(in > 0.0 && in < 1.0);
    r.settle();
    assert(tl.clipTagAlpha(ac, "60 bpm") == 1.0);
    open();
    r.click(menu.itemRect(menuItem(r, "Pitch \xE2\x96\xB8")));
    r.settle();
    assert(menuItem(r, "0 (as recorded)  \xC2\xB7 now") >= 0);
    r.click(menu.itemRect(menuItem(r, "+7 st")));
    r.frame();
    r.frame();
    const std::string both = "60 bpm \xC2\xB7 +7 st";
    assert(sentLine(r, "set " + ac + ".pitch=7") && r.svc->model().clips[0].pitch == 7.0);
    const double over = tl.clipTagAlpha(ac, both), out = tl.clipTagAlpha(ac, "60 bpm");
    assert(over > 0.0 && over < 1.0 && out > 0.0 && out < 1.0);
    r.settle();
    assert(tl.clipTagAlpha(ac, both) == 1.0 && tl.clipTagAlpha(ac, "60 bpm") == 0.0);
    open();
    assert(menuItem(r, "Unwarp") >= 0);
    r.click(menu.itemRect(menuItem(r, "Unwarp")));
    r.settle();
    assert(sentLine(r, "set " + ac + ".warp=false") && !r.svc->model().clips[0].warp && tl.clipTagAlpha(ac, "+7 st") == 1.0);
    pass("a clip warped from its menu (R-WARP-1): Tempo… typed is one `set .bpm`; Warp one `set .warp=true`, its tag eased in; Pitch ▸ +7 one line, the tag crossing over; Unwarp");
}

static void test_tempo_changes_on_the_ruler()
{
    // R-TEMPO-1: a change on the ruler's band fades in; dragged, its flag is the pointer's and the release ONE `tempo
    // move --at`; a tempo changed elsewhere counts there; its menu — Glide into it, Tempo… typed — one line each; the
    // ruler's menu adds one, typed; the song bar shows the tempo where the time bar is and sets the change in effect
    // there; Delete fades it out
    sltest::Rig r("ui-tempo", 1280, 800);
    r.cmd("project new " + r.song("Tempo") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 32");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &menu = r.app->menu();
    r.cmd("tempo add --at 8 --bpm 140");
    const std::string tp = r.svc->model().tempos[0].id;
    r.frame();
    r.frame();
    const double in = tl.tempoAlpha(tp);
    assert(in > 0.0 && in < 1.0);
    r.settle();
    assert(tl.tempoAlpha(tp) == 1.0 && tl.tempoBeat(tp) == 8.0);
    // dragged four beats on: the pointer's, then one line
    const artboard::Rect f = world(tl, tl.tempoRect(tp));
    r.drag(f.x + 4.0, cy(f), f.x + 4.0 + 4 * 28.0, cy(f), 6, false);
    assert(tl.tempoBeat(tp) == 12.0 && !sentLine(r, "tempo move " + tp + " --at 12"));
    r.app->pointer(2, f.x + 4.0 + 4 * 28.0, cy(f), 0, r.now);
    r.frame();
    assert(sentLine(r, "tempo move " + tp + " --at 12") && r.svc->model().tempos[0].at == 12.0);
    // changed elsewhere: its flag counts there
    r.cmd("tempo move " + tp + " --bpm 100");
    r.frame();
    r.frame();
    const double counting = tl.tempoShown(tp);
    assert(counting < 140.0 && counting > 100.0);
    r.settle();
    assert(tl.tempoShown(tp) == 100.0);
    // its menu: glide into it; its tempo typed
    const artboard::Rect f2 = world(tl, tl.tempoRect(tp));
    r.click(f2.x + 4.0, cy(f2), 2);
    r.settle();
    assert(menuItem(r, "Glide into It") >= 0 && menuItem(r, "Delete Tempo Change") >= 0);
    r.click(menu.itemRect(menuItem(r, "Glide into It")));
    r.settle();
    assert(sentLine(r, "tempo move " + tp + " --ramp true") && r.svc->model().tempos[0].ramp);
    r.click(f2.x + 4.0, cy(f2), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Tempo\xE2\x80\xA6")));
    r.settle();
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "90";
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(sentLine(r, "tempo move " + tp + " --bpm 90"));
    // the ruler's menu: a change from here, typed
    const double x4 = world(tl, artboard::Rect{tl.beatToX(4.0), 0, 0, 0}).x;
    r.click(x4 + 1.0, f2.y + f2.h * 0.5, 2);
    r.settle();
    assert(menuItem(r, "Tempo Change Here\xE2\x80\xA6") >= 0);
    r.click(menu.itemRect(menuItem(r, "Tempo Change Here\xE2\x80\xA6")));
    r.settle();
    typed.text = "75";
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(sentLine(r, "tempo add --at 4 --bpm 75") && r.svc->model().tempos.size() == 2);
    // the song bar: the tempo where the time bar is, and the line that changes it there
    auto &bar = r.app->project().bar();
    r.cmd("transport seek 14");
    r.settle();
    assert(std::fabs(bar.bpmShown() - 90.0) < 1e-6 && bar.tempoLine("95") == "tempo move " + tp + " --bpm 95");
    r.cmd("transport seek 2");
    r.settle();
    assert(std::fabs(bar.bpmShown() - 120.0) < 1e-6 && bar.tempoLine("95") == "set project.bpm=95");
    // deleted: it fades out
    const artboard::Rect f3 = world(tl, tl.tempoRect(tp));
    r.click(f3.x + 4.0, cy(f3), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Delete Tempo Change")));
    r.frame();
    r.frame();
    assert(sentLine(r, "tempo delete " + tp));
    const double out = tl.tempoAlpha(tp);
    assert(out > 0.0 && out < 1.0);
    r.settle();
    assert(tl.tempoAlpha(tp) == 0.0);
    pass("tempo changes on the ruler (R-TEMPO-1): one fades in; dragged, the pointer's, then one `tempo move --at`; changed elsewhere it counts there; Glide into it and Tempo… one line each; the ruler's Tempo change here… typed; the song bar shows the tempo at the time bar and sets the change in effect; Delete fades it out");
}

static void test_presets_in_the_window()
{
    // R-PRESET-1: the browser's Presets tab lists them by type, the factory's marked; an instrument's preset dragged onto
    // the lanes is ONE `clip add --instrument … --preset`; a device window's Presets — a preset is ONE `preset load`,
    // Save as preset… typed ONE `preset save`, and the tab grows the new one in
    sltest::Rig r("ui-presets", 1280, 800);
    std::filesystem::remove_all(r.dir + "/presets");
    std::filesystem::create_directories(r.dir + "/presets/factory/pulsar");
    {
        std::ofstream f(r.dir + "/presets/factory/pulsar/Warm.slpreset");
        f << "arstro-preset = 1\ntype = pulsar\nfilter.cutoff = 1800.0\n";
    }
    r.cmd("project new " + r.song("Presets") + ".slp --bpm 120");
    r.cmd("preset list"); // the folders read afresh
    r.settle();
    auto &br = r.app->project().browser();
    r.click(world(br, br.tabRect(arstro::solaris_ui::Browser::kSong)));
    r.settle();
    const double w0 = br.tabRect(arstro::solaris_ui::Browser::kSong).w, w1 = br.tabRect(arstro::solaris_ui::Browser::kPresets).w;
    r.click(world(br, br.tabRect(arstro::solaris_ui::Browser::kPresets)));
    r.frame();
    r.frame();
    const double sliding = br.tabHighlightW();
    assert(w0 != w1 && sliding > std::min(w0, w1) && sliding < std::max(w0, w1)); // the highlight's width eases with its place
    r.settle();
    assert(br.tab() == arstro::solaris_ui::Browser::kPresets && br.tabHighlightW() == w1);
    int warm = -1;
    for (int i = 0; i < br.rowCount(); ++i)
        if (br.row(i).kind == "preset" && br.row(i).label == "Warm") warm = i;
    // R-PRESET-4: Init first under the type's header, then the rest
    assert(warm >= 2 && br.row(warm - 2).kind == "header" && br.row(warm - 1).label == "Init" && br.row(warm).value == "pulsar" && br.row(warm).note == "factory" && br.row(warm).role == "instrument");
    // dragged onto the lanes: a new instrument with its preset, one line
    auto &tl = r.app->project().timeline();
    const artboard::Rect row = world(br, br.rowRect(warm));
    const double x = world(tl, artboard::Rect{tl.beatToX(4.0), 0, 0, 0}).x, y = world(tl, artboard::Rect{0, arstro::solaris_ui::Timeline::kRulerH + 30.0, 0, 0}).y;
    r.drag(cx(row), cy(row), x + 1.0, y, 8);
    r.settle();
    assert(sentLine(r, "clip add --instrument pulsar --preset Warm --at 4 --length 4 --lane new"));
    const std::string dv = r.svc->project()->racks.back().devices[0].id;
    // its window is the standalone Pulsar's (R-UI-25): the nameplate's name opens the deck's browser — a preset there is
    // ONE `preset load`; Save As asks a name in the rename field, ONE `preset save`
    auto &wl = r.app->project().windows();
    wl.openDevice(dv);
    r.settle();
    auto &p = *wl.devicePanel(dv);
    auto *deck = p.pulsarDeck();
    assert(deck && deck->saveRect(1).w > 0.0);
    const artboard::Rect bar = world(p, deck->presetKey(0));
    r.click(bar.x + 40.0, cy(bar));
    r.settle();
    assert(deck->browserOpen());
    int at = -1;
    for (int k = 0; k < deck->categoryCount() && at < 0; ++k)
    {
        r.click(world(p, deck->categoryRect(k)));
        r.frame();
        for (int row = 0; row < deck->categorySize(k); ++row)
            if (deck->presetRowName(row) == "Warm") at = row;
    }
    assert(at >= 0);
    r.click(world(p, deck->presetRowRect(at)));
    r.settle();
    assert(sentLine(r, "preset load " + dv + " \"Warm\"") && deck->presetName() == "Warm" && !deck->browserOpen());
    r.click(world(p, deck->saveRect(1)));
    r.settle();
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "Mine";
    for (int k = 0; k < 8; ++k) r.key(8);                           // the field holds "Warm": erased
    r.app->key(typed);
    r.key(13);
    r.frame();
    r.frame();
    assert(sentLine(r, "preset save " + dv + " \"Mine\""));
    int mine = -1;
    for (int i = 0; i < br.rowCount(); ++i)
        if (br.row(i).kind == "preset" && br.row(i).label == "Mine") mine = i;
    assert(mine >= 0 && br.row(mine).note.empty());
    const double grows = br.rowAlpha(mine);
    assert(grows > 0.0 && grows < 1.0);                              // grown in, not snapped
    r.settle();
    assert(br.rowAlpha(mine) == 1.0);
    pass("presets in the window (R-PRESET-1, -4; R-UI-25): the Presets tab by type, Init first, the factory's marked; dragged onto the lanes, one `clip add --instrument --preset`; Pulsar's window the standalone's — its browser loads a preset in one line, Save As typed one line, the tab growing it in");
}

static void test_templates_in_the_window()
{
    // R-PRESET-2: Home's From template… — the templates in a menu, the factory's marked; one picked, the host asked where,
    // ONE `project new … --template`; File › Save as Template… typed is ONE `template save`; File › New from Template…
    // offers it then
    sltest::Rig r("ui-templates", 1280, 800);
    auto quote = [](const std::string &x) { return x.find_first_of(" \t\"") == std::string::npos ? x : "\"" + x + "\""; }; // App's rule
    const std::filesystem::path shipped = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path() / "templates";
    std::filesystem::remove_all(r.dir + "/templates");
    std::filesystem::create_directories(r.dir + "/templates/factory");
    std::filesystem::copy(shipped, r.dir + "/templates/factory", std::filesystem::copy_options::recursive);
    r.cmd("template list"); // the folders read afresh
    r.settle();
    auto &home = r.app->home();
    auto &menu = r.app->menu();
    std::string where = r.song("From Beat");
    int asked = 0;
    r.app->onPickSongToCreate = [&] { ++asked; r.app->newSongPicked(where); };
    r.click(world(home, home.actionRect(2)));
    r.settle();
    assert(menuItem(r, "Beat  \xC2\xB7 factory") >= 0 && menuItem(r, "Piano Ballad  \xC2\xB7 factory") >= 0);
    r.click(menu.itemRect(menuItem(r, "Beat  \xC2\xB7 factory")));
    r.settle();
    assert(asked == 1 && sentLine(r, "project new " + quote(where + ".slp") + " --template Beat"));
    std::set<std::string> names;
    for (const auto &st : r.svc->model().strips) names.insert(st.name);
    assert(r.svc->model().screen == "project" && names.count("Drums") && names.count("Pad") && r.svc->model().bpm == 124.0);
    // File › Save as Template…, typed
    auto &ms = r.app->project().bar().menus();
    int saveAs = -1, fromT = -1;
    for (int i = 0; i < (int)ms.menu(0).items.size(); ++i)
    {
        if (ms.menu(0).items[(size_t)i].label == "Save as Template\xE2\x80\xA6") saveAs = i;
        if (ms.menu(0).items[(size_t)i].label == "New from Template\xE2\x80\xA6") fromT = i;
    }
    assert(saveAs >= 0 && fromT >= 0 && rowOf(ms, 0, "Export\xE2\x80\xA6") >= 0); // the others still there
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    r.click(world(ms, ms.itemRect(0, saveAs)));
    r.settle();
    assert(menu.isRenaming());
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "My Beat";
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(sentLine(r, "template save \"My Beat\""));
    // File › New from Template… offers it now, unmarked
    where = r.song("Again");
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    r.click(world(ms, ms.itemRect(0, fromT)));
    r.settle();
    assert(menuItem(r, "My Beat") >= 0);
    r.click(menu.itemRect(menuItem(r, "My Beat")));
    r.settle();
    assert(asked == 2 && sentLine(r, "project new " + quote(where + ".slp") + " --template \"My Beat\""));
    // a plain New Song after: no template carried over
    where = r.song("Plain");
    r.app->newSongPicked(where);
    assert(sentLine(r, "project new " + quote(where + ".slp")));
    pass("templates in the window (R-PRESET-2): Home's From template… lists them, the factory's marked; picked, the host asks where and one `project new --template`; File › Save as Template… typed one `template save`; New from Template… offers it; a plain new song carries none");
}

static void test_the_sample_library_in_the_browser()
{
    // R-PRESET-3: a sound's star is ONE `sample favourite` (lit, eased); its menu's Tag… typed is ONE `sample tag`, Remove
    // tag one `sample untag`; under the folders, Search samples… typed is ONE `browse --search` and the list crosses to
    // what it found, back to the folders by its first row; Favourites one `browse --favourites`
    sltest::Rig r("ui-library", 1280, 800);
    std::filesystem::remove(r.dir + "/library");
    r.cmd("folder add " + r.dir);
    r.cmd("project new " + r.song("Lib") + ".slp --bpm 120");
    r.settle();
    auto &b = r.app->project().browser();
    auto &menu = r.app->menu();
    auto quote = [](const std::string &x) { return x.find_first_of(" \t\"") == std::string::npos ? x : "\"" + x + "\""; };
    auto find = [&](const std::string &label) {
        for (int i = 0; i < b.rowCount(); ++i)
            if (b.row(i).label == label) return i;
        return -1;
    };
    r.click(world(b, b.tabRect(0)));
    r.settle();
    r.click(world(b, b.rowRect(0)));                                         // the folder
    r.settle();
    int k = find("808 kick.wav");
    const std::string kick = b.row(k).value;
    assert(k > 0 && b.starRect(k).w > 0 && b.starAmount(kick) == 0.0);
    r.click(world(b, b.starRect(k)));
    r.frame();
    r.frame();
    assert(sentLine(r, "sample favourite " + quote(kick) + " on"));
    const double lighting = b.starAmount(kick);
    assert(lighting > 0.0 && lighting < 1.0);
    r.settle();
    assert(b.starAmount(kick) == 1.0);
    // Tag…, typed
    k = find("808 kick.wav");
    r.click(cx(world(b, b.rowRect(k))) - 40.0, cy(world(b, b.rowRect(k))), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Tag\xE2\x80\xA6")));
    r.settle();
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "punchy";
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(sentLine(r, "sample tag " + quote(kick) + " punchy"));
    bool tagged = false;
    for (const auto &e : r.svc->model().library) tagged |= e.path == kick && e.tags == std::vector<std::string>{"punchy"} && e.favourite;
    assert(tagged);
    // under the folders: a search, typed
    r.click(world(b, b.rowRect(0)));                                         // up
    r.settle();
    const int sr = find("Search samples\xE2\x80\xA6");
    assert(sr >= 1 && b.row(sr).kind == "search");
    r.click(world(b, b.rowRect(sr)));
    r.settle();
    typed.text = "open";
    r.app->key(typed);
    r.key(13);
    r.frame();
    r.frame();
    assert(sentLine(r, "browse --search open") && b.search() == "open");
    r.settle();
    assert(b.row(0).kind == "clearsearch" && find("open hat.wav") > 0 && find("808 kick.wav") < 0);
    // back to the folders by its first row
    r.click(world(b, b.rowRect(0)));
    r.settle();
    assert(b.search().empty() && b.row(0).kind == "folder");
    // the favourites
    r.click(world(b, b.rowRect(find("Favourites"))));
    r.settle();
    assert(sentLine(r, "browse --favourites") && b.row(0).kind == "clearsearch" && b.rowCount() == 2 && b.row(1).value == kick);
    // Remove tag, from its menu there
    r.click(cx(world(b, b.rowRect(1))) - 40.0, cy(world(b, b.rowRect(1))), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Remove Tag \xC2\xB7 punchy")));
    r.settle();
    assert(sentLine(r, "sample untag " + quote(kick) + " punchy"));
    pass("the sample library in the browser (R-PRESET-3): a star one `sample favourite`, lit eased; Tag… typed one `sample tag`; Search samples… typed one `browse --search`, the list crossing to what it found, back by its first row; Favourites one `browse --favourites`; Remove tag one `sample untag`");
}

static void test_a_vca_in_the_dock()
{
    // R-MIX-19 (Round 13, part 3): "+ Line" offers a VCA (one line); a strip's menu "VCA ▸" — the song's VCAs — is one
    // `set <ch>.vca=`; the member's tag fades in, its dB easing as the VCA moves (caught mid-tween); a VCA's card has no
    // pan or route to press, and names whom it moves
    sltest::Rig r("ui-vca", 1280, 800);
    r.cmd("project new " + r.song("Vca") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                // ch_2
    r.settle();
    auto &d = r.app->project().dock();
    auto &menu = r.app->menu();
    const std::string mx = r.svc->model().mixers[0].id;
    r.click(world(d, d.addLineRect()));
    r.settle();
    int vca = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "VCA") vca = i;
    assert(menu.isOpen() && vca == 2);
    r.click(menu.itemRect(vca));
    r.settle();
    assert(sentLine(r, "strip add --kind vca --mixer " + mx));
    std::string v;
    for (const auto &st : r.svc->model().strips)
        if (st.kind == "vca") v = st.id;
    assert(!v.empty());
    // ch_2's menu: VCA ▸ → the VCA, one line
    const artboard::Rect card = world(d, d.cardRect("ch_2"));
    r.click(card.x + 20.0, card.y + 16.0, 2);
    r.settle();
    int sub = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label.rfind("VCA", 0) == 0) sub = i;
    assert(menu.isOpen() && sub >= 0);
    r.click(menu.itemRect(sub));
    r.settle();
    assert(menu.isOpen() && menu.item(0).label == "VCA");
    r.click(menu.itemRect(0));
    r.frame();
    r.frame();
    assert(sentLine(r, "set ch_2.vca=" + v));
    assert(d.vcaAmount("ch_2") > 0.0 && d.vcaAmount("ch_2") < 1.0); // the tag fading in
    r.settle();
    assert(d.vcaAmount("ch_2") == 1.0 && d.vcaDbShown("ch_2") == 0.0);
    // the VCA moved from a shell: the member's tag eases to its dB
    r.cmd("set " + v + ".gain=-6");
    r.frame();
    r.frame();
    const double mid = d.vcaDbShown("ch_2");
    assert(mid < 0.0 && mid > -6.0);
    r.settle();
    assert(d.vcaDbShown("ch_2") == -6.0);
    // the VCA's card: no pan to drag, no route to press — nothing sent
    const size_t before = r.sent.size();
    const artboard::Rect vc = world(d, d.cardRect(v));
    r.drag(vc.x + vc.w * 0.5, vc.y + 176.5, vc.x + vc.w * 0.8, vc.y + 176.5, 6); // where a pan would be (170 … 183 under the card top)
    r.settle();
    assert(r.sent.size() == before);
    for (const auto &st : r.svc->model().strips)
        if (st.id == v) assert(st.members == std::vector<std::string>{"ch_2"});
    std::printf("    the member's VCA tag mid-ease at %.2f dB (to −6)\n", mid);
    pass("a VCA in the dock (R-MIX-19): + Line › VCA one line; a strip's VCA ▸ one `set .vca=`; the member's tag fades in and its dB eases (mid-tween); the VCA's card has no pan or route to press");
}

static void test_per_strip_tools_in_the_dock()
{
    // R-MIX-20 (Round 14, part 3): a strip's menu — Invert Phase, Width ▸, and on a bus Solo-safe — one line each; its
    // card's Ø and width tag, a safe bus's ring on its S, each caught fading in; the master's Mono one line, lit eased
    sltest::Rig r("ui-tools", 1280, 800);
    r.cmd("project new " + r.song("Tools") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                // ch_2
    const std::string mx = r.svc->model().mixers[0].id;
    r.cmd("strip add --kind bus --name Verb --mixer " + mx);               // ch_3, on this page
    r.settle();
    auto &d = r.app->project().dock();
    auto &menu = r.app->menu();
    auto pick = [&](const std::string &card, const std::string &prefix) {
        const artboard::Rect c = world(d, d.cardRect(card));
        r.click(c.x + 20.0, c.y + 16.0, 2);
        r.settle();
        int at = -1;
        for (int i = 0; i < menu.itemCount(); ++i)
            if (menu.item(i).label.rfind(prefix, 0) == 0) at = i;
        assert(menu.isOpen() && at >= 0);
        r.click(menu.itemRect(at));
    };
    pick("ch_2", "Invert Phase");
    r.frame();
    r.frame();
    assert(sentLine(r, "set ch_2.phase=on") && d.phaseAmount("ch_2") > 0.0 && d.phaseAmount("ch_2") < 1.0);
    r.settle();
    assert(d.phaseAmount("ch_2") == 1.0);
    pick("ch_2", "Width");
    r.settle();
    int w150 = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label.rfind("150 %", 0) == 0) w150 = i;
    assert(menu.isOpen() && w150 >= 0);
    r.click(menu.itemRect(w150));
    r.frame();
    r.frame();
    assert(sentLine(r, "set ch_2.width=150") && d.widthAmount("ch_2") > 0.0 && d.widthAmount("ch_2") < 1.0);
    r.settle();
    assert(d.widthAmount("ch_2") == 1.0);
    pick("ch_3", "Solo-safe");
    r.frame();
    r.frame();
    assert(sentLine(r, "set ch_3.soloSafe=true") && d.safeAmount("ch_3") > 0.0 && d.safeAmount("ch_3") < 1.0);
    r.settle();
    assert(d.safeAmount("ch_3") == 1.0);
    // a strip that is not a bus has no Solo-safe
    {
        const artboard::Rect c = world(d, d.cardRect("ch_2"));
        r.click(c.x + 20.0, c.y + 16.0, 2);
        r.settle();
        for (int i = 0; i < menu.itemCount(); ++i) assert(menu.item(i).label.rfind("Solo-safe", 0) != 0);
        r.click(600.0, 250.0); // dismissed as a user does: a click elsewhere
        r.settle();
        assert(!menu.isOpen());
    }
    // the master's Mono: the listener's, one line; lit eased
    r.click(world(d, d.monoRect()));
    r.frame();
    r.frame();
    assert(sentLine(r, "transport mono on") && d.monoAmount() > 0.0 && d.monoAmount() < 1.0);
    r.settle();
    assert(d.monoAmount() == 1.0 && r.svc->model().transport.mono);
    pass("per-strip tools in the dock (R-MIX-20): Invert Phase, Width ▸ and a bus's Solo-safe one line each — Ø, the width tag and the ring caught fading in; the master's Mono one line, lit eased");
}

static void test_versions_from_the_song_bar()
{
    // R-VER (Round 15, part 3): the song bar's version chip says "main"; its menu is the tree and New Version… (cosmo's
    // field: ONE line, opened); the label cross-fades, the ring eases in and the chip's width eases to the name, each
    // caught mid-way; Freeze from the menu, said on the chip; main opened from a shell eases back the same; the tree
    // opens a version in one line
    using arstro::solaris_ui::SongBar;
    sltest::Rig r("ui-versions", 1280, 800);
    r.cmd("project new " + r.song("Versions") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    auto &bar = r.app->project().bar();
    auto &menu = r.app->menu();
    assert(bar.versionLabel() == "main" && bar.versionRing() == 0.0 && bar.versionWidth() > 0.0);
    const double w0 = bar.versionWidth();
    r.click(world(bar, bar.hitRect(SongBar::kVersion)));
    r.settle();
    assert(menu.isOpen() && menu.item(0).label == "main  \xC2\xB7 open" && menuItem(r, "New Version\xE2\x80\xA6") >= 0 && menuItem(r, "Freeze") < 0);
    r.click(menu.itemRect(menuItem(r, "New Version\xE2\x80\xA6")));
    r.settle();
    assert(menu.isRenaming());
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "Radio edit";
    r.app->key(typed);
    r.key(13);
    r.frame();
    r.frame();
    assert(sentLine(r, "version new \"Radio edit\" --open") && r.svc->model().version == "vr_1");
    assert(bar.versionLabel() == "Radio edit" && bar.versionFade() > 0.0 && bar.versionFade() < 1.0);
    assert(bar.versionRing() > 0.0 && bar.versionRing() < 1.0);
    r.frame();
    r.frame();
    const double wMid = bar.versionWidth();
    r.settle();
    assert(bar.versionFade() == 1.0 && bar.versionRing() == 1.0 && bar.versionWidth() > w0);
    assert(wMid > w0 && wMid < bar.versionWidth()); // "Radio edit" is wider than "main": the chip grew, eased

    // on a version, its menu offers what a version can do; Freeze is one line, said on the chip
    r.click(world(bar, bar.hitRect(SongBar::kVersion)));
    r.settle();
    assert(menuItem(r, "    Radio edit  \xC2\xB7 open") >= 0 && menuItem(r, "Rebase") >= 0 && menuItem(r, "Rename\xE2\x80\xA6") >= 0 &&
           menuItem(r, "Delete Version") >= 0);
    r.click(menu.itemRect(menuItem(r, "Freeze")));
    r.frame();
    r.frame();
    assert(sentLine(r, "version freeze vr_1") && bar.versionLabel() == "Radio edit \xC2\xB7 frozen" && bar.versionFade() < 1.0);
    r.settle();

    // main opened from a shell: the same ease, the ring going out
    r.cmd("version open main");
    r.frame();
    r.frame();
    assert(bar.versionLabel() == "main" && bar.versionRing() > 0.0 && bar.versionRing() < 1.0);
    r.settle();
    assert(bar.versionRing() == 0.0);

    // the tree: the version under main, opened by ONE line
    r.click(world(bar, bar.hitRect(SongBar::kVersion)));
    r.settle();
    const int at = menuItem(r, "    Radio edit  \xC2\xB7 frozen");
    assert(at >= 0);
    r.click(menu.itemRect(at));
    r.settle();
    assert(sentLine(r, "version open vr_1") && r.svc->model().version == "vr_1" && bar.versionRing() == 1.0);
    pass("versions from the song bar (R-VER): the chip says main; its menu the tree and New Version… — ONE line, opened; the label cross-fades, the ring and the width ease, caught mid-way; Freeze said on the chip; main from a shell eases back; the tree opens a version");
}

static void test_relink_and_collect_from_the_file_menu()
{
    // R-COLLECT-1 (Round 16, part 2): a song opened with files missing says so; File › Relink… lists them — Locate… is
    // the host's picker, then ONE `project relink <file> --to <picked>`: the found row fades out and the next slides up
    // into its place, each caught mid-way; Search a Folder… is ONE `project relink --folder <dir>`; with nothing missing
    // the card says so and shrinks, eased; File › Collect and Save is ONE line, said
    auto quote = [](const std::string &v) { return v.find_first_of(" \t\"") == std::string::npos && !v.empty() ? v : "\"" + v + "\""; }; // App's
    sltest::Rig r("ui-relink", 1280, 800);
    const std::string lib = r.dir + "/relink-lib", found = r.dir + "/relink-found";
    std::error_code ec;
    std::filesystem::remove_all(lib, ec);
    std::filesystem::remove_all(found, ec);
    std::filesystem::create_directories(lib);
    std::filesystem::create_directories(found + "/deep");
    for (const std::string &f : {lib + "/kick.wav", lib + "/hat.wav", found + "/deep/hat.wav", r.dir + "/relink-new-kick.wav"})
        std::ofstream(f, std::ios::binary) << "RIFF";
    const std::string song = r.song("Relink") + ".slp";
    r.cmd("project new " + song + " --bpm 120");
    r.cmd("clip add --src " + lib + "/kick.wav --at 0");
    r.cmd("clip add --src " + lib + "/hat.wav --at 4");
    r.cmd("project save");
    std::filesystem::remove(lib + "/kick.wav");
    std::filesystem::remove(lib + "/hat.wav");
    r.cmd("project close");
    r.settle();
    r.cmd("project open " + song);
    r.settle();
    assert(contains(r.app->toastText(), "2 files are missing") && contains(r.app->toastText(), "Relink"));
    const auto missing = r.svc->model().missing;
    assert(missing.size() == 2);
    const std::string kick = missing[0].path, hat = missing[1].path;

    auto &ms = r.app->project().bar().menus();
    auto fileItem = [&](const std::string &label) {
        for (int i = 0; i < (int)ms.menu(0).items.size(); ++i)
            if (ms.menu(0).items[(size_t)i].label == label) return i;
        return -1;
    };
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    assert(fileItem("Relink\xE2\x80\xA6") >= 0 && fileItem("Collect and Save") >= 0);
    r.click(world(ms, ms.itemRect(0, fileItem("Relink\xE2\x80\xA6"))));
    r.frame();
    r.frame();
    auto &rl = r.app->relinkSheet();
    assert(sentLine(r, "project files --missing"));                        // asked first: a file may have gone since
    assert(rl.isOpen() && rl.appearAmount() > 0.0 && rl.appearAmount() < 1.0); // it fades in …
    assert(rl.rowCount() == 2 && rl.rowAmount(kick) == 1.0 && rl.rowAmount(hat) == 1.0); // … its rows with it, not one by one
    r.settle();
    const double hatY = rl.rowY(hat), h2 = rl.cardHeight();
    assert(hatY > rl.rowY(kick));

    // Locate… on the kick: the host's picker, then ONE line; its row fades out, the hat slides up into its place
    std::string asked;
    r.app->onPickFile = [&](const std::string &title, std::function<void(const std::string &)> done) {
        asked = title;
        done(r.dir + "/relink-new-kick.wav");
    };
    r.click(rl.locateRect(kick));
    r.frame();
    r.frame();
    assert(asked == "Locate kick.wav" && sentLine(r, "project relink " + quote(kick) + " --to " + quote(r.dir + "/relink-new-kick.wav")));
    assert(rl.rowAmount(kick) > 0.0 && rl.rowAmount(kick) < 1.0);              // fading out where it is
    assert(rl.rowY(hat) < hatY && rl.rowY(hat) > rl.rowY(kick));               // sliding up, not there yet
    assert(rl.cardHeight() < h2 && rl.cardHeight() > h2 - hatY);               // the card shrinking with it, eased
    r.settle();
    assert(rl.rowCount() == 1 && rl.rowAmount(kick) < 0.0 && rl.rowY(hat) == 0.0 && rl.cardHeight() == h2 - hatY);

    // Search a Folder…: the host's folder picker, then ONE line; nothing missing — the card says so
    std::string where;
    r.app->onPickDirectory = [&](const std::string &title, std::function<void(const std::string &)> done) {
        where = title;
        done(found);
    };
    r.click(rl.searchRect());
    r.frame();
    assert(contains(where, "missing") && sentLine(r, "project relink --folder " + quote(found)));
    assert(r.svc->model().missing.empty());
    r.settle();
    assert(rl.rowCount() == 0);
    r.click(rl.doneRect());
    r.settle();
    assert(!rl.isOpen());

    // File › Collect and Save: ONE line, then said
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    r.click(world(ms, ms.itemRect(0, fileItem("Collect and Save"))));
    r.settle();
    assert(sentLine(r, "project collect --save") && contains(r.app->toastText(), "Collected") && !r.svc->model().dirty);
    pass("relink and collect from the File menu (R-COLLECT-1): opened with files missing, said; Relink… lists them — Locate… one line, the found row fading out and the next sliding up, caught mid-way; Search a Folder… one line; nothing missing said; Collect and Save one line, said");
}

static void test_the_video_window()
{
    // R-VIDEO-1 (Round 18, part 2): View › Show Video opens a window (faded in) with the frame at the model's video.time,
    // the host asked only when the time, the file or the box changed — at the box's size; outside the picture's span the
    // words say where the song is, the picture fading out and in over them, the words cross-fading; a jump
    // cross-dissolves, a step does not; playing asks frame after frame; resized, a frame at the new size; none, said;
    // Hide Video, and × relabels the menu
    sltest::Rig r("ui-video", 1280, 800);
    r.cmd("project new " + r.song("Film") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 64");
    r.cmd("video set " + r.dir + "/film.mp4 --offset 1"); // vd_1: ten seconds from 1 s (beat 2)
    r.settle();
    auto &ps = r.app->project();
    auto &ms = ps.bar().menus();
    auto viewItem = [&](const std::string &label) {
        for (int i = 0; i < (int)ms.menu(3).items.size(); ++i)
            if (ms.menu(3).items[(size_t)i].label == label) return i;
        return -1;
    };
    r.click(world(ms, ms.titleRect(3)));
    r.settle();
    assert(viewItem("Show Video") >= 0);
    r.click(world(ms, ms.itemRect(3, viewItem("Show Video"))));
    r.frame();
    r.frame();
    arstro::solaris_ui::FloatWindow *win = ps.windows().window("video");
    assert(win && win->appearAmount() > 0.0 && win->appearAmount() < 1.0); // faded in, not cut
    r.settle();
    arstro::solaris_ui::VideoPanel *vp = ps.windows().videoPanel();
    assert(vp && win->title() == "Video \xE2\x80\x94 film.mp4");
    // before it starts: said, nothing asked of the host
    assert(vp->words() == "Before the picture" && vp->pictureAmount() == 0.0 && r.videoAsks.empty());
    // the time bar at beat 4 (2 s): the picture's second 1 — asked once, at the box's size; the picture fades in
    r.cmd("transport seek 4");
    double mid = -1;
    for (int k = 0; k < 30 && mid < 0; ++k)
    {
        r.frame();
        const double a = vp->pictureAmount();
        if (a > 0.0 && a < 1.0) mid = a;
    }
    r.settle();
    const artboard::Rect box = vp->boxRect();
    assert(mid > 0.0 && vp->pictureAmount() == 1.0 && r.videoAsks.size() == 1);
    assert(r.videoAsks[0].file == r.svc->model().video.path && std::fabs(r.videoAsks[0].t - 1.0) < 1e-9);
    assert(r.videoAsks[0].w == (int)std::lround(box.w) && r.videoAsks[0].h == (int)std::lround(box.h) && std::fabs(vp->frameTime() - 1.0) < 1e-9);
    const artboard::Rect pic = vp->pictureRect(); // letterboxed: 16:9, centred in the box
    assert(std::fabs(pic.w / pic.h - 16.0 / 9.0) < 0.02 && std::fabs(pic.x + pic.w * 0.5 - box.w * 0.5) < 0.5 && std::fabs(pic.y + pic.h * 0.5 - box.h * 0.5) < 0.5);
    // a jump (to beat 12, 6 s: second 5) cross-dissolves; a step (an eighth of a beat) does not
    r.cmd("transport seek 12");
    double dmid = -1;
    for (int k = 0; k < 30 && dmid < 0; ++k)
    {
        r.frame();
        const double d = vp->dissolveAmount();
        if (d > 0.0 && d < 1.0) dmid = d;
    }
    r.settle();
    assert(dmid > 0.0 && vp->dissolveAmount() == 1.0 && std::fabs(vp->frameTime() - 5.0) < 1e-9);
    r.cmd("transport seek 12.125");
    bool stepped = true;
    for (int k = 0; k < 12; ++k)
    {
        r.frame();
        stepped = stepped && vp->dissolveAmount() == 1.0;
    }
    assert(stepped && std::fabs(r.videoAsks.back().t - 5.0625) < 1e-9);
    // nothing changed: nothing asked
    const size_t asked = r.videoAsks.size();
    r.pump(200);
    assert(r.videoAsks.size() == asked);
    // playing: frame after frame, each later than the last
    r.cmd("transport play");
    for (int k = 0; k < 400 && r.videoAsks.size() < asked + 4; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); } // the rig plays at a quarter speed
    r.cmd("transport stop");
    assert(r.videoAsks.size() >= asked + 4);
    for (size_t i = asked + 1; i < r.videoAsks.size(); ++i) assert(r.videoAsks[i].t >= r.videoAsks[i - 1].t);
    // resized by its corner: a frame at the new size
    const artboard::Rect grip = world(*win, win->gripRect());
    r.drag(grip.x + grip.w * 0.5, grip.y + grip.h * 0.5, grip.x + grip.w * 0.5 + 120, grip.y + grip.h * 0.5 + 60);
    r.settle();
    assert(r.videoAsks.back().w == (int)std::lround(vp->boxRect().w) && r.videoAsks.back().w > r.videoAsks[0].w);
    // past its end (beat 30, 15 s): the picture fades out over the words, which cross-fade to "After"
    r.cmd("transport seek 30");
    double out = -1, words = -1;
    for (int k = 0; k < 30 && (out < 0 || words < 0); ++k)
    {
        r.frame();
        if (vp->pictureAmount() > 0.0 && vp->pictureAmount() < 1.0) out = vp->pictureAmount();
        if (vp->wordsAmount() > 0.0 && vp->wordsAmount() < 1.0) words = vp->wordsAmount();
    }
    r.settle();
    assert(out > 0.0 && words > 0.0 && vp->pictureAmount() == 0.0 && vp->words() == "After the picture");
    // none: said
    r.cmd("video remove");
    r.settle();
    assert(vp->words() == "No picture in this song" && win->title() == "Video");
    // Hide Video; reopened, × closes it and the menu says Show again
    r.click(world(ms, ms.titleRect(3)));
    r.settle();
    assert(viewItem("Hide Video") >= 0);
    r.click(world(ms, ms.itemRect(3, viewItem("Hide Video"))));
    r.settle();
    assert(!win->isOpen() && win->appearAmount() == 0.0 && viewItem("Show Video") >= 0);
    r.click(world(ms, ms.titleRect(3)));
    r.settle();
    r.click(world(ms, ms.itemRect(3, viewItem("Show Video"))));
    r.settle();
    assert(win->isOpen() && viewItem("Hide Video") >= 0);
    r.click(world(*win, win->closeRect()));
    r.settle();
    assert(!win->isOpen() && viewItem("Show Video") >= 0);
    pass("the video window (R-VIDEO-1): View › Show Video, faded in; the frame at the model's time, asked of the host once a change, at the box's size, letterboxed; the picture fading over the words — before, after, none; a jump dissolves, a step does not; playing, frame after frame; resized, a frame at the new size; Hide Video and × relabel the menu");
}

static void test_the_video_lane()
{
    // R-VIDEO-1 (Round 18, part 3): the picture's row between the ruler and the lanes — growing in with the lanes sliding
    // down under it; its span the model's beats; thumbnails asked of the host at the model's points, a few a frame, at the
    // row's height, each fading in; dragged, the pointer's with nothing sent, ONE `set vd_1.at=` on release, no jump; a
    // move made elsewhere eased there; removed, the row closing and the lanes sliding back
    sltest::Rig r("ui-video-lane", 1280, 800);
    r.cmd("project new " + r.song("Lane") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 32");
    r.settle();
    auto &tl = r.app->project().timeline();
    using arstro::solaris_ui::Timeline;
    const double row0 = tl.rowRect(0).y;
    assert(tl.videoRowAmount() == 0.0 && tl.top() == Timeline::kRulerH && row0 >= Timeline::kRulerH);
    r.cmd("video set " + r.dir + "/film.mp4 --offset 1"); // beat 2; its ten seconds end on beat 22
    double grow = -1, fadeIn = -1;
    size_t mostAFrame = 0;
    for (int k = 0; k < 40 && (grow < 0 || fadeIn < 0); ++k)
    {
        const size_t before = r.thumbAsks.size();
        r.frame();
        mostAFrame = std::max(mostAFrame, r.thumbAsks.size() - before);
        const double a = tl.videoRowAmount();
        if (a > 0.0 && a < 1.0)
        {
            grow = a;
            assert(std::fabs(tl.rowRect(0).y - (row0 + a * Timeline::kVideoH)) < 1e-6); // the lanes slide with it
        }
        const double f = tl.thumbAmount(0.0);
        if (f > 0.0 && f < 1.0) fadeIn = f;
    }
    r.settle();
    assert(grow > 0.0 && fadeIn > 0.0 && tl.videoRowAmount() == 1.0 && tl.rowRect(0).y == row0 + Timeline::kVideoH);
    assert(mostAFrame >= 1 && mostAFrame <= (size_t)Timeline::kThumbAsksPerFrame); // a few a frame: decodes never stall one
    artboard::Rect sr = tl.videoSpanRect();
    assert(std::fabs(sr.x - tl.beatToX(2.0)) < 1e-6 && std::fabs(sr.right() - tl.beatToX(22.0)) < 1e-6);
    // the thumbnails: at the model's points, the row's height, a few a frame, kept (none asked twice)
    const auto &pts = r.svc->model().video.thumbs;
    assert(pts.size() == 11 && r.thumbAsks.size() >= 3 && tl.thumbsDrawn() == (int)r.thumbAsks.size());
    std::set<long long> seen;
    for (const auto &a : r.thumbAsks)
    {
        bool onPoint = false;
        for (const auto &p : pts) onPoint = onPoint || std::fabs(p.time - a.t) < 1e-9;
        assert(onPoint && a.h == (int)std::lround(Timeline::kVideoH - 2.0 * Timeline::kThumbPad) && seen.insert(std::llround(a.t * 1000)).second);
    }
    // dragged two beats on: the pointer's while held, nothing sent; ONE line on release, and no jump after it
    const artboard::Rect wsr = world(tl, sr);
    const double y = wsr.y + wsr.h * 0.5, x0 = wsr.x + 30.0, dx = 2.0 * tl.pxPerBeat();
    const size_t sent0 = r.sent.size();
    r.drag(x0, y, x0 + dx, y, 8, false);
    assert(tl.videoDragging() && std::fabs(tl.videoAtLive() - 4.0) < 1e-9 && r.sent.size() == sent0);
    assert(std::fabs(tl.videoSpanRect().x - tl.beatToX(4.0)) < 1e-6);
    r.app->pointer(2, x0 + dx, y, 0, r.now);
    r.frame();
    assert(sentLine(r, "set vd_1.at=4") && r.sent.size() == sent0 + 1 && r.svc->model().video.offset == 2.0);
    assert(!tl.videoDragging() && tl.videoAtLive() == 4.0);
    r.frame();
    assert(tl.videoAtLive() == 4.0); // the model's answer is where it was let go: nothing moves
    // moved elsewhere (a shell's offset: 4 s is beat 8): eased there
    r.cmd("set vd_1.offset=4");
    double moving = -1;
    for (int k = 0; k < 30 && moving < 0; ++k)
    {
        r.frame();
        const double a = tl.videoAtLive();
        if (a > 4.0 && a < 8.0) moving = a;
    }
    r.settle();
    assert(moving > 0.0 && tl.videoAtLive() == 8.0);
    // removed: the row closes, the lanes slide back up
    r.cmd("video remove");
    double shut = -1;
    for (int k = 0; k < 30 && shut < 0; ++k)
    {
        r.frame();
        const double a = tl.videoRowAmount();
        if (a > 0.0 && a < 1.0) shut = a;
    }
    r.settle();
    assert(shut > 0.0 && tl.videoRowAmount() == 0.0 && tl.top() == Timeline::kRulerH && tl.rowRect(0).y == row0);
    pass("the video lane (R-VIDEO-1): the picture's row grows in between the ruler and the lanes, which slide with it; its span the model's beats; thumbnails at the model's points, the row's height, asked once, fading in; dragged the pointer's, ONE `set vd_1.at=` on release, no jump; moved elsewhere, eased; removed, closed");
}

namespace
{
    // R-ASSIST-1: sounds the analysis hears — C Am F G a second each (two beats at 120), and a melody (A4 C5 E5)
    void addTone(std::vector<float> &x, int midi, double t0, double t1, double amp, double decay = 1e9)
    {
        const double f = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
        for (long long i = (long long)(t0 * 48000); i < (long long)(t1 * 48000) && i < (long long)x.size(); ++i)
        {
            const double t = (i - t0 * 48000) / 48000;
            x[(size_t)i] += (float)(amp * std::min(1.0, t / 0.005) * std::exp(-t / decay) * std::sin(2 * M_PI * f * t));
        }
    }
    std::vector<float> progressionSound()
    {
        std::vector<float> x((size_t)(4 * 48000), 0.0f);
        const int triads[4][3] = {{60, 64, 67}, {57, 60, 64}, {53, 57, 60}, {55, 59, 62}};
        for (int k = 0; k < 4; ++k)
            for (int m : triads[k]) addTone(x, m, k, k + 1.0, 0.2);
        return x;
    }
    std::vector<float> melodySound()
    {
        std::vector<float> x((size_t)(2.0 * 48000), 0.0f);
        addTone(x, 69, 0.10, 0.55, 0.5, 0.4);
        addTone(x, 72, 0.60, 1.10, 0.5, 0.15);
        addTone(x, 76, 1.20, 1.70, 0.4, 0.4);
        return x;
    }
}

static void test_the_chords_band()
{
    // R-ASSIST-1 (Round 22, part 3): a clip's menu — Detect chords, To MIDI, Separate harmonic / percussive, each ONE line;
    // the chords' band growing in at the ruler's foot with the lanes sliding under it, each chord fading in over its span,
    // named, an accessible; the ruler's menu on the band — a bar inserted slides them, Clear chords fades them out and
    // closes the band, Detect chords hears the whole song
    sltest::rigSounds()["progression.wav"] = progressionSound();
    sltest::rigSounds()["melody.wav"] = melodySound();
    sltest::Rig r("ui-chords", 1280, 800);
    r.cmd("project new " + r.song("Chords") + ".slp --bpm 120");
    r.cmd("clip add --src " + r.dir + "/progression.wav --at 4");
    r.cmd("clip add --src " + r.dir + "/melody.wav --at 16 --lane new");
    r.settle();
    const std::string prog = r.svc->model().clips[0].id, tune = r.svc->model().clips[1].id;
    auto &tl = r.app->project().timeline();
    auto &menu = r.app->menu();
    using arstro::solaris_ui::Timeline;
    const double row0 = tl.rowRect(0).y;
    assert(tl.chordRowAmount() == 0.0 && tl.top() == Timeline::kRulerH && tl.chordRect("cd_1").w == 0.0);
    // the clip's menu: Detect chords — ONE line; the band grows, the lanes slide with it, each chord fades in
    const artboard::Rect cr = world(tl, tl.clipRect(prog));
    r.click(cr.x + 30.0, cy(cr), 2);
    r.settle();
    assert(menuItem(r, "Separate Harmonic / Percussive") >= 0 && menuItem(r, "To MIDI") >= 0 && menuItem(r, "Detect Chords") >= 0);
    r.click(menu.itemRect(menuItem(r, "Detect Chords")));
    double grow = -1, fadeIn = -1;
    for (int k = 0; k < 40 && (grow < 0 || fadeIn < 0); ++k)
    {
        r.frame();
        const double a = tl.chordRowAmount();
        if (a > 0.0 && a < 1.0)
        {
            grow = a;
            assert(std::fabs(tl.rowRect(0).y - (row0 + a * Timeline::kChordH)) < 1e-6); // the lanes slide with it
        }
        const double f = tl.chordAlpha("cd_1");
        if (f > 0.0 && f < 1.0) fadeIn = f;
    }
    r.settle();
    assert(sentLine(r, "chords detect " + prog) && r.svc->model().songChords.size() == 4);
    assert(grow > 0.0 && fadeIn > 0.0 && tl.chordRowAmount() == 1.0 && tl.rowRect(0).y == row0 + Timeline::kChordH && tl.chordAlpha("cd_4") == 1.0);
    const artboard::Rect c1 = tl.chordRect("cd_1");
    assert(std::fabs(c1.x - tl.beatToX(4.0)) < 1e-6 && std::fabs(c1.right() - tl.beatToX(6.0)) < 1e-6 && c1.y >= Timeline::kRulerH && c1.bottom() <= tl.top());
    std::vector<std::string> drawn;
    for (const auto &d : r.wordsOf(tl)) drawn.push_back(d.text);
    for (const char *w : {"CHORDS", "C", "Am", "F", "G"}) assert(std::find(drawn.begin(), drawn.end(), std::string(w)) != drawn.end());
    bool named = false;
    for (const auto &n : r.app->accessibles())
        if (n.key == "chords.cd_2") named = n.name == "Chord Am" && n.role == "listitem" && n.value == "beats 6 to 8";
    assert(named);
    // a picture's row goes under the band, the lanes under both
    r.cmd("video set " + r.dir + "/film.mp4");
    r.settle();
    assert(std::fabs(tl.videoSpanRect().y - (Timeline::kRulerH + Timeline::kChordH + Timeline::kThumbPad)) < 1e-6);
    assert(tl.top() == Timeline::kRulerH + Timeline::kChordH + Timeline::kVideoH && tl.rowRect(0).y == row0 + Timeline::kChordH + Timeline::kVideoH);
    r.cmd("video remove");
    r.settle();
    // the ruler's menu, on the band: a bar inserted at its start — the chords slide there
    const artboard::Rect band = world(tl, artboard::Rect{tl.beatToX(1.0), Timeline::kRulerH + 4.0, 1.0, 1.0});
    r.click(cx(band), cy(band), 2);
    r.settle();
    assert(menuItem(r, "Insert a Bar Here") >= 0 && menuItem(r, "Detect Chords") >= 0 && menuItem(r, "Clear Chords") >= 0);
    r.click(menu.itemRect(menuItem(r, "Insert a Bar Here")));
    double slid = -1;
    for (int k = 0; k < 30 && slid < 0; ++k)
    {
        r.frame();
        const double x = tl.chordRect("cd_1").x;
        if (x > tl.beatToX(4.0) + 0.5 && x < tl.beatToX(8.0) - 0.5) slid = x;
    }
    r.settle();
    assert(sentLine(r, "time insert --at 0 --length 4") && slid > 0.0 && std::fabs(tl.chordRect("cd_1").x - tl.beatToX(8.0)) < 1e-6);
    // Clear chords: each fades out, the band closes, the lanes slide back up
    r.click(cx(band), cy(band), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Clear Chords")));
    double fadeOut = -1, shut = -1;
    for (int k = 0; k < 40 && (fadeOut < 0 || shut < 0); ++k)
    {
        r.frame();
        const double f = tl.chordAlpha("cd_3"), a = tl.chordRowAmount();
        if (f > 0.0 && f < 1.0) fadeOut = f;
        if (a > 0.0 && a < 1.0) shut = a;
    }
    r.settle();
    assert(sentLine(r, "chords clear") && r.svc->model().songChords.empty());
    assert(fadeOut > 0.0 && shut > 0.0 && tl.chordRowAmount() == 0.0 && tl.chordAlpha("cd_3") == 0.0 && tl.rowRect(0).y == row0);
    // the ruler's Detect chords: the whole song's mix — no Clear while there are none
    const artboard::Rect ruler = world(tl, artboard::Rect{tl.beatToX(1.0), Timeline::kMarkH + 4.0, 1.0, 1.0});
    r.click(cx(ruler), cy(ruler), 2);
    r.settle();
    assert(menuItem(r, "Detect Chords") >= 0 && menuItem(r, "Clear Chords") < 0);
    r.click(menu.itemRect(menuItem(r, "Detect Chords")));
    r.settle();
    assert(sentLine(r, "chords detect") && r.svc->model().songChords.size() == 4 && r.svc->model().songChords[0].at == 8.0 && tl.chordRowAmount() == 1.0);
    // the melody's menu: To MIDI — a track of its notes; the progression's: Separate — two clips in its place
    const artboard::Rect mr = world(tl, tl.clipRect(tune));
    r.click(mr.x + 30.0, cy(mr), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "To MIDI")));
    r.settle();
    bool notes = false;
    for (const auto &p : r.svc->model().patterns) notes = notes || (p.name == "melody notes" && p.notes.size() == 3);
    assert(sentLine(r, "clip to-midi " + tune) && notes);
    const artboard::Rect pr = world(tl, tl.clipRect(prog));
    r.click(pr.x + 30.0, cy(pr), 2);
    r.settle();
    r.click(menu.itemRect(menuItem(r, "Separate Harmonic / Percussive")));
    r.settle();
    int halves = 0;
    for (const auto &c : r.svc->model().clips) halves += c.name == "progression harmonic" || c.name == "progression percussive";
    assert(sentLine(r, "clip separate " + prog) && halves == 2);
    for (const auto &c : r.svc->model().clips) assert(c.id != prog);
    sltest::rigSounds().clear();
    pass("the chords' band (R-ASSIST-1): a clip's Detect chords — ONE line; the band grows in at the ruler's foot, the lanes sliding with it; each chord fading in over its span, named, an accessible; a bar inserted slides them; Clear chords fades them out and closes the band; the ruler's Detect chords hears the song; To MIDI and Separate land");
}

static void test_export_with_the_video()
{
    // R-VIDEO-1 (Round 18, part 3): File › Export…'s "With the video" — greyed and inert while the song has no picture; on,
    // the Format is MP4 or MKV, the bit depth, quality and stems grey (eased), and Export… is ONE `render … --video`; off
    // again, the audio format it was left at
    sltest::Rig r("ui-export-video", 1280, 800);
    r.cmd("project new " + r.song("Scored") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    std::string suggested;
    r.app->onPickSave = [&](const std::string &, const std::string &s, std::function<void(const std::string &)> done) {
        suggested = s;
        done(r.dir + "/Scored out" + s.substr(s.rfind('.')));
    };
    auto &ms = r.app->project().bar().menus();
    auto &ex = r.app->exportSheet();
    using ES = arstro::solaris_ui::ExportSheet;
    auto open = [&] {
        r.click(world(ms, ms.titleRect(0)));
        r.settle();
        r.click(world(ms, ms.itemRect(0, rowOf(ms, 0, "Export\xE2\x80\xA6"))));
        r.settle();
        assert(ex.isOpen());
    };
    auto pick = [&](int row, int i) {
        r.click(ex.controlRect(row));
        r.settle();
        assert(ex.comboOpen(row));
        r.click(ex.optionRect(row, i));
        r.settle();
    };
    open();
    assert(!ex.applies(ES::kVideo) && ex.rowAmount(ES::kVideo) == 0.0); // no picture: greyed …
    r.click(ex.controlRect(ES::kVideo));
    r.settle();
    assert(ex.flags() == "--format wav --bits 24");                      // … and inert
    r.key(27);
    r.settle();
    r.cmd("video set " + r.dir + "/score.mp4");
    r.settle();
    open();
    assert(ex.applies(ES::kVideo) && ex.rowAmount(ES::kVideo) == 1.0);
    r.click(ex.controlRect(ES::kVideo));
    r.frame();
    r.frame();
    assert(ex.rowAmount(ES::kBits) > 0.0 && ex.rowAmount(ES::kBits) < 1.0); // greying, eased
    r.settle();
    assert(ex.flags() == "--video" && ex.extension() == ".mp4" && ex.optionCount(ES::kFormat) == 2 && ex.optionLabel(ES::kFormat, 1) == "MKV");
    assert(ex.rowAmount(ES::kBits) == 0.0 && ex.rowAmount(ES::kQuality) == 0.0 && ex.rowAmount(ES::kStems) == 0.0 && ex.rowAmount(ES::kRate) == 1.0);
    pick(ES::kFormat, 1);
    pick(ES::kLoudness, 3);
    assert(ex.flags() == "--video --normalize -14 --ceiling -1" && ex.extension() == ".mkv");
    r.click(ex.exportRect());
    r.settle();
    assert(suggested == "Scored.mkv" && r.sent.back() == "render --out \"" + r.dir + "/Scored out.mkv\" --video --normalize -14 --ceiling -1");
    // off again: the audio format it was left at
    open();
    r.click(ex.controlRect(ES::kVideo));
    r.settle();
    assert(ex.flags() == "--format wav --bits 24 --normalize -14 --ceiling -1" && ex.optionCount(ES::kFormat) == 5);
    r.key(27);
    r.settle();
    pass("Export with the video (R-VIDEO-1): greyed and inert with no picture; on, MP4 or MKV, the bit depth, quality and stems greyed (eased), ONE `render … --video`; off, the audio format it was left at");
}

static void test_conflicts_are_asked_in_a_sheet()
{
    // R-COLLAB-1 (Round 19, part 3): the song's file changed by another window — reloaded, said in a toast; two nodes
    // changed both ways — merged, the Conflicts sheet opening on its own (faded in); Keep Mine and Take Theirs ONE line
    // each, the answered row fading out where it is and the next sliding up; the "all" buttons dimming, eased, with
    // nothing asked; Done; File › Conflicts… reopens it; Keep All Mine ONE line
    sltest::Rig r("ui-sync", 1280, 800);
    const std::string song = r.song("Shared") + ".slp";
    r.cmd("project new " + song + " --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4"); // ch_2
    r.cmd("project save");
    r.settle();
    arstro::solaris::SolarisService b(sltest::fakeHost(r.dir)); // the other window, on the same file
    auto other = [&b](const std::string &line) {
        std::string err;
        const bool ok = b.dispatchText(line, err);
        if (!ok) std::printf("    the other window refused `%s`: %s\n", line.c_str(), err.c_str());
        assert(ok);
    };
    auto gain = [&r]() {
        for (const auto &st : r.svc->model().strips)
            if (st.id == "ch_2") return st.gain;
        return 99.0;
    };
    other("project open " + song);
    // nothing unsaved here: reloaded, said
    other("set ch_2.gain=-6");
    other("project save");
    r.cmd("project sync");
    r.frame();
    assert(contains(r.app->toastText(), "Reloaded") && gain() == -6.0);
    r.settle();
    // the tempo and the strip changed both ways: merged, the sheet opening on its own
    r.cmd("set ch_2.gain=-3");
    r.cmd("set project.bpm=128");
    other("set ch_2.gain=-9");
    other("set project.bpm=140");
    other("project save");
    r.cmd("project sync");
    auto &cs = r.app->conflictsSheet();
    r.frame();
    r.frame();
    assert(cs.isOpen() && cs.appearAmount() > 0.0 && cs.appearAmount() < 1.0 && contains(r.app->toastText(), "2 to answer"));
    r.settle();
    assert(cs.rowCount() == 2 && cs.rowAmount("project:bpm") == 1.0 && cs.rowAmount("ch_2") == 1.0 && cs.allAmount() == 1.0);
    const double second = cs.rowY("ch_2");
    assert(cs.rowY("project:bpm") == 0.0 && second == arstro::solaris_ui::ConflictsSheet::kRowH);
    // what tells them apart: a header field whole; a strip's line, only the fields that differ
    assert(cs.shown("project:bpm", true) == std::vector<std::string>{"bpm = 128.0"} && cs.shown("project:bpm", false) == std::vector<std::string>{"bpm = 140.0"});
    assert(cs.shown("ch_2", true) == std::vector<std::string>{"gain=-3.0"} && cs.shown("ch_2", false) == std::vector<std::string>{"gain=-9.0"});
    // Keep Mine on the tempo: ONE line; its row fades out where it is, the strip's slides up into its place
    r.click(cs.mineRect("project:bpm"));
    r.frame();
    r.frame();
    assert(sentLine(r, "project sync --take mine project:bpm") && r.svc->project()->header.bpm == 128.0);
    assert(cs.rowAmount("project:bpm") > 0.0 && cs.rowAmount("project:bpm") < 1.0 && cs.rowY("ch_2") > 0.0 && cs.rowY("ch_2") < second);
    r.settle();
    assert(cs.rowAmount("project:bpm") == -1.0 && cs.rowY("ch_2") == 0.0);
    // Take Theirs on the strip: ONE line, the gain theirs; nothing asked — the "all" buttons dim, eased
    r.click(cs.theirsRect("ch_2"));
    r.frame();
    r.frame();
    assert(sentLine(r, "project sync --take theirs ch_2") && gain() == -9.0);
    assert(cs.allAmount() < 1.0 && cs.allAmount() > 0.35);
    r.settle();
    assert(cs.rowCount() == 0 && cs.allAmount() == 0.35 && r.svc->model().sync.conflicts.empty());
    r.click(cs.allMineRect()); // with nothing asked, they send nothing
    r.settle();
    assert(r.sent.back() == "project sync --take theirs ch_2");
    r.click(cs.doneRect());
    r.settle();
    assert(!cs.isOpen());
    // another round: File › Conflicts… reopens it; Keep All Mine — ONE line
    r.cmd("set ch_2.gain=-1");
    other("project sync");
    other("set ch_2.gain=-12");
    other("project save");
    r.cmd("project sync");
    r.settle();
    r.click(cs.doneRect());
    r.settle();
    assert(!cs.isOpen() && r.svc->model().sync.conflicts.size() == 1);
    auto &ms = r.app->project().bar().menus();
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    const int item = rowOf(ms, 0, "Conflicts\xE2\x80\xA6");
    assert(item >= 0);
    r.click(world(ms, ms.itemRect(0, item)));
    r.settle();
    assert(cs.isOpen() && cs.rowCount() == 1);
    r.click(cs.allMineRect());
    r.settle();
    assert(sentLine(r, "project sync --take mine") && gain() == -1.0 && cs.rowCount() == 0);
    r.key(27);
    r.settle();
    assert(!cs.isOpen());
    pass("conflicts asked in a sheet (R-COLLAB-1): a reload said; a merge that asks opens the sheet, faded in; Keep Mine / Take Theirs ONE line each, the answered row fading where it is and the next sliding up; the \"all\" buttons dimming, eased, inert with nothing asked; File › Conflicts… reopens it; Keep All Mine ONE line");
}

static void test_the_ui_scale_and_high_contrast()
{
    // R-ACCESS-1 (Round 20, part 1): Settings › Interface — the UI scale and High contrast ONE line each; the shell zooms
    // there (caught mid-way, the logical size the window over the DRAWN scale) and a click lands where it is drawn; the
    // tokens fade to black and white (caught mid-way); and back, eased, from a shell's line
    sltest::Rig r("ui-access", 1280, 800);
    r.cmd("project new " + r.song("Big") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    namespace palette = arstro::solaris_ui::palette;
    using arstro::solaris_ui::SettingsSheet;
    auto phys = [&r](artboard::Rect q) { // the rig clicks in window pixels: a logical place, at the drawn scale
        const double k = r.app->drawnUiScale();
        return artboard::Rect{q.x * k, q.y * k, q.w * k, q.h * k};
    };
    r.app->openSettings();
    r.settle();
    auto &sheet = r.app->settings();
    r.click(sheet.railRect(SettingsSheet::kInterface));
    r.settle();
    // 150 %: ONE line; the shell zooms there, laid out each frame at the scale drawn
    r.click(sheet.controlRect(SettingsSheet::kUiScale));
    r.settle();
    r.click(sheet.optionRect(SettingsSheet::kUiScale, 4));
    r.frame();
    r.frame();
    const double mid = r.app->drawnUiScale();
    assert(sentLine(r, "settings set uiScale=150") && mid > 1.0 && mid < 1.5 && std::fabs(r.app->logicalWidth() - 1280.0 / mid) < 1e-6);
    r.settle();
    assert(r.app->drawnUiScale() == 1.5 && std::fabs(r.app->logicalWidth() - 1280.0 / 1.5) < 1e-6 && std::fabs(r.app->logicalHeight() - 800.0 / 1.5) < 1e-6);
    {
        // DRAWN at the scale: the playhead (a light line — R-UI-2 amended) at 1.5 × its logical place, not at the logical place itself
        r.app->settings().close();
        r.settle();
        auto &tl = r.app->project().timeline();
        const artboard::Rect at = world(tl, artboard::Rect{tl.beatToX(0.0), 120.0, 0.0, 0.0});
        auto redNear = [&r](double x, double y) {
            for (int dx = -1; dx <= 1; ++dx)
            {
                const uint32_t p = r.pixel((int)std::floor(x) + dx, (int)y);
                const int R = (int)((p >> 16) & 0xFF), G = (int)((p >> 8) & 0xFF), B = (int)(p & 0xFF);
                if (R > 90 && std::abs(R - G) <= 14 && std::abs(G - B) <= 14) return true;
            }
            return false;
        };
        assert(redNear(at.x * 1.5, at.y * 1.5) && !redNear(at.x, at.y * 1.5));
        r.app->openSettings();
        r.settle();
        r.click(phys(sheet.railRect(SettingsSheet::kInterface)));
        r.settle();
    }
    const double themedBefore = arstro::solaris_ui::sharedTheme().tab.label.color.r; // the shared theme, built at normal
    // High contrast: ONE line; every token fades toward it
    r.click(phys(sheet.controlRect(SettingsSheet::kContrast)));
    r.frame();
    r.frame();
    const double c = r.app->contrastAmount();
    const double fgMid = palette::foreground().r;
    assert(sentLine(r, "settings set highContrast=on") && c > 0.0 && c < 1.0 && fgMid > 0xDB / 255.0 && fgMid < 1.0);
    r.settle();
    assert(r.app->contrastAmount() == 1.0 && palette::foreground().r == 1.0 && palette::background().r == 0.0 && palette::border().a > 0.4);
    assert(themedBefore < 0.5 && arstro::solaris_ui::sharedTheme().tab.label.color.r > 0.7); // the shared theme (Artboard's widgets) follows
    // a click lands where it is drawn: the File menu's title, at its place in the window
    r.key(27);
    r.settle();
    auto &ms = r.app->project().bar().menus();
    r.click(phys(world(ms, ms.titleRect(0))));
    r.settle();
    assert(ms.openIndex() == 0);
    r.click(phys(artboard::Rect{600.0, 500.0, 0.0, 0.0})); // away: closed
    r.settle();
    // back from a shell: eased the other way
    r.cmd("settings set uiScale=100 highContrast=off");
    r.frame();
    r.frame();
    assert(r.app->drawnUiScale() > 1.0 && r.app->drawnUiScale() < 1.5 && r.app->contrastAmount() > 0.0 && r.app->contrastAmount() < 1.0);
    r.settle();
    assert(r.app->drawnUiScale() == 1.0 && r.app->contrastAmount() == 0.0 && palette::foreground().r == 0xDB / 255.0 && r.app->logicalWidth() == 1280.0);
    pass("the UI scale and high contrast (R-ACCESS-1): Settings › Interface ONE line each; the shell zooms, laid out at the drawn scale, a click landing where it is drawn; the tokens fade to black and white; back from a shell, eased");
}

static void test_the_keyboard_reaches_every_control()
{
    // R-ACCESS-1 (Round 20, part 2): the accessible list — the song bar first, its menus after Settings, a strip's fader
    // with its value; Tab puts the focus on the first control (its ring fading in), Tab and Shift+Tab move it (the ring
    // travelling); Space / Enter are the click a control stands for — ONE line; the arrows step a value — ONE line a
    // step, Shift a tenth; Escape lets go (the ring fading out) and Space is the keymap's again; a modal's controls alone
    sltest::Rig r("ui-keys", 1280, 800);
    r.cmd("project new " + r.song("Keys") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4"); // ch_2, "Pulsar"
    r.settle();
    using arstro::solaris_ui::A11yNode;
    auto find = [&r](const std::string &key) {
        static std::vector<A11yNode> nodes;
        nodes = r.app->accessibles();
        for (const auto &n : nodes)
            if (n.key == key) return &n;
        return (const A11yNode *)nullptr;
    };
    {
        const auto nodes = r.app->accessibles();
        assert(nodes.size() > 12 && nodes[0].key == "bar.home" && nodes[1].key == "menu.File" && nodes[1].role == "menu" && nodes[4].key == "menu.View");
        for (const auto &n : nodes) assert(n.key != "bar.settings"); // R-FAM-1: Settings… is File's
    }
    const A11yNode *fader = find("dock.ch_2.fader");
    assert(fader && fader->role == "slider" && fader->name == "Pulsar fader" && fader->value == "0.0 dB");
    assert(find("bar.tempo")->value == "120 bpm" && find("browser.tab.1")->checked /* no sample folder: Instruments (R-UI-16) */ && find("dock.ch_2.mute")->role == "toggle");
    // Tab: the first control, its ring fading in
    r.key(9);
    r.frame();
    r.frame();
    assert(r.app->focusHeld() && r.app->focusKey() == "bar.home" && r.app->focusAmount() > 0.0 && r.app->focusAmount() < 1.0);
    r.settle();
    const artboard::Rect home = find("bar.home")->bounds, settings = find("menu.File")->bounds;
    assert(std::fabs(r.app->focusRing().x - home.x) < 1e-6 && std::fabs(r.app->focusRing().w - home.w) < 1e-6);
    // Tab: the next, the ring travelling there; Shift+Tab back
    r.key(9);
    r.frame();
    r.frame();
    const double rx = r.app->focusRing().x;
    assert(r.app->focusKey() == "menu.File" && rx > home.x && rx < settings.x);
    r.settle();
    r.key(9, false, true);
    r.settle();
    assert(r.app->focusKey() == "bar.home");
    // to Play: Space is its click — ONE line
    for (int i = 0; i < 20 && r.app->focusKey() != "bar.play"; ++i) r.key(9);
    assert(r.app->focusKey() == "bar.play");
    const size_t before = r.sent.size();
    r.key(32);
    r.settle();
    assert(r.sent.size() == before + 1 && r.sent.back() == "transport play" && r.svc->model().transport.playing);
    r.key(32); // the same control, now Stop: its click again
    r.settle();
    assert(!r.svc->model().transport.playing);
    // to the fader: the arrows step it — ONE line a step, Shift a tenth
    for (int i = 0; i < 60 && r.app->focusKey() != "dock.ch_2.fader"; ++i) r.key(9);
    assert(r.app->focusKey() == "dock.ch_2.fader");
    r.key(39);
    r.settle();
    assert(r.sent.back() == "set ch_2.gain=0.5");
    r.key(37, false, true);
    r.settle();
    assert(r.sent.back() == "set ch_2.gain=0.4" && find("dock.ch_2.fader")->value == "+0.4 dB");
    // Escape lets go, the ring fading out; Space is the keymap's again (play)
    r.key(27);
    r.frame();
    r.frame();
    assert(!r.app->focusHeld() && r.app->focusAmount() > 0.0 && r.app->focusAmount() < 1.0);
    r.settle();
    assert(r.app->focusAmount() == 0.0);
    r.key(32);
    r.settle();
    assert(r.svc->model().transport.playing);
    r.cmd("transport stop");
    r.settle();
    // a modal's controls alone: Settings — Tab walks its sections and rows; Enter on Interface; a combo stepped
    r.app->openSettings();
    r.settle();
    for (const auto &n : r.app->accessibles()) assert(n.key.rfind("settings.", 0) == 0); // the sheet's alone
    r.key(9);
    assert(r.app->focusKey().rfind("settings.", 0) == 0);
    for (int i = 0; i < 20 && r.app->focusKey() != "settings.section.4"; ++i) r.key(9);
    r.key(13);
    r.settle();
    for (int i = 0; i < 20 && r.app->focusKey() != "settings.uiScale"; ++i) r.key(9);
    assert(r.app->focusKey() == "settings.uiScale");
    r.key(39);
    r.settle();
    assert(r.sent.back() == "settings set uiScale=125" && r.svc->model().settings.uiScale == 125);
    r.key(37);
    r.settle();
    assert(r.sent.back() == "settings set uiScale=100");
    r.key(27); // lets go of the focus …
    r.key(27); // … then the sheet's own Escape closes it
    r.settle();
    assert(!r.app->settings().isOpen());
    pass("the keyboard reaches every control (R-ACCESS-1): the accessible list in reading order, values named; Tab and Shift+Tab move the focus, its ring fading in and travelling; Space / Enter the click a control stands for, ONE line; the arrows a value's step, ONE line, Shift a tenth; Escape lets go and Space plays again; a modal's controls alone");
}

static void test_the_session_view()
{
    // R-LAUNCH-1 (Round 17, part 4): View › Show Session cross-fades the grid into the lanes' place; every gesture is ONE
    // line — an empty cell's menu (the song's patterns) → `slot add`, "+ Scene" → `scene add`, a slot → `launch` (stopped:
    // it plays at once, its fill easing in), a queued slot's pulse fading in and, stopped first, out; ■ → `launch stop`;
    // a scene's ▶ → `launch <sc>`; Back to Arrangement → `launch back`; a slot's Delete → `slot delete`; and back again
    sltest::Rig r("ui-session", 1280, 800);
    r.cmd("project new " + r.song("Session") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                // ch_2, pt_1
    r.cmd("pattern new --name Lead --length 1");                           // pt_2
    r.cmd("scene add Verse");                                              // sc_1
    r.settle();
    auto &ps = r.app->project();
    auto &sv = ps.session();
    auto &ms = ps.bar().menus();
    auto &menu = r.app->menu();
    auto viewItem = [&](const std::string &label) {
        for (int i = 0; i < (int)ms.menu(3).items.size(); ++i)
            if (ms.menu(3).items[(size_t)i].label == label) return i;
        return -1;
    };
    r.click(world(ms, ms.titleRect(3)));
    r.settle();
    assert(viewItem("Show Session") >= 0);
    r.click(world(ms, ms.itemRect(3, viewItem("Show Session"))));
    r.frame();
    r.frame();
    assert(ps.sessionAmount() > 0.0 && ps.sessionAmount() < 1.0);           // cross-fading, not cut
    r.settle();
    assert(ps.sessionAmount() == 1.0);
    // an empty cell: the song's patterns → ONE line
    r.click(world(sv, sv.cellRect("sc_1", "ch_2")));
    r.settle();
    assert(menu.isOpen() && menuItem(r, "Lead") >= 0);
    r.click(menu.itemRect(menuItem(r, "Lead")));
    r.settle();
    assert(sentLine(r, "slot add sc_1 ch_2 --pattern pt_2") && r.svc->model().slots.size() == 1);
    r.click(world(sv, sv.addSceneRect()));
    r.settle();
    assert(sentLine(r, "scene add") && r.svc->model().scenes.size() == 2);
    // the slot, stopped: ONE launch; the transport starts and it plays at once — its fill easing in
    r.click(world(sv, sv.cellRect("sc_1", "ch_2")));
    double mid = -1;
    for (int k = 0; k < 30 && mid < 0; ++k)
    {
        r.frame();
        const double a = sv.playAmount("sl_1");
        if (a > 0.0 && a < 1.0) mid = a;
    }
    assert(sentLine(r, "launch sl_1") && r.svc->model().transport.playing && mid > 0.0);
    r.settle();
    assert(sv.playAmount("sl_1") == 1.0);
    // another slot, launched while playing: queued for the next bar — its pulse fades in; stopped first, it fades out
    r.cmd("slot add sc_2 ch_2 --pattern pt_1");                             // sl_2
    r.settle();
    r.click(world(sv, sv.cellRect("sc_2", "ch_2")));
    r.frame();
    r.frame();
    assert(sentLine(r, "launch sl_2") && sv.queuedAmount("sl_2") > 0.0 && sv.queuedAmount("sl_2") < 1.0);
    r.settle();
    assert(sv.queuedAmount("sl_2") == 1.0 && sv.playAmount("sl_2") == 0.0); // queued, not playing yet …
    assert(sv.playAmount("sl_1") == 1.0);                                   // … the first plays on until its bar
    r.click(world(sv, sv.stopRect("ch_2")));
    r.frame();
    r.frame();
    assert(sentLine(r, "launch stop ch_2") && sv.queuedAmount("sl_2") < 1.0);
    r.settle();
    assert(sv.queuedAmount("sl_2") == 0.0);
    r.click(world(sv, sv.sceneLaunchRect("sc_1")));
    r.settle();
    assert(sentLine(r, "launch sc_1"));
    r.click(world(sv, sv.backRect()));
    r.settle();
    assert(sentLine(r, "launch back"));
    // a slot's menu: Delete
    {
        const artboard::Rect c = world(sv, sv.cellRect("sc_2", "ch_2"));
        r.click(c.x + c.w * 0.5, c.y + c.h * 0.5, 2);
        r.settle();
        assert(menu.isOpen() && menuItem(r, "Delete Slot") >= 0);
        r.click(menu.itemRect(menuItem(r, "Delete Slot")));
        r.settle();
        assert(sentLine(r, "slot delete sl_2") && r.svc->model().slots.size() == 1);
    }
    r.cmd("transport stop");
    r.click(world(ms, ms.titleRect(3)));
    r.settle();
    r.click(world(ms, ms.itemRect(3, viewItem("Show Arrangement"))));
    r.settle();
    assert(ps.sessionAmount() == 0.0);
    pass("the session view (R-LAUNCH-1): View › Session cross-fades in; an empty cell's patterns, + Scene, a slot, ■, a scene's ▶, Back to Arrangement, Delete — ONE line each; a launched slot's fill eases in, a queued one's pulse fades in and out; and back");
}

static void test_a_plugins_device_window()
{
    // R-VST-6 (N26): a plugin's device window — its parameter list (an instrument's too: its face is its own editor),
    // "Editor" where Presets stands sending `device editor` (lit, eased, while its window is open; again, `--close`),
    // and offline a band sliding open under the header — why, and Reload (`device reload`) — the rows pushed with it;
    // each caught mid-tween
    sltest::Rig r("ui-plugin", 1440, 900);
    sltest::rigPluginCrash().clear();
    r.cmd("plugins scan");
    r.cmd("project new " + r.song("Plugin") + ".slp --bpm 120");
    r.cmd("clip add --plugin \"Sweet Pad\" --at 0 --length 4");          // ch_2, dv_1
    r.cmd("device add ch_2 --plugin \"Air Verb\"");                       // dv_2
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openDevice("dv_1");
    r.settle();
    auto &p = *wl.devicePanel("dv_1");
    assert(p.isPlugin() && !p.face() && p.rowCount() == 2 && p.rowParam(0) == "p1" && p.rowParam(1) == "p2");
    r.click(world(p, p.editorRect()));
    r.frame();
    r.frame();
    assert(sentLine(r, "device editor dv_1") && p.editorAmount() > 0.0 && p.editorAmount() < 1.0);
    r.settle();
    assert(p.editorAmount() == 1.0);
    r.click(world(p, p.editorRect()));
    r.settle();
    assert(sentLine(r, "device editor dv_1 --close") && p.editorAmount() == 0.0);
    // it crashes: the band slides open, the rows with it
    const double top0 = p.bodyTop();
    const double row0 = p.rowRect(0).y;
    sltest::rigPluginCrash() = "0123456789ABCDEF0123456789ABCDEF";
    r.frame();
    r.frame();
    r.frame();
    assert(p.offlineAmount() > 0.0 && p.offlineAmount() < 1.0 && p.bodyTop() > top0 && p.bodyTop() < top0 + arstro::solaris_ui::DevicePanel::kOfflineH);
    r.settle();
    assert(p.offlineAmount() == 1.0 && std::fabs(p.bodyTop() - top0 - arstro::solaris_ui::DevicePanel::kOfflineH) < 1e-9);
    assert(p.rowRect(0).y > row0);
    const arstro::solaris::DeviceModel *d = nullptr;
    for (const auto &s : r.svc->model().strips)
        for (const auto &x : s.devices)
            if (x.id == "dv_1") d = &x;
    assert(d && d->offline && d->why == "its process ended (Segmentation fault)");
    // Reload: one line; playing again, the band slides shut
    sltest::rigPluginCrash().clear();
    r.click(world(p, p.reloadRect()));
    r.frame();
    r.frame();
    assert(sentLine(r, "device reload dv_1") && p.offlineAmount() > 0.0 && p.offlineAmount() < 1.0);
    r.settle();
    assert(p.offlineAmount() == 0.0 && p.bodyTop() == top0);
    // an effect plugin: its list too, Remove still there
    wl.openDevice("dv_2");
    r.settle();
    auto &q = *wl.devicePanel("dv_2");
    assert(q.isPlugin() && q.rowCount() == 3 && q.rowParam(0) == "p7");
    pass("a plugin's device window (R-VST-6, N26): its list, Editor sending device editor (lit, eased; again --close), offline a band sliding open with why and Reload (device reload), the rows pushed with it — each caught mid-tween");
}

static void test_midi_learn_in_the_window()
{
    // R-CTRL-1 (N27 part 2): a fader's menu — and a device row's — offers Learn MIDI CC (one line); the song bar's pill
    // eases in saying for what, a click on it cancels (one line) and it eases out; Forget CC <n> where one is mapped;
    // Settings › MIDI lists the mappings — one the song lacks dimmed — × forgets one (one line), its row shrinking out
    sltest::Rig r("ui-learn", 1440, 900);
    r.cmd("project new " + r.song("Learn") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");                 // ch_2, dv_1
    r.settle();
    auto &d = r.app->project().dock();
    auto &bar = r.app->project().bar();
    menuPick(r, world(d, d.faderRect("ch_2")), "Learn MIDI CC");
    r.frame();
    r.frame();
    assert(sentLine(r, "map learn ch_2.gain") && bar.learnAmount() > 0.0 && bar.learnAmount() < 1.0 && bar.learnShown() == "ch_2.gain");
    r.settle();
    assert(bar.learnAmount() == 1.0);
    r.click(bar.hitRect(arstro::solaris_ui::SongBar::kLearn));
    r.frame();
    r.frame();
    assert(sentLine(r, "map learn --cancel") && bar.learnAmount() < 1.0 && bar.learnAmount() > 0.0);
    r.settle();
    assert(bar.learnAmount() == 0.0 && r.svc->model().mapLearning.empty());
    // mapped: Forget CC <n> in its menu — and a device row's menu offers Learn too
    r.cmd("map add 74 ch_2.gain");
    r.settle();
    r.click(world(d, d.faderRect("ch_2")), 2);
    r.settle();
    assert(menuItem(r, "Forget CC 74") >= 0 && menuItem(r, "Learn MIDI CC") >= 0);
    r.click(r.app->menu().itemRect(menuItem(r, "Forget CC 74")));
    r.settle();
    assert(sentLine(r, "map remove 74") && r.svc->model().settings.mappings.empty());
    auto &wl = r.app->project().windows();
    wl.openDevice("dv_1");
    r.settle();
    auto &p = *wl.devicePanel("dv_1");
    p.reveal("volume");
    r.settle();
    menuPick(r, world(*p.lab(), p.lab()->controlRect("volume")), "Learn MIDI CC"); // (the lab face, R-UI-36: its menu carries the shared items)
    assert(sentLine(r, "map learn dv_1.volume"));
    r.cmd("map learn --cancel");
    // Settings › MIDI: the mappings, one inert; × forgets one — its row shrinking out, caught mid-way
    r.cmd("map add 74 ch_2.gain");
    r.cmd("map add 21 dv_1.filter.cutoff");
    r.cmd("project new " + r.song("Learn2") + ".slp --bpm 120");               // dv_1 is not in this song
    r.cmd("clip add --src kick.wav --at 0");                                   // ch_2 is
    r.settle();
    r.app->openSettings();
    r.settle();
    auto &sh = r.app->settings();
    r.click(sh.railRect(arstro::solaris_ui::SettingsSheet::kMidi));
    r.settle();
    const auto &maps = r.svc->model().settings.mappings;
    assert(maps.size() == 2 && !maps[0].inert && maps[1].inert);
    assert(sh.mapRowAmount("74") == 1.0 && sh.mapRowAmount("21") == 1.0);
    r.click(sh.mapRemoveRect(1));
    r.frame();
    r.frame();
    assert(sentLine(r, "map remove 21") && sh.mapRowAmount("21") > 0.0 && sh.mapRowAmount("21") < 1.0);
    r.settle();
    assert(sh.mapRowAmount("21") == 0.0 && sh.mapRowAmount("74") == 1.0);
    pass("MIDI learn in the window (R-CTRL-1): Learn MIDI CC in a fader's and a knob's menu (one line); the song bar's pill eases in, a click cancels, it eases out; Forget CC; Settings › MIDI lists them, one inert, × forgets one, its row shrinking out");
}

static void test_midi_ports_in_settings()
{
    // R-MIDI-4: Settings › MIDI lists the devices plugged in; one click names one, "+ Port" chains another from it; the
    // filter's chips each send ONE line; the range is learnt from two keys; everything eases
    sltest::Rig r("ui-midiports", 1440, 900);
    using arstro::solaris_ui::SettingsSheet;
    using V = arstro::solaris_ui::MidiPortsView;
    r.settle();
    r.app->openSettings();
    r.settle();
    auto &sh = r.app->settings();
    r.click(sh.railRect(SettingsSheet::kMidi));
    r.settle();
    const auto &ports = [&]() -> const std::vector<arstro::solaris::MidiRouteModel> & { return r.svc->model().settings.midiPorts; };
    assert(ports().empty() && sh.midiPortRect(V::kNameDevice, "Keystation 49").w > 0.0);
    r.click(sh.midiPortRect(V::kNameDevice, "Keystation 49"));
    r.frame();
    r.frame();
    assert(sentLine(r, "midi add midi1 --from \"Keystation 49\"") && sh.midiPorts().portAmount("midi1") > 0.0 && sh.midiPorts().portAmount("midi1") < 1.0);
    r.settle();
    assert(ports().size() == 1 && ports()[0].connected && sh.midiPorts().portAmount("midi1") == 1.0);
    assert(sh.midiPortRect(V::kNameDevice, "Keystation 49").w == 0.0); // it has a name now
    // "+ Port": what feeds it is asked first — midi1
    r.click(sh.midiPortRect(V::kAdd));
    r.settle();
    r.click(r.app->menu().itemRect(menuItem(r, "midi1")));
    r.settle();
    assert(sentLine(r, "midi add midi2 --from midi1") && ports().size() == 2 && ports()[1].from == std::vector<std::string>{"midi1"} && ports()[1].connected);
    // renamed: its row stays where it is
    r.click(sh.midiPortRect(V::kName, "midi2"));
    r.settle();
    assert(r.app->menu().isRenaming());
    r.app->menu().onRename("midi10");
    r.app->menu().close();
    r.frame();
    r.frame();
    assert(sentLine(r, "midi set midi2 --name midi10") && sh.midiPorts().portAmount("midi10") == 1.0);
    r.settle();
    // transpose up twice and down once; the keys learnt from two presses; a click while it waits cancels
    r.click(sh.midiPortRect(V::kUp, "midi10"));
    r.settle();
    r.click(sh.midiPortRect(V::kUp, "midi10"));
    r.settle();
    r.click(sh.midiPortRect(V::kDown, "midi10"));
    r.settle();
    assert(ports()[1].transpose == 1);
    r.click(sh.midiPortRect(V::kRange, "midi10"));
    r.settle();
    r.click(r.app->menu().itemRect(menuItem(r, "Learn from two keys\xE2\x80\xA6")));
    r.frame();
    r.frame();
    assert(r.svc->model().midiLearning == "midi10" && sh.midiPorts().learnAmount("midi10") > 0.0 && sh.midiPorts().learnAmount("midi10") < 1.0);
    r.settle();
    r.write(r.dir + "/midi-learning.png");
    r.click(sh.midiPortRect(V::kRange, "midi10"));
    r.settle();
    assert(r.svc->model().midiLearning.empty() && sh.midiPorts().learnAmount("midi10") == 0.0);
    r.click(sh.midiPortRect(V::kRange, "midi10"));
    r.settle();
    r.click(r.app->menu().itemRect(menuItem(r, "Learn from two keys\xE2\x80\xA6")));
    r.settle();
    for (int k : {72, 48}) { sltest::rigKey(0x90, k, 100); sltest::rigKey(0x80, k, 0); r.pump(100.0); }
    r.settle();
    assert(ports()[1].low == 48 && ports()[1].high == 72 && r.svc->model().midiLearning.empty());
    // its piano: a key pressed lights where it arrives (midi10 is fed by midi1), and fades when it is let go
    const auto page = [&](const artboard::Rect &k) { // a key's rect in the window: the piano's own place, and the key's in it
        const artboard::Rect at = sh.midiPortRect(V::kKeys, "midi10"), in = sh.midiPorts().rectOf(V::kKeys, "midi10");
        return artboard::Rect{k.x - in.x + at.x, k.y - in.y + at.y, k.w, k.h};
    };
    assert(sh.midiPorts().keyInRange("midi10", 47) == 0.0 && sh.midiPorts().keyInRange("midi10", 48) == 1.0 && sh.midiPorts().keyInRange("midi10", 73) == 0.0);
    sltest::rigKey(0x90, 60, 100);
    sltest::rigKey(0x90, 40, 100); // outside its range: shown all the same
    r.settle();
    assert(ports()[1].held == (std::vector<int>{40, 60}) && sh.midiPorts().keyHeld("midi10", 60) == 1.0 && sh.midiPorts().keyHeld("midi1", 40) == 1.0);
    r.write(r.dir + "/midi-piano-held.png");
    sltest::rigKey(0x80, 60, 0);
    sltest::rigKey(0x90, 40, 0); // a note-on at no velocity is a key let go
    r.frame();
    r.frame();
    r.frame();
    assert(ports()[1].held.empty() && sh.midiPorts().keyHeld("midi10", 60) > 0.0 && sh.midiPorts().keyHeld("midi10", 60) < 1.0);
    r.settle();
    // dragged across: the range is the pointer's while held, ONE line when it is let go
    const auto foot = [&](int k) { const artboard::Rect q = page(sh.midiPorts().keyRect("midi10", k)); return artboard::Point{cx(q), q.y + q.h - 6.0}; };
    const auto sets = [&] { size_t n = 0; for (const auto &l : r.sent) n += l.rfind("midi set midi10 --low", 0) == 0; return n; };
    const size_t before = sets();
    r.drag(foot(53).x, foot(53).y, foot(64).x, foot(64).y, 8, false);
    assert(sets() == before && sh.midiPorts().keyInRange("midi10", 53) == 1.0 && sh.midiPorts().keyInRange("midi10", 64) == 1.0 && sh.midiPorts().keyInRange("midi10", 65) == 0.0 &&
           sh.midiPorts().keyInRange("midi10", 48) == 0.0);
    assert(sh.midiPorts().keyNamed("midi10", 64) == 1.0 && sh.midiPorts().keyNamed("midi10", 62) == 0.0); // the end under the hand is named, not the one before
    r.write(r.dir + "/midi-piano-drag.png");
    r.app->pointer(2, foot(64).x, foot(64).y, 0, r.now);
    r.settle();
    assert(sets() == before + 1 && sentLine(r, "midi set midi10 --low 53 --high 64") && ports()[1].low == 53 && ports()[1].high == 64);
    // taken by its upper end: the lower stays; let go past the last key it is open there
    const artboard::Rect top = page(sh.midiPorts().keyRect("midi10", 64));
    r.drag(top.x + top.w - 1.0, top.y + top.h - 6.0, foot(108).x + 60.0, foot(108).y);
    r.settle();
    assert(ports()[1].low == 53 && ports()[1].high == 127);
    // a click, and the right button, change nothing; a double-click takes every key
    const size_t was = sets();
    r.click(foot(60).x, foot(60).y);
    r.pump(600.0);
    assert(sets() == was);
    r.click(foot(60).x, foot(60).y);
    r.click(foot(60).x, foot(60).y);
    r.settle();
    assert(ports()[1].low == 0 && ports()[1].high == 127);
    // off, and gone — its row shrinking out
    r.click(sh.midiPortRect(V::kOn, "midi10"));
    r.settle();
    assert(!ports()[1].on);
    r.write(r.dir + "/midi-ports.png");
    r.click(sh.midiPortRect(V::kRemove, "midi10"));
    r.frame();
    r.frame();
    assert(ports().size() == 1 && sh.midiPorts().portAmount("midi10") > 0.0 && sh.midiPorts().portAmount("midi10") < 1.0);
    r.settle();
    assert(sh.midiPorts().portAmount("midi10") == 0.0);
    pass("Settings \xE2\x80\xBA MIDI: the devices plugged in; one click names one midi1, + Port chains midi2 from it, renamed in place; transpose, range learnt from two keys (cancelled by a click), shown and dragged on a piano whose keys light as they are played, on, gone — each ONE line, each row and light eased (R-MIDI-4)");
}

static void test_an_instrument_is_fixed_to_a_port_from_its_menu()
{
    // R-MIDI-5: a track's header and its strip offer "MIDI Input…": the named ports, and the chosen one's keyboard
    sltest::Rig r("ui-midifixed", 1440, 900);
    r.cmd("midi add midi1 --from \"Keystation 49\"");
    r.cmd("midi add midi10 --from midi1 --low C4");
    r.cmd("project new " + r.song("Fixed") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    auto &tl = r.app->project().timeline();
    const std::string ch = r.svc->model().clips[0].track;
    const artboard::Rect head = world(tl, tl.rowRect(0));
    r.click(head.x + 60.0, head.y + 14.0, 2);
    r.settle();
    assert(menuItem(r, "MIDI Input\xE2\x80\xA6") >= 0);
    r.click(r.app->menu().itemRect(menuItem(r, "MIDI Input\xE2\x80\xA6")));
    r.settle();
    assert(menuItem(r, "Always midi1") >= 0 && menuItem(r, "Always midi10") >= 0);
    r.click(r.app->menu().itemRect(menuItem(r, "Always midi10")));
    r.settle();
    assert(sentLine(r, "set " + ch + ".midi=midi10") && r.svc->model().strips[0].id == ch && r.svc->model().strips[0].midi == "midi10");
    assert(tl.trackLabel(r.svc->model().clips[0].lane).rfind("midi10", 0) == 0); // its header says so
    r.write(r.dir + "/fixed.png");
    // and from the mixer, back to the chosen instrument's keyboard
    auto &d = r.app->project().dock();
    r.click(world(d, artboard::Rect{d.cardRect(ch).x, d.cardRect(ch).y + 4.0, d.cardRect(ch).w, 14.0}), 2);
    r.settle();
    r.click(r.app->menu().itemRect(menuItem(r, "MIDI Input\xE2\x80\xA6")));
    r.settle();
    r.click(r.app->menu().itemRect(0));
    r.settle();
    assert(sentLine(r, "set " + ch + ".midi=none") && r.svc->model().strips[0].midi.empty());
    pass("an instrument is fixed to a named MIDI port from its track's and its strip's menu, ONE line; its header names the port (R-MIDI-5)");
}

static void test_live_acoustic()
{
    // R-LIVE-4 … 7: the accepted screen, over the real service
    using LV = arstro::solaris_ui::LiveView;
    sltest::Rig r("live", 1024, 600);
    sltest::acousticSong(r);
    r.settle();
    LV &v = r.app->live();
    auto world = [&](LV::Part p, const std::string &id = std::string()) { return sltest::worldScaled(v, v.rectOf(p, id)); };
    const auto own = [&](const std::string &a) { std::string e; assert(r.svc->dispatchText("get " + a, e)); return std::stod(r.svc->output()); };
    // in: from the View menu, a cross-fade; the song is not touched and not one line is sent
    const int edits = r.svc->model().undoDepth;
    r.sent.clear();
    auto &ms = r.app->project().bar().menus();
    r.click(sltest::world(ms, ms.titleRect(3)));
    r.settle();
    for (int i = 0; i < (int)ms.menu(3).items.size(); ++i)
        if (ms.menu(3).items[(size_t)i].label == "Live Acoustic") { r.click(sltest::world(ms, ms.itemRect(3, i))); break; }
    assert(r.app->liveOn());
    r.pump(130.0);
    assert(r.app->liveAmount() > 0.05 && r.app->liveAmount() < 0.95);
    r.settle();
    r.write(r.dir + "/rest-1024x600.png");
    assert(r.app->liveAmount() == 1.0);
    for (const auto &l : r.sent) assert(l == "assist agents");       // the agent tab asks who is there; nothing else
    assert(r.svc->model().undoDepth == edits);
    // three lines, every target a finger's: 44 px at least
    for (const auto &n : r.app->accessibles())
        if (n.bounds.w < 43.9 || n.bounds.h < 43.9) { std::printf("    %s is %.0f x %.0f\n", n.key.c_str(), n.bounds.w, n.bounds.h); assert(false); }
    assert(world(LV::kLine, "ch_2").w > 0 && world(LV::kLine, "ch_3").w > 0 && world(LV::kLine, "ch_4").w > 0 && world(LV::kLine, "ch_1").w == 0);
    // a pad runs its macro as the finger LANDS; it lights as the scene in force, flashes, and what it moved lights
    r.sent.clear();
    const auto pad = world(LV::kPad, "mc_2");
    r.app->pointer(0, sltest::cx(pad), sltest::cy(pad), 0, r.now);
    assert(r.sent == std::vector<std::string>{"macro run mc_2"});
    r.app->pointer(2, sltest::cx(pad), sltest::cy(pad), 0, r.now + 40.0);
    assert(r.sent.size() == 1);
    r.pump(64.0);
    assert(v.padFlash("mc_2") > 0.3 && v.padFlash("mc_2") < 1.0 && v.padLit("mc_2") > 0.05 && v.padLit("mc_2") < 0.98);
    r.pump(300.0);
    assert(v.hot("dv_2.harmony.send") == 1.0 && v.hot("dv_2.chorus.send") == 1.0 && v.hot("dv_2.delay.send") == 0.0 && own("dv_2.harmony.send") == 0.7);
    assert(v.padLit("mc_2") == 1.0 && v.padLit("mc_1") == 0.0);
    r.write(r.dir + "/chorus-1024x600.png");
    // what a pad says it does: short, each number in its own unit
    std::vector<std::string> says;
    for (const auto &x : arstro::solaris_ui::macroItems(r.svc->model().strips, r.svc->model().scenes, "set dv_2.harmony.send=0.7 dv_1.hammer.hardness=0.3 ch_4.gain=-5; set ch_4.mute=false", true))
        says.push_back(arstro::solaris_ui::shown(x));
    assert((says == std::vector<std::string>{"Harmony 70 %", "Hardness 0.30", "Strings Volume -5 dB", "Strings on"}));
    r.pump(1300.0);
    assert(v.hot("dv_2.harmony.send") == 1.0);                       // two seconds …
    r.pump(700.0);
    assert(v.hot("dv_2.harmony.send") > 0.0 && v.hot("dv_2.harmony.send") < 1.0);
    r.pump(700.0);
    assert(v.hot("dv_2.harmony.send") == 0.0 && !r.app->needsRedraw(r.now)); // … then out, and the window rests
    // the keys 1 … 6; Space plays nothing here
    r.sent.clear();
    r.key('1');
    r.key(32);
    r.key('5');
    assert((r.sent == std::vector<std::string>{"macro run mc_1", "macro run mc_5"}));
    r.settle();
    assert(v.padLit("mc_1") == 1.0 && v.padLit("mc_5") == 1.0 && v.padLit("mc_2") == 0.0);
    // the foot's own key does the same: the pad lights without the window being touched
    sltest::rigKey(0x90, 26, 100);
    r.settle();
    assert(v.padLit("mc_2") == 1.0 && r.sent.size() == 2);
    // a dial follows the hand exactly, and sends its last place
    r.sent.clear();
    const auto dial = world(LV::kKnob, "kn_2");
    r.drag(sltest::cx(dial), sltest::cy(dial), sltest::cx(dial), sltest::cy(dial) - 34.0, 6, false);
    assert(std::fabs(v.turned("kn_2") - 0.5) < 1e-6);
    r.app->pointer(2, sltest::cx(dial), sltest::cy(dial) - 34.0, 0, r.now);
    assert(!r.sent.empty() && r.sent.back() == "set kn_2.value=0.5");
    r.pump(200.0);
    assert(v.hot("dv_2.reverb.send") == 1.0);
    // Mute; a line opened to all its numbers, the others make room
    r.sent.clear();
    r.click(world(LV::kMute, "ch_2"));
    assert(r.sent == std::vector<std::string>{"set ch_2.mute=true"});
    r.click(world(LV::kMute, "ch_2"));
    r.settle();
    const double was = v.openAmount("ch_3"), sibling = v.openAmount("ch_2");
    assert(v.numberShown("dv_2.gate.amount") == 1.0 || v.numberShown("dv_2.gate.amount") == 0.0);
    r.click(world(LV::kLine, "ch_3"));
    r.pump(100.0);
    const double mid = v.openAmount("ch_3");
    r.settle();
    assert(mid > was && mid < v.openAmount("ch_3") && v.openAmount("ch_2") < sibling && v.openAmount("ch_2") >= 56.0 && v.numberShown("dv_2.gate.amount") == 1.0);
    r.write(r.dir + "/open-1024x600.png");
    // a held finger (or a right press) on a number: its menu — unpinned, it goes
    r.sent.clear();
    r.click(world(LV::kNumber, "dv_2.gate.amount"), 2);
    r.pump(300.0);
    bool offered = false;
    for (int i = 0; i < r.app->menu().itemCount(); ++i)
        if (r.app->menu().item(i).label == "Unpin from Live") { offered = true; r.click(r.app->menu().itemRect(i)); break; }
    assert(offered && r.sent == std::vector<std::string>{"pin delete dv_2.gate.amount"});
    r.settle();
    assert(world(LV::kNumber, "dv_2.gate.amount").w == 0.0);
    // the monitor: cross-faded over the agent; a tap on the tab shown folds the panel, and the lines take its place
    r.click(world(LV::kMonitorTab));
    r.pump(80.0);
    assert(v.tabAmount() > 0.05 && v.tabAmount() < 0.95);
    r.settle();
    r.write(r.dir + "/monitor-1024x600.png");
    r.click(world(LV::kMonitorTab));
    r.pump(100.0);
    assert(v.sideAmount() > 0.05 && v.sideAmount() < 0.95);
    r.settle();
    assert(v.sideAmount() == 0.0);
    // Panic is one line, and says it did it
    r.sent.clear();
    r.click(world(LV::kPanic));
    r.pump(200.0);
    assert(r.sent == std::vector<std::string>{"midi panic"} && r.app->toastText() == "All notes off");
    // the mode chip: what is later cannot be chosen; Edit goes back, and the song view is as the song is now
    r.click(world(LV::kMode));
    r.settle();
    r.write(r.dir + "/modes-1024x600.png");
    r.click(world(LV::kMenuRow, "1"));
    r.settle();
    assert(r.app->liveOn() && world(LV::kMenuRow, "3").h >= 44.0);
    r.click(world(LV::kMenuRow, "3"));
    r.pump(100.0);
    assert(!r.app->liveOn() && r.app->liveAmount() > 0.0 && r.app->liveAmount() < 1.0);
    r.settle();
    assert(r.app->liveAmount() == 0.0 && r.app->screen() == "project");
    r.write(r.dir + "/back-1024x600.png");
    pass("Live acoustic (R-LIVE-4/5): the View menu cross-fades it in and edits nothing; every target 44 px; a pad runs as the finger lands, lights as the scene and flashes; what moved lights for two seconds and the window then rests; 1 … 6, a MIDI key; a dial under the hand; Mute; a line opened; unpin from its menu; the monitor; Panic; the modes; Edit goes back");
}

static void test_live_acoustic_on_a_small_screen()
{
    // R-LIVE-7: 800 × 480 — the live screen at its own size, the full window drawn smaller, whole
    using LV = arstro::solaris_ui::LiveView;
    sltest::Rig r("live-small", 800, 480);
    sltest::acousticSong(r);
    r.settle();
    assert(std::fabs(r.app->drawnUiScale() - 0.8) < 1e-9 && r.app->logicalHeight() == 600.0);
    r.write(r.dir + "/full-800x480.png");
    LV &v = r.app->live();
    auto world = [&](LV::Part p, const std::string &id = std::string()) { return sltest::worldScaled(v, v.rectOf(p, id)); };
    r.app->setLive(true);
    r.settle();
    r.settle();
    assert(r.app->drawnUiScale() == 1.0 && r.app->logicalWidth() == 800.0 && v.sideAmount() == 0.0);
    r.write(r.dir + "/rest-800x480.png");
    for (const auto &n : r.app->accessibles())
        if (n.bounds.w < 43.9 || n.bounds.h < 43.9) { std::printf("    %s is %.0f x %.0f\n", n.key.c_str(), n.bounds.w, n.bounds.h); assert(false); }
    // the panel slides over the lines and away; what it covers takes no finger
    const double mute = world(LV::kMute, "ch_2").x;
    r.click(world(LV::kAgentTab));
    r.pump(100.0);
    assert(v.sideAmount() > 0.05 && v.sideAmount() < 0.95);
    r.settle();
    assert(v.sideAmount() == 1.0 && world(LV::kMute, "ch_2").w == 0.0 && v.agent().worldTransform().apply(artboard::Point{0, 0}).x == 500.0 && mute > 700.0);
    r.write(r.dir + "/agent-800x480.png");
    r.click(world(LV::kMonitorTab));
    r.settle();
    r.write(r.dir + "/monitor-800x480.png");
    r.click(world(LV::kMonitorTab));
    r.settle();
    assert(v.sideAmount() == 0.0 && world(LV::kMute, "ch_2").w > 0.0);
    // more macros than a row holds: a second row, reached by a finger — a drag scrolls and runs nothing, a tap still runs
    for (int i = 0; i < 4; ++i) r.cmd("macro add \"More " + std::to_string(i) + "\" --do \"midi panic\"");
    r.settle();
    r.sent.clear();
    const auto pad = world(LV::kPad, "mc_1");
    r.drag(sltest::cx(pad), pad.y + 40.0, sltest::cx(pad), pad.y - 60.0);
    assert(r.sent.empty());
    r.settle();
    r.write(r.dir + "/ten-pads-800x480.png");
    r.click(world(LV::kPad, "mc_7"));
    assert(r.sent == std::vector<std::string>{"macro run mc_7"});
    // a song with nothing prepared still says what to do; closing the song leaves the mode
    r.cmd("project new \"" + r.song("Empty") + "\" --bpm 90");
    r.settle();
    assert(r.app->liveOn());
    r.write(r.dir + "/empty-800x480.png");
    r.cmd("project close");
    r.settle();
    assert(!r.app->liveOn() && r.app->liveAmount() == 0.0 && r.app->screen() == "home");
    pass("Live acoustic at 800 × 480 (R-LIVE-7): drawn at its own size, the full window scaled to fit; 44 px targets; the panel slides over the lines and covers them; ten pads in two rows scrolled by a finger; an empty song; Home leaves the mode");
}

static void test_the_macro_knobs_window()
{
    // R-CTRL-4: "+ Knob" waits for its control at once; "+ Destination…" links a number through menus; the dial turned by
    // hand and by the MIDI control; its destinations with their range; a parameter's own menu; unlinked, deleted
    sltest::Rig r("ui-knobs", 1440, 900);
    using P = arstro::solaris_ui::KnobPanel;
    r.cmd("midi add midi1 --from \"Keystation 49\"");
    r.cmd("project new " + r.song("Show") + ".slp --bpm 120");
    r.cmd("strip add --kind instrument --instrument pulsar --name Keys");
    r.cmd("strip add --kind bus --name Harmony");
    std::string keys, harmony;
    for (const auto &s : r.svc->model().strips)
    {
        if (s.name == "Keys") keys = s.id;
        if (s.name == "Harmony") harmony = s.id;
    }
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openKnobs();
    r.settle();
    auto &p = *wl.knobPanel();
    const auto knobs = [&]() -> const std::vector<arstro::solaris::KnobModel> & { return r.svc->model().knobs; };
    const auto pick = [&](const std::string &label) {
        r.click(r.app->menu().itemRect(menuItem(r, label)));
        r.settle();
    };
    r.write(r.dir + "/knobs-empty.png");
    r.click(world(p, p.rectOf(P::kAdd)));
    r.frame();
    r.frame();
    assert(sentLine(r, "knob add --learn") && knobs().size() == 1);
    const std::string kn = knobs()[0].id;
    assert(p.rowAmount(kn) > 0.0 && p.rowAmount(kn) < 1.0 && r.svc->model().knobLearning == kn);
    r.settle();
    assert(p.learning(kn) == 1.0);
    sltest::rigKey(0xB0, 21, 30);
    r.settle();
    assert(knobs()[0].control == "midi1 \xC2\xB7 CC 21" && p.learning(kn) == 0.0 && knobs()[0].value == 0.0);
    // a destination, from the menus: the harmony's volume — the knob goes to the top, where the fader is
    r.click(world(p, p.rectOf(P::kLinkTo, kn)));
    r.settle();
    pick("Harmony\xE2\x80\xA6");
    r.click(r.app->menu().itemRect(menuItem(r, "Volume")));
    r.frame();
    r.frame();
    const std::string gain = harmony + ".gain";
    assert(sentLine(r, "knob link " + kn + " " + gain) && p.linkAmount(kn, gain) > 0.0 && p.linkAmount(kn, gain) < 1.0);
    r.settle();
    assert(knobs()[0].value == 1.0 && p.turned(kn) == 1.0 && knobs()[0].destinations.size() == 1);
    // … and a parameter of the synth's, through its groups
    r.cmd("knob link " + kn + " dv_1.filter.cutoff");
    r.settle();
    assert(knobs()[0].destinations.size() == 2 && ::arstro::solaris_ui::shown(p.valueText("dv_1.filter.cutoff", 1200.0)) == "1.20 kHz");
    // the dial: it follows the hand at once, its lines are few, the last is where it was let go
    const artboard::Rect d = world(p, p.rectOf(P::kDial, kn));
    const auto sets = [&] { size_t n = 0; for (const auto &l : r.sent) n += l.rfind("set " + kn + ".value=", 0) == 0; return n; };
    r.drag(cx(d), d.y + 20.0, cx(d), d.y + 20.0 + 85.0, 10, false);
    assert(std::fabs(p.turned(kn) - 0.5) < 0.02 && sets() >= 1 && sets() <= 8);
    r.write(r.dir + "/knob-drag.png");
    r.app->pointer(2, cx(d), d.y + 20.0 + 85.0, 0, r.now);
    r.settle();
    assert(std::fabs(knobs()[0].value - 0.5) < 0.02 && std::fabs(p.turned(kn) - knobs()[0].value) < 1e-4);
    // the MIDI control: the dial eases to it
    sltest::rigKey(0xB0, 21, 127);
    r.frame();
    r.frame();
    assert(knobs()[0].value == 1.0 && p.turned(kn) > 0.5 && p.turned(kn) < 1.0);
    r.settle();
    assert(p.turned(kn) == 1.0);
    // an end of its range, typed
    r.click(world(p, p.rectOf(P::kFrom, kn, gain)));
    r.settle();
    artboard::KeyEvent typed;
    typed.type = artboard::KeyEvent::Type::Text;
    typed.text = "-24";
    r.app->key(typed);
    r.key(13);
    r.settle();
    assert(knobs()[0].destinations[0].from == -24.0 && knobs()[0].destinations[0].to == 0.0);
    // renamed; the linked fader says the knob's name; its own menu links and unlinks
    r.cmd("knob set " + kn + " --name Chorus");
    r.settle();
    assert(::arstro::solaris_ui::bindingText(knobs()[0].destinations[0].formula) == "Chorus" && ::arstro::solaris_ui::knobOf("=1 - " + kn + ".value").empty());
    r.write(r.dir + "/knobs.png");
    wl.close("knobs");
    r.settle();
    auto &dock = r.app->project().dock();
    const artboard::Rect pan = world(dock, dock.panRect(keys));
    r.app->pointer(0, cx(pan), cy(pan), 2, r.now);
    r.app->pointer(2, cx(pan), cy(pan), 2, r.now);
    r.settle();
    pick("Macro Knob\xE2\x80\xA6");
    r.write(r.dir + "/knob-menu.png");
    pick("Chorus");
    assert(sentLine(r, "knob link " + kn + " " + keys + ".pan") && knobs()[0].destinations.size() == 3);
    r.app->pointer(0, cx(pan), cy(pan), 2, r.now);
    r.app->pointer(2, cx(pan), cy(pan), 2, r.now);
    r.settle();
    pick("Macro Knob\xE2\x80\xA6");
    pick("Unlink From Chorus");
    assert(sentLine(r, "knob unlink " + kn + " " + keys + ".pan") && knobs()[0].destinations.size() == 2);
    // in the window: let go by its ×, then deleted — each shrinking away
    wl.openKnobs();
    r.settle();
    auto &q = *wl.knobPanel();
    r.click(world(q, q.rectOf(P::kUnlink, kn, gain)));
    r.frame();
    r.frame();
    assert(sentLine(r, "knob unlink " + kn + " " + gain) && q.linkAmount(kn, gain) > 0.0 && q.linkAmount(kn, gain) < 1.0);
    r.settle();
    r.click(world(q, q.rectOf(P::kRemove, kn)));
    r.frame();
    r.frame();
    assert(knobs().empty() && q.rowAmount(kn) > 0.0 && q.rowAmount(kn) < 1.0);
    r.settle();
    pass("the Macro Knobs window: + Knob waits for its control at once; destinations found through menus or from a parameter's own, listed with their range and value; the dial follows the hand and eases to the MIDI control, few lines; an end typed; a linked number says the knob's name; let go and deleted, shrinking away (R-CTRL-4)");
}

static void test_the_macros_window()
{
    // R-CTRL-3: View › Show Macros; "+ Macro" makes one that waits for its key at once; the key pressed becomes its
    // trigger; "+ Do…" turns a channel on (and back at the next press); the key runs it, its row flashing; Record keeps moves
    sltest::Rig r("ui-macros", 1440, 900);
    using P = arstro::solaris_ui::MacroPanel;
    r.cmd("midi add midi1 --from \"Keystation 49\"");
    r.cmd("project new " + r.song("Show") + ".slp --bpm 120");
    r.cmd("clip add --src kick.wav --at 0");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    const std::string drums = r.svc->model().clips[0].track;
    r.cmd("set " + drums + ".name=Drums");
    r.cmd("set " + drums + ".mute=true");
    r.settle();
    auto &wl = r.app->project().windows();
    wl.openMacros();
    r.settle();
    auto &p = *wl.macroPanel();
    const auto macros = [&]() -> const std::vector<arstro::solaris::MacroModel> & { return r.svc->model().macros; };
    const auto muted = [&] {
        for (const auto &s : r.svc->model().strips) if (s.id == drums) return s.mute;
        return false;
    };
    r.click(world(p, p.rectOf(P::kAdd)));
    r.frame();
    r.frame();
    assert(sentLine(r, "macro add --learn") && macros().size() == 1);
    const std::string mc = macros()[0].id;
    assert(p.rowAmount(mc) > 0.0 && p.rowAmount(mc) < 1.0 && r.svc->model().macroLearning == mc);
    r.settle();
    assert(p.learning(mc) == 1.0);
    r.write(r.dir + "/macro-learning.png");
    sltest::rigKey(0x90, 36, 100);
    sltest::rigKey(0x80, 36, 0);
    r.settle();
    assert(macros()[0].trigger == "midi1 \xC2\xB7 C2" && macros()[0].runs == 0 && p.learning(mc) == 0.0);
    // what it does, from the menu
    r.click(world(p, p.rectOf(P::kDo, mc)));
    r.settle();
    r.click(r.app->menu().itemRect(menuItem(r, "Turn a channel on\xE2\x80\xA6")));
    r.settle();
    r.click(r.app->menu().itemRect(menuItem(r, "Drums")));
    r.settle();
    assert(macros()[0].script == "set " + drums + ".mute=false" && macros()[0].again == "set " + drums + ".mute=true" && muted());
    r.click(world(p, p.rectOf(P::kDo, mc)));
    r.settle();
    r.click(r.app->menu().itemRect(menuItem(r, "Transpose a MIDI port\xE2\x80\xA6")));
    r.settle();
    r.click(r.app->menu().itemRect(menuItem(r, "midi1\xE2\x80\xA6")));
    r.settle();
    r.click(r.app->menu().itemRect(menuItem(r, "midi1 +1")));
    r.settle();
    assert(macros()[0].script == "set " + drums + ".mute=false; midi transpose midi1 +1" && macros()[0].again == "set " + drums + ".mute=true; midi transpose midi1 +1");
    assert(::arstro::solaris_ui::shown(p.inWords(macros()[0].script)) == "Drums on  \xC2\xB7  midi1 +1");
    // the key itself: the drums come on, the row flashes; again, they go off
    const auto press = [&] { sltest::rigKey(0x90, 36, 100); sltest::rigKey(0x80, 36, 0); };
    press();
    r.pump(64.0);
    assert(!muted() && macros()[0].engaged && macros()[0].runs == 1 && p.flash(mc) > 0.0 && p.flash(mc) < 1.0);
    r.write(r.dir + "/macro-flash.png");
    r.settle();
    press();
    r.settle();
    assert(muted() && !macros()[0].engaged && r.svc->model().settings.midiPorts[0].shift == 2);
    // Record: a mute clicked in the window becomes a second macro's
    r.cmd("macro add Chorus --port midi1 --cc 20");
    r.settle();
    const std::string m2 = macros()[1].id;
    r.click(world(p, p.rectOf(P::kRecord, m2)));
    r.settle();
    assert(r.svc->model().macroRecording == m2 && p.recording(m2) == 1.0);
    r.cmd("set " + drums + ".gain=-3");
    r.settle();
    r.write(r.dir + "/macro-recording.png");
    r.click(world(p, p.rectOf(P::kRecord, m2)));
    r.settle();
    assert(sentLine(r, "macro record --stop") && macros()[1].script == "set " + drums + ".gain=-3.0" && !macros()[1].again.empty());
    // a second press typed; off; deleted, its row shrinking
    r.click(world(p, p.rectOf(P::kOn, m2)));
    r.settle();
    assert(!macros()[1].on);
    r.write(r.dir + "/macros.png");
    r.click(world(p, p.rectOf(P::kRemove, m2)));
    r.frame();
    r.frame();
    assert(macros().size() == 1 && p.rowAmount(m2) > 0.0 && p.rowAmount(m2) < 1.0);
    r.settle();
    assert(p.rowAmount(m2) == 0.0);
    pass("the Macros window: + Macro waits for its key at once and the key pressed is its trigger; + Do\xE2\x80\xA6 turns a channel on (and off at the next press) and transposes a port; the key runs it, its row flashing; Record keeps a move and what it was; on, deleted — each ONE line, eased (R-CTRL-3)");
}

static void test_a_surface_chosen_in_settings()
{
    // R-CTRL-2 (N28 part 2): Settings › MIDI — the control surface and its port are combos (each choice one `settings
    // set` line); the row's note says whether it is connected — cross-fading to its new text — and why not
    sltest::Rig r("ui-surface", 1440, 900);
    r.cmd("project new " + r.song("Surface") + ".slp --bpm 120");
    r.settle();
    r.app->openSettings();
    r.settle();
    using arstro::solaris_ui::SettingsSheet;
    auto &sh = r.app->settings();
    r.click(sh.railRect(SettingsSheet::kMidi));
    r.settle();
    assert(contains(sh.rowNote(SettingsSheet::kSurface), "Mackie Control or HUI"));
    auto pick = [&](int row, const std::string &label) {
        r.click(sh.controlRect(row));
        r.settle();
        int k = -1;
        for (int i = 0; i < sh.optionCount(row); ++i)
            if (sh.optionLabel(row, i) == label) k = i;
        assert(k >= 0);
        r.click(sh.optionRect(row, k));
    };
    pick(SettingsSheet::kSurface, "Mackie Control");
    r.frame();
    r.frame();
    assert(sentLine(r, "settings set surface=mcu") && sh.surfaceNoteAmount() > 0.0 && sh.surfaceNoteAmount() < 1.0);
    r.settle();
    assert(sh.rowNote(SettingsSheet::kSurface) == "not connected \xE2\x80\x94 no port \xE2\x80\x94 `settings set surfacePort=<port>`");
    pick(SettingsSheet::kSurfacePort, "Keystation 49");
    r.settle();
    assert(sentLine(r, "settings set \"surfacePort=Keystation 49\"") && sh.shownValue(SettingsSheet::kSurfacePort) == "Keystation 49");
    assert(sh.rowNote(SettingsSheet::kSurface) == "connected \xC2\xB7 strips 1\xE2\x80\x93" "8" && r.svc->model().surface.connected); // (a hex escape is greedy)
    pick(SettingsSheet::kSurface, "None");
    r.settle();
    assert(sentLine(r, "settings set surface=none") && !r.svc->model().surface.connected);
    pass("a surface chosen in Settings (R-CTRL-2): Settings › MIDI's Control surface and Surface port combos — one line each; the note says connected (its strips) or why not, cross-fading");
}

static void test_a_strip_freezes_from_its_menu()
{
    // R-PERF-3: the strip's menu — Freeze and Bounce on a strip nothing feeds, Unfreeze on a frozen one, each ONE line;
    // the rack recedes under the FROZEN pill, eased in and out
    sltest::Rig r("ui-freeze", 1280, 800);
    r.cmd("project new " + r.song("Freeze") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4"); // ch_2
    r.cmd("strip add --kind bus --name Verb --mixer mx_1"); // ch_3, beside it, fed by ch_2's send
    r.cmd("send add ch_2 --to ch_3");
    r.settle();
    auto &d = r.app->project().dock();
    auto &menu = r.app->menu();
    auto open = [&](const std::string &ch) {
        const artboard::Rect card = world(d, d.cardRect(ch));
        r.click(card.x + 20.0, card.y + 16.0, 2);
        r.settle();
        assert(menu.isOpen());
    };
    // the bus is fed: neither offered
    open("ch_3");
    assert(menuItem(r, "Freeze") < 0 && menuItem(r, "Bounce to a New Strip") < 0 && menuItem(r, "Unfreeze") < 0);
    r.click(5.0, 790.0); // away: the menu closes (Escape closes only a rename)
    r.settle();
    assert(!menu.isOpen());
    assert(d.frozenAmount("ch_2") == 0.0);
    open("ch_2");
    assert(menuItem(r, "Freeze") >= 0 && menuItem(r, "Bounce to a New Strip") >= 0 && menuItem(r, "Unfreeze") < 0);
    r.click(menu.itemRect(menuItem(r, "Freeze")));
    assert(r.sent.back() == "strip freeze ch_2" && !r.svc->model().strips.empty());
    bool frozen = false;
    for (const auto &st : r.svc->model().strips) frozen |= st.id == "ch_2" && !st.frozen.empty();
    assert(frozen);
    r.frame();
    r.frame();
    const double in = d.frozenAmount("ch_2");
    assert(in > 0.0 && in < 1.0); // it recedes, eased
    r.settle();
    assert(d.frozenAmount("ch_2") == 1.0);
    // frozen: Unfreeze instead of Freeze; Bounce still offered
    open("ch_2");
    assert(menuItem(r, "Unfreeze") >= 0 && menuItem(r, "Freeze") < 0 && menuItem(r, "Bounce to a New Strip") >= 0);
    r.click(menu.itemRect(menuItem(r, "Unfreeze")));
    assert(r.sent.back() == "strip unfreeze ch_2");
    r.frame();
    r.frame();
    const double out = d.frozenAmount("ch_2");
    assert(out > 0.0 && out < 1.0); // it returns, eased
    r.settle();
    assert(d.frozenAmount("ch_2") == 0.0);
    // bounce: a new strip
    const size_t strips = r.svc->model().strips.size();
    open("ch_2");
    r.click(menu.itemRect(menuItem(r, "Bounce to a New Strip")));
    r.settle();
    assert(r.sent.back() == "strip bounce ch_2" && r.svc->model().strips.size() == strips + 1);
    pass("freeze from the mixer (R-PERF-3): Freeze and Bounce on a strip nothing feeds, Unfreeze on a frozen one — one line each; the rack recedes under FROZEN, eased in and out");
}

static void test_settings_puts_a_port_on_a_device()
{
    // R-DEV-1/5, Settings › Audio's PORTS: the open song's ports, each on its device — a click on Phones' field lists the
    // clock and every output; a pick is ONE `settings set port.` line, its field then names the device and its line
    // cross-fades to say where it plays now; a port added grows in, one removed shrinks out — caught mid-ease
    sltest::Rig r("ui-ports", 1280, 800);
    r.cmd("project new " + r.song("Ports") + ".slp --bpm 120");
    r.cmd("port add Phones --dir out");
    r.cmd("devices list");
    r.app->openSettings();
    r.settle();
    auto &st = r.app->settings();
    auto &menu = r.app->menu();
    assert(st.portRowAmount("Main") == 1.0 && st.portRowAmount("Phones") == 1.0);
    assert(st.portDeviceLabel("Phones") == "Clock device" && st.portNote("Phones") == "plays on the clock device");
    assert(st.portFieldRect("Phones").w > 0);
    st.revealRect(st.portFieldRect("Phones")); // under the devices: the page scrolls to it
    r.settle();
    const artboard::Rect f = st.portFieldRect("Phones");
    r.click(f.x + f.w * 0.5, f.y + f.h * 0.5);
    r.settle();
    assert(menu.isOpen() && menu.itemCount() == 4); // the clock, and the rig's three outputs
    assert(menu.item(0).label == "Clock device  \xC2\xB7 now");
    int usb = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Scarlett 2i2 USB") usb = i;
    assert(usb > 0);
    r.click(menu.itemRect(usb));
    assert(r.sent.back() == "settings set port.Phones=usb_interface:0");
    r.frame();
    r.frame();
    const double mid = st.portNoteAmount("Phones");
    assert(mid > 0.0 && mid < 1.0); // its line cross-fading
    r.settle();
    assert(st.portDeviceLabel("Phones") == "Scarlett 2i2 USB" && st.portNoteAmount("Phones") == 1.0);
    assert(st.portNote("Phones") == "plays on Scarlett 2i2 USB from channel 1, held to the clock");
    // playing: Main's line says how the clock is (the rig's quiet device)
    r.cmd("transport play");
    r.settle();
    const std::string playingNote = st.portNote("Main");
    r.cmd("transport stop");
    r.settle();
    assert(playingNote.rfind("the clock \xC2\xB7 ", 0) == 0 && playingNote.find(" ms") != std::string::npos);
    assert(st.portNote("Main") == "plays on the clock device");
    // a port added grows in; undone, it shrinks out
    r.cmd("port add Cue --dir out");
    r.frame();
    r.frame();
    const double in = st.portRowAmount("Cue");
    assert(in > 0.0 && in < 1.0);
    r.settle();
    assert(st.portRowAmount("Cue") == 1.0);
    r.cmd("undo"); // the port gone again
    r.frame();
    r.frame();
    const double out = st.portRowAmount("Cue");
    assert(out > 0.0 && out < 1.0);
    r.settle();
    assert(st.portRowAmount("Cue") == 0.0);
    pass("Settings › Audio's ports (R-DEV-1/5): each port on its device — a pick from the field's list is one `settings set port.` line, the field naming the device, its line cross-fading; a port added grows in, undone shrinks out");
}

static void test_the_cpu_in_the_song_bar()
{
    // R-PERF-1: playing, the song bar's CPU readout catches up with the model's load — caught on the way — and, stopped,
    // eases back to 0 rather than dropping
    sltest::Rig r("ui-cpu", 1440, 900);
    r.cmd("project new " + r.song("Cpu") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 16");
    r.cmd("notes add pt_1 \"C4@0:16 E4@0:16 G4@0:16\"");
    r.settle();
    auto &bar = r.app->project().bar();
    assert(bar.cpuShown() == 0.0 && bar.cpuRect().w > 0.0);
    r.cmd("transport play");
    for (int k = 0; k < 400 && r.svc->model().transport.cpu <= 0.0f; ++k)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        r.frame();
    }
    assert(r.svc->model().transport.cpu > 0.0f);
    r.frame();
    assert(bar.cpuShown() > 0.0 && bar.cpuShown() < r.svc->model().transport.cpu); // on its way up
    r.cmd("transport stop");
    r.frame();
    r.frame();
    assert(bar.cpuShown() > 0.0);                                                    // on its way down
    r.settle();
    assert(bar.cpuShown() == 0.0);
    pass("the CPU in the song bar (R-PERF-1): playing, the readout catches up with the load (caught on its way); stopped, it eases back to 0");
}

namespace
{
    /** The strings a spied frame drew that equal `text`, and the layer alpha each was drawn under. */
    std::vector<double> drawnAt(const sltest::Rig &r, const std::string &text)
    {
        std::vector<double> out;
        for (const auto &d : r.spy.drawn)
            if (d.text == text) out.push_back(d.alpha);
        return out;
    }
}

static void test_the_window_speaks_the_language()
{
    // R-ACCESS-2 (Round 21, part 2): Settings › Interface › Language — ONE line; the window DISSOLVES to it (the old
    // language painted, the new one over it in a layer at the eased amount, linear over 180 ms) — caught mid-way; at rest
    // only the new words, the menus' and the dialogs' too; a node's key the same in any language, its name translated;
    // back from a shell's line the other way, and a switch back mid-way turns round where it is
    using arstro::solaris_ui::SettingsSheet;
    sltest::Rig r("ui-language", 1280, 800);
    r.cmd("project new " + r.song("Words") + ".slp");
    r.settle();
    auto &ms = r.app->project().bar().menus();
    const artboard::Rect editEn = ms.titleRect(1);
    assert(ms.menu(0).title == "File" && r.app->drawnLanguage() == "en");
    r.app->openSettings();
    r.settle();
    auto &st = r.app->settings();
    r.click(st.railRect(SettingsSheet::kInterface));
    r.settle();
    assert(st.optionCount(SettingsSheet::kLanguage) == 4 && st.optionLabel(SettingsSheet::kLanguage, 0) == "Automatic" &&
           st.optionLabel(SettingsSheet::kLanguage, 1) == "English" && st.optionLabel(SettingsSheet::kLanguage, 2) == "Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t" &&
           st.shownValue(SettingsSheet::kLanguage) == "Automatic");
    r.click(st.controlRect(SettingsSheet::kLanguage));
    r.settle();
    r.click(st.optionRect(SettingsSheet::kLanguage, 2));
    assert(sentLine(r, "settings set language=vi") && r.svc->model().settings.language == "vi");
    // the dissolve, a frame at a time: English painted whole, Vietnamese over it at the live amount
    r.spying = true;
    double mid = 0.0;
    for (int i = 0; i < 6 && mid <= 0.0; ++i)
    {
        r.frame();
        mid = r.app->languageAmount();
    }
    assert(mid > 0.0 && mid < 0.5 && r.app->fadingLanguage() == "en" && r.app->drawnLanguage() == "vi");
    const auto en = drawnAt(r, "Settings"), vi = drawnAt(r, "C\xC3\xA0i \xC4\x91\xE1\xBA\xB7t");
    assert(!en.empty() && !vi.empty() && en[0] == 1.0 && std::fabs(vi[0] - mid) < 1e-9);
    // … the menus already the new language's: their hit rectangles are the last pass's (Vietnamese)
    assert(ms.menu(0).title == "T\xE1\xBB\x87p" && ms.titleRect(1).x != editEn.x);
    const double xMid = ms.titleRect(1).x;
    r.settle();
    assert(r.app->languageAmount() == 1.0 && drawnAt(r, "Settings").empty() && drawnAt(r, "C\xC3\xA0i \xC4\x91\xE1\xBA\xB7t").size() >= 1);
    assert(ms.titleRect(1).x == xMid && st.shownValue(SettingsSheet::kLanguage) == "Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t");
    // a combo's choices are words too: Automatic, in Vietnamese, with nothing in the model changed since the switch
    assert(st.optionLabel(SettingsSheet::kLanguage, 0) == "T\xE1\xBB\xB1 \xC4\x91\xE1\xBB\x99ng"); // Tự động
    // a node's key is its identity; its name is said in the language
    bool found = false;
    st.close();
    r.settle();
    for (const auto &n : r.app->accessibles())
        if (n.key == "menu.File") found = n.name == "Menu " "T\xE1\xBB\x87p";
    assert(found);
    pass("Settings › Interface › Language: ONE line; the window dissolves (English whole, Vietnamese over it at the live amount — caught), the menus' rectangles already the new words'; a node's key the same, its name Vietnamese");
    // back from a shell — the other way; and turned round mid-way, from where it is
    r.cmd("settings set language=en");
    double back = 0.0;
    for (int i = 0; i < 6 && back <= 0.0; ++i)
    {
        r.frame();
        back = r.app->languageAmount();
    }
    assert(back > 0.0 && back < 1.0 && r.app->fadingLanguage() == "vi" && r.app->drawnLanguage() == "en");
    r.frame();
    const double before = r.app->languageAmount();
    r.cmd("settings set language=vi");
    r.frame();
    assert(r.app->drawnLanguage() == "vi" && r.app->fadingLanguage() == "en");
    assert(std::fabs(r.app->languageAmount() - (1.0 - before)) < 1e-9); // the same mixture of the two: no jump
    r.frame();
    assert(std::fabs(r.app->languageAmount() - (1.0 - before) - sltest::Rig::kFrameMs / arstro::solaris_ui::App::kLanguageDissolveMs) < 1e-6); // … and on at the same rate
    r.settle();
    assert(r.app->languageAmount() == 1.0 && drawnAt(r, "Settings").empty());
    pass("… back to English from a shell's line, dissolving the other way; a switch back mid-way turns round where it is");
}

namespace
{
    /** What the model publishes — the user's data, the service's and the registry's words — shown as it is. */
    std::vector<std::string> modelWords(const arstro::solaris::AppModel &m)
    {
        std::vector<std::string> v = {m.projectName, "main"};
        for (const auto &d : m.devices) v.push_back(d.name);
        for (const auto &d : m.midiDevices) v.push_back(d.name);
        for (const auto &p : m.plugins) { v.push_back(p.name); v.push_back(p.vendor); } // another maker's names (R-VST-6), as they are
        for (const auto &l : m.settings.languages) v.push_back(l.name);
        for (const auto &k : m.settings.keys)
        {
            v.push_back(k.label);
            v.push_back(k.area);
            for (const auto &c : k.keys) v.push_back(c);
        }
        for (const auto &x : m.versions) v.push_back(x.name);
        for (const auto &x : m.strips) v.push_back(x.name);
        for (const auto &x : m.lanes) v.push_back(x.name);
        for (const auto &x : m.ports) v.push_back(x.name);
        for (const auto &x : m.history) v.push_back(x.label);
        for (const auto &x : m.templates) v.push_back(x.name);
        for (const auto &x : m.recents) { v.push_back(x.name); v.push_back(x.path); }
        for (const auto &f : m.settings.folders) v.push_back(f);
        for (const auto &x : m.clips) { v.push_back(x.name); v.push_back(x.id); }
        for (const auto &x : m.patterns) { v.push_back(x.name); v.push_back(x.id); }
        for (const auto &x : m.markers) { v.push_back(x.name); v.push_back(x.id); }
        for (const auto &x : m.songChords) { v.push_back(x.name); v.push_back(x.id); } // R-ASSIST-1: a chord's name is the song's
        for (const auto &x : m.automations) { v.push_back(x.name); v.push_back(x.id); for (const auto &u : x.usedBy) v.push_back(u); }
        for (const auto &x : m.groups) { v.push_back(x.name); v.push_back(x.id); }
        for (const auto &x : m.scenes) { v.push_back(x.name); v.push_back(x.id); }
        for (const auto &x : m.tempos) v.push_back(x.id);
        for (const auto &x : m.lanes) v.push_back(x.id);
        for (const auto &x : m.strips) v.push_back(x.id);
        for (const auto &x : m.deviceTypes) v.push_back(x.label); // the registry's words — a type's, its parameters', their choices, its groups'
        auto device = [&v](const arstro::solaris::DeviceModel &d) {
            v.push_back(d.label);
            v.push_back(d.id);
            v.push_back(d.type);
            for (const auto &p : d.params)
            {
                v.push_back(p.label);
                v.push_back(p.name);
                v.push_back(p.unit);
                for (const auto &c : p.choices) v.push_back(c);
            }
            for (const auto &g : d.groups) { v.push_back(g.label); v.push_back(g.page); } // a page's name is the registry's too (REQ-device-13)
            for (const auto &p : d.params) v.push_back(p.name.substr(0, p.name.find('.'))); // a group's prefix, as a face titles it
        };
        for (const auto &x : m.mixers) { v.push_back(x.name); v.push_back(x.id); }
        for (const auto &x : m.strips)
            for (const auto &d : x.devices) device(d);
        for (const auto &d : m.masterDevices) device(d);
        for (const auto &x : m.presets) v.push_back(x.name);
        return v;
    }

    /** The strings drawn that are neither the table's (bracketed in en-XA — to the end when ellipsized) nor data nor a
     *  name no language translates; each said, and counted. */
    int untranslated(const std::vector<sltest::Drawn> &drawn, std::vector<std::string> data, const char *where)
    {
        // a widget painted shows the table's words — none would pass any check vacuously
        bool table = drawn.size() == 1; // a single name may be data alone
        for (const auto &d : drawn) table |= d.text.find('[') != std::string::npos;
        if (!table) { std::printf("    %s: drew nothing from the table\n", where); return 1; }
        static const char *kNames[] = {"solaris", "v" SOLARIS_VERSION, "bpm", "kHz", "dBTP", "dB", "ms", "LUFS", "kbps", "ppm", "PulseAudio", "PipeWire",
                                       "Mackie Control", "HUI", "WAV", "FLAC", "MP3", "Ogg Vorbis", "Opus", "MP4", "MKV", "Ctrl", "Shift", "Alt",
                                       ".wav", ".flac", ".mp3", ".ogg", ".opus", ".mp4", ".mkv", "ITU-R BS.1770-4"};
        for (size_t i = 0, n = data.size(); i < n; ++i) data.push_back(arstro::solaris_strings::upper(data[i])); // a micro-label's data, uppercased
        for (const char *n : kNames) data.push_back(n);
        std::sort(data.begin(), data.end(), [](const std::string &a, const std::string &b) { return a.size() > b.size(); }); // the longest first
        int bad = 0;
        for (const auto &d : drawn)
        {
            // data ellipsized to its room ("Basic…" of "Pulsar") is still the data
            const std::string kEllipsis = "\xE2\x80\xA6";
            if (d.text.size() > kEllipsis.size() && d.text.compare(d.text.size() - kEllipsis.size(), kEllipsis.size(), kEllipsis) == 0)
            {
                const std::string head = d.text.substr(0, d.text.size() - kEllipsis.size());
                bool cut = false;
                for (const auto &w : data) cut |= !head.empty() && w.compare(0, head.size(), head) == 0;
                if (cut) continue;
            }
            std::string rest;
            for (size_t i = 0, depth = 0; i < d.text.size(); ++i) // the table's words: "[" … "]", nested, or to the end when ellipsized
            {
                if (d.text[i] == '[') ++depth;
                else if (d.text[i] == ']' && depth > 0) --depth;
                else if (depth == 0) rest += d.text[i];
            }
            for (const auto &w : data)
                for (size_t at; !w.empty() && (at = rest.find(w)) != std::string::npos;) rest.erase(at, w.size());
            bool letter = false;
            for (size_t i = 0; i < rest.size(); ++i)
                if (std::isalpha((unsigned char)rest[i]) && !(rest.size() == 1 || (i + 1 < rest.size() && rest[i + 1] == ')') || (i > 0 && rest[i - 1] == '+') ||
                                                              (i > 0 && std::isdigit((unsigned char)rest[i - 1]) && (i + 1 == rest.size() || !std::isalpha((unsigned char)rest[i + 1]))) ||
                                                              (i + 1 < rest.size() && (std::isdigit((unsigned char)rest[i + 1]) || rest[i + 1] == '#') && (i == 0 || !std::isalpha((unsigned char)rest[i - 1])))))
                    letter = true; // a key's single letter ("Ctrl+S") is a key, a number's ("10k") its unit, a note's ("C5") its name — not words
            if (letter)
            {
                std::printf("    %s: not from the table: \"%s\"\n", where, d.text.c_str());
                ++bad;
            }
        }
        return bad;
    }
}

static void test_every_word_the_shell_draws_is_from_the_table()
{
    // R-ACCESS-2 (Round 21, part 2): in the pseudo-language every string the shell draws is the table's — Home, the song
    // bar and each of its menus, the version menu, Settings (every page, a combo's list open), Export, Relink,
    // Conflicts, a confirm dialog, the history's card — but the data the model publishes and the names no language
    // translates; the toasts the window composes and the accessible names likewise
    sltest::Rig r("ui-pseudo", 1440, 900);
    r.cmd("settings set language=en-XA");
    r.cmd("project new " + r.song("Words") + ".slp");
    r.cmd("strip add --kind bus");
    r.cmd("project save");
    r.cmd("project close");
    r.settle();
    assert(r.app->drawnLanguage() == "en-XA");
    int bad = untranslated(r.wordsOf(r.app->home()), modelWords(r.svc->model()), "home");
    for (const auto &n : r.app->accessibles())
        bad += untranslated({sltest::Drawn{n.name, 0, 0, 1}}, modelWords(r.svc->model()), "home's names");
    r.cmd("project open " + r.song("Words") + ".slp");
    r.settle();
    auto &bar = r.app->project().bar();
    auto &ms = bar.menus();
    bad += untranslated(r.wordsOf(bar), modelWords(r.svc->model()), "the song bar");
    for (int i = 0; i < ms.menuCount(); ++i)
    {
        r.click(world(ms, ms.titleRect(i)));
        r.settle();
        if (ms.openIndex() != i) std::printf("    menu %d did not open (open: %d)\n", i, ms.openIndex());
        assert(ms.openIndex() == i);
        bad += untranslated(r.wordsOf(bar), modelWords(r.svc->model()), "a menu");
        for (const auto &n : r.app->accessibles())
            bad += untranslated({sltest::Drawn{n.name, 0, 0, 1}}, modelWords(r.svc->model()), "a menu's names");
        if (i == 0) // a toast the window composes: File › Collect and Save
        {
            assert(r.app->activateNode("menu.File.7")); // Collect and Save: row 7, a rule counted (R-FAM-1)
            r.settle();
            const std::string toast = r.app->toastText();
            assert(sentLine(r, "project collect --save") && toast.front() == '[' && toast.back() == ']');
            continue;
        }
        ms.close();
        r.settle();
    }
    r.cmd("version new \"Radio edit\" --open");
    r.settle();
    for (const auto &n : r.app->accessibles())
        if (n.key == "bar.version") r.click(n.bounds);
    r.settle();
    assert(r.app->menu().isOpen());
    bad += untranslated(r.wordsOf(r.app->menu()), modelWords(r.svc->model()), "the version menu");
    r.app->menu().close();
    r.settle();
    auto &st = r.app->settings();
    r.app->openSettings();
    r.settle();
    for (int sec = 0; sec < arstro::solaris_ui::SettingsSheet::kSections; ++sec)
    {
        st.showSection(sec);
        r.settle();
        bad += untranslated(r.wordsOf(st), modelWords(r.svc->model()), arstro::solaris_ui::SettingsSheet::sectionTitle(sec));
        for (const auto &n : r.app->accessibles())
        {
            bad += untranslated({sltest::Drawn{n.name, 0, 0, 1}}, modelWords(r.svc->model()), "Settings' names");
            if (!n.value.empty()) bad += untranslated({sltest::Drawn{n.value, 0, 0, 1}}, modelWords(r.svc->model()), "Settings' values");
        }
    }
    st.showSection(arstro::solaris_ui::SettingsSheet::kAudio);
    r.settle();
    r.click(st.controlRect(arstro::solaris_ui::SettingsSheet::kOutput));
    r.settle();
    assert(st.comboOpen(arstro::solaris_ui::SettingsSheet::kOutput));
    bad += untranslated(r.wordsOf(st), modelWords(r.svc->model()), "a combo's list");
    st.close();
    r.settle();
    r.app->exportSheet().show(r.svc->model());
    r.settle();
    bad += untranslated(r.wordsOf(r.app->exportSheet()), modelWords(r.svc->model()), "Export");
    r.app->exportSheet().close();
    r.app->relinkSheet().show(r.svc->model());
    r.settle();
    bad += untranslated(r.wordsOf(r.app->relinkSheet()), modelWords(r.svc->model()), "Relink");
    r.app->relinkSheet().close();
    r.app->conflictsSheet().show(r.svc->model());
    r.settle();
    bad += untranslated(r.wordsOf(r.app->conflictsSheet()), modelWords(r.svc->model()), "Conflicts");
    r.app->conflictsSheet().close();
    r.settle();
    r.app->openHistory();
    r.settle();
    bad += untranslated(r.wordsOf(r.app->historyView()), modelWords(r.svc->model()), "the history");
    r.app->historyView().hide();
    r.cmd("strip add --kind bus"); // unsaved: Home asks
    r.settle();
    r.app->requestHome();
    r.settle();
    assert(r.app->confirm().isOpen());
    bad += untranslated(r.wordsOf(r.app->confirm()), modelWords(r.svc->model()), "a confirm dialog");
    assert(bad == 0);
    pass("in en-XA every word the shell draws is the table's — Home, the song bar and its menus, the version menu, every Settings page and a combo's list, Export, Relink, Conflicts, the history, a dialog, a toast, the accessible names — the model's data and the names no language has kept as they are");
}

static void test_every_word_the_lanes_draw_is_from_the_table()
{
    // R-ACCESS-2 (Round 21, part 3): in the pseudo-language every string the lanes' side draws is the table's — the
    // browser's four tabs, the lanes (an instrument's track, a sample's lane, a group, an automation, a take), the ruler
    // and its markers and tempo, the session grid — and every menu they open (a lane's, a clip's, the ruler's, a
    // marker's, a tempo's, an empty track's); the model's data kept as it is; their accessible names likewise
    sltest::Rig r("ui-pseudo-lanes", 1440, 900);
    r.cmd("settings set language=en-XA");
    r.cmd("project new " + r.song("Lanes") + ".slp");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.cmd("clip add --src tone.wav --at 4 --length 4");
    r.cmd("marker add Intro --at 0 --length 4");
    r.cmd("tempo add --at 8 --bpm 140");
    std::string inst;
    for (const auto &st : r.svc->model().strips)
        if (st.kind == "instrument") inst = st.id;
    r.cmd("auto create " + inst + ".gain");
    r.cmd("scene add Verse");
    sltest::rigSounds()["progression.wav"] = progressionSound(); // R-ASSIST-1: the chords' band, and its words
    r.cmd("clip add --src progression.wav --at 8 --lane new");
    r.cmd("chords detect " + r.svc->model().clips.back().id);
    r.settle();
    assert(!r.svc->model().songChords.empty());
    auto &ps = r.app->project();
    auto &tl = ps.timeline();
    auto words = [&] { return modelWords(r.svc->model()); };
    int bad = 0;
    for (int tab = 0; tab < 4; ++tab)
    {
        ps.browser().setTab(tab);
        r.settle();
        bad += untranslated(r.wordsOf(ps.browser()), words(), "the browser");
    }
    bad += untranslated(r.wordsOf(tl), words(), "the lanes");
    for (const auto &n : r.app->accessibles())
        if (n.key.rfind("lanes.", 0) == 0 || n.key.rfind("browser.", 0) == 0 || n.key.rfind("chords.", 0) == 0)
        {
            bad += untranslated({sltest::Drawn{n.name, 0, 0, 1}}, words(), "a lane's or a row's name");
            if (!n.value.empty()) bad += untranslated({sltest::Drawn{n.value, 0, 0, 1}}, words(), "a lane's or a row's value");
        }
    // the menus the lanes open, each by a right-click where it is
    auto menuAt = [&](const artboard::Rect &at, const char *where) {
        r.click(at.x + 4.0, at.y + at.h * 0.5, 2);
        r.settle();
        if (!r.app->menu().isOpen()) { std::printf("    %s: no menu\n", where); ++bad; return; }
        bad += untranslated(r.wordsOf(r.app->menu()), words(), where);
        r.app->menu().close();
        r.settle();
    };
    menuAt(world(tl, artboard::Rect{2.0, tl.rowRect(0).y, Timeline::kHeaderW - 40.0, tl.rowRect(0).h}), "a lane's menu");
    for (const auto &c : r.svc->model().clips) menuAt(world(tl, tl.clipRect(c.id)), "a clip's menu");
    menuAt(world(tl, tl.markerRect(r.svc->model().markers[0].id)), "a marker's menu");
    menuAt(world(tl, tl.tempoRect(r.svc->model().tempos[0].id)), "a tempo's menu");
    const artboard::Rect ruler = world(tl, tl.rulerRect());
    menuAt(artboard::Rect{ruler.x + Timeline::kHeaderW + 300.0, ruler.bottom() - 8.0, 4.0, 4.0}, "the ruler's menu");
    menuAt(artboard::Rect{ruler.x + Timeline::kHeaderW + 300.0, ruler.bottom() + 6.0, 4.0, 4.0}, "the chords' band's menu");
    sltest::rigSounds().clear();
    // a take, shown: its row's words (R-REC-2 makes takes; the session grid next)
    ps.setSessionOpen(true);
    r.settle();
    bad += untranslated(r.wordsOf(ps.session()), words(), "the session grid");
    assert(bad == 0);
    pass("in en-XA every word the lanes' side draws is the table's — the browser's tabs, the lanes, the ruler, its markers and tempo, the session grid, the menus they open, their accessible names — the model's data kept as it is");
}

static void test_every_word_the_dock_and_windows_draw_is_from_the_table()
{
    // R-ACCESS-2 (Round 21, part 3b): in the pseudo-language every string the mixer dock and the windows draw is the
    // table's — the dock's pages and the matrix, a strip's, a bus's, a VCA's and the master's cards, the menus they open
    // (a strip's header, its route, its rack's chip, "+ Line", a fader's number menu); an instrument's face, an effect's
    // list, the piano roll, an automation's window, the loudness and the video windows — the registry's words and the
    // model's data kept as they are; the windows' accessible names likewise
    sltest::Rig r("ui-pseudo-dock", 1440, 900);
    r.cmd("settings set language=en-XA");
    r.cmd("project new " + r.song("Dock") + ".slp");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.cmd("clip add --src tone.wav --at 4 --length 4");
    r.cmd("strip add --kind bus --name Verb");
    r.cmd("strip add --kind vca --name Group");
    r.cmd("plugins scan");                    // R-INST-16: an effect is another maker's now
    r.cmd("device add master --plugin \"Air Verb\"");
    std::string inst, audio, bus, vca, synthDev, fxDev;
    for (const auto &st : r.svc->model().strips)
    {
        if (st.kind == "instrument") { inst = st.id; if (!st.devices.empty()) synthDev = st.devices[0].id; }
        if (st.kind == "audio") audio = st.id;
        if (st.kind == "bus") bus = st.id;
        if (st.kind == "vca") vca = st.id;
    }
    r.cmd("send add " + inst + " --to " + bus);
    r.cmd("route " + audio + " --to master"); // an arrow that says "Master" — the window's word
    r.cmd("set " + inst + ".vca=" + vca);
    r.cmd("device add " + audio + " --plugin \"Air Verb\"");
    for (const auto &st : r.svc->model().strips)
        if (st.id == audio && !st.devices.empty()) fxDev = st.devices[0].id;
    r.cmd("auto create " + inst + ".gain");
    r.settle();
    auto &ps = r.app->project();
    auto &dock = ps.dock();
    auto words = [&] {
        auto v = modelWords(r.svc->model());
        v.push_back("arstro"); // the plugins' editor's mark
        return v;
    };
    int bad = untranslated(r.wordsOf(dock), words(), "the dock");
    for (const auto &n : r.app->accessibles())
        if (n.key.rfind("dock.", 0) == 0)
        {
            bad += untranslated({sltest::Drawn{n.name, 0, 0, 1}}, words(), "a dock's name");
            if (!n.value.empty()) bad += untranslated({sltest::Drawn{n.value, 0, 0, 1}}, words(), "a dock's value");
        }
    auto menuAt = [&](const artboard::Rect &at, int button, const char *where) {
        r.click(at.x + at.w * 0.5, at.y + at.h * 0.5, button);
        r.settle();
        if (!r.app->menu().isOpen()) { std::printf("    %s: no menu\n", where); ++bad; return; }
        bad += untranslated(r.wordsOf(r.app->menu()), words(), where);
        r.app->menu().close();
        r.settle();
    };
    const artboard::Rect card = world(dock, dock.cardRect(inst));
    menuAt(artboard::Rect{card.x + 4.0, card.y + 6.0, 20.0, 12.0}, 2, "a strip's menu");
    menuAt(world(dock, dock.outRect(inst)), 0, "a route menu");
    menuAt(world(dock, dock.chipRect(inst, 0)), 2, "a chip's menu");
    menuAt(world(dock, dock.addLineRect()), 0, "+ Line's menu");
    menuAt(world(dock, dock.faderRect(inst)), 2, "a fader's number menu");
    dock.setTab(dock.tabCount() - 1); // the matrix
    r.settle();
    bad += untranslated(r.wordsOf(dock), words(), "the matrix");
    dock.setTab(0);
    auto &wl = ps.windows();
    auto window = [&](arstro::solaris_ui::FloatWindow &w, const char *where) {
        r.settle();
        bad += untranslated(r.wordsOf(w), words(), where);
    };
    window(wl.openDevice(synthDev), "an instrument's face");
    window(wl.openDevice(fxDev), "an effect's list");
    window(wl.openRoll(r.svc->model().patterns[0].id), "the piano roll");
    window(wl.openAutomation(r.svc->model().automations[0].id), "an automation's window");
    window(wl.openLoudness(), "the loudness window");
    window(wl.openVideo(), "the video window");
    for (const auto &n : r.app->accessibles())
        if (n.key.rfind("window.", 0) == 0 || n.key.rfind("device.", 0) == 0)
            bad += untranslated({sltest::Drawn{n.name, 0, 0, 1}}, words(), "a window's name");
    assert(bad == 0);
    pass("in en-XA every word the dock and the windows draw is the table's — its cards, the matrix, the menus they open, a face, an effect's list, the roll, an automation's, the loudness and the video windows, their names — the registry's words and the model's data kept as they are");
}

static void test_the_table_has_every_word_the_window_says()
{
    // R-ACCESS-2 (Round 21, part 2): every English string the window's code hands the table — tr, trc, trn, say, sayn,
    // N_ — is a line of lang/vi.strings, and every line of it is one the code still says; the table and the code
    // cannot drift apart (as the API document cannot)
    std::set<std::string> code;
    for (const char *sub : {"", "widgets", "../instrument/pulsar/face", "../instrument/drumfactory/face", "../instrument/trueposition/face", "../instrument/prism/face", "../instrument/entangle/face", "../instrument/venturi/face", "../instrument/grand/face", "../instrument/aether/face"}) // R-UI-30: the instruments' words too
        for (const auto &e : std::filesystem::directory_iterator(std::filesystem::path(SOLARIS_APP_SOURCE_DIR) / sub))
        {
            const std::string ext = e.path().extension().string();
            if (ext != ".h" && ext != ".cpp") continue;
            std::ifstream in(e.path());
            std::stringstream ss;
            ss << in.rdbuf();
            words_scan::keysIn(ss.str(), code);
        }
    std::ifstream in(std::string(SOLARIS_LANG_DIR) + "/vi.strings");
    std::stringstream ss;
    ss << in.rdbuf();
    arstro::solaris_strings::Table vi;
    std::string err;
    if (!arstro::solaris_strings::parseTable(ss.str(), vi, err)) std::printf("    vi.strings: %s\n", err.c_str());
    assert(err.empty());
    auto said = [](std::string k) {
        for (auto &c : k)
            if (c == '\x1F') c = '/';
        return k;
    };
    size_t missing = 0, unused = 0;
    for (const auto &k : code)
        if (!vi.entries.count(k)) { std::printf("    not in vi.strings: \"%s\"\n", said(k).c_str()); ++missing; }
    for (const auto &kv : vi.entries)
        if (!code.count(kv.first)) { std::printf("    no code says: \"%s\"\n", said(kv.first).c_str()); ++unused; }
    assert(missing == 0 && unused == 0 && code.size() > 150);
    pass("the table has every word the window says, and no word it does not (R-ACCESS-2: vi.strings == the code's keys)");
}

// ── the UI audit of 2026-11-17 (R-UI-2 amended, R-UI-15 …) ───────────────────────────────────────────────────────────

namespace
{
    struct Rgb { int r, g, b; };
    Rgb rgbAt(const sltest::Rig &r, double x, double y)
    {
        const uint32_t p = r.pixel((int)std::floor(x), (int)std::floor(y));
        return Rgb{(int)((p >> 16) & 0xFF), (int)((p >> 8) & 0xFF), (int)(p & 0xFF)};
    }
    bool nearHex(const Rgb &c, uint32_t hex, int tol)
    {
        return std::abs(c.r - (int)((hex >> 16) & 0xFF)) <= tol && std::abs(c.g - (int)((hex >> 8) & 0xFF)) <= tol && std::abs(c.b - (int)(hex & 0xFF)) <= tol;
    }
    bool neutral(const Rgb &c) { return std::abs(c.r - c.g) <= 14 && std::abs(c.g - c.b) <= 14; } // a grey: no hue
    bool warm(const Rgb &c) { return c.r > c.g + 50 && c.r > c.b + 50; }                           // the accent's orange, or the red
    const uint32_t kAccentHex = 0xDD5A0C, kRedHex = 0xE5534B, kAmberHex = 0xE3B341;
}

static void test_the_accent_never_stands_beside_red()
{
    // R-UI-2 (amended 2026-11-17): the orange accent and the destructive red have one luminance, 19° of hue apart — so
    // the unsaved dot and the playhead are `foreground`, the roll's pattern end a neutral grip, and in a confirm dialog
    // only the primary button is filled (the destructive one outlined)
    namespace ui = arstro::solaris_ui;
    sltest::Rig r("ui-accent-red", 1280, 800);
    r.cmd("project new " + r.song("Draft") + ".slp --name Draft");
    r.cmd("clip add --instrument pulsar --at 4 --length 4");
    r.settle();
    assert(r.svc->model().dirty);
    auto &bar = r.app->project().bar();
    auto &tl = r.app->project().timeline();
    // the unsaved dot: a grey, not the accent
    {
        assert(bar.dirtyAmount() == 1.0);
        const artboard::Rect at = world(bar, artboard::Rect{bar.dirtyDotAt().x, bar.dirtyDotAt().y, 0, 0});
        const Rgb c = rgbAt(r, at.x, at.y);
        assert(neutral(c) && c.r > 150 && !nearHex(c, kAccentHex, 60));
    }
    // the playhead: a light line, not a red one — in the lanes (below the clip's row) and on the ruler
    {
        const artboard::Color ph = ui::surface::playhead(), fg = ui::palette::foreground(), red = ui::palette::destructive();
        assert(ph.r == fg.r && ph.g == fg.g && ph.b == fg.b && !(ph.r == red.r && ph.g == red.g));
        const artboard::Rect at = world(tl, artboard::Rect{tl.beatToX(0.0), tl.rowRect(0).bottom() + 60.0, 0, 0});
        bool light = false, red2 = false;
        for (int dx = -1; dx <= 1; ++dx)
        {
            const Rgb c = rgbAt(r, at.x + dx, at.y);
            if (neutral(c) && c.r > 90) light = true;
            if (warm(c)) red2 = true;
        }
        assert(light && !red2);
    }
    // the roll's pattern end: a neutral grip, not the accent
    {
        auto &wl = r.app->project().windows();
        auto &win = wl.openRoll(r.svc->model().patterns[0].id);
        r.settle();
        auto &roll = *wl.roll(r.svc->model().patterns[0].id);
        const artboard::Rect e = world(roll, roll.endRect());
        assert(e.w > 0 && e.x > 0 && e.right() < 1280 && e.bottom() < 800);
        const Rgb c = rgbAt(r, cx(e), cy(e));
        assert(neutral(c) && c.r > 110 && !warm(c));
        win.close();
        r.settle();
    }
    // the unsaved-changes dialog: Save filled with the accent, Discard OUTLINED in red — two weights
    r.click(world(bar, bar.hitRect(0)));
    r.settle();
    auto &cf = r.app->confirm();
    assert(cf.isOpen() && cf.destructiveStyle() == arstro::cosmo_v2::ConfirmDialog::DestructiveStyle::Auto && cf.drawsOutlined(1) && !cf.drawsOutlined(2) &&
           cf.buttonCount() == 3 && cf.buttonLabel(1) == "Don't save" && cf.buttonLabel(2) == "Save"); // R-FAM-3
    {
        const artboard::Rect d = world(cf, cf.buttonRect(1)), s = world(cf, cf.buttonRect(2));
        const Rgb inD = rgbAt(r, d.x + 5.0, cy(d)), edgeD = rgbAt(r, d.x + d.w * 0.5, d.y), inS = rgbAt(r, s.x + 5.0, cy(s));
        assert(nearHex(inS, kAccentHex, 24));                 // the primary: filled
        assert(!warm(inD) && inD.r < 90);                     // the destructive: no fill …
        assert(warm(edgeD) && edgeD.b > 30);                  // … a red border
        bool redWords = false;                                // … and red words
        for (double x = d.x + 12.0; x < d.right() - 12.0; x += 1.0)
            for (double y = d.y + 8.0; y < d.bottom() - 8.0; y += 1.0)
                if (nearHex(rgbAt(r, x, y), kRedHex, 40)) redWords = true;
        assert(redWords);
    }
    pass("the accent never stands beside red: the unsaved dot and the playhead are foreground, the roll's pattern end a neutral grip, Don't save outlined beside a filled Save (R-UI-2 amended, R-FAM-3)");
}

static void test_a_toast_speaks_in_one_of_three_voices()
{
    // R-UI-15: info · warning · error, told apart by a bar and a glyph on a neutral border; under the song bar, never
    // over the mixer; fading in while sliding into place; one that replaces another cross-fades with it
    namespace ui = arstro::solaris_ui;
    using ui::ToastKind;
    sltest::Rig r("ui-toasts", 1280, 800);
    std::ofstream(r.dir + "/gone.wav", std::ios::binary) << "RIFF";
    const std::string song = r.song("Voices") + ".slp";
    r.cmd("project new " + song + " --bpm 120");
    r.cmd("clip add --src " + r.dir + "/gone.wav --at 0");
    r.cmd("project save");
    r.settle();
    assert(r.app->toastAmount() == 0.0);
    // an ERROR: a refused line, in the service's words — caught fading in ABOVE its place (it slides down into it)
    assert(!r.app->dispatch("clip delete nothing_by_this_name"));
    assert(r.app->toastKind() == ToastKind::Error && r.app->toastIsRefusal() && !r.app->toastText().empty());
    const double rest = ui::App::kToastTop;
    assert(rest > ui::SongBar::kHeight && rest < ui::SongBar::kHeight + 12.0);
    double mid = 0.0, midY = 0.0;
    for (int k = 0; k < 30 && mid == 0.0; ++k)
    {
        r.frame();
        if (r.app->toastAmount() > 0.0 && r.app->toastAmount() < 1.0) { mid = r.app->toastAmount(); midY = r.app->toastRect().y; }
    }
    assert(mid > 0.0 && mid < 1.0 && midY < rest);
    r.pump(500.0);
    artboard::Rect t = r.app->toastRect();
    const artboard::Rect dock = world(r.app->project().dock(), artboard::Rect{0, 0, 0, 0});
    assert(r.app->toastAmount() == 1.0 && std::fabs(t.y - rest) < 1e-9 && t.bottom() < dock.y && std::fabs(cx(t) - 640.0) < 1.0); // under the bar, clear of the mixer
    {
        auto &tl = r.app->project().timeline();
        assert(t.bottom() <= world(tl, tl.rowRect(0)).y); // … and of the lanes: inside the ruler's band
    }
    auto bar = [&] { return rgbAt(r, t.x + 2.0, cy(t)); };
    auto border = [&] { return rgbAt(r, cx(t), t.y); };
    assert(nearHex(bar(), kRedHex, 30) && neutral(border()));                                 // a red bar, a neutral border
    // an INFO replaces it while it shows: the two cross-fade (caught mid-way), then no bar at all, and no accent
    r.app->pickTemplate(artboard::Point{60.0, 30.0}); // no templates on this machine: it says how to make one
    assert(r.app->toastKind() == ToastKind::Info && !r.app->toastIsRefusal() && contains(r.app->toastText(), "No templates yet"));
    double swap = -1.0;
    for (int k = 0; k < 30 && swap < 0.0; ++k)
    {
        r.frame();
        if (r.app->toastSwapAmount() > 0.0 && r.app->toastSwapAmount() < 1.0) swap = r.app->toastSwapAmount();
    }
    assert(swap > 0.0 && swap < 1.0 && r.app->toastAmount() == 1.0);
    r.pump(500.0);
    t = r.app->toastRect();
    assert(r.app->toastSwapAmount() == 1.0 && neutral(bar()) && bar().r < 90 && neutral(border()));
    for (double x = t.x; x < t.right(); x += 1.0) assert(!nearHex(rgbAt(r, x, t.y), kAccentHex, 50) && !nearHex(rgbAt(r, x, t.bottom() - 1.0), kAccentHex, 50));
    // a WARNING: the song opened with a file missing — it IS open; something is owed. An amber bar
    r.pump(4200.0); // the info's hold and its fade out
    assert(r.app->toastAmount() == 0.0);
    std::filesystem::remove(r.dir + "/gone.wav");
    r.cmd("project close");
    r.settle();
    r.cmd("project open " + song);
    r.pump(500.0);
    t = r.app->toastRect();
    assert(r.app->screen() == "project" && contains(r.app->toastText(), "1 file is missing") && r.app->toastKind() == ToastKind::Warning && !r.app->toastIsRefusal());
    assert(nearHex(bar(), kAmberHex, 30) && neutral(border()) && std::fabs(t.y - rest) < 1e-9);
    pass("a toast speaks in one of three voices: an error's red bar, an info's none, a warning's amber (files missing is a warning) — neutral borders, under the song bar clear of the mixer, sliding in, cross-fading when replaced (R-UI-15)");
}

static void test_a_render_from_the_window_is_seen_and_said()
{
    // R-RENDER-4: File › Render… — the line is NOT sent at once: "Rendering…" eases in, a frame paints it whole, THEN the
    // ONE render line goes out; the modal eases out and the service's render.finished is said in an info toast
    namespace ui = arstro::solaris_ui;
    sltest::Rig r("ui-render-seen", 1280, 800);
    r.cmd("project new " + r.song("Mix") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 2");
    r.cmd("note add " + r.svc->model().clips[0].pattern + " --pitch 57 --at 0 --length 1");
    r.settle();
    const std::string out = r.dir + "/mix.wav", line = "render --out " + out;
    r.app->onPickSave = [&](const std::string &, const std::string &, std::function<void(const std::string &)> done) { done(out); };
    auto &ms = r.app->project().bar().menus();
    r.click(world(ms, ms.titleRect(0)));
    r.settle();
    assert(ms.menu(0).items[9].label == "Export Mix as WAV\xE2\x80\xA6" && rowOf(ms, 0, "Render\xE2\x80\xA6") < 0); // R-FAM-6
    r.click(world(ms, ms.itemRect(0, 9)));
    assert(r.app->renderPending() && !sentLine(r, line) && r.app->renderAmount() == 0.0); // asked for: nothing sent yet
    // it eases in — caught mid-way, the line still unsent; it takes the input meanwhile
    double mid = 0.0, sweepPrev = -1.0;
    int guard = 0, sweepMoved = 0;
    while (r.app->renderAmount() < 1.0 && ++guard < 60)
    {
        r.frame();
        if (r.app->renderAmount() > 0.0 && r.app->renderAmount() < 1.0) mid = r.app->renderAmount();
        if (r.app->renderAmount() < 1.0) assert(!sentLine(r, line));
        // R-FAM-6: the progress bar's segment sweeps — each frame further along, never a jump
        const double sw = r.app->renderSweep();
        if (sweepPrev >= 0.0 && sw > sweepPrev && sw - sweepPrev < 0.1) ++sweepMoved;
        sweepPrev = sw;
    }
    assert(mid > 0.0 && mid < 1.0 && r.app->renderAmount() == 1.0);
    {
        // … a 3 px track in the card, the accent's segment inside it and part of the way along
        const artboard::Rect bar = r.app->renderBarRect(), seg = r.app->renderSegmentRect(), card = r.app->renderCardRect();
        assert(sweepMoved >= 3 && r.app->renderSweep() > 0.0 && r.app->renderSweep() < 1.0);
        assert(bar.h == 3.0 && bar.x > card.x && bar.right() < card.right() && bar.bottom() < card.bottom() && seg.w > 8.0 && seg.x >= bar.x && seg.right() <= bar.right() + 1e-9);
        assert(nearHex(rgbAt(r, seg.x + seg.w * 0.5, seg.y + 1.5), kAccentHex, 24) && !warm(rgbAt(r, bar.right() - 2.0, bar.y + 1.5)));
    }
    assert(!sentLine(r, line) && r.app->renderPending()); // THIS frame painted it whole — the line goes with the next
    const size_t before = r.sent.size();
    r.click(world(r.app->project().bar(), r.app->project().bar().hitRect(ui::SongBar::kPlay)));
    r.key(32);
    assert(r.sent.size() == before && !r.svc->model().transport.playing); // modal: a click and Space go nowhere
    {
        const artboard::Rect c = r.app->renderCardRect();
        assert(c.w > 0 && c.x >= 16.0 && c.right() <= 1280.0 - 16.0 && std::fabs(cx(c) - 640.0) < 1.0);
    }
    r.spying = true;
    r.frame(); // the line goes out here; what was showing is painted again as it was
    r.spying = false;
    assert(r.sent.size() == before + 1 && r.sent.back() == line && !r.app->renderPending() && r.app->renderAmount() == 1.0);
    {
        bool title = false, file = false, waits = false;
        for (const auto &d : r.spy.drawn)
        {
            // R-RENDER-5 amends it: the render told its progress, so the frame after it says it is done — 100 %, the time
            if (d.text == "Rendered 100%") title = true;
            if (d.text == "mix.wav") file = true;
            if (contains(d.text, "elapsed")) waits = true;
        }
        assert(title && file && waits);
    }
    // the result: the service's render.finished, said — an INFO, fading in (not popped) as the modal eases out
    assert(r.app->toastKind() == ui::ToastKind::Info && contains(r.app->toastText(), "Rendered mix.wav") && contains(r.app->toastText(), "dBFS"));
    assert(r.app->toastAmount() == 0.0);
    double closing = 0.0, toastMid = 0.0;
    for (int k = 0; k < 40; ++k)
    {
        r.frame();
        if (r.app->renderAmount() > 0.0 && r.app->renderAmount() < 1.0) closing = r.app->renderAmount();
        if (r.app->toastAmount() > 0.0 && r.app->toastAmount() < 1.0) toastMid = r.app->toastAmount();
    }
    assert(closing > 0.0 && closing < 1.0 && toastMid > 0.0 && toastMid < 1.0);
    assert(r.app->renderAmount() == 0.0 && r.app->toastAmount() == 1.0);
    r.click(world(r.app->project().bar(), r.app->project().bar().hitRect(ui::SongBar::kPlay)));
    assert(r.svc->model().transport.playing); // the window is the user's again
    r.cmd("transport stop");
    pass("a render from the window is seen and said: \"Rendering…\" eases in and is painted whole before the ONE render line goes out, takes the input meanwhile, eases out; render.finished is an info toast with the file and the peak (R-RENDER-4)");
}

static void test_the_transport_has_loop_and_metronome()
{
    // R-TIME-4 (amended 2026-11-17): after Play — Loop and Metronome, toggles whose light eases whoever changed the
    // state, ONE line a click; the time signature after the tempo; the bar gives way before its content (R4)
    using arstro::solaris_ui::SongBar;
    sltest::Rig r("ui-transport", 1280, 800);
    r.cmd("project new " + r.song("Loops") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 6");
    r.settle();
    auto &bar = r.app->project().bar();
    auto at = [&](int id) { return world(bar, bar.hitRect(id)); };
    assert(at(SongBar::kRecord).right() < at(SongBar::kPlay).x && at(SongBar::kPlay).right() < at(SongBar::kLoop).x &&
           at(SongBar::kLoop).right() < at(SongBar::kMetronome).x && at(SongBar::kMetronome).right() < at(SongBar::kBpm).x &&
           at(SongBar::kBpm).right() < bar.sigRect().x && bar.sigRect().right() < bar.cpuRect().x);
    r.spying = true;
    r.frame();
    r.spying = false;
    bool sig = false;
    for (const auto &d : r.spy.drawn)
        if (d.text == "4/4" && d.x >= bar.sigRect().x - 1.0 && d.x < bar.sigRect().right()) sig = true;
    assert(sig && bar.sigShown() == "4/4" && bar.sigAmount() == 1.0 && bar.loopAmount() == 0.0 && bar.metronomeAmount() == 0.0);
    auto midway = [&](const std::function<double()> &v) {
        double mid = -1.0;
        for (int k = 0; k < 30 && mid < 0.0; ++k)
        {
            r.frame();
            if (v() > 0.0 && v() < 1.0) mid = v();
        }
        return mid > 0.0;
    };
    // the metronome: the machine's setting, ONE line; lit eased — and unlit eased when a shell turns it off
    r.click(at(SongBar::kMetronome));
    assert(r.sent.back() == "settings set metronome=on" && r.svc->model().settings.metronome);
    assert(midway([&] { return bar.metronomeAmount(); }));
    r.settle();
    assert(bar.metronomeAmount() == 1.0);
    r.cmd("settings set metronome=off");
    assert(midway([&] { return bar.metronomeAmount(); }));
    r.settle();
    assert(bar.metronomeAmount() == 0.0);
    // the loop: on over the whole song to a whole bar (a 6-beat clip: 0 … 8), off, and on again over what was last looped
    r.click(at(SongBar::kLoop));
    assert(r.sent.back() == "transport loop 0 8" && r.svc->model().transport.loopFrom == 0.0 && r.svc->model().transport.loopTo == 8.0);
    assert(midway([&] { return bar.loopAmount(); }));
    r.settle();
    assert(bar.loopAmount() == 1.0);
    r.click(at(SongBar::kLoop));
    assert(r.sent.back() == "transport loop off" && r.svc->model().transport.loopTo == r.svc->model().transport.loopFrom);
    assert(midway([&] { return bar.loopAmount(); }));
    r.settle();
    assert(bar.loopAmount() == 0.0);
    r.cmd("transport loop 2 4"); // the ruler's drag, a script: lit from there too
    assert(midway([&] { return bar.loopAmount(); }));
    r.settle();
    r.click(at(SongBar::kLoop));
    r.settle();
    assert(r.sent.back() == "transport loop off");
    r.click(at(SongBar::kLoop));
    assert(r.sent.back() == "transport loop 2 4");
    r.settle(); // (two clicks with no frame between them are a double-click)
    r.click(at(SongBar::kLoop));
    r.settle();
    assert(r.sent.back() == "transport loop off");
    // the keyboard reaches both, as toggles
    {
        bool loop = false, metro = false;
        for (const auto &n : r.app->accessibles())
        {
            if (n.key == "bar.loop" && n.role == "toggle" && !n.checked) loop = true;
            if (n.key == "bar.metronome" && n.role == "toggle" && !n.checked) metro = true;
        }
        assert(loop && metro);
    }
    // a short bar gives way before its content: at 1024 the signature shows only with room before the CPU readout; a
    // learn waiting folds the readout (eased) so its pill keeps kLearnMin
    r.resize(1024, 640);
    r.settle();
    assert(at(SongBar::kBpm).right() < bar.cpuRect().x);
    assert(bar.sigAmount() == 1.0 ? bar.sigRect().right() <= bar.cpuRect().x - 12.0 + 1e-6 : bar.sigAmount() == 0.0);
    const double sigBefore = bar.sigAmount();
    r.cmd("map learn ch_2.gain");
    bool foldMid = false;
    for (int k = 0; k < 40; ++k)
    {
        r.frame();
        if (bar.cpuAmount() > 0.0 && bar.cpuAmount() < 1.0) foldMid = true;
    }
    r.settle();
    // at 1024 the pill had 42 px before the readout — under kLearnMin: the readout and the signature folded (eased), and it
    // has their room, up to the meter
    assert(foldMid && bar.cpuAmount() == 0.0 && bar.sigAmount() == 0.0 && bar.learnAmount() == 1.0);
    assert(bar.hitRect(SongBar::kLearn).w >= 90.0 && bar.hitRect(SongBar::kLearn).right() > bar.cpuRect().x); // (84 before the toggles came)
    r.cmd("map learn --cancel");
    r.settle();
    assert(bar.cpuAmount() == 1.0 && bar.sigAmount() == sigBefore);
    pass("the transport has Loop and Metronome after Play — ONE line a click, lit eased whoever changed it; Loop back on is the region last looped; the time signature after the tempo; at 1024 the signature and (a learn waiting) the CPU readout give way, eased (R-TIME-4 amended)");
}

static void test_a_tracks_header_mutes_and_solos_its_strip()
{
    // R-LANE-4: a row that IS a strip's has M and S in its header — the ONE line the dock's own button sends, one state
    // in both places, the light eased whoever changed it; a plain lane has none
    sltest::Rig r("ui-lane-ms", 1280, 800);
    r.cmd("project new " + r.song("Heads") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4"); // its lane is its track
    r.cmd("lane add");                                       // a plain lane: organisation only
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &dock = r.app->project().dock();
    int track = -1, plain = -1;
    for (int i = 0; i < tl.rowCount(); ++i)
    {
        if (!tl.rowTrack(i).empty()) track = i;
        else if (tl.rowStrip(i).empty()) plain = i;
    }
    assert(track >= 0 && plain >= 0);
    const std::string ch = tl.rowStrip(track);
    assert(ch == tl.rowTrack(track) && tl.muteRect(plain).w == 0.0 && tl.soloRect(plain).w == 0.0);
    const artboard::Rect m = world(tl, tl.muteRect(track)), so = world(tl, tl.soloRect(track)), arm = world(tl, tl.armRect(track)), row = world(tl, tl.rowRect(track));
    assert(m.w > 0 && so.w > 0 && m.right() <= so.x && so.right() <= Timeline::kHeaderW + row.x && m.y >= arm.bottom() && m.bottom() <= row.bottom()); // in the header, under the arm ring
    assert(tl.muteAmount(ch) == 0.0 && tl.soloAmount(ch) == 0.0);
    auto midway = [&](const std::function<double()> &v) {
        double mid = -1.0;
        for (int k = 0; k < 30 && mid < 0.0; ++k)
        {
            r.frame();
            if (v() > 0.0 && v() < 1.0) mid = v();
        }
        return mid > 0.0;
    };
    auto strip = [&]() -> const arstro::solaris::StripModel & {
        for (const auto &s : r.svc->model().strips)
            if (s.id == ch) return s;
        return r.svc->model().strips[0];
    };
    // M: the dock's line, the light caught on its way — and the dock's own M lit with it
    r.click(m);
    assert(r.sent.back() == "set " + ch + ".mute=true" && strip().mute);
    assert(midway([&] { return tl.muteAmount(ch); }));
    r.settle();
    assert(tl.muteAmount(ch) == 1.0);
    {
        const Rgb c = rgbAt(r, m.x + 2.0, m.y + 2.0); // lit: the dock's white
        assert(neutral(c) && c.r > 150);
    }
    r.click(world(dock, dock.muteRect(ch))); // the dock turns it off: the header follows, eased
    assert(r.sent.back() == "set " + ch + ".mute=false" && !strip().mute);
    assert(midway([&] { return tl.muteAmount(ch); }));
    r.settle();
    assert(tl.muteAmount(ch) == 0.0);
    // S: likewise — amber, never the accent; a script's line lights it too
    r.click(so);
    assert(r.sent.back() == "set " + ch + ".solo=true" && strip().solo);
    assert(midway([&] { return tl.soloAmount(ch); }));
    r.settle();
    {
        const Rgb c = rgbAt(r, so.x + 2.0, so.y + 2.0);
        assert(tl.soloAmount(ch) == 1.0 && nearHex(c, kAmberHex, 24) && !nearHex(c, kAccentHex, 40));
    }
    r.cmd("set " + ch + ".solo=false");
    assert(midway([&] { return tl.soloAmount(ch); }));
    r.settle();
    assert(tl.soloAmount(ch) == 0.0);
    // the arm ring beside them still arms; the keyboard reaches all three
    r.click(arm);
    assert(r.sent.back() == "strip arm " + ch);
    int toggles = 0;
    for (const auto &n : r.app->accessibles())
        if (n.role == "toggle" && n.key.rfind("lanes.", 0) == 0 && (contains(n.key, ".mute") || contains(n.key, ".solo"))) ++toggles;
    assert(toggles == 2);
    pass("a track's header mutes and solos its strip: M and S under the arm ring send the dock's own lines, light eased from either place (mute white, solo amber); a plain lane has none (R-LANE-4)");
}

static void test_the_dock_takes_its_share_of_the_window()
{
    // R-UI-3 (amended 2026-11-17): undragged, the dock is min(429, 45 % of the window's height) — at 1024 × 640 five
    // lanes and more show, not three — and follows a resize, eased; dragged, it is the user's height
    using arstro::solaris_ui::ProjectScreen;
    using arstro::solaris_ui::MixerDock;
    sltest::Rig r("ui-dock-share", 1024, 640);
    r.cmd("project new " + r.song("Share") + ".slp --bpm 120");
    for (int i = 0; i < 6; ++i) r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    auto &ps = r.app->project();
    auto &tl = ps.timeline();
    assert(ps.dockHeight() == 288.0 && !ps.dockDragged()); // 0.45 × 640
    {
        int whole = 0; // lanes wholly in view above the dock
        const double foot = world(ps.dock(), artboard::Rect{0, 0, 0, 0}).y;
        for (int i = 0; i < tl.rowCount(); ++i)
            if (world(tl, tl.rowRect(i)).bottom() <= foot + 0.5) ++whole;
        assert(whole >= 5);
    }
    // a taller window: its share again, capped at 429 — eased there, caught on the way
    r.resize(1440, 900);
    r.frame();
    r.frame();
    const double mid = ps.dockHeight();
    assert(mid > 288.0 && mid < 405.0);
    r.settle();
    assert(ps.dockHeight() == 405.0);
    r.resize(1600, 1200);
    r.settle();
    assert(ps.dockHeight() == ProjectScreen::kDockMost);
    // dragged: the user's — and it stays theirs when the window changes
    const artboard::Rect dock = world(ps.dock(), artboard::Rect{0, 0, ps.dock().width.value(), 0});
    r.drag(dock.x + 300.0, dock.y + 1.0, dock.x + 300.0, dock.y + 101.0);
    r.settle();
    assert(ps.dockDragged() && std::fabs(ps.dockHeight() - (ProjectScreen::kDockMost - 100.0)) < 1.5);
    const double mine = ps.dockHeight();
    r.resize(1440, 900);
    r.settle();
    assert(ps.dockHeight() == mine);
    pass("the dock takes its share of the window: 45 % of its height up to 429 until dragged (288 at 1024 × 640: five lanes and more), eased on a resize; dragged, the user's (R-UI-3 amended)");
}

static void test_an_empty_song_offers_its_first_sound()
{
    // R-UI-16: an empty song — the browser on Instruments when the machine has no sample folder, "Add an instrument"
    // under the lanes' sentence (its menu the registry's instruments, ONE line each), Song › Add Instrument… the same
    // menu, and the mixer's slot reading "+ Strip"
    using arstro::solaris_ui::Browser;
    sltest::Rig r("ui-empty-song", 1024, 640);
    r.cmd("project new " + r.song("Blank") + ".slp --bpm 120");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &b = r.app->project().browser();
    auto &dock = r.app->project().dock();
    assert(r.svc->model().settings.folders.empty() && b.tab() == Browser::kInstruments);
    assert(tl.rowCount() == 0 && tl.emptyAmount() == 1.0);
    const artboard::Rect btn = world(tl, tl.emptyButtonRect()), lanes = world(tl, artboard::Rect{0, 0, tl.width.value(), tl.height.value()});
    assert(btn.w > 60.0 && btn.x > lanes.x + Timeline::kHeaderW && btn.right() < lanes.right() && btn.bottom() < lanes.bottom()); // whole, above the dock
    r.spying = true;
    r.frame();
    r.spying = false;
    bool words = false, strip = false, line = false;
    for (const auto &d : r.spy.drawn)
    {
        if (d.text == "Add an instrument" && d.x > btn.x && d.x < btn.right()) words = true;
        if (d.text == "+ Strip") strip = true;
        if (contains(d.text, "+ Line")) line = true;
    }
    assert(words && strip && !line);
    assert(nearHex(rgbAt(r, btn.x + 4.0, btn.y + 4.0), kAccentHex, 24)); // the empty song's primary action
    // its menu: every instrument of the registry; one picked is ONE line — a strip, its track, a first clip
    r.click(btn);
    r.settle();
    auto &menu = r.app->menu();
    int instruments = 0, drums = -1;
    for (const auto &t : r.svc->model().deviceTypes)
        if (t.kind == "instrument") ++instruments;
    assert(menu.isOpen() && instruments >= 3 && menu.itemCount() == instruments); // one item each, however many
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Drum Factory") drums = i;
    assert(drums >= 0);
    r.click(menu.itemRect(drums));
    assert(r.sent.back() == "clip add --instrument drumfactory --at 0 --length 4");
    assert(r.svc->model().clips.size() == 1 && r.svc->model().strips.size() == 2);
    // the empty state — its button with it — fades out as the track comes in: caught mid-way; then it takes no click
    double mid = -1.0;
    for (int k = 0; k < 30 && mid < 0.0; ++k)
    {
        r.frame();
        if (tl.emptyAmount() > 0.0 && tl.emptyAmount() < 1.0) mid = tl.emptyAmount();
    }
    assert(mid > 0.0);
    r.settle();
    assert(tl.emptyAmount() == 0.0 && tl.rowCount() == 1 && !tl.rowTrack(0).empty());
    const size_t before = r.sent.size();
    r.click(btn);
    r.settle();
    assert(!menu.isOpen() && r.sent.size() == before);
    // Song › Add Instrument…: the same menu, whatever the song holds
    auto &ms = r.app->project().bar().menus();
    r.click(world(ms, ms.titleRect(2)));
    r.settle();
    assert(ms.menu(2).items[4].label == "Add Instrument\xE2\x80\xA6");
    r.click(world(ms, ms.itemRect(2, 4)));
    r.settle();
    assert(menu.isOpen() && menu.itemCount() == instruments);
    int synth = -1;
    for (int i = 0; i < menu.itemCount(); ++i)
        if (menu.item(i).label == "Pulsar") synth = i;
    assert(synth >= 0);
    r.click(menu.itemRect(synth));
    r.settle();
    assert(r.sent.back() == "clip add --instrument pulsar --at 0 --length 4" && r.svc->model().strips.size() == 3);
    // a machine WITH a sample folder opens on Samples, as before; and a tab the user chose stays chosen
    {
        sltest::Rig r2("ui-empty-song-folders", 1024, 640);
        r2.cmd("folder add /music/Samples");
        r2.cmd("project new " + r2.song("Blank2") + ".slp --bpm 120");
        r2.settle();
        assert(r2.app->project().browser().tab() == Browser::kSamples);
    }
    b.setTab(Browser::kSamples);
    r.cmd("folder add /music/Samples");
    r.cmd("folder remove /music/Samples");
    r.settle();
    assert(b.tab() == Browser::kSamples && world(dock, dock.addLineRect()).w > 0.0);
    pass("an empty song offers its first sound: the browser on Instruments with no sample folder (decided once), \"Add an instrument\" under the lanes' sentence and Song › Add Instrument… — the registry's instruments, ONE line each — fading out with the empty state; the mixer's slot reads \"+ Strip\" (R-UI-16)");
}

static void test_the_lanes_show_where_they_are_and_fit_the_song()
{
    // R-UI-17: a thumb along the lanes' foot only while the song is wider than the view, following the eased scroll;
    // View › Zoom to Fit — the whole song in view, eased; ONE wheel rule in the lanes and the dock
    using arstro::solaris_ui::MixerDock;
    sltest::Rig r("ui-lanes-fit", 1024, 640);
    r.cmd("project new " + r.song("Long") + ".slp --bpm 120");
    for (int i = 0; i < 12; ++i) r.cmd("clip add --instrument pulsar --at " + std::to_string(i * 24) + " --length 8"); // 12 strips, to beat 272
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &dock = r.app->project().dock();
    const artboard::Rect lanes = world(tl, artboard::Rect{0, 0, tl.width.value(), tl.height.value()});
    // wider than the view: the thumb, at the foot, right of the headers, as wide as the view's share
    assert(tl.scrollsSideways() && tl.hScrollAmount() == 1.0);
    artboard::Rect th = tl.hScrollThumb();
    assert(th.w >= 18.0 && th.w < tl.width.value() - Timeline::kHeaderW && th.x == Timeline::kHeaderW && th.bottom() <= tl.height.value() && th.y >= tl.height.value() - 6.0);
    {
        int lit = 0; // drawn: along its length it is lighter than the lane just above it (the same column: the same grid line or none)
        for (double x = th.x + 3.0; x < th.right() - 3.0; x += 1.0)
            if (rgbAt(r, lanes.x + x, lanes.y + th.y + 1.5).r > rgbAt(r, lanes.x + x, lanes.y + th.y - 6.0).r + 12) ++lit;
        assert(lit > (int)(0.8 * (th.w - 6.0)));
    }
    // Shift+wheel in the lanes: sideways, eased — the thumb caught on its way
    r.app->wheel(lanes.x + 400.0, lanes.y + 200.0, -6.0, false, true);
    r.frame();
    r.frame();
    const double midX = tl.hScrollThumb().x, midScroll = tl.scrollXLive();
    r.settle();
    th = tl.hScrollThumb();
    assert(tl.scrollXLive() > 0.0 && midScroll > 0.0 && midScroll < tl.scrollXLive() && midX > Timeline::kHeaderW && midX < th.x);
    // a plain wheel in the lanes: down the rows (twelve of them do not fit), not sideways
    const double sx = tl.scrollXLive(), y0 = tl.rowRect(0).y;
    r.app->wheel(lanes.x + 400.0, lanes.y + 200.0, -2.0);
    r.settle();
    assert(tl.rowRect(0).y < y0 && tl.scrollXLive() == sx);
    // R-MIX-21 (user request 2026-12-03: "the sources and buses need to fit to the height, scroll will use for horizontal
    // scroll"): the dock's cards are its body's height — every part of a card inside it, whatever the dock's height — and
    // the wheel, plain or with Shift, walks them sideways; nothing scrolls down
    const artboard::Rect dk = world(dock, artboard::Rect{0, 0, dock.width.value(), dock.height.value()});
    const std::string ch = r.svc->model().strips[1].id;
    auto fits = [&](const std::string &id) {
        const artboard::Rect c = dock.cardRect(id);
        assert(c.y == MixerDock::kTabsH && std::fabs(c.bottom() - dock.height.value()) < 0.5);
        for (const artboard::Rect &part : {dock.faderRect(id), dock.panRect(id), dock.muteRect(id), dock.soloRect(id), dock.outRect(id)})
            assert(part.y >= c.y && part.bottom() <= c.bottom() + 0.5);
    };
    fits(ch);
    const double top0 = dock.cardRect(ch).y, cx0 = dock.cardRect(ch).x;
    r.app->wheel(dk.x + 300.0, dk.y + 150.0, -2.0);
    r.frame();
    r.frame();
    const double dockMidX = dock.cardRect(ch).x;
    r.settle();
    assert(dock.cardRect(ch).x < dockMidX && dockMidX < cx0 && dock.cardRect(ch).y == top0); // sideways, eased: caught on the way
    const double cx1 = dock.cardRect(ch).x;
    r.app->wheel(dk.x + 300.0, dk.y + 150.0, -2.0, false, true);
    r.settle();
    assert(dock.cardRect(ch).x < cx1 && dock.cardRect(ch).y == top0);
    // View › Zoom to Fit: the zoom and the scroll ease to where the whole song shows; the thumb fades out
    auto &ms = r.app->project().bar().menus();
    r.click(world(ms, ms.titleRect(3)));
    r.settle();
    int fit = -1;
    for (int i = 0; i < (int)ms.menu(3).items.size(); ++i)
        if (ms.menu(3).items[(size_t)i].label == "Zoom to Fit") fit = i;
    assert(fit >= 0);
    const double ppb0 = tl.pxPerBeat();
    const size_t sent = r.sent.size();
    r.click(world(ms, ms.itemRect(3, fit)));
    bool zoomMid = false, barMid = false;
    for (int k = 0; k < 40; ++k)
    {
        r.frame();
        if (tl.pxPerBeat() < ppb0 && tl.zoomStep() < 0 && tl.pxPerBeat() > Timeline::kZoomPpb * std::pow(1.25, tl.zoomStep()) + 1e-6) zoomMid = true;
        if (tl.hScrollAmount() > 0.0 && tl.hScrollAmount() < 1.0) barMid = true;
    }
    r.settle();
    const double length = r.svc->model().lengthBeats;
    assert(zoomMid && barMid && r.sent.size() == sent); // eased; the view's own — nothing sent
    assert(tl.zoomStep() < -8); // 272 beats at 1024 px: past the wheel's old floor (R-UI-33: the wheel has none now)
    assert(tl.scrollXLive() == 0.0 && tl.beatToX(0.0) == Timeline::kHeaderW && tl.beatToX(length) <= tl.width.value());
    assert(tl.beatToX(length) > Timeline::kHeaderW + 0.6 * (tl.width.value() - Timeline::kHeaderW)); // … and fills most of it: the LARGEST step that fits
    assert(!tl.scrollsSideways() && tl.hScrollAmount() == 0.0 && tl.hScrollThumb().w == 0.0); // nothing more: no thumb
    // from out there the wheel goes on a step a notch, either way (R-UI-33 amends R-UI-17(b): no floor to jump back to)
    const int fitted = tl.zoomStep();
    r.app->wheel(lanes.x + 400.0, lanes.y + 100.0, -1.0, true);
    r.settle();
    assert(tl.zoomStep() == fitted - 1);
    r.app->wheel(lanes.x + 400.0, lanes.y + 100.0, 1.0, true);
    r.settle();
    assert(tl.zoomStep() == fitted);
    r.app->wheel(lanes.x + 400.0, lanes.y + 100.0, 1.0, true);
    r.settle();
    assert(tl.zoomStep() == fitted + 1);
    pass("the lanes show where they are and fit the song: a thumb along their foot only while the song is wider than the view, following the eased scroll; View › Zoom to Fit eases the whole song into view (nothing sent); the wheel scrolls down and Shift+wheel sideways in the lanes AND the dock (R-UI-17)");
}

// R-AGENT-4: the user's agent, docked on the right of the song.
namespace
{
    struct UiFakeAgent : arstro::cosmo::IAssistant
    {
        std::vector<arstro::cosmo::AssistOutput> queued;
        bool start(const arstro::cosmo::AssistLaunch &, std::string &) override { queued.push_back({arstro::cosmo::AssistOutput::Kind::Ready, "Fake Agent"}); return true; }
        bool send(const std::string &, std::string &) override
        {
            queued.push_back({arstro::cosmo::AssistOutput::Kind::Tool, "solaris_run clip add --instrument drumfactory"});
            queued.push_back({arstro::cosmo::AssistOutput::Kind::Text, "I added a **drum clip** in bars 1 to 2."});
            queued.push_back({arstro::cosmo::AssistOutput::Kind::Done, ""});
            return true;
        }
        void stop() override {}
        void poll(std::vector<arstro::cosmo::AssistOutput> &out) override { out.insert(out.end(), queued.begin(), queued.end()); queued.clear(); }
        std::string name() const override { return "Fake Agent"; }
    };
}

static void test_the_agent_panel_docks_beside_the_song()
{
    using arstro::solaris_ui::ProjectScreen;
    sltest::Rig r("ui-agent", 1280, 760);
    r.cmd("project new " + r.song("Agent") + ".slp --name Agent");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    auto &ps = r.app->project();
    // closed: it takes no room, no input, and asks the machine nothing
    assert(!ps.agentOpen() && ps.agentWidth() == 0.0 && !ps.agent().visible);
    const double lanes0 = ps.timeline().width.value(), dock0 = ps.dock().width.value();
    for (const auto &l : r.sent) assert(l.rfind("assist", 0) != 0);
    // opening eases its width: mid-way the live width is between, and the lanes read the LIVE width
    ps.setAgentOpen(true);
    r.pump(60.0);
    const double mid = ps.agentWidth();
    assert(mid > 0.0 && mid < ProjectScreen::kAgentW);
    // the panel and the lanes share ONE width inside a frame: the panel's left edge is the lanes' right edge
    assert(std::fabs((ps.timeline().x.value() + ps.timeline().width.value()) - ps.agent().x.value()) < 0.5);
    // the lanes are part-way too (they are laid out from the live width; the rig's frame order may put them one frame behind it)
    const double lanesMid = ps.timeline().width.value();
    assert(lanesMid < lanes0 && lanesMid > lanes0 - ProjectScreen::kAgentW && std::fabs(lanesMid - (lanes0 - mid)) < 64.0);
    r.settle();
    assert(ps.agentWidth() == ProjectScreen::kAgentW && ps.agent().visible);
    assert(std::fabs(ps.timeline().width.value() - (lanes0 - ProjectScreen::kAgentW)) < 0.5);
    assert(std::fabs(ps.dock().width.value() - (dock0 - ProjectScreen::kAgentW)) < 0.5);
    assert(std::fabs(ps.agent().x.value() + ProjectScreen::kAgentW - 1280.0) < 0.5); // flush to the right edge
    // what the panel asks for is the grammar: one `assist send` line, quotes and newlines made safe
    r.svc->setAssistantFactory([] { return std::unique_ptr<arstro::cosmo::IAssistant>(new UiFakeAgent()); });
    ps.agent().onSend("make a \"beat\"\nplease");
    assert(sentLine(r, "assist send \"make a 'beat' please\""));
    r.settle();
    const auto &a = r.svc->model().assist;
    assert(a.state == "ready" && a.messages.size() >= 3 && a.messages[0].text == "make a 'beat' please");
    bool reply = false;
    for (const auto &m : a.messages) reply = reply || (m.role == "agent" && m.text.find("drum clip") != std::string::npos);
    assert(reply);
    ps.agent().onStop();
    r.settle();
    assert(sentLine(r, "assist stop") && r.svc->model().assist.state == "off");
    // closing gives the room back, eased
    ps.setAgentOpen(false);
    r.pump(60.0);
    assert(ps.agentWidth() > 0.0 && ps.agentWidth() < ProjectScreen::kAgentW);
    r.settle();
    assert(ps.agentWidth() == 0.0 && std::fabs(ps.timeline().width.value() - lanes0) < 0.5);
    pass("the agent panel docks on the right: closed it takes nothing; its width eases and the lanes and dock read the live width; Send is ONE `assist send` line; the reply is the model's (R-AGENT-4)");
}

static void test_small_things_the_frames_showed()
{
    // R-UI-18: the settings sheet takes the window's room; a device window's id is an ID; Home's heading has no glyph
    // and no widget a raw hex; File › Save and View › Settings… name the keymap's key
    using arstro::solaris_ui::SettingsSheet;
    sltest::Rig r("ui-small", 1024, 640);
    // Home: "Recent songs" begins at the grid's left edge — nothing before it
    r.cmd("project new " + r.song("Seen") + ".slp --name Seen");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.cmd("project save");
    r.cmd("project close");
    r.settle();
    r.spying = true;
    r.frame();
    r.spying = false;
    bool heading = false;
    for (const auto &d : r.spy.drawn)
        if (d.text == "Recent songs") heading = std::fabs(d.x - world(r.app->home(), artboard::Rect{r.app->home().headingTextLeft(), 0, 0, 0}).x) < 0.5; // after its clock (R-FAM-7)
    assert(heading);
    // no widget draws a raw hex: every colour is a token (Theme.h names the app's own)
    for (const char *sub : {"", "widgets", "../instrument/pulsar/face", "../instrument/drumfactory/face", "../instrument/trueposition/face", "../instrument/prism/face", "../instrument/entangle/face", "../instrument/venturi/face", "../instrument/grand/face", "../instrument/aether/face"}) // R-UI-30: the instruments' words too
        for (const auto &e : std::filesystem::directory_iterator(std::filesystem::path(SOLARIS_APP_SOURCE_DIR) / sub))
        {
            const std::string name = e.path().filename().string(), ext = e.path().extension().string();
            if ((ext != ".h" && ext != ".cpp") || name == "Theme.h") continue;
            std::ifstream in(e.path());
            std::stringstream ss;
            ss << in.rdbuf();
            if (contains(ss.str(), "Color::hex(")) std::printf("    a raw hex in %s\n", name.c_str());
            assert(!contains(ss.str(), "Color::hex("));
        }
    // the settings sheet: min(900, the window − 64) × min(700, the window − 64), centred
    r.cmd("project open " + r.song("Seen") + ".slp");
    r.settle();
    r.app->openSettings();
    r.settle();
    auto &sheet = r.app->settings();
    artboard::Rect c = sheet.card();
    assert(c.w == 900.0 && c.h == 576.0 && std::fabs(cx(c) - 512.0) < 0.5 && std::fabs(cy(c) - 320.0) < 0.5);
    r.resize(1440, 900);
    r.settle();
    c = sheet.card();
    assert(c.w == SettingsSheet::kCardW && c.h == SettingsSheet::kCardH);
    r.resize(960, 600);
    r.settle();
    c = sheet.card();
    assert(c.w == 896.0 && c.h == 536.0 && c.x == 32.0 && c.y == 32.0);
    r.key(27);
    r.resize(1024, 640);
    r.settle();
    // File › Save and View › Settings… name the keymap's key — and follow it when it is re-keyed
    auto &ms = r.app->project().bar().menus();
    // (R-FAM-1: in the row's shortcut column, never in its label; Settings… is File's; a key is its character)
    auto keyOf = [&](int menu, const std::string &label) {
        const int i = rowOf(ms, menu, label);
        assert(i >= 0);
        return ms.menu(menu).items[(size_t)i].shortcut;
    };
    assert(keyOf(0, "Save") == "Ctrl+S" && keyOf(0, "Settings\xE2\x80\xA6") == "Ctrl+," && rowOf(ms, 3, "Settings\xE2\x80\xA6") < 0);
    r.cmd("settings set \"key.song.save=Ctrl+Alt+S\"");
    r.settle();
    assert(keyOf(0, "Save") == "Ctrl+Alt+S");
    r.cmd("settings set \"key.song.save=none\"");
    r.settle();
    assert(keyOf(0, "Save").empty()); // no key: no hint
    r.cmd("settings set \"key.song.save=Ctrl+S\"");
    r.settle();
    // a device window's header: its owner and type — the id only as far as Show IDs is on, eased
    auto &wl = r.app->project().windows();
    const std::string dv = r.svc->model().strips[1].devices.empty() ? std::string("dv_1") : r.svc->model().strips[1].devices[0].id;
    wl.openDevice(dv);
    r.settle();
    auto idDrawn = [&]() {
        double alpha = -1.0;
        for (const auto &d : r.wordsOf(*wl.devicePanel(dv)))
            if (contains(d.text, dv)) alpha = 1.0;
        return alpha > 0.0;
    };
    assert(wl.devicePanel(dv)->idsShown() == 0.0 && !idDrawn());
    r.cmd("settings set showIds=on");
    double mid = -1.0;
    for (int k = 0; k < 30 && mid < 0.0; ++k)
    {
        r.frame();
        if (wl.devicePanel(dv)->idsShown() > 0.0 && wl.devicePanel(dv)->idsShown() < 1.0) mid = wl.devicePanel(dv)->idsShown();
    }
    assert(mid > 0.0 && idDrawn());
    r.settle();
    assert(wl.devicePanel(dv)->idsShown() == 1.0 && idDrawn());
    pass("small things the frames showed: Home's heading at the grid's edge and no raw hex in a widget; the settings sheet min(900, window − 64) × min(700, window − 64); File › Save and View › Settings… name the keymap's key and follow it; a device window's id drawn only with Show IDs, eased (R-UI-18)");
}

static void test_the_menus_are_the_familys()
{
    // R-FAM-1: Settings… is File's (no button in the bar); a row's key is in its shortcut column, from the live keymap;
    // groups are divided by rules; a row that cannot act is disabled and its click does nothing; the keyboard walks an
    // open menu, its cursor washed eased
    sltest::Rig r("ui-fam-menus", 1280, 800);
    r.cmd("project new " + r.song("Family") + ".slp --bpm 120");
    r.settle();
    auto &ms = r.app->project().bar().menus();
    auto item = [&](int menu, const std::string &label) -> const arstro::cosmo_v2::MenuStrip::Item & {
        const int i = rowOf(ms, menu, label);
        if (i < 0) std::printf("    no row \"%s\"\n", label.c_str());
        assert(i >= 0);
        return ms.menu(menu).items[(size_t)i];
    };
    // no label carries a key; the keys are the keymap's, shown as their characters
    for (int m = 0; m < 4; ++m)
        for (const auto &it : ms.menu(m).items) assert(!contains(it.label, "(Ctrl") && !contains(it.label, "   ("));
    assert(item(0, "Settings\xE2\x80\xA6").shortcut == "Ctrl+," && item(0, "Save").shortcut == "Ctrl+S" && item(1, "Redo").shortcut == "Ctrl+Shift+Z");
    assert(item(1, "Copy Clip").shortcut == "Ctrl+C" && item(1, "Delete Clip").shortcut == "Delete" && item(3, "Zoom to Fit").shortcut.empty());
    // R-FAM-8: New, Open and Save As have the family's keys — shown, and pressed they are the host's pickers
    assert(item(0, "New Song\xE2\x80\xA6").shortcut == "Ctrl+N" && item(0, "Open\xE2\x80\xA6").shortcut == "Ctrl+O" && item(0, "Save As\xE2\x80\xA6").shortcut == "Ctrl+Shift+S");
    {
        int made = 0, opened = 0;
        std::string saveAs;
        r.app->onPickSongToCreate = [&] { ++made; };
        r.app->onPickSongToOpen = [&] { ++opened; };
        r.app->onPickSave = [&](const std::string &, const std::string &suggested, std::function<void(const std::string &)>) { saveAs = suggested; };
        r.key('N', true);
        r.key('O', true);
        r.key('S', true, true);
        assert(made == 1 && opened == 1 && saveAs == "Family.slp");
        r.app->onPickSongToCreate = nullptr;
        r.app->onPickSongToOpen = nullptr;
        r.app->onPickSave = nullptr;
    }
    // rules between groups; Show Agent last; the four menus in the family's order
    int rules = 0;
    for (const auto &it : ms.menu(0).items) rules += it.separator ? 1 : 0;
    assert(rules == 5 && ms.menu(0).items[3].separator && ms.menu(1).items[3].separator && ms.menu(3).items.back().label == "Show Agent");
    assert(ms.menu(0).items.back().label == "Home" && rowOf(ms, 0, "Settings\xE2\x80\xA6") == (int)ms.menu(0).items.size() - 3);
    // a new song: nothing to undo, no clip selected, nothing copied — those rows are disabled; the others are not
    assert(!item(1, "Undo").enabled && !item(1, "Redo").enabled && !item(1, "Copy Clip").enabled && !item(1, "Paste Clip").enabled &&
           !item(1, "Duplicate Clip").enabled && !item(1, "Delete Clip").enabled && !item(1, "Split Clip at the Time Bar").enabled && !item(2, "Quantize Clip").enabled);
    assert(item(0, "Save").enabled && item(2, "Add Bus").enabled && item(3, "Zoom to Fit").enabled);
    // a click on a disabled row does nothing, and the menu stays open
    r.click(world(ms, ms.titleRect(1)));
    r.settle();
    const size_t sent0 = r.sent.size();
    r.click(world(ms, ms.itemRect(1, rowOf(ms, 1, "Undo"))));
    r.settle();
    assert(ms.openIndex() == 1 && r.sent.size() == sent0);
    // the shortcut column: right-aligned — every key drawn ends on the same x
    {
        const artboard::Rect a = ms.shortcutRect(1, rowOf(ms, 1, "Undo")), b = ms.shortcutRect(1, rowOf(ms, 1, "Redo")), c = ms.shortcutRect(1, rowOf(ms, 1, "Delete Clip"));
        assert(a.w > 0.0 && b.w > a.w && std::fabs(a.right() - b.right()) < 0.01 && std::fabs(a.right() - c.right()) < 0.01);
        assert(a.x > ms.itemRect(1, 0).x + ms.itemRect(1, 0).w * 0.5); // in the row's right half
    }
    r.key(27); // Escape closes the open menu
    r.settle();
    assert(ms.openIndex() == -1);
    // an edit: Undo names it and is enabled; a clip selected enables the clip rows (no revision moved); copied: Paste too
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    assert(ms.menu(1).items[0].enabled && contains(ms.menu(1).items[0].label, "Undo ") && !item(1, "Copy Clip").enabled);
    r.app->project().timeline().selectClip("ac_1");
    r.frame();
    assert(item(1, "Copy Clip").enabled && item(1, "Delete Clip").enabled && item(2, "Quantize Clip").enabled && !item(1, "Paste Clip").enabled);
    r.click(world(ms, ms.titleRect(1)));
    r.settle();
    r.click(world(ms, ms.itemRect(1, rowOf(ms, 1, "Copy Clip"))));
    r.settle();
    assert(item(1, "Paste Clip").enabled);
    // the keyboard in an open menu: Down stands on the first row that can act — its wash eased, caught mid-way — Down
    // again skips nothing here, Enter runs the row (ONE line) and the menu closes
    r.click(world(ms, ms.titleRect(1)));
    r.settle();
    r.click(640.0, 500.0); // (the pointer leaves: the keyboard's cursor is its own) — a press outside closes; open again by the title
    r.settle();
    r.click(world(ms, ms.titleRect(1)));
    r.settle();
    r.move(640.0, 500.0);
    r.settle();
    r.key(40);
    double mid = -1.0;
    for (int k = 0; k < 20 && mid < 0.0; ++k)
    {
        r.frame();
        const double a = ms.itemHoverAmount(0);
        if (a > 0.0 && a < 1.0) mid = a;
    }
    assert(ms.cursorItem() == 0 && mid > 0.0);
    r.settle();
    assert(ms.itemHoverAmount(0) == 1.0);
    r.key(38); // Up from the first wraps to the last row that can act
    r.settle();
    assert(ms.cursorItem() == rowOf(ms, 1, "Split Clip at the Time Bar"));
    r.key(36); // Home
    r.settle();
    assert(ms.cursorItem() == 0);
    const size_t before = r.sent.size();
    r.key(13);
    r.settle();
    assert(r.sent.size() == before + 1 && r.sent.back() == "undo" && ms.openIndex() == -1);
    // Left / Right walk the menus; Space is not the menu's — it is still the keymap's
    r.click(world(ms, ms.titleRect(1)));
    r.settle();
    r.key(39);
    r.settle();
    assert(ms.openIndex() == 2);
    r.key(37);
    r.key(37);
    r.settle();
    assert(ms.openIndex() == 0);
    r.key(27);
    r.settle();
    // the accessible list of an open menu: its rows with their index, a rule left out, a disabled row said to be
    r.click(world(ms, ms.titleRect(1)));
    r.settle();
    {
        const auto nodes = r.app->accessibles();
        bool redo = false;
        for (const auto &n : nodes)
        {
            assert(n.key.rfind("menu.Edit.", 0) == 0 && n.key != "menu.Edit.3"); // row 3 is the rule
            if (n.key == "menu.Edit.1") redo = n.enabled && n.value == "Ctrl+Shift+Z"; // after the undo above there is a redo
        }
        assert(redo && nodes.size() == ms.menu(1).items.size() - 1);
    }
    r.key(27);
    r.settle();
    pass("the menus are the family's (R-FAM-1): Settings\xE2\x80\xA6 in File with the keymap's key, keys in the shortcut column (right-aligned) not the labels, rules between groups, rows that cannot act disabled (a click does nothing), enabled by an edit and by a selection; the keyboard walks an open menu, its cursor's wash caught mid-way");
}

static void test_closing_the_window_asks_and_the_title_says_unsaved()
{
    // R-FAM-2/3/8: the window's title follows the song and its unsaved state; closing the window with unsaved edits
    // raises the family's dialog — Save changes to "<name>"? · Cancel · Don't save · Save — and quits only on Save
    // (after the save) or Don't save; a saved song, or Home, quits at once
    sltest::Rig r("ui-fam-close", 1280, 800);
    int quits = 0;
    r.app->onQuit = [&] { ++quits; };
    r.settle();
    assert(r.app->windowTitle() == "Solaris"); // Home
    r.app->requestQuit();
    assert(quits == 1 && !r.app->confirm().isOpen()); // Home: nothing to lose
    r.cmd("project new " + r.song("Dusk") + ".slp --name Dusk");
    r.cmd("project save");
    r.settle();
    assert(r.app->windowTitle() == "Dusk \xE2\x80\x94 Solaris");
    r.app->requestQuit();
    assert(quits == 2 && !r.app->confirm().isOpen()); // saved: at once
    r.cmd("strip add --kind bus");
    r.settle();
    assert(r.app->windowTitle() == "*Dusk \xE2\x80\x94 Solaris");
    // unsaved: asked — the dialog eases in (caught mid-way), nothing quits
    auto &cf = r.app->confirm();
    const int lit0 = rgbAt(r, 40.0, 780.0).r + rgbAt(r, 40.0, 780.0).g + rgbAt(r, 40.0, 780.0).b; // a corner of the dock: the scrim will dim it
    r.app->requestQuit();
    r.frame();
    r.frame();
    const int litMid = rgbAt(r, 40.0, 780.0).r + rgbAt(r, 40.0, 780.0).g + rgbAt(r, 40.0, 780.0).b;
    assert(cf.isOpen() && quits == 2);
    r.settle();
    const int lit1 = rgbAt(r, 40.0, 780.0).r + rgbAt(r, 40.0, 780.0).g + rgbAt(r, 40.0, 780.0).b;
    if (!(lit1 < litMid && litMid < lit0)) std::printf("    scrim %d -> %d -> %d\n", lit0, litMid, lit1);
    assert(lit1 < litMid && litMid < lit0); // two frames in: part dimmed — the dialog eases in, it does not cut
    r.spying = true;
    r.frame();
    r.spying = false;
    bool title = false, body = false;
    for (const auto &d : r.spy.drawn)
    {
        title |= d.text == "Save changes to \"Dusk\"?";
        body |= contains(d.text, "Your changes will be lost");
    }
    assert(title && body && cf.buttonCount() == 3 && cf.buttonLabel(0) == "Cancel" && cf.buttonLabel(1) == "Don't save" && cf.buttonLabel(2) == "Save");
    // Cancel: the window stays, the song still unsaved
    cf.activate(0);
    r.settle();
    assert(quits == 2 && !cf.isOpen() && r.svc->model().dirty && r.app->screen() == "project");
    // Escape too
    r.app->requestQuit();
    r.settle();
    r.key(27);
    r.settle();
    assert(quits == 2 && !cf.isOpen());
    // Save: saved, THEN quit
    r.app->requestQuit();
    r.settle();
    cf.activate(2);
    r.settle();
    assert(quits == 3 && sentLine(r, "project save") && !r.svc->model().dirty && r.app->windowTitle() == "Dusk \xE2\x80\x94 Solaris");
    // Don't save: quit, nothing saved
    r.cmd("strip add --kind bus");
    r.settle();
    const size_t saves = (size_t)std::count(r.sent.begin(), r.sent.end(), std::string("project save"));
    r.app->requestQuit();
    r.settle();
    cf.activate(1);
    r.settle();
    assert(quits == 4 && (size_t)std::count(r.sent.begin(), r.sent.end(), std::string("project save")) == saves);
    // Home's path asks the same question
    r.cmd("project open " + r.song("Dusk") + ".slp");
    r.cmd("strip add --kind bus");
    r.settle();
    r.app->requestHome();
    r.settle();
    assert(cf.isOpen() && cf.buttonLabel(1) == "Don't save" && quits == 4);
    cf.activate(1);
    r.settle();
    assert(r.app->screen() == "home" && quits == 4 && r.app->windowTitle() == "Solaris");
    pass("closing the window asks (R-FAM-2): at once on Home or saved; unsaved, the family's dialog (R-FAM-3: Save changes to \"<name>\"? \xC2\xB7 Cancel \xC2\xB7 Don't save \xC2\xB7 Save, eased in) and it quits only on Save, after saving, or Don't save; the title is *<song> \xE2\x80\x94 Solaris, <song> \xE2\x80\x94 Solaris, Solaris (R-FAM-8)");
}

static void test_page_tabs_are_underlined()
{
    // R-FAM-5: the browser's and the dock's tabs switch a PAGE — words with a 2 px accent underline under the current
    // one, no box behind it; the underline travels between tabs, eased (caught between them)
    sltest::Rig r("ui-fam-tabs", 1280, 800);
    r.cmd("project new " + r.song("Tabs") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    using arstro::solaris_ui::Browser;
    using arstro::solaris_ui::MixerDock;
    auto &br = r.app->project().browser();
    auto &dock = r.app->project().dock();
    auto same = [](const Rgb &a, const Rgb &b) { return std::abs(a.r - b.r) <= 3 && std::abs(a.g - b.g) <= 3 && std::abs(a.b - b.b) <= 3; };
    // the browser: under the current tab the accent, 2 px at the bar's foot; inside the tab the bar's own ground
    {
        const artboard::Rect cur = world(br, br.tabRect(br.tab())), other = world(br, br.tabRect(Browser::kSong));
        const double foot = world(br, artboard::Rect{0, Browser::kTabsH, 0, 0}).y;
        assert(nearHex(rgbAt(r, cx(cur), foot - 1.0), kAccentHex, 24) && Browser::kTabUnderline == 2.0 && MixerDock::kTabUnderline == 2.0);
        assert(!warm(rgbAt(r, cx(cur), foot - 4.0)) && !warm(rgbAt(r, cx(other), foot - 1.0)));        // 2 px, and only under the current one
        assert(same(rgbAt(r, cur.x + 3.0, cur.y + 3.0), rgbAt(r, other.x + 3.0, other.y + 3.0)));      // no chip behind the current tab
        assert(same(rgbAt(r, cur.x + 3.0, cur.y + 3.0), rgbAt(r, world(br, artboard::Rect{2.0, 2.0, 0, 0}).x, world(br, artboard::Rect{2.0, 2.0, 0, 0}).y))); // … and no track behind the row
        // a click on Song: the underline on its way — the accent between the two tabs, under neither's centre yet
        r.click(other);
        r.frame();
        r.frame();
        r.frame();
        const double hx = world(br, artboard::Rect{br.tabHighlightX() + br.tabHighlightW() * 0.5, 0, 0, 0}).x;
        assert(br.tab() == Browser::kSong && hx > cx(cur) + 1.0 && hx < cx(other) - 1.0 && nearHex(rgbAt(r, hx, foot - 1.0), kAccentHex, 24));
        r.settle();
        assert(nearHex(rgbAt(r, cx(other), foot - 1.0), kAccentHex, 24) && !warm(rgbAt(r, cx(cur), foot - 1.0)));
    }
    // the dock: the same — Sources underlined; a click on Matrix, the underline caught between
    {
        const int matrix = dock.tabCount() - 1;
        const artboard::Rect cur = world(dock, dock.tabRect(dock.tab())), other = world(dock, dock.tabRect(matrix));
        const double foot = world(dock, artboard::Rect{0, MixerDock::kTabsH, 0, 0}).y;
        assert(nearHex(rgbAt(r, cx(cur), foot - 1.5), kAccentHex, 24) && !warm(rgbAt(r, cx(cur), foot - 4.5)) && !warm(rgbAt(r, cx(other), foot - 1.5)));
        assert(same(rgbAt(r, cur.x + 2.0, cur.y + 2.0), rgbAt(r, other.x + 2.0, other.y + 2.0))); // no chip
        const double x0 = dock.tabHighlightX();
        r.click(other);
        r.frame();
        r.frame();
        r.frame();
        const double x1 = dock.tabHighlightX();
        assert(dock.tab() == matrix && x1 > x0 && x1 < dock.tabRect(matrix).x);
        r.settle();
        assert(nearHex(rgbAt(r, cx(other), foot - 1.5), kAccentHex, 24) && !warm(rgbAt(r, cx(cur), foot - 1.5)));
    }
    // their accessible ids are the same
    r.app->project().dock().setTab(0);
    r.settle();
    bool bt = false, dt = false;
    for (const auto &n : r.app->accessibles())
    {
        bt |= n.key == "browser.tab.2" && n.role == "tab" && n.checked;
        dt |= n.key.rfind("dock.tab.", 0) == 0 && n.role == "tab";
    }
    assert(bt && dt);
    pass("page tabs are underlined (R-FAM-5): the browser's and the dock's tabs are words with a 2 px accent underline, no chip and no track; the underline travels between tabs, caught between them; their accessible ids unchanged");
}

static void test_home_is_the_familys()
{
    // R-FAM-7: the "Recent songs" header has a clock and the count; while there are songs a dashed "New song" card
    // ends the grid (it eases to its slot when a song goes, and fades when the last one does); with none: ONE sentence
    // and ONE outline button; the version is the build's
    sltest::Rig r("ui-fam-home", 1280, 800);
    int picks = 0;
    r.app->onPickSongToCreate = [&] { ++picks; };
    auto &home = r.app->home();
    auto drawn = [&] {
        r.spying = true;
        r.frame();
        r.spying = false;
        return r.spy.drawn;
    };
    auto count = [](const std::vector<sltest::Drawn> &d, const std::string &text) {
        int n = 0;
        for (const auto &x : d) n += x.text == text ? 1 : 0;
        return n;
    };
    // no songs: one sentence, one button (its words) — and no dashed card
    r.settle();
    {
        const auto d = drawn();
        assert(home.cardCount() == 0 && home.newCardAmount() == 0.0 && count(d, "No songs yet \xE2\x80\x94 start one.") == 1 && count(d, "Recent songs") == 1 && count(d, "0") == 1);
        assert(count(d, "New song") == 2); // the sidebar's action and the empty state's button — no third
        assert(count(d, std::string("solaris v") + SOLARIS_VERSION) == 1 && arstro::solaris_ui::HomeScreen::versionLabel() == std::string("solaris v") + SOLARIS_VERSION);
        r.click(world(home, home.emptyButtonRect()));
        assert(picks == 1);
        // the header: the clock before the words — a ring's stroke where the icon is, nothing where its centre's corner is
        const artboard::Rect ic = world(home, home.headingIconRect());
        int ring = 0;
        for (double x = ic.x - 1.0; x < ic.x + 4.0; x += 1.0) ring = std::max(ring, rgbAt(r, x, cy(ic)).r);
        if (!(ring > 60)) std::printf("    the clock's ring: %d\n", ring);
        assert(home.headingTextLeft() == home.headingLeft() + 21.0 && ring > 60 && rgbAt(r, ic.x + 0.5, ic.y + 0.5).r < 40);
    }
    // three songs: the dashed card is the fourth slot, the count says 3
    for (const char *n : {"One", "Two", "Three"})
    {
        r.cmd("project new " + r.song(n) + ".slp --name " + n);
        r.cmd("project save");
        r.cmd("project close");
    }
    r.settle();
    {
        const auto d = drawn();
        assert(home.cardCount() == 3 && home.newCardAmount() == 1.0 && count(d, "3") == 1 && count(d, "New song") == 2 && count(d, "No songs yet \xE2\x80\x94 start one.") == 0);
        const artboard::Rect last = home.cardLive(2), nc = home.newCardLive();
        assert(nc.w == last.w && nc.h == last.h && ((nc.y == last.y && nc.x > last.right()) || (nc.y > last.bottom() && nc.x == home.cardLive(0).x)));
        // dashed: along its top edge the border comes and goes; inside it is the page's ground (no filled card)
        const artboard::Rect w = world(home, nc);
        int on = 0, off = 0;
        for (double x = w.x + 2.0; x < w.right() - 2.0; x += 1.0) (rgbAt(r, x, w.y + 0.5).r > 30 ? on : off)++;
        const Rgb in = rgbAt(r, w.x + 20.0, w.y + 20.0), page = rgbAt(r, w.right() + 8.0, w.y + 20.0);
        assert(on > 20 && off > 20 && std::abs(in.r - page.r) <= 2);
        bool node = false;
        for (const auto &n : r.app->accessibles()) node |= n.key == "home.newCard" && n.role == "button";
        assert(node);
        r.click(w);
        assert(picks == 2);
    }
    // a song forgotten: the dashed card eases to the slot before — caught on its way
    {
        const artboard::Rect from = home.newCardLive(), to = home.cardLive(2);
        r.click(home.cardLive(2), 2);
        double mid = -1.0;
        for (int k = 0; k < 30 && mid < 0.0; ++k)
        {
            r.frame();
            const artboard::Rect now = home.newCardLive();
            if (home.cardCount() == 2 && (now.x != from.x || now.y != from.y) && (now.x != to.x || now.y != to.y)) mid = now.x;
        }
        assert(mid >= 0.0);
        r.settle();
        assert(home.newCardLive().x == to.x && home.newCardLive().y == to.y && home.newCardAmount() == 1.0);
    }
    // the last ones forgotten: it fades out (caught), the sentence and the button come back
    r.click(home.cardLive(1), 2);
    r.settle();
    r.click(home.cardLive(0), 2);
    double fading = -1.0;
    for (int k = 0; k < 30 && fading < 0.0; ++k)
    {
        r.frame();
        if (home.newCardAmount() > 0.0 && home.newCardAmount() < 1.0) fading = home.newCardAmount();
    }
    assert(fading > 0.0);
    r.settle();
    {
        const auto d = drawn();
        assert(home.cardCount() == 0 && home.newCardAmount() == 0.0 && count(d, "No songs yet \xE2\x80\x94 start one.") == 1 && count(d, "New song") == 2);
    }
    pass("Home is the family's (R-FAM-7): a clock and the count in the Recent songs header; a dashed New song card ends a grid with songs (it eases to its slot, fades with the last song); with none one sentence and one outline button; the version is the build's");
}

static void test_zoom_stays_at_the_pointer_and_has_no_floor()
{
    // R-UI-33 (user request 2026-12-07: "zoom unlimit; zoom … should be zoom at the mouse cursor, right now it wiggle"):
    // every frame of a Ctrl+wheel zoom the beat under the pointer stays under it (the scroll derived from the EASED zoom,
    // not eased on its own curve); the zoom still eases; out, the wheel goes on past Zoom to Fit to its 40th step
    sltest::Rig r("ui-zoom-anchor", 1280, 800);
    r.cmd("project new " + r.song("Zoom") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    r.cmd("clip duplicate ac_1 --at 1600");
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
    const double px = tw.x + 760.0, py = tw.y + 300.0;
    r.app->wheel(px, py, -1.0, true); // a step out first, so the view can scroll both ways
    r.settle();
    r.app->wheel(px, py, 0.0, false, true); // nothing
    for (int k = 0; k < 6; ++k) r.app->wheel(px, py, -3.0, false, true); // Shift+wheel: sideways, into the song
    r.settle();
    const double anchor = tl.xToBeat(px - tw.x);
    assert(anchor > 1.0);
    for (int notch = 0; notch < 3; ++notch)
    {
        r.app->wheel(px, py, 1.0, true);
        bool mid = false;
        for (int k = 0; k < 20; ++k)
        {
            r.frame();
            assert(std::fabs(tl.xToBeat(px - tw.x) - anchor) < 1e-6); // held, every frame — the wiggle was this drifting
            mid |= tl.zoomAnchored() && std::fabs(tl.pxPerBeat() - Timeline::kZoomPpb * std::pow(1.25, tl.zoomStep())) > 1e-3;
        }
        assert(mid); // the zoom itself eased
    }
    // out: past the old floor (8 steps, about 60 bars on a laptop) to the 40th step
    for (int k = 0; k < 60; ++k) { r.app->wheel(px, py, -1.0, true); r.frame(); }
    r.settle();
    assert(tl.zoomStep() == -Timeline::kZoomOutSteps && Timeline::kZoomOutSteps >= 40);
    r.write(r.dir + "/zoom-far.png");
    pass("Ctrl+wheel zoom (R-UI-33): the beat under the pointer held to 1e-6 every frame of the eased zoom; out to the 40th step, no 60-bar floor");
}

static void test_the_view_slides_at_the_edge()
{
    // R-TIME-9 (user request 2026-12-07: "when move time indicator to the edge, slide"): (a) a scrub held at the lanes'
    // right edge slides the view and the playhead goes with it (seeks sent); (b) playing, a playhead past 85 % of the
    // view slides it (eased) to 20 %
    sltest::Rig r("ui-edge-slide", 1280, 800);
    r.cmd("project new " + r.song("Edge") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    r.cmd("clip duplicate ac_1 --at 400");
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect ruler = world(tl, tl.rulerRect());
    const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
    const double y = ruler.y + Timeline::kRulerH * 0.25, right = tw.x + tl.width.value() - 6.0;
    assert(tl.scrollXLive() == 0.0);
    r.drag(tw.x + tl.beatToX(2.0), y, right, y, 6, false);
    const double head0 = tl.playheadBeat();
    for (int k = 0; k < 30; ++k) r.frame(); // held at the edge
    assert(tl.scrollXLive() > 100.0 && tl.playheadBeat() > head0 + 4.0);
    bool seekLate = false;
    for (const auto &l : r.sent) seekLate |= l.rfind("transport seek ", 0) == 0 && std::atof(l.c_str() + 15) > head0 + 4.0;
    assert(seekLate);
    r.app->pointer(2, right, y, 0, r.now);
    r.settle();
    // (b) playing: seek to just inside 85 % of the view, play, and watch the view slide
    r.cmd("transport seek 0");
    r.app->wheel(tw.x + 600.0, tw.y + 300.0, -30.0, false, true); // back to the start
    r.settle();
    const double viewW = tl.width.value() - Timeline::kHeaderW;
    const double at = (tl.scrollXLive() + 0.83 * viewW) / tl.pxPerBeat();
    r.cmd("transport seek " + Timeline::beatText(std::floor(at * 4.0) / 4.0));
    r.settle();
    const double before = tl.scrollXLive();
    r.cmd("transport play");
    bool slid = false, mid = false;
    for (int k = 0; k < 250 && !slid; ++k)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        r.frame();
        const double x = tl.playheadBeat() * tl.pxPerBeat() - tl.scrollXLive();
        mid |= tl.scrollXLive() > before + 1.0 && x > 0.25 * viewW; // on its way: eased, not a jump
        slid = std::fabs(x - 0.20 * viewW) < 0.05 * viewW && tl.scrollXLive() > before + 100.0;
    }
    r.cmd("transport stop");
    assert(slid && mid);
    pass("the edge (R-TIME-9): a scrub held at the right edge slides the view and seeks with it; playing, the playhead past 85 % slides the view, eased, to 20 %");
}

static void test_a_tracks_header_focuses_its_strip_in_the_mixer()
{
    // R-LANE-8 (user request 2026-12-07: "when click an instrument, focus to that instrument sources in mixer"): the
    // header click shows the strip's card in the dock — its page, scrolled into view, ringed for a moment (eased)
    sltest::Rig r("ui-focus-strip", 1024, 700);
    r.cmd("project new " + r.song("Focus") + ".slp --bpm 120");
    for (int k = 0; k < 12; ++k) r.cmd("clip add --instrument pulsar --at 0 --length 4"); // more cards than the dock shows
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &dock = r.app->project().dock();
    const std::string id = tl.rowStrip(0);
    assert(!id.empty());
    const auto dw = world(dock, artboard::Rect{0, 0, 0, 0});
    r.app->wheel(dw.x + 300.0, dw.y + 200.0, -40.0, false, true); // the dock scrolled to its far end: the first card off-screen
    r.settle();
    const auto before = dock.cardRect(id);
    assert(before.w <= 1.0 || before.right() <= 0.5);
    const auto m0 = world(tl, tl.muteRect(0));
    const auto hr = artboard::Rect{world(tl, artboard::Rect{0, 0, 0, 0}).x, m0.y, 0, 0};
    r.click(hr.x + 40.0, hr.y + 10.0);
    r.frame();
    r.frame();
    const double a = dock.focusAmount(id);
    assert(a > 0.0 && a < 1.0); // ringing in, eased
    r.pump(400.0);
    const auto after = dock.cardRect(id);
    assert(after.w > 1.0 && after.x >= 0.0 && after.right() <= dock.width.value() + 0.5 && dock.focusAmount(id) == 1.0);
    r.write(r.dir + "/focus.png");
    r.pump(2000.0);
    assert(dock.focusAmount(id) == 0.0); // and let go
    pass("a track's header (R-LANE-8): its strip's card scrolled into the dock's view and ringed, eased in, held, eased out");
}

static void test_a_strips_menu_mutes_and_solos_it()
{
    // R-MIX-22 (user request 2026-12-07: "can right click to mute or solo a bus"): a bus's menu begins Mute, Solo — ONE
    // line each; the next time it reads Unmute
    sltest::Rig r("ui-strip-mute", 1280, 800);
    r.cmd("project new " + r.song("Mute") + ".slp --bpm 120");
    r.cmd("strip add --kind bus --name Verb");
    r.settle();
    std::string bus;
    for (const auto &s : r.svc->model().strips) if (s.name == "Verb") bus = s.id;
    auto &dock = r.app->project().dock();
    for (int t = 0; t < 3 && dock.cardRect(bus).w <= 1.0; ++t) { dock.setTab(t); r.settle(); }
    const auto card = world(dock, dock.cardRect(bus));
    r.click(card.x + card.w * 0.5, card.y + 20.0, 2);
    r.settle();
    auto &menu = r.app->menu();
    assert(menu.isOpen() && menu.item(0).label == "Mute" && menu.item(1).label == "Solo");
    r.click(world(menu, menu.itemRect(0)));
    r.settle();
    bool muted = false;
    for (const auto &s : r.svc->model().strips) if (s.id == bus) muted = s.mute;
    assert(muted && sentLine(r, "set " + bus + ".mute=true"));
    r.click(card.x + card.w * 0.5, card.y + 20.0, 2);
    r.settle();
    assert(menu.isOpen() && menu.item(0).label == "Unmute");
    r.click(world(menu, menu.itemRect(1)));
    r.settle();
    assert(sentLine(r, "set " + bus + ".solo=true"));
    pass("a strip's menu (R-MIX-22): a bus's begins Mute / Solo — one `set` line each; muted, it reads Unmute");
}

static void test_right_clicking_an_s_unsolos_every_strip()
{
    // R-MIX-23 (user request 2026-12-07: "when right click solo button, if solo is turned on, deselect solo on all track"):
    // a right-click on ANY S — the dock's or a track header's — while something is soloed sends ONE line unsoloing them all;
    // with nothing soloed the strip's menu opens as before
    sltest::Rig r("ui-solo-clear", 1280, 800);
    r.cmd("project new " + r.song("Solos") + ".slp --bpm 120");
    r.cmd("clip add --instrument drumfactory --at 0 --length 4");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    auto &tl = r.app->project().timeline();
    auto &dock = r.app->project().dock();
    std::vector<std::string> ids;
    int row = -1;
    for (int i = 0; i < tl.rowCount(); ++i)
        if (!tl.rowStrip(i).empty()) { ids.push_back(tl.rowStrip(i)); row = i; }
    assert(ids.size() == 2);
    auto soloed = [&] { int n = 0; for (const auto &s : r.svc->model().strips) n += s.solo; return n; };
    // the track header's S
    r.cmd("set " + ids[0] + ".solo=true " + ids[1] + ".solo=true");
    r.settle();
    assert(soloed() == 2);
    const artboard::Rect so = world(tl, tl.soloRect(row));
    r.click(so.x + so.w * 0.5, so.y + so.h * 0.5, 2);
    r.settle();
    assert(soloed() == 0 && !r.app->menu().isOpen());
    assert(sentLine(r, "set " + ids[0] + ".solo=false " + ids[1] + ".solo=false") || sentLine(r, "set " + ids[1] + ".solo=false " + ids[0] + ".solo=false"));
    // the dock's S, on a strip that is NOT the soloed one
    r.cmd("set " + ids[0] + ".solo=true");
    r.settle();
    for (int t = 0; t < 3 && dock.soloRect(ids[1]).w <= 1.0; ++t) { dock.setTab(t); r.settle(); }
    const artboard::Rect ds = world(dock, dock.soloRect(ids[1]));
    assert(ds.w > 1.0);
    r.click(ds.x + ds.w * 0.5, ds.y + ds.h * 0.5, 2);
    r.settle();
    assert(soloed() == 0 && sentLine(r, "set " + ids[0] + ".solo=false") && !r.app->menu().isOpen());
    // nothing soloed: the strip's menu, as before (R-MIX-22)
    r.click(ds.x + ds.w * 0.5, ds.y + ds.h * 0.5, 2);
    r.settle();
    assert(r.app->menu().isOpen() && r.app->menu().item(1).label == "Solo");
    pass("right-clicking an S (R-MIX-23): with anything soloed, ONE `set` line unsolos every strip — header or dock; else the menu");
}

static void test_a_selections_clips_resize_together()
{
    // R-CLIP-13 (user request 2026-12-07: "when select multi sample and adjust duration of 1, all selected will be
    // adjusted"): the end of one clip in a selection dragged — every selected clip's length changes by the same beats while
    // held, ONE `set` line for all on release; the selection stays; a clip outside it is untouched
    sltest::Rig r("ui-resize-many", 1280, 800);
    r.cmd("project new " + r.song("Many") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.cmd("clip add --instrument pulsar --at 0 --length 8");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.settle();
    auto &tl = r.app->project().timeline();
    const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
    auto shiftClick = [&](const std::string &id) {
        const artboard::Rect c = world(tl, tl.clipRect(id));
        const double x = c.x + c.w * 0.5, y = c.y + c.h * 0.5;
        r.app->pointer(1, x, y, 0, r.now, false, true);
        r.app->pointer(0, x, y, 0, r.now, false, true);
        r.app->pointer(2, x, y, 0, r.now + 40.0, false, true);
        r.settle();
    };
    r.click(world(tl, tl.clipRect("ac_1")));
    r.settle();
    shiftClick("ac_2");
    assert(tl.clipSelected("ac_1") && tl.clipSelected("ac_2") && !tl.clipSelected("ac_3"));
    const double step = tl.snapStep();
    const artboard::Rect c1 = world(tl, tl.clipRect("ac_1"));
    const size_t before = r.sent.size();
    r.drag(c1.right() - 2.0, c1.y + c1.h * 0.5, tw.x + tl.beatToX(6.0), c1.y + c1.h * 0.5, 6, false);
    const double want = std::round(6.0 / step) * step, d = want - 4.0;
    assert(tl.resizing() && tl.clipLengthLive("ac_1") == want && tl.clipLengthLive("ac_2") == 8.0 + d && tl.clipLengthLive("ac_3") == 4.0);
    assert(r.sent.size() == before);
    r.app->pointer(2, tw.x + tl.beatToX(6.0), c1.y + c1.h * 0.5, 0, r.now);
    r.settle();
    assert(r.sent.size() == before + 1 && r.sent.back() == "set ac_1.length=" + Timeline::beatText(want) + " ac_2.length=" + Timeline::beatText(8.0 + d));
    double l1 = 0, l2 = 0, l3 = 0;
    for (const auto &c : r.svc->model().clips) (c.id == "ac_1" ? l1 : c.id == "ac_2" ? l2 : l3) = c.length;
    assert(l1 == want && l2 == 8.0 + d && l3 == 4.0);
    assert(tl.clipSelected("ac_1") && tl.clipSelected("ac_2") && !tl.clipSelected("ac_3"));
    pass("a selection's clips resize together (R-CLIP-13): one end dragged, each length changes by the same beats; one `set` line");
}

static void test_a_selections_fades_move_together()
{
    // R-CLIP-14 (user request 2026-12-07: "also fadeout fade in should apply too"): a fade handle of one audio clip in a
    // selection dragged — every selected audio clip shows the same fade while held, ONE `set` line for all on release
    sltest::Rig r("ui-fade-many", 1280, 800);
    r.cmd("project new " + r.song("Fades") + ".slp --bpm 120");
    r.cmd("clip add --src vox.wav --at 0 --length 4");
    r.cmd("clip add --src vox.wav --at 8 --length 4");
    r.cmd("clip add --src vox.wav --at 16 --length 4");
    r.settle();
    auto &tl = r.app->project().timeline();
    const auto &cs = r.svc->model().clips;
    const std::string a = cs[0].id, b = cs[1].id, c = cs[2].id;
    r.click(world(tl, tl.clipRect(a)));
    r.settle();
    {
        const artboard::Rect k = world(tl, tl.clipRect(b));
        r.app->pointer(1, cx(k), cy(k), 0, r.now, false, true);
        r.app->pointer(0, cx(k), cy(k), 0, r.now, false, true);
        r.app->pointer(2, cx(k), cy(k), 0, r.now + 40.0, false, true);
        r.settle();
    }
    assert(tl.clipSelected(a) && tl.clipSelected(b) && !tl.clipSelected(c));
    const artboard::Rect hi = world(tl, tl.fadeHandleRect(a, false));
    const size_t before = r.sent.size();
    r.drag(cx(hi), cy(hi), cx(hi) + 28.0, cy(hi), 6, false);
    assert(tl.clipFadeLive(a, false) == 1.0 && tl.clipFadeLive(b, false) == 1.0 && tl.clipFadeLive(c, false) == 0.0 && r.sent.size() == before);
    r.app->pointer(2, cx(hi) + 28.0, cy(hi), 0, r.now);
    r.settle();
    assert(r.sent.size() == before + 1 && r.sent.back() == "set " + a + ".fadeIn=1 " + b + ".fadeIn=1");
    assert(r.svc->model().clips[0].fadeIn == 1.0 && r.svc->model().clips[1].fadeIn == 1.0 && r.svc->model().clips[2].fadeIn == 0.0);
    const artboard::Rect ho = world(tl, tl.fadeHandleRect(b, true));
    r.drag(cx(ho), cy(ho), cx(ho) - 14.0, cy(ho), 6);
    r.settle();
    assert(r.sent.back() == "set " + a + ".fadeOut=0.5 " + b + ".fadeOut=0.5" && tl.clipSelected(a) && tl.clipSelected(b));
    pass("a selection's fades move together (R-CLIP-14): one handle dragged, every selected audio clip's fade; one `set` line");
}

static void test_an_export_shows_how_far_it_is()
{
    // R-RENDER-5 (user request 2026-12-07: "exporting song need more detail progress so user know if it being progress"):
    // while the render runs the card is repainted from inside it — the bar FILLS to the fraction (eased, never back), the
    // title says the stage and the percent, the detail the song's time done of its length and the time elapsed; then each
    // file written, k of n; it ends at 100 %
    sltest::Rig r("ui-render-progress", 1280, 800);
    r.cmd("project new " + r.song("Long") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 32");      // 16 s: many blocks
    r.cmd("note add " + r.svc->model().clips[0].pattern + " --pitch 57 --at 0 --length 1");
    r.settle();
    const std::string out = r.dir + "/long.wav";
    r.app->beginRender("render --out " + out + " --stems " + r.svc->model().strips[0].id, out);
    int guard = 0;
    while (r.progress.empty() && ++guard < 100) r.frame();
    assert(!r.progress.empty() && !r.app->renderRunning());
    const auto &p = r.progress;
    assert(p.front().stage == "render" && p.front().fraction == 0.0 && p.back().stage == "done" && p.back().fraction == 1.0);
    bool eased = false, timed = false, files = false;
    for (size_t i = 1; i < p.size(); ++i)
    {
        assert(p[i].fraction >= p[i - 1].fraction);                                    // never back
        if (p[i].live > 0.0 && p[i].live < p[i].fraction) eased = true;                // the fill catches up, eased
        if (p[i].stage == "render" && p[i].fraction > 0.3 && p[i].fraction < 0.8)
            timed = p[i].title.find('%') != std::string::npos && p[i].title.rfind("Rendering the mix", 0) == 0 &&
                    p[i].detail.find(" of 0:16") != std::string::npos && p[i].detail.find("elapsed") != std::string::npos;
        if (p[i].stage == "write" && p[i].file == 2 && p[i].files == 2) files = p[i].detail.rfind("File 2 of 2", 0) == 0;
    }
    assert(eased && timed && files);
    r.settle();
    assert(r.app->renderAmount() == 0.0);
    pass("an export shows how far it is (R-RENDER-5): the bar fills to the fraction, eased; stage, percent, song time, elapsed; file k of n");
}

static void test_a_click_after_a_pause_keeps_drawing()
{
    // D-32 (user report 2026-12-07: "really lag to open a midi … the UI got freeze when open midi track", desktop): an input
    // stamped its activity with the LAST frame's clock — seconds old after a pause — so the redraw window had closed before
    // it opened: a double-click drew one frame and the opening roll froze until the mouse moved. The rig draws every frame
    // and never saw it; this asks the App what the desktop asks it (needsRedraw) after an idle pause
    sltest::Rig r("ui-idle-click", 1280, 800);
    r.cmd("project new " + r.song("Idle") + ".slp --bpm 120");
    r.cmd("clip add --instrument pulsar --at 0 --length 4");
    r.cmd("notes add pt_1 \"C4@0:1 E4@1:1\"");
    r.settle();
    auto &tl = r.app->project().timeline();
    r.now += 5000.0;                                   // five idle seconds: no frame, no input
    assert(!r.app->needsRedraw(r.now));
    {
        // a click that opens nothing (empty lanes): only the after-input window keeps the hovers and the press drawn
        const auto lanes = world(tl, artboard::Rect{0, 0, 0, 0});
        const double ex = lanes.x + tl.width.value() - 40.0, ey = lanes.y + tl.height.value() - 20.0;
        r.app->pointer(1, ex, ey, 0, r.now);
        r.app->pointer(0, ex, ey, 0, r.now);
        r.app->pointer(2, ex, ey, 0, r.now + 40.0);
        r.now += 40.0;
        r.frame();
        assert(r.app->needsRedraw(r.now + 300.0)); // the stale stamp closed this window before it opened
        r.now += 5000.0;
    }
    const auto c = world(tl, tl.clipRect("ac_1"));
    r.app->pointer(0, cx(c), cy(c), 0, r.now);
    r.app->pointer(2, cx(c), cy(c), 0, r.now + 40.0);
    r.app->pointer(0, cx(c), cy(c), 0, r.now + 120.0);
    r.app->pointer(2, cx(c), cy(c), 0, r.now + 160.0);
    r.now += 160.0;
    assert(r.app->needsRedraw(r.now));                 // the click's frame
    r.frame();                                         // it stamps the activity with ITS clock
    assert(r.app->needsRedraw(r.now + 300.0));          // … so the roll's opening goes on being drawn
    auto &wl = r.app->project().windows();
    assert(wl.window("roll:pt_1") && wl.window("roll:pt_1")->appearing());
    // a window opened with no input at all (a script, the agent): it asks for its own frames while it appears
    r.settle();
    r.now += 5000.0;
    assert(!r.app->needsRedraw(r.now));
    wl.window("roll:pt_1")->close();
    r.frame();
    assert(r.app->needsRedraw(r.now + 50.0));
    pass("a click after a pause keeps drawing (D-32): its activity stamped by the next frame's clock, the opening roll drawn through; a window opening or closing on its own asks for frames");
}

static void test_an_audio_clip_draws_its_waveform()
{
    // R-UI-34 (user request 2026-12-07: "waveform of audio should show it's waveform"): the file's peaks over the span the
    // clip plays — a file silent then loud draws low then high; the waveform fades in as it arrives; reversed, mirrored
    sltest::Rig r("ui-waveform", 1280, 800);
    std::vector<float> swell(48000 * 2, 0.0f);
    for (size_t i = 48000; i < swell.size(); ++i) swell[i] = (float)(0.9 * std::sin(i * 0.05));
    sltest::rigSounds()["swell.wav"] = swell; // 1 s of silence, then 1 s loud
    r.cmd("project new " + r.song("Wave") + ".slp --bpm 120");
    r.cmd("clip add --src swell.wav --at 0 --length 4"); // 2 s at 120 bpm: the whole file
    r.frame();
    r.frame();
    auto &tl = r.app->project().timeline();
    std::string ac, src;
    for (const auto &c : r.svc->model().clips) if (c.kind == "audio") { ac = c.id; src = c.src; }
    const double w0 = tl.waveAmount(src);
    assert(w0 > 0.0 && w0 < 1.0); // arriving: fading in
    r.settle();
    assert(tl.waveAmount(src) == 1.0);
    r.app->wheel(world(tl, tl.clipRect(ac)).x + 10.0, 300.0, 6.0, true); // in, so the clip is wide
    r.settle();
    const auto cr = world(tl, tl.clipRect(ac));
    r.frame();
    auto column = [&](double fx) { // how many pixels down the clip's wave band are lit, at fraction fx of it
        int lit = 0;
        const int x = (int)(cr.x + cr.w * fx);
        for (int y = (int)(cr.y + 18); y < (int)(cr.bottom() - 3); ++y)
        {
            const uint32_t p = r.pixel(x, y);
            lit += (int)((p >> 16) & 255) + (int)((p >> 8) & 255) + (int)(p & 255) > 300 ? 1 : 0;
        }
        return lit;
    };
    const int quiet = column(0.25), loud = column(0.75);
    r.write(r.dir + "/waveform.png");
    assert(loud >= quiet + 8); // the loud half drawn tall, the silent half a line
    r.cmd("set " + ac + ".reverse=true");
    r.settle();
    r.frame();
    assert(column(0.25) >= column(0.75) + 8); // played backwards: the loud half first
    pass("an audio clip's waveform (R-UI-34): a silent-then-loud file drawn low then high, fading in as it arrives; reversed, mirrored");
}

int main(int argc, char **argv)
{
    // solaris_app_ui_tests [--only SUBSTR]: every test, or the ones whose name holds SUBSTR (as the shots' --only)
    // --shard i/n: every n-th from the i-th (1…n) — parts that run side by side, each in a SOLARIS_UI_TEST_DIR of its own
    std::string only;
    int shard = 1, shards = 1, at = 0;
    for (int i = 1; i + 1 < argc; i += 2)
        if (std::string(argv[i]) == "--only") only = argv[i + 1];
        else if (std::string(argv[i]) != "--shard" || std::sscanf(argv[i + 1], "%d/%d", &shard, &shards) != 2 || shards < 1) { std::fprintf(stderr, "--only <name> or --shard <i>/<n>\n"); return 2; }
#define RUN(test) do { if (std::string(#test).find(only) != std::string::npos && at++ % shards == shard - 1) test(); } while (0)
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    arstro::cosmo_v2::registerEmbeddedFonts();
    RUN(test_new_song_cross_fades_from_home);
    RUN(test_settings_combos_send_lines_and_ease);
    RUN(test_settings_in_pages);
    RUN(test_settings_folders);
    RUN(test_settings_plugin_folders);
    RUN(test_song_bar_and_keys);
    RUN(test_the_tempo_is_set_in_the_song_bar);
    RUN(test_space_returns_and_ctrl_space_stays);
    RUN(test_the_keys_are_the_machines);
    RUN(test_the_keyboard_section);
    RUN(test_the_history_tree);
    RUN(test_clips_are_copied_by_shift_drag_and_ctrl_c_v);
    RUN(test_clips_are_selected_by_a_box_and_handled_together);
    RUN(test_the_pointer_says_a_drag_resizes);
    RUN(test_an_automation_is_made_with_its_clip_and_sized_in_its_window);
    RUN(test_a_recovered_song_is_offered);
    RUN(test_a_midi_file_dropped_on_a_track);
    RUN(test_home_unsaved_confirm_and_recents);
    RUN(test_browser_tabs_and_sample_drag);
    RUN(test_instrument_drop_and_clip_drag);
    // RUN(test_an_instruments_face_is_an_analog_panel); — retired 2026-12-08: it drove Pulsar's machine face in Solaris's window, where the lab face is now (R-UI-36); that face is tested in the plugin's editor and the standalone
    RUN(test_true_positions_window_is_the_plugins_face);
    RUN(test_prisms_window_is_its_face);
    RUN(test_entangles_window_is_its_face);
    RUN(test_venturis_window_is_its_face);
    RUN(test_aethers_window_is_its_rack);
    RUN(test_files_dropped_from_outside_become_sample_strips);
    RUN(test_grands_window_is_its_face);
    RUN(test_zoom_stays_at_the_pointer_and_has_no_floor);
    RUN(test_the_view_slides_at_the_edge);
    RUN(test_a_tracks_header_focuses_its_strip_in_the_mixer);
    RUN(test_a_strips_menu_mutes_and_solos_it);
    RUN(test_right_clicking_an_s_unsolos_every_strip);
    RUN(test_a_selections_clips_resize_together);
    RUN(test_a_selections_fades_move_together);
    RUN(test_an_export_shows_how_far_it_is);
    RUN(test_an_audio_clip_draws_its_waveform);
    RUN(test_a_click_after_a_pause_keeps_drawing);
    RUN(test_drum_factorys_window_draws_through_the_grammar);
    // RUN(test_pulsars_face_is_a_machine); — retired 2026-12-08: it drove Pulsar's machine face in Solaris's window, where the lab face is now (R-UI-36); that face is tested in the plugin's editor and the standalone
    // RUN(test_pulsars_window_is_the_standalones); — retired 2026-12-08: it drove Pulsar's machine face in Solaris's window, where the lab face is now (R-UI-36); that face is tested in the plugin's editor and the standalone
    RUN(test_a_lane_is_an_instruments_track);
    RUN(test_midi_clips_are_made_looped_moved_and_listed);
    RUN(test_ruler_seek_keys_and_selection);
    RUN(test_the_mixers_numbers_bind_from_the_dock);
    RUN(test_ids_shown_and_copied);
    RUN(test_lists_travel_when_the_song_changes_shape);
    RUN(test_mixer_dock_strips);
    RUN(test_meters_and_the_loudness_window);
    RUN(test_the_export_sheet_is_one_render_line);
    RUN(test_an_instrument_track_is_armed_from_its_header);
    RUN(test_the_rack_shows_its_generator_apart_and_slides);
    RUN(test_a_scanned_instrument_plugin_is_offered_where_ours_are);
    RUN(test_an_effect_is_dragged_to_its_place);
    RUN(test_mixer_matrix_effects_and_device_panel);
    RUN(test_song_bar_menus_and_settings_sections);
    RUN(test_device_window_lists_parameters_and_binds_them);
    RUN(test_automation_clips_draw_and_edit_curves);
    RUN(test_automation_clips_copy_like_midi_clips);
    RUN(test_bezier_handles_and_the_automation_window);
    RUN(test_piano_roll_edits_the_pattern);
    RUN(test_the_rolls_lane_draws_the_wheels);
    RUN(test_the_rolls_note_tools);
    RUN(test_markers_on_the_ruler);
    RUN(test_the_caret_stands_where_the_text_ends);
    RUN(test_the_caret_is_moved_by_a_click_and_by_the_arrows);
    RUN(test_a_part_of_the_text_is_selected_copied_and_pasted);
    RUN(test_time_edits_from_the_ruler);
    RUN(test_lane_groups_on_the_timeline);
    RUN(test_an_input_line_from_the_browser_and_one_key_records);
    RUN(test_recording_audio_from_the_window);
    RUN(test_takes_under_their_clip);
    RUN(test_a_clips_fades_gain_and_edits);
    RUN(test_a_clip_warped_from_its_menu);
    RUN(test_tempo_changes_on_the_ruler);
    // RUN(test_presets_in_the_window); — retired 2026-12-08: it drove Pulsar's machine face or deck in Solaris's window, where the lab face is now (R-UI-36); those are tested in the plugin's editor and the standalone
    RUN(test_templates_in_the_window);
    RUN(test_the_sample_library_in_the_browser);
    RUN(test_the_roll_plays_its_clip);
    RUN(test_the_roll_sounds_what_is_made);
    RUN(test_the_rolls_selection_and_what_is_done_to_it);
    RUN(test_notes_copied_from_one_clips_roll_to_anothers);
    RUN(test_alt_wheel_changes_the_lane_shown);
    RUN(test_a_selection_is_edited_together_and_a_delete_is_silent);
    RUN(test_an_instrument_is_deleted_from_its_menu);
    RUN(test_an_instrument_is_duplicated_from_its_menu);
    RUN(test_the_dock_cards_fit_its_height);
    RUN(test_a_clip_is_trimmed_from_its_left_edge);
    RUN(test_the_right_button_erases_what_it_passes_and_an_edit_is_silent_while_playing);
    RUN(test_the_roll_copies_by_shift_drag_and_makes_notes_like_the_last);
    RUN(test_the_length_a_click_makes_and_a_window_resized);
    RUN(test_the_wheel_scrolls_sideways_with_shift);
    RUN(test_a_short_drag_lands_where_it_was_let_go);
    RUN(test_a_line_added_and_sources_relinked);
    RUN(test_a_strip_keys_a_later_compressor);
    RUN(test_the_loop_region_on_the_ruler);
    RUN(test_the_ruler_is_dragged);
    RUN(test_a_sample_dropped_on_a_drum_loads_it);
    RUN(test_a_sound_dropped_on_an_oscillator_becomes_its_table);
    RUN(test_pulsars_face_is_the_lab);
    RUN(test_a_plugins_device_window);
    RUN(test_a_vca_in_the_dock);
    RUN(test_per_strip_tools_in_the_dock);
    RUN(test_versions_from_the_song_bar);
    RUN(test_relink_and_collect_from_the_file_menu);
    RUN(test_the_session_view);
    RUN(test_the_video_window);
    RUN(test_the_video_lane);
    RUN(test_the_chords_band);
    RUN(test_export_with_the_video);
    RUN(test_conflicts_are_asked_in_a_sheet);
    RUN(test_the_ui_scale_and_high_contrast);
    RUN(test_the_keyboard_reaches_every_control);
    RUN(test_midi_learn_in_the_window);
    RUN(test_midi_ports_in_settings);
    RUN(test_an_instrument_is_fixed_to_a_port_from_its_menu);
    RUN(test_the_macros_window);
    RUN(test_the_macro_knobs_window);
    RUN(test_live_acoustic);
    RUN(test_live_acoustic_on_a_small_screen);
    RUN(test_a_surface_chosen_in_settings);
    RUN(test_the_cpu_in_the_song_bar);
    RUN(test_settings_puts_a_port_on_a_device);
    RUN(test_a_strip_freezes_from_its_menu);
    RUN(test_a_sample_is_heard_from_the_browser);
    RUN(test_the_grid_follows_the_zoom);
    RUN(test_the_window_speaks_the_language);             // R-ACCESS-2
    RUN(test_every_word_the_shell_draws_is_from_the_table);
    RUN(test_every_word_the_lanes_draw_is_from_the_table);
    RUN(test_every_word_the_dock_and_windows_draw_is_from_the_table);
    RUN(test_the_table_has_every_word_the_window_says);
    // the UI audit of 2026-11-17
    RUN(test_the_accent_never_stands_beside_red);
    RUN(test_a_toast_speaks_in_one_of_three_voices);
    RUN(test_a_render_from_the_window_is_seen_and_said);
    RUN(test_the_transport_has_loop_and_metronome);
    RUN(test_a_tracks_header_mutes_and_solos_its_strip);
    RUN(test_the_dock_takes_its_share_of_the_window);
    RUN(test_an_empty_song_offers_its_first_sound);
    RUN(test_the_lanes_show_where_they_are_and_fit_the_song);
    RUN(test_small_things_the_frames_showed);
    RUN(test_the_agent_panel_docks_beside_the_song);
    // the family standard (R-FAM), 2026-11-17
    RUN(test_the_menus_are_the_familys);
    RUN(test_closing_the_window_asks_and_the_title_says_unsaved);
    RUN(test_page_tabs_are_underlined);
    RUN(test_home_is_the_familys);
    std::printf("\n%d passed, 0 failed\n", passed);
    return 0;
}
