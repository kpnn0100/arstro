#include "PulsarApp.h"
#include "Theme.h"
#include "widgets/AnalogFace.h"
#include "RegistryModel.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

namespace arstro
{
namespace pulsar
{
    using namespace artboard;
    using namespace arstro::solaris_ui;

    class PulsarApp::Access : public solaris_ui::ParamAccess
    {
    public:
        explicit Access(PulsarApp &app) : mApp(app) {}
        double value(int i) const override { return mApp.mEngine.value(i); }
        void begin(int) override {}
        void perform(int i, double v) override { mApp.mEngine.set(i, v); }
        void end(int) override {}
        void play(int pitch, int velocity) override { mApp.mEngine.note(pitch, velocity); }

    private:
        PulsarApp &mApp;
    };

    /** The deck's acts on Pulsar's own engine; its presets: the default, then the files found, a save a file of the user's. */
    class PulsarApp::Host : public solaris_ui::PulsarHost
    {
    public:
        Host(PulsarEngine &e, std::vector<Preset> presets, std::string userDir) : mEngine(e), mUserDir(std::move(userDir))
        {
            PulsarPreset init;
            init.name = "Init";
            init.text = "arstro-preset = 1\ntype = pulsar\nname = Init\n"; // P-UI-8: every value the instrument's own
            init.category = "Init";
            init.factory = true;
            init.init = true;
            mList.push_back(init);
            for (const auto &p : presets)
            {
                if (p.name == "Init") continue; // the default is built in, never a file
                PulsarPreset q;
                q.name = p.name;
                q.text = p.text;
                q.category = p.category;
                q.factory = p.factory;
                mList.push_back(q);
            }
        }
        void note(int pitch, int velocity) override { mEngine.note(pitch, velocity); }
        void bend(double a) override { mEngine.bend(a); }
        void mod(double a) override { mEngine.mod(a); }
        double tempo() const override { return mEngine.tempo(); }
        void setTempo(double bpm) override { mEngine.setTempo(bpm); }
        double level() const override { return mEngine.level(); }
        std::vector<PulsarPreset> presets() const override { return mList; }
        bool loadPreset(const PulsarPreset &p, std::string &shown, std::string &err) override { return mEngine.loadPreset(p.text, shown, err); }
        bool savePreset(const std::string &name, bool replace, std::string &err) override
        {
            // P-UI-8: what plays now — every value that is not the instrument's own — as Solaris's `preset save` writes it
            if (name == "Init") { err = "\"Init\" is the default \xE2\x80\x94 save under another name"; return false; }
            if (mUserDir.empty()) { err = "no folder for your presets"; return false; }
            namespace fs = std::filesystem;
            const fs::path path = fs::path(mUserDir) / (name + ".slpreset");
            std::error_code ec;
            if (fs::exists(path, ec) && !replace) { err = "you have a preset \"" + name + "\""; return false; }
            fs::create_directories(path.parent_path(), ec);
            std::string text = "arstro-preset = 1\ntype = pulsar\nname = " + name + "\n";
            const DeviceType &t = mEngine.type();
            for (int i = 0; i < (int)t.params.size(); ++i)
                if (mEngine.value(i) != t.params[(size_t)i].clamp(t.params[(size_t)i].def))
                    text += t.params[(size_t)i].name + " = " + paramToText(t.params[(size_t)i], mEngine.value(i)) + "\n";
            std::ofstream f(path, std::ios::binary);
            if (!(f << text)) { err = "cannot write " + path.string(); return false; }
            bool there = false;
            for (auto &p : mList)
                if (p.name == name && !p.factory) { p.text = text; there = true; }
            if (!there)
            {
                PulsarPreset q;
                q.name = name;
                q.text = text;
                q.category = "User";
                mList.push_back(q);
            }
            return true;
        }

    private:
        PulsarEngine &mEngine;
        std::string mUserDir;
        std::vector<PulsarPreset> mList;
    };

    PulsarApp::PulsarApp(PulsarEngine &engine, std::vector<Preset> presets, std::string userDir, bool compact) : mEngine(engine)
    {
        mAccess = std::make_unique<Access>(*this);
        mHost = std::make_unique<Host>(engine, std::move(presets), std::move(userDir));
        mEditor = std::make_unique<InstrumentEditor>(engine.type(), *mAccess);
        double w = 0, h = 0;
        preferredSize(w, h); // (this builds the face)
        mDeck = std::make_unique<PulsarDeck>(*mHost);
        mDeck->attach(mEditor->panel().face());
        mFullW = w;
        mFullH = h;
        mCompactView = std::make_unique<PulsarCompact>(engine, *mDeck);
        mCompactView->onLayout = [this](bool c) { setCompact(c); };
        {
            // P-UI-11: the compact layout — the lab face's, on this engine: a `set` is the engine's, a preset the host's
            solaris_ui::PulsarLabHost h;
            h.set = [this](const std::string &assignments) {
                std::string word;
                bool quote = false;
                auto apply = [&] {
                    const auto eq = word.find('=');
                    if (eq != std::string::npos)
                    {
                        std::string value = word.substr(eq + 1);
                        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
                        const int i = mEngine.type().paramIndex(word.substr(0, eq));
                        double v = 0.0;
                        if (i >= 0 && paramFromText(mEngine.type().params[(size_t)i], value, v)) mEngine.set(i, v);
                    }
                    word.clear();
                };
                for (char ch : assignments)
                {
                    if (ch == '"') quote = !quote;
                    if (ch == ' ' && !quote) apply();
                    else word.push_back(ch);
                }
                apply();
            };
            mLab = std::make_unique<solaris_ui::PulsarLab>(std::move(h));
            mLab->setCompact(true);
            mLab->setPresets(mHost.get());
            mLab->onFullLayout = [this] { setCompact(false); };
            bindLab();
        }
        mCompact = compact;
        preferredSize(w, h);
        setSize(w, h);
    }

    PulsarApp::~PulsarApp() = default;

    void PulsarApp::bindLab()
    {
        // the lab draws from a model: the engine's values as one — made again only when a value moved
        const DeviceType &t = mEngine.type();
        std::vector<double> v((size_t)t.params.size());
        for (int i = 0; i < (int)v.size(); ++i) v[(size_t)i] = mEngine.value(i);
        if (v == mLabValues) return;
        mLabValues = v;
        solaris::DeviceModel m = solaris::deviceModelOf(t, v);
        m.id = "pulsar";
        mLab->bind(m);
    }

    void PulsarApp::preferredSize(double &w, double &h)
    {
        if (mCompact) { w = PulsarCompact::kDesignW; h = PulsarCompact::kDesignH; return; }
        mEditor->preferredSize(w, h);
        h += kDeckH;
    }

    void PulsarApp::setCompact(bool compact)
    {
        mSheet.setOpen(false);
        mCompactView->sheet().setOpen(false);
        if (compact == mCompact) return;
        // one instrument, two layouts: the preset that plays is the same in either
        if (compact) mLab->setPresetName(mDeck->presetName());
        else if (mLab->presetName() != mDeck->presetName())
            for (int i = 0; i < (int)mDeck->presetList().size(); ++i)
                if (mDeck->presetList()[(size_t)i].name == mLab->presetName()) { mDeck->reloadPresets(); mDeck->loadPreset(i); break; }
        mCompact = compact;
        double w = 0, h = 0;
        preferredSize(w, h);
        setSize(w, h);
        mLayoutFade.set(0.0); // the other layout arrives through its opacity
        mLayoutFade.animateTo(1.0, 220.0, artboard::Easing::EaseOutCubic, mNowMs);
        if (onLayout) onLayout(compact);
    }

    Rect PulsarApp::gearRect() const
    {
        // on the nameplate, in the gap before its pages' tabs: after the tempo's reading, clear of every tab
        const auto *face = mEditor->panel().face();
        if (!face || face->pageCount() == 0) return Rect{mW - 60.0, 9.0, 28.0, 28.0};
        const Rect tab = face->tabRect(0);
        return Rect{face->x.value() + tab.x - 40.0, face->y.value() + 9.0, 28.0, 28.0};
    }

    void PulsarApp::place()
    {
        if (!mDeck) return;
        const auto *face = mEditor->panel().face();
        mDeck->setGeometry(mW, editorH(), face ? face->x.value() : 0.0, face ? face->y.value() : 0.0);
    }

    void PulsarApp::setSize(double w, double h)
    {
        if (mCompact)
        {
            mW = w;
            mH = h;
            mCompactView->setSize(w, h); // it scales to the screen it is given
            return;
        }
        mW = std::max(InstrumentEditor::kMinWidth + kPanelW, w);
        mH = std::max(InstrumentEditor::kMinHeight + kDeckH, h);
        mEditor->setSize(mW, mH - kDeckH);
        place();
    }

    void PulsarApp::pointer(int kind, double x, double y, int button, double timeMs, bool shift, bool ctrl)
    {
        mNowMs = timeMs;
        if (mCompact)
        {
            mLab->pointerIn(kind, x, y, button, mW, mH, timeMs);
            bindLab();
            return;
        }
        place();
        if (kind == 0 && button == 0)
        {
            // the gear and its sheet, over the face
            if (mSheet.open())
            {
                const int hit = mSheet.press(Point{x, y});
                if (hit == 1) setCompact(true);
                else if (hit == 0) mSheet.setOpen(false);
                else if (hit == 2 || hit == 3) mEngine.setTempo(mEngine.tempo() + (hit == 2 ? -1.0 : 1.0));
                return;
            }
            if (gearRect().contains(Point{x, y})) { mSheet.setOpen(true); return; }
        }
        // the deck (and its browser, over the face) first; the face has the pointer from a press in it until the release,
        // wherever it goes (a knob's drag may run over the deck); a move with no button down to whichever it is over
        if (!mInEditor && mDeck->pointer(kind, x, y, button, timeMs)) return;
        const bool inDeck = y >= editorH();
        if (kind == 0) mInEditor = !inDeck;
        if (mInEditor || (kind == 1 && !inDeck)) mEditor->pointer(kind, x, y, button, timeMs, shift, ctrl);
        if (kind == 2) mInEditor = false;
    }

    void PulsarApp::wheel(double x, double y, double notches, double timeMs)
    {
        if (mCompact) { mLab->wheelIn(x, y, notches, mW, mH); return; }
        if (mDeck->wheel(x, y, notches)) return;
        if (y < editorH()) mEditor->wheel(x, y, notches, timeMs);
    }

    bool PulsarApp::key(int ch, bool down) { return mDeck->key(ch, down); }

    void PulsarApp::render(IRenderTarget &t, double nowMs)
    {
        mNowMs = nowMs;
        mLayoutFade.update(nowMs);
        const double a = mLayoutFade.value();
        if (a < 0.999)
        {
            t.setFill(neon::bgOuter());
            t.beginPath(); t.moveTo(0, 0); t.lineTo(mW, 0); t.lineTo(mW, mH); t.lineTo(0, mH); t.closePath();
            t.fillPath();
            t.pushLayer(a);
        }
        if (mCompact)
        {
            bindLab();
            mLab->renderInto(t, mW, mH, nowMs);
        }
        else
        {
            place();
            mEditor->render(t, nowMs);
            mDeck->render(t, nowMs);
            const Rect g = gearRect();
            drawGear(t, g, mSheet.amount());
            mSheet.place(g.right(), g.bottom() + 8.0, 1.0);
            mSheet.render(t, nowMs, false, mEngine.tempo());
        }
        if (a < 0.999) t.popLayer();
    }
}
}
