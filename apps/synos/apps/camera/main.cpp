/*
 *  synos.camera — photo, video and raw, and the gallery of takes (REQUIREMENTS.md).
 *
 *  A thin view over CameraModel: it draws the model's page and turns a touch into one of its calls. The service is
 *  heard in tick() and nothing here waits for it (R-CAM-16); the picture comes through shared memory.
 *
 *  The live picture is the whole page and everything else floats on it. What is seen in which state, and where, is
 *  model/Screen.h; here the views are only taken there, by a move and a fade.
 *
 *  SYNOS_CAMERA_TRACE=<file>: where each control stands and what the page says, for a test (R-CAM-17).
 */
#include "view/Glass.h"
#include "view/LivePicture.h"
#include "view/PlayBar.h"
#include <fstream>
#include <sstream>

using namespace arstro;
using namespace arstro::camera;

namespace
{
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
            height.set(std::max(look::press(), 19.0 * (double)lines.size() + 24.0));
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
        bool touched = false;
        bool covered = false;  // the picture is over all of it: nothing to paint underneath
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
            if (!covered) fillRounded(t, localBounds(), 0, surface::appBackground());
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

        mPage = std::make_shared<artboard::Segment>();
        mPage->inputTransparent = true;
        mPage->opacity.set(0.0);
        mRoot->addChild(mPage);
        mPicture = std::make_shared<LivePicture>();
        mPicture->onTouch = [this](double x, double y) { touched(x, y); };
        mPage->addChild(mPicture);
        mShade = std::make_shared<TopShade>();
        mPage->addChild(mShade);
        mTally = std::make_shared<TallyFrame>();
        mPage->addChild(mTally);

        mScope[0] = std::make_shared<Scope>(Scope::Kind::Histogram, mPicture->scopes());
        mScope[1] = std::make_shared<Scope>(Scope::Kind::Waveform, mPicture->scopes());
        mSource = std::make_shared<GlassPill>();
        mTake = std::make_shared<GlassPill>();
        mRoom = std::make_shared<GlassPill>();
        mLook = std::make_shared<GlassPill>();
        mTake->dot = true;
        const auto opens = [&](const icons::IconPath &icon, Sheet s) {
            auto b = std::make_shared<GlassButton>(icon);
            b->onTap = [this, s] { open(s); };
            return b;
        };
        auto look = opens(icons::kCamLook, Sheet::Look), monitor = opens(icons::kCamMonitor, Sheet::Monitor), settings = opens(icons::kCamSettings, Sheet::Settings);
        mFitButton = std::make_shared<GlassButton>(icons::kCamWhole);
        mFitButton->onTap = [this] { mFit.toggle(); };
        mModes = std::make_shared<ModeColumn>();
        mModes->onPick = [this](int i) { on([&](CameraModel &m) { m.setMode((Mode)i); }); };
        mShutter = std::make_shared<Shutter>();
        mShutter->onTap = [this] {
            if (mLive.mode == Mode::Photo && !mLive.recording) mPicture->flash();
            else if (!mLive.recording) mSheet = Sheet::None;  // a take begins with the picture free
            on([](CameraModel &m) { m.press(); });
        };
        mThumb = std::make_shared<GalleryButton>();
        mThumb->onTap = [this] { open(Sheet::Gallery); };
        mMarker = std::make_shared<GlassWord>("Marker");
        mMarker->onTap = [this] { on([](CameraModel &m) { m.marker(); }); };

        // In the order they are painted; the sheets come over all of them, and what the service refuses over the sheets.
        stand(Part::Histogram, mScope[0]);
        stand(Part::Waveform, mScope[1]);
        stand(Part::Sound, std::make_shared<Meters>(mPicture->scopes()));
        stand(Part::Legend, std::make_shared<Legend>());
        stand(Part::LookWords, mLook);
        stand(Part::Source, mSource);
        stand(Part::Room, mRoom);
        stand(Part::Look, look);
        stand(Part::Monitor, monitor);
        stand(Part::Settings, settings);
        stand(Part::Fit, mFitButton);
        stand(Part::Photo, mModes);  // the three are one view
        stand(Part::Gallery, mThumb);
        stand(Part::Marker, mMarker);
        stand(Part::Take, mTake);
        stand(Part::Record, mShutter);

        // the player's (R-CAM-29)
        const auto button = [&](Part p, const icons::IconPath &icon, std::function<void()> tap) {
            auto b = std::make_shared<GlassButton>(icon);
            b->onTap = std::move(tap);
            stand(p, b);
            return b;
        };
        button(Part::Back, icons::kCamBack, [this] { on([](CameraModel &m) { m.playStop(); }); });
        mPlayButton = button(Part::Play, icons::kCamPause, [this] { on([](CameraModel &m) { m.playOrPause(); }); });
        button(Part::StepBack, icons::kCamStepBack, [this] { on([](CameraModel &m) { m.step(-1); }); });
        button(Part::StepOn, icons::kCamStepOn, [this] { on([](CameraModel &m) { m.step(1); }); });
        mBar = std::make_shared<PlayBar>();
        mBar->onScrub = [this](CameraModel::Scrub phase, double s) { on([&](CameraModel &m) { m.scrub(phase, s); }); };
        stand(Part::Bar, mBar);
        mTitle = std::make_shared<GlassPill>();
        stand(Part::Title, mTitle);
        mPlayNote = std::make_shared<GlassPill>();
        stand(Part::Note, mPlayNote);
        mVersion = std::make_shared<GlassWord>("");
        mVersion->onTap = [this] { on([&](CameraModel &m) { m.askVersion(mBar->seconds()); }); };
        stand(Part::Version, mVersion);

        static const char *const names[kSheets] = {"Look", "Monitor", "Settings", "Gallery"};
        for (int i = 0; i < kSheets; ++i)
        {
            mSheets[i] = std::make_shared<SheetView>(names[i]);
            mPage->addChild(mSheets[i]);
            if (i == 3) break;
            mPanels[i] = std::make_shared<PanelView>();
            mPanels[i]->onPick = [this](const std::string &id, const std::string &v) { on([&](CameraModel &m) { m.pick(id, v); }); };
            mSheets[i]->add(mPanels[i]);
        }
        mList = std::make_shared<GalleryList>();
        mList->onAct = [this](const std::string &take, const std::string &what, int job) { on([&](CameraModel &m) { m.act(take, what, job); }); };
        mSheets[3]->add(mList);
        mEmpty = std::make_shared<parts::Message>();
        mEmpty->set("No takes yet", "What you photograph or record is kept here, every version of it together.");
        mEmpty->opacity.set(0.0);
        mSheets[3]->add(mEmpty);
        mHeld = std::make_shared<TakeButton>("held", "Jobs are held. Let them go on");
        mHeld->opacity.set(0.0);
        mHeld->onTap = [this] { on([](CameraModel &m) { m.releaseJobs(); }); };
        mSheets[3]->add(mHeld);

        mAbsent = std::make_shared<parts::Message>();
        mAbsent->opacity.set(0.0);
        mRoot->addChild(mAbsent);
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
        const double now = ctx.nowMs, w = ctx.width, h = ctx.height;
        mScreen.w = w;
        mScreen.h = h;
        mScreen.top = ctx.insetTop;
        mScreen.bottom = ctx.insetBottom;
        const bool played = mPlay.on;
        const double pad = measure::sheetPad(mScreen), inner = measure::sheet(mScreen) - 2 * pad;

        const unsigned revision = mFeed->model().revision(), ticks = mFeed->model().ticks();
        const std::string size = std::to_string(w) + "x" + std::to_string(h);
        const bool turned = revision != mSeen || mRoot->touched != mTouched || size != mSize || mList->again() || mSheet != mSheetRead;
        if (turned || ctx.keyboard != mKeyboard || kit::InputFocus::get().field) mRoot->wake(now);
        if (ticks != mTicks) mRoot->once();
        if (mSheet != mSheetRead)
        {
            const bool gallery = (mSheet == Sheet::Gallery) != (mSheetRead == Sheet::Gallery);
            mSheetRead = mSheet;
            if (kit::InputFocus::get().field && mSheet == Sheet::None) static_cast<kit::TextField *>(kit::InputFocus::get().field)->blur();
            on([&](CameraModel &m) { if (gallery) m.front(front()); m.refresh(); });
        }
        if (turned || ticks != mTicks) read(ctx, now, inner);
        if (played != mPlay.on) mScreen.clean = false;  // the player begins and ends with its controls
        mKeyboard = ctx.keyboard;
        mTouched = mRoot->touched;
        mSize = size;

        // ── the picture, and what floats on it ──
        put(*mPage, 0, 0, w, h);
        put(*mPicture, 0, 0, w, h);
        put(*mShade, 0, 0, w, ctx.insetTop + 14.0);
        put(*mTally, 0, 0, w, h);
        put(*mAbsent, 0, ctx.insetTop, w, h - ctx.insetTop - ctx.insetBottom);
        mFit.mode(mLive.mode);
        mPicture->setFit(mPlay.on ? Fit::Whole : mFit.now());
        mPicture->setPlaying(mPlay.on, mPlay.state == "loading");
        mFitButton->setIcon(mFit.now() == Fit::Fill ? icons::kCamWhole : icons::kCamFill);  // what a touch would give
        placeAll(now);
        mTally->amount = mPicture->tallyAmount();
        mPicture->wordsFrom = mPlan.left;
        mPicture->wordsTo = mPlan.right;
        mTake->dotAlpha = mLive.recording ? blink(now - mTakeAt) : 1.0;
        mScope[1]->wave = mPicture->wave();

        // ── the sheets ──
        for (int i = 0; i < kSheets; ++i)
        {
            SheetView &s = *mSheets[i];
            const bool mine = !mPlay.on && (int)mSheet == i + 1;  // under the player it waits
            bool clear = true;  // two sheets never shine through each other
            for (int k = 0; k < kSheets; ++k) clear = clear && (k == i || mSheets[k]->isFadedOut());
            if (!mine || clear) s.setOpen(mine, now);
            const double head = s.head(inner), view = h - ctx.insetTop;
            double rows = 0;
            if (i < 3)
            {
                mPanels[i]->y.set(head);
                rows = mPanels[i]->height.value();
            }
            else
            {
                if (mHeldOn != mHeldWas)  // the list makes room by travelling
                {
                    mHeldWas = mHeldOn;
                    mHeldRoom.animateTo(mHeldOn ? look::press() + 8.0 : 0.0, look::reflow(), artboard::Easing::EaseInOutCubic, now);
                }
                mHeldRoom.update(now);
                const double room = mHeldRoom.value(), from = s.scroller().offset() - head - room;
                put(*mHeld, 0, head, std::min(inner, mHeld->wide()), look::press());
                mList->y.set(head + room);
                rows = room + mList->place(from, from + view);
                put(*mEmpty, 0, head, inner, 220.0);
                if (mNoTakes) rows = 220.0;
            }
            s.arrange(measure::sheet(mScreen), h, ctx.insetTop, ctx.insetBottom, pad, head + rows);
        }

        // ── what the service refused ──
        const double free = mPlan.right - mPlan.left;
        put(*mStrip, mPlan.left + std::max(0.0, free - mStrip->width.value()) * 0.5, mPlan.under - mStrip->rise(), mStrip->width.value(), mStrip->height.value());

        fades(now);
        mRoot->covered = mPicture->covers() && mPage->opacity.value() >= 1.0;

        const bool looking = mReady && mPage->opacity.value() > 0.0;
        if (looking) pump(ctx);
        if (looking != mLooking) ctx.wakeEvery((mLooking = looking) ? kLookMs : Feed::kBeatMs);
        mPanels[2]->levels(mPicture->scopes().audioPeak);
        bool moving = !mPlay.on && mSheet == Sheet::Gallery && mList->busy();
        for (auto &s : mSheets) moving = moving || (s->open() && s->scroller().moving());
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
        on([](CameraModel &m) { m.hush(); m.front(CameraModel::Front::Nothing); });
    }
    void resumed() override
    {
        mRoot->wake(feed::steadyMs());
        if (mFeed) on([&](CameraModel &m) { m.front(front()); });
    }
    bool back() override
    {
        if (mPlay.on) { on([](CameraModel &m) { m.playStop(); }); return true; }
        if (mSheet == Sheet::None) return false;
        mSheet = Sheet::None;
        return true;
    }
    void answered(const std::string &name, const std::string &answer) override { on([&](CameraModel &m) { m.answered(name, answer); }); }
    void answeredText(const std::string &name, const std::string &text) override { on([&](CameraModel &m) { m.answeredText(name, text); }); }
    void shellEvent(const std::string &line) override
    {
        svc::Event e;
        if (!svc::parseRecord(line, e) || e.name != "app.page") return;
        const std::string p = e.text("page");
        if (p == "gallery") open(Sheet::Gallery);
        if (p == "live") mSheet = Sheet::None;
    }

private:
    static void put(artboard::Segment &s, double x, double y, double w, double h) { s.x.set(x); s.y.set(y); s.width.set(w); s.height.set(h); }
    template <class F> void on(F &&f) { mFeed->with([&](CameraModel &m) { f(m); }); }
    void stand(Part p, std::shared_ptr<artboard::Segment> s)
    {
        s->opacity.set(0.0);
        mPage->addChild(s);
        mFloat[(int)p].view = std::move(s);
    }

    void open(Sheet s) { mSheet = s; mScreen.clean = false; }
    void touched(double x, double y)
    {
        mScreen.sheet = mPlay.on ? Sheet::None : mSheet;
        switch (tapOnPicture(mScreen, mPlan, x, y))
        {
        case Tap::CloseSheet: mSheet = Sheet::None; break;
        case Tap::Hide: mScreen.clean = true; break;
        case Tap::Show: mScreen.clean = false; break;
        case Tap::Nothing: break;
        }
    }

    CameraModel::Front front() const { return mSheet == Sheet::Gallery ? CameraModel::Front::Gallery : CameraModel::Front::Live; }
    void pump(app::Context &ctx)
    {
        const LivePicture::Pumped got = mPicture->pump(ctx.nowMs);
        if (got == LivePicture::Pumped::Nothing) return;
        if (got == LivePicture::Pumped::Turned) mRoot->wake(ctx.nowMs); else mRoot->once();
        ctx.invalidate();
    }

    /** The words on the page, and then everything to its place: a part that is seen travels, one that is not is just there. */
    void placeAll(double now)
    {
        const Live &l = mLive;
        const bool taking = l.recording || l.finishing;
        const GlassPill::Words source[2] = {{l.source, l.format, false, false}, {l.source, "", false, false}};
        const std::string lost = l.dropped + " dropped";
        const bool warn = l.dropped != "0" && !l.dropped.empty();
        const std::string dot = " \xC2\xB7 ";
        const GlassPill::Words room[3] = {{l.room, "left" + dot + lost + (l.dataRate.empty() ? "" : dot + l.dataRate), true, warn}, {l.room, "left" + dot + lost, true, warn}, {l.room, lost, true, warn}};
        if (l.finishing && !l.recording) mTakeWords = {l.button, "", false, false};
        else if (l.recording) mTakeWords = {l.elapsed, l.clock, true, false};  // it keeps the last ones while it fades
        const GlassPill::Words looks{"", l.look, false, false};
        mScreen.recording = l.recording;
        mScreen.finishing = l.finishing;
        mScreen.sheet = mPlay.on ? Sheet::None : mSheet;
        mScreen.player = mPlay.on;
        if (mPlay.on)  // else the words stay as they are while they fade
        {
            const bool loading = mPlay.state == "loading";
            const GlassPill::Words title{mPlay.take, "", false, false}, note{"", mPlay.note, false, true};
            mTitle->show(title);
            if (!mPlay.note.empty()) mPlayNote->show(note);
            if (!mPlay.version.empty()) mVersion->setLabel(mPlay.version);
            mScreen.photo = mPlay.photo;
            mScreen.title = GlassPill::measure(title);
            mScreen.note = mPlay.note.empty() ? 0.0 : GlassPill::measure(note);
            mScreen.version = mPlay.choice && !mPlay.version.empty() ? mVersion->wide() : 0.0;
            if (!loading) mPlayButton->setIcon(mPlay.runs() ? icons::kCamPause : icons::kCamPlay);
            const int64_t last = std::max<int64_t>(0, mPlay.frames - 1), seen = mPicture->seen();
            mBar->show(loading || seen > last ? 0.0 : mPlay.seconds(seen), mPlay.seconds(last), mPlay.seconds(1), now);
        }
        mScreen.histogram = l.histogram;
        mScreen.waveform = l.waveform;
        mScreen.sound = l.sound;
        mScreen.look = !l.look.empty();
        mScreen.legend = l.overlay == "false_color";
        for (int i = 0; i < 2; ++i) mScreen.source[i] = GlassPill::measure(source[i]);
        for (int i = 0; i < 3; ++i) mScreen.room[i] = GlassPill::measure(room[i]);
        mScreen.take = GlassPill::measure(mTakeWords, true);
        if (!l.look.empty()) { mScreen.lookWords = GlassPill::measure(looks); mLook->show(looks); }
        mScreen.marker = mMarker->wide();
        mPlan = place(mScreen);
        if (mPlan[Part::Source].shown) mSource->show(source[mPlan.sourceForm]);
        mRoom->show(room[mPlan.roomForm]);
        mTake->show(mTakeWords);
        if (l.recording != mTaking) { mTaking = l.recording; if (mTaking) mTakeAt = now; }
        mModes->show((int)l.mode);
        mModes->locked = taking;
        mShutter->show(l.recording, l.mode == Mode::Photo, l.buttonEnabled);
        mThumb->show(l.thumb);

        for (int i = 0; i < kParts; ++i)
        {
            Float &f = mFloat[i];
            if (!f.view) continue;
            Place p = mPlan.at[i];
            if (i == (int)Part::Photo) p.r = {p.r.x - 4.0, p.r.y - 4.0, p.r.w + 8.0, 3 * look::press() + 8.0};
            artboard::Segment &s = *f.view;
            const bool unseen = s.isFadedOut();
            const auto go = [&](artboard::Property &v, double &goal, double to) {
                if (unseen) v.set(to);
                else if (goal != to) v.animateTo(to, look::reflow(), artboard::Easing::EaseInOutCubic, now);
                goal = to;
            };
            if (p.shown || unseen)  // what leaves, leaves from where it is
            {
                go(s.x, f.x, p.r.x);
                go(s.y, f.y, p.r.y);
                go(s.width, f.w, p.r.w);
                s.height.set(p.r.h);
            }
            if (p.shown != f.shown) s.opacity.animateTo(p.shown ? 1.0 : 0.0, 220.0, artboard::Easing::EaseInOutSine, now);
            f.shown = p.shown;
            s.enabled = p.shown;
        }
    }

    /** The model's page into the views. */
    void read(app::Context &ctx, double now, double inner)
    {
        static const Tab tabs[3] = {Tab::Look, Tab::Monitor, Tab::Settings};
        std::vector<Row> rows[3];
        std::string about[3];
        std::vector<Take> takes;
        std::vector<std::string> toasts;
        Notice strip;
        app::Context::Question q;
        bool ask = false, held = false, recording = false;
        CameraModel::Service service = CameraModel::Service::Unknown;
        const bool gallery = mSheet == Sheet::Gallery || !mSheets[3]->isFadedOut();
        mFeed->with([&](CameraModel &m) {
            mSeen = m.revision();
            mTicks = m.ticks();
            service = m.service();
            mLive = m.live();
            mPlay = m.playing();
            for (int i = 0; i < 3; ++i) { rows[i] = m.panel(tabs[i]); about[i] = m.about(tabs[i]); }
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
        const double from = mSheet == Sheet::None ? mPlan.left : measure::sheet(mScreen) + 12.0;
        mStrip->show(strip, std::clamp(mPlan.right - from, 240.0, 560.0));
        if (!mReady) return;

        mPicture->show(mLive);
        for (int i = 0; i < 3; ++i)
        {
            mPanels[i]->show(rows[i], inner, loose, now);
            mSheets[i]->setAbout(about[i]);
        }
        if (gallery)
        {
            mList->show(takes, recording, inner, loose, now);
            mNoTakes = takes.empty();
        }
        mHeldOn = held;
    }

    void fades(double now)
    {
        const auto turn = [&](artboard::Segment &s, bool on, int &was) {
            if ((int)on != was) s.opacity.animateTo(on ? 1.0 : 0.0, 220.0, artboard::Easing::EaseInOutSine, now);
            was = on;
            s.enabled = on;
        };
        turn(*mPage, mReady && mAbsent->isFadedOut(), mWas[0]);
        turn(*mAbsent, mKnown && !mReady && mPage->isFadedOut(), mWas[1]);
        turn(*mEmpty, mNoTakes, mWas[2]);
        turn(*mList, !mNoTakes, mWas[3]);
        turn(*mHeld, mHeldOn, mWas[4]);
    }

    void trace(double now)
    {
        mTracedAt = now;
        std::ostringstream o;
        const auto line = [&](const char *id, const artboard::Rect &r, bool enabled, const std::string &value) {
            o << "control id=" << id << " value=" << svc::quoteValue(value) << " x=" << std::lround(r.x) << " y=" << std::lround(r.y) << " w=" << std::lround(r.w) << " h=" << std::lround(r.h)
              << " enabled=" << (enabled ? "true" : "false") << "\n";
        };
        const auto seen = [&](const artboard::Segment &s) {
            const artboard::Transform t = s.worldTransform();
            return artboard::Rect{t.e, t.f, s.width.value(), s.height.value()};
        };
        static const char *const sheets[] = {"none", "look", "monitor", "settings", "gallery"};
        o << "page " << (mReady ? "live" : "absent") << "\n";
        line("strip", seen(*mStrip), mStrip->up(), mStrip->up() ? mStrip->words() : "");
        if (mReady)
        {
            const artboard::Rect p = mPicture->pictureRect();
            o << "picture x=" << p.x << " y=" << p.y << " w=" << p.w << " h=" << p.h << " frames=" << mPicture->frames() << " tally=" << mPicture->tallyAmount() << " whole=" << mPicture->wholeAmount() << "\n";
            o << "screen sheet=" << sheets[(int)mSheet] << " clean=" << (mScreen.clean ? "true" : "false") << " fit=" << (mFit.now() == Fit::Fill ? "fill" : "whole")
              << " mode=" << (mLive.mode == Mode::Photo ? "photo" : mLive.mode == Mode::Raw ? "raw" : "video") << "\n";
            static const char *const names[kParts] = {"source", "take", "room", "look", "monitor", "settings", "fit", "photo", "video", "raw", "record", "gallery", "marker",
                                                      "histogram", "waveform", "sound", "lookwords", "legend", "sheet",
                                                      "back", "title", "version", "play", "stepback", "stepon", "bar", "note"};
            o << "player on=" << (mPlay.on ? "true" : "false") << " state=" << (mPlay.on ? mPlay.state : "off") << " take=" << svc::quoteValue(mPlay.take) << " version=" << svc::quoteValue(mPlay.version)
              << " frame=" << mPicture->seen() << " frames=" << mPlay.frames << "\n";
            const artboard::Rect track = mBar->track();
            o << "track x=" << std::lround(mPlan[Part::Bar].r.x + track.x) << " w=" << std::lround(track.w) << "\n";
            for (int i = 0; i < kParts; ++i)
            {
                const Place &at = mPlan.at[i];
                const Float &f = mFloat[i];
                const bool cell = i == (int)Part::Photo || i == (int)Part::Video || i == (int)Part::Raw;
                if (!f.view && !cell && i != (int)Part::Sheet) continue;
                const double alpha = cell ? mModes->opacity.value() : f.view ? f.view->opacity.value() : 1.0;
                const std::string value = i == (int)Part::Record ? mLive.button : i == (int)Part::Take ? mTake->words().strong + " " + mTake->words().quiet : i == (int)Part::Source ? mSource->words().strong + " " + mSource->words().quiet : i == (int)Part::Title ? mTitle->words().strong : i == (int)Part::Note ? mPlayNote->words().quiet
                                          : i == (int)Part::Room ? mRoom->words().strong + " " + mRoom->words().quiet : i == (int)Part::LookWords ? mLive.look : "";
                o << "seen id=" << names[i] << " alpha=" << alpha << "\n";
                line(names[i], at.r, at.press && alpha > 0.5 && (i != (int)Part::Record || mLive.buttonEnabled), value);
            }
            if (!mPlay.on && mSheet != Sheet::None && mSheets[(int)mSheet - 1]->open())
            {
                SheetView &s = *mSheets[(int)mSheet - 1];
                line("scroll", seen(s.scroller()), s.opacity.value() > 0.5, std::to_string(std::lround(s.scroller().offset())));
                // Inside a scroller, places are the content's own: a test adds the scroller's and takes its value off.
                if (mSheet != Sheet::Gallery) for (const auto &r : mPanels[(int)mSheet - 1]->rows()) r->trace(o, sheets[(int)mSheet]);
                else
                {
                    for (const auto &r : mList->rows()) r->trace(o);
                    const artboard::Rect b = seen(*mHeld);
                    if (!mHeld->isFadedOut()) o << "held page=gallery id=held x=" << std::lround(b.x) << " y=" << std::lround(b.y) << " w=" << std::lround(b.w) << " h=" << std::lround(b.h) << " enabled=true\n";
                }
            }
        }
        if (mRoot->drawn)
            o << "cost frames=" << mRoot->drawn << " mean_ms=" << mRoot->costMs / mRoot->drawn << " worst_ms=" << mRoot->worstMs << " skipped=" << mRoot->skipped << "\n";
        std::ofstream(mTracePath + ".new") << o.str();
        std::rename((mTracePath + ".new").c_str(), mTracePath.c_str());
        if (now - mCostFrom > 2000.0) { mCostFrom = now; mRoot->costMs = mRoot->worstMs = 0; mRoot->drawn = mRoot->skipped = 0; }
    }

    struct Float
    {
        std::shared_ptr<artboard::Segment> view;
        double x = 0, y = 0, w = 0;
        bool shown = false;
    };
    std::shared_ptr<Root> mRoot;
    std::shared_ptr<artboard::Segment> mPage;
    std::shared_ptr<LivePicture> mPicture;
    std::shared_ptr<TopShade> mShade;
    std::shared_ptr<TallyFrame> mTally;
    std::shared_ptr<Scope> mScope[2];
    std::shared_ptr<GlassPill> mSource, mTake, mRoom, mLook;
    std::shared_ptr<GlassButton> mFitButton;
    std::shared_ptr<ModeColumn> mModes;
    std::shared_ptr<Shutter> mShutter;
    std::shared_ptr<GalleryButton> mThumb;
    std::shared_ptr<GlassWord> mMarker, mVersion;
    std::shared_ptr<GlassButton> mPlayButton;
    std::shared_ptr<PlayBar> mBar;
    std::shared_ptr<GlassPill> mTitle, mPlayNote;
    Playing mPlay;
    Float mFloat[kParts];
    std::shared_ptr<SheetView> mSheets[kSheets];
    std::shared_ptr<PanelView> mPanels[3];  // Look, Monitor, Settings, as in Sheet
    std::shared_ptr<GalleryList> mList;
    std::shared_ptr<TakeButton> mHeld;
    std::shared_ptr<parts::Message> mAbsent, mEmpty;
    std::shared_ptr<Strip> mStrip;
    app::Context *mCtx = nullptr;
    std::unique_ptr<Feed> mFeed;
    Live mLive;
    Screen mScreen;
    Layout mPlan;
    FitChoice mFit;
    GlassPill::Words mTakeWords;
    Sheet mSheet = Sheet::None, mSheetRead = Sheet::None;
    static constexpr double kLookMs = 8.0;
    unsigned mSeen = ~0u, mTicks = 0;
    int mWas[5] = {-1, -1, -1, -1, -1};
    bool mReady = false, mKnown = false, mTouched = false, mMoving = false, mLooking = false, mNoTakes = false, mHeldOn = false, mHeldWas = false, mTaking = false;
    artboard::Property mHeldRoom{0.0};
    std::string mSize, mTracePath;
    double mKeyboard = 0, mTracedAt = 0, mCostFrom = 0, mTakeAt = 0;
};

int main()
{
    CameraApp app;
    return app::run(app, "synos.camera");
}
