/*
 *  synos-shell — the shell's own surfaces: home and its cards, the status bar, the quick panel (R-HOME, R-BAR, R-SHADE).
 *
 *  Each is an Artboard tree drawn into its own layer; the compositor moves the layers. A view
 *  reads the model and dispatches text commands — it never changes the model and never decides
 *  anything a second front end would have to decide again.
 *
 *  A layer is redrawn only while its view says it is busy (`busy(now)`): a slide of the whole
 *  shade moves a finished texture and costs no drawing at all. That is what keeps a full-screen
 *  animation smooth on a small board whose CPU could not redraw the sheet 60 times a second.
 */
#pragma once
#include "../core/Media.h"
#include "../core/ShellService.h"
#include "../kit/Widgets.h"
#include "GeneratedIcons.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace shell
{
    using Dispatch = std::function<void(const std::string &)>;
    /** A registered picture for an app's icon, or 0 when the app has none (draw the monogram). */
    using IconImage = std::function<int(const AppInfo &)>;

    /** Draw an app's icon into `r`: its own picture if it has one, else the monogram tile. */
    void drawAppIcon(artboard::IRenderTarget &t, const AppInfo &app, int image, const artboard::Rect &r, double alpha = 1.0);

    /** Shared by every view: "has anything changed that a frame must show?" */
    class BusyClock
    {
    public:
        /** `tailMs` covers the longest tween the change starts. */
        void touch(double nowMs, double tailMs = 700.0) { mUntil = std::max(mUntil, nowMs + tailMs); }
        bool busy(double nowMs) const { return nowMs < mUntil; }

    private:
        double mUntil = 0.0;
    };

    /** A line of text that dissolves when it says something else. A number that ticks is passed as
     *  `same`: it is the same line with a new figure, and swaps like a clock's digit. */
    class FadingText
    {
    public:
        /** True when a dissolve began. */
        bool set(const std::string &text, bool same, double nowMs);
        void update(double nowMs) { mMix.update(nowMs); }
        void draw(artboard::IRenderTarget &t, double x, double centerY, double w, double size, const char *family,
                  const artboard::Color &c, kit::Align align = kit::Align::Left) const;

    private:
        std::string mText, mPrev;
        artboard::Property mMix{1.0};
        bool mPlaced = false;
    };

    class AppIcon : public kit::Pressable
    {
    public:
        AppInfo app;
        int image = 0;
        double side = kit::metric::iconSize();
        artboard::Rect iconBox() const;  // the square, in this segment's local space

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
    };

    /** The sizes Home uses on this screen (R-HOME-7): one table for the clock, the cards and the grid. */
    struct HomeMetrics
    {
        HomeMetrics(double w, double h);
        double padX, padY, clock, date, clockW, headGap, cardH, belowHead;
        double cellW, cellH, icon, headingH, rowGap;
        bool compact;               // the card's small line does not fit
        bool stacked;               // a narrow screen: clock, then the cards one under another
        artboard::Rect cards;       // where the three cards are, dp on the screen
        double gridTop;
    };

    /** The home screen: a clock, the date and the installed apps in three groups. The cards beside the
     *  clock are CardsView's, so that a beat does not redraw the whole screen (R-PERF-1). */
    class HomeView : public artboard::Segment
    {
    public:
        HomeView(Dispatch dispatch, IconImage image);

        void sync(const Model &m, const std::string &time, const std::string &date, double nowMs);
        void layout(double w, double h);
        /** Where an app's icon is, in dp on the screen. False if the app is not on the grid. */
        bool iconRect(const std::string &appId, artboard::Rect &out) const;
        bool busy(double nowMs) const { return mBusy.busy(nowMs) || mScroll->moving(); }
        void touched(double nowMs) { mBusy.touch(nowMs); }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;

    private:
        /** The scrolled part: it draws the group headings, its children are the icons. */
        class Grid : public artboard::Segment
        {
        public:
            struct Heading { std::string text; artboard::Property x, y, alpha; };
            std::vector<Heading> headings;
            void advance(double nowMs) override;

        protected:
            void onPaint(artboard::IRenderTarget &t) const override;
        };
        Dispatch mDispatch;
        IconImage mImage;
        std::shared_ptr<kit::TouchScroll> mScroll;
        std::shared_ptr<Grid> mGrid;
        std::vector<std::shared_ptr<AppIcon>> mIcons;  // in group order, then by name
        std::string mAppsKey, mTime, mDate;
        BusyClock mBusy;
        bool mPlaced = false;
        double mNow = 0.0, mLaidW = 0.0, mLaidH = 0.0;
        artboard::Property mEmptyAlpha{0.0};
    };

    /** One Home card: what sound, picture or the musical clock is doing now (R-HOME-5). */
    class MediaCard : public kit::Pressable
    {
    public:
        MediaCard(std::string label, const artboard::Color &signal, bool transport);
        std::function<void()> onTransport;

        void sync(const CardText &text, double nowMs, BusyClock &busy);
        /** The clock card only. */
        void syncClock(const ClockState &c, double nowMs, BusyClock &busy);
        void layout(double x, double y, double w, double h, bool compact);
        void advance(double nowMs) override;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;

    private:
        /** Play and stop in one 48 dp button; the glyphs cross-fade. */
        class TransportButton : public kit::Pressable
        {
        public:
            artboard::Property playing{0.0};
            void advance(double nowMs) override;

        protected:
            void onPaint(artboard::IRenderTarget &t) const override;
        };
        std::string mLabel;
        artboard::Color mSignal;
        std::shared_ptr<TransportButton> mButton;
        CardText mNow_;
        FadingText mValue, mDetail, mBadge;
        artboard::Property mQuiet{0.0}, mAlert{0.0};
        std::vector<artboard::Property> mBeats;
        bool mPlaying = false, mPlaced = false, mCompact = false;
        int mBeat = 0;
    };

    /** The three cards, in a layer of their own. */
    class CardsView : public artboard::Segment
    {
    public:
        explicit CardsView(Dispatch dispatch);
        void sync(const Model &m, double nowMs);
        void layout(const HomeMetrics &h);
        bool busy(double nowMs) const { return mBusy.busy(nowMs); }
        void touched(double nowMs) { mBusy.touch(nowMs); }

    private:
        std::shared_ptr<MediaCard> mAudio, mVideo, mClock;
        BusyClock mBusy;
    };

    /** The strip at the top: the time, and what is switched on or going on (R-BAR). */
    class StatusBarView : public artboard::Segment
    {
    public:
        void sync(const Model &m, const std::string &time, double nowMs);
        void advance(double nowMs) override;
        bool busy(double nowMs) const { return mBusy.busy(nowMs); }
        /** How far an indicator has arrived, 0..1 — for tests. */
        enum Item { Live, Agent, Rec, Battery, Wifi, Bluetooth, Dnd, Audio, Tempo, Dropout, kItems };
        double amount(Item i) const { return mItems[i].amount.value(); }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;

    private:
        struct Indicator
        {
            bool want = false, applied = false;
            std::string text;  // kept while it fades out
            artboard::Property amount;
        };
        void want(Item i, bool on, const std::string &text, double nowMs);
        std::string mTime;
        Indicator mItems[kItems];
        BatteryState mBattery;
        bool mPlaced = false;
        BusyClock mBusy;
    };

    /** Notifications, self-drawn so each one can fade in, slide up into a gap, and fade out. */
    class NotificationList : public kit::Pressable
    {
    public:
        std::function<void(int)> onDismiss;
        /** In Live mode the list gives way to one line that says how many are being held. */
        void sync(const std::vector<Notification> &list, bool live, int held, double nowMs);
        void advance(double nowMs) override;
        /** The live height: the bottom of the lowest notification still visible. */
        double contentHeight() const;
        bool moving() const;
        double emptyAmount() const { return mEmpty.value(); }

        static constexpr double kItemH = 68.0, kGap = 8.0;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;

    private:
        struct Item
        {
            Notification n;
            artboard::Property y, alpha;
            double yTarget = -1.0;
            bool dying = false, fresh = true;
        };
        std::vector<Item> mItems;
        artboard::Property mEmpty{0.0}, mLive{0.0};
        std::string mHeldText;
        bool mEmptyApplied = false, mLiveApplied = false, mFirst = true;
    };

    /** The quick panel: a sheet at the top of the screen with tiles, two sliders and notifications. */
    class ShadeView : public artboard::Segment
    {
    public:
        explicit ShadeView(Dispatch dispatch);

        void sync(const Model &m, double nowMs);
        void layout(double w, double h, double nowMs);
        bool busy(double nowMs) const { return mBusy.busy(nowMs) || mScroll->moving() || mList->moving() || mSheetH.isAnimating(); }
        void touched(double nowMs) { mBusy.touch(nowMs); }
        /** The sheet's live height, dp: how far it travels, and where its lower edge is. */
        double sheetHeight() const { return mSheetH.value(); }

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool hitTestSelf(const artboard::Point &p) const override { return localBounds().contains(p); }
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;

    private:
        /** The main output's name; a tap opens where it is chosen. */
        class OutputChip : public kit::Pressable
        {
        public:
            FadingText text;
            void advance(double nowMs) override { text.update(nowMs); Pressable::advance(nowMs); }

        protected:
            void onPaint(artboard::IRenderTarget &t) const override;
        };
        Dispatch mDispatch;
        std::shared_ptr<kit::TouchScroll> mScroll;
        std::shared_ptr<artboard::Segment> mContent;
        std::shared_ptr<kit::Tile> mWifi, mBluetooth, mDnd, mLive, mMotion, mLock;
        std::shared_ptr<kit::LineSlider> mBrightness, mVolume;
        std::shared_ptr<OutputChip> mOutput;
        std::shared_ptr<kit::TextButton> mClear;
        std::shared_ptr<NotificationList> mList;
        unsigned mRevision = ~0u;
        bool mPlaced = false, mOpen = false;
        double mColX = 0, mColW = 0;
        artboard::Property mSheetH{0.0}, mChipSpace{0.0};
        double mSheetTarget = -1.0;
        bool mClearWanted = false, mClearApplied = false, mChipWanted = false, mChipApplied = false;
        BusyClock mBusy;
    };
}
}
