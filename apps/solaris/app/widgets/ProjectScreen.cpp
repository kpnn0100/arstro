#include "ProjectScreen.h"
#include "../../../interstellar/app/widgets/TextFit.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace arstro
{
namespace solaris_ui
{
    using namespace artboard;
    namespace textfit = interstellar_v1::textfit;

    namespace
    {
        std::string q(const std::string &s) { return s.find_first_of(" \t\"") == std::string::npos && !s.empty() ? s : "\"" + s + "\""; }
        std::string beats(double b) { return Timeline::beatText(b); } // to the tick
    }

    Cursor ProjectScreen::cursorAt(const Point &world) const
    {
        for (const Cursor c : {mWindows->dragCursor(), mDock->dragCursor(), mTimeline->dragCursor()})
            if (c != Cursor::Default) return c;
        Cursor c = Cursor::Default;
        if (mWindows->cursorAt(world, c)) return c;
        if (!mDock->isFadedOut() && mDock->hitTest(world)) return mDock->cursorAt(mDock->toLocal(world));
        if (!mTimeline->isFadedOut() && mTimeline->localBounds().contains(mTimeline->toLocal(world))) return mTimeline->cursorAt(mTimeline->toLocal(world));
        return Cursor::Default;
    }

    ProjectScreen::ProjectScreen()
    {
        clipToBounds = true;
        mBar = std::make_shared<SongBar>();
        mBrowser = std::make_shared<Browser>();
        mTimeline = std::make_shared<Timeline>();
        mDock = std::make_shared<MixerDock>();
        addChild(mTimeline);
        mSession = std::make_shared<SessionView>(); // R-LAUNCH-1: the grid, in the lanes' place when shown
        mSession->opacity.set(0.0);
        mSession->visible = false;
        addChild(mSession);
        addChild(mDock);
        addChild(mBrowser);
        mAgent = std::make_shared<arstro::cosmo_v2::AgentPanel>(); // R-AGENT-4
        addChild(mAgent);
        mWindows = std::make_shared<WindowLayer>();
        addChild(mWindows); // over the lanes, the dock and the browser; under the song bar and its menus
        addChild(mBar);
        mWindows->onCommand = [this](const std::string &l) { return onCommand ? onCommand(l) : false; };
        mWindows->onMenu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point world) { if (onMenu) onMenu(std::move(items), world); };
        mWindows->onRename = [this](const std::string &cur, Point world, std::function<void(const std::string &)> done) {
            if (onRename) onRename(cur, world, std::move(done));
        };
        // R-UI-11: one clipboard (the host's) and one eased Show IDs for every widget
        auto copy = [this](const std::string &text) { if (onCopy) onCopy(text); };
        auto ids = [this] { return mIds.value(); };
        mWindows->onCopy = copy;
        mWindows->idsAmount = ids;
        mDock->onCopy = copy;
        mDock->idsAmount = ids;
        mTimeline->onCopy = copy;
        mTimeline->idsAmount = ids;
        mDock->onOpenDevice = [this](const std::string &dv) { mWindows->openDevice(dv); };
        mDock->onOpenLoudness = [this] { mWindows->openLoudness(); }; // R-METER-1
        mDock->isDeviceOpen = [this](const std::string &dv) { return mWindows->isOpen("dev:" + dv); };

        mBrowser->onCommand = [this](const std::string &l) { if (onCommand) onCommand(l); };
        // R-BROWSE-4: the song's MIDI list — its piano roll, its menu, a rename in place, an id copied
        mBrowser->onOpenPattern = [this](const std::string &pt) { mWindows->openRoll(pt); };
        mBrowser->onMenu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point world) { if (onMenu) onMenu(std::move(items), world); };
        mBrowser->onRename = [this](const std::string &cur, Point world, std::function<void(const std::string &)> done) {
            if (onRename) onRename(cur, world, std::move(done));
        };
        mBrowser->onCopy = copy;
        mTimeline->onCommand = [this](const std::string &l) { if (onCommand) onCommand(l); };
        mSession->onCommand = [this](const std::string &l) { return onCommand ? onCommand(l) : false; };
        mSession->onMenu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point world) { if (onMenu) onMenu(std::move(items), world); };
        mSession->onRename = [this](const std::string &cur, Point world, std::function<void(const std::string &)> done) {
            if (onRename) onRename(cur, world, std::move(done));
        };
        mTimeline->onMenu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point world) { if (onMenu) onMenu(std::move(items), world); };
        mTimeline->onOpenPattern = [this](const std::string &pt, const std::string &ac) { mWindows->openRoll(pt, ac); };
        mTimeline->onOpenAutomation = [this](const std::string &au) { mWindows->openAutomation(au); }; // R-AUTO-11
        mTimeline->onFocusStrip = [this](const std::string &strip) { // R-LANE-8: its strip shown in the dock (opened if folded)
            mDockOpen = true;
            mDock->focusStrip(strip);
        };
        mTimeline->onOpenStrip = [this](const std::string &strip) { // R-LANE-5: the track's instrument, as the dock's card opens it
            for (const auto &s : mModelStrips)
                if (s.id == strip && s.kind == "instrument" && !s.devices.empty()) { mWindows->openDevice(s.devices[0].id); return; }
        };
        mTimeline->onRename = [this](const std::string &cur, Point world, std::function<void(const std::string &)> done) { // R-ARR-1: a marker
            if (onRename) onRename(cur, world, std::move(done));
        };
        mDock->onCommand = [this](const std::string &l) { return onCommand ? onCommand(l) : false; };
        mTimeline->onDevices = [this] { return onDevices ? onDevices() : std::vector<solaris::DeviceInfo>{}; }; // R-REC-3
        mDock->onDevices = [this] { return onDevices ? onDevices() : std::vector<solaris::DeviceInfo>{}; };
        mDock->onMenu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point world) { if (onMenu) onMenu(std::move(items), world); };
        mDock->onRename = [this](const std::string &cur, Point world, std::function<void(const std::string &)> done) {
            if (onRename) onRename(cur, world, std::move(done));
        };
        mDock->onToggle = [this] { mDockOpen = !mDockOpen; };
        mDock->onResize = [this](double worldY) {
            // direct manipulation: the edge follows the pointer, and that is where it stays
            const double h = height.value() - toLocal(Point{0.0, worldY}).y;
            mDockOpen = true;
            mDockDragged = true; // from here it is the user's height, whatever the window does
            mDockWant = std::max(MixerDock::kTabsH + MixerDock::kMinBodyH, h); // R-MIX-21: a card always fits
            mDockLast = dockTarget();
            mDockH.set(mDockLast);
        };
        mBrowser->onDragMove = [this](const Browser::Item &it, Point world) {
            double beat = 0;
            int row = -1;
            // over a sampler's window, a sample loads into it (R-EDM-8): the window lights, the lanes do not
            const std::string sampler = it.kind == "audio" ? mWindows->samplerAt(world) : std::string();
            // … and over a window whose device holds wavetables, it becomes that oscillator's table (R-UI-35)
            const std::string table = it.kind == "audio" && sampler.empty() ? mWindows->tableAt(world) : std::string();
            mWindows->setSampleHint(!sampler.empty() ? sampler : table.substr(0, table.find(' ')));
            const bool over = sampler.empty() && table.empty() && overLanes(world, beat, row);
            const bool newLane = row >= mTimeline->rowCount();
            mTimeline->setDropHint(over && it.kind != "effect" && !((it.kind == "preset" || it.kind == "plugin") && it.role != "instrument"), beat, row, it.label + (newLane ? "  \xC2\xB7  " + say("new lane") : std::string())); // words: shown where drawn
            mGhostWanted = true;
            mGhostAt = toLocal(world);
            mGhostLabel = it.label;
        };
        mBrowser->onDrop = [this](const Browser::Item &it, Point world) {
            mTimeline->setDropHint(false);
            mWindows->setSampleHint(std::string());
            mGhostWanted = false;
            double beat = 0;
            int row = -1;
            const std::string sampler = it.kind == "audio" ? mWindows->samplerAt(world) : std::string();
            if (!sampler.empty()) { if (onCommand) onCommand("set " + sampler + ".sample=" + q(it.value)); } // ONE line
            else if (const std::string table = it.kind == "audio" ? mWindows->tableAt(world) : std::string(); !table.empty())
            {
                if (onCommand) onCommand("device table " + table + " --src " + q(it.value)); // ONE line (R-UI-35)
            }
            else if (overLanes(world, beat, row)) place(it, beat, row);
        };
        mBrowser->onActivate = [this](const Browser::Item &it) { place(it, std::floor(mPosition * 4.0) / 4.0, mTimeline->rowCount()); };
    }

    bool ProjectScreen::overLanes(const Point &world, double &beat, int &row) const
    {
        const Point p = mTimeline->toLocal(world);
        if (p.x < Timeline::kHeaderW || p.y < mTimeline->top() || p.x > mTimeline->width.value() || p.y > mTimeline->height.value()) return false;
        beat = mTimeline->snap(mTimeline->xToBeat(p.x)); // the lanes' one grid (R-UI-10): the hint and the drop agree
        row = mTimeline->rowAt(p.y);
        return row >= 0;
    }

    int ProjectScreen::dropFiles(const std::vector<std::string> &paths, const Point &world, std::vector<std::string> *refused)
    {
        // R-BROWSE-5: what the machine's file manager lets go over the window. The kinds are the browser's (host/Machine.cpp)
        static const char *const kAudio[] = {".wav", ".flac", ".mp3", ".ogg", ".oga", ".opus", ".aif", ".aiff", ".m4a", ".aac", ".wv"};
        double beat = 0.0;
        int row = 0;
        const bool lanes = overLanes(world, beat, row);
        if (!lanes) { beat = std::floor(mPosition * 4.0) / 4.0; row = mTimeline->rowCount(); } // as a double-click in the browser
        int taken = 0;
        for (const std::string &path : paths)
        {
            std::string ext;
            const size_t dot = path.find_last_of("./\\");
            if (dot != std::string::npos && path[dot] == '.') ext = path.substr(dot);
            for (char &c : ext) c = (char)std::tolower((unsigned char)c);
            Browser::Item it;
            it.value = path;
            for (const char *a : kAudio)
                if (ext == a) it.kind = "audio";
            if (ext == ".mid" || ext == ".midi") it.kind = "midi";
            const bool ok = !it.kind.empty() && place(it, beat, taken == 0 ? row : mTimeline->rowCount());
            if (ok) ++taken;
            else if (refused) refused->push_back(path.substr(path.find_last_of("/\\") == std::string::npos ? 0 : path.find_last_of("/\\") + 1));
        }
        return taken;
    }

    bool ProjectScreen::place(const Browser::Item &it, double beat, int row)
    {
        if (!onCommand) return false;
        const std::string lane = row < mTimeline->rowCount() ? mTimeline->rowLane(row) : std::string();
        // below the last lane: a NEW lane, said explicitly — with no --lane a clip joins its strip's lane (R-SVC-8);
        // onto another instrument's TRACK a sample or a new instrument cannot play through it: a new lane too (R-LANE-3)
        // R-REC-3: an audio line's track takes a sample — it plays through that line
        const bool track = row < mTimeline->rowCount() && !mTimeline->rowTrack(row).empty() && !(it.kind == "audio" && mTimeline->rowIsAudioTrack(row));
        const std::string onLane = lane.empty() || track ? std::string(" --lane new") : " --lane " + q(lane);
        if (it.kind == "input") return onCommand("input add"); // R-REC-3: a port, its line, its lane — ONE line
        if (it.kind == "audio") return onCommand("clip add --src " + q(it.value) + " --at " + beats(beat) + onLane);
        if (it.kind == "midi") // R-MIDI-1: a .mid is a pattern — on a track it plays through it, anywhere else a new Pulsar's
            return onCommand("pattern import " + q(it.value) + (track ? " --lane " + q(lane) : std::string(" --instrument pulsar")) + " --at " + beats(beat));
        if (it.kind == "instrument") return onCommand("clip add --instrument " + it.value + " --at " + beats(beat) + " --length 4" + onLane);
        if (it.kind == "plugin" && it.role == "instrument") // R-VST-6: another maker's instrument — a strip, its track, a clip: ONE line
            return onCommand("clip add --plugin " + it.value + " --at " + beats(beat) + " --length 4" + onLane);
        if (it.kind == "pattern")
        {
            // R-BROWSE-4: onto an instrument's track it plays through that instrument; anywhere else through the one
            // its newest clip plays through (that lane, or a new track for it); played by nothing, off a track: say so
            if (track) return onCommand("clip add --pattern " + it.value + " --lane " + q(lane) + " --at " + beats(beat));
            if (it.strip.empty())
            {
                if (onNotice) onNotice(say("Drop {1} on an instrument's track \xE2\x80\x94 nothing plays it yet.", ::arstro::solaris_ui::shown(it.label)));
                return false;
            }
            return onCommand("clip add --pattern " + it.value + " --strip " + it.strip + " --at " + beats(beat) + (lane.empty() ? std::string(" --lane new") : " --lane " + q(lane)));
        }
        if (it.kind == "preset" && it.role == "instrument") // R-PRESET-1: a new instrument with its preset, ONE line
            return onCommand("clip add --instrument " + it.value + " --preset " + q(it.label) + " --at " + beats(beat) + " --length 4" + onLane);
        if (it.kind == "preset" && onNotice) { onNotice("A preset of an effect loads onto its device \xE2\x80\x94 its window's Presets."); return false; }
        if ((it.kind == "effect" || it.kind == "plugin") && onNotice) onNotice("An effect goes on a mixer strip \xE2\x80\x94 drop it in the mixer.");
        return false;
    }

    void ProjectScreen::bind(const solaris::AppModel &m)
    {
        mModelStrips = m.strips; // R-LANE-5: what a track header opens
        mPosition = m.transport.position;
        mIdsWant = m.settings.showIds;
        mBar->bind(m);
        mBrowser->bind(m);
        mTimeline->bind(m);
        mSession->bind(m);
        mDock->bind(m, mInteracting);
        mWindows->bind(m, mInteracting);
    }

    double ProjectScreen::dockTarget() const
    {
        const double avail = std::max(0.0, height.value() - SongBar::kHeight);
        if (!mDockOpen) return MixerDock::kTabsH;
        // the dock gives way before the lanes do (R4)
        const double want = mDockDragged ? mDockWant : std::min(kDockMost, std::round(kDockShare * height.value())); // its share, until dragged
        return std::max(MixerDock::kTabsH, std::min(want, avail - kLanesFloor));
    }

    void ProjectScreen::layout()
    {
        const double W = width.value(), H = height.value(), top = SongBar::kHeight;
        mBar->x.set(0); mBar->y.set(0); mBar->width.set(W);
        mBar->layout();
        // the browser folds by its WIDTH (View › Browser): everything right of it reads the live width
        const double bw = mBrowserW.value();
        mBrowser->x.set(bw - Browser::kWidth); mBrowser->y.set(top); mBrowser->width.set(Browser::kWidth); mBrowser->height.set(std::max(0.0, H - top));
        mBrowser->opacity.set(std::clamp(bw / Browser::kWidth, 0.0, 1.0));
        // R-AGENT-4: the agent folds by its width on the right; the lanes and the dock give it the room
        const double aw = mAgentW.value();
        mAgent->x.set(W - aw); mAgent->y.set(top); mAgent->width.set(kAgentW); mAgent->height.set(std::max(0.0, H - top));
        mAgent->opacity.set(std::clamp(aw / kAgentW, 0.0, 1.0));
        mAgent->visible = aw > 0.5;
        mAgent->inputTransparent = !mAgentOpen;
        const double rw = std::max(0.0, W - bw - aw), dockH = std::min(mDockH.value(), std::max(0.0, H - top));
        mTimeline->x.set(bw); mTimeline->y.set(top);
        mTimeline->width.set(rw);                                    // the flexible column last (§4)
        mTimeline->height.set(std::max(0.0, H - top - dockH));       // from the LIVE dock height: the seam never tears
        // R-LAUNCH-1: the grid in the same place — cross-faded; the one going takes no input
        const double sa = mSessionAmt.value();
        mSession->x.set(bw); mSession->y.set(top);
        mSession->width.set(rw);
        mSession->height.set(std::max(0.0, H - top - dockH));
        mTimeline->opacity.set(1.0 - sa);
        mSession->opacity.set(sa);
        mTimeline->visible = sa < 0.999;
        mSession->visible = sa > 0.001;
        mTimeline->inputTransparent = sa >= 0.5;
        mSession->inputTransparent = sa < 0.5;
        mDock->x.set(bw); mDock->y.set(top + std::max(0.0, H - top - dockH));
        mDock->width.set(rw);
        mDock->height.set(dockH);
        mWindows->x.set(0.0); mWindows->y.set(top);
        mWindows->width.set(W); mWindows->height.set(std::max(0.0, H - top));
        mBrowser->layout();
        mAgent->layout();
        mTimeline->layout();
        mDock->layout();
        mWindows->layout();
    }

    void ProjectScreen::advance(double nowMs)
    {
        mNowMs = nowMs;
        const double want = mGhostWanted ? 1.0 : 0.0;
        if (std::fabs(mGhost.value() - want) > 1e-6 && !mGhost.isAnimating()) mGhost.animateTo(want, motion::kHoverMs, Easing::EaseOutCubic, nowMs);
        mGhost.update(nowMs);
        // the dock's height: toggled, or the window changed — eased; dragged — already set
        const double dt = dockTarget();
        if (!mDockInit) { mDockH.set(dt); mDockLast = dt; mDockInit = true; }
        else if (dt != mDockLast) { mDockH.animateTo(dt, motion::kSlideMs, Easing::EaseOutCubic, nowMs); mDockLast = dt; }
        mDockH.update(nowMs);
        const double bwWant = mBrowserOpen ? Browser::kWidth : 0.0;
        if (!mBrowserInit) { mBrowserW.set(bwWant); mBrowserLast = mBrowserOpen; mBrowserInit = true; }
        else if (mBrowserOpen != mBrowserLast) { mBrowserW.animateTo(bwWant, motion::kSlideMs, Easing::EaseOutCubic, nowMs); mBrowserLast = mBrowserOpen; }
        mBrowserW.update(nowMs);
        const double awWant = mAgentOpen ? kAgentW : 0.0;
        if (!mAgentInit) { mAgentW.set(awWant); mAgentLast = mAgentOpen; mAgentInit = true; }
        else if (mAgentOpen != mAgentLast) { mAgentW.animateTo(awWant, motion::kSlideMs, Easing::EaseOutCubic, nowMs); mAgentLast = mAgentOpen; }
        mAgentW.update(nowMs);
        if (mSessionOpen != mSessionLast) // R-LAUNCH-1: View › Session — a cross-fade, never a cut
        {
            mSessionAmt.animateTo(mSessionOpen ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
            mSessionLast = mSessionOpen;
        }
        mSessionAmt.update(nowMs);
        // Show IDs: the ids fade in and out together, wherever they are drawn (§1: a setting is not exempt)
        if (!mIdsInit) { mIds.set(mIdsWant ? 1.0 : 0.0); mIdsLast = mIdsWant; mIdsInit = true; }
        else if (mIdsWant != mIdsLast) { mIds.animateTo(mIdsWant ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs); mIdsLast = mIdsWant; }
        mIds.update(nowMs);
        Segment::advance(nowMs);
    }

    void ProjectScreen::onPaint(IRenderTarget &t) const
    {
        drawRoundedRect(t, Rect{0, 0, width.value(), height.value()}, 0.0, Paint::filled(surface::stageBg()));
    }

    void ProjectScreen::onOverlay(IRenderTarget &t) const
    {
        // the dragged item, over everything: it follows the pointer exactly (direct manipulation)
        const double a = mGhost.value();
        if (a <= 0.001 || mGhostLabel.empty()) return;
        const std::string s = textfit::ellipsize(t, ::arstro::solaris_ui::shown(mGhostLabel), 220.0, 11.0, font::sans());
        const double w = t.measureText(s, 11.0, font::sans()) + 20.0;
        const Rect r{mGhostAt.x + 12.0, mGhostAt.y + 10.0, w, 24.0};
        Color bg = palette::popover(), bd = palette::primary(), fg = palette::foreground();
        bg.a *= 0.95 * a; bd.a *= a; fg.a *= a;
        drawRoundedRect(t, r, radius::control(), Paint::filledStroked(bg, bd, 1.0));
        t.setFill(fg);
        t.drawText(s, r.x + 10.0, textfit::baseline(r.y + r.h * 0.5, 11.0), 11.0, font::sans());
    }
    bool ProjectScreen::wantsFrames() const { return mTimeline->wantsFrames() || mDock->wantsFrames() || mWindows->wantsFrames(); }
}
}
