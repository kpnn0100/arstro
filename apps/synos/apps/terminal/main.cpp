/*
 *  synos.terminal — the shells of Arstro Remote on this screen (REQUIREMENTS.md).
 *
 *      Remote (sockets) ──> Screen (cells) ──> TerminalView
 *             ^                                     │ keys, a finger
 *             └──────────── bytes ──────────────────┘
 */
#include "App.h"
#include "model/Remote.h"
#include "view/Bars.h"
#include "view/TerminalView.h"
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace arstro;
using namespace arstro::kit;
using namespace arstro::terminal;

namespace
{
    std::string env(const char *n) { const char *v = std::getenv(n); return v ? v : ""; }

    /** What is said instead of a screen: a line, a second one, and one button. */
    class Notice : public artboard::Segment
    {
    public:
        std::string title, body;
        std::shared_ptr<PushButton> button = std::make_shared<PushButton>();
        bool shown = false, offers = false;
        Notice() { addChild(button); button->look = PushButton::Look::Primary; button->label = "New terminal"; opacity.set(0.0); }
        void advance(double nowMs) override
        {
            if (shown != mWas) { mWas = shown; opacity.animateTo(shown ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            button->visible = offers;
            button->enabled = offers && shown;
            button->width.set(160.0);
            button->height.set(48.0);
            button->x.set((width.value() - 160.0) * 0.5);
            button->y.set(height.value() * 0.5 + 40.0);
            artboard::Segment::advance(nowMs);
        }
    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), cy = height.value() * 0.5 - 34.0;
            drawLabel(t, title, 24.0, cy, w - 48.0, type::title(), font::sansSemiBold(), palette::foreground(), Align::Center);
            double y = cy + 30.0;
            for (const std::string &l : wrapText(t, body, std::min(w - 48.0, 460.0), type::body(), font::sans(), 3)) { drawLabel(t, l, 24.0, y, w - 48.0, type::body(), font::sans(), palette::secondaryForeground(), Align::Center); y += 21.0; }
        }
    private:
        bool mWas = false;
    };

    class Root : public artboard::Segment
    {
    protected:
        void onPaint(artboard::IRenderTarget &t) const override { fillRounded(t, localBounds(), 0.0, surface::appBackground()); }
    };

    class TerminalApp : public app::App
    {
    public:
        void create(app::Context &ctx) override
        {
            mCtx = &ctx;
            mDirectory = env("SYNOS_TERMINAL_DIR").empty() ? env("XDG_RUNTIME_DIR") : env("SYNOS_TERMINAL_DIR");
            mTracePath = env("SYNOS_TERMINAL_TRACE");
            const std::string config = env("XDG_CONFIG_HOME").empty() ? env("HOME") + "/.config" : env("XDG_CONFIG_HOME");
            mConfig = config + "/synos/terminal.conf";
            std::ifstream in(mConfig);
            for (std::string l; std::getline(in, l);) if (l.compare(0, 5, "size=") == 0) mSize = std::clamp(std::atof(l.c_str() + 5), 9.0, 20.0);

            mRoot = std::make_shared<Root>();
            mView = std::make_shared<TerminalView>();
            mView->onBytes = [this](const std::string &b) { if (Shell *s = shell()) { claim(); mOpen.first->write(s->id, b); mOpen.first->poll(mCtx->nowMs); } };
            mView->onTouched = [this] { claim(); };
            mView->onHeldUsed = [this] { mKeys->ctrl = mKeys->alt = false; };
            mNotice = std::make_shared<Notice>();
            mNotice->button->onTap = [this] { newShell(); };
            mKeys = std::make_shared<KeyRow>();
            mKeys->onKey = [this](const std::string &k) { k.size() == 1 ? mView->type(k) : mView->key(k); };
            mKeys->onHold = [this](bool c, bool a) { mView->held.ctrl = c; mView->held.alt = a; if (!mView->focused()) mView->focus(); };
            mPlus = std::make_shared<IconButton>(icons::kAdd);
            mPlus->onTap = [this] { newShell(); };
            mLetters = std::make_shared<WordButton>();
            mLetters->word = "Aa";
            mLetters->onTap = [this] { nextSize(); };
            mStrip = std::make_shared<artboard::Segment>();
            for (const std::shared_ptr<artboard::Segment> &s : std::initializer_list<std::shared_ptr<artboard::Segment>>{mView, mNotice, mKeys, mStrip, mPlus, mLetters}) mRoot->addChild(s);
            ctx.wakeEvery(100.0);
            look(ctx.nowMs);
        }

        artboard::Segment &root() override { return *mRoot; }

        void tick(app::Context &ctx) override { look(ctx.nowMs); }

        void layout(app::Context &ctx) override
        {
            const double w = ctx.width, top = ctx.insetTop, bar = 48.0, bottom = std::max(ctx.keyboard, ctx.insetBottom), low = ctx.height - bottom;
            const auto place = [](artboard::Segment &s, double x, double y, double sw, double sh) { s.x.set(x); s.y.set(y); s.width.set(sw); s.height.set(sh); };
            place(*mPlus, w - 100.0, top, 48.0, bar);
            place(*mLetters, w - 52.0, top, 48.0, bar);
            place(*mStrip, 0, top, w - 104.0, bar);
            layTabs(ctx.nowMs);
            place(*mKeys, 0, low - KeyRow::kH, w, KeyRow::kH);
            place(*mView, 0, top + bar, w, std::max(40.0, low - KeyRow::kH - top - bar));
            place(*mNotice, 0, top + bar, w, std::max(40.0, low - top - bar));
            const bool showing = mView->screen != nullptr;
            mKeys->visible = mView->visible = mView->enabled = showing;
            mKeys->enabled = showing;
            mView->size = mSize;
            mView->pixel = ctx.scale;

            // The size the screen will have when the keyboard has come to rest: a program is not told every
            // step on the way.
            const InputFocus &f = InputFocus::get();
            const double rest = f.keyboardTop < InputFocus::kNone ? std::min(f.keyboardTop / ctx.scale, ctx.height - ctx.insetBottom) : ctx.height - ctx.insetBottom;
            const std::pair<int, int> grid{mView->colsIn(w), mView->rowsIn(rest - KeyRow::kH - top - bar)};
            if (grid != mGrid) { mGrid = grid; mGridAt = ctx.nowMs; ctx.invalidate(); }
            if (mGridAt >= 0 && ctx.nowMs - mGridAt > 120.0) { mGridAt = -1; claim(); }
            if (!mTracePath.empty()) trace();
        }

        void resumed() override
        {
            mFront = true;
            claim();
            if (mWasFocused) mView->focus();
        }
        void paused() override { mFront = false; mWasFocused = mWrote; }

        void answered(const std::string &name, const std::string &answer) override
        {
            if (name != "close" || answer != "ok") return;
            for (const auto &r : mRemotes) if (r.get() == mClosing.first) r->close(mClosing.second);
        }

    private:
        using Key = std::pair<Remote *, int>;

        Shell *shell() { return mOpen.first ? mOpen.first->shell(mOpen.second) : nullptr; }

        void look(double now)
        {
            if (now - mLookedAt > 2000.0)
            {
                mLookedAt = now;
                for (const auto &found : findRemotes(mDirectory))
                {
                    if (std::any_of(mRemotes.begin(), mRemotes.end(), [&](const std::unique_ptr<Remote> &r) { return r->path() == found.second; })) continue;
                    mRemotes.push_back(std::make_unique<Remote>(found.second, found.first));
                    Remote *r = mRemotes.back().get();
                    r->onOpened = [this, r](int id) { show({r, id}); };
                    r->onGone = [this, r](int id) { if (mOpen == Key{r, id}) mLost = true; };
                    r->onError = [this](const std::string &e) { mCtx->toast(e, "error"); };
                }
            }
            bool changed = false;
            for (const auto &r : mRemotes) changed = r->poll(now) || changed;
            choose();
            for (const auto &r : mRemotes) (void)r->poll(now);  // send what this brought about
            std::vector<int> fds;
            for (const auto &r : mRemotes) if (r->fd() >= 0) fds.push_back(r->fd());
            if (fds != mWatched)
            {
                for (int fd : mWatched) if (std::find(fds.begin(), fds.end(), fd) == fds.end()) mCtx->unwatchFd(fd);
                for (int fd : fds) mCtx->watchFd(fd);
                mWatched = fds;
            }
            mWrote = mFront ? mView->focused() : mWrote;
            if (changed) mCtx->invalidate();
        }

        std::vector<Key> keys() const
        {
            std::vector<Key> v;
            for (const auto &r : mRemotes) for (const auto &s : r->shells()) v.push_back({r.get(), s.first});
            return v;
        }

        /** Which shell is shown, when nobody has chosen. */
        void choose()
        {
            const std::vector<Key> all = keys();
            const bool connected = std::any_of(mRemotes.begin(), mRemotes.end(), [](const std::unique_ptr<Remote> &r) { return r->connected(); });
            const bool listed = std::all_of(mRemotes.begin(), mRemotes.end(), [](const std::unique_ptr<Remote> &r) { return !r->connected() || r->listed(); });
            if (!shell())
            {
                if (!all.empty() && listed)
                {
                    // The neighbour of the one that ended; at the beginning, the newest.
                    size_t i = all.size() - 1;
                    if (mLost) { i = 0; while (i + 1 < all.size() && all[i + 1] < mOpen) ++i; }
                    show(all[i]);
                }
                else { mOpen = {nullptr, 0}; mView->screen = nullptr; }
                mLost = false;
            }
            if (Shell *s = shell())
            {
                if (mOpen.first->listed() && !s->ours) mOpen.first->attach(s->id);
                if (s->screen.get() != mView->screen) { mView->screen = s->screen.get(); mView->fresh(); claim(); }
                if (s->ours && !mClaimed) claim();
            }
            else if (connected && listed && !mBegan) newShell();  // somebody who opens a terminal wants one
            if (connected && listed) mBegan = true;
            mNotice->shown = !shell();
            mNotice->offers = connected;
            mNotice->title = connected ? "No terminal is open" : "Arstro Remote is not running";
            mNotice->body = connected ? "One opened here can go on in Arstro Remote, and back." : "It keeps the terminals. This page connects by itself.";
        }

        void show(const Key &k)
        {
            if (k == mOpen && shell()) return;
            mOpen = k;
            mClaimed = false;
            Shell *s = shell();
            mView->screen = s ? s->screen.get() : nullptr;
            mView->fresh();
            if (mFront) mView->focus();
            choose();
            mCtx->invalidate();
        }

        /** Whoever touches a shell gives it the size of their screen, as in the remote's own pages. */
        void claim()
        {
            Shell *s = shell();
            if (!s || !s->ours || !s->screen || !mFront || mGrid.first < 1) return;
            mClaimed = true;
            mOpen.first->resize(s->id, mGrid.first, mGrid.second);
        }

        void newShell()
        {
            Remote *r = mOpen.first && mOpen.first->connected() ? mOpen.first : nullptr;
            for (const auto &x : mRemotes) if (!r && x->connected()) r = x.get();
            if (!r) return;
            r->open(mGrid.first > 0 ? mGrid.first : 80, mGrid.second > 0 ? mGrid.second : 24);
            r->poll(mCtx->nowMs);
        }

        void askClose(const Key &k)
        {
            mClosing = k;
            app::Context::Question q;
            q.name = "close";
            q.title = "Close " + nameOf(k) + "?";
            q.body = "What runs in it ends, on every screen that shows it.";
            q.ok = "Close";
            q.danger = true;
            mCtx->ask(q);
        }

        std::string nameOf(const Key &k) const
        {
            const Shell *s = k.first->shell(k.second);
            if (s && s->screen && !s->screen->title().empty()) return s->screen->title();
            bool several = false;
            for (const auto &r : mRemotes) several = several || (r.get() != k.first && !r->shells().empty());
            return "Terminal " + std::to_string(k.second + 1) + (several && !k.first->slot().empty() ? " \xC2\xB7 " + k.first->slot() : "");
        }

        void nextSize()
        {
            static const double sizes[] = {11.0, 13.0, 15.0, 18.0};
            size_t i = 0;
            while (i < 4 && sizes[i] <= mSize + 0.1) ++i;
            mSize = sizes[i % 4];
            std::error_code e;
            std::filesystem::create_directories(std::filesystem::path(mConfig).parent_path(), e);
            std::ofstream(mConfig) << "size=" << mSize << "\n";
        }

        void layTabs(double now)
        {
            const std::vector<Key> all = keys();
            for (auto &t : mTabs) t.second.tab->leaving = std::find(all.begin(), all.end(), t.first) == all.end();
            const double room = mStrip->width.value() - 8.0, gap = 6.0;
            const double w = all.empty() ? 0.0 : std::clamp((room - gap * (double)(all.size() - 1)) / (double)all.size(), 44.0, 200.0);
            // More than fit: the strip moves so that the open one is on it.
            size_t open = 0;
            for (size_t i = 0; i < all.size(); ++i) if (all[i] == mOpen) open = i;
            const double shift = std::max(0.0, (double)(open + 1) * (w + gap) - gap - room);
            for (size_t i = 0; i < all.size(); ++i)
            {
                One &o = mTabs[all[i]];
                const bool fresh = !o.tab;
                if (fresh)
                {
                    o.tab = std::make_shared<Tab>();
                    const Key k = all[i];
                    o.tab->onTap = [this, k] { show(k); };
                    o.tab->onClose = [this, k] { askClose(k); };
                    o.tab->opacity.set(0.0);
                    mStrip->addChild(o.tab);
                }
                o.tab->title = nameOf(all[i]);
                o.tab->open = all[i] == mOpen;
                o.tab->enabled = true;
                const double x = 8.0 + (double)i * (w + gap) - shift;
                if (fresh) { o.x.set(x); o.w.set(w); o.goalX = x; o.goalW = w; }
                if (x != o.goalX) { o.goalX = x; o.x.animateTo(x, motion::move(), artboard::Easing::EaseInOutCubic, now); }
                if (w != o.goalW) { o.goalW = w; o.w.animateTo(w, motion::move(), artboard::Easing::EaseInOutCubic, now); }
            }
            bool over = false;
            for (auto i = mTabs.begin(); i != mTabs.end();)
            {
                One &o = i->second;
                const double goal = o.tab->leaving ? 0.0 : 1.0;
                if (goal != o.goal) { o.goal = goal; o.tab->opacity.animateTo(goal, motion::fade(), artboard::Easing::EaseInOutSine, now); mCtx->invalidate(); }
                o.x.update(now);
                o.w.update(now);
                o.tab->x.set(o.x.value());
                o.tab->y.set(0);
                o.tab->width.set(o.w.value());
                o.tab->height.set(mStrip->height.value());
                if (o.tab->leaving) o.tab->enabled = false;
                if (o.tab->leaving && o.tab->opacity.value() <= 0.0) { i = mTabs.erase(i); over = true; }
                else ++i;
            }
            if (!over) return;
            mStrip->clearChildren();
            for (const auto &t : mTabs) mStrip->addChild(t.second.tab);
        }

        /** What is on the screen, for a test. Only when it asks: a terminal's text is nobody else's. */
        void trace()
        {
            std::ostringstream o;
            o << "grid " << mGrid.first << "x" << mGrid.second << "\nfocus " << (mView->focused() ? 1 : 0) << "\nheld " << (mKeys->ctrl ? "ctrl" : "") << (mKeys->alt ? "alt" : "") << "\nscrolled " << (int)mView->scrolled() << "\nnotice " << (mNotice->shown ? mNotice->title : "") << "\n";
            for (const auto &k : keys()) o << "tab " << k.first->slot() << ":" << k.second << (k == mOpen ? " open" : "") << " x=" << (int)(mTabs[k].goalX) << " w=" << (int)mTabs[k].goalW << " title=" << nameOf(k) << "\n";
            o << "keys y=" << (int)(mKeys->y.value() + KeyRow::kH * 0.5);
            for (size_t i = 0; i < mKeys->count(); ++i) o << " " << KeyRow::all()[i].key << "=" << (int)(mKeys->rect(i).x + mKeys->rect(i).w * 0.5);
            o << "\n";
            if (mView->screen) for (int r = 0; r < mView->screen->rows(); ++r) o << "|" << mView->screen->text(r) << "\n";
            if (o.str() == mTraced) return;
            mTraced = o.str();
            std::ofstream(mTracePath + ".new") << mTraced;
            std::rename((mTracePath + ".new").c_str(), mTracePath.c_str());
        }

        struct One { std::shared_ptr<Tab> tab; artboard::Property x{0.0}, w{0.0}; double goalX = 0, goalW = 0, goal = 0; };
        app::Context *mCtx = nullptr;
        std::shared_ptr<Root> mRoot;
        std::shared_ptr<TerminalView> mView;
        std::shared_ptr<Notice> mNotice;
        std::shared_ptr<KeyRow> mKeys;
        std::shared_ptr<artboard::Segment> mStrip;
        std::shared_ptr<IconButton> mPlus;
        std::shared_ptr<WordButton> mLetters;
        std::vector<std::unique_ptr<Remote>> mRemotes;
        std::map<Key, One> mTabs;
        Key mOpen{nullptr, 0}, mClosing{nullptr, 0};
        std::string mDirectory, mConfig, mTracePath, mTraced;
        std::vector<int> mWatched;
        std::pair<int, int> mGrid{0, 0};
        double mSize = 13.0, mLookedAt = -1e9, mGridAt = -1;
        bool mFront = true, mWasFocused = false, mWrote = false, mLost = false, mBegan = false, mClaimed = false;
    };
}

int main()
{
    TerminalApp app;
    return app::run(app, "synos.terminal");
}
