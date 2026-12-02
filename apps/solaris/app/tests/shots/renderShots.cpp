/*
 *  solaris_ui — solaris_app_shots: every named state as a PNG, headless (R-UI-6, design rule §8).
 *
 *  The REAL App over the REAL service (tests/Rig.h), the embedded faces registered first, a fixed
 *  16 ms clock. Every shot at 1440×900 AND 1024×640 unless --size; mid-transition shots stop
 *  between two frames of a tween on purpose.
 *
 *     solaris_app_shots [--outdir DIR] [--only SUBSTR] [--size WxH] [--check] [--list] [--model-json]
 *
 *  --check fails if any shot is a single colour (a blank frame is the cheapest broken state to miss).
 *
 *  --model-json: the web face's verification fixtures (MVVM, NTWB-11). Beside each PNG, per shot (named
 *  WITHOUT the size — give --size so one size writes them; without it the last size wins):
 *     <shot>.model.json      the AppModel the App drew, by the codec `state print --json` and the NTWB
 *                            `model` state use (modelToJson(m, false))
 *     <shot>.transport.json  the NTWB `transport` state for that model (NtwbAdapter::transportJson's keys)
 *     <shot>.view.json       best effort: the VIEW state the shot put the App in, which the web view-model
 *                            must be told (keys documented at writeView below)
 *  Written after the PNG and read-only on the App, so the PNGs are byte-identical with and without it.
 */
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../Rig.h"
#include "AppModelCodec.h"
#include "../../widgets/DevicePanel.h"
#include "../../widgets/PianoRoll.h"
#include <thread>
#include <chrono>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace
{
    struct Shot
    {
        std::string name;
        std::function<void(sltest::Rig &)> run;
        bool audio = true; // false: a machine with no output device — Play is refused (the refusal toast's shot)
    };

    // ── --model-json: the fixtures a web face is compared against ───────────────────────

    using arstro::solaris::Json;

    void writeText(const std::string &path, const std::string &text)
    {
        std::ofstream o(path, std::ios::binary);
        o << text;
    }

    Json pairOf(const float (&v)[2]) { return Json::array().push(Json::number(v[0])).push(Json::number(v[1])); }

    /** The NTWB `transport` state — apps/solaris/cli/NtwbAdapter.cpp transportJson, the same keys in the
     *  same order (the cli target is not linked here; keep the two in step). */
    Json transportJson(const arstro::solaris::AppModel &m)
    {
        Json t = Json::object();
        t.set("playing", m.transport.playing);
        t.set("position", m.transport.position);
        t.set("loopFrom", m.transport.loopFrom);
        t.set("loopTo", m.transport.loopTo);
        t.set("latencyMs", m.transport.latencyMs);
        t.set("masterPeak", pairOf(m.transport.masterPeak));
        Json peaks = Json::object();
        for (const auto &s : m.strips) peaks.set(s.id, pairOf(s.peak));
        t.set("peaks", peaks);
        t.set("audition", m.audition.file);
        t.set("auditionPlaying", m.audition.playing);
        t.set("auditionProgress", m.audition.progress);
        return t;
    }

    Json stringsOf(const std::vector<std::string> &v)
    {
        Json a = Json::array();
        for (const auto &s : v) a.push(Json::string(s));
        return a;
    }

    /** <shot>.view.json — the presentation the shot left the App in (none of it is in the model).
     *  Keys (absent = not applicable on that screen):
     *    app, shot, size {w, h}
     *    screen        home | project — the screen the App shows (its cross-fade's target)
     *    uiScale       the drawn scale, percent (R-ACCESS-1; eased toward settings.uiScale)
     *    contrast      the high-contrast amount drawn, 0..1
     *    language      the language drawn (R-ACCESS-2: settings.language resolved; mid-dissolve: the new one)
     *    toast         {text, refusal, amount} — the chip's words (in the language drawn) and presence
     *    settingsOpen, settingsSection   the Settings sheet and its rail's page
     *    exportOpen, relinkOpen, conflictsOpen, confirmOpen, historyOpen   the sheets and dialogs
     *    contextMenu   {open, items: [labels]} — the right-click menu
     *    focus         {key, held} — the keyboard's focus (R-ACCESS-1)
     *    menuOpen      the song bar's open menu index, -1 none (project only)
     *    project       {browserOpen, browserTab, dockOpen, dockTab, dockOnMatrix, sessionOpen,
     *                   windows: [open floating windows' keys: dev:<dv> | roll:<pt> | auto:<au> | loudness | video],
     *                   timeline {pxPerBeat (live), leftBeat (the beat at the lanes' left edge),
     *                             selectedClip, selectedClips}}
     */
    void writeView(sltest::Rig &r, const std::string &name, const std::string &base, int w, int h)
    {
        auto &app = *r.app;
        const auto &m = r.svc->model();
        Json v = Json::object();
        v.set("app", "solaris").set("shot", name);
        v.set("size", Json::object().set("w", w).set("h", h));
        v.set("screen", app.screen());
        v.set("uiScale", app.drawnUiScale() * 100.0);
        v.set("contrast", app.contrastAmount());
        v.set("language", app.drawnLanguage());
        v.set("toast", Json::object().set("text", app.toastText()).set("refusal", app.toastIsRefusal()).set("amount", app.toastAmount()));
        v.set("settingsOpen", app.settings().isOpen()).set("settingsSection", app.settings().section());
        v.set("exportOpen", app.exportSheet().isOpen()).set("relinkOpen", app.relinkSheet().isOpen());
        v.set("conflictsOpen", app.conflictsSheet().isOpen()).set("confirmOpen", app.confirm().isOpen());
        v.set("historyOpen", app.historyView().isOpen());
        Json items = Json::array();
        if (app.menu().isOpen())
            for (int i = 0; i < app.menu().itemCount(); ++i) items.push(Json::string(app.menu().item(i).label));
        v.set("contextMenu", Json::object().set("open", app.menu().isOpen()).set("items", items));
        v.set("focus", Json::object().set("key", app.focusKey()).set("held", app.focusHeld()));
        if (app.screen() == "project")
        {
            auto &ps = app.project();
            v.set("menuOpen", ps.bar().menus().openIndex());
            Json wins = Json::array();
            auto open = [&](const std::string &key) { if (ps.windows().isOpen(key)) wins.push(Json::string(key)); };
            for (const auto &s : m.strips)
                for (const auto &d : s.devices) open("dev:" + d.id);
            for (const auto &d : m.masterDevices) open("dev:" + d.id);
            for (const auto &p : m.patterns) open("roll:" + p.id);
            for (const auto &a : m.automations) open("auto:" + a.id);
            open("loudness");
            open("video");
            auto &tl = ps.timeline();
            v.set("project", Json::object()
                                 .set("browserOpen", ps.browserOpen())
                                 .set("browserTab", ps.browser().tab())
                                 .set("dockOpen", ps.dockOpen())
                                 .set("dockTab", ps.dock().tab())
                                 .set("dockOnMatrix", ps.dock().onMatrix())
                                 .set("sessionOpen", ps.sessionOpen())
                                 .set("windows", wins)
                                 .set("timeline", Json::object()
                                                      .set("pxPerBeat", tl.pxPerBeat())
                                                      .set("leftBeat", tl.xToBeat(arstro::solaris_ui::Timeline::kHeaderW))
                                                      .set("selectedClip", tl.selectedClip())
                                                      .set("selectedClips", stringsOf(tl.selectedClips()))));
        }
        writeText(base + ".view.json", v.dump());
    }

    void writeFixture(sltest::Rig &r, const std::string &outdir, const std::string &name, int w, int h)
    {
        const std::string base = outdir + "/" + name;
        const auto &m = r.svc->model();
        writeText(base + ".model.json", arstro::solaris::modelToJson(m, false).dump());
        writeText(base + ".transport.json", transportJson(m).dump());
        writeView(r, name, base, w, h);
    }

    void songWithStrips(sltest::Rig &r, const std::string &name)
    {
        r.cmd("project new \"" + r.song(name) + "\" --bpm 128 --name \"" + name + "\"");
        r.cmd("strip add --kind instrument --instrument drums --name Drums");
        r.cmd("clip add --strip ch_2 --length 16");
        r.cmd("note add pt_1 --pitch 36 --at 0");
        r.cmd("strip add --kind instrument --instrument synth --name Bass");
        r.cmd("clip add --strip ch_3 --length 16");
        std::ofstream(r.dir + "/vocal take 3.wav") << "RIFF"; // on disk, as a song's file is (the rig decodes it as a tone) — not "missing"
        r.cmd("clip add --src \"" + r.dir + "/vocal take 3.wav\" --at 8");
        r.cmd("strip add --kind bus --name Verb");
        r.cmd("send add ch_3 --to ch_5 --gain -8");
    }

    /** The song, with a rack on the bus and the master, and a few faders moved — so the mixer has something to show. */
    void mixedSong(sltest::Rig &r, const std::string &name)
    {
        songWithStrips(r, name);
        r.cmd("device add ch_5 --type reverb");
        r.cmd("device add ch_3 --type eq");
        r.cmd("device add master --type compressor");
        r.cmd("set ch_2.gain=-4.5 ch_3.pan=-0.35 ch_4.gain=-9 ch_4.pan=0.4 ch_4.mute=true ch_5.gain=-3");
        r.cmd("send add ch_4 --to ch_5 --gain -12 --pre");
    }
    using sltest::world;

    // R-AUTO-14: an automation's first clip
    std::string autoClipOf(sltest::Rig &r, const std::string &au)
    {
        for (const auto &c : r.svc->model().clips)
            if (c.automation == au) return c.id;
        return std::string();
    }
    // a song with a filter sweep under the bass and a one-beat pump on the vocal, repeated four beats, copied at bar 3
    void automationSong(sltest::Rig &r)
    {
        mixedSong(r, "Night Drive");
        r.cmd("auto create dv_2.filter.cutoff");
        r.cmd("auto point move au_1 --at 0 --value 300");
        r.cmd("auto point add au_1 --at 4 --value 4000 --shape smooth");
        r.cmd("auto point add au_1 --at 8 --value 900 --shape hold");
        r.cmd("auto point add au_1 --at 12 --value 600");
        r.cmd("auto create ch_4.gain");
        r.cmd("set au_2.length=1");
        r.cmd("auto point move au_2 --at 0 --value -24");
        r.cmd("auto point shape au_2 --at 0 --shape smooth");
        r.cmd("auto point add au_2 --at 0.5 --value 0");
        const std::string pump = autoClipOf(r, "au_2");
        r.cmd("set " + pump + ".length=4");
        r.cmd("clip duplicate " + pump + " --at 8");
    }

    // R-ASSIST-1: a song the analysis hears chords in — Night Drive with a pad playing C Am F G from bar 2, two beats
    // each, detected (the rig plays back the sound made here)
    void chordSong(sltest::Rig &r)
    {
        std::vector<float> x((size_t)(4 * 48000), 0.0f);
        const int triads[4][3] = {{60, 64, 67}, {57, 60, 64}, {53, 57, 60}, {55, 59, 62}};
        for (int k = 0; k < 4; ++k)
            for (int m : triads[k])
                for (long long i = k * 48000LL; i < (k + 1) * 48000LL; ++i)
                {
                    const double t = (i - k * 48000.0) / 48000.0;
                    x[(size_t)i] += (float)(0.2 * std::min(1.0, t / 0.005) * std::sin(2 * M_PI * 440.0 * std::pow(2.0, (m - 69) / 12.0) * t));
                }
        sltest::rigSounds()["pad-chords.wav"] = x;
        mixedSong(r, "Night Drive");
        std::ofstream(r.dir + "/pad-chords.wav") << "a sound"; // on disk: a file the song names is never "missing"
        r.cmd("clip add --src " + r.dir + "/pad-chords.wav --at 4 --lane new");
    }

    // R-PRESET-1: the presets shipped with the app, as the rig's factory folder (the shots never read the machine's)
    void shippedPresets(sltest::Rig &r)
    {
        const std::filesystem::path shipped = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path() / "presets";
        std::filesystem::remove_all(r.dir + "/presets");
        std::filesystem::create_directories(r.dir + "/presets/factory");
        std::filesystem::copy(shipped, r.dir + "/presets/factory", std::filesystem::copy_options::recursive);
        r.cmd("preset list");
    }

    // R-EDIT-1: a drum loop with its fades and a lifted gain, a second over its end (a crossfade), a reversed vocal
    void clipEditSong(sltest::Rig &r)
    {
        r.cmd("project new \"" + r.song("Edits") + ".slp\" --bpm 120");
        r.cmd("clip add --src drums.wav --at 0 --length 8");
        const std::string a = r.svc->model().clips.back().id;
        r.cmd("set " + a + ".fadeIn=0.5 " + a + ".fadeOut=0.5 " + a + ".gain=4");
        r.cmd("clip add --src drums.wav --at 6 --length 6");
        const std::string b = r.svc->model().clips.back().id;
        r.cmd("set " + b + ".gain=-6");
        r.cmd("clip add --src vox.wav --at 14 --length 4");
        r.cmd("set " + r.svc->model().clips.back().id + ".reverse=true");
    }

    std::vector<Shot> shots()
    {
        return {
            {"home-empty", [](sltest::Rig &r) { r.settle(); }},
            {"home-cards",
             [](sltest::Rig &r) {
                 for (const char *n : {"Night Drive", "Summer Demo", "Untitled 4", "Remix (radio edit, extended name that runs long)"})
                 {
                     songWithStrips(r, n);
                     r.cmd("project save");
                     if (std::string(n) == "Remix (radio edit, extended name that runs long)")
                         std::filesystem::remove(r.song("Untitled 4")); // one song moved away while this was open: its card says so
                     r.cmd("project close");
                 }
                 r.settle();
             }},
            {"settings-open",
             [](sltest::Rig &r) {
                 r.cmd("folder add \"/home/me/Music/Samples/Drum Kits/909\"");
                 r.cmd("folder add /home/me/Music/Loops");
                 r.cmd("settings set output=usb_interface bufferSize=128");
                 r.settle();
                 r.app->openSettings();
                 r.settle();
             }},
            {"settings-ports",   // R-DEV-1/5: the song's ports under the devices — Phones on the USB interface, Mic on its input
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("port add Phones --dir out");
                 r.cmd("port add Mic --dir in --channels 1");
                 r.cmd("devices list");
                 r.cmd("settings set port.Phones=usb_interface:0 port.Mic=usb_mic:0");
                 r.app->openSettings();
                 r.settle();
                 auto &st = r.app->settings();
                 st.revealRect(st.portFieldRect("Mic"));
                 r.settle();
             }},
            {"settings-ports-arriving", // a port added while the sheet is open, mid-grow
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("port add Phones --dir out");
                 r.cmd("devices list");
                 r.app->openSettings();
                 r.settle();
                 auto &st = r.app->settings();
                 st.revealRect(st.portFieldRect("Phones"));
                 r.settle();
                 r.cmd("port add Cue --dir out");
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"settings-folders",
             [](sltest::Rig &r) {
                 r.cmd("folder add \"/home/me/Music/Samples/Drum Kits/909\"");
                 r.cmd("folder add /home/me/Music/Loops");
                 r.settle();
                 r.app->openSettings();
                 r.settle();
                 r.click(r.app->settings().railRect(arstro::solaris_ui::SettingsSheet::kFolders));
                 r.settle();
             }},
            {"settings-mid-open",
             [](sltest::Rig &r) {
                 r.settle();
                 r.app->openSettings();
                 r.pump(3 * sltest::Rig::kFrameMs); // ~48 ms into the 150 ms fade
             }},
            {"settings-combo-open",
             [](sltest::Rig &r) {
                 // R-SET-6: the Sample rate combo's list, dropping (mid-reveal) over the page
                 r.settle();
                 r.app->openSettings();
                 r.settle();
                 r.click(r.app->settings().controlRect(arstro::solaris_ui::SettingsSheet::kRate));
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"settings-page-changing",
             [](sltest::Rig &r) {
                 // R-SET-5: Audio fading out as Playback fades in, the rail's highlight on its way
                 r.cmd("settings set metronome=on");
                 r.settle();
                 r.app->openSettings();
                 r.settle();
                 r.click(r.app->settings().railRect(arstro::solaris_ui::SettingsSheet::kPlayback));
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"settings-keyboard",
             [](sltest::Rig &r) {
                 // R-SET-4: re-keyed actions carry a dot, Reset is live; the section scrolled into the card
                 r.cmd("settings set key.transport.play=\"F5, Space\" key.song.redo=Ctrl+Y key.roll.octaveUp=none");
                 r.settle();
                 r.app->openSettings();
                 r.settle();
                 auto &s = r.app->settings();
                 r.click(s.railRect(arstro::solaris_ui::SettingsSheet::kKeyboard));
                 r.settle();
                 s.revealRect(s.keyChipRect("song.redo", 0));
                 r.settle();
             }},
            {"settings-key-listening",
             [](sltest::Rig &r) {
                 // mid-tween: a chip clicked cross-fades to "Press a key…", its width easing to the new label's
                 r.settle();
                 r.app->openSettings();
                 r.settle();
                 auto &s = r.app->settings();
                 r.click(s.railRect(arstro::solaris_ui::SettingsSheet::kKeyboard));
                 r.settle();
                 r.click(s.keyChipRect("transport.play", 0));
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"clip-copy-dragging",
             [](sltest::Rig &r) {
                 // R-CLIP-9: a clip in hand with Shift held — the original stays at full strength, a "+" on the copy
                 songWithStrips(r, "Copy");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect c = world(tl, tl.clipRect("ac_1"));
                 r.drag(c.x + 12.0, sltest::cy(c), c.x + 12.0 + (tl.beatToX(8.0) - tl.beatToX(0.0)), sltest::cy(c), 8, false, true);
                 r.settle();
             }},
            {"history-tree",
             [](sltest::Rig &r) {
                 // R-HIST-3: a branched history — an edit after two undos started a second line
                 songWithStrips(r, "Branches");
                 r.cmd("set ch_2.gain=-3");
                 r.cmd("set ch_3.pan=0.4");
                 r.cmd("undo");
                 r.cmd("undo");
                 r.cmd("set ch_4.gain=-6");
                 r.cmd("lane add Extra");
                 r.settle();
                 r.app->openHistory();
                 r.settle();
             }},
            {"history-tree-jumping",
             [](sltest::Rig &r) {
                 // mid-tween: a node clicked, the highlight on its way from the current node to it
                 songWithStrips(r, "Branches");
                 r.cmd("set ch_2.gain=-3");
                 r.cmd("set ch_3.pan=0.4");
                 r.cmd("undo");
                 r.cmd("undo");
                 r.cmd("set ch_4.gain=-6");
                 r.settle();
                 r.app->openHistory();
                 r.settle();
                 auto &hv = r.app->historyView();
                 const artboard::Point p = hv.nodePoint(hv.nodeCount() - 2);
                 r.click(p.x, p.y);
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"project-open",
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
             }},
            {"home-to-project-mid",
             [](sltest::Rig &r) {
                 r.settle();
                 r.cmd("project new \"" + r.song("Fresh") + "\" --name Fresh");
                 r.pump(8 * sltest::Rig::kFrameMs); // half-way through the 260 ms cross-fade
             }},
            {"toast-refusal",   // R-UI-15: an ERROR — Play on a machine with no output device, the service's sentence; a red bar
                                // and a crossed circle on a neutral border, under the song bar
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 r.click(r.app->project().bar().hitRect(1)); // Play — this rig has no output device (audio = false, below)
                 r.pump(300.0);
             },
             false},
            {"toast-in-mid",    // R-UI-15: the same toast three frames in — part faded, still above its place, sliding down into it
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 r.click(r.app->project().bar().hitRect(1));
                 r.pump(3 * sltest::Rig::kFrameMs);
             },
             false},
            {"toast-warning",   // R-UI-15: a WARNING — a song opened with two files missing: it is open, something is owed; an
                                // amber bar and a triangle
             [](sltest::Rig &r) {
                 const std::string lib = r.dir + "/Old Samples";
                 std::filesystem::create_directories(lib);
                 for (const char *f : {"/kick 909.wav", "/snare.wav"}) std::ofstream(lib + f) << "RIFF";
                 songWithStrips(r, "Night Drive");
                 r.cmd("clip add --src \"" + lib + "/kick 909.wav\" --at 0");
                 r.cmd("clip add --src \"" + lib + "/snare.wav\" --at 4");
                 r.cmd("project save");
                 const std::string path = r.svc->model().projectPath;
                 std::filesystem::remove_all(lib);
                 r.cmd("project close");
                 r.settle();
                 r.cmd("project open \"" + path + "\"");
                 r.pump(900.0);
             }},
            {"toast-replacing-mid", // R-UI-15: an info replacing that warning while it shows — the two cross-fading
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 r.app->dispatch("clip delete nothing_by_this_name");
                 r.pump(600.0);
                 r.app->pickTemplate(artboard::Point{60.0, 30.0}); // no templates here: it says how to make one
                 r.pump(6 * sltest::Rig::kFrameMs);
             }},
            {"rendering",       // R-RENDER-4: File › Render… — "Rendering…" whole over the song, the frame that stands while the
                                // service works (the line goes out with the next frame)
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 r.app->beginRender("render --out \"" + r.dir + "/Night Drive.wav\"", r.dir + "/Night Drive.wav");
                 for (int k = 0; k < 40 && r.app->renderAmount() < 1.0; ++k) r.frame();
             }},
            {"rendering-mid",   // … and three frames in: the scrim and the card part faded
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 r.app->beginRender("render --out \"" + r.dir + "/Night Drive.wav\"", r.dir + "/Night Drive.wav");
                 r.pump(3 * sltest::Rig::kFrameMs);
             }},
            {"rendered-toast",  // … and after: the modal gone, render.finished said — the file and the master's peak (an info)
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 r.app->beginRender("render --out \"" + r.dir + "/Night Drive.wav\"", r.dir + "/Night Drive.wav");
                 r.pump(900.0);
             }},
            {"transport-toggles", // R-TIME-4 amended: Loop and Metronome lit after Play (the loop's brace on the ruler), the
                                  // position, the tempo, the time signature
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.cmd("transport loop 4 12");
                 r.cmd("settings set metronome=on");
                 r.settle();
             }},
            {"transport-toggles-mid", // … Loop clicked off three frames ago: its light part-way out, the metronome's still on
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.cmd("transport loop 4 12");
                 r.cmd("settings set metronome=on");
                 r.settle();
                 r.click(world(r.app->project().bar(), r.app->project().bar().hitRect(arstro::solaris_ui::SongBar::kLoop)));
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"transport-learn-short", // R4: a MIDI learn waiting — at 1024 the signature and the CPU readout folded for its pill
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.cmd("map learn ch_2.gain");
                 r.settle();
             }},
            {"lane-mute-solo",  // R-LANE-4: the drums' track muted, the bass's soloed — M and S lit in their headers as in the dock
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.cmd("set ch_2.mute=true");
                 r.cmd("set ch_3.solo=true");
                 r.settle();
             }},
            {"lane-mute-solo-mid", // … the bass's M clicked three frames ago: its light part-way on
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 r.click(world(tl, tl.muteRect(1)));
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"song-empty",      // R-UI-16: a new song on a machine with no sample folder — the browser on Instruments, "Add an
                                // instrument" under the lanes' sentence, the mixer's "+ Strip"
             [](sltest::Rig &r) {
                 r.cmd("project new \"" + r.song("Untitled") + "\" --bpm 120 --name Untitled");
                 r.settle();
             }},
            {"song-empty-menu", // … its button clicked: the registry's instruments, dropping from under it
             [](sltest::Rig &r) {
                 r.cmd("project new \"" + r.song("Untitled") + "\" --bpm 120 --name Untitled");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 r.click(world(tl, tl.emptyButtonRect()));
                 r.settle();
             }},
            {"song-empty-leaving-mid", // … an instrument picked four frames ago: the empty state fading out as its track comes in
             [](sltest::Rig &r) {
                 r.cmd("project new \"" + r.song("Untitled") + "\" --bpm 120 --name Untitled");
                 r.settle();
                 r.cmd("clip add --instrument drums --at 0 --length 4");
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"lanes-long-song", // R-UI-17: a song wider than the view, scrolled part-way — the thumb along the lanes' foot
             [](sltest::Rig &r) {
                 r.cmd("project new \"" + r.song("Long Night") + "\" --bpm 120 --name \"Long Night\"");
                 for (int i = 0; i < 5; ++i) r.cmd("clip add --instrument synth --at " + std::to_string(i * 40) + " --length 24");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect l = world(tl, artboard::Rect{0, 0, tl.width.value(), tl.height.value()});
                 r.app->wheel(l.x + 400.0, l.y + 150.0, -18.0, false, true);
                 r.settle();
             }},
            {"lanes-zoom-to-fit", // … View › Zoom to Fit: the whole song in view, no thumb
             [](sltest::Rig &r) {
                 r.cmd("project new \"" + r.song("Long Night") + "\" --bpm 120 --name \"Long Night\"");
                 for (int i = 0; i < 5; ++i) r.cmd("clip add --instrument synth --at " + std::to_string(i * 40) + " --length 24");
                 r.settle();
                 r.app->project().timeline().zoomToFit();
                 r.settle();
             }},
            {"lanes-zoom-to-fit-mid", // … five frames into it: the zoom part-way, the thumb fading
             [](sltest::Rig &r) {
                 r.cmd("project new \"" + r.song("Long Night") + "\" --bpm 120 --name \"Long Night\"");
                 for (int i = 0; i < 5; ++i) r.cmd("clip add --instrument synth --at " + std::to_string(i * 40) + " --length 24");
                 r.settle();
                 r.app->project().timeline().zoomToFit();
                 r.pump(5 * sltest::Rig::kFrameMs);
             }},
            {"browser-instruments",
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 r.app->project().browser().setTab(1);
                 r.settle();
             }},
            {"browser-folder",
             [](sltest::Rig &r) {
                 r.cmd("folder add /music/Samples");
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 auto &b = r.app->project().browser();
                 const artboard::Rect row = b.rowRect(0);
                 r.click(row.x + 20.0 + b.x.value(), row.y + row.h * 0.5 + b.y.value());
                 r.settle();
             }},
            {"drag-sample-mid",
             [](sltest::Rig &r) {
                 r.cmd("folder add /music/Samples");
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 auto &b = r.app->project().browser();
                 r.click(b.rowRect(0).x + 20.0 + b.x.value(), b.rowRect(0).y + 10.0 + b.y.value());
                 r.settle();
                 const artboard::Rect row = b.rowRect(2);
                 auto &tl = r.app->project().timeline();
                 r.drag(row.x + 40.0 + b.x.value(), row.y + 10.0 + b.y.value(), tl.x.value() + tl.beatToX(6.0) + 3.0,
                        tl.y.value() + tl.rowRect(1).y + 20.0, 8, false); // held over the Bass lane at beat 6
                 r.pump(200.0);
             }},
            {"clip-dragging",
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect c = tl.clipRect("ac_3");
                 const double ox = tl.x.value(), oy = tl.y.value();
                 r.drag(ox + c.x + 8.0, oy + c.y + 10.0, ox + c.x + 8.0 + 4 * tl.pxPerBeat(), oy + tl.rowRect(0).y + 20.0, 8, false);
             }},
            {"clip-selected-zoomed",
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const double ox = tl.x.value(), oy = tl.y.value();
                 for (int i = 0; i < 3; ++i) r.app->wheel(ox + tl.beatToX(2.0), oy + 60.0, 1.0, true); // Ctrl+wheel: zoom in about beat 2
                 r.settle();
                 const artboard::Rect c = tl.clipRect("ac_1");                   // begins off-screen once zoomed:
                 r.click(ox + std::max(c.x, arstro::solaris_ui::Timeline::kHeaderW) + 30.0, oy + c.y + 20.0); // click its visible part
                 r.settle();
             }},
            {"lanes-zoomed-in",   // R-UI-10: twelve notches in — bars, beats, halves … thirty-seconds; the beats named; Snap 1/128
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const double ox = tl.x.value(), oy = tl.y.value();
                 for (int i = 0; i < 12; ++i) r.app->wheel(ox + tl.beatToX(8.0), oy + 60.0, 1.0, true); // about the vocal's start
                 r.settle();
             }},
            {"lanes-zoomed-out",  // R-UI-10: all the way out — bars only, every other bar named; Snap Bar
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const double ox = tl.x.value(), oy = tl.y.value();
                 for (int i = 0; i < 8; ++i) r.app->wheel(ox + tl.beatToX(0.0) + 1.0, oy + 60.0, -1.0, true);
                 r.settle();
             }},
            {"lanes-zoom-mid",    // mid Ctrl+wheel: a level caught mid-fade, the step's two names cross-fading
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const double ox = tl.x.value(), oy = tl.y.value();
                 for (int i = 0; i < 3; ++i) r.app->wheel(ox + tl.beatToX(8.0), oy + 60.0, 1.0, true);
                 r.pump(5 * sltest::Rig::kFrameMs);
             }},
            {"mixer-sources",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
             }},
            {"mixer-rack-sliding",   // R-FX-5a/5b: Bass's rack reordered from a shell — its reverb and EQ sliding past each other
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("device add ch_3 --type reverb");
                 r.settle();
                 std::string rev;
                 for (const auto &st : r.svc->model().strips)
                     if (st.id == "ch_3" && !st.devices.empty()) rev = st.devices.back().id;
                 r.cmd("device move " + rev + " --to 1");
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"mixer-effect-dragging",   // R-FX-5a: Bass's EQ in hand, below its reverb — the reverb moved up to make room
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("device add ch_3 --type reverb");
                 r.settle();
                 auto &d = r.app->project().dock();
                 const artboard::Rect e = world(d, d.chipRect("ch_3", 1)); // the EQ
                 const double step = d.chipRect("ch_3", 2).y - d.chipRect("ch_3", 1).y;
                 r.drag(e.x + 10.0, sltest::cy(e), e.x + 10.0, sltest::cy(e) + 1.3 * step, 8, false);
                 r.settle();
             }},
            {"mixer-buses",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.app->project().dock().setTab(1);
                 r.settle();
             }},
            {"mixer-tab-mid",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.app->project().dock().setTab(1);
                 r.pump(4 * sltest::Rig::kFrameMs); // the pages mid cross-fade, the highlight mid-slide
             }},
            {"browser-tab-mid", // R-FAM-5: the browser's tabs are underlined words — Song chosen four frames ago: the underline between
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.app->project().browser().setTab(arstro::solaris_ui::Browser::kSong);
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"mixer-matrix",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.app->project().dock().setTab(2);
                 r.settle();
             }},
            {"mixer-folded",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 auto &d = r.app->project().dock();
                 r.click(world(d, d.foldRect("ch_1")));
                 r.settle();
             }},
            {"device-panel",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 auto &d = r.app->project().dock();
                 r.click(world(d, d.chipRect("ch_3", 0))); // Bass's Basic Synth
                 r.settle();
             }},
            {"device-face-turning", // R-UI-12: a shell's change mid-turn — the knob on its way, the screen redrawn through it
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.app->project().windows().openDevice("dv_2");
                 r.settle();
                 r.cmd("set dv_2.filter.res=0.85 dv_2.filter.cutoff=900 dv_2.osc1.wave=square");
                 r.frame();
                 r.frame();
                 r.frame();
             }},
            {"piano-window", // R-INST-5: the piano's face — Hammer, Strings, Body, Pedals, Output, from the registry
             [](sltest::Rig &r) {
                 r.cmd("project new " + r.song("Prelude") + ".slp --bpm 66");
                 r.cmd("strip add --kind instrument --instrument piano --name Piano");
                 r.settle();
                 std::string dv;
                 for (const auto &st : r.svc->model().strips)
                     for (const auto &d : st.devices)
                         if (d.type == "piano" && dv.empty()) dv = d.id;
                 r.app->project().windows().openDevice(dv);
                 r.settle();
             }},
            {"wavetable-window", // R-INST-7: the wavetable's face — its two table oscillators, filter, envelopes, from the registry
             [](sltest::Rig &r) {
                 r.cmd("project new " + r.song("Tables") + ".slp --bpm 120");
                 r.cmd("strip add --kind instrument --instrument wavetable --name Tables");
                 r.settle();
                 std::string dv;
                 for (const auto &st : r.svc->model().strips)
                     for (const auto &d : st.devices)
                         if (d.type == "wavetable" && dv.empty()) dv = d.id;
                 r.cmd("set " + dv + ".osc1.posenv=0.4 " + dv + ".osc2.level=0.35");
                 r.app->project().windows().openDevice(dv);
                 r.settle();
             }},
            {"fm-window", // R-INST-8: the FM synth's face — four operators, the algorithm and feedback, from the registry
             [](sltest::Rig &r) {
                 r.cmd("project new " + r.song("Bells") + ".slp --bpm 120");
                 r.cmd("strip add --kind instrument --instrument fm --name Bells");
                 r.settle();
                 std::string dv;
                 for (const auto &st : r.svc->model().strips)
                     for (const auto &d : st.devices)
                         if (d.type == "fm" && dv.empty()) dv = d.id;
                 r.cmd("set " + dv + ".algorithm=5 " + dv + ".feedback=0.3");
                 r.app->project().windows().openDevice(dv);
                 r.settle();
             }},
            {"analog-window", // R-INST-13: the analog synth's face — oscillators with unison, the ladder, envelopes, the LFO
             [](sltest::Rig &r) {
                 r.cmd("project new " + r.song("Supersaw") + ".slp --bpm 150");
                 r.cmd("strip add --kind instrument --instrument analog --name Supersaw");
                 r.settle();
                 std::string dv;
                 for (const auto &st : r.svc->model().strips)
                     for (const auto &d : st.devices)
                         if (d.type == "analog" && dv.empty()) dv = d.id;
                 r.cmd("set " + dv + ".osc1.unison=7 " + dv + ".osc1.detune=0.45 " + dv + ".filter.cutoff=9000");
                 r.app->project().windows().openDevice(dv);
                 r.settle();
             }},
            {"pulsar-window", // R-INST-14, R-UI-19: Pulsar's face, drawn as hardware — cheeks, plates, knobs that stand, keys that light
             [](sltest::Rig &r) {
                 r.cmd("project new " + r.song("Halcyon") + ".slp --bpm 150");
                 r.cmd("strip add --kind instrument --instrument pulsar --name Pulsar");
                 r.settle();
                 std::string dv;
                 for (const auto &st : r.svc->model().strips)
                     for (const auto &d : st.devices)
                         if (d.type == "pulsar" && dv.empty()) dv = d.id;
                 r.cmd("set " + dv + ".osc1.unison=7 " + dv + ".osc1.detune=0.45 " + dv + ".filter.cutoff=5200 " + dv + ".filter.res=0.35 " + dv + ".filter.env=2.5");
                 r.app->project().windows().openDevice(dv);
                 r.settle();
             }},
            {"mixer-vca", // R-MIX-19: a VCA "Synths" at −6 dB moving two synth lines — its card names them, no meter; theirs say "VCA Synths −6.0"
             [](sltest::Rig &r) {
                 r.cmd("project new " + r.song("Groups") + ".slp --bpm 120");
                 r.cmd("clip add --instrument synth --at 0 --length 4");
                 r.cmd("clip add --instrument synth --at 0 --length 4");
                 r.cmd("strip add --kind vca --name Synths");
                 r.cmd("set ch_2.vca=Synths ch_3.vca=Synths ch_4.gain=-6");
                 r.settle();
             }},
            {"mixer-tools", // R-MIX-20: a synth inverted at 150 % width (Ø, "150%"), a solo-safe bus (its S ringed), the master's Mono lit
             [](sltest::Rig &r) {
                 r.cmd("project new " + r.song("Tools") + ".slp --bpm 120");
                 r.cmd("clip add --instrument synth --at 0 --length 4");
                 const std::string mx = r.svc->model().mixers[0].id;
                 r.cmd("strip add --kind bus --name Verb --mixer " + mx);
                 r.cmd("set ch_2.phase=on ch_2.width=150 ch_3.soloSafe=true");
                 r.cmd("transport mono on");
                 r.settle();
             }},
            {"song-versions", // R-VER: "Radio edit" open (the chip ringed in the accent), its menu the tree — main, Instrumental
                              // (frozen), Radio edit under it — then what a version can do
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("version new Instrumental");
                 r.cmd("version freeze Instrumental");
                 r.cmd("version new \"Radio edit\" --base Instrumental");
                 r.cmd("version open \"Radio edit\"");
                 r.settle();
                 auto &bar = r.app->project().bar();
                 r.click(world(bar, bar.hitRect(arstro::solaris_ui::SongBar::kVersion)));
                 r.settle();
             }},
            {"song-versions-mid", // R-VER: main opened from a shell — "Radio edit" giving way to "main", the ring going out, the chip narrowing
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("version new \"Radio edit\" --open");
                 r.settle();
                 r.cmd("version open main");
                 r.pump(5 * sltest::Rig::kFrameMs);
             }},
            {"session-view", // R-LAUNCH-1: View › Session — Verse playing (its fills, their loops' progress), the bass's Drop slot queued
                             // (its outline pulsing), an empty cell, + Scene, each column's ■, Back to Arrangement
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("pattern new --name \"Bass B\" --length 4");
                 r.cmd("pattern new --name Fill --length 1");
                 r.cmd("scene add Verse");
                 r.cmd("scene add Drop");
                 r.cmd("scene add Break");
                 const auto &m = r.svc->model();
                 std::string drums, bass, bassPt, drumPt;
                 for (const auto &s : m.strips)
                 {
                     if (s.name == "Drums") drums = s.id;
                     if (s.name == "Bass") bass = s.id;
                 }
                 for (const auto &c : m.clips)
                 {
                     if (c.track == drums && !c.pattern.empty()) drumPt = c.pattern;
                     if (c.track == bass && !c.pattern.empty()) bassPt = c.pattern;
                 }
                 r.cmd("slot add sc_1 " + drums + " --pattern " + drumPt);
                 r.cmd("slot add sc_1 " + bass + " --pattern " + bassPt);
                 r.cmd("slot add sc_2 " + drums + " --pattern " + drumPt + " --length 2");
                 r.cmd("slot add sc_2 " + bass + " --pattern pt_" + std::to_string(m.patterns.size() - 1));
                 r.cmd("slot add sc_3 " + drums + " --pattern pt_" + std::to_string(m.patterns.size()));
                 r.app->project().setSessionOpen(true);
                 r.settle();
                 r.cmd("launch sc_1");
                 r.pump(1500.0);
                 std::string queued;
                 for (const auto &sl : r.svc->model().slots)
                     if (sl.scene == "sc_2" && sl.strip == bass) queued = sl.id;
                 r.cmd("launch " + queued);
                 r.pump(400.0);
             }},
            {"session-view-mid", // R-LAUNCH-1: View › Session mid cross-fade — the lanes giving way to the grid
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("scene add Verse");
                 r.settle();
                 r.app->project().setSessionOpen(true);
                 r.pump(5 * sltest::Rig::kFrameMs);
             }},
            {"video-window", // R-VIDEO-1: View › Show Video — the song's picture at the time bar (the rig's dusk sky; its amber band's
                             // edge is the frame's time), letterboxed; the foot: the file, its size and rate, the picture's time
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 std::ofstream(r.dir + "/night-drive-cut.mp4") << "a picture"; // on disk: a file the song names is never "missing"
                 r.cmd("video set " + r.dir + "/night-drive-cut.mp4 --offset 0.5");
                 r.cmd("transport seek 9");
                 r.settle();
                 r.app->project().windows().openVideo();
                 r.settle();
             }},
            {"video-window-mid", // R-VIDEO-1: a jump mid cross-dissolve — the frame at beat 9 giving way to the frame at beat 17
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 std::ofstream(r.dir + "/night-drive-cut.mp4") << "a picture"; // on disk: a file the song names is never "missing"
                 r.cmd("video set " + r.dir + "/night-drive-cut.mp4 --offset 0.5");
                 r.cmd("transport seek 9");
                 r.settle();
                 r.app->project().windows().openVideo();
                 r.settle();
                 r.cmd("transport seek 17");
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"video-lane", // R-VIDEO-1: the picture's row between the ruler and the lanes — its span from bar 1's second beat, its
                           // thumbnails (the rig's dusk sky: the amber band's edge each tile's time), its name pinned at the left
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 std::ofstream(r.dir + "/night-drive-cut.mp4") << "a picture";
                 r.cmd("video set " + r.dir + "/night-drive-cut.mp4 --offset 0.5");
                 r.pump(2000.0); // the thumbnails decoded, a few a frame, and faded in
             }},
            {"video-lane-dragging", // R-VIDEO-1: the picture's span held by the pointer, two beats on — ringed, nothing sent yet
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 std::ofstream(r.dir + "/night-drive-cut.mp4") << "a picture";
                 r.cmd("video set " + r.dir + "/night-drive-cut.mp4 --offset 0.5");
                 r.pump(2000.0);
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect sr = world(tl, tl.videoSpanRect());
                 const double y = sr.y + sr.h * 0.5, x = sr.x + 40.0;
                 r.drag(x, y, x + 2.0 * tl.pxPerBeat(), y, 8, false);
             }},
            {"chords-band", // R-ASSIST-1: the song's chords at the ruler's foot — C Am F G over the pad's clip, the lanes under them
             [](sltest::Rig &r) {
                 chordSong(r);
                 r.settle();
                 r.cmd("chords detect " + r.svc->model().clips.back().id);
                 r.settle();
             }},
            {"chords-band-growing", // R-ASSIST-1: just detected — the band growing in, the lanes sliding down, each chord fading in
             [](sltest::Rig &r) {
                 chordSong(r);
                 r.settle();
                 r.cmd("chords detect " + r.svc->model().clips.back().id);
                 r.pump(2 * sltest::Rig::kFrameMs); // a third of the way
             }},
            {"chords-menu", // R-ASSIST-1: the band right-clicked — the ruler's menu: Detect chords from the mix, Clear chords
             [](sltest::Rig &r) {
                 chordSong(r);
                 r.settle();
                 r.cmd("chords detect " + r.svc->model().clips.back().id);
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect band = world(tl, artboard::Rect{tl.beatToX(13.0), arstro::solaris_ui::Timeline::kRulerH + 4.0, 1.0, 1.0});
                 r.click(band.x, band.y, 2);
                 r.settle();
             }},
            {"conflicts-sheet", // R-COLLAB-1: another window changed the song's file — the bass and the tempo changed both ways: the
                                // sheet asks, each row its lines here and in the file, Keep Mine / Take Theirs
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("project save");
                 arstro::solaris::SolarisService other(sltest::fakeHost(r.dir));
                 std::string err;
                 const std::string song = r.svc->model().projectPath;
                 other.dispatchText("project open \"" + song + "\"", err);
                 other.dispatchText("set ch_3.gain=-9", err);
                 other.dispatchText("set project.bpm=124", err);
                 other.dispatchText("strip add --kind bus --name Chorus", err);
                 other.dispatchText("project save", err);
                 r.cmd("set ch_3.gain=-2");
                 r.cmd("set project.bpm=132");
                 r.cmd("project sync");
                 r.settle();
             }},
            {"conflicts-answered-mid", // R-COLLAB-1: the tempo answered "mine" — its row fading out where it is, the bass's sliding up
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("project save");
                 arstro::solaris::SolarisService other(sltest::fakeHost(r.dir));
                 std::string err;
                 other.dispatchText("project open \"" + r.svc->model().projectPath + "\"", err);
                 other.dispatchText("set ch_3.gain=-9", err);
                 other.dispatchText("set project.bpm=124", err);
                 other.dispatchText("project save", err);
                 r.cmd("set ch_3.gain=-2");
                 r.cmd("set project.bpm=132");
                 r.cmd("project sync");
                 r.settle();
                 r.click(r.app->conflictsSheet().mineRect("project:bpm"));
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"ui-scale-150", // R-ACCESS-1: the whole window drawn at 150 % — the song view laid out in the logical size it leaves
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("settings set uiScale=150");
                 r.settle();
             }},
            {"ui-scale-mid", // R-ACCESS-1: mid-zoom from 100 % to 150 % — laid out each frame at the scale drawn
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.cmd("settings set uiScale=150");
                 r.pump(5 * sltest::Rig::kFrameMs);
             }},
            {"high-contrast", // R-ACCESS-1: High contrast — black, white text, light quiet text, solid borders; the accent kept
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("settings set highContrast=on");
                 r.settle();
             }},
            {"keyboard-focus", // R-ACCESS-1: the keyboard's focus on the Bass fader — its ring, the accent's
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.key(9);
                 for (int i = 0; i < 80 && r.app->focusKey() != "dock.ch_3.fader"; ++i) r.key(9);
                 r.settle();
             }},
            {"keyboard-focus-mid", // R-ACCESS-1: Tab from the Bass fader to its pan — the ring travelling between them
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.key(9);
                 for (int i = 0; i < 80 && r.app->focusKey() != "dock.ch_3.fader"; ++i) r.key(9);
                 r.settle();
                 r.key(9);
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"home-vi", // R-ACCESS-2: Home in Vietnamese — its words from lang/vi.strings, a recent song's name its own
             [](sltest::Rig &r) {
                 r.cmd("settings set language=vi");
                 r.cmd("project new \"" + r.song("Night Drive") + ".slp\""); // quoted: the name has a space (it was refused, and the shot showed no card)
                 r.cmd("strip add --kind bus");
                 r.cmd("project save");
                 r.cmd("project close");
                 r.settle();
             }},
            {"menus-vi", // R-ACCESS-2: the song in Vietnamese, the File menu open — Tệp, its items; the song's names its own
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("settings set language=vi");
                 r.settle();
                 auto &ms = r.app->project().bar().menus();
                 r.click(sltest::world(ms, ms.titleRect(0)));
                 r.settle();
             }},
            {"settings-vi", // R-ACCESS-2: Settings › Interface in Vietnamese — the Language row first, its list open
             [](sltest::Rig &r) {
                 r.cmd("settings set language=vi");
                 r.settle();
                 r.app->openSettings();
                 r.settle();
                 auto &st = r.app->settings();
                 st.showSection(arstro::solaris_ui::SettingsSheet::kInterface);
                 r.settle();
                 r.click(st.controlRect(arstro::solaris_ui::SettingsSheet::kLanguage));
                 r.settle();
             }},
            {"home-pseudo", // R-ACCESS-2: Home in the pseudo-language — every word the table's, a third longer, in brackets
             [](sltest::Rig &r) {
                 r.cmd("settings set language=en-XA");
                 r.settle();
             }},
            {"settings-pseudo", // R-ACCESS-2: Settings › Audio in the pseudo-language — the longest words, each fitting its room
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("settings set language=en-XA");
                 r.settle();
                 r.app->openSettings();
                 r.settle();
             }},
            {"lanes-vi", // R-ACCESS-2: the song in Vietnamese — the browser's tabs and rows, the lanes, the ruler's Snap and markers;
                         // the song's own names, the registry's and the mixer's (part 3b) as they are
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("marker add Intro --at 0 --length 4");
                 r.cmd("settings set language=vi");
                 r.app->project().browser().setTab(1);
                 r.settle();
             }},
            {"lanes-pseudo", // R-ACCESS-2: the same in the pseudo-language — the lanes' side's words a third longer, fitting
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("marker add Intro --at 0 --length 4");
                 r.cmd("settings set language=en-XA");
                 r.app->project().browser().setTab(2);
                 r.settle();
             }},
            {"dock-vi", // R-ACCESS-2: the mixer in Vietnamese — its cards, a send, the master — and a synth's face and the
                        // roll open over it; the registry's words (a parameter's, a module's) and the song's names as they are
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("settings set language=vi");
                 r.settle();
                 const auto &m = r.svc->model();
                 for (const auto &st : m.strips)
                     if (st.kind == "instrument" && !st.devices.empty()) { r.app->project().windows().openDevice(st.devices[0].id); break; }
                 if (!m.patterns.empty()) r.app->project().windows().openRoll(m.patterns[0].id);
                 r.settle();
             }},
            {"dock-pseudo", // R-ACCESS-2: the same in the pseudo-language — the dock's and the windows' words a third longer, fitting
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("settings set language=en-XA");
                 r.settle();
                 const auto &m = r.svc->model();
                 if (!m.patterns.empty()) r.app->project().windows().openRoll(m.patterns[0].id);
                 r.app->project().windows().openLoudness();
                 r.settle();
             }},
            {"language-dissolve-mid", // R-ACCESS-2: English giving way to Vietnamese — the whole window dissolving, caught a third of the way
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.cmd("settings set language=vi");
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"launch-recorded", // R-LAUNCH-1: what a recorded launch leaves — the bass cut at bar 2 and again at bar 3, its tail starting
                                // into its pattern (offset), the session's riff between on its lane
             [](sltest::Rig &r) {
                 r.cmd("project new " + r.song("Recorded") + ".slp --bpm 120");
                 r.cmd("clip add --instrument synth --at 0 --length 4");          // pt_1, ac_1
                 r.cmd("set pt_1.length=3");
                 r.cmd("notes add pt_1 \"A2@0:0.5 A2@1:0.5 C3@2:0.5\"");
                 r.cmd("pattern new --name Riff --length 1");                     // pt_2
                 r.cmd("notes add pt_2 \"F#5@0:0.5 A5@0.5:0.25\"");
                 const std::string lane = r.svc->model().clips[0].lane;
                 r.cmd("clip add --strip ch_2 --pattern pt_2 --lane " + lane + " --at 4 --length 4");
                 r.cmd("clip duplicate ac_1 --at 8");
                 r.cmd("set ac_3.length=8 ac_3.offset=8");
                 r.settle();
             }},
            {"relink-window", // R-COLLECT-1: File › Relink… on a song whose three samples moved — each row its name, the folder
                              // it was in and what uses it (a version's clip as vr_1:…), Locate…; Search a Folder… and Done
             [](sltest::Rig &r) {
                 const std::string lib = r.dir + "/Old Samples";
                 std::filesystem::create_directories(lib);
                 for (const char *f : {"/kick 909.wav", "/Vox lead take 3.wav", "/snare.wav"}) std::ofstream(lib + f) << "RIFF";
                 r.cmd("project new " + r.song("Moved") + ".slp --bpm 120");
                 r.cmd("clip add --src \"" + lib + "/kick 909.wav\" --at 0");
                 r.cmd("clip add --src \"" + lib + "/Vox lead take 3.wav\" --at 4");
                 r.cmd("version new Dub --open");
                 r.cmd("clip add --src \"" + lib + "/snare.wav\" --at 8");
                 r.cmd("version open main");
                 std::filesystem::remove_all(lib);
                 r.cmd("project files --missing"); // what the File menu's Relink… asks first
                 r.settle();
                 r.app->relinkSheet().show(r.svc->model());
                 r.settle();
             }},
            {"relink-found-mid", // R-COLLECT-1: one found — its row fading out where it was, the next two sliding up, the card shrinking
             [](sltest::Rig &r) {
                 const std::string lib = r.dir + "/Old Samples";
                 std::filesystem::create_directories(lib);
                 for (const char *f : {"/kick 909.wav", "/Vox lead take 3.wav", "/snare.wav"}) std::ofstream(lib + f) << "RIFF";
                 std::ofstream(r.dir + "/kick 909.wav") << "RIFF";
                 r.cmd("project new " + r.song("Moved") + ".slp --bpm 120");
                 r.cmd("clip add --src \"" + lib + "/kick 909.wav\" --at 0");
                 r.cmd("clip add --src \"" + lib + "/Vox lead take 3.wav\" --at 4");
                 r.cmd("clip add --src \"" + lib + "/snare.wav\" --at 8");
                 std::filesystem::remove_all(lib);
                 r.cmd("project files --missing");
                 r.settle();
                 r.app->relinkSheet().show(r.svc->model());
                 r.settle();
                 r.cmd("project relink \"" + lib + "/kick 909.wav\" --to \"" + r.dir + "/kick 909.wav\"");
                 r.pump(2 * sltest::Rig::kFrameMs);
             }},
            {"tuner-window", // R-FX-17: a tuner's window while a synth holds A4 — the note large, the needle in tune, the rest small
             [](sltest::Rig &r) {
                 r.cmd("project new " + r.song("Tune") + ".slp --bpm 120");
                 r.cmd("clip add --instrument synth --at 0 --length 16");
                 r.cmd("note add pt_1 --pitch 69 --at 0 --length 16");
                 r.cmd("set dv_1.osc2.level=0");                        // one saw: its period A4's
                 r.cmd("device add ch_2 --type tuner");
                 r.settle();
                 r.app->project().windows().openDevice("dv_2");
                 r.settle();
                 r.cmd("transport play");
                 for (int k = 0; k < 90; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
             }},
            {"effect-window", // R-UI-12: an effect keeps its parameter list
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.app->project().windows().openDevice("dv_3");
                 r.settle();
             }},
            {"device-window-bound",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("auto create dv_2.filter.cutoff");
                 r.cmd("set dv_2.filter.res=0.62");          // the last change: lit
                 r.cmd("set dv_2.osc2.level=\"=0.5 + 0.25 * sin(beat * pi)\"");
                 r.settle();
                 auto &d = r.app->project().dock();
                 r.click(world(d, d.chipRect("ch_3", 0)));    // Bass's Basic Synth
                 r.click(world(d, d.chipRect("ch_3", 1)));    // and its EQ, on top
                 r.settle();
                 r.app->project().windows().window("dev:dv_2")->open(); // back to the front
                 r.settle();
             }},
            {"automation-clips",   // R-AUTO-14: the sweep's clip on its track under the bass; the pump's, a beat repeated four times
                                    // (the first pass bright, the repeats fainter, a seam at each), copied at bar 3 — linked ×2
             [](sltest::Rig &r) {
                 automationSong(r);
                 r.settle();
             }},
            {"clips-box-select",   // R-CLIP-11: a box drawn from the empty space after the song, back over every lane — the clips it
                                    // touches (MIDI, audio, automation) lit, the last reached still easing in
             [](sltest::Rig &r) {
                 automationSong(r);
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect origin = world(tl, artboard::Rect{0, 0, 0, 0});
                 const artboard::Rect top = world(tl, tl.rowRect(0)), bottom = world(tl, tl.rowRect(tl.rowCount() - 1));
                 const double x0 = origin.x + tl.beatToX(19.0), x1 = origin.x + tl.beatToX(9.5);
                 r.drag(x0, top.y + 8.0, x1, bottom.bottom() - 8.0, 8, false);
                 r.pump(3 * sltest::Rig::kFrameMs);
             }},
            {"clips-selection-dragging", // R-CLIP-11: the selection in hand — every selected clip carried with the one held, the
                                         // originals dimmed where they were
             [](sltest::Rig &r) {
                 automationSong(r);
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect origin = world(tl, artboard::Rect{0, 0, 0, 0});
                 const artboard::Rect top = world(tl, tl.rowRect(0)), bottom = world(tl, tl.rowRect(tl.rowCount() - 1));
                 r.drag(origin.x + tl.beatToX(19.0), top.y + 8.0, origin.x + tl.beatToX(9.5), bottom.bottom() - 8.0, 8, true);
                 r.settle();
                 const artboard::Rect c = world(tl, tl.clipRect("ac_1")); // the drums, on the first row at both sizes
                 r.drag(c.x + 12.0, sltest::cy(c), c.x + 12.0 + (tl.beatToX(4.0) - tl.beatToX(0.0)), sltest::cy(c), 8, false);
                 r.settle();
             }},
            {"automation-clips-easing", // R-AUTO-14: the pump's dip moved from a shell — both its clips' curves easing there at once
             [](sltest::Rig &r) {
                 automationSong(r);
                 r.settle();
                 r.cmd("auto point move au_2 --at 0 --value -6");
                 r.pump(5 * sltest::Rig::kFrameMs);
             }},
            {"mixer-bound",   // R-MIX-16: faders, a pan, a send and the master driven by formulas, each saying what drives it
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("auto create ch_3.gain");                                  // Bass's fader rides an automation
                 r.cmd("auto point move au_1 --at 0 --value -18");
                 r.cmd("auto point add au_1 --at 8 --value 0 --shape smooth");
                 r.cmd("set ch_2.gain=\"=ch_3.gain - 2\"");                        // the drums follow it: a link
                 r.cmd("set ch_2.pan=\"=0.6 * sin(beat * pi / 4)\"");              // an auto-pan
                 r.cmd("set sd_1.gain=\"=au_1 - 6\"");                             // the send rides it too
                 r.cmd("set project.masterGain=\"=-2 + 2 * sin(beat * pi / 8)\"");
                 r.cmd("transport seek 3");                                        // the values where the transport is
                 r.settle();
             }},
            {"show-ids",      // R-UI-11: every id beside its name — lanes, clips, automations, the dock, a device's rows
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("auto create dv_2.filter.cutoff");
                 r.cmd("settings set showIds=on");
                 r.settle();
                 auto &d = r.app->project().dock();
                 r.click(world(d, d.chipRect("ch_3", 0)));                        // Bass's Basic Synth: its rows' addresses
                 r.settle();
             }},
            {"show-ids-mid",  // mid-transition: the ids fading in (View › Show IDs), the names giving way
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.cmd("settings set showIds=on");
                 r.frame();
                 r.frame();
                 r.frame();
                 r.frame();
             }},
            {"copied-toast",  // R-UI-15: an INFO — a copy says so; no bar, a neutral border (the accent is not a toast colour)
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 auto &d = r.app->project().dock();
                 r.click(world(d, d.faderRect("ch_3")), 2);
                 r.settle();
                 auto &menu = r.app->menu();
                 for (int i = 0; i < menu.itemCount(); ++i)
                     if (menu.item(i).label == "Copy Address") { r.click(menu.itemRect(i)); break; }
                 r.pump(300.0);
             }},
            {"automation-bezier",   // R-AUTO-10: bezier points with their handles, Interstellar's model drawn by the engine's keys
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("auto create dv_2.filter.cutoff");
                 r.cmd("auto point move au_1 --at 0 --value 80");
                 r.cmd("auto point add au_1 --at 6 --value 6000 --shape bezier");
                 r.cmd("auto point shape au_1 --at 6 --speed-in 2500 --influence-in 55 --speed-out -900 --influence-out 40");
                 r.cmd("auto point add au_1 --at 14 --value 300");
                 r.cmd("auto create ch_3.pan");
                 r.cmd("auto point move au_2 --at 0 --value -0.8");
                 r.cmd("auto point shape au_2 --at 0 --shape bezier --speed-out 0 --influence-out 80");
                 r.cmd("auto point add au_2 --at 8 --value 0.7 --shape bezier");
                 r.cmd("auto point shape au_2 --at 8 --speed-in 0.35 --influence-in 45 --speed-out -0.1 --influence-out 60");
                 r.cmd("auto point add au_2 --at 13 --value -0.4 --shape smooth");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect lanes = world(tl, tl.rowRect(0));
                 r.app->wheel(lanes.x + 400.0, lanes.y + 10.0, -4.0); // the small window: the rows are under the dock until scrolled to
                 r.settle();
             }},
            {"automation-length",   // R-AUTO-14: an automation a beat long — its window's Length combo open on "1 beat"; its rest, its clips
             [](sltest::Rig &r) {
                 mixedSong(r, "Pump");
                 r.cmd("auto create ch_3.gain");
                 r.cmd("set au_1.length=1");
                 r.cmd("auto point move au_1 --at 0 --value -18");
                 r.cmd("auto point add au_1 --at 0.5 --value 0");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect lanes = world(tl, tl.rowRect(0));
                 r.app->wheel(lanes.x + 400.0, lanes.y + 10.0, -4.0); // the small window: its row is under the dock until scrolled to
                 r.settle();
                 const artboard::Rect clip = world(tl, tl.clipRect(autoClipOf(r, "au_1")));
                 r.click(clip.x + 30.0, clip.y + 6.0);
                 r.click(clip.x + 30.0, clip.y + 6.0);                   // its window: a double-click on its clip's name
                 r.settle();
             }},
            {"automation-window",   // R-AUTO-11: a double-click on its clip — its facts, all the model's
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("auto create dv_2.filter.cutoff");
                 r.cmd("auto point move au_1 --at 0 --value 300");
                 r.cmd("auto point add au_1 --at 6 --value 3000 --shape bezier");
                 r.cmd("auto point shape au_1 --at 6 --speed-in 700 --influence-in 55 --speed-out -250 --influence-out 40");
                 r.cmd("auto point add au_1 --at 14 --value 500 --shape hold");
                 r.cmd("set dv_2.osc2.level=\"=0.4 + 0.0001 * au_1\"");
                 r.cmd("transport seek 5");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect lanes = world(tl, tl.rowRect(0));
                 r.app->wheel(lanes.x + 400.0, lanes.y + 10.0, -4.0); // the small window: its row is under the dock until scrolled to
                 r.settle();
                 const artboard::Rect clip = world(tl, tl.clipRect(autoClipOf(r, "au_1")));
                 r.click(clip.x + 30.0, clip.y + 6.0);
                 r.click(clip.x + 30.0, clip.y + 6.0);                   // its window: a double-click on its clip's name
                 r.settle();
             }},
            {"piano-roll",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 // a bassline: roots and fifths, the offbeats softer
                 const int line[8][2] = {{45, 110}, {45, 70}, {52, 100}, {45, 72}, {48, 112}, {48, 68}, {55, 96}, {50, 80}};
                 for (int i = 0; i < 8; ++i)
                     r.cmd("note add pt_2 --pitch " + std::to_string(line[i][0]) + " --at " + std::to_string(i * 0.5) + " --length " +
                           (i % 2 ? "0.25" : "0.5") + " --vel " + std::to_string(line[i][1]));
                 r.settle();
                 r.app->project().windows().openRoll("pt_2");
                 r.settle();
             }},
            {"piano-roll-copy-dragging",   // R-ROLL-12: two notes selected, Shift-dragged a bar on — the originals where they are, a
                                           // "+" beside the note in hand
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 const int line[8][2] = {{45, 110}, {45, 70}, {52, 100}, {45, 72}, {48, 112}, {48, 68}, {55, 96}, {50, 80}};
                 for (int i = 0; i < 8; ++i)
                     r.cmd("note add pt_2 --pitch " + std::to_string(line[i][0]) + " --at " + std::to_string(i * 0.5) + " --length " +
                           (i % 2 ? "0.25" : "0.5") + " --vel " + std::to_string(line[i][1]));
                 r.settle();
                 r.app->project().windows().openRoll("pt_2");
                 r.settle();
                 auto &roll = *r.app->project().windows().roll("pt_2");
                 const artboard::Rect a = world(roll, roll.noteRect(52, 1.0)), b = world(roll, roll.noteRect(48, 2.0));
                 r.click(a.x + 4.0, sltest::cy(a));
                 r.pump(500.0);
                 r.app->pointer(0, b.x + 4.0, sltest::cy(b), 0, r.now, false, true);
                 r.app->pointer(2, b.x + 4.0, sltest::cy(b), 0, r.now, false, true);
                 r.pump(500.0);
                 const double bar = roll.beatToX(4.0) - roll.beatToX(0.0);
                 r.drag(a.x + 4.0, sltest::cy(a), a.x + 4.0 + bar, sltest::cy(a), 8, false, true);
                 r.settle();
             }},
            {"piano-roll-alt-wheel",   // R-ROLL-13: two notes selected, the Bend lane turned four notches up by Alt+wheel — the lane
                                       // raised under them only, the points still easing up, nothing sent yet
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("note add pt_2 --pitch 45 --at 0 --length 1");
                 r.cmd("note add pt_2 --pitch 48 --at 1 --length 1");
                 r.cmd("note add pt_2 --pitch 52 --at 2.5 --length 1.5");
                 r.cmd("expr set pt_2 \"0:0 3:-0.4\" --lane bend");
                 r.settle();
                 r.app->project().windows().openRoll("pt_2");
                 auto &roll = *r.app->project().windows().roll("pt_2");
                 roll.setLane(arstro::solaris_ui::PianoRoll::LaneBend);
                 r.settle();
                 const artboard::Rect a = world(roll, roll.noteRect(45, 0.0)), b = world(roll, roll.noteRect(48, 1.0));
                 r.click(a.x + 4.0, sltest::cy(a));
                 r.pump(500.0);
                 r.app->pointer(0, b.x + 4.0, sltest::cy(b), 0, r.now, false, true);
                 r.app->pointer(2, b.x + 4.0, sltest::cy(b), 0, r.now, false, true);
                 r.pump(500.0);
                 for (int k = 0; k < 4; ++k) { r.app->wheel(a.x + 4.0, sltest::cy(a), 1.0, false, false, true); r.frame(); }
                 r.pump(3 * sltest::Rig::kFrameMs);
             }},
            {"piano-roll-bend",   // R-MIDI-3: the lane below on Bend — a dip and a rise through its points
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("note add pt_2 --pitch 45 --at 0 --length 2");
                 r.cmd("note add pt_2 --pitch 48 --at 2 --length 2");
                 for (auto [at, v] : {std::pair<const char *, const char *>{"0", "0"}, {"0.5", "-0.5"}, {"1.5", "0.25"}, {"2", "0"}, {"3", "0.8"}})
                     r.cmd(std::string("expr add pt_2 --lane bend --at ") + at + " --value " + v);
                 r.settle();
                 r.app->project().windows().openRoll("pt_2");
                 r.app->project().windows().roll("pt_2")->setLane(arstro::solaris_ui::PianoRoll::LaneBend);
                 r.settle();
             }},
            {"piano-roll-tools",   // R-ROLL-11: D minor — the rows off it dimmed; a stamped chord; the lane on Chance, faint notes
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("pattern scale pt_2 D minor");
                 r.cmd("notes add pt_2 \"D3@0:0.5:110 F3@0.5:0.25:80:0.5 A3@1:0.5:100 C4@1.5:0.25:70:0.25 D4@2:0.5:105:0.75\"");
                 r.cmd("note add pt_2 --chord D --octave 3 --at 3 --length 1"); // D minor's own: D F A
                 r.settle();
                 r.app->project().windows().openRoll("pt_2");
                 auto *roll = r.app->project().windows().roll("pt_2");
                 roll->setLane(arstro::solaris_ui::PianoRoll::LaneChance);
                 roll->setChord(true, "m7");
                 r.settle();
             }},
            {"piano-roll-scale-fading",   // R-ROLL-11: the scale just changed (D minor → D major) — the rows mid-fade
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("pattern scale pt_2 D minor");
                 r.cmd("notes add pt_2 \"D3@0:0.5 F3@0.5:0.5 A3@1:0.5 D4@2:0.5\"");
                 r.settle();
                 r.app->project().windows().openRoll("pt_2");
                 r.settle();
                 r.cmd("pattern scale pt_2 D major");
                 r.frame();
                 r.frame();
                 r.frame();
                 r.frame();
             }},
            {"piano-roll-playing",   // R-ROLL-6: its ▶ lit, the clip looping, the playhead where it is heard
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 const int line[8][2] = {{45, 110}, {45, 70}, {52, 100}, {45, 72}, {48, 112}, {48, 68}, {55, 96}, {50, 80}};
                 for (int i = 0; i < 8; ++i)
                     r.cmd("note add pt_2 --pitch " + std::to_string(line[i][0]) + " --at " + std::to_string(i * 0.5) + " --length " +
                           (i % 2 ? "0.25" : "0.5") + " --vel " + std::to_string(line[i][1]));
                 r.settle();
                 r.app->project().windows().openRoll("pt_2");
                 r.settle();
                 std::string ac;
                 for (const auto &c : r.svc->model().clips)
                     if (c.pattern == "pt_2" && ac.empty()) ac = c.id;
                 r.cmd("transport play --clip " + ac);
                 for (int k = 0; k < 50; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
             }},
            {"ruler-cue",   // R-TIME-7: playing — the cue's outlined mark where Stop takes the time bar back
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("transport seek 2");
                 r.settle();
                 r.cmd("transport play");
                 for (int k = 0; k < 70; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
             }},
            {"piano-roll-note-in",   // mid-transition: a note fading in where it was clicked
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("note add pt_2 --pitch 45 --at 0 --length 1");
                 r.settle();
                 r.app->project().windows().openRoll("pt_2");
                 r.settle();
                 r.cmd("note add pt_2 --pitch 52 --at 1 --length 1");
                 r.frame();
                 r.frame();
                 r.frame();
             }},
            {"step-mode",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 for (int s = 0; s < 16; ++s)
                 {
                     const std::string at = std::to_string(s * 0.25);
                     if (s % 4 == 0 && s) r.cmd("note add pt_1 --pitch 36 --at " + at + " --length 0.25");
                     if (s % 8 == 4) r.cmd("note add pt_1 --pitch 39 --at " + at + " --length 0.25");
                     if (s % 2 == 0) r.cmd("note add pt_1 --pitch 42 --at " + at + " --length 0.25 --vel " + (s % 4 ? "70" : "100"));
                     if (s % 4 == 2) r.cmd("note add pt_1 --pitch 46 --at " + at + " --length 0.25 --vel 90");
                 }
                 r.settle();
                 auto &wl = r.app->project().windows();
                 wl.openRoll("pt_1");
                 wl.roll("pt_1")->setMode(arstro::solaris_ui::PianoRoll::Steps);
                 r.settle();
             }},
            {"browser-audition",   // R-EDM-9: a sample being heard, its row filling as it plays
             [](sltest::Rig &r) {
                 r.cmd("folder add /music/Samples");
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 auto &b = r.app->project().browser();
                 r.click(world(b, b.rowRect(0)));
                 r.settle();
                 for (int i = 0; i < b.rowCount(); ++i)
                     if (b.row(i).label == "808 kick.wav") { r.click(world(b, b.rowRect(i))); break; }
                 std::this_thread::sleep_for(std::chrono::milliseconds(900)); // the preview runs on the clock: let it get going
                 r.move(10.0, 600.0);                                          // the pointer away: the fill, not the hover
                 r.pump(400.0);
             }},
            {"sampler-window",   // R-EDM-8: a sampler names its sound; its parameters from the registry
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("strip add --kind instrument --instrument sampler --name \"Vox Chop\" --sample \"" + r.dir + "/vocal take 3.wav\"");
                 std::string dv;
                 for (const auto &st : r.svc->model().strips)
                     for (const auto &d : st.devices)
                         if (d.type == "sampler") dv = d.id;
                 r.cmd("set " + dv + ".mode=one-shot " + dv + ".start=0.25 " + dv + ".reverse=on");
                 r.settle();
                 r.app->project().windows().openDevice(dv);
                 r.settle();
             }},
            {"markers",   // R-ARR-1: the ruler's band — flags and names, a section's band, the chorus looped
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("marker add Intro --at 0");
                 r.cmd("marker add Verse --at 4");
                 r.cmd("marker add Chorus --at 8 --length 4");
                 r.cmd("marker add Outro --at 14");
                 r.cmd("transport loop mk_3");
                 r.settle();
             }},
            {"markers-arriving",   // R-ARR-1: a marker fading in, another on its way to where a shell moved it
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("marker add Intro --at 0");
                 r.cmd("marker add Chorus --at 8 --length 4");
                 r.settle();
                 r.cmd("marker move mk_2 --at 12");
                 r.cmd("marker add Bridge --at 6");
                 r.frame();
                 r.frame();
                 r.frame();
             }},
            {"ruler-menu",   // R-ARR-1/2: the ruler right-clicked — a marker there, a bar opened or taken out, the loop's time
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("marker add Intro --at 0");
                 r.cmd("transport loop 8 12");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect band = world(tl, artboard::Rect{tl.beatToX(5.0), 0.0, 1.0, arstro::solaris_ui::Timeline::kMarkH});
                 r.click(band.x, band.y + band.h * 0.5, 2);
                 r.settle();
             }},
            {"lane-groups",   // R-ARR-3: Drums and Bass a group, open (its bar, its chevron and name); then a folded one
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 std::string ids;
                 for (const auto &l : r.svc->model().lanes)
                     if (l.name == "Drums" || l.name == "Bass") ids += " " + l.id;
                 r.cmd("lane group" + ids + " --name Rhythm");
                 r.settle();
             }},
            {"lane-group-folded",   // R-ARR-3: the group folded — ONE row, its clips in it, "2 LANES"
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 std::string ids;
                 for (const auto &l : r.svc->model().lanes)
                     if (l.name == "Drums" || l.name == "Bass") ids += " " + l.id;
                 r.cmd("lane group" + ids + " --name Rhythm");
                 r.cmd("set lg_1.folded=on");
                 r.settle();
             }},
            {"lane-group-folding",   // R-ARR-3: mid-fold — the chevron turning, the lanes fading, the clips on their way up
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 std::string ids;
                 for (const auto &l : r.svc->model().lanes)
                     if (l.name == "Drums" || l.name == "Bass") ids += " " + l.id;
                 r.cmd("lane group" + ids + " --name Rhythm");
                 r.settle();
                 r.cmd("set lg_1.folded=on");
                 r.frame();
                 r.frame();
                 r.frame();
                 r.frame();
             }},
            {"recording-audio",   // R-REC-1: the vocal line armed (its R lit red) for its Mic, a punch over the loop
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("port add Mic --dir in --channels 1");
                 std::string vox;
                 for (const auto &s : r.svc->model().strips)
                     if (s.kind == "audio" && vox.empty()) vox = s.id;
                 r.cmd("strip arm " + vox + " --input Mic");
                 r.cmd("transport loop 4 8");
                 r.cmd("transport punch 4 8");
                 r.settle();
             }},
            {"takes",   // R-REC-2: the vocal's three takes shown under it, take 1 comped over 2.5 … 3, the rest the last's
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 std::string vox, path;
                 for (const auto &c : r.svc->model().clips)
                     if (c.kind == "audio" && vox.empty()) vox = c.id;
                 path = r.svc->model().projectPath;
                 r.cmd("set " + vox + ".length=4");
                 r.cmd("set " + vox + ".loop=true");
                 r.cmd("project save");
                 std::string text;
                 {
                     std::ifstream f(path);
                     std::stringstream ss;
                     ss << f.rdbuf();
                     text = ss.str();
                 }
                 const auto at = text.find("#aclip id=" + vox + " ");
                 text.insert(text.find('\n', at) + 1, "  #take src=vox-a.wav\n  #take src=vox-b.wav\n  #take src=vox-c.wav\n");
                 {
                     std::ofstream f(path);
                     f << text;
                 }
                 r.cmd("project open \"" + path + "\"");
                 const double from = r.svc->model().clips.empty() ? 0.0 : [&] { for (const auto &c : r.svc->model().clips) if (c.id == vox) return c.at; return 0.0; }();
                 r.cmd("clip comp " + vox + " --take 1 --from " + std::to_string(from) + " --to " + std::to_string(from + 0.5));
                 r.settle();
                 r.app->project().timeline().showTakes(vox, true);
                 r.settle();
             }},
            {"clip-edit",   // R-EDIT-1: fades and a gain line on a clip, its crossfade with the next on the lane, a reversed clip
             [](sltest::Rig &r) {
                 clipEditSong(r);
                 r.settle();
             }},
            {"clip-warp",   // R-WARP-1: the drums warped at their own 120, the vocal warped at 60 and a fifth up — their tags
             [](sltest::Rig &r) {
                 clipEditSong(r);
                 const auto &cs = r.svc->model().clips;
                 const std::string drums = cs.front().id, vox = cs.back().id;
                 r.cmd("set " + drums + ".bpm=120 " + drums + ".warp=true");
                 r.cmd("set " + vox + ".bpm=60 " + vox + ".warp=true " + vox + ".pitch=7");
                 r.settle();
             }},
            {"clip-edit-dragging", // R-EDIT-1: the first clip's fade in held by the pointer, the fade drawn where it is
             [](sltest::Rig &r) {
                 clipEditSong(r);
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const std::string ac = r.svc->model().clips[0].id;
                 const artboard::Rect h = world(tl, tl.fadeHandleRect(ac, false));
                 r.drag(h.x + h.w * 0.5, h.y + h.h * 0.5, h.x + h.w * 0.5 + 2.0 * 28.0, h.y + h.h * 0.5, 6, false);
             }},
            {"browser-library", // R-PRESET-3: a sample folder — a favourite's star lit, tags beside two sounds
             [](sltest::Rig &r) {
                 std::filesystem::remove(r.dir + "/library");
                 r.cmd("folder add " + r.dir);
                 mixedSong(r, "Night Drive");
                 r.cmd("sample favourite \"" + r.dir + "/808 kick.wav\"");
                 r.cmd("sample tag \"" + r.dir + "/808 kick.wav\" punchy");
                 r.cmd("sample tag \"" + r.dir + "/808 kick.wav\" drums");
                 r.cmd("sample tag \"" + r.dir + "/bass loop 128.wav\" loop");
                 r.settle();
                 auto &b = r.app->project().browser();
                 r.click(world(b, b.tabRect(0)));
                 r.settle();
                 r.click(world(b, b.rowRect(0)));
                 r.settle();
             }},
            {"home-templates", // R-PRESET-2: Home's From template… open — the shipped templates
             [](sltest::Rig &r) {
                 const std::filesystem::path shipped = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path() / "templates";
                 std::filesystem::remove_all(r.dir + "/templates");
                 std::filesystem::create_directories(r.dir + "/templates/factory");
                 std::filesystem::copy(shipped, r.dir + "/templates/factory", std::filesystem::copy_options::recursive);
                 r.cmd("template list");
                 r.settle();
                 auto &home = r.app->home();
                 r.click(world(home, home.actionRect(2)));
                 r.settle();
             }},
            {"browser-presets", // R-PRESET-1: the Presets tab — the shipped presets by type, one of the user's beside them
             [](sltest::Rig &r) {
                 shippedPresets(r);
                 mixedSong(r, "Night Drive");
                 for (const auto &rk : r.svc->project()->racks)
                     for (const auto &d : rk.devices)
                         if (d.type == "synth") r.cmd("preset save " + d.id + " \"My Bass\"");
                 r.app->project().browser().setTab(arstro::solaris_ui::Browser::kPresets);
                 r.settle();
             }},
            {"device-presets-menu", // R-PRESET-1: a synth's window, its Presets open — its type's presets and Save as…
             [](sltest::Rig &r) {
                 shippedPresets(r);
                 r.cmd("project new \"" + r.song("Presets") + ".slp\" --bpm 120");
                 r.cmd("clip add --instrument synth --at 0 --length 4");
                 r.settle();
                 auto &wl = r.app->project().windows();
                 wl.openDevice("dv_1");
                 r.settle();
                 auto &p = *wl.devicePanel("dv_1");
                 r.click(world(p, p.presetsRect()));
                 r.settle();
             }},
            {"plugin-device", // R-VST-6 (N26): another maker's effect's window — its list, Editor lit (its own window open)
             [](sltest::Rig &r) {
                 sltest::rigPluginCrash().clear();
                 r.cmd("plugins scan");
                 r.cmd("project new \"" + r.song("Plugins") + ".slp\" --bpm 120");
                 r.cmd("clip add --plugin \"Sweet Pad\" --at 0 --length 4");
                 r.cmd("device add ch_2 --plugin \"Air Verb\"");
                 r.cmd("set dv_2.p7=0.45");
                 r.cmd("device editor dv_2");
                 r.settle();
                 r.app->project().windows().openDevice("dv_2");
                 r.settle();
             }},
            {"plugin-offline", // … and an instrument plugin that crashed: the band under the header, why, Reload
             [](sltest::Rig &r) {
                 sltest::rigPluginCrash().clear();
                 r.cmd("plugins scan");
                 r.cmd("project new \"" + r.song("Plugins") + ".slp\" --bpm 120");
                 r.cmd("clip add --plugin \"Sweet Pad\" --at 0 --length 4");
                 r.settle();
                 r.app->project().windows().openDevice("dv_1");
                 r.settle();
                 sltest::rigPluginCrash() = "0123456789ABCDEF0123456789ABCDEF";
                 r.settle();
             }},
            {"plugin-offline-mid", // … caught sliding open (the rows pushed down with it)
             [](sltest::Rig &r) {
                 sltest::rigPluginCrash().clear();
                 r.cmd("plugins scan");
                 r.cmd("project new \"" + r.song("Plugins") + ".slp\" --bpm 120");
                 r.cmd("clip add --plugin \"Sweet Pad\" --at 0 --length 4");
                 r.settle();
                 r.app->project().windows().openDevice("dv_1");
                 r.settle();
                 sltest::rigPluginCrash() = "0123456789ABCDEF0123456789ABCDEF";
                 r.frame();
                 r.frame(); // and the shot's own frame: a third of the way
             }},
            {"midi-learn", // R-CTRL-1: a fader's menu with Learn MIDI CC and Forget CC 74; the song bar's pill, a learn waiting
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("map add 74 ch_3.gain");
                 r.cmd("map learn ch_3.pan");
                 r.settle();
                 auto &d = r.app->project().dock();
                 r.click(world(d, d.faderRect("ch_3")), 2);
                 r.settle();
             }},
            {"settings-midi", // … Settings › MIDI: a Mackie Control surface connected; the mappings, one the song lacks dimmed
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("settings set surface=mcu surfacePort=\"Keystation 49\"");
                 r.cmd("map add 74 ch_3.gain");
                 r.cmd("map add 2/21 dv_3.mix");
                 r.cmd("map add 7 project.masterGain");
                 r.cmd("device remove dv_3");
                 r.settle();
                 r.app->openSettings();
                 r.settle();
                 r.click(r.app->settings().railRect(arstro::solaris_ui::SettingsSheet::kMidi));
                 r.settle();
             }},
            {"tempo-map",   // R-TEMPO-1: 140 from bar 3, gliding to 100 by bar 5 — flags on the ruler's band, the glide's slope; the
                            // song bar at the time bar's tempo
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("marker add Verse --at 0");
                 r.cmd("tempo add --at 8 --bpm 140");
                 r.cmd("tempo add --at 16 --bpm 100 --ramp");
                 r.cmd("transport seek 10");
                 r.settle();
             }},
            {"loop-region",   // R-EDM-7: the brace on the ruler, the region tinted on the lanes
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("transport loop 4 12");
                 r.settle();
             }},
            {"loop-dragging", // mid Shift-drag: the brace is the pointer's
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect ruler = world(tl, tl.rulerRect());
                 const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
                 r.drag(tw.x + tl.beatToX(2.0), ruler.y + ruler.h * 0.5, tw.x + tl.beatToX(6.6), ruler.y + ruler.h * 0.5, 6, false, true);
             }},
            {"ruler-scrubbing", // R-TIME-6: the playhead held by the pointer on the ruler
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect ruler = world(tl, tl.rulerRect());
                 const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
                 r.drag(tw.x + tl.beatToX(1.0), ruler.y + ruler.h * 0.25, tw.x + tl.beatToX(5.3), ruler.y + ruler.h * 0.25, 6, false);
             }},
            {"loop-brace-moving", // R-TIME-6: the loop's brace taken by its body, mid-drag
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("transport loop 4 8");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect ruler = world(tl, tl.rulerRect());
                 const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
                 r.drag(tw.x + tl.beatToX(5.0), ruler.y + ruler.h * 0.75, tw.x + tl.beatToX(8.0), ruler.y + ruler.h * 0.75, 6, false);
             }},
            {"midi-list", // R-BROWSE-4: the Song tab — New MIDI, the patterns with length, notes and who plays them, then the samples
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("note add pt_1 --pitch 38 --at 1");
                 r.cmd("notes add pt_2 \"E2@0:2 G2@2:1 A2@3\"");
                 r.cmd("pattern new --name \"Fill (4 bars, with a long name)\" --length 16");
                 r.cmd("clip add --pattern pt_2 --lane ln_2 --at 8");
                 r.settle();
                 auto &b = r.app->project().browser();
                 r.click(world(b, b.tabRect(2)));
                 r.settle();
             }},
            {"clip-end-dragging", // R-CLIP-7: a MIDI clip's end held — the pattern repeating in it, its seams marked
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("notes add pt_2 \"E2@0:1 G2@2 A2@3:0.5\"");
                 r.cmd("set pt_2.length=4");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect c = world(tl, tl.clipRect("ac_2"));
                 const artboard::Rect tw = world(tl, artboard::Rect{0, 0, 0, 0});
                 r.drag(c.right() - 2.0, c.y + c.h * 0.5, tw.x + tl.beatToX(22.6), c.y + c.h * 0.5, 6, false);
             }},
            {"mixer-sidechain",   // the kick keys the bass's compressor; a limiter on the master (R-MIX-15, R-EDM-4)
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("device add ch_3 --type compressor");
                 r.cmd("set dv_4.sidechain=on dv_4.threshold=-30");
                 r.cmd("send add ch_2 --to ch_3 --sidechain --pre");
                 r.cmd("device add master --type limiter");
                 r.settle();
             }},
            {"mixer-frozen",      // the bass frozen: its rack recedes under FROZEN (R-PERF-3)
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("strip freeze ch_3");
                 r.settle();
             }},
            {"mixer-frozen-mid",  // the same, mid-ease
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 r.cmd("strip freeze ch_3");
                 r.pump(4 * sltest::Rig::kFrameMs);
             }},
            {"mixer-add-line",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 auto &d = r.app->project().dock();
                 r.click(world(d, d.addLineRect()));
                 r.settle();
             }},
            {"clip-play-through",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("strip add --kind instrument --instrument synth --name Lead");
                 r.settle();
                 auto &tl = r.app->project().timeline();
                 const artboard::Rect c = world(tl, tl.clipRect(r.svc->model().clips[1].id)); // Bass's clip
                 r.click(c.x + 30.0, c.y + c.h * 0.5, 2);
                 r.settle();
                 r.click(r.app->menu().itemRect(0)); // Play through ▸
                 r.settle();
             }},
            {"agent-panel", // R-AGENT-4: the user's agent docked beside the song, a short conversation in it
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 struct Shown : arstro::cosmo::IAssistant
                 {
                     std::vector<arstro::cosmo::AssistOutput> q;
                     bool start(const arstro::cosmo::AssistLaunch &, std::string &) override { q.push_back({arstro::cosmo::AssistOutput::Kind::Ready, "Claude Code"}); return true; }
                     bool send(const std::string &, std::string &) override
                     {
                         q.push_back({arstro::cosmo::AssistOutput::Kind::Tool, "solaris_run: clip add --instrument drums --at 0 --length 8"});
                         q.push_back({arstro::cosmo::AssistOutput::Kind::Text, "I added a **four-on-the-floor** drum clip in bars 1 to 2 and turned the bass down 3 dB so the kick reads.\n\n- Loudness is now -14.2 LUFS\n- Peak is -1.1 dB"});
                         q.push_back({arstro::cosmo::AssistOutput::Kind::Done, ""});
                         return true;
                     }
                     void stop() override {}
                     void poll(std::vector<arstro::cosmo::AssistOutput> &out) override { out.insert(out.end(), q.begin(), q.end()); q.clear(); }
                     std::string name() const override { return "Claude Code"; }
                 };
                 r.svc->setAssistantFactory([] { return std::unique_ptr<arstro::cosmo::IAssistant>(new Shown()); });
                 r.app->project().setAgentOpen(true);
                 r.settle();
                 r.app->project().agent().onSend("add a simple drum beat and make room for the kick");
                 r.settle();
             }},
            {"dock-folded",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 auto &d = r.app->project().dock();
                 r.click(world(d, d.toggleRect()));
                 r.settle();
             }},
            {"menu-file-open",
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("set ch_2.gain=-3");
                 r.settle();
                 auto &ms = r.app->project().bar().menus();
                 r.click(world(ms, ms.titleRect(1))); // Edit: it names what undo would take back
                 r.settle();
             }},
            {"meters-playing", // R-METER-2: playing — the RMS core under the peak, the held line, the drums' clip light lit
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("note add pt_2 --pitch 40 --at 0 --length 16");
                 r.cmd("set ch_2.gain=8");
                 r.settle();
                 r.cmd("transport play");
                 for (int k = 0; k < 90; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
             }},
            {"loudness-window", // R-METER-1: played and stopped — the master's LUFS chip opened its window
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("note add pt_2 --pitch 40 --at 0 --length 16");
                 r.settle();
                 r.cmd("transport play");
                 for (int k = 0; k < 150; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
                 r.cmd("transport stop");
                 r.settle();
                 auto &d = r.app->project().dock();
                 r.click(world(d, d.loudnessRect()));
                 r.settle();
             }},
            {"export-sheet", // R-EXPORT-1: File › Export… — MP3 chosen: its quality up, the bit depth greyed; a loudness target
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.settle();
                 auto &ms = r.app->project().bar().menus();
                 r.click(world(ms, ms.titleRect(0)));
                 r.settle();
                 r.click(world(ms, ms.itemRect(0, 10))); // File › Export… (R-FAM-1: rows are counted with their rules)
                 r.settle();
                 auto &ex = r.app->exportSheet();
                 using ES = arstro::solaris_ui::ExportSheet;
                 for (auto [row, i] : {std::pair<int, int>{ES::kFormat, 2}, {ES::kLoudness, 3}})
                 {
                     r.click(ex.controlRect(row));
                     r.settle();
                     r.click(ex.optionRect(row, i));
                     r.settle();
                 }
             }},
            {"export-with-video", // R-VIDEO-1: File › Export… on a song with a picture — With the video on: MKV, the bit depth,
                                  // quality and stems greyed, a loudness target
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 std::ofstream(r.dir + "/night-drive-cut.mp4") << "a picture";
                 r.cmd("video set " + r.dir + "/night-drive-cut.mp4 --offset 0.5");
                 r.settle();
                 auto &ms = r.app->project().bar().menus();
                 r.click(world(ms, ms.titleRect(0)));
                 r.settle();
                 r.click(world(ms, ms.itemRect(0, 10))); // File › Export… (R-FAM-1: rows are counted with their rules)
                 r.settle();
                 auto &ex = r.app->exportSheet();
                 using ES = arstro::solaris_ui::ExportSheet;
                 r.click(ex.controlRect(ES::kVideo));
                 r.settle();
                 for (auto [row, i] : {std::pair<int, int>{ES::kFormat, 1}, {ES::kLoudness, 3}})
                 {
                     r.click(ex.controlRect(row));
                     r.settle();
                     r.click(ex.optionRect(row, i));
                     r.settle();
                 }
             }},
            {"recording", // R-MIDI-2: the Bass armed (its track's ring red), Record lit, the song playing
             [](sltest::Rig &r) {
                 mixedSong(r, "Night Drive");
                 r.cmd("strip arm ch_3");
                 r.settle();
                 r.cmd("transport record");
                 for (int k = 0; k < 40; ++k) { std::this_thread::sleep_for(std::chrono::milliseconds(16)); r.frame(); }
             }},
            {"confirm-unsaved",
             [](sltest::Rig &r) {
                 songWithStrips(r, "Night Drive");
                 r.settle();
                 r.click(r.app->project().bar().hitRect(0)); // Home with unsaved changes
                 r.settle();
             }},
        };
    }
}

int main(int argc, char **argv)
{
    std::string outdir = "shots", only;
    int fw = 0, fh = 0;
    bool check = false, list = false, modelJson = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--outdir" && i + 1 < argc) outdir = argv[++i];
        else if (a == "--only" && i + 1 < argc) only = argv[++i];
        else if (a == "--size" && i + 1 < argc) std::sscanf(argv[++i], "%dx%d", &fw, &fh);
        else if (a == "--check") check = true;
        else if (a == "--list") list = true;
        else if (a == "--model-json") modelJson = true;
    }
    arstro::cosmo_v2::registerEmbeddedFonts();
    std::filesystem::create_directories(outdir);
    std::vector<std::pair<int, int>> sizes = fw > 0 ? std::vector<std::pair<int, int>>{{fw, fh}} : std::vector<std::pair<int, int>>{{1440, 900}, {1024, 640}};
    int written = 0, blank = 0;
    for (const auto &s : shots())
    {
        if (!only.empty() && s.name.find(only) == std::string::npos) continue;
        if (list) { std::printf("%s\n", s.name.c_str()); continue; }
        for (const auto &sz : sizes)
        {
            sltest::Rig r("shot-" + s.name + "-" + std::to_string(sz.first), sz.first, sz.second, s.audio);
            s.run(r);
            r.frame();
            const std::string path = outdir + "/" + s.name + "-" + std::to_string(sz.first) + "x" + std::to_string(sz.second) + ".png";
            r.write(path);
            // a blank frame: every sampled pixel the same
            bool uniform = true;
            const uint32_t first = r.pixel(0, 0);
            for (int y = 0; y < sz.second && uniform; y += 7)
                for (int x = 0; x < sz.first; x += 7)
                    if (r.pixel(x, y) != first) { uniform = false; break; }
            if (uniform) { ++blank; std::fprintf(stderr, "BLANK %s\n", path.c_str()); }
            ++written;
            std::printf("wrote %s\n", path.c_str());
            if (modelJson) // after the PNG: the fixtures never change what was drawn
            {
                writeFixture(r, outdir, s.name, sz.first, sz.second);
                std::printf("     model %s/%s.{model,view,transport}.json\n", outdir.c_str(), s.name.c_str());
            }
        }
    }
    if (check && blank) return 1;
    std::printf("%d shots, %d blank\n", written, blank);
    return 0;
}
