/* synos.browser — Parts: the bar, the list that lies over a page (tabs, a choice), the places and the notice. */
#pragma once
#include "BrowserIcons.h"
#include "TextField.h"
#include "Widgets.h"
#include "model/Address.h"
#include "model/Places.h"
#include <map>

namespace arstro
{
namespace browser
{
    using namespace kit;

    /** Shown or not, never from one frame to the next. */
    class Fading : public artboard::Segment
    {
    public:
        Fading() { opacity.set(0.0); }
        void setShown(bool on) { mOn = on; }
        bool shown() const { return mOn; }
        void advance(double nowMs) override
        {
            if (mOn != mWas) { mWas = mOn; opacity.animateTo(mOn ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            enabled = mOn;
            inputTransparent = !mOn;
            visible = mOn || opacity.value() > 0.001;
            artboard::Segment::advance(nowMs);
        }
    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return mOn && localBounds().contains(p); }
    private:
        bool mOn = false, mWas = false;
    };

    /** Takes the focus with everything chosen, so the next letter begins a new address. */
    class AddressField : public TextField
    {
    protected:
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            const bool first = !focused() && g.type == T::Click;
            const bool used = TextField::handleGesture(g, local);
            if (first && focused()) TextField::key("select-all");
            return used;
        }
    };

    /** An icon that can be off, or be another one. */
    class BarButton : public Pressable
    {
    public:
        const icons::IconPath *icon = nullptr;
        std::string number;  // instead of an icon: how many tabs
        bool on = true;
        void advance(double nowMs) override
        {
            if (on != mWas) { mWas = on; mOn.animateTo(on ? 1.0 : 0.3, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            mOn.update(nowMs);
            enabled = on;
            Pressable::advance(nowMs);
        }
    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const artboard::Rect b = localBounds();
            const artboard::Color ink = withAlpha(palette::foreground(), mOn.value());
            fillRounded(t, b, radius::pill(), palette::whiteAlpha(0.10 * pressAmount()));
            const double g = metric::glyph() * (1.0 - 0.10 * pressAmount()), x = (b.w - g) * 0.5, y = (b.h - g) * 0.5;
            if (number.empty()) { if (icon) drawIcon(t, *icon, {x, y, g, g}, ink); return; }
            roundedRectPath(t, {x + 0.5, y + 0.5, g - 1.0, g - 1.0}, 5.0);
            t.setStroke(ink, 1.75);
            t.strokePath();
            drawLabel(t, number, x, b.h * 0.5, g, type::micro(), font::sansMedium(), ink, Align::Center);
        }
    private:
        artboard::Property mOn{1.0};
        bool mWas = true;
    };

    /** How far a page has come, as far as anybody knows: it slows down and is never full before the page is there. */
    class Progress : public artboard::Segment
    {
    public:
        bool loading = false;
        void advance(double nowMs) override
        {
            if (loading != mWas)
            {
                mWas = loading;
                if (loading) { mFar.set(0.0); mFar.animateTo(0.85, 6000.0, artboard::Easing::EaseOutCubic, nowMs); mSeen.animateTo(1.0, motion::press(), artboard::Easing::EaseOutCubic, nowMs); }
                else { mFar.animateTo(1.0, motion::fade(), artboard::Easing::EaseOutCubic, nowMs); mSeen.animateTo(0.0, motion::page(), artboard::Easing::EaseInCubic, nowMs); }
            }
            mFar.update(nowMs);
            mSeen.update(nowMs);
            if (loading && mFar.value() < 0.849) Momentum::keepDrawing(nowMs);
            artboard::Segment::advance(nowMs);
        }
    protected:
        void onPaint(artboard::IRenderTarget &t) const override { if (mSeen.value() > 0) fillRounded(t, {0, 0, width.value() * mFar.value(), height.value()}, 0, withAlpha(palette::primary(), mSeen.value())); }
    private:
        artboard::Property mFar{0.0}, mSeen{0.0};
        bool mWas = false;
    };

    /** One line of a list. */
    class Row : public Pressable
    {
    public:
        static constexpr double kH = 60.0, kClose = 56.0;
        std::string title, sub;
        const icons::IconPath *icon = nullptr;
        bool monogram = false, chosen = false, off = false;
        std::function<void()> onClose;
    protected:
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            if (off) return g.type == artboard::Gesture::Type::Down;
            if (onClose && g.type == artboard::Gesture::Type::Click && local.x > width.value() - kClose) { const auto f = onClose; f(); return true; }
            return Pressable::handleGesture(g, local);
        }
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const artboard::Rect b = localBounds();
            const double cy = b.h * 0.5;
            fillRounded(t, {0, 2.0, b.w, b.h - 4.0}, radius::chip(), chosen ? palette::primaryAlpha(0.18) : palette::whiteAlpha(0.0));
            fillRounded(t, {0, 2.0, b.w, b.h - 4.0}, radius::chip(), palette::whiteAlpha(0.06 * pressAmount()));
            double x = 12.0;
            if (monogram) { drawMonogram(t, {x, cy - 18.0, 36.0, 36.0}, title, palette::primary()); x += 48.0; }
            else if (icon) { drawIcon(t, *icon, {x, cy - 11.0, 22.0, 22.0}, palette::secondaryForeground()); x += 36.0; }
            const double right = b.w - (onClose || chosen ? kClose : 12.0);
            const artboard::Color ink = off ? palette::mutedForeground() : palette::foreground();
            if (sub.empty()) drawLabel(t, title, x, cy, right - x, type::body(), font::sans(), ink);
            else
            {
                drawLabel(t, title, x, cy - 9.0, right - x, type::body(), font::sans(), ink);
                drawLabel(t, sub, x, cy + 10.0, right - x, type::caption(), font::sans(), palette::mutedForeground());
            }
            const artboard::Rect mark{b.w - kClose * 0.5 - 9.0, cy - 9.0, 18.0, 18.0};
            if (onClose) drawIcon(t, icons::kClose, mark, palette::secondaryForeground());
            else if (chosen) drawIcon(t, icons::kCheck, mark, palette::primary());
        }
    };

    /** A favourite: its first letter and its name. */
    class Spot : public Pressable
    {
    public:
        static constexpr double kW = 88.0, kH = 88.0;
        std::string title;
    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double k = 52.0 * (1.0 - 0.08 * pressAmount());
            drawMonogram(t, {(kW - k) * 0.5, 30.0 - k * 0.5, k, k}, title, palette::primary());
            drawLabel(t, title, 4.0, 74.0, kW - 8.0, type::caption(), font::sans(), palette::secondaryForeground(), Align::Center);
        }
    };

    /** The rows of a list, each known by its key: one that goes fades, and the others move up. */
    class Rows : public artboard::Segment
    {
    public:
        struct Want { std::string key; std::function<void(Row &)> fill; };
        double top = 0;  // what stands above them
        /** `atOnce`: nobody sees it yet, so nothing travels. */
        void set(const std::vector<Want> &want, bool atOnce)
        {
            if (atOnce) { mAll.clear(); mStale = true; }
            for (auto &o : mAll) o.second.wanted = false;
            for (size_t i = 0; i < want.size(); ++i)
            {
                One &o = mAll[want[i].key];
                if (!o.row) { o.row = std::make_shared<Row>(); o.row->opacity.set(atOnce ? 1.0 : 0.0); o.goal = atOnce ? 1.0 : 0.0; o.fresh = true; mStale = true; }
                o.wanted = true;
                o.at = i;
                want[i].fill(*o.row);
            }
            mCount = want.size();
        }
        double wantedHeight() const { return top + (double)mCount * Row::kH; }
        void advance(double nowMs) override
        {
            for (auto i = mAll.begin(); i != mAll.end();)
            {
                One &o = i->second;
                const double goal = o.wanted ? 1.0 : 0.0, y = top + (double)o.at * Row::kH;
                if (goal != o.goal) { o.goal = goal; o.row->opacity.animateTo(goal, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
                if (o.fresh) { o.fresh = false; o.y.set(y); o.toY = y; }
                else if (o.wanted && y != o.toY) { o.toY = y; o.y.animateTo(y, motion::move(), artboard::Easing::EaseInOutCubic, nowMs); }
                o.y.update(nowMs);
                o.row->enabled = o.wanted;
                o.row->y.set(o.y.value());
                o.row->width.set(width.value());
                o.row->height.set(Row::kH);
                if (!o.wanted && o.row->opacity.value() <= 0.0) { i = mAll.erase(i); mStale = true; }
                else ++i;
            }
            if (mStale) { mStale = false; clearChildren(); for (auto &s : above) addChild(s); for (auto &o : mAll) addChild(o.second.row); }
            artboard::Segment::advance(nowMs);
        }
        std::vector<std::shared_ptr<artboard::Segment>> above;
        void rebuilt() { mStale = true; }
        /** Where a row stands in here; for a test. */
        double rowY(const std::string &key) const { const auto i = mAll.find(key); return i == mAll.end() ? -1.0 : i->second.toY + Row::kH * 0.5; }
        std::vector<std::pair<std::string, std::string>> names() const
        {
            std::vector<std::pair<std::string, std::string>> v(mCount);
            for (const auto &o : mAll) if (o.second.wanted) v[o.second.at] = {o.first, o.second.row->title};
            return v;
        }
    private:
        struct One { std::shared_ptr<Row> row; artboard::Property y{0.0}; double toY = 0, goal = 0; size_t at = 0; bool wanted = true, fresh = false; };
        std::map<std::string, One> mAll;
        size_t mCount = 0;
        bool mStale = false;
    };

    /** A list that covers the page: the tabs, or what a page offers to choose from. */
    class Sheet : public Fading
    {
    public:
        static constexpr double kBar = 52.0;
        std::string title;
        std::shared_ptr<Rows> rows = std::make_shared<Rows>();
        std::shared_ptr<TouchScroll> scroll = std::make_shared<TouchScroll>();
        std::shared_ptr<IconButton> done = std::make_shared<IconButton>(icons::kClose), add = std::make_shared<IconButton>(icons::kAdd);
        bool adds = false;
        double low = 0;  // what the edge of the screen takes
        Sheet() { scroll->setContent(rows); addChild(scroll); addChild(done); addChild(add); }
        void advance(double nowMs) override
        {
            const double w = width.value(), in = std::min(w - 24.0, metric::contentMax());
            done->x.set(w - 52.0);
            add->x.set(w - 104.0);
            for (auto *b : {done.get(), add.get()}) { b->y.set(2.0); b->width.set(48.0); b->height.set(48.0); }
            add->visible = add->enabled = adds;
            scroll->x.set((w - in) * 0.5);
            scroll->y.set(kBar);
            scroll->width.set(in);
            scroll->height.set(std::max(1.0, height.value() - kBar));
            rows->width.set(in);
            rows->height.set(rows->wantedHeight() + low);
            scroll->setContentHeight(rows->wantedHeight() + low);
            Fading::advance(nowMs);
        }
    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            fillRounded(t, localBounds(), 0, surface::appBackground());
            drawLabel(t, title, 20.0, kBar * 0.5, width.value() - 130.0, type::card(), font::sansSemiBold(), palette::foreground());
        }
        bool handleGesture(const artboard::Gesture &, const artboard::Point &) override { return true; }
    };

    /** The favourites and where one has been; while an address is typed, what fits it. */
    class PlacesView : public Fading
    {
    public:
        std::function<void(const std::string &url)> onGo;
        std::function<void()> onSearch;
        std::shared_ptr<Rows> rows = std::make_shared<Rows>();
        std::shared_ptr<TouchScroll> scroll = std::make_shared<TouchScroll>();
        double low = 0;
        PlacesView() { scroll->setContent(rows); addChild(scroll); }
        /** `words` empty: everything. */
        void show(const Places &p, const std::string &words, const Address &a)
        {
            std::vector<Rows::Want> want;
            if (!words.empty())
                want.push_back({"!", [this, words, a](Row &r) {
                    r.title = a.search ? words : shownAs(a.url);
                    r.sub = a.search ? "Search" : "Open";
                    r.icon = a.search ? &icons::kWebSearch : &icons::kWebForward;
                    r.onTap = [this] { if (onSearch) onSearch(); };
                }});
            for (const Place &one : p.find(words, words.empty() ? 30 : 8))
                want.push_back({one.url, [this, one](Row &r) {
                    r.title = one.title.empty() ? hostOf(one.url) : one.title;
                    r.sub = shownAs(one.url);
                    r.icon = one.favourite ? &icons::kWebStar : &icons::kClock;
                    r.onTap = [this, u = one.url] { if (onGo) onGo(u); };
                }});
            mFavourites = words.empty() ? p.favourites() : std::vector<Place>{};
            mSpots.clear();
            rows->above.clear();
            for (const Place &f : mFavourites)
            {
                auto s = std::make_shared<Spot>();
                s->title = f.title.empty() ? hostOf(f.url) : f.title;
                s->onTap = [this, u = f.url] { if (onGo) onGo(u); };
                mSpots.push_back(s);
                rows->above.push_back(s);
            }
            rows->rebuilt();
            mNothing = want.empty() && mFavourites.empty();
            rows->set(want, true);  // it is another list after each letter: nothing that could travel
            scroll->resetToTop();
        }
        void advance(double nowMs) override
        {
            const double w = width.value(), in = std::min(w - 24.0, metric::contentMax());
            const int across = std::max(1, (int)(in / Spot::kW));
            for (size_t i = 0; i < mSpots.size(); ++i)
            {
                mSpots[i]->x.set((double)((int)i % across) * Spot::kW);
                mSpots[i]->y.set(8.0 + (double)((int)i / across) * Spot::kH);
                mSpots[i]->width.set(Spot::kW);
                mSpots[i]->height.set(Spot::kH);
            }
            rows->top = mSpots.empty() ? 4.0 : 16.0 + std::ceil((double)mSpots.size() / across) * Spot::kH;
            scroll->x.set((w - in) * 0.5);
            scroll->width.set(in);
            scroll->height.set(height.value());
            rows->width.set(in);
            rows->height.set(rows->wantedHeight() + low);
            scroll->setContentHeight(rows->wantedHeight() + low);
            Fading::advance(nowMs);
        }
    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            fillRounded(t, localBounds(), 0, surface::appBackground());
            if (!mNothing) return;
            drawLabel(t, "Type an address, or words to search for", 24.0, 56.0, width.value() - 48.0, type::body(), font::sans(), palette::mutedForeground(), Align::Center);
        }
        bool handleGesture(const artboard::Gesture &, const artboard::Point &) override { return true; }
    private:
        std::vector<Place> mFavourites;
        std::vector<std::shared_ptr<Spot>> mSpots;
        bool mNothing = true;
    };

    /** What is said instead of a page, and the way on. */
    class Notice : public Fading
    {
    public:
        std::string title, body;
        std::shared_ptr<PushButton> button = std::make_shared<PushButton>();
        Notice() { addChild(button); button->look = PushButton::Look::Primary; }
        void advance(double nowMs) override
        {
            button->visible = button->enabled = !button->label.empty();
            button->width.set(200.0);
            button->height.set(48.0);
            button->x.set((width.value() - 200.0) * 0.5);
            button->y.set(height.value() * 0.5 + 34.0);
            Fading::advance(nowMs);
        }
    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            fillRounded(t, localBounds(), 0, surface::appBackground());
            const double w = width.value(), cy = height.value() * 0.5 - 50.0;
            drawLabel(t, title, 24.0, cy, w - 48.0, type::title(), font::sansSemiBold(), palette::foreground(), Align::Center);
            double y = cy + 30.0;
            for (const std::string &l : wrapText(t, body, std::min(w - 48.0, 460.0), type::body(), font::sans(), 3)) { drawLabel(t, l, 24.0, y, w - 48.0, type::body(), font::sans(), palette::secondaryForeground(), Align::Center); y += 21.0; }
        }
        bool handleGesture(const artboard::Gesture &, const artboard::Point &) override { return true; }
    };
}
}
