/*
 *  synos.patchbay — every source and destination of the machine, and what is connected to what.
 *
 *  A thin view over PatchModel (R-PATCH-13): each tab draws its page and turns a tap into model.tap().
 *  The services are heard on ServiceFeed's thread, so nothing here waits (R-PATCH-12).
 */
#include "MatrixView.h"

using namespace arstro;
using namespace arstro::patchbay;

namespace
{
    constexpr double kNoteH = 44.0;

    /** The sentence under the matrix: the hint, or what the service answered. */
    class NoteLine : public artboard::Segment
    {
    public:
        NoteLine() { inputTransparent = true; }
        void set(const std::string &text, bool warning) { mText.set(text); mWarning = warning; }
        void advance(double nowMs) override
        {
            mText.advance(nowMs);
            if (mWarning != mShown)
            {
                mShown = mWarning;
                mTone.animateTo(mWarning ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
            }
            mTone.update(nowMs);
            artboard::Segment::advance(nowMs);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const artboard::Color c = mix(palette::secondaryForeground(), palette::warning(), mTone.value());
            mText.paint([&](const std::string &s, double a) {
                double y = 12.0;
                for (const std::string &l : wrapped(t, s, width.value(), type::label(), font::sans(), 2))
                {
                    words(t, l, 0, y, width.value(), type::label(), font::sans(), withAlpha(c, a));
                    y += 18.0;
                }
            });
        }

    private:
        FadeText mText;
        artboard::Property mTone{0.0};
        bool mWarning = false, mShown = false;
    };

    /** One tab: the matrix with its note, or the calm words. */
    class TabPage : public artboard::Segment
    {
    public:
        std::shared_ptr<MatrixView> matrix = std::make_shared<MatrixView>();
        std::shared_ptr<NoteLine> note = std::make_shared<NoteLine>();
        std::shared_ptr<Message> message = std::make_shared<Message>();
        Page page;

        TabPage()
        {
            mBody = std::make_shared<artboard::Segment>();
            mBody->addChild(matrix);
            mBody->addChild(note);
            mBody->opacity.set(0.0);
            message->opacity.set(0.0);
            addChild(message);
            addChild(mBody);
        }
        void show(Page p, double nowMs)
        {
            page = std::move(p);
            const bool full = page.body == Page::Body::Matrix, empty = page.body == Page::Body::Message;
            if (full)
            {
                matrix->sync(page, nowMs);
                note->set(page.note, page.warning);
            }
            if (empty) message->set(page.title, page.text);
            if (full != mFull) mBody->opacity.animateTo(full ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
            if (empty != mEmpty) message->opacity.animateTo(empty ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
            mFull = full;
            mEmpty = empty;
            mBody->enabled = full;
        }
        void place(double side, double head, double bottom)
        {
            const double w = width.value(), h = height.value(), room = h - bottom - kNoteH;
            for (artboard::Segment *s : {(artboard::Segment *)mBody.get(), (artboard::Segment *)message.get()})
            {
                s->width.set(w);
                s->height.set(h);
            }
            matrix->side = side;
            matrix->head = head;
            matrix->width.set(w);
            matrix->height.set(room);
            note->x.set(side);
            note->y.set(std::min(room, matrix->contentBottom()) + 4.0);
            note->width.set(w - 2.0 * side);
            note->height.set(kNoteH);
        }

    private:
        std::shared_ptr<artboard::Segment> mBody;
        bool mFull = false, mEmpty = false;
    };

    class Root : public artboard::Segment
    {
    public:
        std::array<std::shared_ptr<TabPage>, kTabs> pages;
        std::shared_ptr<TextButton> save, restore;
        double insetTop = 0.0, side = 0.0, bar = metric::topBar();
        int wanted = 0;

        void advance(double nowMs) override
        {
            // Out first, then in: two matrices shining through each other would read as one wrong one.
            bool clear = true;
            for (int i = 0; i < kTabs; ++i)
            {
                pages[i]->enabled = i == wanted;
                if (i == wanted) continue;
                if (mGoing[i] != 0) { mGoing[i] = 0; pages[i]->opacity.animateTo(0.0, 130.0, artboard::Easing::EaseInOutSine, nowMs); }
                clear = clear && pages[i]->isFadedOut();
            }
            if (clear && mGoing[wanted] != 1)
            {
                mGoing[wanted] = 1;
                pages[wanted]->opacity.animateTo(1.0, 160.0, artboard::Easing::EaseInOutSine, nowMs);
            }
            const bool offers = pages[wanted]->page.body == Page::Body::Matrix && pages[wanted]->page.saves;
            if (offers != mOffers)
            {
                mOffers = offers;
                for (auto &b : {save, restore})
                {
                    b->enabled = offers;
                    b->opacity.animateTo(offers ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
                }
            }
            artboard::Segment::advance(nowMs);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            fillRounded(t, {0, 0, width.value(), height.value()}, 0, surface::appBackground());
            words(t, "Patchbay", side, insetTop + bar * 0.5, 120.0, type::title(), font::sansMedium(), palette::foreground());
        }

    private:
        int mGoing[kTabs] = {-1, -1, -1};
        bool mOffers = false;
    };
}

class PatchbayApp : public app::App
{
public:
    void create(app::Context &ctx) override
    {
        mRoot = std::make_shared<Root>();
        const artboard::Color tints[kTabs] = {signal::audio(), signal::video(), signal::control()};
        for (int i = 0; i < kTabs; ++i)
        {
            auto p = mRoot->pages[i] = std::make_shared<TabPage>();
            p->opacity.set(0.0);
            p->matrix->tint = tints[i];
            p->matrix->onCell = [this, i](const std::string &r, const std::string &c) { mFeed->with([&](PatchModel &m) { m.tap((Tab)i, r, c); }); };
            p->matrix->onName = [this, i](bool row, const std::string &key) { mFeed->with([&](PatchModel &m) { m.toggle((Tab)i, row, key); }); };
            mRoot->addChild(p);
        }
        mTabs = std::make_shared<Tabs>(std::vector<std::string>{"Audio", "Video", "MIDI"});
        mTabs->onSelect = [this](int i) { mRoot->wanted = i; };
        mRoot->addChild(mTabs);
        mRoot->save = std::make_shared<TextButton>("Save");
        mRoot->restore = std::make_shared<TextButton>("Restore");
        mRoot->save->onTap = [this] { mFeed->with([](PatchModel &m) { m.save(); }); };
        mRoot->restore->onTap = [this] { mFeed->with([](PatchModel &m) { m.restore(); }); };
        for (auto &b : {mRoot->save, mRoot->restore})
        {
            b->opacity.set(0.0);
            b->enabled = false;
            mRoot->addChild(b);
        }
        mFeed = std::make_unique<feed::ServiceFeed<PatchModel>>(ctx, std::vector<std::string>{"audio", "video", "control"});
    }
    artboard::Segment &root() override { return *mRoot; }

    void layout(app::Context &ctx) override
    {
        const unsigned revision = mFeed->model().revision();
        if (revision != mSeen)
        {
            std::array<Page, kTabs> pages;
            std::vector<Notice> notices;
            mFeed->with([&](PatchModel &m) {
                mSeen = m.revision();
                for (int i = 0; i < kTabs; ++i) pages[i] = m.page((Tab)i);
                notices = m.notices();
            });
            for (int i = 0; i < kTabs; ++i) mRoot->pages[i]->show(std::move(pages[i]), ctx.nowMs);
            for (const Notice &n : notices) ctx.toast(n.text, n.warning ? "warning" : "info");
        }

        // A 5 inch screen has no height to spare: the tabs stand beside the title.
        const bool low = ctx.height < metric::shortScreen();
        const double side = low ? space::pad() : space::margin(), bar = low ? 56.0 : metric::topBar(), touch = metric::touchTarget();
        mRoot->insetTop = ctx.insetTop;
        mRoot->side = side;
        mRoot->bar = bar;
        mTabs->x.set(low ? side + 104.0 : side - space::pad());
        mTabs->y.set(low ? ctx.insetTop + (bar - touch) * 0.5 : ctx.insetTop + bar);
        mTabs->width.set(260.0);
        mTabs->height.set(touch);
        double right = ctx.width - side;
        for (auto &b : {mRoot->restore, mRoot->save})
        {
            const double w = b == mRoot->save ? 80.0 : 96.0;
            b->x.set(right - w);
            b->y.set(ctx.insetTop + (bar - touch) * 0.5);
            b->width.set(w);
            b->height.set(touch);
            right -= w + space::gap();
        }
        const double top = ctx.insetTop + bar + (low ? 0.0 : touch) + space::half();
        for (auto &p : mRoot->pages)
        {
            p->y.set(top);
            p->width.set(ctx.width);
            p->height.set(ctx.height - top);
            p->place(side, low ? 52.0 : 68.0, ctx.insetBottom);
        }

        // A waiting square breathes and a flung matrix rolls on; everything else ends inside the SDK's tail.
        const bool moving = mRoot->pages[mRoot->wanted]->matrix->animating();
        if (moving != mMoving) ctx.setContinuous(mMoving = moving);
    }
    void tick(app::Context &) override { mFeed->tick(); }
    void shellEvent(const std::string &line) override
    {
        svc::Event e;
        if (!svc::parseRecord(line, e) || e.name != "app.page") return;
        const std::string page = e.text("page");
        const int i = page == "audio" ? 0 : page == "video" ? 1 : page == "midi" ? 2 : -1;
        if (i < 0) return;
        mTabs->select(i);
        mRoot->wanted = i;
    }

private:
    std::shared_ptr<Root> mRoot;
    std::shared_ptr<Tabs> mTabs;
    std::unique_ptr<feed::ServiceFeed<PatchModel>> mFeed;
    unsigned mSeen = ~0u;
    bool mMoving = false;
};

int main()
{
    PatchbayApp app;
    return app::run(app, "synos.patchbay");
}
