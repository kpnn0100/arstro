/*
 *  Pulsar — the Linux host: a GTK3 window drawn through Artboard's CairoTarget, the sound server through
 *  PulseAudio's simple API (which PipeWire serves too), MIDI keyboards through the ALSA sequencer; and, with no
 *  window at all, the same engine from a shell (`pulsar render`, `pulsar shot`, `pulsar params`, `pulsar presets`).
 *  The only OS code Pulsar has: everything it decides is the engine's or the app's.
 */
#include "PulsarApp.h"
#include "widgets/AnalogFace.h"
#include "../../core/Artboard/src/adapter/native/CairoTarget.h"
#include <gtk/gtk.h>
#include <pulse/error.h>
#include <pulse/simple.h>
#ifdef PULSAR_HAVE_ALSA
#include <alsa/asoundlib.h>
#endif
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

using arstro::pulsar::Preset;
using arstro::pulsar::PulsarApp;
using arstro::pulsar::PulsarEngine;
namespace fs = std::filesystem;

namespace
{
    std::string readText(const std::string &path)
    {
        std::ifstream in(path, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    /** The presets: the ones shipped with Solaris for this instrument, then the user's own (the folder Solaris's
     *  `preset save` writes) — one set of sounds for the app, the plugin's host and the DAW. */
    /** The user's own presets — where Save writes, and Solaris's `preset save` too (R-PRESET-1). */
    std::string userPresetDir()
    {
        if (const char *f = std::getenv("PULSAR_USER_PRESETS")) return f;
        const char *xd = std::getenv("XDG_DATA_HOME"), *home = std::getenv("HOME");
        if (xd) return std::string(xd) + "/solaris/presets/pulsar";
        if (home) return std::string(home) + "/.local/share/solaris/presets/pulsar";
        return std::string();
    }

    /** P-UI-10: the machine's choice of layout — one line, `layout = compact`, in Pulsar's settings. */
    std::string settingsPath()
    {
        if (const char *f = std::getenv("PULSAR_SETTINGS")) return f;
        const char *xc = std::getenv("XDG_CONFIG_HOME"), *home = std::getenv("HOME");
        if (xc) return std::string(xc) + "/pulsar/settings";
        if (home) return std::string(home) + "/.config/pulsar/settings";
        return std::string();
    }
    bool savedCompact()
    {
        std::ifstream in(settingsPath());
        std::string line;
        while (std::getline(in, line))
        {
            line.erase(std::remove(line.begin(), line.end(), ' '), line.end());
            if (line == "layout=compact") return true;
        }
        return false;
    }
    void saveCompact(bool compact)
    {
        const std::string path = settingsPath();
        if (path.empty()) return;
        std::error_code ec;
        fs::create_directories(fs::path(path).parent_path(), ec);
        std::ofstream out(path, std::ios::binary);
        out << "layout = " << (compact ? "compact" : "full") << "\n";
    }

    std::vector<Preset> findPresets()
    {
        std::vector<std::string> dirs;
        if (const char *f = std::getenv("PULSAR_PRESETS")) dirs.push_back(f);
        else
        {
#ifdef PULSAR_PRESETS_DIR
            dirs.push_back(PULSAR_PRESETS_DIR);
#endif
            if (!userPresetDir().empty()) dirs.push_back(userPresetDir());
        }
        std::vector<Preset> out;
        for (size_t di = 0; di < dirs.size(); ++di)
        {
            const auto &d = dirs[di];
            std::error_code ec;
            std::vector<Preset> here;
            const bool shipped = d != userPresetDir(); // P-UI-8: the shipped are copied by Save, never written over
            for (const auto &e : fs::directory_iterator(d, ec))
                if (e.path().extension() == ".slpreset")
                {
                    Preset p{e.path().stem().string(), readText(e.path().string())};
                    p.factory = shipped;
                    here.push_back(p);
                }
            std::sort(here.begin(), here.end(), [](const Preset &a, const Preset &b) { return a.name < b.name; });
            out.insert(out.end(), here.begin(), here.end());
        }
        return out;
    }

    bool writeWav(const std::string &path, const std::vector<float> &stereo)
    {
        std::ofstream out(path, std::ios::binary);
        if (!out) return false;
        const uint32_t frames = (uint32_t)(stereo.size() / 2), bytes = frames * 4, rate = PulsarEngine::kRate;
        auto u32 = [&](uint32_t v) { out.write((const char *)&v, 4); };
        auto u16 = [&](uint16_t v) { out.write((const char *)&v, 2); };
        out.write("RIFF", 4); u32(36 + bytes); out.write("WAVEfmt ", 8); u32(16); u16(1); u16(2); u32(rate); u32(rate * 4); u16(4); u16(16);
        out.write("data", 4); u32(bytes);
        for (float x : stereo) u16((uint16_t)(int16_t)std::lround(std::clamp(x, -1.0f, 1.0f) * 32767.0f));
        return (bool)out;
    }

    int usage()
    {
        std::printf(
            "pulsar — Pulsar by arstro, the analog synth\n\n"
            "  pulsar [--layout full|compact] [--fullscreen]\n"
            "                                           the window: play it (keys A … L and W … P, Z / X the octave, , / . the presets);\n"
            "                                           the layout is the one last chosen from the gear unless said here\n"
            "  pulsar render --out <file.wav> [--preset <file.slpreset>] [--set <name>=<value>]…\n"
            "                [--notes 57,60,64] [--hold <s>] [--seconds <s>] [--bpm <n>]\n"
            "                                           the same engine offline: the notes held, then released, 16-bit stereo\n"
            "  pulsar shot --out <file.png> [--preset <file.slpreset>] [--notes 57,60,64] [--page 0…3]\n"
            "              [--layout compact [--screen play|edit|presets|settings] [--tab <n>] [--group <n>] [--size <w>x<h>]]\n"
            "                                           the window drawn into a picture, with no display\n"
            "  pulsar params                            every parameter: name, range, default, unit (the registry's)\n"
            "  pulsar presets                           the presets it finds\n"
            "Exit: 0 ok · 2 usage · 3 refused (the line says what)\n");
        return 2;
    }

    struct Args
    {
        std::string out, preset, layout, screen = "play";
        int tab = 0, group = 0, width = 0, height = 0;
        bool fullscreen = false;
        std::vector<std::string> sets;
        std::vector<int> notes{57, 60, 64};
        double hold = 2.0, seconds = 4.0, bpm = 140.0;
        int page = 0;
        bool ok = true;
    };
    Args parse(int argc, char **argv, int from)
    {
        Args a;
        for (int i = from; i < argc; ++i)
        {
            const std::string k = argv[i];
            auto next = [&]() -> std::string { if (i + 1 >= argc) { a.ok = false; return {}; } return argv[++i]; };
            if (k == "--out") a.out = next();
            else if (k == "--preset") a.preset = next();
            else if (k == "--set") a.sets.push_back(next());
            else if (k == "--hold") a.hold = std::atof(next().c_str());
            else if (k == "--seconds") a.seconds = std::atof(next().c_str());
            else if (k == "--bpm") a.bpm = std::atof(next().c_str());
            else if (k == "--page") a.page = std::atoi(next().c_str());
            else if (k == "--tab") a.tab = std::atoi(next().c_str());
            else if (k == "--group") a.group = std::atoi(next().c_str());
            else if (k == "--fullscreen") a.fullscreen = true;
            else if (k == "--size") { if (std::sscanf(next().c_str(), "%dx%d", &a.width, &a.height) != 2) a.ok = false; }
            else if (k == "--layout")
            {
                a.layout = next();
                if (a.layout != "full" && a.layout != "compact") { std::fprintf(stderr, "refused: a layout is `full` or `compact`\n"); a.ok = false; }
            }
            else if (k == "--screen")
            {
                a.screen = next();
                if (a.screen != "play" && a.screen != "edit" && a.screen != "presets" && a.screen != "settings") { std::fprintf(stderr, "refused: a screen is play, edit, presets or settings\n"); a.ok = false; }
            }
            else if (k == "--notes")
            {
                a.notes.clear();
                std::stringstream ss(next());
                std::string n;
                while (std::getline(ss, n, ',')) a.notes.push_back(std::atoi(n.c_str()));
            }
            else { std::fprintf(stderr, "refused: `%s` is not an option\n", k.c_str()); a.ok = false; }
        }
        return a;
    }
    /** The preset, then each `--set`: 0, or 3 with the refusal printed. */
    int prepare(PulsarEngine &e, const Args &a)
    {
        if (!a.preset.empty())
        {
            const std::string text = readText(a.preset);
            std::string name, err;
            if (text.empty()) { std::fprintf(stderr, "refused: cannot read %s\n", a.preset.c_str()); return 3; }
            if (!e.loadPreset(text, name, err)) { std::fprintf(stderr, "refused: %s: %s\n", a.preset.c_str(), err.c_str()); return 3; }
        }
        for (const auto &s : a.sets)
        {
            const auto eq = s.find('=');
            const std::string key = eq == std::string::npos ? s : s.substr(0, eq);
            const int i = e.type().paramIndex(key);
            double v = 0.0;
            if (eq == std::string::npos || i < 0) { std::fprintf(stderr, "refused: Pulsar has no parameter `%s`\n", key.c_str()); return 3; }
            if (!arstro::paramFromText(e.type().params[(size_t)i], s.substr(eq + 1), v))
            {
                std::fprintf(stderr, "refused: `%s` is not a value of `%s`\n", s.substr(eq + 1).c_str(), key.c_str());
                return 3;
            }
            e.set(i, v);
        }
        return 0;
    }

    int render(const Args &a)
    {
        if (a.out.empty()) return usage();
        PulsarEngine e(a.bpm);
        if (const int r = prepare(e, a)) return r;
        const int total = (int)(a.seconds * PulsarEngine::kRate), off = std::min(total, (int)(a.hold * PulsarEngine::kRate));
        std::vector<float> y((size_t)total * 2, 0.0f);
        for (int n : a.notes) e.note(n, 110);
        e.render(y.data(), off);
        for (int n : a.notes) e.note(n, 0);
        e.render(y.data() + (size_t)off * 2, total - off);
        if (!writeWav(a.out, y)) { std::fprintf(stderr, "refused: cannot write %s\n", a.out.c_str()); return 3; }
        double peak = 0, sum = 0;
        for (float x : y) { peak = std::max(peak, (double)std::fabs(x)); sum += (double)x * x; }
        std::printf("rendered %s: %.2f s, peak %.2f dBFS, rms %.2f dB\n", a.out.c_str(), a.seconds, 20.0 * std::log10(std::max(1e-9, peak)),
                    10.0 * std::log10(std::max(1e-18, sum / (double)y.size())));
        return 0;
    }

    int shot(const Args &a)
    {
        if (a.out.empty()) return usage();
        PulsarEngine e(a.bpm);
        if (const int r = prepare(e, a)) return r;
        const bool compact = a.layout == "compact";
        PulsarApp app(e, findPresets(), userPresetDir(), compact);
        if (auto *face = app.editor().panel().face()) face->setPage(a.page, false); // 0 Main · 1 Voice · 2 Matrix · 3 FX
        if (compact)
        {
            if (a.width > 0 && a.height > 0) app.setSize(a.width, a.height);
            auto &c = app.compactView();
            if (!app.loadPreset(1)) app.loadPreset(0);
            if (a.screen == "edit") { c.setScreen(arstro::pulsar::PulsarCompact::Edit); c.showGroup(a.tab, a.group, false); }
            if (a.screen == "presets") c.openBrowser(true);
        }
        if (a.screen == "settings") app.sheet().setOpen(true);
        cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, (int)app.width(), (int)app.height());
        cairo_t *cr = cairo_create(surf);
        artboard::CairoTarget target;
        target.setContext(cr);
        std::vector<float> scratch(2 * 4800);
        if (compact) for (int n : a.notes) e.note(n, 100); // (its notes are a MIDI keyboard's)
        else if (a.screen != "settings") for (int n : a.notes) { const auto r = app.keyRect(n); app.pointer(0, r.x + r.w * 0.5, r.y + r.h * 0.5, 0, 0.0); break; } // one key held, as a hand would
        for (int f = 0; f < 40; ++f)
        {
            e.render(scratch.data(), 800);
            app.render(target, f * 16.0);
        }
        cairo_surface_flush(surf);
        const bool ok = cairo_surface_write_to_png(surf, a.out.c_str()) == CAIRO_STATUS_SUCCESS;
        cairo_destroy(cr);
        cairo_surface_destroy(surf);
        if (!ok) { std::fprintf(stderr, "refused: cannot write %s\n", a.out.c_str()); return 3; }
        std::printf("drew %s: %d x %d\n", a.out.c_str(), (int)app.width(), (int)app.height());
        return 0;
    }

    // ── the window ──────────────────────────────────────────────────────────────────────────
    struct Win
    {
        PulsarEngine engine;
        PulsarApp app;
        GtkWidget *window = nullptr, *area = nullptr;
        artboard::CairoTarget target;
        gint64 startUs = 0;
        std::atomic<bool> running{true};
        std::thread audio, midi;
        std::string audioError;
        explicit Win(bool compact) : engine(140.0), app(engine, findPresets(), userPresetDir(), compact) {}
    };
    double nowMs(const Win &w) { return (g_get_monotonic_time() - w.startUs) / 1000.0; }

    gboolean onDraw(GtkWidget *widget, cairo_t *cr, gpointer user)
    {
        auto *w = static_cast<Win *>(user);
        const double W = gtk_widget_get_allocated_width(widget), H = gtk_widget_get_allocated_height(widget);
        if (W != w->app.width() || H != w->app.height()) w->app.setSize(W, H);
        w->target.setContext(cr);
        w->app.render(w->target, nowMs(*w));
        return FALSE;
    }
    gboolean onTick(GtkWidget *widget, GdkFrameClock *, gpointer) { gtk_widget_queue_draw(widget); return G_SOURCE_CONTINUE; }
    gboolean onButton(GtkWidget *widget, GdkEventButton *e, gpointer user)
    {
        auto *w = static_cast<Win *>(user);
        if (e->type != GDK_BUTTON_PRESS && e->type != GDK_BUTTON_RELEASE) return TRUE; // GTK's own double-press events: the app times clicks itself
        gtk_widget_grab_focus(widget);
        w->app.pointer(e->type == GDK_BUTTON_PRESS ? 0 : 2, e->x, e->y, e->button == 3 ? 2 : 0, nowMs(*w), e->state & GDK_SHIFT_MASK, e->state & GDK_CONTROL_MASK);
        return TRUE;
    }
    gboolean onMotion(GtkWidget *, GdkEventMotion *e, gpointer user)
    {
        auto *w = static_cast<Win *>(user);
        w->app.pointer(1, e->x, e->y, 0, nowMs(*w), e->state & GDK_SHIFT_MASK, e->state & GDK_CONTROL_MASK);
        return TRUE;
    }
    gboolean onScroll(GtkWidget *, GdkEventScroll *e, gpointer user)
    {
        auto *w = static_cast<Win *>(user);
        double dy = 0.0;
        if (e->direction == GDK_SCROLL_UP) dy = -1.0;
        else if (e->direction == GDK_SCROLL_DOWN) dy = 1.0;
        else if (e->direction == GDK_SCROLL_SMOOTH) dy = e->delta_y;
        if (dy != 0.0) w->app.wheel(e->x, e->y, dy, nowMs(*w));
        return TRUE;
    }
    gboolean onKey(GtkWidget *, GdkEventKey *e, gpointer user)
    {
        auto *w = static_cast<Win *>(user);
        if (e->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)) return FALSE;
        // the character as typed (a preset's name keeps its case); Backspace, Enter and Escape as their codes (P-UI-8)
        guint32 ch = e->keyval == GDK_KEY_BackSpace ? 8 : e->keyval == GDK_KEY_Return || e->keyval == GDK_KEY_KP_Enter ? 13 : e->keyval == GDK_KEY_Escape ? 27
                                                                                                               : gdk_keyval_to_unicode(e->keyval);
        return ch > 0 && ch < 128 && w->app.key((int)ch, e->type == GDK_KEY_PRESS) ? TRUE : FALSE;
    }

    void audioThread(Win *w)
    {
        pa_sample_spec spec;
        spec.format = PA_SAMPLE_FLOAT32LE;
        spec.rate = PulsarEngine::kRate;
        spec.channels = 2;
        const int frames = 256; // 5 ms a write: a key is heard within two of them and the server's own buffer
        pa_buffer_attr attr;
        attr.maxlength = (uint32_t)-1;
        attr.tlength = (uint32_t)(frames * 8 * 3);
        attr.prebuf = (uint32_t)-1;
        attr.minreq = (uint32_t)-1;
        attr.fragsize = (uint32_t)-1;
        int err = 0;
        pa_simple *pa = pa_simple_new(nullptr, "Pulsar", PA_STREAM_PLAYBACK, nullptr, "synth", &spec, nullptr, &attr, &err);
        if (!pa)
        {
            w->audioError = pa_strerror(err);
            std::fprintf(stderr, "pulsar: no sound — the sound server refused: %s\n", w->audioError.c_str());
            return;
        }
        std::vector<float> buf((size_t)frames * 2);
        while (w->running.load())
        {
            w->engine.render(buf.data(), frames);
            if (pa_simple_write(pa, buf.data(), buf.size() * sizeof(float), &err) < 0) break; // its back-pressure is the clock
        }
        pa_simple_free(pa);
    }

#ifdef PULSAR_HAVE_ALSA
    void midiThread(Win *w)
    {
        snd_seq_t *seq = nullptr;
        if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_INPUT, SND_SEQ_NONBLOCK) < 0) return;
        snd_seq_set_client_name(seq, "Pulsar");
        const int port = snd_seq_create_simple_port(seq, "Pulsar MIDI in", SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE,
                                                    SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
        // every keyboard there is, connected: a player plugs one in and plays
        snd_seq_client_info_t *ci;
        snd_seq_port_info_t *pi;
        snd_seq_client_info_alloca(&ci);
        snd_seq_port_info_alloca(&pi);
        snd_seq_client_info_set_client(ci, -1);
        while (snd_seq_query_next_client(seq, ci) >= 0)
        {
            const int client = snd_seq_client_info_get_client(ci);
            if (client == snd_seq_client_id(seq) || client == 0) continue;
            snd_seq_port_info_set_client(pi, client);
            snd_seq_port_info_set_port(pi, -1);
            while (snd_seq_query_next_port(seq, pi) >= 0)
            {
                const unsigned caps = snd_seq_port_info_get_capability(pi);
                if ((caps & SND_SEQ_PORT_CAP_READ) && (caps & SND_SEQ_PORT_CAP_SUBS_READ)) snd_seq_connect_from(seq, port, client, snd_seq_port_info_get_port(pi));
            }
        }
        const int nfds = snd_seq_poll_descriptors_count(seq, POLLIN);
        std::vector<pollfd> fds((size_t)nfds);
        snd_seq_poll_descriptors(seq, fds.data(), (unsigned)nfds, POLLIN);
        while (w->running.load())
        {
            if (poll(fds.data(), (nfds_t)nfds, 50) <= 0) continue;
            snd_seq_event_t *ev = nullptr;
            while (snd_seq_event_input(seq, &ev) >= 0 && ev)
            {
                if (ev->type == SND_SEQ_EVENT_NOTEON) w->engine.note(ev->data.note.note, ev->data.note.velocity);
                else if (ev->type == SND_SEQ_EVENT_NOTEOFF) w->engine.note(ev->data.note.note, 0);
                else if (ev->type == SND_SEQ_EVENT_PITCHBEND) w->engine.bend(ev->data.control.value / 8192.0);
                else if (ev->type == SND_SEQ_EVENT_CONTROLLER && ev->data.control.param == 1) w->engine.mod(ev->data.control.value / 127.0);
            }
        }
        snd_seq_close(seq);
    }
#endif

    int window(int argc, char **argv, const Args &a)
    {
        gtk_init(&argc, &argv);
        Win w(a.layout.empty() ? savedCompact() : a.layout == "compact");
        w.startUs = g_get_monotonic_time();
        if (!w.app.loadPreset(1)) w.app.loadPreset(0); // it opens on its first preset after Init: a sound worth hearing at the first key

        w.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
        gtk_window_set_title(GTK_WINDOW(w.window), "Pulsar by arstro");
        gtk_window_set_default_size(GTK_WINDOW(w.window), (int)w.app.width(), (int)w.app.height());
        gtk_window_set_resizable(GTK_WINDOW(w.window), FALSE); // a designed face: one size (Solaris R-UI-22)
        w.area = gtk_drawing_area_new();
        gtk_widget_set_size_request(w.area, (int)w.app.width(), (int)w.app.height());
        gtk_widget_set_can_focus(w.area, TRUE);
        gtk_widget_add_events(w.area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK | GDK_SCROLL_MASK |
                                          GDK_SMOOTH_SCROLL_MASK | GDK_KEY_PRESS_MASK | GDK_KEY_RELEASE_MASK);
        g_signal_connect(w.window, "destroy", G_CALLBACK(gtk_main_quit), nullptr);
        g_signal_connect(w.area, "draw", G_CALLBACK(onDraw), &w);
        g_signal_connect(w.area, "button-press-event", G_CALLBACK(onButton), &w);
        g_signal_connect(w.area, "button-release-event", G_CALLBACK(onButton), &w);
        g_signal_connect(w.area, "motion-notify-event", G_CALLBACK(onMotion), &w);
        g_signal_connect(w.area, "scroll-event", G_CALLBACK(onScroll), &w);
        g_signal_connect(w.area, "key-press-event", G_CALLBACK(onKey), &w);
        g_signal_connect(w.area, "key-release-event", G_CALLBACK(onKey), &w);
        gtk_container_add(GTK_CONTAINER(w.window), w.area);
        // P-UI-10: the gear's choice — the window takes the layout's size, and the machine remembers it
        w.app.onLayout = [&w](bool compact) {
            saveCompact(compact);
            double pw = 0, ph = 0;
            w.app.preferredSize(pw, ph);
            gtk_widget_set_size_request(w.area, (int)pw, (int)ph);
            gtk_window_resize(GTK_WINDOW(w.window), (int)pw, (int)ph);
        };
        if (a.fullscreen)
        {
            // a small screen's whole face: the compact layout scales to it
            gtk_widget_set_size_request(w.area, 160, 96);
            gtk_window_set_resizable(GTK_WINDOW(w.window), TRUE);
            gtk_window_fullscreen(GTK_WINDOW(w.window));
        }
        gtk_widget_show_all(w.window);
        gtk_widget_grab_focus(w.area);
        gtk_widget_add_tick_callback(w.area, onTick, nullptr, nullptr); // a frame a display refresh

        w.audio = std::thread(audioThread, &w);
#ifdef PULSAR_HAVE_ALSA
        w.midi = std::thread(midiThread, &w);
#endif
        gtk_main();
        w.running = false;
        if (w.audio.joinable()) w.audio.join();
        if (w.midi.joinable()) w.midi.join();
        return 0;
    }
}

int main(int argc, char **argv)
{
    const std::string verb = argc > 1 ? argv[1] : "";
    if (verb == "--help" || verb == "-h" || verb == "help") { usage(); return 0; }
    if (verb == "render" || verb == "shot")
    {
        const Args a = parse(argc, argv, 2);
        if (!a.ok) return usage();
        return verb == "render" ? render(a) : shot(a);
    }
    if (verb == "params")
    {
        PulsarEngine e;
        for (const auto &p : e.type().params)
        {
            if (p.isChoice())
            {
                std::string c;
                for (const auto &x : p.choices) c += (c.empty() ? "" : " | ") + x;
                std::printf("%-18s %-16s %s  (default %s)\n", p.name.c_str(), p.label.c_str(), c.c_str(), p.choices[(size_t)p.def].c_str());
            }
            else std::printf("%-18s %-16s %g … %g %s  (default %g)\n", p.name.c_str(), p.label.c_str(), p.min, p.max, p.unit.c_str(), p.def);
        }
        return 0;
    }
    if (verb == "presets")
    {
        for (const auto &p : findPresets()) std::printf("%s\n", p.name.c_str());
        return 0;
    }
    if (!verb.empty() && verb[0] != '-') { std::fprintf(stderr, "refused: `%s` is not a pulsar command\n", verb.c_str()); return usage(); }
    const Args a = parse(argc, argv, 1);
    if (!a.ok) return usage();
    return window(argc, argv, a);
}
