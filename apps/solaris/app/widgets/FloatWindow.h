/*
 *  solaris_ui — FloatWindow and WindowLayer: windows INSIDE the song view, as FL Studio's channel
 *  windows are (R-WIN-1, R-WIN-4).
 *
 *  A FloatWindow is a frame — a title bar (the title, ×) over a content Segment. Dragged by its
 *  title bar it follows the pointer exactly (direct manipulation), kept inside the layer; touched
 *  anywhere it comes to the front (`raise`); opened and closed it FADES (150 / 120 ms) — a setter
 *  has no clock, so `open`/`close` record intent and `advance` starts the tween. While closing it
 *  takes no input (hit-testing follows the intent, as Interstellar's FadePage does). A closed window
 *  is kept, hidden, and reopened where it was: placement and stacking are the view's, not saved,
 *  not commands — like zoom.
 *
 *  The WindowLayer covers the song view under the song bar and holds the windows, keyed: one per
 *  device (`dev:<dv>`, a DevicePanel inside — R-WIN-1's "a window of that synth"), one per pattern
 *  (`roll:<pt>`, the piano roll, R-ROLL-1), one per automation (`auto:<au>`, its facts — R-AUTO-11),
 *  one Loudness window (`loudness`, the master as measured — R-METER-1) and one Video window (`video`, the song's
 *  picture at the heard position, its frames the host's — R-VIDEO-1).
 *  It is not itself a target: a click between windows falls
 *  through to the lanes and the dock. The App offers it right-clicks first (`contextClick`), because
 *  a parameter row's slider would swallow them.
 */
#pragma once
#include "../Cursor.h"
#include "../Theme.h"
#include "../A11y.h"
#include "AppModel.h"
#include "../../../cosmo/widgets/ContextMenu.h"
#include "../../../cosmo/widgets/HoverFade.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace arstro
{
namespace solaris_ui
{
    class DevicePanel;
    class PianoRoll;
    class AutomationPanel;
    class LoudnessPanel;
    class MacroPanel;
    class KnobPanel;
    class VideoPanel;
    struct VideoImage;

    class ResizeGrip;

    class FloatWindow : public artboard::Segment
    {
    public:
        static constexpr double kTitleH = 26.0; // space::u(8)

        FloatWindow(std::string key, std::shared_ptr<artboard::Segment> content);
        const std::string &key() const { return mKey; }
        /** Its title — words (Words.h) or data, shown in the language drawn (R-ACCESS-2). */
        void setTitle(const std::string &t) { mTitle = t; }
        std::string title() const { return ::arstro::solaris_ui::shown(mTitle); }
        artboard::Segment &content() { return *mContent; }

        void open();
        void close();
        bool isOpen() const { return mWanted; }
        double appearAmount() const { return mAppear.value(); } // LIVE
        bool appearing() const { return mWanted != mApplied || mAppear.isAnimating(); } // D-32: opening or closing
        /** R-UI-38: what it holds still moves though nothing is touched (a struck string fading) — frames wanted. */
        std::function<bool()> contentMoves;
        bool contentMoving() const { return mWanted && contentMoves && contentMoves(); }
        artboard::Rect titleRect() const { return artboard::Rect{0, 0, width.value(), kTitleH}; }
        artboard::Rect closeRect() const { return artboard::Rect{width.value() - 6.5 - 19.5, 3.25, 19.5, 19.5}; }
        /** R-WIN-5: the corner a window is resized by (local). */
        artboard::Rect gripRect() const { return artboard::Rect{width.value() - kGrip - 1.0, height.value() - kGrip - 1.0, kGrip, kGrip}; }
        static constexpr double kGrip = 13.0;    // space::u(4)
        static constexpr double kMinW = 260.0;   // space::u(80): a window is never resized smaller …
        static constexpr double kMinH = 156.0;   // space::u(48): … than its title, a toolbar and a few rows
        void layout();
        void advance(double nowMs) override;
        bool hitTest(const artboard::Point &p) const override { return mWanted && Segment::hitTest(p); }
        bool resizing() const; // its corner in hand (R-UI-14)
        /** R-UI-26: a window of a designed face (Pulsar, Drum Factory) keeps its one size: no corner to resize it by. */
        void setFixedSize(bool fixed);
        bool fixedSize() const { return mFixed; }

        std::function<void()> onClosed;

    protected:
        void onPaint(artboard::IRenderTarget &t) const override;
        bool handleGesture(const artboard::Gesture &g, const artboard::Point &local) override;
        bool hitTestSelf(const artboard::Point &p) const override { return mWanted && localBounds().contains(p); }

    private:
        std::string mKey, mTitle;
        std::shared_ptr<artboard::Segment> mContent;
        std::shared_ptr<ResizeGrip> mGrip;
        bool mFixed = false;
        bool mWanted = false, mApplied = false, mDragging = false;
        artboard::Point mGrab{0, 0};
        artboard::AnimatedProperty mAppear{0.0};
        cosmo_v2::HoverFade mHover;
    };

    class WindowLayer : public artboard::Segment
    {
    public:
        WindowLayer() { clipToBounds = true; }
        /** D-32: a window opening or closing — frames wanted though nothing was touched (one opened by a script). */
        bool wantsFrames() const
        {
            for (const auto &kv : mWindows)
                if (kv.second->appearing() || kv.second->contentMoving()) return true;
            return false;
        }
        /** Open (or bring forward) the window of device `dv`. */
        FloatWindow &openDevice(const std::string &dv);
        FloatWindow *window(const std::string &key) const;
        DevicePanel *devicePanel(const std::string &dv) const;
        /** Open (or bring forward) the piano roll of pattern `pt` (R-ROLL-1), for clip `ac` when it was
         *  opened from one — its ▶ loops that clip (R-ROLL-6; '' = the pattern's first in time). */
        FloatWindow &openRoll(const std::string &pt, const std::string &ac = std::string());
        /** The piano roll in front of every other window, or null (Space plays it, R-ROLL-6). */
        PianoRoll *frontRoll() const;
        /** R-ROLL-8 (D-25): whether `world` is in the front window — its frame too — and it is a piano roll. */
        bool inFrontRoll(const artboard::Point &world) const;
        /** R-ROLL-8 (D-25): a roll was opened or brought forward (from a clip, the browser, anywhere) — it takes the keys. */
        std::function<void()> onRollOpened;
        /** R-UI-14: the cursor a drag in hand in any window keeps (Default when none); and, for a point, whether a window
         *  is there — it covers what is beneath — and the cursor it wants (its corner ⤡, a roll's grips). */
        Cursor dragCursor() const;
        bool cursorAt(const artboard::Point &world, Cursor &c) const;
        PianoRoll *roll(const std::string &pt) const;
        /** Open (or bring forward) the window of automation `au` (R-AUTO-11). */
        FloatWindow &openAutomation(const std::string &au);
        AutomationPanel *automationPanel(const std::string &au) const;
        /** Open (or bring forward) the Loudness window (R-METER-1). */
        FloatWindow &openLoudness();
        LoudnessPanel *loudnessPanel() const;
        /** Open (or bring forward) the Macros window (R-CTRL-3). */
        FloatWindow &openMacros();
        MacroPanel *macroPanel() const;
        /** Open (or bring forward) the Macro Knobs window (R-CTRL-4). */
        FloatWindow &openKnobs();
        KnobPanel *knobPanel() const;
        /** Open (or bring forward) the Video window — the song's picture at the heard position (R-VIDEO-1). */
        FloatWindow &openVideo();
        VideoPanel *videoPanel() const;
        bool isOpen(const std::string &key) const;
        void close(const std::string &key);
        /** R-ACCESS-1: each open window, front last — its close button, and a device window's parameters (the other
         *  windows' contents: Not yet). */
        void accessibles(std::vector<A11yNode> &out);

        void bind(const solaris::AppModel &m, bool interacting);
        void layout();
        /** The sampler whose window is topmost at a world point ("" = none): where a dragged sample lands (R-EDM-8). */
        std::string samplerAt(artboard::Point world) const;
        /** R-UI-35: … or the device and wavetable a sound dropped there would become — "dv_3 osc1"; "" when none. */
        std::string tableAt(artboard::Point world) const;
        /** While a sample is dragged: light the sampler window under it ("" = none), eased. */
        void setSampleHint(const std::string &dv);
        /** A right-click at a window point, offered first: true when a window's content took it. */
        bool contextClick(artboard::Point world);

        std::function<bool(const std::string &line)> onCommand;
        std::function<void(std::vector<cosmo_v2::ContextMenu::Item> items, artboard::Point world)> onMenu;
        std::function<void(const std::string &current, artboard::Point world, std::function<void(const std::string &)> done)> onRename;
        std::function<void(const std::string &text)> onCopy;    // the host's clipboard (R-UI-11)
        std::function<double()> idsAmount;                      // View › Show IDs, eased by the screen
        /** R-VIDEO-1: the host's decoder — the frame showing `t` seconds into `file`, fitted to a box. */
        std::function<bool(const std::string &file, double t, int boxW, int boxH, VideoImage &out)> videoFrame;
        std::function<bool(const std::string &device, std::vector<float> &mono, double &rate)> deviceSample; // R-INST-15
        std::function<bool(const std::string &device, float *db, int points)> deviceSpectrum;                // R-UI-29

    protected:
        bool hitTestSelf(const artboard::Point &) const override { return false; } // only the windows take input

    private:
        FloatWindow &place(std::shared_ptr<FloatWindow> w, double width, double height);
        std::map<std::string, std::shared_ptr<FloatWindow>> mWindows;
        std::shared_ptr<std::vector<solaris::NoteModel>> mNoteClipboard = std::make_shared<std::vector<solaris::NoteModel>>(); // R-ROLL-8: every roll's
        solaris::AppModel mModel;
        bool mInteracting = false;
        int mCascade = 0;
    };
}
}
