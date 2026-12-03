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

        explicit Rig(std::string userDir = std::string()) : engine(140.0), app(engine, presets(), std::move(userDir))
        {
            surf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, (int)app.width(), (int)app.height());
            cr = cairo_create(surf);
        }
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
}

int main()
{
    test_the_window_is_the_machine_and_its_deck();
    test_a_key_pressed_is_heard_and_comes_back_up_eased();
    test_the_computers_keys_play_and_the_octave_moves();
    test_the_preset_keys_step_through_the_presets();
    test_a_knob_of_the_face_moves_the_engine();
    test_init_save_and_save_as();
    std::printf("\n%d passed, 0 failed\n", gPassed);
    return 0;
}
