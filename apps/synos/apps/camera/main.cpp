/*
 *  synos.camera — photo, video and raw, and the gallery of takes (REQUIREMENTS.md).
 *
 *  A thin view over CameraModel: it draws the model's page and turns a touch into one of its calls. The service is
 *  heard in tick() and nothing here waits for it (R-CAM-16); the picture comes through shared memory.
 *
 *  SYNOS_CAMERA_TRACE=<file>: where each control stands and what the page says, for a test (R-CAM-17).
 */
#include "view/Gallery.h"
#include "view/LivePicture.h"
#include <fstream>
#include <sstream>

using namespace arstro;
using namespace arstro::camera;

namespace
{
    /** The large button: record, stop, or take a photo. */
    class RecordButton : public Pressable
    {
    public:
        void show(const std::string &label, bool recording, bool on) { mText.set(label); mRecording = recording; enabled = on; }
        void advance(double nowMs) override
        {
            if (mRecording != mShown) { mShown = mRecording; mOn.animateTo(mShown ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutCubic, nowMs); }
            mOn.update(nowMs);
            mText.advance(nowMs);
            Pressable::advance(nowMs);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), h = height.value(), k = 1.0 - 0.03 * pressAmount(), on = mOn.value(), a = 1.0 - 0.5 * disabledAmount();
            const artboard::Rect r{w * (1 - k) * 0.5, h * (1 - k) * 0.5, w * k, h * k};
            const artboard::Color rest = mix(palette::background(), palette::white(), 0.06), red = mix(palette::card(), signal::recording(), 0.28);
            fillRounded(t, r, radius::tile(), mix(rest, red, on));
            mText.paint([&](const std::string &s, double fade) {
                const double tw = std::min(ruler().measureText(s, 16.0, font::sansMedium()) + 1.0, w - 52.0), x = (w - tw - 30.0) * 0.5;
                fillRounded(t, {x, h * 0.5 - 9.0, 18.0, 18.0}, 9.0 - 5.0 * on, withAlpha(signal::recording(), a * fade));
                drawLabel(t, s, x + 30.0, h * 0.5, tw, 16.0, font::sansMedium(), withAlpha(palette::foreground(), a * fade));
            });
        }

    private:
        FadeText mText;
        artboard::Property mOn{0.0};
        bool mRecording = false, mShown = false;
    };

    /** Four numbers, two by two. */
    class Stats : public artboard::Segment
    {
    public:
        Stats() { inputTransparent = true; }
        Stat stats[4];

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value() * 0.5, h = height.value() * 0.5, x = space::pad();
            fillRounded(t, localBounds(), radius::tile(), mix(palette::background(), palette::white(), 0.03));
            fillRounded(t, {w - 0.5, 0, 1.0, 2 * h}, 0, surface::hairline());
            fillRounded(t, {0, h - 0.5, 2 * w, 1.0}, 0, surface::hairline());
            for (int i = 0; i < 4; ++i)
            {
                const double ox = (i % 2) * w + x, oy = (i / 2) * h;
                const bool bad = i == 1 && stats[1].value != "0" && !stats[1].value.empty();
                drawLabel(t, stats[i].value, ox, oy + h * 0.35, w - x - 6.0, type::title(), font::mono(), bad ? palette::warning() : palette::foreground());
                drawLabel(t, stats[i].caption, ox, oy + h * 0.68, w - x - 6.0, type::caption(), font::sans(), look::small());
            }
        }
    };

    /** What the service refused, in its own words and whole; or news during a take. A touch sends it away. */
    class Strip : public Pressable
    {
    public:
        void show(const Notice &n, double w)
        {
            if (n.serial != mSerial && n.serial) { mText.set(n.text); mError = n.error; mWords = n.text; }
            mSerial = n.serial;
            enabled = n.serial != 0;
            const auto &lines = linesOf(mWords, w - 40.0, type::label());
            double widest = 0;
            for (const std::string &l : lines) widest = std::max(widest, ruler().measureText(l, type::label(), font::sans()));
            mInner = w - 40.0;
            width.set(std::min(w, widest + 41.0));
            height.set(std::max(metric::touchTarget(), 19.0 * (double)lines.size() + 24.0));
        }
        double rise() const { return 16.0 * (1.0 - mIn.value()); }
        const std::string &words() const { return mWords; }
        bool up() const { return mSerial != 0; }
        void advance(double nowMs) override
        {
            if ((mSerial != 0) != mUp)
            {
                mUp = mSerial != 0;
                mIn.animateTo(mUp ? 1.0 : 0.0, mUp ? motion::move() : motion::fade(), mUp ? artboard::Easing::EaseOutCubic : artboard::Easing::EaseInCubic, nowMs);
                opacity.animateTo(mUp ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
            }
            mIn.update(nowMs);
            mText.advance(nowMs);
            Pressable::advance(nowMs);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const artboard::Rect b = localBounds();
            fillRounded(t, b, radius::chip(), surface::toast());
            if (mError) fillRounded(t, {8.0, 12.0, 4.0, b.h - 24.0}, 2.0, palette::destructive());
            mText.paint([&](const std::string &s, double a) {
                const auto &lines = linesOf(s, mInner, type::label());
                double y = (b.h - 19.0 * (double)lines.size()) * 0.5 + 9.5;
                for (const std::string &l : lines) { drawLabel(t, l, 20.0, y, mInner + 1.0, type::label(), font::sans(), palette::whiteAlpha(a)); y += 19.0; }
            });
        }

    private:
        FadeText mText;
        std::string mWords;
        unsigned mSerial = 0;
        bool mError = false, mUp = false;
        double mInner = 100;
        artboard::Property mIn{0.0};
    };

    /** The page behind everything. It measures what a frame costs, and draws only when there is something to draw:
     *  the SDK draws for 700 ms after every invalidate(), so with a picture 25 times a second it would draw all the
     *  time. The buffer keeps what was drawn, so a frame in which nothing changed costs nothing here (R-CAM-4). */
    class Root : public artboard::Segment
    {
    public:
        double insetTop = 0, side = 0, bar = metric::topBar();
        bool touched = false;
        /** Something travels, or may: draw every frame for a while. */
        void wake(double nowMs) { mUntil = std::max(mUntil, nowMs + 700.0); }
        /** Draw one frame. */
        void once() { mOnce = true; }
        mutable unsigned skipped = 0;
        mutable double costMs = 0, worstMs = 0;
        mutable unsigned drawn = 0;
        void onGesture(const artboard::Gesture &g) override
        {
            using T = artboard::Gesture::Type;
            if (g.type == T::Down) touched = true;
            wake(feed::steadyMs());
            artboard::Segment::onGesture(g);
            if (g.type == T::Up || g.type == T::Drop) touched = false;
        }
        void render(artboard::IRenderTarget &t, const artboard::Transform &parent) const override
        {
            const double from = feed::steadyMs();
            mDrew = mOnce || touched || from < mUntil || !sameBuffer(t);
            if (!mDrew) { ++skipped; return; }
            mOnce = false;
            artboard::Segment::render(t, parent);
            const double ms = feed::steadyMs() - from;
            costMs += ms;
            worstMs = std::max(worstMs, ms);
            ++drawn;
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            fillRounded(t, localBounds(), 0, surface::appBackground());
            drawLabel(t, "Camera", side, insetTop + bar * 0.5, 160.0, type::title(), font::sansMedium(), palette::foreground());
        }

    private:
        /** A new buffer is empty, whatever stood in the one before. */
        static bool sameBuffer(artboard::IRenderTarget &t)
        {
            static cairo_user_data_key_t mine;
            auto *cairo = dynamic_cast<artboard::CairoTarget *>(&t);
            if (!cairo) return false;
            cairo_surface_t *s = cairo_get_target(cairo->context());
            if (cairo_surface_get_user_data(s, &mine)) return true;
            cairo_surface_set_user_data(s, &mine, &mine, nullptr);
            return false;
        }
        double mUntil = 0;
        mutable bool mOnce = true, mDrew = false;
    };

    using Feed = feed::ServiceFeed<CameraModel>;
}

class CameraApp : public app::App
{
public:
    void create(app::Context &ctx) override
    {
        if (const char *f = std::getenv("SYNOS_CAMERA_TRACE")) mTracePath = f;
        mRoot = std::make_shared<Root>();

        mLivePage = group();
        mPicture = std::make_shared<LivePicture>();
        mModes = std::make_shared<ChoiceControl>();
        mModes->onPick = [this](const std::string &v) { on([&](CameraModel &m) { m.setMode(v == "photo" ? Mode::Photo : v == "raw" ? Mode::Raw : Mode::Video); }); };
        mRecord = std::make_shared<RecordButton>();
        mRecord->onTap = [this] {
            if (mLive.mode == Mode::Photo && !mLive.recording) mPicture->flash();
            on([](CameraModel &m) { m.press(); });
        };
        mMarker = std::make_shared<TakeButton>("marker", "Marker");
        mMarker->opacity.set(0.0);
        mMarker->onTap = [this] { on([](CameraModel &m) { m.marker(); }); };
        mStats = std::make_shared<Stats>();
        mPanelTabs = std::make_shared<parts::Tabs>(std::vector<std::string>{"Settings", "Look", "Monitor"});
        mPanelTabs->onSelect = [this](int i) { mPanelWanted = i; on([](CameraModel &m) { m.refresh(); }); };
        for (auto &s : std::initializer_list<std::shared_ptr<artboard::Segment>>{mPicture, mModes, mRecord, mMarker, mStats, mPanelTabs}) mLivePage->addChild(s);
        for (int i = 0; i < kTabs; ++i)
        {
            mPanels[i] = std::make_shared<PanelView>();
            mPanels[i]->onPick = [this](const std::string &id, const std::string &v) { on([&](CameraModel &m) { m.pick(id, v); }); };
            mScrolls[i] = std::make_shared<TouchScroll>();
            mScrolls[i]->setContent(mPanels[i]);
            mScrolls[i]->opacity.set(i == 0 ? 1.0 : 0.0);
            mLivePage->addChild(mScrolls[i]);
        }

        mGalleryPage = group();
        mGalleryPage->opacity.set(0.0);
        mList = std::make_shared<GalleryList>();
        mList->onAct = [this](const std::string &take, const std::string &what, int job) { on([&](CameraModel &m) { m.act(take, what, job); }); };
        mGallery = std::make_shared<TouchScroll>();
        mGallery->setContent(mList);
        mGalleryPage->addChild(mGallery);
        mEmpty = std::make_shared<parts::Message>();
        mEmpty->set("No takes yet", "What you photograph or record is kept here, every version of it together.");
        mEmpty->opacity.set(0.0);
        mGalleryPage->addChild(mEmpty);
        mHeld = std::make_shared<TakeButton>("held", "Jobs are held. Let them go on");
        mHeld->opacity.set(0.0);
        mHeld->onTap = [this] { on([](CameraModel &m) { m.releaseJobs(); }); };
        mGalleryPage->addChild(mHeld);

        mAbsent = std::make_shared<parts::Message>();
        mAbsent->opacity.set(0.0);
        mRoot->addChild(mAbsent);
        mTabs = std::make_shared<parts::Tabs>(std::vector<std::string>{"Live", "Gallery"});
        mTabs->onSelect = [this](int i) { mPageWanted = i; };
        mRoot->addChild(mTabs);
        mStrip = std::make_shared<Strip>();
        mStrip->opacity.set(0.0);
        mStrip->onTap = [this] { on([](CameraModel &m) { m.dismiss(); }); };
        mRoot->addChild(mStrip);

        mCtx = &ctx;
        mFeed = std::make_unique<Feed>(ctx, std::vector<std::string>{"video"});
    }
    artboard::Segment &root() override { return *mRoot; }

    void layout(app::Context &ctx) override
    {
        const double now = ctx.nowMs, w = ctx.width, h = ctx.height, touch = metric::touchTarget();
        // The design's three sizes: 10, 7 and 5 inch. On a low screen the four numbers stand on the picture.
        const bool low = h < metric::shortScreen(), narrow = h < 700.0;
        const double side = low ? 12.0 : 20.0, gap = low ? 10.0 : 16.0, bar = low ? 52.0 : metric::topBar(), panelW = low ? 248.0 : w <= 1100.0 ? 280.0 : 320.0;
        const double top = ctx.insetTop + bar, bottom = h - ctx.insetBottom, left = w - side - panelW;

        const unsigned revision = mFeed->model().revision(), ticks = mFeed->model().ticks();
        const bool page = mPageWanted == 1;
        const std::string size = std::to_string(w) + "x" + std::to_string(h);
        const bool turned = revision != mSeen || mRoot->touched != mTouched || size != mSize || mList->again();
        if (turned || ctx.keyboard != mKeyboard || kit::InputFocus::get().field) mRoot->wake(now);
        if (ticks != mTicks) mRoot->once();
        if (turned || ticks != mTicks) read(ctx, now, narrow, panelW, side);
        mKeyboard = ctx.keyboard;
        mTouched = mRoot->touched;
        mSize = size;

        mRoot->insetTop = ctx.insetTop;
        mRoot->side = side + 4.0;
        mRoot->bar = bar;
        put(*mTabs, w - side - 121.0, ctx.insetTop + (bar - touch) * 0.5, 137.0, touch);  // the last word ends at the margin
        for (auto &p : {mLivePage, mGalleryPage}) put(*p, 0, 0, w, h);
        put(*mAbsent, 0, top, w, bottom - top);

        // ── the live page ──
        put(*mPicture, side, top, left - gap - side, bottom - top);
        double y = top;
        put(*mModes, left, y, panelW, touch);
        y += touch + 12.0;
        const double recordH = low ? 56.0 : 64.0, room = mMarker->wide() + 12.0, k = mMarker->opacity.value();
        put(*mRecord, left, y, panelW - (room + 8.0) * k, recordH);
        put(*mMarker, w - side - room, y + (recordH - touch) * 0.5, room, touch);
        y += recordH + 12.0;
        mStats->visible = !narrow;
        if (!narrow) { put(*mStats, left, y, panelW, 148.0); y += 148.0 + 12.0; }
        put(*mPanelTabs, left - 4.0, y, panelW + 8.0, touch);
        y += touch + (low ? 4.0 : 8.0);
        for (int i = 0; i < kTabs; ++i)
        {
            put(*mScrolls[i], left, y, panelW, bottom - y);
            mScrolls[i]->setContentHeight(mPanels[i]->height.value());
        }

        // ── the gallery ──
        if (mHeldOn != mHeldWas)  // the list makes room by travelling
        {
            mHeldWas = mHeldOn;
            mHeldRoom.animateTo(mHeldOn ? touch + 8.0 : 0.0, look::reflow(), artboard::Easing::EaseInOutCubic, now);
        }
        mHeldRoom.update(now);
        const double listW = std::min(w - 2 * side, 840.0), heldH = mHeldRoom.value();
        put(*mHeld, side, top, mHeld->wide(), touch);
        put(*mGallery, side, top + heldH, listW + 6.0, bottom - top - heldH);
        put(*mEmpty, 0, top, w, bottom - top);
        mGallery->setContentHeight(mList->place(mGallery->offset(), mGallery->offset() + mGallery->height.value()));

        put(*mStrip, 0, 0, mStrip->width.value(), mStrip->height.value());
        const double middle = page ? w * 0.5 : side + (left - gap - side) * 0.5;
        mStrip->x.set(std::max(side, middle - mStrip->width.value() * 0.5));
        mStrip->y.set(bottom - (page ? 16.0 : 48.0) - mStrip->height.value()  // above the words on the picture
                      + mStrip->rise());

        fades(now);

        const bool looking = !page && mReady && mLivePage->opacity.value() > 0.0;
        if (looking) pump(ctx);
        if (looking != mLooking) ctx.wakeEvery((mLooking = looking) ? kLookMs : Feed::kBeatMs);
        for (auto &p : mPanels) p->levels(mPicture->audio());
        bool moving = page && (mGallery->moving() || mList->busy());
        for (auto &s : mScrolls) moving = moving || (!page && s->moving());
        if (moving) mRoot->wake(now);
        if (moving != mMoving) ctx.setContinuous(mMoving = moving);
        if (!mTracePath.empty() && now - mTracedAt > 60.0) trace(now);
    }

    /** Nothing is drawn for this: has the service said something, is there a new picture? */
    void tick(app::Context &ctx) override
    {
        mFeed->tick();
        if (!mLooking) return;
        pump(ctx);
        // No picture, but the clock of a take runs on.
        if (mFeed->model().ticks() != mTicks) ctx.invalidate();
    }
    void paused() override
    {
        // The picture is not looked at: nothing asks for frames, and the source closes by itself (R-CAM-4).
        if (!mFeed) return;
        mLooking = false;
        mCtx->wakeEvery(Feed::kBeatMs);
        on([](CameraModel &m) { m.front(CameraModel::Front::Nothing); });
    }
    void resumed() override
    {
        mRoot->wake(feed::steadyMs());
        if (mFeed) on([&](CameraModel &m) { m.front(front()); });
    }
    bool back() override
    {
        if (mPageWanted == 0) return false;
        mPageWanted = 0;
        mTabs->select(0);
        return true;
    }
    void answered(const std::string &name, const std::string &answer) override { on([&](CameraModel &m) { m.answered(name, answer); }); }
    void answeredText(const std::string &name, const std::string &text) override { on([&](CameraModel &m) { m.answeredText(name, text); }); }
    void shellEvent(const std::string &line) override
    {
        svc::Event e;
        if (!svc::parseRecord(line, e) || e.name != "app.page") return;
        const std::string p = e.text("page");
        if (p != "live" && p != "gallery") return;
        mPageWanted = p == "gallery";
        mTabs->select(mPageWanted);
    }

private:
    static std::shared_ptr<artboard::Segment> plain() { auto s = std::make_shared<artboard::Segment>(); s->inputTransparent = true; return s; }
    std::shared_ptr<artboard::Segment> group() { auto s = plain(); mRoot->addChild(s); return s; }
    static void put(artboard::Segment &s, double x, double y, double w, double h) { s.x.set(x); s.y.set(y); s.width.set(w); s.height.set(h); }
    template <class F> void on(F &&f) { mFeed->with([&](CameraModel &m) { f(m); }); }

    CameraModel::Front front() const { return mPageWanted ? CameraModel::Front::Gallery : CameraModel::Front::Live; }
    void pump(app::Context &ctx)
    {
        const LivePicture::Pumped got = mPicture->pump(ctx.nowMs);
        if (got == LivePicture::Pumped::Nothing) return;
        if (got == LivePicture::Pumped::Turned) mRoot->wake(ctx.nowMs); else mRoot->once();
        ctx.invalidate();
    }
    /** The model's page into the views. */
    void read(app::Context &ctx, double now, bool narrow, double panelW, double side)
    {
        std::vector<Row> rows[kTabs];
        std::vector<Take> takes;
        std::vector<std::string> toasts;
        Notice strip;
        app::Context::Question q;
        bool ask = false, held = false, recording = false;
        CameraModel::Service service = CameraModel::Service::Unknown;
        const bool gallery = mPageWanted == 1 || mGalleryPage->opacity.value() > 0;
        mFeed->with([&](CameraModel &m) {
            mSeen = m.revision();
            mTicks = m.ticks();
            service = m.service();
            mLive = m.live();
            for (int i = 0; i < kTabs; ++i) rows[i] = m.panel((Tab)i);
            if (gallery) takes = m.gallery();
            toasts = m.toasts();
            strip = m.strip();
            held = m.jobsHeld();
            recording = m.recording();
            ask = m.question(q);
        });
        const bool loose = !mRoot->touched;
        mKnown = service != CameraModel::Service::Unknown;
        mReady = service == CameraModel::Service::Ready;
        if (service == CameraModel::Service::Absent) mAbsent->set("The video service is not running", "The camera and the gallery fill by themselves when synos-video starts.");
        for (const std::string &t : toasts) ctx.toast(t);
        if (ask) ctx.ask(q);
        mPicture->narrow = narrow;
        mStrip->show(strip, std::min(560.0, ctx.width - 2 * side - (mPageWanted == 1 ? 0.0 : panelW + 32.0)));
        if (!mReady) return;

        mPicture->show(mLive);
        Row modes;
        modes.options = {{"photo", "Photo", !mLive.modeLocked}, {"video", "Video", !mLive.modeLocked}, {"raw", "Raw", !mLive.modeLocked}};
        modes.current = mLive.mode == Mode::Photo ? "photo" : mLive.mode == Mode::Raw ? "raw" : "video";
        for (Option &o : modes.options) if (o.value == modes.current) o.enabled = true;
        mModes->show(modes, mPlaced);
        // Beside the marker button the narrowest side has room for one word.
        mRecord->show(panelW < 260.0 && mLive.recording ? mLive.button.substr(0, mLive.button.find(' ')) : mLive.button, mLive.recording, mLive.buttonEnabled);
        mMarker->enabled = mLive.recording;
        for (int i = 0; i < 4; ++i) mStats->stats[i] = mLive.stats[i];
        for (int i = 0; i < kTabs; ++i) mPanels[i]->show(rows[i], panelW, loose, now);
        if (gallery)
        {
            mList->compact = narrow && ctx.height < metric::shortScreen();
            mList->show(takes, recording, std::min(ctx.width - 2 * side, 840.0), loose, now);
            mNoTakes = takes.empty();
        }
        mHeldOn = held;
        mPlaced = true;
    }

    /** One of two pages, one of three panels: out first, then in, so that two never shine through each other. */
    void fades(double now)
    {
        const auto turn = [&](artboard::Segment &s, bool on, int &was) {
            if ((int)on != was) s.opacity.animateTo(on ? 1.0 : 0.0, 140.0, artboard::Easing::EaseInOutSine, now);
            was = on;
            s.enabled = on;
        };
        if (mPageWanted != mPageRead)
        {
            mPageRead = mPageWanted;
            on([&](CameraModel &m) { m.front(front()); m.refresh(); });
            mSeen = ~0u;  // the gallery is read only while it is seen
        }
        const bool live = mReady && mPageWanted == 0, gallery = mReady && mPageWanted == 1;
        turn(*mLivePage, live && mGalleryPage->isFadedOut() && mAbsent->isFadedOut(), mWas[0]);
        turn(*mGalleryPage, gallery && mLivePage->isFadedOut() && mAbsent->isFadedOut(), mWas[1]);
        turn(*mAbsent, mKnown && !mReady && mLivePage->isFadedOut() && mGalleryPage->isFadedOut(), mWas[2]);
        turn(*mEmpty, mNoTakes, mWas[3]);
        turn(*mGallery, !mNoTakes, mWas[4]);
        turn(*mHeld, mHeldOn, mWas[5]);
        turn(*mMarker, mLive.recording, mWas[6]);
        for (int i = 0; i < kTabs; ++i)
        {
            bool clear = true;
            for (int k = 0; k < kTabs; ++k) if (k != i) clear = clear && mScrolls[k]->isFadedOut();
            turn(*mScrolls[i], i == mPanelWanted && clear, mWas[7 + i]);
        }
    }

    void trace(double now)
    {
        mTracedAt = now;
        std::ostringstream o;
        const auto line = [&](const char *id, const artboard::Segment &s, const std::string &value) {
            const artboard::Transform t = s.worldTransform();
            o << "control id=" << id << " value=" << svc::quoteValue(value) << " x=" << std::lround(t.e) << " y=" << std::lround(t.f) << " w=" << std::lround(s.width.value()) << " h=" << std::lround(s.height.value())
              << " enabled=" << (s.enabled && !s.isFadedOut() ? "true" : "false") << "\n";
        };
        const auto scroll = [&](const char *id, const TouchScroll &s) {
            line(id, s, std::to_string(std::lround(s.offset())));
        };
        o << "page " << (!mReady ? "absent" : mPageWanted ? "gallery" : "live") << "\n";
        line("tabs", *mTabs, "");
        line("strip", *mStrip, mStrip->up() ? mStrip->words() : "");
        if (mReady && mPageWanted == 0)
        {
            const artboard::Rect p = mPicture->pictureRect();
            o << "picture x=" << mPicture->x.value() + p.x << " y=" << mPicture->y.value() + p.y << " w=" << p.w << " h=" << p.h << " frames=" << mPicture->frames() << " tally=" << mPicture->tallyAmount() << "\n";
            line("modes", *mModes, mLive.mode == Mode::Photo ? "photo" : mLive.mode == Mode::Raw ? "raw" : "video");
            line("record", *mRecord, mLive.button);
            line("marker", *mMarker, "");
            line("paneltabs", *mPanelTabs, std::to_string(mPanelWanted));
            scroll("scroll", *mScrolls[mPanelWanted]);
            // Inside a scroller, places are the content's own: a test adds the scroller's and takes its value off.
            for (const auto &r : mPanels[mPanelWanted]->rows()) r->trace(o, "panel");
        }
        if (mReady && mPageWanted == 1)
        {
            line("held", *mHeld, "");
            scroll("scroll", *mGallery);
            for (const auto &r : mList->rows()) r->trace(o);
        }
        if (mRoot->drawn)
            o << "cost frames=" << mRoot->drawn << " mean_ms=" << mRoot->costMs / mRoot->drawn << " worst_ms=" << mRoot->worstMs << " skipped=" << mRoot->skipped << "\n";
        std::ofstream(mTracePath + ".new") << o.str();
        std::rename((mTracePath + ".new").c_str(), mTracePath.c_str());
        if (now - mCostFrom > 2000.0) { mCostFrom = now; mRoot->costMs = mRoot->worstMs = 0; mRoot->drawn = mRoot->skipped = 0; }
    }

    std::shared_ptr<Root> mRoot;
    std::shared_ptr<artboard::Segment> mLivePage, mGalleryPage;
    std::shared_ptr<LivePicture> mPicture;
    std::shared_ptr<ChoiceControl> mModes;
    std::shared_ptr<RecordButton> mRecord;
    std::shared_ptr<TakeButton> mMarker, mHeld;
    std::shared_ptr<Stats> mStats;
    std::shared_ptr<parts::Tabs> mTabs, mPanelTabs;
    std::shared_ptr<PanelView> mPanels[kTabs];
    std::shared_ptr<TouchScroll> mScrolls[kTabs], mGallery;
    std::shared_ptr<GalleryList> mList;
    std::shared_ptr<parts::Message> mAbsent, mEmpty;
    std::shared_ptr<Strip> mStrip;
    app::Context *mCtx = nullptr;
    std::unique_ptr<Feed> mFeed;
    Live mLive;
    static constexpr double kLookMs = 8.0;
    unsigned mSeen = ~0u, mTicks = 0;
    int mPageWanted = 0, mPageRead = -1, mPanelWanted = 0, mWas[10] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    bool mReady = false, mKnown = false, mPlaced = false, mTouched = false, mMoving = false, mLooking = false, mNoTakes = false, mHeldOn = false, mHeldWas = false;
    artboard::Property mHeldRoom{0.0};
    std::string mSize, mTracePath;
    double mKeyboard = 0, mTracedAt = 0, mCostFrom = 0;
};

int main()
{
    CameraApp app;
    return app::run(app, "synos.camera");
}
