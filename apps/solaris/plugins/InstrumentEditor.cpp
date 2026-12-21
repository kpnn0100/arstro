#include "InstrumentEditor.h"
#include "EmbeddedFonts.h"
#include "RegistryModel.h"
#include "widgets/AnalogFace.h"
#include "../../interstellar/app/widgets/TextFit.h"
#include <algorithm>
#include <cmath>
#include <mutex>
#include "drumfactory/face/DrumFactoryInPlugin.h"
#include "trueposition/face/TruePositionInPlugin.h"
#include "prism/face/PrismInPlugin.h"
#include "entangle/face/EntangleInPlugin.h"
#include "venturi/face/VenturiInPlugin.h"
#include "aether/face/AetherInPlugin.h"
#include "grand/face/GrandInPlugin.h"

namespace arstro
{
namespace solaris_ui
{
    using namespace artboard;
    namespace textfit = interstellar_v1::textfit;

    namespace
    {
        // the instruments' adapters: apps/solaris/instrument/<name>/<Name>InPlugin.h (included above)
    }

    InstrumentEditor::InstrumentEditor(const DeviceType &type, ParamAccess &access) : mType(type), mAccess(access)
    {
        // the suite's typeface is IN the binary (design rule §2.3) and the accent is Solaris's teal (R-UI-2):
        // both process-wide, both before a widget is built
        static std::once_flag fonts;
        std::call_once(fonts, [] { cosmo_v2::registerEmbeddedFonts(); });
        installSolarisAccent();
        mRoot = std::make_shared<Segment>();
        mPanel = std::make_shared<DevicePanel>(kDevice);
        mPanel->songControls = false;
        mPanel->bare = type.name == "pulsar"; // R-UI-23: a designed face names itself
        mPanel->onCommand = [this](const std::string &line) { return command(line); };
        mRoot->addChild(mPanel);
        if (!type.noteNames.empty())
        {
            // a kit: its pads over the panel; a pad picked shows the parameters that shape it
            mPads = std::make_shared<PadGrid>(type, access);
            mPads->onPick = [this](const std::string &prefix) { mPanel->revealGroup(prefix); };
            mRoot->addChild(mPads);
        }
        if (type.name == "drumfactory" && access.sample())
        {
            // R-UI-24: a drum drawn by hand has its own face — in the panel's place
            mDrumAccess = std::make_unique<PluginDrumAccess>(type, access);
            mDrum = std::make_shared<DrumFactoryEditor>(*mDrumAccess);
            mPanel->visible = false;
            mRoot->addChild(mDrum);
        }
        if (type.name == "trueposition")
        {
            // R-UI-28: the user's own plugin's face, in the panel's place
            mPositionAccess = std::make_unique<PluginPositionAccess>(type, access);
            mPosition = std::make_shared<TruePositionEditor>(*mPositionAccess);
            mPanel->visible = false;
            mRoot->addChild(mPosition);
        }
        if (type.name == "grand")
        {
            // R-UI-38: Grand's face, in the panel's place
            mGrandAccess = std::make_unique<PluginGrandAccess>(type, access);
            mGrand = std::make_shared<GrandEditor>(*mGrandAccess);
            mPanel->visible = false;
            mRoot->addChild(mGrand);
        }
        if (type.name == "aether")
        {
            // R-UI-39: Aether's face, in the panel's place
            mAetherAccess = std::make_unique<PluginAetherAccess>(type, access);
            mAether = std::make_shared<AetherEditor>(*mAetherAccess);
            mPanel->visible = false;
            mRoot->addChild(mAether);
        }
        if (type.name == "venturi")
        {
            // R-UI-32: Venturi's face, in the panel's place
            mVenturiAccess = std::make_unique<PluginVenturiAccess>(type, access);
            mVenturi = std::make_shared<VenturiEditor>(*mVenturiAccess);
            mPanel->visible = false;
            mRoot->addChild(mVenturi);
        }
        if (type.name == "entangle")
        {
            // R-UI-31: Entangle's face, in the panel's place
            mEntangleAccess = std::make_unique<PluginEntangleAccess>(type, access);
            mEntangle = std::make_shared<EntangleEditor>(*mEntangleAccess);
            mPanel->visible = false;
            mRoot->addChild(mEntangle);
        }
        if (type.name == "prism")
        {
            // R-UI-29: Prism's face, in the panel's place
            mPrismAccess = std::make_unique<PluginPrismAccess>(type, access);
            mPrism = std::make_shared<PrismEditor>(*mPrismAccess);
            mPanel->visible = false;
            mRoot->addChild(mPrism);
        }
        mRecognizer.setSink([this](const Gesture &g) { mRoot->onGesture(g); });
        refresh();
    }

    void InstrumentEditor::preferredSize(double &w, double &h)
    {
        if (mPosition) { w = TruePositionEditor::kWidth; h = TruePositionEditor::kHeight; return; } // R-UI-28: one size
        if (mPrism) { w = PrismEditor::kWidth; h = PrismEditor::kHeight; return; }                  // R-UI-29: one size
        if (mGrand) { w = GrandEditor::kWidth; h = GrandEditor::kHeight; return; }                  // R-UI-38: one size
        if (mVenturi) { w = VenturiEditor::kWidth; h = VenturiEditor::kHeight; return; }           // R-UI-32: one size
        if (mAether) { w = AetherEditor::kWidth; h = AetherEditor::kHeight; return; }              // R-UI-39: one size
        if (mEntangle) { w = EntangleEditor::kWidth; h = EntangleEditor::kHeight; return; }         // R-UI-31: one size
        if (mDrum) { w = DrumFactoryEditor::kWidth; h = DrumFactoryEditor::kHeight; return; } // a designed face: one size
        mPanel->advance(0.0); // built from the model the constructor bound
        if (AnalogFace *f = mPanel->face())
        {
            w = f->hardware() ? kMachineWidth : kFaceWidth;
            h = mPanel->headerH() + (mPads ? mPads->contentHeight() : 0.0) + f->tallestPage(w); // R-UI-20: no page scrolls
            if (f->hardware()) h = std::min(h, kMachineHeight);
            return;
        }
        w = kWidth;
        h = kHeight;
    }

    bool InstrumentEditor::fixedSize() const { return mDrum != nullptr || mPosition != nullptr || mPrism != nullptr || mEntangle != nullptr || mVenturi != nullptr || mGrand != nullptr || mAether != nullptr || mPanel->bare; }

    void InstrumentEditor::setSize(double w, double h)
    {
        mW = std::max(kMinWidth, w);
        mH = std::max(kMinHeight, h);
    }

    void InstrumentEditor::refresh()
    {
        // the host's values → a model of one device; a new revision only when something moved
        std::vector<double> v(mType.params.size());
        for (size_t i = 0; i < v.size(); ++i) v[i] = mAccess.value((int)i);
        if (mBound && v == mShown) return;
        for (size_t i = 0; i < v.size() && mBound; ++i)
            if (v[i] != mShown[i]) mLast = mType.params[i].name; // whoever changed it, it is lit (R-WIN-2)
        mShown = v;
        solaris::DeviceModel d = solaris::deviceModelOf(mType, v);
        d.id = kDevice;
        d.lastChanged = mLast;
        solaris::StripModel s;
        s.id = "ch_1";
        s.name = mType.label;
        s.kind = "instrument";
        s.devices = {d};
        mModel.strips = {s};
        mModel.revision++;
        mPanel->bind(mModel, mDown);
        mBound = true;
    }

    bool InstrumentEditor::command(const std::string &line)
    {
        // `set dv_1.<name>=<value> [dv_1.<name>=<value> …]` — the only line the panel sends with the song's controls
        // off; a value with a space comes quoted (D-31), and a badge dropped on a knob sends three at once (R-UI-22)
        if (line.rfind("set ", 0) != 0) return false;
        std::vector<std::string> parts;
        std::string cur;
        bool quoted = false;
        for (size_t k = 4; k < line.size(); ++k)
        {
            const char ch = line[k];
            if (ch == '"') quoted = !quoted;
            if (ch == ' ' && !quoted) { if (!cur.empty()) parts.push_back(cur); cur.clear(); }
            else cur += ch;
        }
        if (!cur.empty()) parts.push_back(cur);
        bool all = !parts.empty();
        for (const auto &part : parts) all = assignOne(part) && all;
        return all;
    }

    bool InstrumentEditor::assignOne(const std::string &part)
    {
        const std::string head = std::string(kDevice) + ".";
        if (part.rfind(head, 0) != 0) return false;
        const auto eq = part.find('=', head.size());
        if (eq == std::string::npos) return false;
        const std::string name = part.substr(head.size(), eq - head.size());
        std::string text = part.substr(eq + 1);
        if (text.size() >= 2 && text.front() == '"' && text.back() == '"') text = text.substr(1, text.size() - 2);
        for (size_t i = 0; i < mType.params.size(); ++i)
        {
            if (mType.params[i].name != name) continue;
            double v = 0;
            if (!paramFromText(mType.params[i], text, v)) return false;
            const int k = (int)i;
            if (mDown)
            {
                // a press: begun once, performed per step (a step that moved nothing says nothing), ended at release
                if (mBegun.insert(k).second) mAccess.begin(k);
                const auto was = mSent.find(k);
                if (was != mSent.end() && was->second == v) return true;
                mSent[k] = v;
                mAccess.perform(k, v);
            }
            else
            {
                mAccess.begin(k);
                mAccess.perform(k, v);
                mAccess.end(k);
            }
            mLast = name;
            return true;
        }
        return false;
    }

    void InstrumentEditor::pointer(int kind, double x, double y, int button, double timeMs, bool shift, bool ctrl)
    {
        if (kind == 0) mDown = true;
        RawPointer rp{};
        rp.kind = kind == 0 ? RawPointer::Kind::Down : (kind == 2 ? RawPointer::Kind::Up : RawPointer::Kind::Move);
        rp.pos = Point{x, y};
        rp.button = button == 2 ? PointerButton::Right : PointerButton::Left;
        rp.timeMs = timeMs;
        rp.shift = shift;
        rp.ctrl = ctrl;
        mRecognizer.feed(rp);
        if (kind == 2)
        {
            // the click a release makes (a choice, a reset) has landed inside the press: now every edit ends
            for (int k : mBegun) mAccess.end(k);
            mBegun.clear();
            mSent.clear();
            mDown = false;
        }
    }

    // ── a kit's pads ────────────────────────────────────────────────────────────────────────

    PadGrid::PadGrid(const DeviceType &type, ParamAccess &access) : mAccess(access)
    {
        clipToBounds = true;
        for (size_t i = 0; i < type.noteNames.size(); ++i)
        {
            Pad p;
            p.note = type.noteNames[i].first;
            p.name = type.noteNames[i].second;
            for (const auto &np : type.notePrefixes)
                if (np.first == p.note) p.prefix = np.second; // the registry joins a key to its parameters (REQ-device-9)
            mPads.push_back(std::move(p));
        }
    }

    double PadGrid::contentHeight() const
    {
        const int rows = ((int)mPads.size() + kColumns - 1) / kColumns;
        return rows <= 0 ? 0.0 : 2.0 * kPad + rows * kPadH + (rows - 1) * kGap;
    }

    Rect PadGrid::padRect(int i) const
    {
        const double w = (width.value() - 2.0 * kPad - (kColumns - 1) * kGap) / kColumns;
        const int r = i / kColumns, c = i % kColumns;
        return Rect{kPad + c * (w + kGap), kPad + r * (kPadH + kGap), std::max(0.0, w), kPadH};
    }

    int PadGrid::padAt(const Point &p) const
    {
        for (int i = 0; i < padCount(); ++i)
            if (padRect(i).contains(p)) return i;
        return -1;
    }

    void PadGrid::advance(double nowMs)
    {
        mNowMs = nowMs;
        for (int i = 0; i < padCount(); ++i)
        {
            Pad &p = mPads[(size_t)i];
            const bool want = i == mPicked;
            if (want != p.pickLast)
            {
                p.pick.animateTo(want ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs);
                p.pickLast = want;
            }
            if (p.hit)
            {
                // a hit: lit at once (R2, a response this frame), then dying away like the sound
                p.flash.set(1.0);
                p.flash.animateTo(0.0, 320.0, Easing::EaseOutCubic, nowMs);
                p.hit = false;
            }
            p.pick.update(nowMs);
            p.flash.update(nowMs);
        }
        Segment::advance(nowMs);
    }

    bool PadGrid::handleGesture(const Gesture &g, const Point &local)
    {
        switch (g.type)
        {
        case Gesture::Type::Down:
        {
            const int i = padAt(local);
            if (i < 0) return true;
            mHeld = i;
            mPads[(size_t)i].hit = true;
            mAccess.play(mPads[(size_t)i].note, 100);
            if (mPicked != i)
            {
                mPicked = i;
                if (onPick && !mPads[(size_t)i].prefix.empty()) onPick(mPads[(size_t)i].prefix);
            }
            return true;
        }
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            if (mHeld >= 0) mAccess.play(mPads[(size_t)mHeld].note, 0);
            mHeld = -1;
            return true;
        default:
            return true; // the grid is a surface
        }
    }

    void PadGrid::onPaint(IRenderTarget &t) const
    {
        t.setStroke(palette::border(), 1.0);
        t.beginPath(); t.moveTo(0, height.value() - 0.5); t.lineTo(width.value(), height.value() - 0.5); t.strokePath();
        for (int i = 0; i < padCount(); ++i)
        {
            const Pad &p = mPads[(size_t)i];
            const Rect r = padRect(i);
            drawRoundedRect(t, r, radius::control(), Paint::filled(palette::secondary()));
            if (p.flash.value() > 0.001) drawRoundedRect(t, r, radius::control(), Paint::filled(palette::primaryAlpha(0.45 * p.flash.value())));
            if (p.pick.value() > 0.001) drawRoundedRect(t, r, radius::control(), Paint::stroked(palette::primaryAlpha(p.pick.value()), 1.5));
            t.setFill(palette::foreground());
            t.drawText(textfit::ellipsize(t, p.name, r.w - 12.0, 11.0, font::sansMedium()), r.x + 6.0, r.y + 16.0, 11.0, font::sansMedium());
            t.setFill(palette::mutedForeground());
            t.drawText(std::to_string(p.note), r.x + 6.0, r.bottom() - 7.0, 9.0, font::mono());
        }
    }

    void InstrumentEditor::wheel(double x, double y, double notches, double timeMs, bool ctrl)
    {
        RawPointer rp{};
        rp.ctrl = ctrl;
        rp.kind = RawPointer::Kind::Scroll;
        rp.pos = Point{x, y};
        rp.timeMs = timeMs;
        rp.scroll = Point{0.0, -notches * 40.0}; // Solaris's notch (App::wheel)
        mRecognizer.feed(rp);
    }

    void InstrumentEditor::render(IRenderTarget &t, double nowMs)
    {
        refresh();
        mRecognizer.advance(nowMs);
        drawRoundedRect(t, Rect{0, 0, mW, mH}, 0.0, Paint::filled(palette::background()));
        mRoot->width.set(mW);
        mRoot->height.set(mH);
        if (mPads)
        {
            // the pads in the panel's band: under its title, over its rows
            mPads->x.set(0.0);
            mPads->y.set(DevicePanel::kHeaderH);
            mPads->width.set(mW);
            mPads->height.set(mPads->contentHeight());
            mPanel->band = mPads->contentHeight();
        }
        mPanel->x.set(0.0);
        mPanel->y.set(0.0);
        mPanel->width.set(mW);
        mPanel->height.set(mH);
        mPanel->layout();
        if (mGrand)
        {
            mGrand->x.set(std::max(0.0, std::floor((mW - GrandEditor::kWidth) * 0.5)));
            mGrand->y.set(std::max(0.0, std::floor((mH - GrandEditor::kHeight) * 0.5)));
        }
        if (mAether)
        {
            mAether->x.set(std::max(0.0, std::floor((mW - AetherEditor::kWidth) * 0.5)));
            mAether->y.set(std::max(0.0, std::floor((mH - AetherEditor::kHeight) * 0.5)));
        }
        if (mVenturi)
        {
            mVenturi->x.set(std::max(0.0, std::floor((mW - VenturiEditor::kWidth) * 0.5)));
            mVenturi->y.set(std::max(0.0, std::floor((mH - VenturiEditor::kHeight) * 0.5)));
        }
        if (mEntangle)
        {
            mEntangle->x.set(std::max(0.0, std::floor((mW - EntangleEditor::kWidth) * 0.5)));
            mEntangle->y.set(std::max(0.0, std::floor((mH - EntangleEditor::kHeight) * 0.5)));
        }
        if (mPrism)
        {
            mPrism->x.set(std::max(0.0, std::floor((mW - PrismEditor::kWidth) * 0.5)));
            mPrism->y.set(std::max(0.0, std::floor((mH - PrismEditor::kHeight) * 0.5)));
        }
        if (mPosition)
        {
            mPosition->x.set(std::max(0.0, std::floor((mW - TruePositionEditor::kWidth) * 0.5)));
            mPosition->y.set(std::max(0.0, std::floor((mH - TruePositionEditor::kHeight) * 0.5)));
        }
        if (mDrum)
        {
            // its own size, centred in a larger window: the window's size never moves a control (R-UI-24)
            mDrum->x.set(std::max(0.0, std::floor((mW - DrumFactoryEditor::kWidth) * 0.5)));
            mDrum->y.set(std::max(0.0, std::floor((mH - DrumFactoryEditor::kHeight) * 0.5)));
        }
        mRoot->advance(nowMs);
        mPanel->layout(); // rows built this frame are placed this frame
        mRoot->render(t);
        mRoot->renderOverlay(t);
    }
}
}
