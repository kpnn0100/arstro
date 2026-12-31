/*
 *  synos.patchbay — MatrixView: the squares, with the names pinned (R-PATCH-3, R-PATCH-6, R-PATCH-10, R-PATCH-14).
 *
 *  One self-drawn Segment, because a 30 × 30 graph would be 900 children to advance each frame, and because
 *  one finger must be able to pan both ways from any square. It draws only the squares it shows.
 *
 *  Rows and columns are LANES: each has an eased place (in units of its index) and an eased opacity, so a
 *  node that opens lets its channels slide out from under it, and one that leaves fades on its way. A
 *  square is where two lanes meet and is as visible as both.
 */
#pragma once
#include "PatchModel.h"
#include "Parts.h"
#include <map>

namespace arstro
{
namespace patchbay
{
    using namespace arstro::parts;

    /** One direction of a scroll: follows the finger, then decays, then springs back from past an end. */
    class Pan
    {
    public:
        double value() const { return mAt; }
        bool held() const { return mHeld; }
        bool moving() const { return mHeld || mBacking || mMomentum.moving(); }
        void setLimit(double v) { mLimit = std::max(0.0, v); }
        double limit() const { return mLimit; }
        void stop() { mMomentum.stop(); }
        void grab() { mHeld = true; mFrom = mAt; }
        void drag(double by)
        {
            const double raw = mFrom - by;
            if (mLimit <= 0.0) return;   // nothing beyond the edge to look for
            mAt = raw < 0.0 ? raw * 0.5 : raw > mLimit ? mLimit + (raw - mLimit) * 0.5 : raw;
        }
        void fling(double speed) { if (mLimit > 0.0) mMomentum.fling(-speed); }
        void release() { mHeld = false; }
        void advance(double dt)
        {
            if (mHeld) { mBacking = false; return; }
            if (mAt < -0.01 || mAt > mLimit + 0.01)
            {
                if (!mBacking) { mBack.reset(mAt); mBacking = true; }
                mBack.setTarget(mAt < 0.0 ? 0.0 : mLimit);
                mAt = mBack.advance(dt, motion::springFast());
                mMomentum.stop();
                if (!mBack.isMoving(0.3)) { mAt = mBack.target(); mBacking = false; }
                return;
            }
            mBacking = false;
            mAt += mMomentum.step(dt);
        }

    private:
        double mAt = 0.0, mFrom = 0.0, mLimit = 0.0;
        bool mHeld = false, mBacking = false;
        kit::Momentum mMomentum;
        artboard::Spring mBack{0.0};
    };

    class MatrixView : public artboard::Segment
    {
    public:
        static constexpr double kCellH = 52.0, kCellMin = 92.0, kCellMax = 200.0, kGap = 4.0, kIndent = 16.0;

        std::function<void(const std::string &row, const std::string &col)> onCell;
        std::function<void(bool row, const std::string &key)> onName;
        artboard::Color tint;
        double side = space::margin();     // the screen edge
        double head = 64.0;                // height of the names on top

        /** The page changed. The first one is only placed: the view itself is fading in. */
        void sync(const Page &p, double nowMs)
        {
            lanes(mRows, p.rows, nowMs);
            lanes(mCols, p.cols, nowMs);
            for (size_t r = 0; r < p.rows.size(); ++r)
                for (size_t c = 0; c < p.cols.size(); ++c) mCells[{p.rows[r].key, p.cols[c].key}].aim(p.at(r, c), nowMs, mPlaced);
            mPlaced = true;
        }
        bool animating() const
        {
            if (mX.moving() || mY.moving()) return true;
            for (const auto &c : mCells)
                if (c.second.now.pending) return true;
            return false;
        }
        /** Where the last row ends, from the live places: the note stands under it. */
        double contentBottom() const
        {
            double b = head;
            for (const Lane &l : mRows)
                if (!l.leaving) b = std::max(b, head + (l.at.value() + 1.0) * (kCellH + kGap));
            return b;
        }

        void advance(double nowMs) override
        {
            const double dt = mLast < 0 ? 0.0 : std::min(0.05, (nowMs - mLast) / 1000.0);
            mLast = nowMs;
            mNow = nowMs;
            for (auto *side : {&mRows, &mCols})
                for (auto l = side->begin(); l != side->end();)
                {
                    l->at.update(nowMs);
                    l->alpha.update(nowMs);
                    l->open.update(nowMs);
                    if (l->leaving && l->alpha.value() <= 0.0) l = side->erase(l);
                    else ++l;
                }
            for (auto c = mCells.begin(); c != mCells.end();)
            {
                c->second.update(nowMs);
                if (find(mRows, c->first.first) && find(mCols, c->first.second)) ++c;
                else c = mCells.erase(c);
            }
            mCellW.update(nowMs);
            place(nowMs);
            mX.advance(dt);
            mY.advance(dt);
            if ((mX.moving() && !mX.held()) || (mY.moving() && !mY.held())) kit::Momentum::keepDrawing(nowMs);
            if (mDown != mDownShown)
            {
                mDownShown = mDown;
                mPress.animateTo(mDown ? 1.0 : 0.0, mDown ? motion::press() : motion::fade(), artboard::Easing::EaseOutCubic, nowMs);
            }
            mPress.update(nowMs);
            artboard::Segment::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }

        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override
        {
            using T = artboard::Gesture::Type;
            switch (g.type)
            {
            case T::Down:
                // A touch that stops a moving matrix is not a tap on what happened to be under it.
                mSwallow = mX.moving() || mY.moving();
                mX.stop();
                mY.stop();
                mHit = hit(local);
                mDown = !mSwallow && mHit.what != Hit::Nothing;
                return true;
            case T::DragStart:
                mDown = false;
                mX.grab();
                mY.grab();
                [[fallthrough]];
            case T::Drag:
                mX.drag(g.pos.x - g.start.x);
                mY.drag(g.pos.y - g.start.y);
                return true;
            case T::Fling:
                mX.fling(g.velocity.x);
                mY.fling(g.velocity.y);
                return true;
            case T::Up:
            case T::Drop:
                mDown = false;
                mX.release();
                mY.release();
                return true;
            case T::Click:
            case T::DoubleClick:
            {
                const Hit h = hit(local);
                if (mSwallow || h.what == Hit::Nothing || h.what != mHit.what || h.row != mHit.row || h.col != mHit.col) return true;
                if (h.what == Hit::Square) { if (onCell) onCell(h.row, h.col); }
                else if (onName) onName(h.what == Hit::RowName, h.what == Hit::RowName ? h.row : h.col);
                return true;
            }
            default: return false;
            }
        }

        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), h = height.value(), left = side + names(), cw = mCellW.value();
            // the squares
            t.save();
            t.clipRect(left, head, w - left, h - head);
            for (const Lane &r : mRows)
                for (const Lane &c : mCols)
                {
                    const artboard::Rect box{left + c.at.value() * (cw + kGap) - mX.value(), head + r.at.value() * (kCellH + kGap) - mY.value(), cw, kCellH};
                    if (box.x > w || box.x + box.w < left || box.y > h || box.y + box.h < head) continue;
                    const auto s = mCells.find({r.line.key, c.line.key});
                    if (s != mCells.end()) square(t, box, s->second, r.alpha.value() * c.alpha.value(), pressOf(Hit::Square, r.line.key, c.line.key));
                }
            t.restore();
            // the names on the left
            t.save();
            t.clipRect(0, head, left, h - head);
            for (const Lane &r : mRows)
            {
                const double y = head + r.at.value() * (kCellH + kGap) - mY.value();
                if (y > h || y + kCellH < head) continue;
                rowName(t, r, y, pressOf(Hit::RowName, r.line.key, ""));
            }
            t.restore();
            // the names on top
            t.save();
            t.clipRect(left, 0, w - left, head);
            for (const Lane &c : mCols)
            {
                const double x = left + c.at.value() * (cw + kGap) - mX.value();
                if (x > w || x + cw < left) continue;
                colName(t, c, x, cw, pressOf(Hit::ColName, "", c.line.key));
            }
            t.restore();
            // An edge only where something has gone under it.
            fillRounded(t, {left - 1.0, head, 1.0, h - head}, 0, withAlpha(surface::hairline(), std::clamp(mX.value() / 16.0, 0.0, 1.0)));
            fillRounded(t, {side, head - 1.0, w - side, 1.0}, 0, withAlpha(surface::hairline(), std::clamp(mY.value() / 16.0, 0.0, 1.0)));
            // Bars only when there is something to scroll.
            bar(t, mY, h - head, [&](double at, double len) { return artboard::Rect{w - 5.0, head + at, 3.0, len}; });
            bar(t, mX, w - left, [&](double at, double len) { return artboard::Rect{left + at, h - 4.0, len, 3.0}; });
        }

    private:
        struct Lane
        {
            Line line;
            artboard::Property at{0.0}, alpha{0.0}, open{0.0};
            bool leaving = false;
        };
        struct Square
        {
            Cell now;
            artboard::Property dot{0.0}, size{0.3}, ring{0.0}, no{0.0}, wait{0.0}, theirs{0.0};
            bool placed = false;

            void aim(const Cell &c, double nowMs, bool animate)
            {
                if (placed && c == now) return;
                now = c;
                const bool on = c.mark == Cell::Mark::On, part = c.mark == Cell::Mark::Part;
                const auto to = [&](artboard::Property &p, double v, double ms, artboard::Easing e) {
                    if (animate && placed) p.animateTo(v, ms, e, nowMs);
                    else p.set(v);
                };
                to(dot, on || part ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine);
                to(size, on ? 1.0 : part ? 0.5 : c.pending ? 0.6 : 0.3, 220.0, on ? artboard::Easing::EaseOutBack : artboard::Easing::EaseInOutCubic);
                to(ring, part ? 1.0 : c.mark == Cell::Mark::Kept ? 0.7 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine);
                to(no, c.refused ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine);
                to(wait, c.pending ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine);
                to(theirs, c.foreign ? 1.0 : 0.0, motion::fade(), artboard::Easing::EaseInOutSine);
                placed = true;
            }
            void update(double nowMs)
            {
                for (artboard::Property *p : {&dot, &size, &ring, &no, &wait, &theirs}) p->update(nowMs);
            }
        };
        struct Hit
        {
            enum What { Nothing, Square, RowName, ColName } what = Nothing;
            std::string row, col;
        };

        double names() const { return std::clamp(width.value() * 0.2, 156.0, 232.0); }

        static const Lane *find(const std::vector<Lane> &lanes, const std::string &key)
        {
            for (const Lane &l : lanes)
                if (l.line.key == key) return &l;
            return nullptr;
        }

        void lanes(std::vector<Lane> &lanes, const std::vector<Line> &lines, double nowMs)
        {
            const double ms = motion::move();
            double home = 0.0;   // where the lane before this one stands: channels come out from under their node
            std::vector<Lane> next;
            for (size_t i = 0; i < lines.size(); ++i)
            {
                const auto had = std::find_if(lanes.begin(), lanes.end(), [&](const Lane &l) { return l.line.key == lines[i].key; });
                Lane l;
                if (had != lanes.end()) l = *had;
                l.line = lines[i];
                if (!mPlaced)
                {
                    l.at.set((double)i);
                    l.alpha.set(1.0);
                }
                else
                {
                    if (had == lanes.end()) l.at.set(home);
                    l.at.animateTo((double)i, ms, had == lanes.end() ? artboard::Easing::EaseOutCubic : artboard::Easing::EaseInOutCubic, nowMs);
                    if (l.leaving || had == lanes.end()) l.alpha.animateTo(1.0, ms, artboard::Easing::EaseInOutSine, nowMs);
                    l.open.animateTo(lines[i].open ? 1.0 : 0.0, ms, artboard::Easing::EaseInOutCubic, nowMs);
                }
                l.leaving = false;
                home = l.at.value();
                next.push_back(l);
            }
            // One that left goes on moving, toward the lane it stood behind, and fades on the way.
            double before = 0.0;
            for (const Lane &old : lanes)
            {
                const auto still = std::find_if(lines.begin(), lines.end(), [&](const Line &l) { return l.key == old.line.key; });
                if (still != lines.end()) { before = (double)(still - lines.begin()); continue; }
                Lane l = old;
                if (!l.leaving)
                {
                    l.leaving = true;
                    l.at.animateTo(before, ms, artboard::Easing::EaseInCubic, nowMs);
                    l.alpha.animateTo(0.0, ms, artboard::Easing::EaseInOutSine, nowMs);
                }
                next.insert(next.begin(), l);   // drawn first: under the ones that stay
            }
            lanes = std::move(next);
        }

        void place(double nowMs)
        {
            size_t n = 0, m = 0;
            for (const Lane &c : mCols) n += !c.leaving;
            for (const Lane &r : mRows) m += !r.leaving;
            const double room = width.value() - 2.0 * side - names();
            if (!n || room <= 0.0) return;
            const double want = std::clamp((room - kGap * (double)(n - 1)) / (double)n, kCellMin, kCellMax);
            if (want != mCellWant)
            {
                // The screen's first size, and a turned screen, are placed; another count of columns travels.
                if (mCellWant <= 0.0 || width.value() != mWidth) mCellW.set(want);
                else mCellW.animateTo(want, motion::move(), artboard::Easing::EaseInOutCubic, nowMs);
                mCellWant = want;
                mWidth = width.value();
            }
            mX.setLimit((double)n * (want + kGap) - kGap - room);
            mY.setLimit((double)m * (kCellH + kGap) - (height.value() - head));
        }

        Hit hit(const artboard::Point &p) const
        {
            const double left = side + names(), cw = mCellW.value();
            Hit h;
            if (p.y < 0.0 || p.y > height.value()) return h;
            const Lane *row = nullptr, *col = nullptr;
            // The gap belongs to its neighbours: no finger falls between two squares.
            for (const Lane &r : mRows)
            {
                const double y = p.y - (head + r.at.value() * (kCellH + kGap) - mY.value());
                if (!r.leaving && p.y >= head && y >= -kGap * 0.5 && y < kCellH + kGap * 0.5) row = &r;
            }
            for (const Lane &c : mCols)
            {
                const double x = p.x - (left + c.at.value() * (cw + kGap) - mX.value());
                if (!c.leaving && p.x >= left && x >= -kGap * 0.5 && x < cw + kGap * 0.5) col = &c;
            }
            if (row && col) h = {Hit::Square, row->line.key, col->line.key};
            else if (row && p.x < left && row->line.opens) h = {Hit::RowName, row->line.key, ""};
            else if (col && p.y < head && col->line.opens) h = {Hit::ColName, "", col->line.key};
            return h;
        }
        double pressOf(typename Hit::What what, const std::string &row, const std::string &col) const
        {
            return mHit.what == what && mHit.row == row && mHit.col == col ? mPress.value() : 0.0;
        }

        void square(artboard::IRenderTarget &t, const artboard::Rect &b, const Square &s, double alpha, double press) const
        {
            if (alpha <= 0.0 || s.now.mark == Cell::Mark::None) return;
            const double on = s.dot.value(), no = s.no.value(), wait = s.wait.value();
            const double breath = 0.5 - 0.5 * std::cos(std::fmod(mNow, 1200.0) / 1200.0 * 2.0 * 3.14159265358979);
            const artboard::Color ink = mix(tint, palette::secondaryForeground(), 0.75 * s.theirs.value());
            artboard::Color fill = mix(palette::whiteAlpha(0.06), withAlpha(ink, 0.22), std::max(on, 0.4 * wait));
            fill = mix(fill, palette::whiteAlpha(0.02), no);
            fillRounded(t, b, radius::chip(), withAlpha(fill, alpha));
            fillRounded(t, b, radius::chip(), palette::whiteAlpha(0.07 * press * alpha));
            if (no > 0.0)
            {
                // The design's crossed-out square: an outline and one diagonal.
                roundedRectPath(t, {b.x + 0.5, b.y + 0.5, b.w - 1.0, b.h - 1.0}, radius::chip());
                t.setStroke(palette::whiteAlpha(0.10 * no * alpha), 1.0);
                t.strokePath();
                t.beginPath();
                t.moveTo(b.x + 4.0, b.y + 4.0);
                t.lineTo(b.x + b.w - 4.0, b.y + b.h - 4.0);
                t.setStroke(palette::whiteAlpha(0.30 * no * alpha), 1.5);
                t.strokePath();
            }
            const double cx = b.x + b.w * 0.5, cy = b.y + b.h * 0.5, d = 18.0 * s.size.value();
            // Waiting: the mark breathes. One being made is only a hint of it, one being taken away dims.
            const double lit = std::max(on * (1.0 - wait * (0.35 + 0.35 * breath)), wait * (1.0 - on) * (0.30 + 0.45 * breath));
            fillRounded(t, {cx - d * 0.5, cy - d * 0.5, d, d}, radius::pill(), withAlpha(ink, lit * alpha));
            const double ring = std::max(s.ring.value(), wait * (1.0 - on) * 0.6);
            if (ring > 0.0)
            {
                roundedRectPath(t, {cx - 9.0, cy - 9.0, 18.0, 18.0}, radius::pill());
                t.setStroke(withAlpha(ink, ring * alpha), 1.75);
                t.strokePath();
            }
        }

        /** Points right when closed and turns to point down when open. */
        static void chevron(artboard::IRenderTarget &t, double cx, double cy, double turn, const artboard::Color &c)
        {
            const double a = turn * 3.14159265358979 * 0.5, ca = std::cos(a), sa = std::sin(a);
            const double pts[3][2] = {{-2.5, -5.0}, {2.5, 0.0}, {-2.5, 5.0}};
            t.beginPath();
            for (int i = 0; i < 3; ++i)
            {
                const double x = cx + pts[i][0] * ca - pts[i][1] * sa, y = cy + pts[i][0] * sa + pts[i][1] * ca;
                if (i) t.lineTo(x, y);
                else t.moveTo(x, y);
            }
            t.setStroke(c, 1.75);
            t.strokePath();
        }

        void rowName(artboard::IRenderTarget &t, const Lane &r, double y, double press) const
        {
            const double a = r.alpha.value() * (r.line.away ? 0.5 : 1.0), x = side + (r.line.channel ? kIndent : 0.0);
            const double w = side + names() - x - 12.0 - (r.line.opens ? 18.0 : 0.0), cy = y + kCellH * 0.5;
            fillRounded(t, {side - 8.0, y, names() + 4.0, kCellH}, radius::chip(), palette::whiteAlpha(0.07 * press));
            words(t, r.line.name, x, cy - 8.0, w, r.line.channel ? type::label() : 14.0, font::sans(), withAlpha(palette::foreground(), a));
            words(t, r.line.detail, x, cy + 9.0, w, type::caption(), font::sans(), withAlpha(kQuiet(), a));
            if (r.line.opens) chevron(t, side + names() - 18.0, cy, r.open.value(), withAlpha(palette::secondaryForeground(), a));
        }

        void colName(artboard::IRenderTarget &t, const Lane &c, double x, double cw, double press) const
        {
            const double a = c.alpha.value() * (c.line.away ? 0.5 : 1.0), size = 12.5;
            fillRounded(t, {x, 0.0, cw, head - 4.0}, radius::chip(), palette::whiteAlpha(0.07 * press));
            // Clear of the chevron on both sides, so the words stay in the middle of their column.
            const double inset = c.line.opens ? 20.0 : 4.0, bottom = head - (head > 56.0 ? 14.0 : 10.0), step = head > 56.0 ? 16.0 : 14.0;
            const std::vector<std::string> lines = wrapped(t, c.line.name, cw - 2.0 * inset, size, font::sans(), 2);
            for (size_t i = 0; i < lines.size(); ++i)
                words(t, lines[i], x + inset, bottom - step * (double)(lines.size() - i), cw - 2.0 * inset, size, font::sans(), withAlpha(palette::foreground(), a), Align::Center);
            words(t, c.line.detail, x + 4.0, bottom, cw - 8.0, type::micro(), font::sans(), withAlpha(kQuiet(), a), Align::Center);
            if (c.line.opens) chevron(t, x + cw - 11.0, bottom - step, c.open.value(), withAlpha(palette::secondaryForeground(), a));
        }

        /** The family's muted grey is for a mouse at 50 cm; the second line here must be read at arm's length. */
        static artboard::Color kQuiet() { return mix(palette::mutedForeground(), palette::secondaryForeground(), 0.5); }

        template <class F> static void bar(artboard::IRenderTarget &t, const Pan &p, double view, F &&box)
        {
            if (p.limit() <= 0.0 || view <= 0.0) return;
            const double len = std::max(32.0, view * view / (view + p.limit())), k = std::clamp(p.value() / p.limit(), 0.0, 1.0);
            fillRounded(t, box(4.0 + (view - 8.0 - len) * k, len), radius::pill(), palette::whiteAlpha(0.16));
        }

        std::vector<Lane> mRows, mCols;
        std::map<std::pair<std::string, std::string>, Square> mCells;
        Pan mX, mY;
        artboard::Property mCellW{kCellMin}, mPress{0.0};
        double mCellWant = 0.0, mWidth = 0.0, mLast = -1.0, mNow = 0.0;
        bool mPlaced = false, mDown = false, mDownShown = false, mSwallow = false;
        Hit mHit;
    };
}
}
