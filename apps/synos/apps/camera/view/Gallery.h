/*
 *  synos.camera — the gallery: every take with its versions, its jobs and what can be done with it (R-CAM-12, R-CAM-13).
 *
 *  A take is one row. A touch opens it: more words and the buttons. A row's height is one eased number, and the rows stand
 *  one under the other from those LIVE heights, so a take that comes, opens or goes moves the others by travelling.
 */
#pragma once
#include "Controls.h"

namespace arstro
{
namespace camera
{
    /** A little picture that fills its tile and is cut, never stretched; without one the tile is dark. */
    inline void paintCovering(artboard::IRenderTarget &t, cairo_surface_t *picture, const artboard::Rect &b, double r)
    {
        fillRounded(t, b, r, surface::field());
        auto *cairo = dynamic_cast<artboard::CairoTarget *>(&t);
        if (!picture || !cairo) return;
        const double iw = cairo_image_surface_get_width(picture), ih = cairo_image_surface_get_height(picture), k = std::max(b.w / iw, b.h / ih);
        t.save();
        roundedRectPath(t, b, r);
        t.clipPath();
        cairo_t *c = cairo->context();
        cairo_translate(c, b.x + (b.w - iw * k) * 0.5, b.y + (b.h - ih * k) * 0.5);
        cairo_scale(c, k, k);
        cairo_set_source_surface(c, picture, 0, 0);
        cairo_paint(c);
        t.restore();
    }
    inline cairo_surface_t *loadPicture(const std::string &file)
    {
        cairo_surface_t *s = cairo_image_surface_create_from_png(file.c_str());
        if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS && cairo_image_surface_get_width(s) > 0) return s;
        cairo_surface_destroy(s);
        return nullptr;
    }

    /** A button in a take: a quiet pill, 44 dp seen and 56 to touch. */
    class TakeButton : public Pressable
    {
    public:
        std::string id;
        TakeButton(std::string what, std::string label) : id(std::move(what)), mLabel(std::move(label)) {}
        void setLabel(const std::string &s) { mLabel = s; }
        const std::string &label() const { return mLabel; }
        bool outlined = false, danger = false;
        double wide() const { return std::max(look::press(), ruler().measureText(mLabel, type::label(), font::sansMedium()) + 32.0); }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double a = 1.0 - (1.0 - look::disabled()) * disabledAmount(), k = 1.0 - 0.03 * pressAmount(), w = width.value(), h = height.value();
            const artboard::Rect r{w * (1 - k) * 0.5, (h - 44.0 * k) * 0.5, w * k, 44.0 * k};
            fillRounded(t, r, radius::chip(), withAlpha(palette::whiteAlpha((outlined ? 0.0 : 0.07) + 0.07 * pressAmount()), a));
            if (outlined)
            {
                roundedRectPath(t, {r.x + 0.5, r.y + 0.5, r.w - 1.0, r.h - 1.0}, radius::chip());
                t.setStroke(palette::whiteAlpha(0.16 * a), 1.0);
                t.strokePath();
            }
            drawLabel(t, mLabel, r.x, h * 0.5, r.w, type::label(), font::sansMedium(), withAlpha(danger ? artboard::Color::hex(0xF08A84) : palette::foreground(), a), Align::Center);
        }

    private:
        std::string mLabel;
    };

    class TakeRow : public Pressable
    {
    public:
        std::function<void(const std::string &take, const std::string &what, int job)> onAct;
        bool open = false;
        std::string heading;  // "TODAY · 3 TAKES", for the first of its day
        double target = 0;    // the height it needs, from arrange()
        double goal = 0;      // the height it travels to

        explicit TakeRow(const Take &t) : mTake(t)
        {
            clipToBounds = true;  // while it opens and closes
            mCopy = button("copy", "Lossless copy");
            mCopy->outlined = true;
            for (const auto &a : {std::pair<const char *, const char *>{"play", "Play"}, {"rename", "Rename"}, {"note", "Note"}, {"good", "Good"}, {"check", "Check again"},
                                  {"convert", "Convert"}, {"export", "Export"}, {"remove", "Remove"}})
            {
                mActions.push_back(button(a.first, a.second));
                mActions.back()->opacity.set(0.0);
            }
            mActions.back()->danger = true;
        }
        ~TakeRow() override { if (mThumb) cairo_surface_destroy(mThumb); }
        const Take &take() const { return mTake; }

        void show(const Take &t, bool recording)
        {
            if (t.thumb != mTake.thumb && mThumb) { cairo_surface_destroy(mThumb); mThumb = nullptr; mThumbTried = false; }
            mTake = t;
            for (auto &b : mActions)
            {
                // What needs a question is not offered while a take is recorded (R-CAM-7).
                const bool asks = b->id != "good" && b->id != "check";
                b->enabled = open && !(recording && asks) && !t.recording && (b->id != "check" || t.canCheck);
                if (b->id == "play") b->setLabel(t.photo ? "View" : "Play");
                if (b->id == "good") b->setLabel(t.good ? "Not good" : "Good");
            }
            mWait = recording && open;
            mPlays = !recording && !t.recording;
        }
        static constexpr double kHeadingH = 34.0;
        double top() const { return heading.empty() ? 0.0 : kHeadingH; }

        void arrange(double w)
        {
            const double right = w;
            mThumbBox = {0, 0, look::press(), look::press()};
            mX = mThumbBox.w + 12.0;
            mTextW = right - mX;
            double y = top() + 10.0;
            const double begin = y;
            mNameY = y + 10.0;
            mInfoY = y + 30.0;
            y += 42.0;
            // the versions, as chips that wrap
            mChips.clear();
            double x = mX;
            for (const Version &v : mTake.versions)
            {
                const std::string s = v.label + (v.size.empty() ? "" : " \xC2\xB7 " + v.size) + (v.checked ? " \xC2\xB7 checked" : "");
                const double cw = ruler().measureText(s, type::caption(), font::sans()) + 18.0;
                if (x > mX && x + cw > mX + mTextW) { x = mX; y += 30.0; }
                mChips.push_back({s, {x, y, cw, 24.0}, v.checked});
                x += cw + 6.0;
            }
            if (!mChips.empty()) y += 24.0;
            mNote.clear();
            if (!mTake.note.empty())
            {
                mNote = linesOf(mTake.note, mTextW, type::label(), open ? 6 : 1);
                mNoteY = y + 8.0;
                y = mNoteY + 18.0 * (double)mNote.size();
            }
            mCopy->width.set(mCopy->wide());
            mCopy->height.set(look::press());
            mCopy->x.set(mX);
            if (mTake.canCopy) { mCopy->y.set(y + 2.0); y += 2.0 + look::press(); }  // where it was while it fades
            mThumbBox.y = begin;

            // the jobs: a running one is a bar, a failed one says why, whole
            mJobs.resize(mTake.jobs.size());
            for (size_t i = 0; i < mTake.jobs.size(); ++i)
            {
                JobBox &j = mJobs[i];
                const JobLine &l = mTake.jobs[i];
                const std::string what = l.failed ? "retry" : "cancel", label = l.failed ? "Try again" : "Stop";
                if (!j.button) j.button = button("", "");
                j.button->id = what + std::to_string(l.id);
                j.button->setLabel(label);
                const int id = l.id;
                j.button->onTap = [this, what, id] { if (onAct) onAct(mTake.name, what, id); };
                const double bw = j.button->wide(), textW = right - mX - bw - 12.0;
                j.lines = linesOf(l.text, textW, look::subSize());
                const double words = (l.running ? 14.0 : 0.0) + look::subLine() * (double)j.lines.size(), h = std::max(look::press(), words + 8.0);
                j.y = y + 6.0 + (h - words) * 0.5;
                j.w = textW;
                j.button->width.set(bw);
                j.button->height.set(look::press());
                j.button->x.set(right - bw);
                j.button->y.set(y + 6.0 + (h - look::press()) * 0.5);
                y += 6.0 + h;
            }
            if (mShownJobs != mTake.jobs.size()) { mShownJobs = mTake.jobs.size(); adopt(); }

            // opened
            mMore.clear();
            if (open)
            {
                std::string more = mTake.more;
                if (!mTake.markers.empty())
                {
                    more += "\nMarkers: ";
                    for (size_t i = 0; i < mTake.markers.size(); ++i) more += (i ? ", " : "") + mTake.markers[i];
                }
                if (mWait) more += "\nWhat asks a question waits until the recording has ended.";
                mMore = linesOf(mTake.name + "\n" + more, right - mX, look::subSize());  // the name whole: above it may be cut
                mMoreY = y + 10.0;
                y = mMoreY + look::subLine() * (double)mMore.size() + 4.0;
                double ax = 0;
                for (auto &b : mActions)
                {
                    const double bw = b->wide();
                    if (ax > 0 && ax + bw > right) { ax = 0; y += look::press(); }
                    b->x.set(ax);
                    b->y.set(y);
                    b->width.set(bw);
                    b->height.set(look::press());
                    ax += bw + space::gap();
                }
                y += look::press() - 4.0;
            }
            target = std::max(y, begin + mThumbBox.h) + 10.0;
        }
        void loadThumb()
        {
            if (mThumb || mThumbTried || mTake.thumb.empty()) return;
            mThumbTried = true;
            mThumb = loadPicture(mTake.thumb);
        }
        bool wantsThumb() const { return !mThumb && !mThumbTried && !mTake.thumb.empty(); }

        void trace(std::ostream &out) const
        {
            const artboard::Transform w = worldTransform();
            const auto line = [&](const char *what, const std::string &id, const std::string &value, const artboard::Rect &r, bool on) {
                out << what << " page=gallery take=" << svc::quoteValue(mTake.name) << " id=" << id << " value=" << svc::quoteValue(value) << " x=" << std::lround(w.e + r.x) << " y=" << std::lround(w.f + r.y)
                    << " w=" << std::lround(r.w) << " h=" << std::lround(r.h) << " enabled=" << (on ? "true" : "false") << "\n";
            };
            std::string chips;
            for (const Chip &c : mChips) chips += (chips.empty() ? "" : " | ") + c.text;
            line("thumb", "thumb", "", mThumbBox, mPlays);
            line("take", "row", chips, {0, top(), width.value(), 40.0}, true);
            for (const JobLine &j : mTake.jobs) line("job", std::to_string(j.id), j.text, {}, j.running);
            for (const auto &c : children())
                if (const auto *b = static_cast<const TakeButton *>(c.get()); !b->isFadedOut())
                    line("button", b->id, b->label(), {b->x.value(), b->y.value(), b->width.value(), b->height.value()}, b->enabled);
        }

        void advance(double nowMs) override
        {
            const auto fadeTo = [&](TakeButton &b, bool on, bool &was) {
                if (on != was) b.opacity.animateTo(on ? 1.0 : 0.0, on ? motion::fade() : 130.0, artboard::Easing::EaseInOutSine, nowMs);
                was = on;
            };
            for (auto &b : mActions) { bool was = mOpenShown; fadeTo(*b, open, was); }
            if (open != mOpenShown) mMoreIn.animateTo(open ? 1.0 : 0.0, open ? motion::fade() : 130.0, artboard::Easing::EaseInOutSine, nowMs);
            mOpenShown = open;
            fadeTo(*mCopy, mTake.canCopy, mCopyShown);
            mCopy->enabled = mTake.canCopy;
            mMoreIn.update(nowMs);
            mGood.update(nowMs);
            if (mTake.good != mGoodShown) { mGoodShown = mTake.good; mGood.animateTo(mGoodShown ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            for (size_t i = 0; i < mJobs.size(); ++i)
            {
                const double p = i < mTake.jobs.size() ? mTake.jobs[i].progress : 0.0;
                if (p < mJobs[i].goal) mJobs[i].bar.set(p);        // a new phase begins at its beginning
                else if (p > mJobs[i].goal) mJobs[i].bar.animateTo(p, 900.0, artboard::Easing::EaseInOutSine, nowMs);  // the service speaks once a second
                mJobs[i].goal = p;
                mJobs[i].bar.update(nowMs);
            }
            Pressable::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return p.y >= top() && localBounds().contains(p); }
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            if ((g.type == T::Click || g.type == T::DoubleClick) && mPlays && mThumbBox.contains(local)) { if (onAct) onAct(mTake.name, "play", 0); return true; }
            return Pressable::handleGesture(g, local);
        }

        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), h = height.value();
            t.clipRect(0, 0, w, h);  // while it opens and closes
            if (!heading.empty()) drawLabel(t, heading, 0, 17.0, w, type::micro(), font::sansSemiBold(), look::small(), Align::Left, 0.13 * type::micro());
            if (pressAmount() > 0) fillRounded(t, {0, top(), w, h - top()}, radius::tile(), palette::whiteAlpha(0.04 * pressAmount()));
            if (heading.empty()) fillRounded(t, {0, 0, w, 1.0}, 0.0, surface::hairline());
            paintThumb(t);
            const double nameW = std::min(mTextW - 62.0 * mGood.value(), ruler().measureText(mTake.name, type::body(), font::sansMedium()) + 1.0);
            drawLabel(t, mTake.name, mX, mNameY, nameW, type::body(), font::sansMedium(), palette::foreground());
            if (mGood.value() > 0)
            {
                const double x = mX + nameW + 10.0;
                drawIcon(t, icons::kCheck, {x, mNameY - 8.0, 16.0, 16.0}, withAlpha(palette::success(), mGood.value()));
                drawLabel(t, "good", x + 20.0, mNameY, 40.0, type::caption(), font::sans(), withAlpha(palette::success(), mGood.value()));
            }
            drawLabel(t, mTake.info, mX, mInfoY, mTextW, look::subSize(), font::sans(), look::small());
            for (const Chip &c : mChips)
            {
                fillRounded(t, c.box, look::pillRadius(), c.checked ? mix(palette::card(), palette::success(), 0.26) : palette::whiteAlpha(0.08));
                drawLabel(t, c.text, c.box.x + 9.0, c.box.y + 12.0, c.box.w - 17.0, type::caption(), font::sans(), c.checked ? palette::white() : look::onGlass());
            }
            for (size_t i = 0; i < mNote.size(); ++i)
                drawLabel(t, mNote[i], mX, mNoteY + 9.0 + 18.0 * (double)i, mTextW, type::label(), font::sans(), look::onGlass());
            for (size_t i = 0; i < mJobs.size() && i < mTake.jobs.size(); ++i)
            {
                const JobBox &j = mJobs[i];
                double y = j.y;
                if (mTake.jobs[i].running)
                {
                    const double bw = std::min(220.0, j.w), v = j.bar.value() * bw;
                    fillRounded(t, {mX, y, bw, 6.0}, radius::pill(), palette::whiteAlpha(0.10));
                    if (v > 6.0) fillRounded(t, {mX, y, v, 6.0}, radius::pill(), palette::primary());
                    y += 14.0;
                }
                for (const std::string &l : j.lines)
                {
                    drawLabel(t, l, mX, y + look::subLine() * 0.5, j.w + 1.0, look::subSize(), font::sans(), mTake.jobs[i].failed ? artboard::Color::hex(0xF08A84) : look::onGlass());
                    y += look::subLine();
                }
            }
            for (size_t i = 0; i < mMore.size(); ++i)
                drawLabel(t, mMore[i], mX, mMoreY + look::subLine() * ((double)i + 0.5), w - mX + 1.0, look::subSize(), font::sans(), withAlpha(look::small(), mMoreIn.value()));
        }

    private:
        struct Chip { std::string text; artboard::Rect box; bool checked; };
        struct JobBox
        {
            std::shared_ptr<TakeButton> button;
            std::vector<std::string> lines;
            double y = 0, w = 0, goal = 0;
            artboard::Property bar{0.0};
        };
        std::shared_ptr<TakeButton> button(const std::string &what, const std::string &label)
        {
            auto b = std::make_shared<TakeButton>(what, label);
            TakeButton *raw = b.get();
            b->onTap = [this, raw] { if (onAct) onAct(mTake.name, raw->id, 0); };
            addChild(b);
            return b;
        }
        void adopt()
        {
            clearChildren();
            addChild(mCopy);
            for (auto &b : mActions) addChild(b);
            for (auto &j : mJobs) addChild(j.button);
        }
        void paintThumb(artboard::IRenderTarget &t) const
        {
            paintCovering(t, mThumb, mThumbBox, 10.0);
            if (mTake.photo || !mPlays) return;
            const double d = 26.0, x = mThumbBox.x + (mThumbBox.w - d) * 0.5, y = mThumbBox.y + (mThumbBox.h - d) * 0.5;
            fillRounded(t, {x, y, d, d}, radius::pill(), look::glass());
            drawIcon(t, icons::kPlay, {x + 6.0, y + 5.0, 16.0, 16.0}, palette::white());
        }

        Take mTake;
        std::shared_ptr<TakeButton> mCopy;
        std::vector<std::shared_ptr<TakeButton>> mActions;
        std::vector<Chip> mChips;
        std::vector<std::string> mNote, mMore;
        std::vector<JobBox> mJobs;
        size_t mShownJobs = 0;
        artboard::Rect mThumbBox{};
        cairo_surface_t *mThumb = nullptr;
        double mX = 0, mTextW = 0, mNameY = 0, mInfoY = 0, mNoteY = 0, mMoreY = 0;
        artboard::Property mMoreIn{0.0}, mGood{0.0};
        bool mThumbTried = false, mOpenShown = false, mCopyShown = true, mGoodShown = false, mWait = false, mPlays = false;
    };

    class GalleryList : public artboard::Segment
    {
    public:
        std::function<void(const std::string &take, const std::string &what, int job)> onAct;
        void show(const std::vector<Take> &takes, bool recording, double w, bool loose, double nowMs)
        {
            bool same = takes.size() == mRows.size();
            for (size_t i = 0; same && i < takes.size(); ++i) same = takes[i].name == mRows[i]->take().name;
            const bool placed = mPlaced;
            mPlaced = true;
            if (!same && (loose || !placed))
            {
                std::vector<std::shared_ptr<TakeRow>> next;
                for (const Take &t : takes)
                {
                    std::shared_ptr<TakeRow> r;
                    for (auto &old : mRows) if (old && old->take().name == t.name) r = std::move(old);
                    if (!r)
                    {
                        r = std::make_shared<TakeRow>(t);
                        TakeRow *raw = r.get();
                        r->onAct = [this](const std::string &n, const std::string &what, int job) { if (onAct) onAct(n, what, job); };
                        r->onTap = [this, raw] { raw->open = !raw->open; mAgain = true; };
                        r->height.set(placed ? 0.0 : -1.0);
                        if (placed) { r->opacity.set(0.0); r->opacity.animateTo(1.0, motion::move(), artboard::Easing::EaseInOutSine, nowMs); }
                    }
                    next.push_back(std::move(r));
                }
                std::vector<std::shared_ptr<TakeRow>> all = next;
                size_t at = 0;
                for (auto &old : mRows)
                {
                    if (!old) { ++at; continue; }
                    old->opacity.animateTo(0.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
                    old->height.animateTo(0.0, look::reflow(), artboard::Easing::EaseInOutCubic, nowMs);
                    old->enabled = false;
                    all.insert(all.begin() + (long)std::min(at, all.size()), old);
                    ++at;
                }
                mRows = std::move(next);
                mAll = std::move(all);
                clearChildren();
                for (auto &r : mAll) addChild(r);
            }
            std::map<std::string, int> count;
            for (const Take &t : takes) ++count[t.day];
            std::string day = "-";
            for (auto &r : mRows)
            {
                const Take *t = nullptr;
                for (const Take &x : takes) if (x.name == r->take().name) t = &x;
                if (!t) continue;
                r->heading = t->day == day ? "" : upper(t->day) + " \xC2\xB7 " + std::to_string(count[t->day]) + (count[t->day] == 1 ? " TAKE" : " TAKES");
                day = t->day;
                r->show(*t, recording);
                r->arrange(w);
                if (r->height.value() < 0 || (!placed)) { r->height.set(r->target); }
                else if (r->target != r->goal) r->height.animateTo(r->target, look::reflow(), artboard::Easing::EaseInOutCubic, nowMs);
                r->goal = r->target;
            }
            width.set(w);
        }
        /** True once after a touch opened or closed a row. */
        bool again() { const bool a = mAgain; mAgain = false; return a; }
        const std::vector<std::shared_ptr<TakeRow>> &rows() const { return mRows; }

        /** From the live heights. `from`, `to`: what is seen, so that only its thumbnails are read, one in a frame. */
        double place(double from, double to)
        {
            double y = 0;
            bool loaded = false;
            for (auto &r : mAll)
            {
                r->width.set(width.value());
                r->y.set(y);
                const double h = std::max(0.0, r->height.value());
                r->visible = y + h > from && y < to;  // what is scrolled away costs nothing
                if (r->visible && !loaded && r->wantsThumb()) { r->loadThumb(); loaded = true; }
                y += h;
            }
            mMissing = loaded;
            mFootY = y;
            y += 12.0 + 19.0 * (double)foot().size();
            height.set(y);
            return y;
        }
        bool busy() const { return mMissing; }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            double y = mFootY + 21.0;
            for (const std::string &l : foot())
            {
                drawLabel(t, l, 0, y, width.value() + 1.0, type::label(), font::sans(), look::small());
                y += 19.0;
            }
        }

    private:
        const std::vector<std::string> &foot() const
        {
            return linesOf("A take keeps every version of itself together. A raw is deleted only after its lossless copy was decoded and found identical.", width.value(), type::label());
        }
        double mFootY = 0;
        static std::string upper(std::string s) { for (char &c : s) c = (char)std::toupper((unsigned char)c); return s; }
        std::vector<std::shared_ptr<TakeRow>> mRows, mAll;
        bool mPlaced = false, mAgain = false, mMissing = false;
    };
}
}
