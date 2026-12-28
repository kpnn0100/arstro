/*
 *  synos.settings — PageView: one Page, drawn. Its title, its groups as rounded cards, its rows; it
 *  scrolls. When the model changes, a row that stays keeps its view and moves to its new place, a new one
 *  fades in, and one that is gone fades out where it stood (R-SET-13).
 */
#pragma once
#include "RowView.h"
#include <map>

namespace arstro
{
namespace settings
{
    /** A height or a place that eases to where the layout wants it. */
    struct Eased
    {
        artboard::Property at{0.0};
        double goal = 0;
        bool placed = false;
        void aim(double v, double nowMs, bool animate)
        {
            if (!placed || !animate) { at.set(v); goal = v; placed = true; }
            else if (v != goal) { goal = v; at.animateTo(v, motion::move(), artboard::Easing::EaseInOutCubic, nowMs); }
            at.update(nowMs);
        }
    };

    class GroupView : public artboard::Segment
    {
    public:
        explicit GroupView(std::string id) : id(std::move(id)) { mCard = std::make_shared<Card>(); addChild(mCard); }
        const std::string id;
        bool leaving = false;
        Eased top;
        std::vector<std::shared_ptr<RowView>> rows;  // the ones that are on the page, in order

        void show(const Group &g, bool animate, bool compact, const std::function<void(const Row &, const std::string &)> &onAction)
        {
            mTitle = upper(g.title);
            std::vector<std::shared_ptr<RowView>> next;
            for (const Row &r : g.rows)
            {
                std::shared_ptr<RowView> &v = mAll[r.id];
                const bool here = v && !v->leaving && v->fits(r);
                if (v && !v->fits(r)) { v->leaving = true; v->enabled = false; mOld.push_back(v); v = nullptr; }
                if (!v)
                {
                    v = std::make_shared<RowView>(r);
                    v->onAction = onAction;
                    v->opacity.set(0.0);
                    mCard->addChild(v);
                }
                v->compact = compact;
                v->leaving = false;
                v->show(r, animate && here);
                next.push_back(v);
            }
            for (auto &a : mAll)
                if (a.second && std::find(next.begin(), next.end(), a.second) == next.end()) { a.second->leaving = true; a.second->enabled = false; }
            rows = std::move(next);
            mAnimate = animate;
        }

        double headerH() const { return mTitle.empty() ? 0.0 : 42.0; }

        /** Places the rows; answers the group's height without the gap under it. */
        double arrange(artboard::IRenderTarget &t, double w, double nowMs, bool animate)
        {
            double y = 0;
            bool firstRow = true;
            for (const auto &r : rows)
            {
                const double h = r->arrange(t, w);
                Eased &e = mTops[r.get()];
                if (r->opacity.value() <= 0.0) e.placed = false;  // unseen: it appears in its place
                e.aim(y, nowMs, animate);
                r->x.set(0);
                r->y.set(e.at.value());
                r->width.set(w);
                r->height.set(h);
                r->first = firstRow;
                firstRow = false;
                y += h;
            }
            mHeight.aim(y, nowMs, animate);
            mCard->x.set(0);
            mCard->y.set(headerH());
            mCard->width.set(w);
            mCard->height.set(mHeight.at.value());
            height.set(headerH() + mHeight.at.value());
            width.set(w);
            return headerH() + mHeight.at.value();
        }

        void advance(double nowMs) override
        {
            const auto fade = [&](RowView &r) {
                const double goal = r.leaving || leaving ? 0.0 : 1.0;
                double &was = mGoals.emplace(&r, 0.0).first->second;
                if (!mAnimate && goal == 1.0) { r.opacity.set(1.0); was = 1.0; }
                else if (was != goal) { was = goal; r.opacity.animateTo(goal, motion::fade(), artboard::Easing::EaseInOutSine, nowMs); }
            };
            for (auto &a : mAll) if (a.second) fade(*a.second);
            for (auto &r : mOld) fade(*r);
            const double head = leaving ? 0.0 : 1.0;
            if (!mAnimate) mHead.set(head);
            else if (head != mHeadGoal) mHead.animateTo(head, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
            mHeadGoal = head;
            mHead.update(nowMs);
            mAnimate = true;
            artboard::Segment::advance(nowMs);
        }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override
        {
            drawLabel(t, mTitle, space::pad(), 26.0, width.value() - 2 * space::pad(), type::micro(), font::sansSemiBold(), withAlpha(look::muted(), mHead.value()), Align::Left, type::micro() * 0.13);
            fillRounded(t, {0, headerH(), width.value(), mHeight.at.value()}, radius::tile(), withAlpha(look::group(), mHead.value()));
        }

    private:
        /** The rows, clipped to the group's rounded shape: a press wash is a plain rectangle. */
        class Card : public artboard::Segment
        {
        public:
            void render(artboard::IRenderTarget &t, const artboard::Transform &parent) const override
            {
                if (isFadedOut() || height.value() <= 0.0) return;
                t.save();
                t.setTransform(parent.mul(localTransform()));
                roundedRectPath(t, localBounds(), radius::tile());
                t.clipPath();
                artboard::Segment::render(t, parent);
                t.restore();
            }
        };
        static std::string upper(std::string s)
        {
            for (char &c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 32);
            return s;
        }

        std::string mTitle;
        std::shared_ptr<Card> mCard;
        std::map<std::string, std::shared_ptr<RowView>> mAll;  // every row this group ever had: one may come back
        std::vector<std::shared_ptr<RowView>> mOld;            // replaced by another kind of row
        std::map<const RowView *, Eased> mTops;
        std::map<const RowView *, double> mGoals;
        Eased mHeight;
        artboard::Property mHead{0.0};
        double mHeadGoal = 0.0;
        bool mAnimate = false;
    };

    class PageView : public artboard::Segment
    {
    public:
        PageView()
        {
            mScroll = std::make_shared<TouchScroll>();
            mContent = std::make_shared<Content>();
            mScroll->setContent(mContent);
            addChild(mScroll);
        }
        std::function<void(const Row &, const std::string &)> onAction;
        const Page &page() const { return mPage; }

        void show(const Page &p, bool animate, bool compact)
        {
            mPage = p;
            mContent->title = p.title;
            mContent->intro = p.intro;
            mContent->compact = compact;
            std::vector<std::shared_ptr<GroupView>> next;
            for (const Group &g : p.groups)
            {
                std::shared_ptr<GroupView> &v = mAll[g.id];
                const bool here = v && !v->leaving;
                if (!v)
                {
                    v = std::make_shared<GroupView>(g.id);
                    mContent->addChild(v);
                }
                if (!here) v->top.placed = false;
                v->leaving = false;
                v->show(g, animate, compact, [this](const Row &r, const std::string &x) { if (onAction) onAction(r, x); });
                next.push_back(v);
            }
            for (auto &a : mAll)
                if (std::find(next.begin(), next.end(), a.second) == next.end())
                {
                    a.second->leaving = true;
                    for (auto &r : a.second->rows) r->enabled = false;
                }
            mGroups = std::move(next);
            mAnimate = animate;
        }
        void toTop() { mScroll->resetToTop(); }
        /** A finger is on a control that goes on by itself. */
        bool held() const
        {
            for (const auto &g : mGroups)
                for (const auto &r : g->rows)
                    if (r->held()) return true;
            return false;
        }
        double scrolled() const { return mScroll->offset(); }

        void advance(double nowMs) override { mNow = nowMs; artboard::Segment::advance(nowMs); }

        /** `w`, `h` is the room beside the rail; `bottom` the strip the shell draws over. */
        void arrange(artboard::IRenderTarget &t, double left, double right, double bottom)
        {
            const double w = width.value(), h = height.value(), colW = std::max(0.0, std::min(700.0, w - left - right));
            mScroll->x.set(0);
            mScroll->y.set(0);
            mScroll->width.set(w);
            mScroll->height.set(h);
            double y = mContent->arrange(t, left, colW);
            for (const auto &g : mGroups)
            {
                g->top.aim(y, mNow, mAnimate);
                g->x.set(left);
                g->y.set(g->top.at.value());
                y += g->arrange(t, colW, mNow, mAnimate) + space::pad();
            }
            const double total = y + bottom;
            mContent->width.set(w);
            mContent->height.set(total);
            mScroll->setContentHeight(total);
            // What is scrolled out is neither drawn nor touched; every row knows where it is (R-SET-21).
            const artboard::Point o{x.value(), this->y.value() - mScroll->offset()};
            for (const auto &g : mGroups)
                for (const auto &r : g->rows)
                {
                    const double ry = g->y.value() + g->headerH() + r->y.value();
                    r->visible = ry + r->height.value() > mScroll->offset() - 80.0 && ry < mScroll->offset() + h + 80.0;
                    r->onScreen = {o.x + g->x.value(), o.y + ry};
                }
            mAnimate = true;
        }
        void trace(std::ostream &out) const
        {
            for (const auto &g : mGroups)
                for (const auto &r : g->rows) r->trace(out, mPage.id);
        }

    private:
        /** The title and the first words of the page, and the groups under them. */
        class Content : public artboard::Segment
        {
        public:
            std::string title, intro;
            bool compact = false;
            double arrange(artboard::IRenderTarget &t, double left, double w)
            {
                mLeft = left + space::pad();
                mLines = wrapText(t, intro, w - 2 * space::pad(), type::label(), font::sans(), 3);
                mTitleH = compact ? 34.0 : 44.0;
                return mTitleH + 19.0 * (double)mLines.size() + (intro.empty() ? 6.0 : 10.0);
            }

        protected:
            void onPaint(artboard::IRenderTarget &t) const override
            {
                drawLabel(t, title, mLeft, mTitleH * 0.5 + 2.0, width.value() - mLeft, compact ? 22.0 : type::headline(), font::sansSemiBold(), palette::foreground());
                double cy = mTitleH + 9.5;
                for (const std::string &l : mLines) { drawLabel(t, l, mLeft, cy, width.value() - mLeft, type::label(), font::sans(), look::muted()); cy += 19.0; }
            }

        private:
            std::vector<std::string> mLines;
            double mLeft = 0, mTitleH = 44;
        };

        Page mPage;
        std::shared_ptr<TouchScroll> mScroll;
        std::shared_ptr<Content> mContent;
        std::map<std::string, std::shared_ptr<GroupView>> mAll;
        std::vector<std::shared_ptr<GroupView>> mGroups;
        double mNow = 0;
        bool mAnimate = false;
    };
}
}
