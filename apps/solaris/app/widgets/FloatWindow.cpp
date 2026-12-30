#include "FloatWindow.h"
#include "pulsar/face/PulsarDeck.h"
#include "pulsar/face/PulsarLab.h"
#include "AnalogFace.h"
#include "drumfactory/face/DrumFactoryEditor.h"
#include "trueposition/face/TruePositionEditor.h"
#include "prism/face/PrismEditor.h"
#include "entangle/face/EntangleEditor.h"
#include "venturi/face/VenturiEditor.h"
#include "aether/face/AetherEditor.h"
#include "grand/face/GrandEditor.h"
#include "DevicePanel.h"
#include "PianoRoll.h"
#include "AutomationPanel.h"
#include "LoudnessPanel.h"
#include "MacroPanel.h"
#include "KnobPanel.h"
#include "VideoPanel.h"
#include "../../../interstellar/app/widgets/Glyphs.h"
#include "../../../interstellar/app/widgets/TextFit.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace solaris_ui
{
    using namespace artboard;
    namespace textfit = interstellar_v1::textfit;
    namespace glyph = interstellar_v1::glyph;

    // R-WIN-5: the corner a window is resized by — a child of its own, on top of the content (added after it),
    // so a press there is the window's and not the roll's or the panel's beneath
    class ResizeGrip : public Segment
    {
    public:
        explicit ResizeGrip(FloatWindow &w) : mWin(w) {}
        bool held() const { return mHeld; }
        void advance(double nowMs) override
        {
            if (!isHovered() && !mHeld) mHover.clear();
            mHover.advance(nowMs);
            Segment::advance(nowMs);
        }

    protected:
        bool hitTestSelf(const Point &p) const override { return localBounds().contains(p); }
        bool handleGesture(const Gesture &g, const Point &) override
        {
            Segment *layer = mWin.parent();
            switch (g.type)
            {
            case Gesture::Type::Move:
                mHover.setHovered(0);
                return true;
            case Gesture::Type::Down:
                mWin.raise();
                mHeld = true;
                mHover.setHovered(0);
                mGrab = layer ? layer->toLocal(g.pos) : g.pos;
                mW0 = mWin.width.value();
                mH0 = mWin.height.value();
                return true;
            case Gesture::Type::DragStart:
            case Gesture::Type::Drag:
                if (mHeld && layer)
                {
                    // the pointer is the animation: the size is where it has the corner, never below the floor
                    // nor past the layer's edge
                    const Point p = layer->toLocal(g.pos);
                    const double maxW = std::max(FloatWindow::kMinW, layer->width.value() - mWin.x.value());
                    const double maxH = std::max(FloatWindow::kMinH, layer->height.value() - mWin.y.value());
                    mWin.width.set(std::clamp(mW0 + p.x - mGrab.x, FloatWindow::kMinW, maxW));
                    mWin.height.set(std::clamp(mH0 + p.y - mGrab.y, FloatWindow::kMinH, maxH));
                }
                return true;
            case Gesture::Type::Up:
            case Gesture::Type::Drop:
                mHeld = false;
                return true;
            default:
                return true;
            }
        }
        void onPaint(IRenderTarget &t) const override
        {
            // three short strokes across the corner, brighter under the pointer
            const double W = width.value(), H = height.value(), hv = mHover.amount(0);
            const Color c = lerpColor(palette::mutedForeground(), palette::foreground(), hv);
            for (int k = 1; k <= 3; ++k)
            {
                const double d = 3.25 * k;
                glyph::line(t, W - d, H - 1.0, W - 1.0, H - d, c, 1.0);
            }
        }

    private:
        FloatWindow &mWin;
        Point mGrab{0, 0};
        double mW0 = 0, mH0 = 0;
        bool mHeld = false;
        cosmo_v2::HoverFade mHover;
    };

    FloatWindow::FloatWindow(std::string key, std::shared_ptr<Segment> content) : mKey(std::move(key)), mContent(std::move(content))
    {
        clipToBounds = true;
        opacity.set(0.0);
        addChild(mContent);
        mGrip = std::make_shared<ResizeGrip>(*this);
        addChild(mGrip); // after the content: on top of it
    }

    void FloatWindow::open()
    {
        mWanted = true;
        raise();
    }

    void FloatWindow::close() { mWanted = false; }

    void FloatWindow::layout()
    {
        mContent->x.set(1.0);
        mContent->y.set(kTitleH);
        mContent->width.set(std::max(0.0, width.value() - 2.0));
        mContent->height.set(std::max(0.0, height.value() - kTitleH - 1.0));
        const Rect g = gripRect();
        mGrip->x.set(g.x);
        mGrip->y.set(g.y);
        mGrip->width.set(g.w);
        mGrip->height.set(g.h);
    }

    void FloatWindow::advance(double nowMs)
    {
        if (mWanted != mApplied)
        {
            mAppear.animateTo(mWanted ? 1.0 : 0.0, mWanted ? motion::kModalOpenMs : motion::kModalCloseMs, Easing::EaseOutCubic, nowMs);
            mApplied = mWanted;
        }
        mAppear.update(nowMs);
        opacity.set(mAppear.value());
        if (!isHovered()) mHover.clear();
        mHover.advance(nowMs);
        Segment::advance(nowMs);
    }

    bool FloatWindow::handleGesture(const Gesture &g, const Point &local)
    {
        switch (g.type)
        {
        case Gesture::Type::Move:
            mHover.setHovered(closeRect().contains(local) ? 0 : -1);
            return true;
        case Gesture::Type::Down:
            raise(); // touched: to the front
            mDragging = false;
            mGrab = local;
            return true;
        case Gesture::Type::DragStart:
            mDragging = titleRect().contains(mGrab); // only the title bar moves the window
            [[fallthrough]];
        case Gesture::Type::Drag:
            if (mDragging && parent())
            {
                // the pointer is the animation; the window stays inside the layer
                const Point inParent = parent()->toLocal(g.pos);
                const double W = parent()->width.value(), H = parent()->height.value();
                x.set(std::clamp(inParent.x - mGrab.x, 0.0, std::max(0.0, W - width.value())));
                y.set(std::clamp(inParent.y - mGrab.y, 0.0, std::max(0.0, H - kTitleH)));
            }
            return true;
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            mDragging = false;
            return true;
        case Gesture::Type::Click:
            if (closeRect().contains(local)) { close(); if (onClosed) onClosed(); }
            return true;
        default:
            return true;
        }
    }

    void FloatWindow::onPaint(IRenderTarget &t) const
    {
        const double W = width.value(), H = height.value();
        drawRoundedRect(t, Rect{0.5, 0.5, W - 1.0, H - 1.0}, radius::control(), Paint::filledStroked(palette::popover(), palette::border(), 1.0));
        drawRoundedRect(t, Rect{1.0, 1.0, W - 2.0, kTitleH - 1.0}, radius::control(), Paint::filled(palette::secondary()));
        t.setStroke(palette::border(), 1.0);
        t.beginPath(); t.moveTo(0, kTitleH - 0.5); t.lineTo(W, kTitleH - 0.5); t.strokePath();
        const Rect c = closeRect();
        t.setFill(palette::foreground());
        t.drawText(textfit::ellipsize(t, ::arstro::solaris_ui::shown(mTitle), std::max(0.0, c.x - 2.0 * space::padX()), 11.0, font::sansMedium()), space::padX(),
                   textfit::baseline(kTitleH * 0.5, 11.0), 11.0, font::sansMedium());
        const double hv = mHover.amount(0);
        if (hv > 0.001) drawRoundedRect(t, c, radius::control(), Paint::filled(palette::hoverWash(hv)));
        const Color xc = lerpColor(palette::mutedForeground(), palette::foreground(), hv);
        glyph::line(t, c.x + 6.0, c.y + 6.0, c.right() - 6.0, c.bottom() - 6.0, xc, 1.3);
        glyph::line(t, c.right() - 6.0, c.y + 6.0, c.x + 6.0, c.bottom() - 6.0, xc, 1.3);
    }

    // ── the layer ───────────────────────────────────────────────────────────────────────────

    FloatWindow &WindowLayer::place(std::shared_ptr<FloatWindow> w, double width, double height)
    {
        // a new window: cascade from the top right, inside the layer
        const double W = this->width.value(), H = this->height.value();
        const double ww = std::min(width, std::max(160.0, W - 13.0)), hh = std::min(height, std::max(120.0, H - 13.0));
        const double off = 26.0 * (mCascade++ % 6);
        w->width.set(ww);
        w->height.set(hh);
        w->x.set(std::clamp(W - ww - 19.5 - off, 0.0, std::max(0.0, W - ww)));
        w->y.set(std::clamp(13.0 + off, 0.0, std::max(0.0, H - hh)));
        addChild(w);
        mWindows[w->key()] = w;
        return *w;
    }

    namespace
    {
        /** R-UI-25: Pulsar's window — the standalone's height: its tallest page, the deck under it, the title. */
        double machineHeight(DevicePanel &panel)
        {
            panel.advance(0.0); // built from the model it was bound to
            AnalogFace *f = panel.face();
            const double face = f ? f->tallestPage(1170.0) : 760.0;
            return face + (panel.pulsarDeck() ? PulsarDeck::kDeckH : 0.0) + panel.bodyTop() + FloatWindow::kTitleH + 2.0;
        }
    }

    FloatWindow &WindowLayer::openDevice(const std::string &dv)
    {
        const std::string key = "dev:" + dv;
        FloatWindow *w = window(key);
        if (!w)
        {
            auto panel = std::make_shared<DevicePanel>(dv);
            panel->onCommand = [this](const std::string &l) { return onCommand ? onCommand(l) : false; };
            panel->onMenu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point world) { if (onMenu) onMenu(std::move(items), world); };
            panel->onRename = [this](const std::string &cur, Point world, std::function<void(const std::string &)> done) {
                if (onRename) onRename(cur, world, std::move(done));
            };
            panel->onOpenPattern = [this](const std::string &pt) { openRoll(pt); };
            panel->onCopy = [this](const std::string &text) { if (onCopy) onCopy(text); };
            panel->idsAmount = [this] { return idsAmount ? idsAmount() : 0.0; };
            panel->readSample = [this](const std::string &d, std::vector<float> &mono, double &rate) { return deviceSample && deviceSample(d, mono, rate); };
            panel->readSpectrum = [this](const std::string &d, float *db, int points) { return deviceSpectrum && deviceSpectrum(d, db, points); };
            panel->bind(mModel, mInteracting);
            // an instrument's window opens wide enough for its face's modules, three a row (R-UI-12); an effect's list is narrow
            bool instrument = false, machine = false, drum = false, position = false, prism = false, entangle = false, venturi = false, grand = false, aether = false;
            for (const auto &s : mModel.strips)
                for (const auto &d : s.devices)
                    if (d.id == dv)
                    {
                        instrument = d.instrument && panel->analogFace;
                        machine = instrument && d.type == "pulsar"; // R-UI-19: a hardware face is larger — it opens with room for it
                        drum = d.type == "drumfactory";              // R-UI-24: a designed face, its own size
                        position = d.type == "trueposition" && panel->analogFace; // R-UI-28: likewise
                        prism = d.type == "prism" && panel->analogFace;              // R-UI-29: likewise
                        entangle = d.type == "entangle" && panel->analogFace;        // R-UI-31: likewise
                        venturi = d.type == "venturi" && panel->analogFace;          // R-UI-32: likewise
                        grand = d.type == "grand" && panel->analogFace;              // R-UI-38: likewise
                        aether = d.type == "aether" && panel->analogFace;            // R-UI-39: likewise
                    }
            w = aether ? &place(std::make_shared<FloatWindow>(key, panel), AetherEditor::kWidth + 2.0, AetherEditor::kHeight + DevicePanel::kHeaderH + FloatWindow::kTitleH + 2.0)
              : grand ? &place(std::make_shared<FloatWindow>(key, panel), GrandEditor::kWidth + 2.0, GrandEditor::kHeight + DevicePanel::kHeaderH + FloatWindow::kTitleH + 2.0)
              : venturi ? &place(std::make_shared<FloatWindow>(key, panel), VenturiEditor::kWidth + 2.0, VenturiEditor::kHeight + DevicePanel::kHeaderH + FloatWindow::kTitleH + 2.0)
              : entangle ? &place(std::make_shared<FloatWindow>(key, panel), EntangleEditor::kWidth + 2.0, EntangleEditor::kHeight + DevicePanel::kHeaderH + FloatWindow::kTitleH + 2.0)
              : prism ? &place(std::make_shared<FloatWindow>(key, panel), PrismEditor::kWidth + 2.0, PrismEditor::kHeight + DevicePanel::kHeaderH + FloatWindow::kTitleH + 2.0)
              : position ? &place(std::make_shared<FloatWindow>(key, panel), TruePositionEditor::kWidth + 2.0, TruePositionEditor::kHeight + DevicePanel::kHeaderH + FloatWindow::kTitleH + 2.0)
              : drum ? &place(std::make_shared<FloatWindow>(key, panel), DrumFactoryEditor::kWidth + 2.0, DrumFactoryEditor::kHeight + DevicePanel::kHeaderH + FloatWindow::kTitleH + 2.0)
              : machine && panel->songControls ? &place(std::make_shared<FloatWindow>(key, panel), PulsarLab::kW + 2.0, PulsarLab::kH + DevicePanel::kHeaderH + FloatWindow::kTitleH + 2.0) // R-UI-36
              : machine ? &place(std::make_shared<FloatWindow>(key, panel), 1172.0, machineHeight(*panel))
              : instrument ? &place(std::make_shared<FloatWindow>(key, panel), 820.0, 580.0) : &place(std::make_shared<FloatWindow>(key, panel), 390.0, 520.0);
            if (machine || drum || position || prism || entangle || venturi || grand || aether) w->setFixedSize(true);
            if (grand) w->contentMoves = [p = panel.get()] { return p->wantsFrames(); }; // R-UI-38: a string fading wants frames // R-UI-26: a designed face, one size
        }
        w->open();
        bind(mModel, mInteracting); // its title, now
        return *w;
    }

    FloatWindow &WindowLayer::openRoll(const std::string &pt, const std::string &ac)
    {
        const std::string key = "roll:" + pt;
        FloatWindow *w = window(key);
        if (!w)
        {
            auto roll = std::make_shared<PianoRoll>(pt);
            roll->onCommand = [this](const std::string &l) { return onCommand ? onCommand(l) : false; };
            roll->onMenu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point world) { if (onMenu) onMenu(std::move(items), world); };
            roll->setClipboard(mNoteClipboard); // copy in one roll, paste in any
            roll->bind(mModel);
            w = &place(std::make_shared<FloatWindow>(key, roll), 720.0, 520.0); // the tools' row and the four-tab lane (R-ROLL-11) kept from the grid
        }
        if (!ac.empty()) static_cast<PianoRoll &>(w->content()).setClip(ac); // opened from a clip: that clip's roll
        w->open();
        bind(mModel, mInteracting);
        if (onRollOpened) onRollOpened(); // D-25: the roll just opened is where Ctrl+V goes
        return *w;
    }

    FloatWindow &WindowLayer::openAutomation(const std::string &au)
    {
        const std::string key = "auto:" + au;
        FloatWindow *w = window(key);
        if (!w)
        {
            auto panel = std::make_shared<AutomationPanel>(au);
            panel->onCommand = [this](const std::string &l) { return onCommand ? onCommand(l) : false; };
            panel->onRename = [this](const std::string &cur, Point world, std::function<void(const std::string &)> done) {
                if (onRename) onRename(cur, world, std::move(done));
            };
            panel->bind(mModel);
            w = &place(std::make_shared<FloatWindow>(key, panel), 422.5, 390.0);
        }
        w->open();
        bind(mModel, mInteracting);
        return *w;
    }

    FloatWindow &WindowLayer::openLoudness()
    {
        FloatWindow *w = window("loudness");
        if (!w)
        {
            auto panel = std::make_shared<LoudnessPanel>();
            panel->onCommand = [this](const std::string &l) { return onCommand ? onCommand(l) : false; };
            panel->bind(mModel);
            w = &place(std::make_shared<FloatWindow>("loudness", panel), 390.0, 357.5);
            w->setTitle(say("Loudness \xE2\x80\x94 Master"));
        }
        w->open();
        bind(mModel, mInteracting);
        return *w;
    }

    FloatWindow &WindowLayer::openMacros()
    {
        FloatWindow *w = window("macros");
        if (!w)
        {
            auto panel = std::make_shared<MacroPanel>();
            panel->onCommand = [this](const std::string &l) { return onCommand ? onCommand(l) : false; };
            panel->onMenu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point world) { if (onMenu) onMenu(std::move(items), world); };
            panel->onRename = [this](const std::string &cur, Point world, std::function<void(const std::string &)> done) { if (onRename) onRename(cur, world, std::move(done)); };
            panel->bind(mModel);
            w = &place(std::make_shared<FloatWindow>("macros", panel), 585.0, 390.0); // space::u(180) × u(120): a macro's two presses read whole
            w->setTitle(say("Macros"));
        }
        w->open();
        bind(mModel, mInteracting);
        return *w;
    }

    MacroPanel *WindowLayer::macroPanel() const
    {
        FloatWindow *w = window("macros");
        return w ? static_cast<MacroPanel *>(&w->content()) : nullptr;
    }

    FloatWindow &WindowLayer::openKnobs()
    {
        FloatWindow *w = window("knobs");
        if (!w)
        {
            auto panel = std::make_shared<KnobPanel>();
            panel->onCommand = [this](const std::string &l) { return onCommand ? onCommand(l) : false; };
            panel->onMenu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point world) { if (onMenu) onMenu(std::move(items), world); };
            panel->onRename = [this](const std::string &cur, Point world, std::function<void(const std::string &)> done) { if (onRename) onRename(cur, world, std::move(done)); };
            panel->onCopy = [this](const std::string &text) { if (onCopy) onCopy(text); };
            panel->bind(mModel);
            w = &place(std::make_shared<FloatWindow>("knobs", panel), 585.0, 390.0); // the Macros window's
            w->setTitle(say("Macro Knobs"));
        }
        w->open();
        bind(mModel, mInteracting);
        return *w;
    }

    KnobPanel *WindowLayer::knobPanel() const
    {
        FloatWindow *w = window("knobs");
        return w ? static_cast<KnobPanel *>(&w->content()) : nullptr;
    }

    FloatWindow &WindowLayer::openVideo()
    {
        FloatWindow *w = window("video");
        if (!w)
        {
            auto panel = std::make_shared<VideoPanel>();
            panel->frameSource = [this](const std::string &file, double t, int bw, int bh, VideoImage &out) { return videoFrame && videoFrame(file, t, bw, bh, out); };
            panel->bind(mModel);
            w = &place(std::make_shared<FloatWindow>("video", panel), 448.0, 299.0); // 16:9 over its foot, under the title
        }
        w->open();
        bind(mModel, mInteracting);
        return *w;
    }

    VideoPanel *WindowLayer::videoPanel() const
    {
        FloatWindow *w = window("video");
        return w ? static_cast<VideoPanel *>(&w->content()) : nullptr;
    }

    LoudnessPanel *WindowLayer::loudnessPanel() const
    {
        FloatWindow *w = window("loudness");
        return w ? static_cast<LoudnessPanel *>(&w->content()) : nullptr;
    }

    AutomationPanel *WindowLayer::automationPanel(const std::string &au) const
    {
        FloatWindow *w = window("auto:" + au);
        return w ? static_cast<AutomationPanel *>(&w->content()) : nullptr;
    }

    bool FloatWindow::resizing() const { return mGrip && mGrip->held(); }
    void FloatWindow::setFixedSize(bool fixed)
    {
        mFixed = fixed;
        if (mGrip) mGrip->visible = !fixed;
    }


    Cursor WindowLayer::dragCursor() const
    {
        for (const auto &ch : children())
        {
            auto *w = dynamic_cast<FloatWindow *>(ch.get());
            if (!w || !w->isOpen()) continue;
            if (w->resizing()) return Cursor::ResizeDiag;
            if (w->key().rfind("roll:", 0) == 0)
            {
                const Cursor c = static_cast<PianoRoll &>(w->content()).dragCursor();
                if (c != Cursor::Default) return c;
            }
        }
        return Cursor::Default;
    }

    bool WindowLayer::cursorAt(const Point &world, Cursor &c) const
    {
        // the front-most window under the point decides — it covers what is beneath it
        for (auto it = children().rbegin(); it != children().rend(); ++it)
        {
            auto *w = dynamic_cast<FloatWindow *>(it->get());
            if (!w || !w->isOpen() || !w->hitTest(world)) continue;
            const Point local = w->toLocal(world);
            c = Cursor::Default;
            if (w->gripRect().contains(local)) c = Cursor::ResizeDiag;
            else if (w->key().rfind("roll:", 0) == 0)
            {
                auto &roll = static_cast<PianoRoll &>(w->content());
                c = roll.cursorAt(roll.toLocal(world));
            }
            return true;
        }
        return false;
    }

    PianoRoll *WindowLayer::frontRoll() const
    {
        // the stacking order is the child order: the last open window is in front
        for (auto it = children().rbegin(); it != children().rend(); ++it)
        {
            auto *w = dynamic_cast<FloatWindow *>(it->get());
            if (!w || !w->isOpen()) continue;
            return w->key().rfind("roll:", 0) == 0 ? static_cast<PianoRoll *>(&w->content()) : nullptr;
        }
        return nullptr;
    }

    bool WindowLayer::inFrontRoll(const Point &world) const
    {
        for (auto it = children().rbegin(); it != children().rend(); ++it)
        {
            auto *w = dynamic_cast<FloatWindow *>(it->get());
            if (!w || !w->isOpen()) continue;
            return w->key().rfind("roll:", 0) == 0 && w->localBounds().contains(w->toLocal(world)); // its title bar too
        }
        return false;
    }

    PianoRoll *WindowLayer::roll(const std::string &pt) const
    {
        FloatWindow *w = window("roll:" + pt);
        return w ? static_cast<PianoRoll *>(&w->content()) : nullptr;
    }

    FloatWindow *WindowLayer::window(const std::string &key) const
    {
        const auto it = mWindows.find(key);
        return it == mWindows.end() ? nullptr : it->second.get();
    }

    DevicePanel *WindowLayer::devicePanel(const std::string &dv) const
    {
        FloatWindow *w = window("dev:" + dv);
        return w ? static_cast<DevicePanel *>(&w->content()) : nullptr;
    }

    void WindowLayer::accessibles(std::vector<A11yNode> &out)
    {
        for (const auto &ch : children()) // stacking order: the front window last
        {
            auto *w = dynamic_cast<FloatWindow *>(ch.get());
            if (!w || !w->isOpen()) continue;
            out.push_back(a11yNode("window." + w->key() + ".close", "button", fillIn(tr("Close {1}"), w->title()), worldRect(*w, w->closeRect())));
            if (w->key().rfind("dev:", 0) == 0) static_cast<DevicePanel &>(w->content()).accessibles(out);
        }
    }

    bool WindowLayer::isOpen(const std::string &key) const
    {
        const FloatWindow *w = window(key);
        return w && w->isOpen();
    }

    void WindowLayer::close(const std::string &key)
    {
        if (FloatWindow *w = window(key)) w->close();
    }

    void WindowLayer::bind(const solaris::AppModel &m, bool interacting)
    {
        mModel = m;
        mInteracting = interacting;
        for (auto &kv : mWindows)
        {
            FloatWindow &w = *kv.second;
            if (kv.first.rfind("dev:", 0) == 0)
            {
                auto &panel = static_cast<DevicePanel &>(w.content());
                panel.bind(m, interacting);
                // titled by the device — ours as arstro's ("Prism by arstro", R-UI-30), another maker's plugin by its own
                // name — and where it sits ("on Pulsar": the strip, which is often named after its instrument); a device
                // removed by anyone takes its window with it
                std::string title = kv.first.substr(4);
                auto named = [](const solaris::DeviceModel &d) { return d.plugin.empty() ? say("{1} by arstro", d.label) : d.label; };
                for (const auto &s : m.strips)
                    for (const auto &d : s.devices)
                        if (d.id == panel.device()) title = named(d) + " \xE2\x80\x94 " + say("on {1}", s.name);
                for (const auto &d : m.masterDevices)
                    if (d.id == panel.device()) title = named(d) + " \xE2\x80\x94 " + say("on {1}", say("Master"));
                w.setTitle(title);
                if (!panel.present() && w.isOpen()) w.close();
            }
            else if (kv.first.rfind("roll:", 0) == 0)
            {
                auto &roll = static_cast<PianoRoll &>(w.content());
                roll.bind(m);
                w.setTitle(roll.title());
                if (!roll.present() && w.isOpen()) w.close(); // a pattern deleted by anyone takes its roll with it
            }
            else if (kv.first.rfind("auto:", 0) == 0)
            {
                auto &panel = static_cast<AutomationPanel &>(w.content());
                panel.bind(m);
                w.setTitle(panel.title());                    // a rename from anywhere retitles it
                if (!panel.present() && w.isOpen()) w.close(); // an automation deleted by anyone takes its window with it
            }
            else if (kv.first == "loudness") static_cast<LoudnessPanel &>(w.content()).bind(m);
            else if (kv.first == "knobs") static_cast<KnobPanel &>(w.content()).bind(m);
            else if (kv.first == "macros") static_cast<MacroPanel &>(w.content()).bind(m);
            else if (kv.first == "video") // R-VIDEO-1: titled by its file
            {
                static_cast<VideoPanel &>(w.content()).bind(m);
                const size_t slash = m.video.src.find_last_of('/');
                w.setTitle(m.video.id.empty() ? say("Video") : say("Video \xE2\x80\x94 {1}", slash == std::string::npos ? m.video.src : m.video.src.substr(slash + 1)));
            }
        }
    }

    void WindowLayer::layout()
    {
        const double W = width.value(), H = height.value();
        for (auto &kv : mWindows)
        {
            FloatWindow &w = *kv.second;
            if (kv.first.rfind("dev:", 0) == 0 && static_cast<DevicePanel &>(w.content()).lab())
            {
                // R-UI-36a: Pulsar's lab window is its design's size where there is room and SMALLER where there is not
                // (the face scales into it) — whole inside the layer either way: nothing of it is ever off the screen
                const double fw = PulsarLab::kW + 2.0, fh = PulsarLab::kH + DevicePanel::kHeaderH + FloatWindow::kTitleH + 2.0;
                const double chrome = fh - PulsarLab::kH, sc = std::min(1.0, std::min(W / fw, (H - chrome) / PulsarLab::kH));
                w.width.set(std::max(320.0, std::floor(PulsarLab::kW * sc) + 2.0));
                w.height.set(std::max(200.0, std::floor(PulsarLab::kH * sc) + chrome));
                w.y.set(std::clamp(w.y.value(), 0.0, std::max(0.0, H - w.height.value())));
            }
            // a window resized out of the layer comes back inside it (R4)
            w.x.set(std::clamp(w.x.value(), 0.0, std::max(0.0, W - w.width.value())));
            w.y.set(std::clamp(w.y.value(), 0.0, std::max(0.0, H - FloatWindow::kTitleH)));
            w.layout();
            if (kv.first.rfind("dev:", 0) == 0) static_cast<DevicePanel &>(w.content()).layout();
            else if (kv.first.rfind("roll:", 0) == 0) static_cast<PianoRoll &>(w.content()).layout();
            else if (kv.first.rfind("auto:", 0) == 0) static_cast<AutomationPanel &>(w.content()).layout();
        }
    }

    std::string WindowLayer::samplerAt(Point world) const
    {
        // the topmost open window under the point decides
        const auto &kids = children();
        for (auto it = kids.rbegin(); it != kids.rend(); ++it)
        {
            auto *w = static_cast<FloatWindow *>(it->get());
            if (!w->isOpen() || !w->localBounds().contains(w->toLocal(world))) continue;
            if (w->key().rfind("dev:", 0) != 0) return std::string();
            const auto &panel = static_cast<const DevicePanel &>(w->content());
            return panel.takesSample() ? panel.device() : std::string();
        }
        return std::string();
    }

    std::string WindowLayer::tableAt(Point world) const
    {
        const auto &kids = children();
        for (auto it = kids.rbegin(); it != kids.rend(); ++it)
        {
            auto *w = static_cast<FloatWindow *>(it->get());
            if (!w->isOpen() || !w->localBounds().contains(w->toLocal(world))) continue;
            if (w->key().rfind("dev:", 0) != 0) return std::string();
            const auto &panel = static_cast<const DevicePanel &>(w->content());
            const std::string table = panel.tableAt(world);
            return table.empty() ? std::string() : panel.device() + " " + table;
        }
        return std::string();
    }

    void WindowLayer::setSampleHint(const std::string &dv)
    {
        for (auto &kv : mWindows)
            if (kv.first.rfind("dev:", 0) == 0)
            {
                auto &panel = static_cast<DevicePanel &>(kv.second->content());
                panel.setDropHint(!dv.empty() && panel.device() == dv);
            }
    }

    bool WindowLayer::contextClick(Point world)
    {
        // the topmost open window under the point decides
        const auto &kids = children();
        for (auto it = kids.rbegin(); it != kids.rend(); ++it)
        {
            auto *w = static_cast<FloatWindow *>(it->get());
            if (!w->isOpen() || !w->localBounds().contains(w->toLocal(world))) continue;
            if (w->key().rfind("dev:", 0) == 0) return static_cast<DevicePanel &>(w->content()).contextClick(world);
            if (w->key().rfind("roll:", 0) == 0) return static_cast<PianoRoll &>(w->content()).contextClick(world);
            return false;
        }
        return false;
    }
}
}
