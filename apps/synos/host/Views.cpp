#include "Views.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace shell
{
    using namespace kit;
    using artboard::Color;
    using artboard::Easing;
    using artboard::Rect;

    namespace
    {
        constexpr double kHeaderH = 40.0;  // the "Notifications" line above the list

        bool settingOn(const Model &m, const char *key)
        {
            auto it = m.settings.find(key);
            return it != m.settings.end() && it->second == "true";
        }
        double settingNumber(const Model &m, const char *key)
        {
            auto it = m.settings.find(key);
            return it == m.settings.end() ? 0.0 : std::atof(it->second.c_str());
        }
        std::string num(double v)
        {
            char b[32];
            std::snprintf(b, sizeof b, "%.3g", v);
            return b;
        }
    }

    void drawAppIcon(artboard::IRenderTarget &t, const AppInfo &app, int image, const Rect &r, double alpha)
    {
        if (image)
        {
            // The picture is clipped to the family's icon shape, so third-party artwork cannot
            // break the grid's rhythm.
            t.save();
            roundedRectPath(t, r, r.w * radius::icon());
            t.clipPath();
            if (alpha < 0.999) t.pushLayer(alpha);
            t.drawImage(image, r);
            if (alpha < 0.999) t.popLayer();
            t.restore();
            return;
        }
        drawMonogram(t, r, app.name, parseColor(app.accent, palette::primary()), alpha);
    }

    // ── FadingText ───────────────────────────────────────────────────────────────────────────

    bool FadingText::set(const std::string &text, bool same, double nowMs)
    {
        if (text == mText && mPlaced) return false;
        const bool fade = mPlaced && !same;
        if (fade)
        {
            mPrev = mText;
            mMix.set(0.0);
            mMix.animateTo(1.0, motion::dissolve(), Easing::Linear, nowMs);
        }
        mText = text;
        mPlaced = true;
        return fade;
    }

    void FadingText::draw(artboard::IRenderTarget &t, double x, double centerY, double w, double size, const char *family,
                          const artboard::Color &c, Align align) const
    {
        const double m = mMix.value();
        if (m < 1.0) drawLabel(t, mPrev, x, centerY, w, size, family, withAlpha(c, 1.0 - m), align);
        drawLabel(t, mText, x, centerY, w, size, family, withAlpha(c, m), align);
    }

    // ── AppIcon ──────────────────────────────────────────────────────────────────────────────

    Rect AppIcon::iconBox() const
    {
        return {(width.value() - side) * 0.5, 8.0, side, side};
    }

    void AppIcon::onPaint(artboard::IRenderTarget &t) const
    {
        const Rect box = iconBox();
        const double k = 1.0 - 0.08 * pressAmount();  // uniform press: the icon shrinks, it is never squashed
        const Rect r{box.x + box.w * (1 - k) * 0.5, box.y + box.h * (1 - k) * 0.5, box.w * k, box.h * k};
        drawAppIcon(t, app, image, r);
        drawLabel(t, app.name, 4.0, box.bottom() + 18.0, width.value() - 8.0, type::caption(), font::sans(),
                  palette::foreground(), Align::Center);
    }

    // ── HomeMetrics ──────────────────────────────────────────────────────────────────────────

    HomeMetrics::HomeMetrics(double w, double h)
    {
        const bool low = h <= metric::shortScreen(), mid = w <= 1100.0;
        stacked = w < metric::narrowScreen();
        compact = low || stacked;
        padX = low ? 20.0 : mid ? 24.0 : 32.0;
        padY = low ? 10.0 : mid ? 16.0 : 20.0;
        clock = low ? type::displaySmall() : mid ? type::displayMedium() : type::display();
        date = low ? type::label() : type::body();
        clockW = std::max(clock * 2.95, date * 12.2);  // the widest time, so the cards stay where they are all day
        headGap = low || mid ? 20.0 : 28.0;
        cardH = compact ? 72.0 : 104.0;
        belowHead = low ? 10.0 : 22.0;
        cellW = low ? 92.0 : w >= 1200.0 ? 128.0 : 112.0;
        cellH = low ? 90.0 : 110.0;
        icon = low ? metric::iconSizeShort() : metric::iconSize();
        headingH = low ? 21.0 : 27.0;
        rowGap = low ? 2.0 : 6.0;
        const double top = metric::statusBar() + padY;
        if (stacked)
        {
            const double y = top + clock + 44.0;
            cards = {padX, y, w - 2 * padX, 3 * cardH + 2 * space::gap()};
        }
        else
            cards = {padX + clockW + headGap, top, w - 2 * padX - clockW - headGap, cardH};
        gridTop = cards.bottom() + belowHead;
    }

    // ── HomeView ─────────────────────────────────────────────────────────────────────────────

    HomeView::HomeView(Dispatch dispatch, IconImage image) : mDispatch(std::move(dispatch)), mImage(std::move(image))
    {
        mScroll = std::make_shared<TouchScroll>();
        mGrid = std::make_shared<Grid>();
        mScroll->setContent(mGrid);
        addChild(mScroll);
    }

    void HomeView::Grid::advance(double nowMs)
    {
        for (Heading &h : headings) { h.x.update(nowMs); h.y.update(nowMs); h.alpha.update(nowMs); }
        artboard::Segment::advance(nowMs);
    }

    void HomeView::Grid::onPaint(artboard::IRenderTarget &t) const
    {
        for (const Heading &h : headings)
            drawLabel(t, h.text, h.x.value(), h.y.value(), 200.0, type::micro(), font::sansSemiBold(),
                      withAlpha(palette::mutedForeground(), h.alpha.value()), Align::Left, 0.13 * type::micro());
    }

    void HomeView::sync(const Model &m, const std::string &time, const std::string &date, double nowMs)
    {
        mNow = nowMs;
        if (time != mTime || date != mDate)
        {
            mTime = time;
            mDate = date;
            mBusy.touch(nowMs, 50.0);
        }
        std::string key;
        for (const AppInfo &a : m.apps)
            key += a.id + "|" + a.name + "|" + a.icon + "|" + a.accent + "|" + categoryName(a.category) + "\n";
        if (key != mAppsKey || mIcons.size() != m.apps.size())
        {
            // A structure change: rebuild. New icons fade in; the grid is re-placed below.
            mAppsKey = key;
            mGrid->clearChildren();
            mGrid->headings.clear();
            mIcons.clear();
            const auto fadeIn = [&](artboard::Property &p) {
                p.set(0.0);
                p.animateTo(1.0, motion::move(), Easing::EaseInOutSine, nowMs);
            };
            for (Category c : {Category::Sound, Category::Picture, Category::System})
            {
                bool any = false;
                for (const AppInfo &a : m.apps)
                {
                    if (a.category != c) continue;
                    any = true;
                    auto icon = std::make_shared<AppIcon>();
                    icon->app = a;
                    icon->image = mImage ? mImage(a) : 0;
                    fadeIn(icon->opacity);
                    const std::string id = a.id;
                    icon->onTap = [this, id] { mDispatch("app launch " + id); };
                    mGrid->addChild(icon);
                    mIcons.push_back(icon);
                }
                if (!any) continue;  // a group with nothing in it is not drawn at all
                Grid::Heading h;
                h.text = c == Category::Sound ? "SOUND" : c == Category::Picture ? "PICTURE" : "SYSTEM";
                fadeIn(h.alpha);
                mGrid->headings.push_back(std::move(h));
            }
            mPlaced = false;
            mBusy.touch(nowMs);
        }
        const bool empty = m.apps.empty();
        const double want = empty ? 1.0 : 0.0;
        if (!mEmptyAlpha.isAnimating() && std::fabs(mEmptyAlpha.value() - want) > 1e-3)
        {
            mEmptyAlpha.animateTo(want, motion::move(), Easing::EaseInOutSine, nowMs);
            mBusy.touch(nowMs);
        }
        mEmptyAlpha.update(nowMs);
    }

    void HomeView::layout(double w, double h)
    {
        width.set(w);
        height.set(h);
        const HomeMetrics d(w, h);
        mScroll->x.set(0);
        mScroll->y.set(d.gridTop);
        mScroll->width.set(w);
        mScroll->height.set(std::max(0.0, h - metric::navBar() - d.gridTop));
        mGrid->width.set(w);
        const bool same = mPlaced && w == mLaidW && h == mLaidH;
        if (same) return;
        const bool moved = mPlaced;
        const auto place = [&](artboard::Property &p, double v) {
            // A resize re-flows the grid: every icon travels to its new cell.
            if (moved) p.animateTo(v, motion::move(), Easing::EaseInOutCubic, mNow);
            else p.set(v);
        };
        // Groups stand side by side while they fit and wrap like words; a group that is wider than
        // the screen wraps inside itself.
        const double left = d.padX - 12.0, room = w - 2 * left, groupGap = 28.0;
        const int most = std::max(1, (int)(room / d.cellW));
        double x = left, y = 0.0, bandH = 0.0;
        size_t heading = 0;
        for (size_t i = 0; i < mIcons.size();)
        {
            size_t e = i;
            while (e < mIcons.size() && mIcons[e]->app.category == mIcons[i]->app.category) ++e;
            const int n = (int)(e - i), cols = std::min(n, most), rows = (n + cols - 1) / cols;
            const double gw = cols * d.cellW, gh = d.headingH + rows * d.cellH;
            if (x > left && x + gw > left + room + 0.5) { x = left; y += bandH + d.rowGap; bandH = 0.0; }
            Grid::Heading &head = mGrid->headings[heading++];
            place(head.x, x + 12.0);
            place(head.y, y + d.headingH * 0.5 - 1.0);
            for (int k = 0; k < n; ++k)
            {
                AppIcon &icon = *mIcons[i + (size_t)k];
                icon.width.set(d.cellW);
                icon.height.set(d.cellH);
                icon.side = d.icon;
                place(icon.x, x + (k % cols) * d.cellW);
                place(icon.y, y + d.headingH + (k / cols) * d.cellH);
            }
            x += gw + groupGap;
            bandH = std::max(bandH, gh);
            i = e;
        }
        mGrid->height.set(y + bandH);
        mScroll->setContentHeight(y + bandH);
        if (moved) mBusy.touch(mNow);
        mPlaced = true;
        mLaidW = w;
        mLaidH = h;
    }

    bool HomeView::iconRect(const std::string &appId, Rect &out) const
    {
        for (const auto &icon : mIcons)
            if (icon->app.id == appId)
            {
                const Rect b = icon->iconBox();
                out = {icon->x.value() + b.x, mScroll->y.value() - mScroll->offset() + icon->y.value() + b.y, b.w, b.h};
                return true;
            }
        return false;
    }

    void HomeView::onPaint(artboard::IRenderTarget &t) const
    {
        const double w = width.value(), h = height.value();
        const HomeMetrics d(w, h);
        // The clock and the date are one block as high as the cards beside them.
        const double top = metric::statusBar() + d.padY, block = d.clock + 12.0 + d.date;
        const double y = d.stacked ? top : top + (d.cardH - block) * 0.5;
        const double tw = d.stacked ? w - 2 * d.padX : d.clockW;
        drawLabel(t, mTime, d.padX, y + d.clock * 0.5, tw, d.clock, displayFont(), palette::foreground(), Align::Left, -0.03 * d.clock);
        drawLabel(t, mDate, d.padX, y + d.clock + 12.0 + d.date * 0.5, tw, d.date, font::sans(), palette::secondaryForeground());
        const double e = mEmptyAlpha.value();
        if (e > 0.0)
        {
            drawLabel(t, "No apps installed", space::margin(), h * 0.62, w - 2 * space::margin(), type::title(),
                      font::sansMedium(), withAlpha(palette::foreground(), e), Align::Center);
            drawLabel(t, "Install a bundle with  synos-pm install <bundle>", space::margin(), h * 0.62 + 30.0,
                      w - 2 * space::margin(), type::label(), font::sans(), withAlpha(palette::mutedForeground(), e), Align::Center);
        }
    }

    // ── MediaCard, CardsView ─────────────────────────────────────────────────────────────────

    MediaCard::MediaCard(std::string label, const artboard::Color &signal, bool transport) : mLabel(std::move(label)), mSignal(signal)
    {
        if (!transport) return;
        mButton = std::make_shared<TransportButton>();
        mButton->onTap = [this] { if (onTransport) onTransport(); };
        mButton->opacity.set(0.0);
        addChild(mButton);
    }

    void MediaCard::TransportButton::advance(double nowMs)
    {
        playing.update(nowMs);
        Pressable::advance(nowMs);
    }

    void MediaCard::TransportButton::onPaint(artboard::IRenderTarget &t) const
    {
        const Rect b = localBounds();
        const double k = 1.0 - 0.08 * pressAmount(), d = 44.0 * k, g = 20.0 * k, p = playing.value();
        fillRounded(t, {(b.w - d) * 0.5, (b.h - d) * 0.5, d, d}, radius::pill(), palette::whiteAlpha(0.09 + 0.08 * pressAmount()));
        const Rect glyph{(b.w - g) * 0.5, (b.h - g) * 0.5, g, g};
        drawIcon(t, icons::kPlay, glyph, withAlpha(palette::foreground(), 1.0 - p));
        drawIcon(t, icons::kStop, glyph, withAlpha(palette::foreground(), p));
    }

    void MediaCard::sync(const CardText &text, double nowMs, BusyClock &busy)
    {
        const bool samePresence = mPlaced && text.quiet == mNow_.quiet;
        const bool changed = !mPlaced || text.value != mNow_.value || text.detail != mNow_.detail || text.badge != mNow_.badge ||
                             text.quiet != mNow_.quiet || text.alert != mNow_.alert;
        if (!changed) return;
        // Tempo, position and a recording's length are figures that tick; a device or a state is not.
        const bool figure = samePresence && mButton != nullptr;
        bool eased = mValue.set(text.value, figure, nowMs);
        eased = mDetail.set(text.detail, samePresence && mPlaying, nowMs) || eased;
        eased = mBadge.set(text.badge, samePresence && text.alert && mNow_.alert, nowMs) || eased;
        const auto ease = [&](artboard::Property &p, bool on) {
            if (!mPlaced) p.set(on ? 1.0 : 0.0);
            else p.animateTo(on ? 1.0 : 0.0, motion::fade(), Easing::EaseInOutSine, nowMs);
        };
        if (!mPlaced || text.quiet != mNow_.quiet)
        {
            ease(mQuiet, text.quiet);
            if (mButton) ease(mButton->opacity, !text.quiet);
            eased = true;
        }
        if (!mPlaced || text.alert != mNow_.alert) { ease(mAlert, text.alert); eased = true; }
        mNow_ = text;
        mPlaced = true;
        busy.touch(nowMs, eased ? 260.0 : 20.0);
    }

    void MediaCard::syncClock(const ClockState &c, double nowMs, BusyClock &busy)
    {
        const size_t n = (size_t)beatsPerBar(c.signature);
        if (mBeats.size() != n) { mBeats.resize(n); mBeat = 0; busy.touch(nowMs, 260.0); }
        const bool playing = c.running && c.playing;
        if (playing != mPlaying)
        {
            mPlaying = playing;
            mButton->playing.animateTo(playing ? 1.0 : 0.0, motion::fade(), Easing::EaseInOutSine, nowMs);
            busy.touch(nowMs, 260.0);
        }
        const int beat = playing ? c.beat : 0;
        if (beat == mBeat) return;
        if (mBeat >= 1 && mBeat <= (int)n) mBeats[(size_t)mBeat - 1].animateTo(0.0, motion::fade(), Easing::EaseInOutSine, nowMs);
        if (beat >= 1 && beat <= (int)n) mBeats[(size_t)beat - 1].animateTo(1.0, motion::press(), Easing::EaseOutCubic, nowMs);
        mBeat = beat;
        busy.touch(nowMs, 220.0);
    }

    void MediaCard::layout(double x_, double y_, double w, double h, bool compact)
    {
        x.set(x_);
        y.set(y_);
        width.set(w);
        height.set(h);
        mCompact = compact;
        if (!mButton) return;
        const double side = metric::touchTarget();
        mButton->width.set(side);
        mButton->height.set(side);
        mButton->x.set(w - side - (compact ? 12.0 : 14.0));
        mButton->y.set(compact ? (h - side) * 0.5 : h - side - 10.0);
    }

    void MediaCard::advance(double nowMs)
    {
        mValue.update(nowMs);
        mDetail.update(nowMs);
        mBadge.update(nowMs);
        mQuiet.update(nowMs);
        mAlert.update(nowMs);
        for (artboard::Property &b : mBeats) b.update(nowMs);
        Pressable::advance(nowMs);
    }

    void MediaCard::onPaint(artboard::IRenderTarget &t) const
    {
        const double w = width.value(), h = height.value(), press = pressAmount();
        const double k = 1.0 - 0.03 * press, quiet = mQuiet.value(), alert = mAlert.value();
        const double r = mCompact ? space::pad() : radius::tile();
        fillRounded(t, {w * (1 - k) * 0.5, h * (1 - k) * 0.5, w * k, h * k}, r, palette::whiteAlpha(0.06 + 0.05 * press));
        const double px = mCompact ? 14.0 : space::pad(), head = mCompact ? 20.0 : 22.0;
        fillRounded(t, {px, head - 4.0, 8.0, 8.0}, radius::pill(), withAlpha(mSignal, 1.0 - 0.6 * quiet));
        const double right = w - px;
        drawLabel(t, mLabel, px + space::pad(), head, w * 0.5, type::micro(), font::sansSemiBold(), palette::mutedForeground(),
                  Align::Left, 0.13 * type::micro());
        // The badge ends before the button; a recording's dot stands in front of its time.
        const double textRight = mButton && quiet < 0.5 ? right - metric::touchTarget() - space::gap() : right;
        if (!mButton)
        {
            const Color ink = mix(palette::mutedForeground(), mLabel == "VIDEO" ? signal::recording() : palette::warning(), alert);
            mBadge.draw(t, px + space::pad() + 56.0, head, right - px - space::pad() - 56.0, type::caption(), font::mono(), ink, Align::Right);
        }
        else if (!mCompact && quiet < 1.0)
        {
            const bool many = mBeats.size() > 6;
            const double d = many ? 6.0 : 10.0, step = d + (many ? 4.0 : 6.0);
            double bx = right - step * (double)mBeats.size() + (step - d);
            for (const artboard::Property &b : mBeats)
            {
                fillRounded(t, {bx, head - d * 0.5, d, d}, radius::pill(),
                            withAlpha(mix(palette::whiteAlpha(0.14), signal::control(), b.value()), 1.0 - quiet));
                bx += step;
            }
        }
        const Color ink = mix(palette::foreground(), palette::secondaryForeground(), quiet);
        mValue.draw(t, px, mCompact ? h - 23.0 : h * 0.5, textRight - px, type::card(), font::sansMedium(), ink);
        if (!mCompact)
            mDetail.draw(t, px, h - 22.0, textRight - px, type::caption(), mLabel == "AUDIO" && quiet < 0.5 ? font::mono() : font::sans(), mix(palette::secondaryForeground(), palette::mutedForeground(), quiet));
    }

    CardsView::CardsView(Dispatch dispatch)
    {
        mAudio = std::make_shared<MediaCard>("AUDIO", signal::audio(), false);
        mVideo = std::make_shared<MediaCard>("VIDEO", signal::video(), false);
        mClock = std::make_shared<MediaCard>("CLOCK", signal::control(), true);
        mAudio->onTap = [dispatch] { dispatch("card open audio"); };
        mVideo->onTap = [dispatch] { dispatch("card open video"); };
        mClock->onTap = [dispatch] { dispatch("card open clock"); };
        mClock->onTransport = [dispatch] { dispatch("transport toggle"); };
        for (const auto &c : {mAudio, mVideo, mClock}) addChild(c);
    }

    void CardsView::sync(const Model &m, double nowMs)
    {
        mAudio->sync(audioCard(m), nowMs, mBusy);
        mVideo->sync(videoCard(m), nowMs, mBusy);
        mClock->syncClock(m.clock, nowMs, mBusy);
        mClock->sync(clockCard(m), nowMs, mBusy);
    }

    void CardsView::layout(const HomeMetrics &d)
    {
        x.set(d.cards.x);
        y.set(d.cards.y);
        width.set(d.cards.w);
        height.set(d.cards.h);
        const double gap = 12.0, w = d.stacked ? d.cards.w : (d.cards.w - 2 * gap) / 3.0;
        int i = 0;
        for (const auto &c : {mAudio, mVideo, mClock})
        {
            c->layout(d.stacked ? 0.0 : i * (w + gap), d.stacked ? i * (d.cardH + space::gap()) : 0.0, w, d.cardH, d.compact);
            ++i;
        }
    }

    // ── StatusBarView ────────────────────────────────────────────────────────────────────────

    void StatusBarView::want(Item i, bool on, const std::string &text, double nowMs)
    {
        Indicator &it = mItems[i];
        it.want = on;
        if (on && text != it.text) { it.text = text; mBusy.touch(nowMs, 20.0); }
        if (!mPlaced) { it.applied = on; it.amount.set(on ? 1.0 : 0.0); }
    }

    void StatusBarView::sync(const Model &m, const std::string &time, double nowMs)
    {
        if (time != mTime) { mTime = time; mBusy.touch(nowMs, 20.0); }
        const bool brief = width.value() > 0.0 && width.value() < metric::narrowScreen();
        const std::string audio = audioStatus(m, brief), tempo = brief ? "" : tempoStatus(m), drops = dropoutStatus(m);
        want(Live, m.live, "LIVE", nowMs);
        want(Agent, m.agents > 0, "AGENT", nowMs);
        want(Rec, m.video.running && m.video.recording, elapsedText(m.video.elapsedS), nowMs);
        const BatteryState &b = m.battery;
        if (b.present && (b.percent != mBattery.percent || b.state != mBattery.state)) mBusy.touch(nowMs, 20.0);
        if (b.present) mBattery = b;  // kept while it fades out
        want(Battery, b.present, std::to_string(mBattery.percent) + "%", nowMs);
        // With synos-net the arcs mean "connected"; without it all that is known is the switch.
        want(Wifi, settingOn(m, "wifi") && (!m.net.running || !m.net.wifi.empty()), "", nowMs);
        want(Bluetooth, settingOn(m, "bluetooth"), "", nowMs);
        want(Dnd, settingOn(m, "dnd"), "", nowMs);
        want(Audio, !audio.empty(), audio, nowMs);
        want(Tempo, !tempo.empty(), tempo, nowMs);
        want(Dropout, !drops.empty(), drops, nowMs);
        if (!mPlaced) mBusy.touch(nowMs);
        mPlaced = true;
    }

    void StatusBarView::advance(double nowMs)
    {
        for (Indicator &it : mItems)
        {
            if (it.want != it.applied)
            {
                it.applied = it.want;
                it.amount.animateTo(it.want ? 1.0 : 0.0, motion::move(), Easing::EaseInOutCubic, nowMs);
                mBusy.touch(nowMs, motion::move() + 40.0);
            }
            it.amount.update(nowMs);
        }
        artboard::Segment::advance(nowMs);
    }

    void StatusBarView::onPaint(artboard::IRenderTarget &t) const
    {
        const double w = width.value(), cy = height.value() * 0.5, size = type::caption(), gap = 12.0;
        // An item that is switching on makes room as it fades in: its width in the row is its
        // measured width times its eased amount, so its neighbours slide instead of jumping.
        double x = space::pad();
        drawLabel(t, mTime, x, cy, 80.0, size, font::monoMedium(), palette::foreground());
        x += t.measureText(mTime, size, font::monoMedium());
        for (Item i : {Live, Agent, Rec})
        {
            const double a = mItems[i].amount.value();
            if (a <= 0.0) continue;
            const std::string &s = mItems[i].text;
            const double at = x + gap * a;
            double iw;
            if (i == Rec)
            {
                iw = 13.0 + t.measureText(s, size, font::monoMedium());
                fillRounded(t, {at, cy - 4.0, 8.0, 8.0}, radius::pill(), withAlpha(signal::recording(), a));
                drawLabel(t, s, at + 13.0, cy, iw, size, font::monoMedium(), withAlpha(palette::secondaryForeground(), a));
            }
            else
            {
                const double track = 1.2, tw = t.measureText(s, 10.0, font::sansSemiBold(), track);
                iw = tw + 14.0 - track;
                fillRounded(t, {at, cy - 8.5, iw, 17.0}, 5.0, withAlpha(i == Live ? palette::primary() : signal::control(), a));
                drawLabel(t, s, at + 7.0, cy, tw + 2.0, 10.0, font::sansSemiBold(), withAlpha(palette::white(), a), Align::Left, track);
            }
            x += (gap + iw) * a;
        }
        const icons::IconPath *glyphs[3] = {&icons::kWifi, &icons::kBluetooth, &icons::kDndMoon};
        const double g = 15.0;
        x = w - space::pad();
        for (Item i : {Battery, Wifi, Bluetooth, Dnd, Audio, Tempo, Dropout})
        {
            const double a = mItems[i].amount.value();
            if (a <= 0.0) continue;
            if (i == Battery)
            {
                // The figure at the edge, the cell beside it, filled as far as the battery is.
                const std::string &s = mItems[i].text;
                const double tw = t.measureText(s, size, font::monoMedium()), cw = 22.0, ch = 11.0, iw = cw + 3.0 + 5.0 + tw;
                x -= iw * a;
                const artboard::Color ink = withAlpha(palette::foreground(), a);
                const artboard::Color fill = mBattery.low() ? palette::destructive() : mBattery.charging() ? palette::success() : palette::foreground();
                fillRounded(t, {x, cy - ch * 0.5, cw, ch}, 3.5, withAlpha(palette::foreground(), 0.30 * a));
                fillRounded(t, {x + cw + 1.0, cy - 2.0, 2.0, 4.0}, 1.0, withAlpha(palette::foreground(), 0.45 * a));
                const double full = cw - 3.0, part = std::max(3.0, full * mBattery.percent / 100.0);
                fillRounded(t, {x + 1.5, cy - ch * 0.5 + 1.5, part, ch - 3.0}, 2.0, withAlpha(fill, a));
                if (mBattery.charging()) drawIcon(t, icons::kBolt, {x + cw * 0.5 - 6.5, cy - 6.5, 13.0, 13.0}, withAlpha(palette::white(), a), 1.0);
                drawLabel(t, s, x + cw + 3.0 + 5.0, cy, tw + 1.0, size, font::monoMedium(), mBattery.low() ? withAlpha(palette::destructive(), a) : ink);
            }
            else if (i <= Dnd)
            {
                x -= g * a;
                drawIcon(t, *glyphs[i - Wifi], {x, cy - g * 0.5, g, g}, withAlpha(palette::foreground(), a), 2.0);
            }
            else
            {
                const std::string &s = mItems[i].text;
                const double tw = t.measureText(s, size, font::monoMedium());
                x -= tw * a;
                drawLabel(t, s, x, cy, tw + 1.0, size, font::monoMedium(),
                          withAlpha(i == Dropout ? palette::warning() : palette::secondaryForeground(), a));
            }
            x -= gap * a;
        }
    }

    // ── NotificationList ─────────────────────────────────────────────────────────────────────

    void NotificationList::sync(const std::vector<Notification> &list, bool live, int held, double nowMs)
    {
        if (live)
            mHeldText = held == 0   ? "Live mode is on. Notifications arrive when it ends."
                        : held == 1 ? "Live mode is holding 1 notification. It arrives when it ends."
                                    : "Live mode is holding " + std::to_string(held) + " notifications. They arrive when it ends.";
        if (live != mLiveApplied)
        {
            mLiveApplied = live;
            if (mFirst) mLive.set(live ? 1.0 : 0.0);
            else mLive.animateTo(live ? 1.0 : 0.0, motion::fade() + 40.0, Easing::EaseInOutSine, nowMs);
        }
        for (Item &it : mItems)
        {
            const bool alive = std::any_of(list.begin(), list.end(), [&](const Notification &n) { return n.id == it.n.id; });
            if (!alive && !it.dying)
            {
                it.dying = true;
                it.alpha.animateTo(0.0, motion::fade(), Easing::EaseInOutSine, nowMs);
            }
        }
        // Newest first: a new one is inserted at its place in the model's order.
        for (size_t i = 0; i < list.size(); ++i)
        {
            const bool known = std::any_of(mItems.begin(), mItems.end(), [&](const Item &it) { return it.n.id == list[i].id && !it.dying; });
            if (known) continue;
            Item it;
            it.n = list[i];
            it.alpha.set(0.0);
            // The first fill of the list is a placement, not an arrival: nothing fades in on boot.
            if (mFirst) it.alpha.set(1.0);
            else it.alpha.animateTo(1.0, motion::move(), Easing::EaseInOutSine, nowMs);
            size_t at = 0, live = 0;
            for (; at < mItems.size() && live < i; ++at)
                if (!mItems[at].dying) ++live;
            mItems.insert(mItems.begin() + at, std::move(it));
        }
        mFirst = false;
        // Re-flow: each living item's slot; a dying one keeps its place until it has faded.
        double y = kHeaderH;
        for (Item &it : mItems)
        {
            if (it.dying) continue;
            if (it.fresh) { it.y.set(y); it.fresh = false; }
            else if (it.yTarget != y) it.y.animateTo(y, motion::move(), Easing::EaseInOutCubic, nowMs);
            it.yTarget = y;
            y += kItemH + kGap;
        }
        const bool empty = list.empty();
        if (empty != mEmptyApplied || (mEmpty.value() == 0.0 && empty && !mEmpty.isAnimating()))
        {
            mEmptyApplied = empty;
            mEmpty.animateTo(empty ? 1.0 : 0.0, motion::move(), Easing::EaseInOutSine, nowMs);
        }
    }

    void NotificationList::advance(double nowMs)
    {
        for (Item &it : mItems)
        {
            it.y.update(nowMs);
            it.alpha.update(nowMs);
        }
        mItems.erase(std::remove_if(mItems.begin(), mItems.end(),
                                    [](const Item &it) { return it.dying && !it.alpha.isAnimating() && it.alpha.value() <= 0.001; }),
                     mItems.end());
        mEmpty.update(nowMs);
        mLive.update(nowMs);
        Pressable::advance(nowMs);
    }

    bool NotificationList::moving() const
    {
        if (mEmpty.isAnimating() || mLive.isAnimating()) return true;
        for (const Item &it : mItems)
            if (it.y.isAnimating() || it.alpha.isAnimating()) return true;
        return false;
    }

    double NotificationList::contentHeight() const
    {
        double bottom = kHeaderH + 44.0;  // room for the "No notifications" line
        if (mLiveApplied) return bottom;
        for (const Item &it : mItems)
            if (!it.dying) bottom = std::max(bottom, it.y.value() + kItemH + kGap);
        return bottom;
    }

    bool NotificationList::handleGesture(const artboard::Gesture &g, const artboard::Point &local)
    {
        if (g.type == artboard::Gesture::Type::Click || g.type == artboard::Gesture::Type::DoubleClick)
        {
            // The whole right end of a card is the dismiss target — 48 dp, not the 18 dp glyph.
            for (const Item &it : mItems)
                if (!mLiveApplied && !it.dying && local.y >= it.y.value() && local.y <= it.y.value() + kItemH &&
                    local.x >= width.value() - metric::touchTarget() - 8.0)
                {
                    if (onDismiss) onDismiss(it.n.id);
                    return true;
                }
            return true;
        }
        return Pressable::handleGesture(g, local);
    }

    void NotificationList::onPaint(artboard::IRenderTarget &t) const
    {
        const double w = width.value();
        drawLabel(t, "NOTIFICATIONS", 4.0, kHeaderH * 0.5, w * 0.6, type::micro(), font::sansSemiBold(),
                  palette::mutedForeground(), Align::Left, 0.13 * type::micro());
        const double live = mLive.value(), e = mEmpty.value() * (1.0 - live);
        if (live > 0.0)
            drawLabel(t, mHeldText, 4.0, kHeaderH + 20.0, w - 8.0, type::label(), font::sans(), withAlpha(palette::secondaryForeground(), live));
        if (e > 0.0)
            drawLabel(t, "No notifications", 0, kHeaderH + 20.0, w, type::body(), font::sans(),
                      withAlpha(palette::mutedForeground(), e), Align::Center);
        for (const Item &it : mItems)
        {
            const double a = it.alpha.value() * (1.0 - live), y = it.y.value();
            if (a <= 0.0) continue;
            fillRounded(t, {0, y, w, kItemH}, radius::tile(), withAlpha(surface::tile(), a));
            const double tw = w - 2 * space::pad() - metric::touchTarget();
            if (it.n.body.empty())
                drawLabel(t, it.n.title, space::pad(), y + kItemH * 0.5, tw, type::body(), font::sansMedium(),
                          withAlpha(palette::foreground(), a));
            else
            {
                drawLabel(t, it.n.title, space::pad(), y + 24.0, tw, type::body(), font::sansMedium(), withAlpha(palette::foreground(), a));
                drawLabel(t, it.n.body, space::pad(), y + 46.0, tw, type::label(), font::sans(), withAlpha(palette::secondaryForeground(), a));
            }
            drawIcon(t, icons::kClose, {w - space::pad() - 16.0, y + kItemH * 0.5 - 8.0, 16.0, 16.0},
                     withAlpha(palette::mutedForeground(), a), 2.0);
        }
    }

    // ── ShadeView ────────────────────────────────────────────────────────────────────────────

    void ShadeView::OutputChip::onPaint(artboard::IRenderTarget &t) const
    {
        const Rect b = localBounds();
        const double h = 36.0, k = 1.0 - 0.03 * pressAmount();
        fillRounded(t, {b.w * (1 - k) * 0.5, (b.h - h * k) * 0.5, b.w * k, h * k}, radius::chip(), palette::whiteAlpha(0.06 + 0.05 * pressAmount()));
        text.draw(t, 12.0, b.h * 0.5, b.w - 24.0, type::label(), font::sans(), palette::secondaryForeground(), Align::Center);
    }

    ShadeView::ShadeView(Dispatch dispatch) : mDispatch(std::move(dispatch))
    {
        mScroll = std::make_shared<TouchScroll>();
        mContent = std::make_shared<artboard::Segment>();
        mWifi = std::make_shared<Tile>(icons::kWifi, "Wi-Fi");
        mBluetooth = std::make_shared<Tile>(icons::kBluetooth, "Bluetooth");
        mDnd = std::make_shared<Tile>(icons::kDndMoon, "Do not disturb");
        mLive = std::make_shared<Tile>(icons::kLive, "Live mode");
        mMotion = std::make_shared<Tile>(icons::kMotion, "Reduce motion");
        mLock = std::make_shared<Tile>(icons::kLock, "Lock");
        mBrightness = std::make_shared<LineSlider>(icons::kBrightness);
        mVolume = std::make_shared<LineSlider>(icons::kVolume);
        mOutput = std::make_shared<OutputChip>();
        mList = std::make_shared<NotificationList>();
        mClear = std::make_shared<TextButton>("Clear all");

        const auto bind = [this](const std::shared_ptr<Tile> &tile, const char *key) {
            const std::string k = key;
            tile->onToggle = [this, k](bool on) { mDispatch("set " + k + "=" + (on ? "true" : "false")); };
        };
        bind(mWifi, "wifi");
        bind(mBluetooth, "bluetooth");
        bind(mDnd, "dnd");
        bind(mMotion, "reduced-motion");
        mLive->onToggle = [this](bool on) { mDispatch(on ? "live on" : "live off"); };
        // Lock is something to do, not something that is on: the tile never lights.
        mLock->onToggle = [this](bool) { mLock->setOn(false); mDispatch("lock"); };
        mBrightness->onChange = [this](double v) { mDispatch("set brightness=" + num(std::max(0.05, v))); };
        mVolume->onChange = [this](double v) { mDispatch("set volume=" + num(v)); };
        mOutput->onTap = [this] { mDispatch("card open audio"); };
        mOutput->opacity.set(0.0);
        mList->onDismiss = [this](int id) { mDispatch("notify dismiss " + std::to_string(id)); };
        mClear->onTap = [this] { mDispatch("notify clear"); };
        mClear->opacity.set(0.0);

        for (const std::shared_ptr<artboard::Segment> &s :
             std::initializer_list<std::shared_ptr<artboard::Segment>>{mWifi, mBluetooth, mDnd, mLive, mMotion, mLock, mBrightness, mVolume,
                                                                       mOutput, mList, mClear})
            mContent->addChild(s);
        mScroll->setContent(mContent);
        addChild(mScroll);
    }

    void ShadeView::sync(const Model &m, double nowMs)
    {
        if (m.revision == mRevision && mPlaced) return;
        mRevision = m.revision;
        const struct { Tile *tile; bool on; } tiles[] = {
            {mWifi.get(), settingOn(m, "wifi")}, {mBluetooth.get(), settingOn(m, "bluetooth")}, {mDnd.get(), settingOn(m, "dnd")},
            {mLive.get(), m.live}, {mMotion.get(), settingOn(m, "reduced-motion")}};
        for (const auto &e : tiles)
        {
            if (!mPlaced) e.tile->setOnImmediate(e.on);
            else e.tile->setOn(e.on);
        }
        mBrightness->setValue(settingNumber(m, "brightness"));
        mVolume->setValue(settingNumber(m, "volume"));
        mList->sync(m.notifications, m.live, (int)m.held.size(), nowMs);
        const auto show = [&](artboard::Property &p, bool want, bool &applied) {
            if (want == applied && mPlaced) return;
            applied = want;
            // Opacity is the show/hide: at zero the control is also not hit-testable.
            if (!mPlaced) p.set(want ? 1.0 : 0.0);
            else p.animateTo(want ? 1.0 : 0.0, motion::fade(), Easing::EaseInOutSine, nowMs);
        };
        mClearWanted = !m.notifications.empty() && !m.live;
        show(mClear->opacity, mClearWanted, mClearApplied);
        mChipWanted = m.audio.running && m.audio.available && !m.audio.output.empty();
        if (mChipWanted) mOutput->text.set(m.audio.output, false, nowMs);
        if (mChipWanted != mChipApplied) mChipSpace.animateTo(mChipWanted ? 1.0 : 0.0, motion::move(), Easing::EaseInOutCubic, nowMs);
        show(mOutput->opacity, mChipWanted, mChipApplied);
        mOpen = m.shadeOpen;
        mPlaced = true;
        mBusy.touch(nowMs, 340.0);
    }

    void ShadeView::layout(double w, double h, double nowMs)
    {
        width.set(w);
        height.set(h);
        mChipSpace.update(nowMs);
        const double panel = std::min(w, metric::panelMax()), top = 36.0, foot = 26.0;
        mColW = panel - 2 * space::pad();
        mColX = (w - mColW) * 0.5;

        const double gap = space::gap(), tileH = h <= metric::shortScreen() ? 56.0 : 64.0, sliderH = metric::touchTarget();
        const int cols = mColW >= 480.0 ? 3 : 2;  // each tile keeps room for its label
        const double tileW = (mColW - gap * (cols - 1)) / cols;
        const std::shared_ptr<Tile> tiles[6] = {mWifi, mBluetooth, mDnd, mLive, mMotion, mLock};
        double y = 0.0;
        for (int i = 0; i < 6; ++i)
        {
            tiles[i]->x.set((i % cols) * (tileW + gap));
            tiles[i]->y.set(y + (i / cols) * (tileH + gap));
            tiles[i]->width.set(tileW);
            tiles[i]->height.set(tileH);
        }
        y += ((6 + cols - 1) / cols) * (tileH + gap) + 4.0;
        const double sx = 8.0, sw = mColW - 2 * sx, chipW = std::min(168.0, mColW * 0.34);
        mBrightness->x.set(sx);
        mBrightness->y.set(y);
        mBrightness->width.set(sw);
        mBrightness->height.set(sliderH);
        y += sliderH + 4.0;
        mVolume->x.set(sx);
        mVolume->y.set(y);
        mVolume->width.set(sw - (chipW + 14.0) * mChipSpace.value());
        mVolume->height.set(sliderH);
        mOutput->x.set(sx + sw - chipW);
        mOutput->y.set(y);
        mOutput->width.set(chipW);
        mOutput->height.set(sliderH);
        y += sliderH + 4.0;
        mList->x.set(0);
        mList->y.set(y);
        mList->width.set(mColW);
        const double listH = mList->contentHeight();
        mList->height.set(listH);
        mClear->width.set(92.0);
        mClear->height.set(32.0);
        mClear->x.set(mColW - 92.0);
        mClear->y.set(y + 4.0);
        const double total = y + listH;
        mContent->width.set(mColW);
        mContent->height.set(total);

        // The sheet is as high as what is on it, up to the screen; it grows and shrinks eased, except
        // while nobody can see it.
        const double want = std::min(h - metric::statusBar(), top + total + foot);
        if (std::fabs(want - mSheetTarget) > 0.5)
        {
            const bool first = mSheetTarget < 0.0 || !mOpen;
            mSheetTarget = want;
            if (first) mSheetH.set(want);
            else mSheetH.animateTo(want, motion::move(), Easing::EaseInOutCubic, nowMs);
            mBusy.touch(nowMs, 340.0);
        }
        mSheetH.update(nowMs);
        mScroll->x.set(mColX);
        mScroll->y.set(top);
        mScroll->width.set(mColW + 11.0);  // the scroll bar runs in the sheet's own margin
        mScroll->height.set(std::max(0.0, mSheetH.value() - top - foot));
        mScroll->setContentHeight(total);
    }

    bool ShadeView::handleGesture(const artboard::Gesture &g, const artboard::Point &local)
    {
        const double panel = mColW + 2 * space::pad();
        const bool outside = local.y > mSheetH.value() || std::fabs(local.x - width.value() * 0.5) > panel * 0.5;
        if (g.type == artboard::Gesture::Type::Click && outside) mDispatch("shade close");
        return true;
    }

    void ShadeView::onPaint(artboard::IRenderTarget &t) const
    {
        const double w = width.value(), h = mSheetH.value(), panel = mColW + 2 * space::pad();
        // Drawn from above the screen, so only its lower corners are round.
        fillRounded(t, {(w - panel) * 0.5, -space::u(5), panel, h + space::u(5)}, radius::sheet(), surface::sheet());
        // The handle: where a finger pushes the sheet back up.
        fillRounded(t, {(w - 44.0) * 0.5, h - 16.0, 44.0, 5.0}, radius::pill(), palette::whiteAlpha(0.30));
    }
}
}
