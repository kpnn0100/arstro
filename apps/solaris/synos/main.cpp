/*
 *  solaris-synos — Solaris as an app of synos, the touch stack (R-SYNOS). A host like linux_main.cpp and web_main.cpp:
 *  the same App, the same service on the same machine host; what differs is where the frames go and what a hand is.
 *
 *      the frames   App draws with its own scale into synos' buffer, below the status bar and above the home bar
 *      the hand     Hands.h turns fingers into the pointer and the wheel
 *      typing       KeyField.h is a synos text field nobody sees: the keyboard rises while App::typing() says so
 *      files        FilePicker.h
 *
 *  It is started by the shell, never by hand. For tests: SOLARIS_SYNOS_CONTROL=<socket> opens `solaris --control`'s
 *  channel, SOLARIS_SYNOS_TRACE=<file> says what is on the screen and where.
 */
#include "../../synos/sdk/App.h"
#include "FilePicker.h"
#include "Hands.h"
#include "KeyField.h"
#include "../app/App.h"
#include "ServiceHost.h"
#include "SolarisService.h"
#include "VideoFiles.h"
#ifdef SOLARIS_HAVE_AGENT
#include "AgentRunner.h"
#endif
#include "ControlServer.h"
#include "adapter/native/CairoTarget.h"
#include <cairo.h>
#include <clocale>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>

using namespace arstro;
using solaris_synos::FilePicker;
using solaris_synos::Hands;
using solaris_synos::KeyField;
using SolarisApp = solaris_ui::App;

namespace
{
    std::string env(const char *n) { const char *v = std::getenv(n); return v ? v : ""; }

    /** The song, drawn by its own App at `density` pixels to one of its units. */
    class Canvas : public artboard::Segment
    {
    public:
        SolarisApp *app = nullptr;
        double density = 1.0, clipTop = 0.0, clipH = 0.0; // the band it may draw in, its units
        double nowMs = 0.0, tookMs = 0.0;
        void render(artboard::IRenderTarget &t, const artboard::Transform &) const override
        {
            auto *cairo = dynamic_cast<artboard::CairoTarget *>(&t);
            if (!cairo || !app) return;
            const auto t0 = std::chrono::steady_clock::now();
            // App sets whole matrices, so the scale has to be the surface's own — as a HiDPI window's is.
            cairo_t *outer = cairo->context();
            cairo_surface_t *s = cairo_get_target(outer);
            cairo_surface_flush(s);
            cairo_surface_set_device_scale(s, density, density);
            cairo_t *cr = cairo_create(s);
            const artboard::Color bg = solaris_ui::palette::background();
            cairo_set_source_rgb(cr, bg.r, bg.g, bg.b);
            cairo_paint(cr);
            cairo_rectangle(cr, 0.0, clipTop, 1e5, clipH);
            cairo_clip(cr);
            cairo->setContext(cr);
            app->render(*cairo, nowMs);
            cairo->setContext(outer);
            cairo_destroy(cr);
            cairo_surface_set_device_scale(s, 1.0, 1.0);
            const_cast<Canvas *>(this)->tookMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        }
    };

    class SolarisSynos : public app::App
    {
    public:
        void create(app::Context &ctx) override
        {
            mCtx = &ctx;
            mTracePath = env("SOLARIS_SYNOS_TRACE");
            solaris_ui::AppHooks hooks;
            hooks.model = [this]() -> const solaris::AppModel & { return mSvc.model(); };
            hooks.dispatch = [this](const std::string &line, std::string &err) { return mSvc.dispatchText(line, err); };
            hooks.deviceSample = [this](const std::string &d, std::vector<float> &mono, double &rate) { return mSvc.deviceSample(d, mono, rate); };
            hooks.deviceSpectrum = [this](const std::string &d, float *db, int points) { return mSvc.deviceSpectrum(d, db, points); };
            hooks.filePeaks = [this](const std::string &src, std::shared_ptr<const std::vector<float>> &p, double &ps) { return mSvc.filePeaks(src, p, ps); };
            mApp = std::make_unique<SolarisApp>(hooks, ctx.width, ctx.height);
            mApp->setOsLanguage(env("LANGUAGE").empty() ? env("LANG") : env("LANGUAGE"));
            mSvc.subscribe([this](const solaris::Event &e) {
                if (e.kind == solaris::Event::Kind::RenderFinished) mApp->renderFinished(e.field("out"), e.field("peak"));
            });
            wire();

            mRoot = std::make_shared<artboard::Segment>();
            mCanvas = std::make_shared<Canvas>();
            mCanvas->app = mApp.get();
            mKeys = std::make_shared<KeyField>();
            mKeys->onKey = [this](const artboard::KeyEvent &e) { mApp->key(e); mCtx->invalidate(); };
            mPicker = std::make_shared<FilePicker>();
            mPicker->onReplace = [this](const std::string &file, std::function<void()> yes) {
                app::Context::Question q;
                q.name = "replace";
                q.title = "Replace " + file + "?";
                q.body = "There is a file of this name. What is in it will be lost.";
                q.ok = "Replace";
                q.danger = true;
                mReplace = std::move(yes);
                mCtx->ask(q);
            };
            for (const std::shared_ptr<artboard::Segment> &s : std::initializer_list<std::shared_ptr<artboard::Segment>>{mCanvas, mKeys, mPicker}) mRoot->addChild(s);

            mHands.pointer = [this](int kind, double x, double y, int button, double ms) { mApp->pointer(kind, units(x), units(y), button, ms); };
            mHands.wheel = [this](double x, double y, double dp, bool ctrl, bool sideways) {
                // App counts notches of 40 of its own units; a zoom is one step whatever its size
                mApp->wheel(units(x), units(y), ctrl ? (dp > 0 ? 1.0 : -1.0) : units(dp) / mApp->drawnUiScale() / 40.0, ctrl, sideways);
            };
            mHands.scrolls = [this](double x, double y) { return mApp->fingerScrolls(units(x), units(y)); };
            mHands.direct = [this] { return mApp->liveOn() && mApp->screen() == "project"; };

            if (const std::string at = env("SOLARIS_SYNOS_CONTROL"); !at.empty()) openControl(at);
#ifdef SOLARIS_HAVE_AGENT
            solaris_host::installAgent(mSvc, [this] { // R-AGENT-3: the agent's tools reach THIS song
                const std::string rt = env("XDG_RUNTIME_DIR");
                if (!mControl) openControl((rt.empty() ? "/tmp" : rt) + "/solaris-" + std::to_string((long)getpid()) + ".sock");
                return mControl && mControl->isOpen() ? mControl->path() : std::string();
            });
#endif
            ctx.wakeEvery(8.0);
        }

        artboard::Segment &root() override { return *mRoot; }

        void tick(app::Context &ctx) override
        {
            mSvc.pump();
            if (mControl && mControl->poll(ctx.nowMs / 1000.0) > 0) ctx.invalidate();
            if (mHands.advance(ctx.nowMs)) ctx.invalidate();
            if (mApp->needsRedraw(ctx.nowMs)) ctx.invalidate();
            // The keyboard comes when something begins to be typed, and goes when it has ended.
            const bool typing = mApp->typing();
            if (typing != mTyping)
            {
                mTyping = typing;
                typing ? mKeys->focus() : mKeys->blur();
                ctx.invalidate();
            }
            if (mPicker) mPicker->settle();
        }

        bool finger(const Finger &f) override
        {
            if (mPicker->isOpen()) return false;
            mHands.finger((int)f.phase, f.id, f.x, f.y, f.timeMs);
            // The keyboard was sent away and the field is touched again.
            if (f.phase == Finger::Phase::Up && mApp->typing() && !mKeys->focused()) mKeys->focus();
            return true;
        }

        void layout(app::Context &ctx) override
        {
            solaris_ui::installSolarisAccent(); // the SDK gives every app the shell's; a song's window has its own
            const double top = ctx.insetTop, room = std::max(64.0, ctx.height - ctx.insetTop - ctx.insetBottom);
            // Never fewer units than the smallest window has (R-LIVE-7); the App draws its full window smaller by itself.
            const double k = std::min({1.0, ctx.width / SolarisApp::minWidth(), room / SolarisApp::minHeight()});
            mPerDp = 1.0 / k;
            mCanvas->density = ctx.scale * k;
            mCanvas->clipTop = units(top);
            mCanvas->clipH = units(room);
            mCanvas->nowMs = ctx.nowMs;
            // Up, as far as the field being typed in needs to stand clear of the keyboard.
            double lift = 0.0;
            if (ctx.keyboard > 0.0 && mTyping)
            {
                const artboard::Rect r = mApp->typingRect();
                const double below = (r.y + r.h) / mPerDp + mLift + 12.0;
                mWant = std::max(0.0, below - (ctx.height - ctx.keyboard));
            }
            else if (ctx.keyboard <= 0.0) mWant = 0.0;
            lift = std::min(mWant, ctx.keyboard); // it goes down with the keyboard, on its curve
            mLift = lift;
            mApp->setOrigin(0.0, units(top - lift));
            if (const std::pair<double, double> size{units(ctx.width), units(room)}; size != mSize) { mSize = size; mApp->setSize(size.first, size.second); }
            mKeys->x.set(0.0);
            mKeys->y.set(top);
            mKeys->width.set(ctx.width);
            mPicker->place(ctx);
            if (!mTracePath.empty()) trace(ctx);
        }

        bool back() override
        {
            if (mPicker->isOpen()) { mPicker->close(); return true; }
            if (mApp->menu().isOpen()) { mApp->menu().close(); return true; } // it has no key of its own: a mouse clicks beside it
            artboard::KeyEvent e;
            e.type = artboard::KeyEvent::Type::Down;
            e.keyCode = 27;
            return mApp->key(e);
        }
        void paused() override
        {
            mHands.cancel(mCtx->nowMs);
            mTyping = false; // the SDK has let the field go; it is asked for again when the app is back
            mSvc.autosaveNow(); // R-SYNOS-5: from here the app may be swiped away without a word
        }
        void answered(const std::string &name, const std::string &answer) override
        {
            const auto yes = std::move(mReplace);
            mReplace = nullptr;
            if (name == "replace" && answer == "ok" && yes) yes();
        }
        void ended() { if (!mQuit) mSvc.autosaveNow(); }

    private:
        double units(double dp) const { return dp * mPerDp; }

        void openControl(const std::string &path)
        {
            auto server = std::make_unique<solaris_host::ControlServer>(mSvc);
            std::string err;
            if (server->open(path, err)) mControl = std::move(server);
            else std::fprintf(stderr, "solaris: the control socket: %s\n", err.c_str());
        }

        /** Where songs are kept: beside the last one opened, else ~/Music/Solaris, made when it is first needed. */
        std::string songs() const
        {
            namespace fs = std::filesystem;
            std::error_code ec;
            const fs::path dir = fs::path(env("HOME")) / "Music" / "Solaris";
            fs::create_directories(dir, ec);
            return dir.string();
        }
        static std::string within(const std::string &dir, const std::string &name) { return name.find('/') == std::string::npos ? dir + "/" + name : name; }

        void wire()
        {
            using M = FilePicker::Mode;
            const auto song = [](const std::string &p) { return p.size() > 4 && p.compare(p.size() - 4, 4, ".slp") == 0 ? p : p + ".slp"; };
            mApp->onPickSongToOpen = [this] { mPicker->open(M::Open, "Open song", songs(), ".slp", [this](const std::string &p) { mApp->openSongPicked(p); }); };
            mApp->onPickSongToCreate = [this, song] {
                // A name nobody has yet, so that "Save" is all a finger has to press.
                std::string name = "Untitled.slp";
                std::error_code ec;
                for (int i = 2; std::filesystem::exists(songs() + "/" + name, ec) && i < 1000; ++i) name = "Untitled " + std::to_string(i) + ".slp";
                mPicker->open(M::Save, "New song", songs() + "/" + name, ".slp", [this, song](const std::string &p) { mApp->newSongPicked(song(p)); });
            };
            mApp->onPickSave = [this](const std::string &title, const std::string &suggested, SaveDone done) {
                mPicker->open(M::Save, title, within(songs(), suggested), std::filesystem::path(suggested).extension().string(), std::move(done));
            };
            mApp->onPickFile = [this](const std::string &title, SaveDone done) { mPicker->open(M::Open, title, env("HOME"), "", std::move(done)); };
            mApp->onPickDirectory = [this](const std::string &title, SaveDone done) { mPicker->open(M::Folder, title, env("HOME"), "", std::move(done)); };
            mApp->onPickFolder = [this](SaveDone done) { mPicker->open(M::Folder, "Add a sample folder", env("HOME"), "", std::move(done)); };
            // synos has no clipboard yet: what is copied here is pasted here (R-UI-41)
            artboard::Clipboard::install([this] { return mCopied; }, [this](const std::string &s) { mCopied = s; });
            mApp->onCopy = [this](const std::string &s) { mCopied = s; };
            mApp->onQuit = [this] { mQuit = true; mCtx->finish(); };
            const auto from = [](solaris_host::VideoReader &reader, std::string &opened, const std::string &file, double t, int w, int h, solaris_ui::VideoImage &out) {
                std::string err;
                if (file != opened)
                {
                    opened.clear();
                    if (!reader.open(file, err)) return false;
                    opened = file;
                }
                solaris_host::VideoFrame f;
                if (!reader.frame(t, w, h, f, err)) return false;
                out.width = f.width;
                out.height = f.height;
                out.time = f.time;
                out.rgba = std::move(f.rgba);
                return true;
            };
            mApp->onVideoFrame = [this, from](const std::string &file, double t, int w, int h, solaris_ui::VideoImage &out) { return from(mVideo, mVideoFile, file, t, w, h, out); };
            mApp->onVideoThumb = [this, from](const std::string &file, double t, int w, int h, solaris_ui::VideoImage &out) { return from(mThumbs, mThumbFile, file, t, w, h, out); };
        }

        void trace(const app::Context &ctx)
        {
            std::ostringstream o;
            o << "screen " << mApp->screen() << (mApp->liveOn() ? " live" : "") << "\ntitle " << mApp->windowTitle() << "\ntyping " << mApp->typing()
              << "\nkeyboard " << (int)ctx.keyboard << "\nlift " << (int)mLift << "\nfield " << (int)((mApp->typingRect().y + mApp->typingRect().h) / mPerDp)
              << "\nscale " << mCanvas->density * mApp->drawnUiScale() << "\nzoom " << mApp->project().timeline().zoomStep() << "\npicker " << (mPicker->isOpen() ? mPicker->folder() : "") << "\n";
            if (mPicker->isOpen()) for (const std::string &n : mPicker->names()) o << "file " << n << "\n";
            const double s = mApp->drawnUiScale() / mPerDp;
            for (const auto &n : mApp->accessibles())
                o << "at " << (int)((n.bounds.x + n.bounds.w * 0.5) * s) << " " << (int)((n.bounds.y + n.bounds.h * 0.5) * s + ctx.insetTop - mLift) << " " << n.key << " | " << n.name << "\n";
            if (o.str() == mTraced) return;
            mTraced = o.str();
            std::ofstream(mTracePath + ".new") << mTraced << "took " << mCanvas->tookMs << "\n";
            std::rename((mTracePath + ".new").c_str(), mTracePath.c_str());
        }

        /** R-SYNOS-7: a machine that is played on — a USB interface that is plugged in is used, directly. */
        static solaris::SolarisService::Host host()
        {
            auto h = solaris_host::desktopServiceHost();
            h.preferInterface = true;
            return h;
        }
        using SaveDone = std::function<void(const std::string &)>;
        app::Context *mCtx = nullptr;
        solaris::SolarisService mSvc{host()};
        std::unique_ptr<SolarisApp> mApp;
        std::shared_ptr<artboard::Segment> mRoot;
        std::shared_ptr<Canvas> mCanvas;
        std::shared_ptr<KeyField> mKeys;
        std::shared_ptr<FilePicker> mPicker;
        Hands mHands;
        solaris_host::VideoReader mVideo, mThumbs;
        std::string mVideoFile, mThumbFile, mCopied, mTracePath, mTraced;
        std::function<void()> mReplace;
        std::pair<double, double> mSize{0.0, 0.0};
        double mPerDp = 1.0, mLift = 0.0, mWant = 0.0;
        bool mTyping = false, mQuit = false;
        std::unique_ptr<solaris_host::ControlServer> mControl; // last, so it goes first
    };
}

int main()
{
    // The bundle carries the factory presets and templates; a path from the build would not be there on another machine.
    std::error_code ec;
    const std::string share = std::filesystem::read_symlink("/proc/self/exe", ec).parent_path().parent_path().string() + "/share";
    if (!ec) { setenv("SOLARIS_FACTORY_PRESETS", (share + "/presets").c_str(), 0); setenv("SOLARIS_FACTORY_TEMPLATES", (share + "/templates").c_str(), 0); }
    // R-SYNOS-6: a session started at boot has not read the user's shell profile, so the folder where agents install
    // themselves is missing from its PATH. Last: it adds programs and replaces none.
    if (const std::string home = env("HOME"), path = env("PATH"); !home.empty() && (":" + path + ":").find(":" + home + "/.local/bin:") == std::string::npos)
        setenv("PATH", ((path.empty() ? "/usr/local/bin:/usr/bin:/bin" : path) + ":" + home + "/.local/bin").c_str(), 1);
    SolarisSynos app;
    const int code = app::run(app, "arstro.solaris");
    app.ended();
    return code;
}
