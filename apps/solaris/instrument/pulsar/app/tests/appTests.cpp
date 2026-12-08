// Pulsar's window (P-UI-1…5): the real app over the real engine, drawn into an image — no display.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "PulsarApp.h"
#include "widgets/AnalogFace.h"
#include "../../core/Artboard/src/adapter/native/CairoTarget.h"
#include <cairo.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <sstream>
#include <unistd.h>
#include <fstream>
#include <sstream>

using arstro::pulsar::Preset;
using arstro::pulsar::PulsarApp;
using arstro::pulsar::PulsarEngine;

namespace
{
    int gPassed = 0;
    void pass(const char *what) { std::printf("[PASS] %s\n", what); ++gPassed; }

    std::vector<Preset> presets()
    {
        std::vector<Preset> out;
        for (const auto &f : std::filesystem::directory_iterator(PULSAR_PRESETS_DIR))
        {
            if (f.path().extension() != ".slpreset") continue;
            std::ifstream in(f.path());
            std::stringstream ss;
            ss << in.rdbuf();
            out.push_back({f.path().stem().string(), ss.str()});
            out.back().factory = true; // shipped, as the app finds them: Save never writes over one (P-UI-8)
        }
        std::sort(out.begin(), out.end(), [](const Preset &a, const Preset &b) { return a.name < b.name; });
        return out;
    }

    struct Rig
    {
        PulsarEngine engine;
        PulsarApp app;
        cairo_surface_t *surf;
        cairo_t *cr;
        artboard::CairoTarget target;
        double now = 0.0;
        std::vector<float> heard;

        explicit Rig(std::string userDir = std::string(), bool compact = false) : engine(140.0), app(engine, presets(), std::move(userDir), compact)
        {
            surf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, (int)app.width(), (int)app.height());
            cr = cairo_create(surf);
        }
        /** The window took another size (a layout chosen): a picture of that size. */
        void resurface()
        {
            cairo_destroy(cr);
            cairo_surface_destroy(surf);
            surf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, (int)app.width(), (int)app.height());
            cr = cairo_create(surf);
        }
        void press(double x, double y) { app.pointer(1, x, y, 0, now); app.pointer(0, x, y, 0, now); frame(); }
        void move(double x, double y) { app.pointer(1, x, y, 0, now); frame(); }
        void release(double x, double y) { app.pointer(2, x, y, 0, now); frame(); }
        ~Rig() { cairo_destroy(cr); cairo_surface_destroy(surf); }
        /** A frame: 16 ms of sound, then the picture. */
        void frame()
        {
            std::vector<float> y(2 * 768);
            engine.render(y.data(), 768);
            heard.insert(heard.end(), y.begin(), y.end());
            target.setContext(cr);
            app.render(target, now);
            cairo_surface_flush(surf);
            now += 16.0;
        }
        void settle() { for (int i = 0; i < 50; ++i) frame(); }
        double loudness(size_t lastFrames) const
        {
            double e = 0;
            const size_t n = std::min(heard.size(), lastFrames * 2);
            for (size_t i = heard.size() - n; i < heard.size(); ++i) e += (double)heard[i] * heard[i];
            return n ? std::sqrt(e / (double)n) : 0.0;
        }
        void click(const artboard::Rect &r)
        {
            app.pointer(1, r.x + r.w * 0.5, r.y + r.h * 0.5, 0, now);
            app.pointer(0, r.x + r.w * 0.5, r.y + r.h * 0.5, 0, now);
            frame();
            app.pointer(2, r.x + r.w * 0.5, r.y + r.h * 0.5, 0, now);
            frame();
        }
        void write(const std::string &name)
        {
            const char *dir = std::getenv("PULSAR_TEST_DIR");
            const std::string d = dir ? dir : (std::filesystem::temp_directory_path() / "pulsar_tests").string();
            std::filesystem::create_directories(d);
            cairo_surface_write_to_png(surf, (d + "/" + name + ".png").c_str());
        }
        /** The share of the picture's pixels that are not the first pixel's colour: a blank frame says 0. */
        double inked() const
        {
            const unsigned char *px = cairo_image_surface_get_data(surf);
            const int w = cairo_image_surface_get_width(surf), h = cairo_image_surface_get_height(surf), stride = cairo_image_surface_get_stride(surf);
            const uint32_t first = *(const uint32_t *)px;
            long other = 0;
            for (int y = 0; y < h; y += 3)
                for (int x = 0; x < w; x += 3) other += *(const uint32_t *)(px + y * stride + x * 4) != first;
            return (double)other / ((w / 3) * (h / 3));
        }
    };

    void test_the_window_is_the_machine_and_its_deck()
    {
        Rig r;
        r.settle();
        assert(r.app.height() < 700.0 && r.app.editor().fixedSize()); // P-UI-9: a short second row; one size, never resized
        auto *face = r.app.editor().panel().face();
        assert(face && face->hardware() && face->brand == "Pulsar");                 // the plugin's own editor, not a second face
        assert(r.app.width() == arstro::solaris_ui::InstrumentEditor::kMachineWidth);
        assert(r.app.height() <= arstro::solaris_ui::InstrumentEditor::kMachineHeight + PulsarApp::kDeckH + 0.5);
        assert(r.app.editor().height() == r.app.height() - PulsarApp::kDeckH);
        // the keybed: 49 keys inside the window, under the face; a black key lies over its neighbours
        for (int n = PulsarApp::kFirstNote; n < PulsarApp::kFirstNote + PulsarApp::kKeys; ++n)
        {
            const auto k = r.app.keyRect(n);
            assert(k.w > 4.0 && k.x >= 0.0 && k.right() <= r.app.width() && k.y >= r.app.editor().height() && k.bottom() <= r.app.height());
        }
        assert(r.app.keyRect(61).h < r.app.keyRect(60).h && r.app.keyRect(61).x < r.app.keyRect(60).right());
        assert(r.inked() > 0.5);
        r.write("pulsar-window");
        pass("the window is the plugin's hardware face over a deck: 49 keys inside it, under the face; the frame is drawn (P-UI-1)");
    }

    void test_a_key_pressed_is_heard_and_comes_back_up_eased()
    {
        Rig r;
        r.settle();
        assert(r.loudness(4000) == 0.0);
        const auto k = r.app.keyRect(60);
        r.app.pointer(0, k.x + k.w * 0.5, k.bottom() - 12.0, 0, r.now);
        r.frame();
        assert(r.app.held(60) && r.app.pressAmount(60) == 1.0);               // down this frame (R2)
        for (int i = 0; i < 20; ++i) r.frame();
        assert(r.loudness(8000) > 0.005 && r.engine.voices() >= 1);
        r.write("pulsar-key-held");
        // a slide: the next key as the pointer reaches it, the first let go
        const auto k2 = r.app.keyRect(62);
        r.app.pointer(1, k2.x + k2.w * 0.5, k2.bottom() - 12.0, 0, r.now);
        r.frame();
        assert(r.app.held(62) && !r.app.held(60));
        r.app.pointer(2, k2.x + k2.w * 0.5, k2.bottom() - 12.0, 0, r.now);
        r.frame();
        r.frame();
        const double mid = r.app.pressAmount(62);
        assert(!r.app.held(62) && mid > 0.0 && mid < 1.0);                     // coming back up: caught on its way
        r.write("pulsar-key-rising");
        r.settle();
        assert(r.app.pressAmount(62) == 0.0);
        for (int i = 0; i < 80; ++i) r.frame();
        assert(r.engine.voices() == 0);
        pass("a key pressed is down that frame and heard; a slide plays the next key; released, it comes back up eased — caught mid-way (P-UI-2)");
    }

    void test_the_computers_keys_play_and_the_octave_moves()
    {
        Rig r;
        r.settle();
        assert(r.app.octave() == 4 && r.app.key('a', true) && r.app.held(60));    // A is C4
        assert(r.app.key('a', true) && r.app.held(60));                           // the keyboard's repeat: still one press
        assert(r.app.key('x', true) && r.app.octave() == 5);
        assert(r.app.key('a', false) && !r.app.held(60));                         // the note it started, not C5
        assert(r.app.key('w', true) && r.app.held(73));                           // W is C#5 now
        r.app.key('w', false);
        assert(!r.app.key('q', true));                                            // not Pulsar's
        assert(r.app.key('z', true) && r.app.octave() == 4);
        // − and = move the engine's tempo, one a press
        assert(r.app.key('=', true) && r.engine.tempo() == 141.0 && r.app.key('-', true) && r.engine.tempo() == 140.0);
        // the wheels: the pitch wheel is the hand's while held and springs home (caught on its way); the mod wheel stays
        const auto pw = r.app.wheelRect(0), mw = r.app.wheelRect(1);
        r.app.pointer(0, pw.x + pw.w * 0.5, pw.y + 2.0, 0, r.now);
        r.frame();
        assert(r.app.wheelValue(0) > 0.9);
        r.app.pointer(2, pw.x + pw.w * 0.5, pw.y + 2.0, 0, r.now);
        r.frame();
        r.frame();
        assert(r.app.wheelValue(0) > 0.0 && r.app.wheelValue(0) < 0.9);
        r.settle();
        assert(r.app.wheelValue(0) == 0.0);
        r.app.pointer(0, mw.x + mw.w * 0.5, mw.y + mw.h * 0.5, 0, r.now);
        r.app.pointer(2, mw.x + mw.w * 0.5, mw.y + mw.h * 0.5, 0, r.now);
        r.settle();
        assert(std::fabs(r.app.wheelValue(1) - 0.5) < 0.02);
        pass("the computer's keys play from the octave, a key releases the note it started, Z / X move the octave, − / = the tempo; the pitch wheel springs home eased, the mod wheel stays (P-UI-3)");
    }

    void test_the_preset_keys_step_through_the_presets()
    {
        Rig r;
        r.settle();
        const int all = (int)presets().size();
        assert(r.app.preset() == -1 && r.app.presetName() == "Init" && all >= 60);
        assert(r.app.presetKey(1).w > 0.0 && r.app.presetKey(1).y < r.app.editor().height()); // in the face's nameplate
        // P-UI-6: the name clicked opens the browser — it arrives through its opacity (caught on the way)
        const auto bar = r.app.presetKey(0);
        const artboard::Rect name{bar.x + 40.0, bar.y, bar.w - 80.0, bar.h};
        r.click(name);
        r.frame();
        r.frame();
        assert(r.app.browserOpen() && r.app.browserAmount() > 0.0 && r.app.browserAmount() < 1.0);
        r.settle();
        assert(r.app.browserAmount() == 1.0);
        // its folders: every category a preset names, in name order, each with its count; together, every preset
        // P-PRESET-2: filed by what they are — Init, then Bass, Chords, FX, Keys, Lead, Pad, Pluck — at least twenty each
        assert(r.app.categoryCount() == 8 && r.app.categoryName(0) == "Init" && r.app.categoryName(1) == "Bass" && r.app.categoryName(7) == "Pluck");
        for (int k = 1; k < r.app.categoryCount(); ++k) assert(r.app.categorySize(k) >= 20);
        int sum = 0, dub = -1;
        for (int k = 0; k < r.app.categoryCount(); ++k)
        {
            sum += r.app.categorySize(k);
            if (r.app.categoryName(k) == "Bass") dub = k;
        }
        assert(sum == all + 1 && dub >= 0 && all >= 140); // the files, and the default (P-UI-8)
        // a folder clicked shows its presets; one of them clicked is loaded, and the browser shuts
        r.click(r.app.categoryRect(dub));
        assert(r.app.category() == dub && r.app.browserOpen());
        int row = -1;
        for (int k = 0; k < r.app.categorySize(dub); ++k)
            if (r.app.presetRowName(k) == "DS Hard Bass") row = k;
        assert(row >= 0);
        r.frame();
        r.write("pulsar-browser");
        r.click(r.app.presetRowRect(row));
        assert(!r.app.browserOpen() && r.app.presetName() == "DS Hard Bass" && r.app.lastError().empty());
        assert(r.engine.value("dist.on") == 1.0 && r.engine.value("voice.mode") == 1.0);
        r.settle();
        assert(r.app.browserAmount() == 0.0);
        // the face shows it: the knob turned to the preset's value (the face reads the engine)
        auto *face = r.app.editor().panel().face();
        assert(std::fabs(face->turnTarget("filter.res") - 0.22) < 1e-9 && face->lightLive("dist.on") == 1.0);
        // opened again it is on that preset's folder; a click anywhere else shuts it and does nothing more
        r.click(name);
        r.settle();
        assert(r.app.browserOpen() && r.app.category() == dub);
        const int was = r.app.preset();
        const auto key = r.app.keyRect(60);
        r.click(artboard::Rect{key.x, key.bottom() - 20.0, key.w, 10.0});
        assert(!r.app.browserOpen() && r.app.preset() == was && !r.app.held(60));
        r.settle();
        // the steps (and , .) still walk the whole list, round its ends
        r.click(r.app.presetKey(1));
        assert(r.app.preset() == (was + 1) % (all + 1));
        assert(r.app.key(',', true) && r.app.preset() == was);
        pass("the preset's name opens a browser of the Init folder and seven feature folders (twenty or more presets each, and the default): a folder, then a preset — loaded, the face turned to it, the browser shut; a click elsewhere shuts it; the steps walk the whole list (P-UI-4, P-UI-6)");
    }

    void test_init_save_and_save_as()
    {
        // P-UI-8 (user request 2026-12-03: "add init (default preset), and save + save as for storing preset, default preset
        // can not be overwrite"): Init is first and loads every default; Save on Init (or a shipped preset) asks a name —
        // typed into the nameplate — and writes the user's own; Save on the user's own writes over it; "Init" is refused
        namespace fs = std::filesystem;
        const std::string dir = (fs::temp_directory_path() / ("pulsar-user-" + std::to_string((long)::getpid()))).string();
        fs::remove_all(dir);
        Rig r(dir);
        r.settle();
        assert(r.app.saveRect(0).w > 0.0 && r.app.saveRect(1).x > r.app.saveRect(0).right()); // Save · Save As after the name
        assert(r.app.loadPreset(1) && r.engine.value("filter.cutoff") != 20000.0 + 1.0);
        r.engine.set("filter.cutoff", 777.0);
        assert(r.app.loadPreset(0) && r.app.presetName() == "Init" && r.engine.value("filter.cutoff") == 20000.0); // the default
        r.engine.set("filter.cutoff", 640.0);
        // Save on Init: a name asked in the nameplate — typed, Backspace, Enter
        r.click(r.app.saveRect(0));
        assert(r.app.deck().naming());
        for (char c : std::string("My Basz")) r.app.key(c, true);
        r.app.key(8, true);
        r.app.key('s', true);
        r.frame();
        r.write("pulsar-naming");
        r.app.key(13, true);
        assert(!r.app.deck().naming() && r.app.presetName() == "My Bass" && r.app.lastError().empty());
        std::ifstream f(dir + "/My Bass.slpreset");
        std::stringstream ss;
        ss << f.rdbuf();
        assert(ss.str().find("type = pulsar\n") != std::string::npos && ss.str().find("filter.cutoff = 640.0\n") != std::string::npos);
        // Save on one's own: written over, no name asked
        r.engine.set("filter.cutoff", 500.0);
        r.settle(); // the engine takes a set on its next block; and a second click on Save soon after is a double-click
        r.click(r.app.saveRect(0));
        assert(!r.app.deck().naming());
        std::ifstream g(dir + "/My Bass.slpreset");
        std::stringstream gs;
        gs << g.rdbuf();
        assert(gs.str().find("filter.cutoff = 500.0\n") != std::string::npos);
        // Save As "Init": refused, said where the name is; Escape lets a name go
        r.settle();
        r.click(r.app.saveRect(1));
        for (int k = 0; k < 7; ++k) r.app.key(8, true);
        for (char c : std::string("Init")) r.app.key(c, true);
        r.app.key(13, true);
        assert(!fs::exists(dir + "/Init.slpreset") && r.app.lastError().find("default") != std::string::npos);
        r.settle();
        r.click(r.app.saveRect(1));
        r.app.key(27, true);
        assert(!r.app.deck().naming());
        // the one saved is in the browser, under User, and loads
        int user = -1;
        for (int k = 0; k < r.app.categoryCount(); ++k)
            if (r.app.categoryName(k) == "User") user = k;
        assert(user >= 0 && r.app.categorySize(user) == 1);
        fs::remove_all(dir);
        pass("Init / Save / Save As (P-UI-8): Init first, every value the default's; Save on Init asks a name in the nameplate and writes the user's own file; Save on one's own writes over it; \"Init\" refused; Escape lets go; the saved preset in User");
    }

    void test_a_knob_of_the_face_moves_the_engine()
    {
        Rig r;
        r.settle();
        auto &ed = r.app.editor();
        auto *face = ed.panel().face();
        ed.panel().reveal("filter.cutoff"); // its page (Filter) first
        r.settle();
        assert(face->page() == 0);
        const auto dial = face->dialRect(face->controlIndex("filter.cutoff"));
        const double x = face->x.value() + dial.x + dial.w * 0.5, y = face->y.value() + dial.y + dial.h * 0.5;
        r.app.pointer(1, x, y, 0, r.now);
        r.app.pointer(0, x, y, 0, r.now);
        r.frame();
        for (int k = 1; k <= 5; ++k) { r.app.pointer(1, x, y + 12.0 * k, 0, r.now); r.frame(); }
        r.app.pointer(2, x, y + 60.0, 0, r.now);
        r.frame();
        assert(r.engine.value("filter.cutoff") < 20000.0);
        // a rack key: one click, and the engine has it
        ed.panel().reveal("chorus.on");
        r.settle();
        const auto key = face->keyRect(face->controlIndex("chorus.on"), 1);
        r.click(artboard::Rect{face->x.value() + key.x, face->y.value() + key.y, key.w, key.h});
        assert(r.engine.value("chorus.on") == 1.0);
        r.settle();
        r.write("pulsar-rack");
        pass("a knob of the face dragged and a rack key clicked move the engine's values (P-UI-5)");
    }

    // ── P-UI-10: the compact layout ─────────────────────────────────────────────────────────
    using arstro::pulsar::PulsarCompact;
    double cx(const artboard::Rect &r) { return r.x + r.w * 0.5; }
    double cy(const artboard::Rect &r) { return r.y + r.h * 0.5; }

    void test_the_compact_layout_is_played_from_a_pad_and_eight_knobs_with_no_keys()
    {
        Rig r(std::string(), true);
        r.settle();
        auto &c = r.app.compactView();
        assert(r.app.compact() && r.app.width() == 800.0 && r.app.height() == 480.0 && c.scale() == 1.0 && c.screen() == PulsarCompact::Play);
        assert(r.inked() > 0.3);
        // sized for a finger: nothing pressed is under 40 px
        for (const auto &k : {c.screenKey(0), c.screenKey(1), c.presetKey(-1), c.presetKey(0), c.presetKey(1), c.gearRect()}) assert(k.w >= 40.0 && k.h >= 40.0 && k.bottom() <= 54.0);
        for (int i = 0; i < PulsarCompact::kPlayKnobs; ++i)
        {
            const auto k = c.playKnobRect(i);
            assert(k.w >= 100.0 && k.h >= 150.0 && k.x >= 342.0 && k.right() <= 800.0 && k.bottom() <= 480.0 && !c.playKnobParam(i).empty());
        }
        // "remove the piano": where the full window's keybed is, a press plays nothing — the notes are a MIDI keyboard's
        for (double x = 20.0; x < 800.0; x += 60.0) { r.press(x, 470.0); r.release(x, 470.0); }
        r.engine.set("filter.cutoff", 20000.0);
        r.engine.set("filter.res", 0.0);
        r.settle();
        assert(r.loudness(4000) == 0.0);
        r.engine.note(60, 100); // … as its MIDI thread sends them
        r.settle();
        assert(r.loudness(4000) > 0.01);
        r.engine.note(60, 0);

        // the pad: cutoff across (the registry's taper), resonance up; its light is the finger's while held
        const auto pad = c.padRect();
        const double px = pad.x + pad.w * 0.5, py = pad.y + pad.h * 0.25, m = 12.0;
        r.press(px, py);
        const auto &type = r.engine.type();
        const auto &cut = type.params[(size_t)type.paramIndex("filter.cutoff")];
        const double wantCut = arstro::valueFromNormalized(cut, (px - pad.x - m) / (pad.w - 2 * m)), wantRes = (pad.bottom() - m - py) / (pad.h - 2 * m);
        assert(std::fabs(r.engine.value("filter.cutoff") - wantCut) < 1e-6 && std::fabs(r.engine.value("filter.res") - wantRes) < 1e-9);
        assert(std::fabs(c.padDot().x - px) < 0.01 && std::fabs(c.padDot().y - py) < 0.01);
        r.move(px + 60.0, py + 80.0);
        assert(r.engine.value("filter.cutoff") > wantCut && r.engine.value("filter.res") < wantRes);
        assert(std::fabs(c.padDot().x - (px + 60.0)) < 0.01 && std::fabs(c.padDot().y - (py + 80.0)) < 0.01);
        r.release(px + 60.0, py + 80.0);

        // a knob: dragged up anywhere on its cell, 200 px the whole turn; drawn exactly where the hand has it
        int vol = -1, rev = -1;
        for (int i = 0; i < PulsarCompact::kPlayKnobs; ++i)
        {
            if (c.playKnobParam(i) == "volume") vol = i;
            if (c.playKnobParam(i) == "reverb.mix") rev = i;
        }
        assert(vol >= 0 && rev >= 0);
        const auto vr = c.playKnobRect(vol);
        const double before = c.playKnobTurn(vol);
        r.press(vr.x + 10.0, vr.bottom() - 10.0); // (a corner of the cell: no small arc to hit)
        r.move(vr.x + 10.0, vr.bottom() - 60.0);
        assert(std::fabs(c.playKnobTurn(vol) - (before + 0.25)) < 1e-9 && r.engine.value("volume") > -12.0);
        r.release(vr.x + 10.0, vr.bottom() - 60.0);
        // a value set from elsewhere (a preset, a host) turns its knob EASED: caught on the way
        const double held = c.playKnobTurn(vol);
        r.engine.set("volume", -60.0);
        r.frame();
        r.frame();
        assert(c.playKnobTurn(vol) < held && c.playKnobTurn(vol) > 0.0);
        r.settle();
        assert(c.playKnobTurn(vol) == 0.0);
        // tapped twice: back to its default
        r.click(vr);
        r.click(vr);
        assert(r.engine.value("volume") == -12.0);
        // an effect's knob is its mix AND its switch: turned up it is on, turned down to nothing it is off
        const auto rr = c.playKnobRect(rev);
        assert(r.engine.value("reverb.on") == 0.0 && c.playKnobTurn(rev) == 0.0);
        r.press(cx(rr), cy(rr));
        r.move(cx(rr), cy(rr) - 80.0);
        assert(r.engine.value("reverb.on") == 1.0 && std::fabs(r.engine.value("reverb.mix") - 0.4) < 1e-9);
        r.move(cx(rr), cy(rr) + 40.0);
        assert(r.engine.value("reverb.on") == 0.0);
        r.release(cx(rr), cy(rr) + 40.0);
        r.settle();
        r.write("pulsar-compact-play");
        pass("compact: 800 x 480, no keybed (a press where it was plays nothing; a MIDI note is heard); the pad moves cutoff and resonance under the finger; a knob is dragged anywhere on its cell, eases to a value set elsewhere, double-tapped is its default; an effect's knob switches it (P-UI-10)");
    }

    void test_compact_edit_reaches_every_parameter_a_group_at_a_time()
    {
        Rig r(std::string(), true);
        r.settle();
        auto &c = r.app.compactView();
        // EDIT: the screen leaving fades out, the one arriving in — caught on the way
        r.click(c.screenKey(1));
        assert(c.screen() == PulsarCompact::Edit && c.screenAmount() < 1.0);
        r.settle();
        assert(c.screenAmount() == 1.0);
        assert(c.tabCount() == 7 && c.tabTitle(0) == "OSC" && c.tabTitle(5) == "FX" && c.tabTitle(6) == "VOICE"); // (no MORE: the table names every group)
        // every parameter of the registry is on exactly one page — but an LFO's curve points, which are drawn into
        const auto &type = r.engine.type();
        std::vector<int> seen(type.params.size(), 0);
        int pages = 0;
        for (int t = 0; t < c.tabCount(); ++t)
        {
            c.showGroup(t, 0, false);
            assert(c.tabRect(t).h >= 40.0 && c.tabRect(t).bottom() <= 480.0);
            const int groups = c.groupCount();
            for (int g = 0; g < groups; ++g)
            {
                c.showGroup(t, g, false);
                ++pages;
                assert(c.groupRect(g).h >= 40.0 && c.groupRect(g).w >= 50.0 && c.groupRect(g).right() <= 800.0);
                assert(c.controlCount() > 0);
                for (int i = 0; i < c.controlCount(); ++i)
                {
                    ++seen[(size_t)type.paramIndex(c.controlParam(i))];
                    const auto cell = c.controlRect(i);
                    assert(cell.x >= 0.0 && cell.right() <= 800.5 && cell.y >= 100.0 && cell.bottom() <= 428.0); // under the groups, over the tabs
                    if (c.controlIsKnob(i)) assert(cell.w >= 100.0 && cell.h >= 100.0);
                    else if (c.controlIsStep(i)) assert(c.stepRect(i, -1).w >= 44.0 && c.stepRect(i, 1).h >= 40.0);
                    else
                        for (int ch = 0; ch < (int)type.params[(size_t)type.paramIndex(c.controlParam(i))].choices.size(); ++ch)
                            assert(c.choiceRect(i, ch).w >= 56.0 && c.choiceRect(i, ch).h >= 40.0 && c.choiceRect(i, ch).right() <= 800.5);
                    for (int j = 0; j < i; ++j) // no two controls share a place
                    {
                        const auto o = c.controlRect(j);
                        assert(cell.x >= o.right() - 0.5 || o.x >= cell.right() - 0.5 || cell.y >= o.bottom() - 0.5 || o.y >= cell.bottom() - 0.5);
                    }
                }
            }
        }
        int curve = 0;
        for (size_t p = 0; p < type.params.size(); ++p)
        {
            const std::string &n = type.params[p].name;
            const bool isCurve = n.compare(0, 3, "lfo") == 0 && n.size() > 5 && n[4] == '.' && (n.substr(5) == "points" || (n.size() == 8 && n[5] == 'p'));
            curve += isCurve;
            // (REQ-pulsar-18: the lab's additions are not on this screen)
            const auto dot = n.find('.');
            const std::string grp = n.substr(0, dot), tail = dot == std::string::npos ? std::string() : n.substr(dot + 1);
            const bool lab = tail == "place" || tail == "rack" || n == "macro.count" || (grp == "macro" && std::atoi(tail.c_str()) > 4) ||
                             (grp.rfind("mod", 0) == 0 && grp.size() > 3 && std::atoi(grp.c_str() + 3) > 8);
            assert(seen[p] == (isCurve || lab ? 0 : 1));
        }
        assert(curve == 51 && pages == 39); // (40 while Pulsar had its wavetable layer)

        // by hand: the FX tab, its Chorus, switched on, its mix turned
        c.showGroup(0, 0, false);
        r.settle();
        r.click(c.tabRect(5));
        assert(c.tab() == 0 && c.pageAmount() > 0.0 && c.pageAmount() < 1.0); // the page leaving fades OUT first: still it, part gone
        r.settle();
        assert(c.tab() == 5 && c.pageAmount() == 1.0);
        int chorus = -1;
        for (int g = 0; g < c.groupCount(); ++g)
            if (c.groupPrefix(g) == "chorus") chorus = g;
        assert(chorus >= 0);
        r.click(c.groupRect(chorus));
        r.settle();
        assert(c.group() == chorus && c.controlIndex("chorus.on") >= 0);
        r.click(c.choiceRect(c.controlIndex("chorus.on"), 1));
        assert(r.engine.value("chorus.on") == 1.0);
        const auto mix = c.controlRect(c.controlIndex("chorus.mix"));
        r.press(cx(mix), cy(mix));
        r.move(cx(mix), cy(mix) - 100.0);
        assert(std::fabs(r.engine.value("chorus.mix") - 0.9) < 1e-9 && std::fabs(c.knobTurn("chorus.mix") - 0.9) < 1e-9);
        r.release(cx(mix), cy(mix) - 100.0);
        r.settle();
        r.write("pulsar-compact-edit-fx");
        // a long choice — the matrix's eighty-eight destinations — is a display: a step either side, or dragged sideways
        r.click(c.tabRect(4));
        r.settle();
        r.click(c.groupRect(1));
        r.settle();
        const int dest = c.controlIndex("mod1.dest");
        assert(dest >= 0 && c.controlIsStep(dest) && r.engine.value("mod1.dest") == 0.0);
        r.click(c.stepRect(dest, 1));
        r.click(c.stepRect(dest, 1));
        r.click(c.stepRect(dest, -1));
        assert(r.engine.value("mod1.dest") == 1.0);
        const auto body = c.controlRect(dest);
        r.press(cx(body), body.bottom() - 12.0);
        r.move(cx(body) + 14.0 * 5 + 2.0, body.bottom() - 12.0);
        assert(r.engine.value("mod1.dest") == 6.0);
        r.release(cx(body) + 72.0, body.bottom() - 12.0);
        // the tab remembers its group
        r.click(c.tabRect(5));
        r.settle();
        assert(c.tab() == 5 && c.group() == chorus);
        r.click(c.screenKey(0));
        r.settle();
        assert(c.screen() == PulsarCompact::Play);
        pass("compact EDIT: seven tabs, thirty-nine groups; every parameter of the registry on exactly one page (an LFO's curve points apart), every control inside the screen, finger-sized, none over another; a switch, a knob, a long choice stepped and dragged, by hand (P-UI-10)");
    }

    void test_compact_presets_are_browsed_and_saved_with_no_keyboard()
    {
        const std::string dir = (std::filesystem::temp_directory_path() / ("pulsar_compact_" + std::to_string((long)getpid()))).string();
        std::filesystem::remove_all(dir);
        Rig r(dir, true);
        r.settle();
        auto &c = r.app.compactView();
        r.click(c.presetKey(1));
        r.click(c.presetKey(1));
        assert(r.app.preset() == 1);
        r.click(c.presetKey(-1));
        assert(r.app.preset() == 0 && r.app.presetName() == "Init");
        // the name opens the browser, through its opacity
        r.click(c.presetKey(0));
        r.frame();
        assert(c.browserOpen() && c.browserAmount() > 0.0 && c.browserAmount() < 1.0);
        r.settle();
        assert(c.browserAmount() == 1.0 && r.app.categoryName(c.category()) == "Init");
        int bass = -1;
        for (int k = 0; k < r.app.categoryCount(); ++k)
        {
            assert(c.categoryRect(k).h >= 40.0 && c.categoryRect(k).bottom() <= 480.0);
            if (r.app.categoryName(k) == "Bass") bass = k;
        }
        r.click(c.categoryRect(bass));
        assert(c.category() == bass);
        // a row tapped plays that preset, and the browser stays: the next is a tap away
        r.click(c.presetRowRect(2));
        const std::string second = c.presetRowName(2);
        assert(c.browserOpen() && r.app.presetName() == second && r.app.lastError().empty());
        r.click(c.presetRowRect(4));
        assert(r.app.presetName() == c.presetRowName(4) && c.presetRowName(4) != second);
        // dragged, the list scrolls and nothing is loaded
        const auto top = c.presetRowRect(0);
        const std::string was = r.app.presetName();
        r.press(cx(top), cy(top) + 200.0);
        r.move(cx(top), cy(top) + 60.0);
        r.release(cx(top), cy(top) + 60.0);
        assert(std::fabs(c.presetRowRect(0).y - (top.y - 140.0)) < 0.01 && r.app.presetName() == was);
        r.write("pulsar-compact-presets");
        // P-UI-8 holds: a shipped preset is never written over — Save makes a copy, named after it (no keys to type on)
        r.engine.set("filter.res", 0.61);
        r.click(c.saveRect(0));
        assert(r.app.presetName() == was + " 2" && r.app.lastError().empty());
        assert(std::filesystem::exists(dir + "/" + was + " 2.slpreset"));
        assert(r.app.categoryName(c.category()) == "User" && c.browserOpen());
        // … the user's own IS written over
        r.engine.set("filter.res", 0.33);
        r.click(c.saveRect(0));
        assert(r.app.presetName() == was + " 2" && !std::filesystem::exists(dir + "/" + was + " 3.slpreset"));
        {
            std::ifstream in(dir + "/" + was + " 2.slpreset");
            std::stringstream ss;
            ss << in.rdbuf();
            assert(ss.str().find("filter.res = 0.33") != std::string::npos);
        }
        // Save As New counts on
        r.click(c.saveRect(1));
        assert(r.app.presetName() == was + " 3" && std::filesystem::exists(dir + "/" + was + " 3.slpreset"));
        // the default is never written over either: its copy has a name of its own
        r.app.loadPreset(0);
        r.click(c.saveRect(0));
        assert(r.app.presetName() == "My Sound 2" && std::filesystem::exists(dir + "/My Sound 2.slpreset"));
        // the name again shuts the browser
        r.click(c.presetKey(0));
        r.settle();
        assert(!c.browserOpen() && c.browserAmount() == 0.0);
        std::filesystem::remove_all(dir);
        pass("compact presets: the steps, the browser (folders, a tap plays and it stays, a drag scrolls), Save over the user's own, a copy named \"<name> 2\" of a shipped preset or the default, Save As New counting on (P-UI-10, P-UI-8)");
    }

    void test_the_gear_chooses_the_layout_and_the_preset_stays()
    {
        Rig r;
        r.settle();
        r.app.loadPreset(5);
        const std::string name = r.app.presetName();
        std::vector<int> told;
        r.app.onLayout = [&](bool compact) { told.push_back(compact ? 1 : 0); };
        // the full window's gear: on the nameplate, clear of the pages' tabs
        auto *face = r.app.editor().panel().face();
        const auto gear = r.app.gearRect();
        assert(gear.right() <= face->x.value() + face->tabRect(0).x && gear.x > r.app.saveRect(1).right() + 90.0 && gear.bottom() < 50.0);
        r.click(gear);
        assert(r.app.sheet().open());
        r.settle();
        assert(r.app.sheet().amount() == 1.0);
        r.write("pulsar-settings");
        // the tempo is here too
        r.click(r.app.sheet().tempoKey(1));
        assert(r.engine.tempo() == 141.0 && r.app.sheet().open());
        // Compact: the app is 800 x 480, says so to its host, and arrives through its opacity
        r.click(r.app.sheet().layoutKey(1));
        assert(r.app.compact() && r.app.width() == 800.0 && r.app.height() == 480.0 && told == std::vector<int>{1});
        assert(r.app.layoutAmount() < 1.0);
        r.resurface();
        r.settle();
        assert(r.app.layoutAmount() == 1.0 && r.app.presetName() == name && r.app.preset() == 5 && r.inked() > 0.3);
        // the computer's keys still play (a keyboard plugged into the small screen's machine)
        assert(r.app.key('a', true) && r.app.held(60));
        r.app.key('a', false);
        // … and back, from the compact bar's gear
        auto &c = r.app.compactView();
        r.click(c.gearRect());
        r.settle();
        assert(c.sheet().open() && c.sheet().amount() == 1.0);
        r.write("pulsar-compact-settings");
        r.click(c.sheet().layoutKey(1)); // the layout it is in: the sheet shuts, nothing changes
        assert(r.app.compact() && told.size() == 1);
        r.click(c.gearRect());
        r.click(c.sheet().layoutKey(0));
        assert(!r.app.compact() && r.app.width() == 1170.0 && r.app.height() < 700.0 && told == (std::vector<int>{1, 0}));
        r.resurface();
        r.settle();
        assert(r.app.presetName() == name && r.app.keyRect(60).w > 4.0);
        // a press outside the sheet shuts it and does nothing else
        r.click(r.app.gearRect());
        const auto key = r.app.keyRect(60);
        r.click(key);
        assert(!r.app.sheet().open() && !r.app.held(60));
        // a compact screen of another size: the layout scales to it, centred
        r.app.setCompact(true);
        r.app.setSize(1024.0, 600.0);
        r.resurface();
        r.settle();
        assert(std::fabs(c.scale() - 1.25) < 1e-9 && std::fabs(c.gearRect().right() - (12.0 + 788.0 * 1.25)) < 0.01 && c.tabRect(c.tabCount() - 1).bottom() <= 600.0);
        r.write("pulsar-compact-1024");
        pass("the gear's sheet: Layout — Full / Compact, and the tempo; the app changes size, tells its host, arrives eased; the preset stays; the compact layout scales to a larger screen (P-UI-10)");
    }
}

int main()
{
    test_the_window_is_the_machine_and_its_deck();
    test_a_key_pressed_is_heard_and_comes_back_up_eased();
    test_the_computers_keys_play_and_the_octave_moves();
    test_the_preset_keys_step_through_the_presets();
    test_a_knob_of_the_face_moves_the_engine();
    test_init_save_and_save_as();
    test_the_compact_layout_is_played_from_a_pad_and_eight_knobs_with_no_keys();
    test_compact_edit_reaches_every_parameter_a_group_at_a_time();
    test_compact_presets_are_browsed_and_saved_with_no_keyboard();
    test_the_gear_chooses_the_layout_and_the_preset_stays();
    std::printf("\n%d passed, 0 failed\n", gPassed);
    return 0;
}
