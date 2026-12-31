/*
 *  synos.settings — the settings of the machine (REQUIREMENTS.md).
 *
 *  Settings owns no state. A service or the shell has every value; this app shows it and asks for a
 *  change with one command line of that service.
 *
 *      Links (sockets) ──> World (plain data) ──> makePage() ──> Pending ──> PageView (the kit)
 *                                                     ^                          │ a tap
 *                                                     └── command line <── commandFor(row, value)
 *
 *  This file is the frame around it: the title bar, the rail, which page is open, and where a tapped
 *  row's command goes.
 */
#include "App.h"
#include "Facts.h"
#include "Links.h"
#include "model/Pages.h"
#include "view/PageView.h"
#include <algorithm>
#include <fstream>
#include <sstream>

using namespace arstro;
using namespace arstro::kit;
using namespace arstro::settings;

namespace
{
    /** One page in the rail: 56 dp high, its icon in the accent when it is open. */
    class RailItem : public Pressable
    {
    public:
        RailItem(const PageInfo &p) : info(p) {}
        const PageInfo info;
        bool words = true;
        void setOpen(bool on) { mWanted = on; }
        double openAmount() const { return mOn.value(); }
        void advance(double nowMs) override
        {
            if (mWanted != mApplied) { mApplied = mWanted; mOn.animateTo(mWanted, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            mOn.update(nowMs);
            Pressable::advance(nowMs);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double h = height.value(), on = mOn.value(), g = metric::glyph(), x = words ? 14.0 : (width.value() - g) * 0.5;
            fillRounded(t, localBounds(), 16.0, palette::whiteAlpha(0.06 * std::max(on, pressAmount())));
            if (const icons::IconPath *i = iconNamed(info.icon)) drawIcon(t, *i, {x, (h - g) * 0.5, g, g}, mix(palette::secondaryForeground(), palette::primary(), on));
            if (words) drawLabel(t, info.title, x + g + 12.0, h * 0.5, width.value() - x - g - 20.0, h < 50 ? 14.0 : type::body(), font::sans(), mix(palette::secondaryForeground(), palette::white(), on));
        }

    private:
        artboard::Property mOn{0.0};
        bool mWanted = false, mApplied = false;
    };

    /** The whole window: bar, rail, the pages. It places everything at the beginning of a frame, when text
     *  can be measured. */
    class Root : public artboard::Segment
    {
    public:
        std::shared_ptr<IconButton> back;
        std::shared_ptr<TouchScroll> rail;
        std::shared_ptr<artboard::Segment> railList;
        std::vector<std::shared_ptr<RailItem>> items;
        std::map<std::string, std::shared_ptr<PageView>> pages;
        double insetTop = 0, insetBottom = 0;
        std::function<void(double)> onFrame;          // before anything moves: read the sockets
        std::function<void(const std::string &)> onOpened;
        std::function<void()> onArranged;             // everything is in its place for this frame

        const std::string &open() const { return mWanted; }
        void go(const std::string &page) { mWanted = page; }
        bool compact() const { return height.value() < metric::shortScreen(); }

        /** The accent is eased, so nothing drawn in it changes colour in one frame. */
        void setAccent(const artboard::Color &c, bool animate)
        {
            if (!animate) { mFrom = mTo = c; mMix.set(1.0); palette::setAccent(c); return; }
            mNext = c;
            mAccentAsked = true;
        }

        void advance(double nowMs) override
        {
            if (onFrame) onFrame(nowMs);
            if (mAccentAsked)
            {
                mAccentAsked = false;
                mFrom = kit::mix(mFrom, mTo, mMix.value());
                mTo = mNext;
                mMix.set(0.0);
                mMix.animateTo(1.0, motion::move(), artboard::Easing::EaseInOutSine, nowMs);
            }
            mMix.update(nowMs);
            palette::setAccent(kit::mix(mFrom, mTo, mMix.value()));
            for (const auto &i : items) i->setOpen(mWanted == i->info.id);
            turn(nowMs);
            for (auto &p : pages) p.second->enabled = p.first == mShown && p.first == mWanted;
            mShift.update(nowMs);
            artboard::Segment::advance(nowMs);
        }

        void render(artboard::IRenderTarget &t, const artboard::Transform &parent) const override
        {
            const_cast<Root *>(this)->arrange(t);
            if (onArranged) onArranged();
            artboard::Segment::render(t, parent);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            fillRounded(t, {0, 0, width.value(), height.value()}, 0.0, surface::appBackground());
            drawLabel(t, "Settings", 62.0, insetTop + barH() * 0.5, width.value() - 80.0, type::title(), font::sansSemiBold(), palette::foreground());
            const auto p = pages.find(mShown);
            const double under = p == pages.end() ? 0.0 : std::clamp(p->second->scrolled() / space::pad(), 0.0, 1.0) * p->second->opacity.value();
            fillRounded(t, {railW(), insetTop + barH() - 1.0, width.value() - railW(), 1.0}, 0.0, withAlpha(surface::hairline(), under));
        }

    private:
        double barH() const { return compact() ? 52.0 : metric::topBar(); }
        /** The design's three widths, and icons alone where the page would get less than 480 dp. */
        bool narrow() const { return width.value() < 660.0; }
        double railW() const { return narrow() ? 72.0 : compact() ? 188.0 : width.value() <= 1100.0 ? 224.0 : 272.0; }

        /** The old page fades, then the new one rises into its place while it fades in. */
        void turn(double nowMs)
        {
            if (mShown.empty())
            {
                mShown = mWanted;
                pages[mShown]->opacity.set(1.0);
                if (onOpened) onOpened(mShown);
                return;
            }
            PageView &now = *pages[mShown];
            if (mWanted == mShown)
            {
                // The finger changed its mind while the page was leaving: it comes back from where it is.
                if (mLeaving) { mLeaving = false; now.opacity.animateTo(1.0, 130.0, artboard::Easing::EaseInOutSine, nowMs); }
                return;
            }
            if (!mLeaving) { mLeaving = true; now.opacity.animateTo(0.0, 130.0, artboard::Easing::EaseInOutSine, nowMs); return; }
            if (now.opacity.value() > 0.0) return;
            mLeaving = false;
            mShown = mWanted;
            if (onOpened) onOpened(mShown);
            PageView &next = *pages[mShown];
            next.toTop();
            next.opacity.animateTo(1.0, 130.0, artboard::Easing::EaseInOutSine, nowMs);
            mShift.set(artboard::reducedMotion() ? 0.0 : 14.0);
            mShift.animateTo(0.0, motion::move(), artboard::Easing::EaseOutCubic, nowMs);
        }

        void arrange(artboard::IRenderTarget &t)
        {
            const double w = width.value(), h = height.value(), top = insetTop + barH(), rw = railW(), pad = compact() ? 8.0 : 12.0, ih = compact() ? 48.0 : 56.0;
            back->x.set(8.0);
            back->y.set(insetTop + (barH() - metric::touchTarget()) * 0.5);
            back->width.set(metric::touchTarget());
            back->height.set(metric::touchTarget());
            rail->x.set(0);
            rail->y.set(top);
            rail->width.set(rw);
            rail->height.set(h - top);
            for (size_t i = 0; i < items.size(); ++i)
            {
                items[i]->words = !narrow();
                items[i]->x.set(pad);
                items[i]->y.set(ih * (double)i);
                items[i]->width.set(rw - 2 * pad);
                items[i]->height.set(ih);
            }
            const double total = ih * (double)items.size() + insetBottom + pad;
            railList->width.set(rw);
            railList->height.set(total);
            rail->setContentHeight(total);
            for (auto &p : pages)
            {
                p.second->x.set(rw);
                p.second->y.set(top + (p.first == mShown ? mShift.value() : 0.0));
                p.second->width.set(w - rw);
                p.second->height.set(h - top);
                if (p.first == mShown) p.second->arrange(t, narrow() ? 0.0 : 12.0, compact() || narrow() ? 14.0 : 24.0, insetBottom + space::margin());
            }
        }

        std::string mWanted = "audio", mShown;
        bool mLeaving = false, mAccentAsked = false;
        artboard::Property mShift{0.0}, mMix{1.0};
        artboard::Color mFrom, mTo, mNext;
    };

    class SettingsApp : public app::App
    {
    public:
        SettingsApp() : mLinks(mWorld, mPending) {}

        void create(app::Context &ctx) override
        {
            mCtx = &ctx;
            if (const char *f = std::getenv("SYNOS_SETTINGS_TRACE")) mTracePath = f;
            mWorld.facts = readFacts();
            mRoot = std::make_shared<Root>();
            mRoot->setAccent(ctx.accent, false);
            for (const PageInfo &p : pageList())
            {
                auto v = std::make_shared<PageView>();
                v->opacity.set(0.0);
                v->onAction = [this](const Row &r, const std::string &value) { act(r, value); };
                mRoot->pages[p.id] = v;
                mRoot->addChild(v);
            }
            mRoot->railList = std::make_shared<artboard::Segment>();
            for (const PageInfo &p : pageList())
            {
                auto i = std::make_shared<RailItem>(p);
                const std::string id = p.id;
                i->onTap = [this, id] { mRoot->go(id); };
                mRoot->items.push_back(i);
                mRoot->railList->addChild(i);
            }
            mRoot->rail = std::make_shared<TouchScroll>();
            mRoot->rail->setContent(mRoot->railList);
            mRoot->addChild(mRoot->rail);
            mRoot->back = std::make_shared<IconButton>(icons::kBackArrow);
            mRoot->back->onTap = [this] { mCtx->request("nav back"); };
            mRoot->addChild(mRoot->back);
            mRoot->onFrame = [this](double now) { frame(now); };
            mRoot->onOpened = [this](const std::string &page) {
                if (!mOpenPage.empty()) mPending.forget(mOpenPage);
                mOpenPage = page;
                mFresh = mDirty = true;
                mScanAt = -1e9;
                mSlowAt = -1e9;
                mShownText.clear();
                mCtx->invalidate();
            };
            if (!mTracePath.empty()) mRoot->onArranged = [this] { trace(); };
            // Settings looks at the services without drawing, and draws when the page changed (R-SET-23).
            ctx.wakeEvery(kBeatMs);
            mLinks.onEvent = [this](const std::string &service, const svc::Event &e) {
                // A network that is not on the page has no row to say it in.
                if (service != "net" || e.name != "failed" || mOpenPage != "network") return;
                for (const svc::Record &r : mWorld.net.state.rows("network")) if (r.text("name") == e.text("target")) return;
                for (const svc::Record &r : mWorld.net.state.rows("device")) if (r.text("name") == e.text("target")) return;
                if (!e.text("target").empty()) mCtx->toast(e.text("target") + ": " + e.text("reason"), "warning");
            };
        }

        artboard::Segment &root() override { return *mRoot; }

        void layout(app::Context &ctx) override
        {
            mRoot->insetTop = ctx.insetTop;
            mRoot->insetBottom = ctx.insetBottom;
        }

        void tick(app::Context &ctx) override
        {
            look(ctx.nowMs);
            // A connection that came or went has another descriptor.
            const std::vector<int> now = mLinks.descriptors();
            if (now == mWatched) return;
            for (int fd : mWatched) if (std::find(now.begin(), now.end(), fd) == now.end()) ctx.unwatchFd(fd);
            for (int fd : now) ctx.watchFd(fd);
            mWatched = now;
        }

        void answeredText(const std::string &name, const std::string &text) override
        {
            const Page p = makePage(mAskedOn, mWorld);
            const Row *r = p.find(name);
            if (!r) return;
            send(mAskedOn, *r, text);
            mCtx->invalidate();
        }

        void answered(const std::string &name, const std::string &answer) override
        {
            const std::string more = " more";
            if (answer != "ok" || name.size() <= more.size() || name.compare(name.size() - more.size(), more.size(), more) != 0) return;
            const Page p = makePage(mAskedOn, mWorld);
            const Row *r = p.find(name.substr(0, name.size() - more.size()));
            if (!r || r->moreLine.empty()) return;
            Row second = *r;
            second.typed = second.secret = false;
            second.line = r->moreLine;
            send(mAskedOn, second, "");
            mCtx->invalidate();
        }
        void paused() override { mAway = true; look(mNow); }
        void resumed() override { mAway = false; mScanAt = -1e9; }

        void shellEvent(const std::string &line) override
        {
            svc::Record e;
            if (!svc::parseRecord(line, e)) return;
            if (e.name == "setting.changed")
            {
                mWorld.shell[e.text("key")] = e.text("value");
                if (e.text("key") == "accent") mRoot->setAccent(parseColor(e.text("value"), mCtx->accent), mPlaced);
            }
            else if (e.name == "live.changed") mWorld.live = e.flag("on");
            else if (e.name == "agent.changed") mWorld.agents = (int)e.number("count");
            else if (e.name == "app.page")
            {
                const std::string page = pageNamed(e.text("page"));
                if (page.empty()) mCtx->toast("Settings has no page '" + e.text("page") + "'", "warning");
                else mRoot->go(page);
            }
            else if (e.name == "error") mPending.event("shell", e);
            else return;
            mDirty = true;
        }

    private:
        static constexpr double kBeatMs = 100.0;

        void act(const Row &r, const std::string &value)
        {
            app::Context::Question q;
            if (r.kind == Row::Kind::Button && value == RowView::kMore)
            {
                q.name = r.id + " more";
                q.title = r.moreTitle;
                q.body = r.moreBody;
                q.ok = r.moreOk;
                q.danger = true;
                mAskedOn = mOpenPage;
                mCtx->ask(q);
                return;
            }
            if (!r.typed) { send(mOpenPage, r, value); return; }
            if (!r.enabled) return;
            q.name = r.id;
            q.title = r.title;
            q.ok = r.secret ? "Connect" : "Save";
            if (r.secret) q.kind = text::Kind::Password;
            q.asksText = true;
            q.value = r.text;
            q.placeholder = r.hint;
            mAskedOn = mOpenPage;
            mCtx->ask(q);
        }

        void send(const std::string &page, const Row &r, const std::string &value)
        {
            std::string line = commandFor(r, value);
            if (line.empty()) return;
            if (r.id == "hidden.password")
            {
                if (value.empty()) line = line.substr(0, line.rfind(" password="));
                mWorld.hiddenNetwork.clear();
            }
            mDirty = true;
            if (r.to == "app") { own(line, value); return; }
            const bool answers = r.to != "shell" || r.kind != Row::Kind::Button || r.typed;  // the shell says nothing to `lock`
            const unsigned ticket = answers ? mPending.ask(page, r, value, line, mNow) : 0;
            if (r.to == "shell") mCtx->request(line);
            else mLinks.send(r.to, line, ticket, mNow);
        }

        /** What Settings does itself. */
        void own(const std::string &line, const std::string &value)
        {
            if (line == "xruns mark") mWorld.xrunMark = (long)mWorld.audio.state.number("xruns");
            else if (line.compare(0, 9, "link from") == 0) mWorld.linkFrom = value;
            else if (line.compare(0, 7, "link to") == 0) mWorld.linkTo = value;
            else if (line.compare(0, 11, "midi device") == 0)
            {
                svc::Record r;
                if (svc::parseRecord("x name=" + line.substr(12), r)) mWorld.midiPort = r.text("name");
            }
            else if (line.compare(0, 11, "hidden name") == 0)
            {
                mWorld.hiddenNetwork = value;
                const Page p = makePage("network", mWorld);
                if (const Row *r = p.find("hidden.password")) act(*r, "");  // the next question at once
            }
        }

        /** What a page needs while it is on the screen, and nobody needs after it: the MIDI watch and the
         *  search for networks. Live mode holds the search back, as synos-guard says it does (R-SET-26). */
        void attend(double now)
        {
            const std::string want = mAway || mOpenPage != "devices" ? "" : watchedPort(mWorld);
            if (!mWorld.control.running) mWatching.clear();
            else if (want != mWatching)
            {
                mLinks.send("control", want.empty() ? "monitor off" : "monitor on " + svc::quoteValue(want), 0, now);
                mWatching = want;
            }
            const svc::State &n = mWorld.net.state;
            const bool here = !mAway && mOpenPage == "network" && mWorld.net.running;
            if (here && !mWorld.live && !mWorld.guard.state.flag("background_held") && n.flag("wifi") && !n.flag("wifi_scanning") && now - mScanAt > 20000.0)
            {
                mScanAt = now;
                mLinks.send("net", "wifi scan", 0, now);
            }
            if (!here && mWorld.net.running && n.flag("bluetooth_scanning") && !mScanStopped)
            {
                mScanStopped = true;
                mLinks.send("net", "bluetooth scan off", 0, now);
            }
            if (here) mScanStopped = false;
        }

        /** Reads the services, and builds the page again when something came. A frame is asked for only
         *  when the page then says something else. */
        void look(double now)
        {
            mNow = now;
            const char *services = "";
            for (const PageInfo &p : pageList())
                if (mOpenPage == p.id) services = p.services;
            if (mLinks.poll(services, now)) mDirty = true;
            attend(now);
            if (now - mSlowAt > 2000.0)
            {
                mSlowAt = now;
                mWorld.facts = readFacts();
                mWorld.agentLog = agentLogLines(fileTail(agentLogPath(), 8192), 8);
                mDirty = true;
            }
            if (mOpenPage.empty() || (!mDirty && !mPending.waiting())) return;
            mDirty = false;
            Page p = makePage(mOpenPage, mWorld);
            mPending.apply(p, now);
            const std::string text = textOf(p);
            if (text != mShownText) { mShownText = text; mNext = std::move(p); mNews = true; }
            if (mNews || mPending.waiting()) mCtx->invalidate();
        }

        void frame(double now)
        {
            look(now);
            // What moves by itself is drawn to its end: a flung list, a held button.
            const double at = mRoot->rail->offset() + (mOpenPage.empty() ? 0.0 : mRoot->pages[mOpenPage]->scrolled());
            if (at != mScrolled || (!mOpenPage.empty() && mRoot->pages[mOpenPage]->held())) mCtx->invalidate();
            mScrolled = at;
            const std::string size = std::to_string(mRoot->width.value()) + "x" + std::to_string(mRoot->height.value());
            if (mOpenPage.empty() || (!mNews && size == mSize)) return;
            mRoot->pages[mOpenPage]->show(mNext, !mFresh && mPlaced, mRoot->compact());
            mPlaced = mPlaced || mWorld.shell.size() > 1;
            mNews = mFresh = false;
            mSize = size;
        }

        /** What is on the screen, for a test or an agent that cannot see it (R-SET-21): written when it
         *  changed, whole or not at all. */
        void trace()
        {
            std::ostringstream out;
            out << "page " << mOpenPage << "\n";
            mRoot->pages[mOpenPage]->trace(out);
            if (out.str() == mTraced) return;
            mTraced = out.str();
            std::ofstream(mTracePath + ".new") << mTraced;
            std::rename((mTracePath + ".new").c_str(), mTracePath.c_str());
        }

        app::Context *mCtx = nullptr;
        World mWorld;
        Pending mPending;
        Links mLinks;
        std::shared_ptr<Root> mRoot;
        std::string mOpenPage, mAskedOn, mTracePath, mTraced, mSize, mShownText;
        Page mNext;                 // what the open page is to show
        std::vector<int> mWatched;
        double mNow = 0, mSlowAt = -1e9, mScrolled = 0, mScanAt = -1e9;
        std::string mWatching;      // the port synos-control watches for us
        bool mAway = false, mScanStopped = true;
        bool mDirty = true, mFresh = true, mNews = false, mPlaced = false;
    };
}

int main()
{
    SettingsApp app;
    return app::run(app, "synos.settings");
}
