/*
 *  solaris_ui tests — Rig: the REAL App over the REAL SolarisService, rendered headlessly.
 *
 *  Interstellar's shots run over a fake service because its real one hosts all of Cosmo. Solaris's
 *  service is headless and cheap, so the rig binds the app's hooks to a real one — every shot and
 *  every UI test is also a check that the window and the service agree (R-UI-6). The host's
 *  machine-facing functions are faked deterministically: three devices, a folder listing, a sine
 *  for any audio file, settings and recents in a scratch folder, no audio output.
 *
 *  The clock is a fixed 16 ms tick, never the wall clock: a mid-transition frame is reproducible only
 *  when the frame INDEX decides where it is. One CairoTarget per rig, re-bound each frame.
 */
#pragma once
#include <chrono>
#include <thread>
#include "App.h"
#include "EmbeddedFonts.h"
#include "SolarisService.h"
#include "adapter/native/CairoTarget.h"
#include <cairo/cairo.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace sltest
{
    namespace fs = std::filesystem;
    using arstro::solaris::SolarisService;

    /** A widget-local rect → window coordinates (the App draws its tree at the identity transform). */
    inline artboard::Rect world(const artboard::Segment &s, const artboard::Rect &r)
    {
        const artboard::Point o = s.worldTransform().apply(artboard::Point{0, 0});
        return artboard::Rect{r.x + o.x, r.y + o.y, r.w, r.h};
    }
    /** … where the tree is drawn scaled: both corners mapped (to window pixels while the App's scale is 1). */
    inline artboard::Rect worldScaled(const artboard::Segment &s, const artboard::Rect &r)
    {
        const artboard::Point a = s.worldTransform().apply(artboard::Point{r.x, r.y}), b = s.worldTransform().apply(artboard::Point{r.x + r.w, r.y + r.h});
        return artboard::Rect{a.x, a.y, b.x - a.x, b.y - a.y};
    }
    inline double cx(const artboard::Rect &r) { return r.x + r.w * 0.5; }
    inline double cy(const artboard::Rect &r) { return r.y + r.h * 0.5; }

    inline std::string scratch(const std::string &sub)
    {
        const char *t = std::getenv("SOLARIS_UI_TEST_DIR");
        fs::path d = (t ? fs::path(t) : fs::temp_directory_path() / "solaris_ui_tests") / sub;
        fs::create_directories(d);
        return d.string();
    }

    /** R-VST-6: other makers' plugins, in process behind the host's seam — Sweet Pad (an instrument: a quiet sine per
     *  held note) and Air Verb (an effect passing its input). One named by `rigPluginCrash()` has crashed — offline
     *  from then on; its own editor is a flag (no window). */
    inline std::string &rigPluginCrash()
    {
        static std::string uid;
        return uid;
    }
    class RigPlugin : public arstro::solaris::IPluginInstance
    {
    public:
        RigPlugin(const std::string &uid, double rate) : mUid(uid), mRate(rate)
        {
            mInst = uid == "0123456789ABCDEF0123456789ABCDEF";
            mParams = mInst ? std::vector<arstro::solaris::PluginParamInfo>{{1, "Level", "", 0.5, 0}, {2, "Brightness", "%", 0.25, 0}}
                            : std::vector<arstro::solaris::PluginParamInfo>{{7, "Mix", "%", 0.3, 0}, {8, "Size", "", 0.6, 0}, {9, "Damping", "", 0.5, 0}};
        }
        bool isInstrument() const override { return mInst; }
        int latency() const override { return 0; }
        const std::vector<arstro::solaris::PluginParamInfo> &params() const override { return mParams; }
        bool process(const float *const *in, float *const *out, int frames, bool reset, const arstro::solaris::PluginNote *notes, int nNotes,
                     const arstro::solaris::PluginChange *, int, double) override
        {
            if (offline()) return false;
            if (reset) mHeld = 0;
            for (int k = 0; k < nNotes; ++k) mHeld += notes[k].on ? 1 : -1;
            for (int i = 0; i < frames; ++i)
                for (int c = 0; c < 2; ++c)
                    out[c][i] = mInst ? (mHeld > 0 ? (float)(0.2 * std::sin(mPhase)) : 0.0f) : (in && in[c] ? in[c][i] : 0.0f);
            mPhase += 2.0 * M_PI * 440.0 / mRate * frames;
            return true;
        }
        bool offline() const override { return mDead || rigPluginCrash() == mUid; } // named: it has crashed, at once
        std::string why() const override { return offline() ? "its process ended (Segmentation fault)" : std::string(); }
        bool getState(std::string &s, std::string &) override { s = "rig"; return true; }
        bool setState(const std::string &, std::string &) override { return true; }
        bool openEditor(const std::string &, std::string &) override { mEditor = true; return true; }
        bool closeEditor(std::string &) override { mEditor = false; return true; }
        bool editorOpen() const override { return mEditor && !offline(); }

    private:
        std::string mUid;
        double mRate, mPhase = 0.0;
        bool mInst = false, mDead = false, mEditor = false;
        int mHeld = 0;
        std::vector<arstro::solaris::PluginParamInfo> mParams;
    };

    /** R-ASSIST-1: sounds a test made, by file name — decoded as they are (mono, at 48 kHz); any other file is a sine. */
    inline std::map<std::string, std::vector<float>> &rigSounds()
    {
        static std::map<std::string, std::vector<float>> sounds;
        return sounds;
    }

    /** R-MIDI-4: where the open keyboard's events go. */
    inline std::function<void(const arstro::solaris::MidiEvent &)> &rigMidi()
    {
        static std::function<void(const arstro::solaris::MidiEvent &)> fn;
        return fn;
    }
    /** A message from the rig's keyboard ("Keystation 49"). */
    inline void rigKey(int status, int d1, int d2)
    {
        arstro::solaris::MidiEvent e;
        e.status = (uint8_t)status;
        e.d1 = (uint8_t)d1;
        e.d2 = (uint8_t)d2;
        if (rigMidi()) rigMidi()(e);
    }

    inline SolarisService::Host fakeHost(const std::string &dir, bool audio = true)
    {
        SolarisService::Host h;
        h.decodeAudio = [](const std::string &path, int rate, arstro::solaris::engine::Pcm &out, std::string &) {
            out.channels = 2;
            const auto made = rigSounds().find(fs::path(path).filename().string()); // R-ASSIST-1: a sound a test made, by its name
            if (made != rigSounds().end())
            {
                out.frames = (long long)made->second.size();
                out.samples.resize((size_t)out.frames * 2);
                for (long long i = 0; i < out.frames; ++i) out.samples[(size_t)i * 2] = out.samples[(size_t)i * 2 + 1] = made->second[(size_t)i];
                return true;
            }
            out.frames = rate / 2;
            out.samples.resize((size_t)out.frames * 2);
            for (long long i = 0; i < out.frames; ++i)
                out.samples[(size_t)i * 2] = out.samples[(size_t)i * 2 + 1] = (float)(0.4 * std::sin(i * 0.05));
            return true;
        };
        h.writeWav = [](const std::string &path, const std::vector<std::vector<float>> &ch, int, int, std::string &) {
            // R-INST-15: a sound drawn in a window is kept by its name, so the decoder gives it back as written
            const std::string name = fs::path(path).filename().string();
            if (name.find("-drawn-") != std::string::npos && !ch.empty()) rigSounds()[name] = ch[0];
            return true;
        };
        // R-VIDEO-1: a picture is any .mp4/.mov/.mkv — ten seconds, 640×360 at 25 frames a second
        h.probeVideo = [](const std::string &path, arstro::solaris::VideoInfo &vi, std::string &err) {
            const auto ext = fs::path(path).extension().string();
            if (ext != ".mp4" && ext != ".mov" && ext != ".mkv") { err = "it has no picture"; return false; }
            vi.duration = 10.0;
            vi.width = 640;
            vi.height = 360;
            vi.fps = 25.0;
            return true;
        };
        h.muxVideo = [](const std::string &, double, const std::vector<std::vector<float>> &, int, const std::string &, std::string &) { return true; };
        h.listDir = [](const std::string &path, std::vector<arstro::solaris::BrowserEntry> &out, std::string &err) {
            if (path.find("nowhere") != std::string::npos) { err = "no such folder"; return false; }
            out = {{"Kicks", path + "/Kicks", "dir"}, {"808 kick.wav", path + "/808 kick.wav", "audio"},
                   {"open hat.wav", path + "/open hat.wav", "audio"}, {"bass loop 128.wav", path + "/bass loop 128.wav", "audio"},
                   {"groove.mid", path + "/groove.mid", "midi"}}; // R-MIDI-1 — last, so no other row moves
            return true;
        };
        h.listDevices = [](std::vector<arstro::solaris::DeviceInfo> &out, std::string &) {
            out = {{"alsa_output.analog", "Built-in Audio Analog Stereo", "out", 2, 48000},
                   {"alsa_output.hdmi", "HDMI / DisplayPort", "out", 2, 48000},
                   {"usb_interface", "Scarlett 2i2 USB", "out", 2, 48000},
                   {"alsa_input.analog", "Built-in Audio Analog Stereo", "in", 2, 48000},
                   {"usb_mic", "Brio 100 Mono", "in", 1, 48000}};
            return true;
        };
        // an output device that keeps time and plays nowhere (the browser's audition, R-EDM-9)
        struct SilentOut : arstro::solaris::IAudioOut
        {
            bool open(const std::string &, int, int, int, std::string &) override { return true; }
            bool write(const float *, int n) override
            {
                // a quarter speed: a half-second sample previews for two real seconds, so a test sees it playing
                std::this_thread::sleep_for(std::chrono::microseconds((long long)n * 4000000 / 48000));
                return true;
            }
            double latency() override { return 0.0; }
        };
        if (audio) h.audioOut = [] { return std::unique_ptr<arstro::solaris::IAudioOut>(new SilentOut()); };
        // R-MIDI-2: a keyboard that is there and plays nothing — `strip arm` works, the monitor runs silent
        // … until a test presses one (`rigKey`)
        struct QuietMidi : arstro::solaris::IMidiIn
        {
            ~QuietMidi() override { rigMidi() = nullptr; }
            std::vector<std::string> on;
            bool open(const std::vector<std::string> &ports, std::function<void(const arstro::solaris::MidiEvent &)> fn, std::string &) override
            {
                rigMidi() = std::move(fn);
                on = ports.empty() ? std::vector<std::string>{"Keystation 49"} : ports;
                return true;
            }
            void close() override { rigMidi() = nullptr; }
            std::vector<std::string> listening() const override { return on; }
        };
        h.listMidiInputs = [](std::vector<arstro::solaris::MidiPort> &out, std::string &) {
            out = {arstro::solaris::MidiPort{"Keystation 49", "Keystation 49"}};
            return true;
        };
        h.midiIn = [] { return std::unique_ptr<arstro::solaris::IMidiIn>(new QuietMidi()); };
        /** R-CTRL-2: a surface's output that takes anything and goes nowhere. */
        struct QuietOut : arstro::solaris::IMidiOut
        {
            bool open(const std::string &, std::string &) override { return true; }
            void send(const std::vector<uint8_t> &) override {}
            void close() override {}
        };
        h.midiOut = [] { return std::unique_ptr<arstro::solaris::IMidiOut>(new QuietOut()); };
        /** R-REC-1: a capture device that hears nothing — enough to arm an audio line, monitor it, record silence. */
        struct QuietIn : arstro::solaris::IAudioIn
        {
            int ch = 2;
            bool open(const std::string &, int, int channels, int, std::string &) override { ch = channels; return true; }
            int read(float *x, int n) override { std::fill(x, x + (size_t)n * (size_t)ch, 0.0f); return n; }
            double latency() override { return 0.0; }
        };
        if (audio) h.audioIn = [] { return std::unique_ptr<arstro::solaris::IAudioIn>(new QuietIn()); };
        h.settingsPath = dir + "/settings.txt";
        h.recentsPath = dir + "/recents";
        h.presetsPath = dir + "/presets/user";       // R-PRESET-1: the rig's own, never the machine's
        h.factoryPresetsPath = dir + "/presets/factory";
        h.templatesPath = dir + "/templates/user";   // R-PRESET-2: likewise
        h.factoryTemplatesPath = dir + "/templates/factory";
        h.libraryPath = dir + "/library";                 // R-PRESET-3: likewise
        h.pluginsPath = dir + "/plugins";                 // R-VST-6: likewise — and two plugins, played in process
        h.scanPlugins = [](const std::vector<std::string> &, std::vector<arstro::solaris::PluginModel> &out, std::vector<std::string> &, std::string &) {
            out = {arstro::solaris::PluginModel{"0123456789ABCDEF0123456789ABCDEF", "Sweet Pad", "Acme", "instrument", "/vst3/Sweet.vst3"},
                   arstro::solaris::PluginModel{"FEDCBA9876543210FEDCBA9876543210", "Air Verb", "Acme", "effect", "/vst3/Air.vst3"}};
            return true;
        };
        h.loadPlugin = [](const std::string &, const std::string &uid, double rate, int, std::string &) -> std::unique_ptr<arstro::solaris::IPluginInstance> {
            return std::make_unique<RigPlugin>(uid, rate);
        };
        return h;
    }

    /** R-ACCESS-2: a target that paints through another and keeps every string drawn — where (window pixels, after the
     *  transform), and under what layers (their alphas multiplied) — what a test reads to see which words a frame said. */
    struct Drawn
    {
        std::string text;
        double x, y, alpha;
    };
    class SpyTarget : public artboard::IRenderTarget
    {
    public:
        artboard::IRenderTarget *to = nullptr;
        std::vector<Drawn> drawn;
        void save() override { mStack.push_back(mT); to->save(); }
        void restore() override
        {
            if (!mStack.empty()) { mT = mStack.back(); mStack.pop_back(); }
            to->restore();
        }
        void setTransform(const artboard::Transform &t) override { mT = t; to->setTransform(t); }
        void clipRect(double x, double y, double w, double h) override { to->clipRect(x, y, w, h); }
        void clipPath() override { to->clipPath(); }
        void pushLayer(double a) override { mAlpha.push_back(alpha() * a); to->pushLayer(a); }
        void popLayer() override
        {
            if (!mAlpha.empty()) mAlpha.pop_back();
            to->popLayer();
        }
        void setFill(const artboard::Color &c) override { to->setFill(c); }
        void setRadialFill(double cx, double cy, double r, const artboard::Color &i, const artboard::Color &o) override { to->setRadialFill(cx, cy, r, i, o); }
        void setLinearFill(double x0, double y0, double x1, double y1, const artboard::Color &a, const artboard::Color &b) override { to->setLinearFill(x0, y0, x1, y1, a, b); }
        void setStroke(const artboard::Color &c, double w) override { to->setStroke(c, w); }
        void beginPath() override { to->beginPath(); }
        void moveTo(double x, double y) override { to->moveTo(x, y); }
        void lineTo(double x, double y) override { to->lineTo(x, y); }
        void quadTo(double cx, double cy, double x, double y) override { to->quadTo(cx, cy, x, y); }
        void cubicTo(double a, double b, double c, double d, double x, double y) override { to->cubicTo(a, b, c, d, x, y); }
        void closePath() override { to->closePath(); }
        void fillPath() override { to->fillPath(); }
        void strokePath() override { to->strokePath(); }
        void drawText(const std::string &text, double x, double y, double px, const std::string &fam = "", double sp = 0.0) override
        {
            const artboard::Point p = mT.apply(artboard::Point{x, y});
            drawn.push_back(Drawn{text, p.x, p.y, alpha()});
            to->drawText(text, x, y, px, fam, sp);
        }
        double measureText(const std::string &text, double px, const std::string &fam = "", double sp = 0.0) const override { return to->measureText(text, px, fam, sp); }
        int registerImage(const uint8_t *rgba, int w, int h) override { return to->registerImage(rgba, w, h); }
        void updateImage(int id, const uint8_t *rgba, int w, int h) override { to->updateImage(id, rgba, w, h); }
        void drawImage(int id, const artboard::Rect &dst) override { to->drawImage(id, dst); }
        void releaseImage(int id) override { to->releaseImage(id); }

    private:
        double alpha() const { return mAlpha.empty() ? 1.0 : mAlpha.back(); }
        artboard::Transform mT;
        std::vector<artboard::Transform> mStack;
        std::vector<double> mAlpha;
    };

    class Rig
    {
    public:
        static constexpr double kFrameMs = 16.0;
        std::string dir;
        std::unique_ptr<SolarisService> svc;
        std::unique_ptr<arstro::solaris_ui::App> app;
        artboard::CairoTarget target;
        int w, h;
        double now = 1000.0;
        std::vector<std::string> sent;   // every line the app dispatched, in order
        struct Progress { std::string stage; double fraction, live; std::string title, detail; int file, files; };
        std::vector<Progress> progress; // R-RENDER-5: every progress the render told, and what the card showed after it
        std::vector<std::string> copied; // the host's clipboard: every text the app copied (R-UI-11)
        struct VideoAsk { std::string file; double t; int w, h; };
        std::vector<VideoAsk> videoAsks; // R-VIDEO-1: every frame the Video window asked the host for
        std::vector<VideoAsk> thumbAsks; // … and every thumbnail the lane asked for (a decoder of its own, as the host's)
        bool spying = false;             // R-ACCESS-2: frames painted through `spy`, every string they draw kept
        SpyTarget spy;

        /** `name` picks a scratch folder, emptied: no songs, settings or recents from a previous run. */
        /** `audio` = false: a machine with no output device (a refusal to test). */
        Rig(const std::string &name, int w_, int h_, bool audio = true) : dir(scratch(name)), w(w_), h(h_)
        {
            // a fresh folder every run: songs, settings and recents from the last run would change the story
            for (const auto &e : fs::directory_iterator(dir)) fs::remove_all(e.path());
            svc = std::make_unique<SolarisService>(fakeHost(dir, audio));
            arstro::solaris_ui::AppHooks hooks;
            hooks.model = [this]() -> const arstro::solaris::AppModel & { return svc->model(); };
            hooks.deviceSample = [this](const std::string &dv, std::vector<float> &mono, double &rate) { return svc->deviceSample(dv, mono, rate); }; // R-INST-15
            hooks.deviceSpectrum = [this](const std::string &dv, float *db, int points) { return svc->deviceSpectrum(dv, db, points); };
            hooks.filePeaks = [this](const std::string &src, std::shared_ptr<const std::vector<float>> &p, double &ps) { return svc->filePeaks(src, p, ps); }; // R-UI-34             // R-UI-29
            hooks.dispatch = [this](const std::string &line, std::string &err) {
                sent.push_back(line);
                return svc->dispatchText(line, err);
            };
            app = std::make_unique<arstro::solaris_ui::App>(hooks, w, h);
            app->onCopy = [this](const std::string &text) { copied.push_back(text); };
            // R-RENDER-4: the host hears the service's events and tells the App a render was written (as linux_main does)
            svc->subscribe([this](const arstro::solaris::Event &e) {
                if (app && e.kind == arstro::solaris::Event::Kind::RenderFinished) app->renderFinished(e.field("out"), e.field("peak"));
            });
            // R-RENDER-5: as linux_main — the render's progress told to the App and painted at once, from inside it; each
            // paint's state kept for the tests
            svc->onRenderProgress([this](const arstro::solaris::SolarisService::RenderProgress &p) {
                if (!app) return;
                now += 33.0;
                app->renderProgress(p.stage, p.fraction, p.songSec, p.songTotalSec, p.file, p.files, p.fileName, now);
                target.setContext(mCr);
                app->render(target, now);
                progress.push_back({p.stage, p.fraction, app->renderFraction(), app->renderTitle(), app->renderDetail(), p.file, p.files});
            });
            // R-VIDEO-1: the host's decoder, faked — a 16:9 picture fitted to the box: a dusk sky, an amber band whose
            // left edge is the frame's time (a second a tenth of the width), so each frame reads as its own
            auto paint = [](double t, int bw, int bh, arstro::solaris_ui::VideoImage &out) {
                const double k = std::min(bw / 640.0, bh / 360.0);
                out.width = std::max(1, (int)std::lround(640 * k));
                out.height = std::max(1, (int)std::lround(360 * k));
                out.time = std::floor(t * 25.0 + 1e-9) / 25.0;
                out.rgba.assign((size_t)out.width * (size_t)out.height * 4, 255);
                const int edge = (int)(out.width * std::fmod(out.time, 10.0) / 10.0);
                for (int y = 0; y < out.height; ++y)
                    for (int x = 0; x < out.width; ++x)
                    {
                        uint8_t *p = &out.rgba[((size_t)y * (size_t)out.width + (size_t)x) * 4];
                        const double v = (double)y / out.height;
                        const bool band = v > 0.62 && v < 0.70 && x >= edge;
                        p[0] = band ? 233 : (uint8_t)(27 + 31 * v);
                        p[1] = band ? 162 : (uint8_t)(42 - 14 * v);
                        p[2] = band ? 59 : (uint8_t)(73 + 1 * v);
                    }
                return true;
            };
            app->onVideoFrame = [this, paint](const std::string &file, double t, int bw, int bh, arstro::solaris_ui::VideoImage &out) {
                videoAsks.push_back({file, t, bw, bh});
                return paint(t, bw, bh, out);
            };
            app->onVideoThumb = [this, paint](const std::string &file, double t, int bw, int bh, arstro::solaris_ui::VideoImage &out) {
                thumbAsks.push_back({file, t, bw, bh});
                return paint(t, bw, bh, out);
            };
            alloc();
        }
        ~Rig() { release(); }
        Rig(const Rig &) = delete;
        Rig &operator=(const Rig &) = delete;

        /** A command straight to the service (setting up a state), not through the app. */
        void cmd(const std::string &line)
        {
            std::string err;
            if (!svc->dispatchText(line, err)) std::fprintf(stderr, "rig: `%s` refused: %s\n", line.c_str(), err.c_str());
        }
        /** A song's path WITHOUT the extension (`project new` adds it if missing — as the picker does). */
        std::string song(const std::string &name) const { return dir + "/" + name; }

        void resize(int nw, int nh)
        {
            release();
            w = nw; h = nh;
            alloc();
            app->setSize(w, h);
        }
        void frame()
        {
            svc->pump(); // as the window's tick does: live state (the transport, a preview) reaches the model
            cairo_save(mCr);
            cairo_set_operator(mCr, CAIRO_OPERATOR_SOURCE);
            cairo_set_source_rgb(mCr, 0, 0, 0);
            cairo_paint(mCr);
            cairo_restore(mCr);
            target.setContext(mCr);
            if (spying)
            {
                spy.to = &target;
                spy.drawn.clear();
                app->render(spy, now);
            }
            else app->render(target, now);
            cairo_surface_flush(mSurf);
            now += kFrameMs;
        }
        void pump(double ms) { for (double t = 0; t < ms; t += kFrameMs) frame(); }
        void settle() { pump(700.0); }
        void move(double x, double y) { app->pointer(1, x, y, 0, now); }
        void click(double x, double y, int button = 0)
        {
            app->pointer(1, x, y, 0, now);
            app->pointer(0, x, y, button, now);
            app->pointer(2, x, y, button, now + 40.0);
        }
        void click(const artboard::Rect &r, int button = 0) { click(r.x + r.w * 0.5, r.y + r.h * 0.5, button); }
        /** press → several moves → release, a frame between each, as a hand would. */
        void drag(double x0, double y0, double x1, double y1, int steps = 8, bool releaseIt = true, bool shift = false)
        {
            app->pointer(1, x0, y0, 0, now, false, shift);
            app->pointer(0, x0, y0, 0, now, false, shift);
            frame();
            for (int k = 1; k <= steps; ++k)
            {
                app->pointer(1, x0 + (x1 - x0) * k / steps, y0 + (y1 - y0) * k / steps, 0, now, false, shift);
                frame();
            }
            if (releaseIt) { app->pointer(2, x1, y1, 0, now, false, shift); frame(); }
        }
        void key(int code, bool ctrl = false, bool shift = false)
        {
            artboard::KeyEvent e;
            e.type = artboard::KeyEvent::Type::Down;
            e.keyCode = code;
            e.ctrl = ctrl;
            e.shift = shift;
            app->key(e);
        }
        bool write(const std::string &path) { return cairo_surface_write_to_png(mSurf, path.c_str()) == CAIRO_STATUS_SUCCESS; }
        /** R-ACCESS-2: one widget painted again as the last frame laid it out — every string it (and its overlay) draws. */
        std::vector<Drawn> wordsOf(artboard::Segment &s)
        {
            SpyTarget t;
            t.to = &target;
            target.setContext(mCr);
            const artboard::Transform root = artboard::Transform::scaling(app->drawnUiScale(), app->drawnUiScale());
            s.render(t, root);
            s.renderOverlay(t, root);
            return t.drawn;
        }
        uint32_t pixel(int x, int y) const
        {
            const unsigned char *d = cairo_image_surface_get_data(mSurf);
            const uint32_t p = *(const uint32_t *)(d + y * cairo_image_surface_get_stride(mSurf) + x * 4);
            return p & 0xFFFFFF;
        }

    private:
        void alloc()
        {
            mSurf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
            mCr = cairo_create(mSurf);
        }
        void release()
        {
            if (mCr) cairo_destroy(mCr);
            if (mSurf) cairo_surface_destroy(mSurf);
            mCr = nullptr;
            mSurf = nullptr;
        }
        cairo_surface_t *mSurf = nullptr;
        cairo_t *mCr = nullptr;
    };
    /** R-LIVE-4: a player's song: a piano and a pad on one keyboard, a voice through its effect, six macros, four knobs. */
    inline void acousticSong(Rig &r)
    {
        r.cmd("project new \"" + r.song("Evening") + "\" --bpm 90");
        r.cmd("midi add midi1 --from \"Keystation 49\"");
        r.cmd("strip add --kind instrument --instrument grand --name Piano");        // ch_2, dv_1
        r.cmd("port add \"Mic 1\" --dir in --channels 1");                          // prt_2
        r.cmd("strip add --kind audio --name Voice");                                // ch_3
        r.cmd("device add ch_3 --type aether");                                      // dv_2
        r.cmd("set ch_3.input=prt_2");
        r.cmd("strip add --kind instrument --instrument pulsar --name Strings");     // ch_4, dv_3
        r.cmd("set ch_2.midi=midi1");
        r.cmd("set ch_4.midi=midi1 ch_4.mute=true ch_4.gain=-9");
        r.cmd("pin add dv_1.dynamics dv_1.hammer.hardness ch_2.gain dv_1.tune");
        r.cmd("pin add dv_2.harmony.send dv_2.chorus.send dv_2.reverb.send dv_2.delay.send ch_3.gain dv_2.gate.amount");
        r.cmd("macro add Verse --port midi1 --note C1 --do \"set dv_2.harmony.send=0.1 dv_2.chorus.send=0.15 ch_4.mute=true\"");
        r.cmd("macro add Chorus --port midi1 --note D1 --do \"set dv_2.harmony.send=0.7 dv_2.chorus.send=0.5 ch_4.mute=false\"");
        r.cmd("macro add Bridge --port midi1 --note E1 --do \"set dv_2.delay.send=0.45 dv_1.hammer.hardness=0.3\"");
        r.cmd("macro add Ending --port midi1 --note F1 --do \"set dv_2.harmony.send=0.8 ch_4.gain=-5\"");
        r.cmd("macro add Strings --port midi1 --note G1 --do \"set ch_4.mute=false\" --again \"set ch_4.mute=true\"");
        r.cmd("macro add \"Key +1\" --port midi1 --note A1 --do \"midi transpose midi1 +1\" --again \"midi transpose midi1 0\"");
        r.cmd("knob add Harmony --port midi1 --cc 21");
        r.cmd("knob add Space --port midi1 --cc 22");
        r.cmd("knob link kn_2 dv_2.reverb.send --from 0.1 --to 0.8");
        r.cmd("knob add \"Piano tone\" --port midi1 --cc 23");
        r.cmd("knob link kn_3 dv_1.dynamics");
        r.cmd("knob add Strings --port midi1 --cc 24");
        r.cmd("knob link kn_4 ch_4.pan --from -1 --to 1");
        r.cmd("set kn_2.value=0.3 kn_3.value=0.5 kn_4.value=0.5");
    }
}
