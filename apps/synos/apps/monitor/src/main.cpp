/*
 *  synos.monitor — how the machine is doing, for somebody who needs sound and picture to be on time.
 *
 *  A thin view over MonitorModel (R-MON-13): one scrolling page of cards. It reads and changes nothing
 *  (R-MON-10). The services are heard in tick(), which never waits and draws nothing by itself.
 */
#include "Cards.h"

using namespace arstro;
using namespace arstro::monitor;

namespace
{
    class Root : public artboard::Segment
    {
    public:
        std::shared_ptr<TouchScroll> scroll = std::make_shared<TouchScroll>();
        std::shared_ptr<artboard::Segment> content = std::make_shared<artboard::Segment>();
        double insetTop = 0.0, side = 0.0, bar = 0.0;

        Root()
        {
            scroll->setContent(content);
            addChild(scroll);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            fillRounded(t, {0, 0, width.value(), height.value()}, 0, surface::appBackground());
            words(t, "Monitor", side, insetTop + bar * 0.5, 200.0, type::title(), font::sansMedium(), palette::foreground());
            fillRounded(t, {0, insetTop + bar - 1.0, width.value(), 1.0}, 0, withAlpha(surface::hairline(), std::clamp(scroll->offset() / 16.0, 0.0, 1.0)));
        }
    };
}

class MonitorApp : public app::App
{
public:
    void create(app::Context &ctx) override
    {
        mRoot = std::make_shared<Root>();
        // Two that stand side by side, then the wide ones.
        add(std::make_shared<SoundCard>(), false);
        add(std::make_shared<DropoutCard>(), false);
        add(std::make_shared<ProcessorCard>(), false);
        add(std::make_shared<CoresCard>(), false);
        add(std::make_shared<RoomCard>(), false);
        add(std::make_shared<ClockCard>(), false);
        auto rt = std::make_shared<RealtimeCard>();
        auto check = std::make_shared<CheckCard>();
        rt->button->onTap = [this] { mFeed->with([](MonitorModel &m) { m.measure(); }); };
        check->button->onTap = [this] { mFeed->with([](MonitorModel &m) { m.checkAgain(); }); };
        add(rt, true);
        add(std::make_shared<ThreadsCard>(), true);
        add(check, true);
        mFeed = std::make_unique<feed::ServiceFeed<MonitorModel>>(ctx, std::vector<std::string>{"guard", "audio", "clock"});
    }
    artboard::Segment &root() override { return *mRoot; }

    void layout(app::Context &ctx) override
    {
        const unsigned revision = mFeed->model().revision();
        if (revision != mSeen)
        {
            mSeen = revision;
            const MonitorModel::View &v = mFeed->model().view();
            for (const Place &p : mCards) p.card->show(v);
        }

        const bool low = ctx.height < metric::shortScreen();
        const double side = low ? space::pad() : space::margin() - 4.0, gap = 12.0, bar = low ? 48.0 : metric::topBar();
        const double w = ctx.width - 2.0 * side;
        const bool two = ctx.width >= metric::narrowScreen();
        mRoot->insetTop = ctx.insetTop;
        mRoot->side = side + 4.0;
        mRoot->bar = bar;
        double y = 4.0;
        for (size_t i = 0; i < mCards.size();)
        {
            // Two in a row have one height, so the row below has one edge.
            const size_t n = two && !mCards[i].wide && i + 1 < mCards.size() && !mCards[i + 1].wide ? 2 : 1;
            const double cw = n == 2 ? (w - gap) * 0.5 : w;
            double want = 0.0, tall = 0.0;
            for (size_t k = i; k < i + n; ++k) want = std::max(want, mCards[k].card->wants(cw));
            for (size_t k = i; k < i + n; ++k)
            {
                Card &c = *mCards[k].card;
                c.aim(want, cw, ctx.nowMs);
                c.x.set(side + (cw + gap) * (double)(k - i));
                c.y.set(y);
                c.width.set(cw);
                tall = std::max(tall, c.height.value());
            }
            y += tall + gap;
            i += n;
        }
        const double top = ctx.insetTop + bar, total = y + ctx.insetBottom;
        mRoot->scroll->y.set(top);
        mRoot->scroll->width.set(ctx.width);
        mRoot->scroll->height.set(ctx.height - top);
        mRoot->scroll->setContentHeight(total);
        mRoot->content->width.set(ctx.width);
        mRoot->content->height.set(total);

        const bool moving = mRoot->scroll->moving();
        if (moving != mMoving) ctx.setContinuous(mMoving = moving);
    }
    void tick(app::Context &) override { mFeed->tick(); }
    void paused() override { front(false); }
    void resumed() override { if (mFeed) front(true); }

private:
    struct Place
    {
        std::shared_ptr<Card> card;
        bool wide;
    };
    void add(std::shared_ptr<Card> c, bool wide)
    {
        mRoot->content->addChild(c);
        mCards.push_back({c, wide});
    }
    void front(bool on)
    {
        mFeed->with([on](MonitorModel &m) { m.setInFront(on); });
    }

    std::shared_ptr<Root> mRoot;
    std::vector<Place> mCards;
    std::unique_ptr<feed::ServiceFeed<MonitorModel>> mFeed;
    unsigned mSeen = ~0u;
    bool mMoving = false;
};

int main()
{
    MonitorApp app;
    return app::run(app, "synos.monitor");
}
