/*
 *  synos.browser — the web on this screen (REQUIREMENTS.md).
 *
 *      Engine (Chromium, no window) ──pictures──> PageView
 *             ^                                      │ keys
 *             └──────── App::finger, as it is ───────┘
 */
#include "App.h"
#include "model/Engine.h"
#include "view/PageView.h"
#include "view/Parts.h"
#include <filesystem>
#include <fstream>
#include <spawn.h>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

using namespace arstro;
using namespace arstro::kit;
using namespace arstro::browser;

extern char **environ;

namespace
{
    std::string env(const char *n) { const char *v = std::getenv(n); return v ? v : ""; }

    class Root : public artboard::Segment
    {
    protected:
        void onPaint(artboard::IRenderTarget &t) const override { fillRounded(t, localBounds(), 0.0, surface::appBackground()); }
    };

    class BrowserApp : public app::App
    {
    public:
        static constexpr double kBar = 52.0;

        void create(app::Context &ctx) override
        {
            mCtx = &ctx;
            const std::string home = env("HOME");
            mData = (env("XDG_DATA_HOME").empty() ? home + "/.local/share" : env("XDG_DATA_HOME")) + "/synos/browser";
            mDownloads = home + "/Downloads";
            mTracePath = env("SYNOS_BROWSER_TRACE");
            std::ifstream in((env("XDG_CONFIG_HOME").empty() ? home + "/.config" : env("XDG_CONFIG_HOME")) + "/synos/browser.conf");
            for (std::string l; std::getline(in, l);) 
            {
                if (l.compare(0, 7, "search=") == 0 && isWeb(l.substr(7))) mSearch = l.substr(7);
                if (l.compare(0, 7, "pixels=") == 0) mPixels = std::clamp(std::atof(l.c_str() + 7), 640.0, 3840.0);
            }
            mPlaces = std::make_unique<Places>(mData);

            build();
            wire();
            size_t open = 0;
            const std::vector<std::string> last = mPlaces->tabs(open);
            std::vector<int> ids;
            for (const std::string &u : last) ids.push_back(mEngine.add(u, true).id);
            if (ids.empty()) ids.push_back(mEngine.add("", true).id);
            mEngine.show(ids[std::min(open, ids.size() - 1)]);
            ctx.watchFd(mEngine.fd());
            ctx.wakeEvery(250.0);
        }

        artboard::Segment &root() override { return *mRoot; }

        void tick(app::Context &ctx) override
        {
            bool draw = mEngine.poll();
            if (mEngine.takePicture(mPicture)) { mPage->show(mPicture); draw = true; }
            if (mHelper > 0)
            {
                int how = 0;
                if (waitpid(mHelper, &how, WNOHANG) != 0)
                {
                    mHelper = 0;
                    const bool good = WIFEXITED(how) && WEXITSTATUS(how) == 0;
                    ctx.toast(good ? "The web engine is the newest one" : "The web engine could not be got", good ? "info" : "error");
                    if (good) startEngine();
                    draw = true;
                }
            }
            sync();
            if (draw) ctx.invalidate();
        }

        void layout(app::Context &ctx) override
        {
            const double w = ctx.width, top = ctx.insetTop, now = ctx.nowMs;
            if (!mStartTried || std::fabs(mScale - ctx.scale) > 0.001) { mStartTried = true; mScale = ctx.scale; startEngine(); }
            const auto place = [](artboard::Segment &s, double x, double y, double sw, double sh) { s.x.set(x); s.y.set(y); s.width.set(sw); s.height.set(sh); };
            const Tab *t = mEngine.shown();

            const double up = t && t->full ? 1.0 : 0.0;
            if (up != mUpGoal) { mUpGoal = up; mUp.animateTo(up, motion::move(), artboard::Easing::EaseInOutCubic, now); ctx.invalidate(); }
            mUp.update(now);
            place(*mBar, 0, top - kBar * mUp.value(), w, kBar);
            mBar->opacity.set(1.0 - mUp.value());
            mBar->enabled = up == 0.0;
            double x = 2.0, right = w - 2.0;
            for (BarButton *b : {mBack.get(), mForward.get(), mReload.get()}) { place(*b, x, 2.0, 48.0, 48.0); x += 48.0; }
            for (BarButton *b : {mMore.get(), mCount.get()}) { right -= 48.0; place(*b, right, 2.0, 48.0, 48.0); }
            place(*mAddress, x + 4.0, 2.0, std::max(60.0, right - x - 8.0), 48.0);
            place(*mProgress, 0, kBar - 2.0, w, 2.0);

            const double under = top + kBar * (1.0 - mUp.value()), low = ctx.height - ctx.insetBottom;
            // The keyboard lies over the page while it moves; the page gets its new size when that is over.
            const InputFocus &f = InputFocus::get();
            const double rest = f.keyboardTop < InputFocus::kNone && !mAddress->focused() ? std::min(f.keyboardTop / ctx.scale, low) : low;
            place(*mPage, 0, under, w, std::max(40.0, low - under));
            mPage->pixel = ctx.scale;
            const std::pair<double, double> size{w, std::max(40.0, rest - (top + kBar * (1.0 - up)))};
            if (size != mSize) { mSize = size; mSizeAt = now; }
            if (mSizeAt >= 0)
            {
                if (!mSized || now - mSizeAt > 120.0) { mSized = true; mSizeAt = -1; mEngine.size(size.first, size.second); }
                else ctx.invalidate();
            }
            if (mHoldAt >= 0)
            {
                if (now - mHoldAt > 500.0) { mHoldAt = -1; mDown.clear(); mEngine.hold(mHoldX, mHoldY); }
                ctx.invalidate();
            }
            place(*mNotice, 0, top + kBar, w, ctx.height - top - kBar);
            place(*mPlacesView, 0, top + kBar, w, ctx.height - top - kBar);
            place(*mSheet, 0, top, w, ctx.height - top);
            mPlacesView->low = mSheet->low = ctx.insetBottom + 8.0;
            sync();
            trace();
        }

        bool finger(const Finger &f) override
        {
            using P = Finger::Phase;
            if (f.phase == P::Down && mDown.empty() && !mOnPage)
            {
                const double y = mPage->y.value();
                mOnPage = pageLive() && !(f.y < y) && f.y < y + mPage->height.value();
                if (mOnPage && mAddress->focused()) mAddress->blur();
            }
            if (!mOnPage) return false;
            const double x = f.x, y = f.y - mPage->y.value();
            const auto at = std::find_if(mDown.begin(), mDown.end(), [&](const Engine::Finger &d) { return d.id == f.id; });
            switch (f.phase)
            {
            case P::Down:
                if (at == mDown.end()) mDown.push_back({f.id, x, y});
                mHoldAt = mDown.size() == 1 ? f.timeMs : -1;
                mHoldX = x;
                mHoldY = y;
                mEngine.touch("touchStart", mDown, f.timeMs);
                break;
            case P::Move:
                if (at == mDown.end()) break;
                at->x = x;
                at->y = y;
                if (std::hypot(x - mHoldX, y - mHoldY) > TouchInput::kSlop) mHoldAt = -1;
                mEngine.touch("touchMove", mDown, f.timeMs);
                break;
            case P::Up:
                if (at != mDown.end()) mDown.erase(at);
                else break;  // it was held, and the page has heard
                mEngine.touch(mDown.empty() ? "touchEnd" : "touchMove", mDown, f.timeMs);
                break;
            case P::Cancel:
                mDown.clear();
                mEngine.touch("touchCancel", mDown, f.timeMs);
                break;
            }
            if (mDown.empty()) { mOnPage = false; mHoldAt = -1; }
            return true;
        }

        bool back() override
        {
            Tab *t = mEngine.shown();
            if (mSheet->shown()) { closeSheet(); return true; }
            if (mAddress->focused()) { mAddress->blur(); return true; }
            if (t && t->full) { mEngine.leaveFull(*t); return true; }
            if (t && t->canBack) { mEngine.step(*t, -1); return true; }
            return false;
        }
        void paused() override { mEngine.front(false); mDown.clear(); mOnPage = false; }
        void resumed() override { mEngine.front(true); }

        void shellEvent(const std::string &line) override
        {
            // app.page … page=<address>: somebody opens a page here.
            const size_t at = line.find(" page=");
            if (line.compare(0, 8, "app.page") != 0 || at == std::string::npos) return;
            std::string v;
            if (line[at + 6] == '"') for (size_t i = at + 7; i < line.size() && line[i] != '"'; ++i) v += line[i] == '\\' && i + 1 < line.size() ? line[++i] : line[i];
            else v = line.substr(at + 6, line.find(' ', at + 6) - at - 6);
            const Address a = addressOf(v, mSearch);
            if (!a.url.empty()) openTab(a.url, true);
        }

        void answered(const std::string &name, const std::string &answer) override
        {
            const int n = std::atoi(answer.c_str());
            Tab *t = mEngine.shown();
            if (name == "page") mEngine.answer(answer == "ok", "");
            else if (name == "link" && (n == 1 || n == 2)) openTab(mLink, n == 1);
            else if (name == "more" && n >= 1 && n <= (int)mMenu.size())
            {
                const std::string what = mMenu[(size_t)n - 1];
                if (what == "star" && t) { mPlaces->setFavourite(t->url, t->title, !mPlaces->favourite(t->url)); mCtx->toast(mPlaces->favourite(t->url) ? "Added to the favourites" : "No longer a favourite"); mListed.clear(); }
                else if (what == "desktop" && t) mEngine.setDesktop(*t, !t->desktop);
                else if (what == "renew") renew();
                else if (what == "clear")
                {
                    app::Context::Question q;
                    q.name = "clear";
                    q.title = "Clear everything that was stored?";
                    q.body = "The history, and what sites keep here: you will be signed out of them. Favourites and downloads stay.";
                    q.ok = "Clear";
                    q.danger = true;
                    mCtx->ask(q);
                }
            }
            else if (name == "clear" && answer == "ok")
            {
                mEngine.stop();
                std::error_code e;
                std::filesystem::remove_all(mData + "/profile", e);
                mPlaces->clearSeen();
                mListed.clear();
                startEngine();
                mCtx->toast(e ? "Not everything could be cleared" : "Cleared", e ? "error" : "info");
            }
        }
        void answeredText(const std::string &name, const std::string &text) override { if (name == "page") mEngine.answer(true, text); }

        ~BrowserApp() override { mEngine.stop(); }

    private:
        void build()
        {
            mRoot = std::make_shared<Root>();
            mPage = std::make_shared<PageView>();
            mNotice = std::make_shared<Notice>();
            mPlacesView = std::make_shared<PlacesView>();
            mSheet = std::make_shared<Sheet>();
            mBar = std::make_shared<artboard::Segment>();
            mAddress = std::make_shared<AddressField>();
            mAddress->setKind(text::Kind::Url);
            mAddress->enter = text::Enter::Go;
            mAddress->placeholder = "Search or address";
            mProgress = std::make_shared<Progress>();
            for (std::shared_ptr<BarButton> *b : {&mBack, &mForward, &mReload, &mCount, &mMore}) { *b = std::make_shared<BarButton>(); mBar->addChild(*b); }
            mBack->icon = &icons::kBackArrow;
            mForward->icon = &icons::kWebForward;
            mReload->icon = &icons::kWebReload;
            mMore->icon = &icons::kWebMore;
            mBar->addChild(mAddress);
            mBar->addChild(mProgress);
            for (const std::shared_ptr<artboard::Segment> &s : std::initializer_list<std::shared_ptr<artboard::Segment>>{mPage, mNotice, mPlacesView, mBar, mSheet}) mRoot->addChild(s);
        }

        void wire()
        {
            mBack->onTap = [this] { if (Tab *t = mEngine.shown()) mEngine.step(*t, -1); };
            mForward->onTap = [this] { if (Tab *t = mEngine.shown()) mEngine.step(*t, 1); };
            mReload->onTap = [this] { if (Tab *t = mEngine.shown()) t->loading ? mEngine.halt(*t) : mEngine.reload(*t); };
            mCount->onTap = [this] { mAddress->blur(); mPage->blur(); mSheetIs = "tabs"; mSheetNew = true; mSheet->setShown(true); };
            mMore->onTap = [this] { more(); };
            mAddress->onEnter = [this] { goTo(addressOf(mAddress->text(), mSearch)); };
            mAddress->onFocus = [this](bool on) { mEdited = false; if (on) { const Tab *t = mEngine.shown(); mAddress->setText(t ? t->url : ""); } mListed.clear(); };
            mAddress->onChange = [this](const std::string &) { mEdited = true; };
            mPlacesView->onSearch = [this] { const Address a = addressOf(mAddress->text(), mSearch); mAddress->blur(); goTo(a); };
            mPlacesView->onGo = [this](const std::string &u) { mAddress->blur(); Address a; a.url = u; goTo(a); };
            mSheet->done->onTap = [this] { closeSheet(); };
            mSheet->add->onTap = [this] { closeSheet(); openTab("", true); mAddress->focus(); };
            mNotice->button->onTap = [this] {
                if (mMissing) { renew(); return; }
                if (!mEngine.running()) { startEngine(); return; }
                if (Tab *t = mEngine.shown()) mEngine.reload(*t);
            };
            mPage->onType = [this](const std::string &s) { mEngine.type(s); };
            mPage->onKey = [this](const std::string &k) { mEngine.key(k); };

            mEngine.onWent = [this](Tab &t) { mPlaces->seen(t.url, t.title, (long long)std::time(nullptr)); mListed.clear(); };
            mEngine.onTitle = [this](Tab &t) { mPlaces->named(t.url, t.title); };
            mEngine.onField = [this](const std::string &kind, const std::string &enter) {
                if (!pageLive()) return;
                text::Kind k = text::Kind::Plain;
                text::kindFrom(kind, k);
                mPage->setKind(k);
                mPage->enter = enter == "search" ? text::Enter::Search : enter == "next" ? text::Enter::Next : enter == "go" ? text::Enter::Go : text::Enter::Done;
                mPage->focus();
                mCtx->invalidate();
            };
            mEngine.onNoField = [this] { mPage->blur(); };
            mEngine.onSelect = [this](const std::string &title, const std::vector<Option> &v, int at) {
                mPage->blur();
                mSheetIs = "choice";
                mSheet->title = title.empty() ? "Choose" : title;
                mSheet->adds = false;
                std::vector<Rows::Want> want;
                for (const Option &o : v)
                    want.push_back({std::to_string(o.index), [this, o, at](Row &r) { r.title = o.text; r.off = o.off; r.chosen = o.index == at; r.onTap = [this, o] { mEngine.pick(o.index); mSheet->setShown(false); }; }});
                mSheet->rows->set(want, true);
                mSheet->scroll->resetToTop();
                mSheet->setShown(true);
                mCtx->invalidate();
            };
            mEngine.onLink = [this](const std::string &url, const std::string &text) {
                mLink = url;
                app::Context::Question q;
                q.name = "link";
                q.title = text.empty() ? hostOf(url) : text;
                q.body = shownAs(url);
                q.options = {"Open in a new tab", "Open behind this one"};
                mCtx->ask(q);
            };
            mEngine.onAsks = [this](const std::string &type, const std::string &message, const std::string &value, const std::string &host) {
                app::Context::Question q;
                q.name = "page";
                q.title = type == "beforeunload" ? "Leave this page?" : (host.empty() ? "This page" : host) + " says";
                q.body = type == "beforeunload" ? "What was typed may be lost." : message.substr(0, 600);
                if (type == "beforeunload") { q.ok = "Leave"; q.cancel = "Stay"; }
                if (type == "prompt") { q.asksText = true; q.value = value; }
                mCtx->ask(q);
            };
            mEngine.onDownload = [this](const std::string &name, const std::string &state) {
                mCtx->toast(state == "began" ? "Getting " + name : state == "done" ? name + " is in Downloads" : name + " was not got", state == "failed" ? "error" : "info");
            };
            mEngine.onFileWanted = [this] { mCtx->toast("Sending a file from here is not possible yet", "warning"); };
        }

        void startEngine()
        {
            const std::string program = Engine::find(mData);
            mMissing = program.empty();
            if (mMissing) { mEngine.stop(); return; }
            std::error_code e;
            std::filesystem::create_directories(mDownloads, e);
            // The engine draws without the chip's help, so more pixels are fewer pictures a second (DR-WEB-4).
            mEngine.start(program, mData + "/profile", mDownloads, std::min(mScale, mPixels / std::max(1.0, mCtx->width)));
            mPage->fresh();
        }

        /** Its own little program does it, beside the app; tick() hears when it is over. */
        void renew()
        {
            if (mHelper > 0) return;
            std::string tool = env("SYNOS_BROWSER_GET");
            if (tool.empty())
            {
                char self[4096];
                const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
                // <prefix>/lib/synos/apps/<id>/bin/<program>
                std::filesystem::path p = n > 0 ? std::string(self, (size_t)n) : "";
                for (int i = 0; i < 6; ++i) p = p.parent_path();
                tool = (p / "bin/synos-browser-engine").string();
                if (::access(tool.c_str(), X_OK) != 0) tool = "synos-browser-engine";
            }
            std::string verb = "install";
            char *argv[] = {tool.data(), verb.data(), nullptr};
            pid_t pid = 0;
            if (posix_spawnp(&pid, tool.c_str(), nullptr, nullptr, argv, environ) != 0) { mCtx->toast("synos-browser-engine is not here", "error"); return; }
            mHelper = pid;
            mCtx->toast("Getting the newest web engine. This takes a minute or more");
        }

        void goTo(const Address &a)
        {
            if (a.url.empty()) return;
            mPage->blur();
            if (Tab *t = mEngine.shown()) mEngine.go(*t, a.url, a.guessed);
        }
        void openTab(const std::string &url, bool inFront)
        {
            Tab *now = mEngine.shown();
            if (inFront && now && now->blank()) { if (!url.empty()) goTo({url, false, false}); return; }
            const int id = mEngine.add(url).id;
            if (!inFront) { mCtx->toast("Opened behind this one"); return; }
            mEngine.show(id);
        }
        void closeSheet() { if (mSheetIs == "choice") mEngine.pick(-1); mSheet->setShown(false); }

        void more()
        {
            const Tab *t = mEngine.shown();
            app::Context::Question q;
            q.name = "more";
            q.title = "Browser";
            if (!mEngine.version().empty()) q.body = "Chromium " + mEngine.version();
            mMenu.clear();
            const auto add = [&](const char *id, const std::string &word) { mMenu.push_back(id); q.options.push_back(word); };
            if (t && !t->blank())
            {
                add("star", mPlaces->favourite(t->url) ? "Remove from the favourites" : "Add to the favourites");
                add("desktop", t->desktop ? "Site for a small screen" : "Site for a desktop");
            }
            add("renew", "Renew the web engine");
            add("clear", "Clear history and what sites stored");
            mCtx->ask(q);
        }

        std::string said() const
        {
            const Tab *t = const_cast<Engine &>(mEngine).shown();
            return mMissing ? "missing" : mStartTried && !mEngine.running() ? "ended" : !t || t->blank() ? "" : t->crashed ? "crashed" : t->error;
        }
        bool pageLive() const { const Tab *t = const_cast<Engine &>(mEngine).shown(); return t && !t->blank() && !mSheet->shown() && !mAddress->focused() && said().empty(); }

        /** Everything that is shown follows from what is so. */
        void sync()
        {
            Tab *t = mEngine.shown();
            if (!t) return;
            if (t->id != mShownTab) { mShownTab = t->id; mPage->fresh(); mPage->blur(); mCtx->invalidate(); }
            const std::string why = said();
            mBack->on = t->canBack;
            mForward->on = t->canForward;
            mReload->on = !t->blank();
            mReload->icon = t->loading ? &icons::kClose : &icons::kWebReload;
            mCount->number = mEngine.tabs().size() > 99 ? "99" : std::to_string(mEngine.tabs().size());
            mProgress->loading = t->loading && why.empty();
            if (!mAddress->focused()) mAddress->setText(t->blank() ? "" : shownAs(t->url));

            mPlacesView->setShown(why != "missing" && why != "ended" && (t->blank() || mAddress->focused()));
            if (mPlacesView->shown())
            {
                const std::string words = mAddress->focused() && mEdited ? mAddress->text() : "", key = "=" + words;
                if (key != mListed) { mListed = key; mPlacesView->show(*mPlaces, words, addressOf(words, mSearch)); mCtx->invalidate(); }
            }

            if (!why.empty())
            {
                const std::string host = hostOf(t->url);
                const auto has = [&](const char *s) { return why.find(s) != std::string::npos; };
                mNotice->title = why == "missing" ? "There is no web engine yet" : why == "ended" ? "The web engine has stopped" : why == "crashed" ? "This page has stopped" : "This page cannot be opened";
                mNotice->body = why == "missing" ? (mHelper > 0 ? "It is being got. This takes a minute or more." : "Chromium from Debian, about 110 MB, for this user only.")
                                : why == "ended" || why == "crashed" ? "Nothing else is affected."
                                : has("INTERNET_DISCONNECTED") || has("NETWORK_CHANGED") ? "This device has no connection."
                                : has("NAME_NOT_RESOLVED") ? "There is no " + host + ", or no connection."
                                : has("CERT") || has("SSL") ? host + " cannot prove that it is the real one, so it was not opened."
                                : has("TIMED_OUT") ? host + " did not answer in time."
                                : has("CONNECTION") ? host + " does not answer." : host + " \xC2\xB7 " + why;
                mNotice->button->label = why == "missing" ? (mHelper > 0 ? "" : "Get it") : why == "ended" ? "Start it again" : "Try again";
            }
            mNotice->setShown(!why.empty());
            mPage->enabled = pageLive();
            if (!pageLive() && mPage->focused()) mPage->blur();

            if (mSheet->shown() && mSheetIs == "tabs")
            {
                mSheet->title = "Tabs";
                mSheet->adds = true;
                std::vector<Rows::Want> want;
                for (const auto &one : mEngine.tabs())
                    want.push_back({std::to_string(one->id), [this, x = one.get(), id = one->id](Row &r) {
                        r.title = x->blank() ? "New tab" : x->title.empty() ? hostOf(x->url) : x->title;
                        r.sub = x->blank() ? "" : shownAs(x->url);
                        r.monogram = true;
                        r.chosen = id == mShownTab;
                        r.onTap = [this, id] { mSheet->setShown(false); mEngine.show(id); };
                        r.onClose = [this, id] { mClosing = id; };
                    }});
                mSheet->rows->set(want, mSheetNew);
                if (mSheetNew) { mSheetNew = false; mSheet->scroll->resetToTop(); }
            }
            if (mClosing) { const int id = mClosing; mClosing = 0; mEngine.close(id); mCtx->invalidate(); }

            std::vector<std::string> urls;
            size_t open = 0;
            for (const auto &one : mEngine.tabs()) { if (one->id == mShownTab) open = urls.size(); if (!one->blank()) urls.push_back(one->url); }
            if (urls != mSavedTabs || open != mSavedOpen) { mSavedTabs = urls; mSavedOpen = open; mPlaces->saveTabs(urls, open); }
        }

        /** What is on the screen, for a test. Only when it asks. */
        void trace()
        {
            if (mTracePath.empty()) return;
            const Tab *t = mEngine.shown();
            const InputFocus &f = InputFocus::get();
            std::ostringstream o;
            const auto mid = [&](const char *n, const artboard::Segment &s, double x, double y) { o << "at " << n << " " << (int)(x + s.x.value() + s.width.value() * 0.5) << " " << (int)(y + s.y.value() + s.height.value() * 0.5) << "\n"; };
            o << "engine " << (mMissing ? "missing" : mEngine.running() ? "running " + mEngine.version() : "ended") << "\n";
            for (const auto &x : mEngine.tabs()) o << "tab " << x->id << (x->id == mShownTab ? " open" : "") << (x->asleep ? " asleep" : "") << (x->loading ? " loading" : "") << " url=" << x->url << " title=" << x->title << "\n";
            if (t) o << "can" << (t->canBack ? " back" : "") << (t->canForward ? " forward" : "") << (t->full ? " full" : "") << (t->desktop ? " desktop" : "") << "\n";
            o << "address " << mAddress->text() << "\nfocus " << (f.field == mAddress.get() ? "address" : f.field == mPage.get() ? std::string("page ") + text::kindName(mPage->kind()) + " " + text::enterName(mPage->enter) : "none") << "\n";
            o << "notice " << (mNotice->shown() ? mNotice->title : "") << "\nplaces " << (mPlacesView->shown() ? 1 : 0) << "\nsheet " << (mSheet->shown() ? mSheet->title : "") << "\n";
            char c[16];
            std::snprintf(c, sizeof c, "%06x", mPage->middle());
            o << "picture " << mPage->picture().first << "x" << mPage->picture().second << " middle=" << c << " seen=" << (mPage->amount() >= 1.0 ? 1 : 0) << "\n";
            o << "page " << (int)mPage->y.value() << " " << (int)mSize.first << "x" << (int)mSize.second << "\n";
            for (const auto &b : {std::pair<const char *, const artboard::Segment *>{"back", mBack.get()}, {"forward", mForward.get()}, {"reload", mReload.get()}, {"address", mAddress.get()}, {"tabs", mCount.get()}, {"more", mMore.get()}})
                mid(b.first, *b.second, 0, mBar->y.value());
            mid("button", *mNotice->button, 0, mNotice->y.value());
            if (mSheet->shown())
            {
                mid("done", *mSheet->done, 0, mSheet->y.value());
                mid("add", *mSheet->add, 0, mSheet->y.value());
                for (const auto &r : mSheet->rows->names()) o << "row " << r.first << " " << (int)(mSheet->scroll->x.value() + 60.0) << " " << (int)(mSheet->y.value() + Sheet::kBar + mSheet->rows->rowY(r.first)) << " " << (int)(mSheet->scroll->x.value() + mSheet->scroll->width.value() - 24.0) << " " << r.second << "\n";
            }
            if (mPlacesView->shown()) for (const auto &r : mPlacesView->rows->names()) o << "place " << (int)(mPlacesView->scroll->x.value() + 60.0) << " " << (int)(mPlacesView->y.value() + mPlacesView->rows->rowY(r.first)) << " " << r.first << " " << r.second << "\n";
            const std::string now = o.str();
            std::ostringstream n;
            n << "pictures " << mPage->count() << "\n" << now;
            if (n.str() == mTraced) return;
            mTraced = n.str();
            std::ofstream(mTracePath + ".new") << mTraced;
            std::rename((mTracePath + ".new").c_str(), mTracePath.c_str());
        }

        app::Context *mCtx = nullptr;
        std::string mData, mDownloads, mTracePath, mTraced, mSearch = "https://duckduckgo.com/?q=", mLink, mListed, mSheetIs;
        std::unique_ptr<Places> mPlaces;
        Engine mEngine;
        Picture mPicture;
        std::shared_ptr<Root> mRoot;
        std::shared_ptr<PageView> mPage;
        std::shared_ptr<Notice> mNotice;
        std::shared_ptr<PlacesView> mPlacesView;
        std::shared_ptr<Sheet> mSheet;
        std::shared_ptr<artboard::Segment> mBar;
        std::shared_ptr<AddressField> mAddress;
        std::shared_ptr<Progress> mProgress;
        std::shared_ptr<BarButton> mBack, mForward, mReload, mCount, mMore;
        std::vector<Engine::Finger> mDown;
        std::vector<std::string> mMenu, mSavedTabs;
        size_t mSavedOpen = 0;
        std::pair<double, double> mSize{0, 0};
        artboard::Property mUp{0.0};
        double mUpGoal = 0, mSizeAt = -1, mScale = 0, mHoldAt = -1, mHoldX = 0, mHoldY = 0, mPixels = 1440;
        int mShownTab = 0, mClosing = 0;
        pid_t mHelper = 0;
        bool mStartTried = false, mMissing = false, mOnPage = false, mEdited = false, mSheetNew = false, mSized = false;
    };
}

int main()
{
    BrowserApp app;
    return app::run(app, "synos.browser");
}
