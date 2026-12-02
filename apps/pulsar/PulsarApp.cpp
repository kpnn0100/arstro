#include "PulsarApp.h"
#include "Theme.h"
#include "widgets/AnalogFace.h"
#include "../interstellar/app/widgets/TextFit.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace pulsar
{
    using namespace artboard;
    using namespace arstro::solaris_ui; // the suite's tokens: palette, font, and the Neon face's lights (`neon`)
    namespace textfit = interstellar_v1::textfit;

    namespace
    {
        constexpr double kCheek = 22.75;   // the face's wooden cheek (AnalogFace::kCheekW): the deck's are the same boards
        constexpr double kPad = 9.75;
        const int kWhiteSemis[7] = {0, 2, 4, 5, 7, 9, 11};
        bool isBlack(int note) { const int s = ((note % 12) + 12) % 12; return s == 1 || s == 3 || s == 6 || s == 8 || s == 10; }
        /** The white key at or under a note, counted from the keybed's first C. */
        int whiteIndex(int note)
        {
            const int rel = note - PulsarApp::kFirstNote, oct = rel / 12, s = rel % 12;
            int w = 0;
            for (int k = 0; k < 7; ++k)
                if (kWhiteSemis[k] <= s) w = k;
            return oct * 7 + w;
        }
        void rr(IRenderTarget &t, const Rect &r, double rad)
        {
            rad = std::min(rad, 0.5 * std::min(r.w, r.h));
            t.beginPath();
            t.moveTo(r.x + rad, r.y);
            t.lineTo(r.right() - rad, r.y);
            t.quadTo(r.right(), r.y, r.right(), r.y + rad);
            t.lineTo(r.right(), r.bottom() - rad);
            t.quadTo(r.right(), r.bottom(), r.right() - rad, r.bottom());
            t.lineTo(r.x + rad, r.bottom());
            t.quadTo(r.x, r.bottom(), r.x, r.bottom() - rad);
            t.lineTo(r.x, r.y + rad);
            t.quadTo(r.x, r.y, r.x + rad, r.y);
            t.closePath();
        }
        void box(IRenderTarget &t, const Rect &r)
        {
            t.beginPath(); t.moveTo(r.x, r.y); t.lineTo(r.right(), r.y); t.lineTo(r.right(), r.bottom()); t.lineTo(r.x, r.bottom()); t.closePath();
        }
        void line(IRenderTarget &t, double x0, double y0, double x1, double y1, const Color &c, double w)
        {
            t.setStroke(c, w);
            t.beginPath(); t.moveTo(x0, y0); t.lineTo(x1, y1); t.strokePath();
        }
        // the computer's keys: the home row the white keys, the row over it the black ones — an octave and a half
        int semitoneOf(int ch)
        {
            static const char keys[] = "awsedftgyhujkolp";
            for (int i = 0; keys[i]; ++i)
                if (keys[i] == ch) return i;
            return -1;
        }
    }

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

    PulsarApp::PulsarApp(PulsarEngine &engine, std::vector<Preset> presets) : mEngine(engine), mPresets(std::move(presets))
    {
        mKeyNote.fill(-1);
        for (auto &p : mPresets)
        {
            if (p.category.empty()) p.category = Preset::categoryOf(p.text);
            if (std::find(mCats.begin(), mCats.end(), p.category) == mCats.end()) mCats.push_back(p.category);
        }
        std::sort(mCats.begin(), mCats.end());
        mAccess = std::make_unique<Access>(*this);
        mEditor = std::make_unique<InstrumentEditor>(engine.type(), *mAccess);
        double w = 0, h = 0;
        preferredSize(w, h); // (this builds the face)
        setSize(w, h);
        if (auto *face = mEditor->panel().face())
        {
            // the face's nameplate carries what an instrument on its own needs (Solaris R-UI-23): the preset between two
            // steps, the tempo and the keys' octave after it, the level at the right
            face->presetName = [this] { return mError.empty() ? mPresetName : mError; };
            face->onPresetStep = [this](int dir) { stepPreset(dir); };
            face->onPresetOpen = [this] { openBrowser(!mBrowser); };
            face->statusText = [this] {
                char b[48];
                std::snprintf(b, sizeof b, "%d BPM  \xC2\xB7  C%d", (int)std::lround(mEngine.tempo()), mOctave);
                return std::string(b);
            };
            face->level = [this] { return mMeter.value(); };
        }

    }

    PulsarApp::~PulsarApp() = default;

    void PulsarApp::preferredSize(double &w, double &h)
    {
        mEditor->preferredSize(w, h);
        h += kDeckH;
    }

    void PulsarApp::setSize(double w, double h)
    {
        mW = std::max(InstrumentEditor::kMinWidth + kPanelW, w);
        mH = std::max(InstrumentEditor::kMinHeight + kDeckH, h);
        mEditor->setSize(mW, mH - kDeckH);
    }

    // the strip is the face's width (its design's), centred as the face is
    double PulsarApp::keysX() const { return mEditor->panel().face()->originX() + kCheek + kPad + kPanelW; }
    double PulsarApp::whiteW() const
    {
        const auto *face = mEditor->panel().face();
        const double right = face->originX() + (face->designWidth > 0.0 ? face->designWidth : mW) - kCheek - kPad;
        return std::max(4.0, (right - keysX()) / kWhites);
    }

    Rect PulsarApp::wheelRect(int which) const
    {
        const double x0 = mEditor->panel().face()->originX() + kCheek + kPad;
        return Rect{x0 + 14.0 + which * 66.0, editorH() + 16.25, 56.0, kDeckH - 16.25 - kPad - 6.5};
    }

    Rect PulsarApp::keyRect(int note) const
    {
        if (note < kFirstNote || note >= kFirstNote + kKeys) return Rect{};
        const double top = editorH() + 9.75, h = kDeckH - 9.75 - kPad, ww = whiteW();
        if (!isBlack(note)) return Rect{keysX() + whiteIndex(note) * ww, top, ww, h};
        const double bw = ww * 0.62;
        return Rect{keysX() + (whiteIndex(note) + 1) * ww - bw * 0.5, top, bw, h * 0.62};
    }

    int PulsarApp::keyAt(double x, double y) const
    {
        for (int pass = 0; pass < 2; ++pass) // the black keys lie over the white ones
            for (int n = kFirstNote; n < kFirstNote + kKeys; ++n)
                if (isBlack(n) == (pass == 0) && keyRect(n).contains(Point{x, y})) return n;
        return -1;
    }

    Rect PulsarApp::presetKey(int dir) const
    {
        const auto *face = mEditor->panel().face();
        Rect r = face->presetRect(dir);
        r.x += face->x.value();
        r.y += face->y.value();
        return r;
    }

    double PulsarApp::pressAmount(int note) const
    {
        return note >= kFirstNote && note < kFirstNote + kKeys ? mPress[(size_t)(note - kFirstNote)].value() : 0.0;
    }

    void PulsarApp::hold(int note, int velocity)
    {
        if (note < 0 || note > 127) return;
        if (mHeld[(size_t)note]++ == 0) mEngine.note(note, velocity);
    }

    void PulsarApp::release(int note)
    {
        if (note < 0 || note > 127 || mHeld[(size_t)note] == 0) return;
        if (--mHeld[(size_t)note] == 0) mEngine.note(note, 0);
    }

    bool PulsarApp::stepPreset(int dir)
    {
        if (mPresets.empty()) return false;
        const int n = (int)mPresets.size();
        const int next = mPreset < 0 ? (dir > 0 ? 0 : n - 1) : ((mPreset + dir) % n + n) % n;
        return loadPreset(next);
    }

    bool PulsarApp::loadPreset(int next)
    {
        if (next < 0 || next >= (int)mPresets.size()) return false;
        std::string name, err;
        if (!mEngine.loadPreset(mPresets[(size_t)next].text, name, err))
        {
            mError = mPresets[(size_t)next].name + ": " + err; // shown where the name is; the sound is as it was
            return false;
        }
        mError.clear();
        mPreset = next;
        mPresetName = name.empty() ? mPresets[(size_t)next].name : name;
        return true;
    }

    // ── the browser (P-UI-6) ──
    std::vector<int> PulsarApp::inCategory(int k) const
    {
        std::vector<int> out;
        if (k < 0 || k >= categoryCount()) return out;
        for (int i = 0; i < (int)mPresets.size(); ++i)
            if (mPresets[(size_t)i].category == mCats[(size_t)k]) out.push_back(i);
        return out;
    }
    int PulsarApp::categorySize(int k) const { return (int)inCategory(k).size(); }

    void PulsarApp::openBrowser(bool open)
    {
        mBrowser = open && !mPresets.empty();
        if (!mBrowser) return;
        // it opens on the folder of the preset that is playing
        mListScroll = 0.0;
        if (mPreset >= 0)
            for (int k = 0; k < categoryCount(); ++k)
                if (mCats[(size_t)k] == mPresets[(size_t)mPreset].category) mCat = k;
    }

    Rect PulsarApp::browserRect() const
    {
        const Rect bar = presetKey(0);
        return Rect{bar.x, bar.bottom() + 6.5, 468.0, 13.0 + 12 * 26.0};
    }
    Rect PulsarApp::categoryRect(int k) const
    {
        const Rect b = browserRect();
        return Rect{b.x + 6.5, b.y + 6.5 + k * 26.0, 169.0, 24.0};
    }
    Rect PulsarApp::presetRowRect(int row) const
    {
        const Rect b = browserRect();
        return Rect{b.x + 182.0, b.y + 6.5 + row * 26.0 - mListScroll, b.w - 188.5, 24.0};
    }
    std::string PulsarApp::presetRowName(int row) const
    {
        const auto rows = inCategory(mCat);
        return row >= 0 && row < (int)rows.size() ? mPresets[(size_t)rows[(size_t)row]].name : std::string();
    }

    void PulsarApp::pointer(int kind, double x, double y, int button, double timeMs, bool shift, bool ctrl)
    {
        mNowMs = timeMs;
        if (mBrowser)
        {
            // the browser has the pointer while it is open: a folder, a preset, or — anywhere else — shut
            if (kind != 0) return;
            const Point p{x, y};
            if (!browserRect().contains(p))
            {
                mBrowser = false;
                if (presetKey(0).contains(p)) return; // the name itself: just shut (not shut-and-open)
            }
            else
            {
                for (int k = 0; k < categoryCount(); ++k)
                    if (categoryRect(k).contains(p)) { mCat = k; mListScroll = 0.0; return; }
                const auto rows = inCategory(mCat);
                for (int r = 0; r < (int)rows.size(); ++r)
                    if (presetRowRect(r).contains(p) && presetRowRect(r).y >= browserRect().y)
                    {
                        loadPreset(rows[(size_t)r]);
                        mBrowser = false;
                        return;
                    }
                return;
            }
        }
        const bool inDeck = y >= editorH();
        if (kind == 0)
        {
            mInEditor = !inDeck;
            if (inDeck && button == 0)
            {
                const Point p{x, y};
                mWheel = wheelRect(0).contains(p) ? 0 : wheelRect(1).contains(p) ? 1 : -1;
                if (mWheel < 0)
                {
                    mPointerNote = keyAt(x, y);
                    if (mPointerNote >= 0)
                    {
                        // struck harder toward the key's front, as a hand's weight falls
                        const Rect r = keyRect(mPointerNote);
                        hold(mPointerNote, (int)std::lround(60.0 + 67.0 * std::clamp((y - r.y) / std::max(1.0, r.h), 0.0, 1.0)));
                    }
                }
            }
        }
        if (mWheel >= 0 && kind != 2)
        {
            // a wheel is the hand's while held: the top is all the way up
            const Rect r = wheelRect(mWheel);
            const double up = std::clamp((r.bottom() - y) / std::max(1.0, r.h), 0.0, 1.0);
            if (mWheel == 0) { mBend.set(2.0 * up - 1.0); mEngine.bend(mBend.value()); }
            else { mMod = up; mEngine.mod(mMod); }
        }
        else if (kind == 1 && mPointerNote >= 0)
        {
            // a slide along the keybed: each key as the pointer reaches it
            const int n = keyAt(x, y);
            if (n != mPointerNote && n >= 0)
            {
                release(mPointerNote);
                mPointerNote = n;
                hold(n, 100);
            }
        }
        else if (kind == 2)
        {
            if (mPointerNote >= 0) release(mPointerNote);
            mPointerNote = -1;
            if (mWheel == 0)
            {
                // the pitch wheel springs home (the mod wheel stays where it was left)
                mBend.animateTo(0.0, 140.0, Easing::EaseOutCubic, timeMs);
                mEngine.bend(0.0);
            }
            mWheel = -1;
        }
        // the face has the pointer from a press in it until the release, wherever the pointer goes (a knob's drag
        // may run over the deck); a move with no button down goes to whichever it is over, for the hover
        if (mInEditor || (kind == 1 && !inDeck && mPointerNote < 0 && mWheel < 0)) mEditor->pointer(kind, x, y, button, timeMs, shift, ctrl);
        if (kind == 2) mInEditor = false;
    }

    void PulsarApp::wheel(double x, double y, double notches, double timeMs)
    {
        if (mBrowser)
        {
            // the list of a long folder scrolls
            const double all = categorySize(mCat) * 26.0, room = browserRect().h - 13.0;
            mListScroll = std::clamp(mListScroll + notches * 52.0, 0.0, std::max(0.0, all - room));
            return;
        }
        if (y < editorH()) mEditor->wheel(x, y, notches, timeMs);
    }

    bool PulsarApp::key(int ch, bool down)
    {
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        if (ch < 0 || ch > 127) return false;
        if (down && (ch == 'z' || ch == 'x')) { mOctave = std::clamp(mOctave + (ch == 'z' ? -1 : 1), 1, 7); return true; }
        if (down && (ch == ',' || ch == '.')) { stepPreset(ch == ',' ? -1 : 1); return true; }
        if (down && (ch == '-' || ch == '=')) { mEngine.setTempo(mEngine.tempo() + (ch == '-' ? -1.0 : 1.0)); return true; }
        const int semi = semitoneOf(ch);
        if (semi < 0) return ch == 'z' || ch == 'x' || ch == ',' || ch == '.' || ch == '-' || ch == '=';
        if (down)
        {
            if (mKeyNote[(size_t)ch] >= 0) return true; // the keyboard's own repeat: still the one press
            mKeyNote[(size_t)ch] = 12 * (mOctave + 1) + semi;
            hold(mKeyNote[(size_t)ch], 100);
        }
        else if (mKeyNote[(size_t)ch] >= 0)
        {
            release(mKeyNote[(size_t)ch]); // the note it STARTED, whatever the octave is now
            mKeyNote[(size_t)ch] = -1;
        }
        return true;
    }

    void PulsarApp::render(IRenderTarget &t, double nowMs)
    {
        mNowMs = nowMs;
        mMeter.animateTo(mEngine.level(), 60.0, Easing::EaseOutCubic, nowMs);
        mMeter.update(nowMs);
        mBend.update(nowMs);
        mEditor->render(t, nowMs);
        deck(t, nowMs);
        browser(t, nowMs);
    }

    void PulsarApp::deck(IRenderTarget &t, double nowMs)
    {
        const double y0 = editorH(), W = mW, H = kDeckH;
        // the same dark room as the face over it (Solaris R-UI-21), a rail of light down each side
        t.setFill(neon::bgOuter());
        box(t, Rect{0.0, y0, W, H});
        t.fillPath();
        t.setLinearFill(0.0, y0, 0.0, y0 + H, neon::a(neon::bgInner(), 0.55), neon::a(neon::bgInner(), 0.0));
        box(t, Rect{0.0, y0, W, H});
        t.fillPath();
        line(t, kCheek, y0 + 0.5, W - kCheek, y0 + 0.5, neon::glass(0.1), 1.0);
        for (int side = 0; side < 2; ++side)
        {
            const double x = side == 0 ? kCheek * 0.5 : W - kCheek * 0.5;
            box(t, Rect{x - 4.0, y0, 8.0, H});
            t.setFill(neon::a(neon::cyan(), 0.16));
            t.fillPath();
            box(t, Rect{x - 0.75, y0, 1.5, H});
            t.setFill(neon::cyan());
            t.fillPath();
        }

        // ── the wheels: pitch (it springs home) and modulation, in a pane of glass — as on the demo ──
        const double ox = mEditor->panel().face()->originX();
        const Rect pane{ox + kCheek + kPad, y0 + 9.75, 150.0, H - 9.75 - kPad};
        rr(t, pane, 12.0);
        t.setFill(neon::glass(0.045));
        t.fillPath();
        rr(t, pane, 12.0);
        t.setStroke(neon::glass(0.13), 1.0);
        t.strokePath();
        for (int wv = 0; wv < 2; ++wv)
        {
            const Rect r = wheelRect(wv);
            const double v = wv == 0 ? 0.5 + 0.5 * mBend.value() : mMod; // 0 … 1 up the track
            t.setLinearFill(0.0, r.y, 0.0, r.bottom(), neon::a(neon::cyan(), 0.2), neon::a(neon::magenta(), 0.2));
            rr(t, r, 5.0);
            t.fillPath();
            rr(t, r, 5.0);
            t.setStroke(neon::glass(mWheel == wv ? 0.4 : 0.16), 1.0);
            t.strokePath();
            // where it is: a bar of light across the track
            const double gy = r.bottom() - 5.0 - v * (r.h - 10.0);
            rr(t, Rect{r.x + 3.0, gy - 5.0, r.w - 6.0, 10.0}, 4.0);
            t.setFill(neon::a(wv == 0 ? neon::cyan() : neon::magenta(), 0.25));
            t.fillPath();
            rr(t, Rect{r.x + 5.0, gy - 1.5, r.w - 10.0, 3.0}, 1.5);
            t.setFill(wv == 0 ? neon::cyan() : neon::magenta());
            t.fillPath();
        }

        // ── the keybed: seen from above and a little in front — a key's top, and its front face under it; a key
        //    held has travelled down, so less of its front shows, and it fills with the panel's light ──
        const double kx = keysX(), ww = whiteW();
        const Rect bed{kx - 3.25, y0 + 6.5, kWhites * ww + 6.5, H - 6.5 - kPad + 3.25};
        rr(t, bed, 8.0);
        t.setFill(neon::display());
        t.fillPath();
        t.setLinearFill(kx, 0.0, kx + kWhites * ww, 0.0, neon::magenta(), neon::cyan()); // the strip of light along the key slip
        box(t, Rect{kx, y0 + 6.5, kWhites * ww, 3.0});
        t.fillPath();
        for (int n = kFirstNote; n < kFirstNote + kKeys; ++n)
        {
            const size_t i = (size_t)(n - kFirstNote);
            const bool down = held(n);
            if (down != mPressLast[i])
            {
                if (down) mPress[i].set(1.0);                                         // struck: there this frame (R2)
                else mPress[i].animateTo(0.0, 110.0, Easing::EaseOutCubic, nowMs);     // let go: it comes back up
                mPressLast[i] = down;
            }
            mPress[i].update(nowMs);
        }
        for (int n = kFirstNote; n < kFirstNote + kKeys; ++n)
        {
            if (isBlack(n)) continue;
            const Rect r = keyRect(n);
            const double p = pressAmount(n), front = 9.0 - 6.0 * p;
            const Rect top{r.x + 0.75, r.y, r.w - 1.5, r.h - front};
            t.setLinearFill(0.0, top.y, 0.0, top.bottom(), lerpColor(neon::ivoryTop(), neon::cyan(), 0.75 * p), lerpColor(neon::ivoryBottom(), neon::magenta(), 0.85 * p));
            rr(t, Rect{top.x, top.y - 3.0, top.w, top.h + 3.0}, 2.5);
            t.fillPath();
            // its front face, turned from the light
            t.setFill(lerpColor(neon::ivoryBottom(), neon::bgOuter(), 0.45));
            rr(t, Rect{top.x, top.bottom() - 1.0, top.w, front + 1.0}, 2.0);
            t.fillPath();
            line(t, top.x + 1.0, top.bottom() - 0.5, top.right() - 1.0, top.bottom() - 0.5, neon::glass(0.6 - 0.3 * p), 1.0);
            if (((n % 12) + 12) % 12 == 0) // every C says which
            {
                const std::string c = "C" + std::to_string(n / 12 - 1);
                t.setFill(neon::a(neon::bgInner(), 0.6));
                t.drawText(c, r.x + (r.w - t.measureText(c, 8.0, font::sans())) * 0.5, top.bottom() - 6.0, 8.0, font::sans());
            }
        }
        for (int n = kFirstNote; n < kFirstNote + kKeys; ++n)
        {
            if (!isBlack(n)) continue;
            const Rect r = keyRect(n);
            const double p = pressAmount(n), front = 8.0 - 5.0 * p;
            // it stands over the white keys: its shadow falls on them, shorter when it is down
            rr(t, Rect{r.x + 1.5, r.y, r.w + 2.0 - 1.5 * p, r.h + 3.5 - 2.5 * p}, 2.5);
            t.setFill(neon::a(neon::bgOuter(), 0.4));
            t.fillPath();
            t.setFill(neon::bgOuter());
            rr(t, Rect{r.x, r.y - 3.0, r.w, r.h + 3.0}, 2.5);
            t.fillPath();
            const Rect top{r.x + 1.5, r.y, r.w - 3.0, r.h - front};
            t.setLinearFill(0.0, top.y, 0.0, top.bottom(), lerpColor(neon::capLight(), neon::cyan(), 0.7 * p), lerpColor(neon::blackKey(), neon::magenta(), 0.75 * p));
            rr(t, Rect{top.x, top.y - 3.0, top.w, top.h + 3.0}, 2.0);
            t.fillPath();
            line(t, top.x + 1.0, top.bottom() - 0.5, top.right() - 1.0, top.bottom() - 0.5, neon::glass(0.22 - 0.1 * p), 1.0);
        }
        // the slip's shade over the keys' far end
        t.setLinearFill(0.0, y0 + 9.5, 0.0, y0 + 20.0, neon::a(neon::bgOuter(), 0.55), neon::a(neon::bgOuter(), 0.0));
        box(t, Rect{kx, y0 + 9.5, kWhites * ww, 10.5});
        t.fillPath();
    }

    void PulsarApp::browser(IRenderTarget &t, double nowMs)
    {
        if (mBrowser != mBrowserLast)
        {
            mBrowserFade.animateTo(mBrowser ? 1.0 : 0.0, 140.0, Easing::EaseOutCubic, nowMs); // it arrives and leaves through its opacity
            mBrowserLast = mBrowser;
        }
        mBrowserFade.update(nowMs);
        const double a = mBrowserFade.value();
        if (a <= 0.001) return;
        const Rect b = browserRect();
        t.pushLayer(a);
        // a pane of dark glass under the preset's name: folders on the left, the folder's presets on the right
        rr(t, Rect{b.x - 4.0, b.y - 2.0, b.w + 8.0, b.h + 10.0}, 16.0);
        t.setFill(neon::a(neon::bgOuter(), 0.55));
        t.fillPath();
        rr(t, b, 12.0);
        t.setFill(neon::a(neon::display(), 0.985));
        t.fillPath();
        rr(t, b, 12.0);
        t.setStroke(neon::a(neon::magenta(), 0.45), 1.0);
        t.strokePath();
        line(t, b.x + 178.75, b.y + 9.75, b.x + 178.75, b.bottom() - 9.75, neon::glass(0.1), 1.0);
        for (int k = 0; k < categoryCount(); ++k)
        {
            const Rect r = categoryRect(k);
            if (r.bottom() > b.bottom()) break;
            const bool on = k == mCat;
            if (on)
            {
                rr(t, r, 7.0);
                t.setFill(neon::a(neon::magenta(), 0.24));
                t.fillPath();
                rr(t, r, 7.0);
                t.setStroke(neon::magenta(), 1.0);
                t.strokePath();
            }
            // a folder: its tab and its body
            const Color fc = on ? neon::magenta() : neon::a(neon::muted(), 0.9);
            const double fx = r.x + 8.0, fy = r.y + 7.0;
            t.setFill(fc);
            t.beginPath(); t.moveTo(fx, fy); t.lineTo(fx + 5.0, fy); t.lineTo(fx + 6.5, fy + 2.0); t.lineTo(fx + 13.0, fy + 2.0); t.lineTo(fx + 13.0, fy + 10.0); t.lineTo(fx, fy + 10.0); t.closePath();
            t.fillPath();
            const std::string count = std::to_string(categorySize(k));
            const double cw = t.measureText(count, 9.0, font::mono());
            t.setFill(on ? palette::foreground() : neon::a(neon::text(), 0.85));
            t.drawText(textfit::ellipsize(t, mCats[(size_t)k], r.w - 40.0 - cw, 11.0, font::sansSemiBold()), r.x + 27.0, textfit::baseline(r.y + r.h * 0.5, 11.0), 11.0, font::sansSemiBold());
            t.setFill(neon::a(neon::muted(), 0.9));
            t.drawText(count, r.right() - 8.0 - cw, textfit::baseline(r.y + r.h * 0.5, 9.0), 9.0, font::mono());
        }
        t.save();
        t.clipRect(b.x + 180.0, b.y + 5.0, b.w - 184.0, b.h - 10.0);
        const auto rows = inCategory(mCat);
        for (int r = 0; r < (int)rows.size(); ++r)
        {
            const Rect row = presetRowRect(r);
            if (row.bottom() < b.y || row.y > b.bottom()) continue;
            const bool playing = rows[(size_t)r] == mPreset;
            if (playing)
            {
                rr(t, row, 7.0);
                t.setFill(neon::a(neon::cyan(), 0.14));
                t.fillPath();
            }
            t.setFill(playing ? neon::cyan() : neon::a(neon::text(), 0.9));
            t.drawText(textfit::ellipsize(t, mPresets[(size_t)rows[(size_t)r]].name, row.w - 16.0, 11.0, font::sans()), row.x + 8.0, textfit::baseline(row.y + row.h * 0.5, 11.0), 11.0, font::sans());
        }
        t.restore();
        t.popLayer();
    }
}
}
