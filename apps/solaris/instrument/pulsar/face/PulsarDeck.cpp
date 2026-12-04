#include "PulsarDeck.h"
#include "../../../app/widgets/AnalogFace.h"
#include "../../../../interstellar/app/widgets/TextFit.h"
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
        const int kWhiteSemis[7] = {0, 2, 4, 5, 7, 9, 11};
        bool isBlack(int note) { const int s = ((note % 12) + 12) % 12; return s == 1 || s == 3 || s == 6 || s == 8 || s == 10; }
        int whiteIndex(int note)
        {
            const int rel = note - PulsarDeck::kFirstNote, oct = rel / 12, s = rel % 12;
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

    std::string PulsarPreset::categoryOf(const std::string &text)
    {
        const auto at = text.find("\ncategory");
        if (at == std::string::npos) return "User";
        const auto eq = text.find('=', at), end = text.find('\n', at + 1);
        if (eq == std::string::npos || (end != std::string::npos && eq > end)) return "User";
        std::string v = text.substr(eq + 1, end == std::string::npos ? std::string::npos : end - eq - 1);
        const auto a = v.find_first_not_of(" \t\r"), b = v.find_last_not_of(" \t\r");
        return a == std::string::npos ? "User" : v.substr(a, b - a + 1);
    }

    PulsarDeck::PulsarDeck(PulsarHost &host) : mHost(host)
    {
        mKeyNote.fill(-1);
        mPresetName = host.startName();
        reloadPresets();
    }

    void PulsarDeck::reloadPresets()
    {
        const std::string playing = mPreset >= 0 && mPreset < (int)mPresets.size() ? mPresets[(size_t)mPreset].name : std::string();
        mPresets = mHost.presets();
        mCats.clear();
        for (auto &p : mPresets)
        {
            if (p.category.empty()) p.category = p.init ? "Init" : p.text.empty() ? "User" : PulsarPreset::categoryOf(p.text);
            if (std::find(mCats.begin(), mCats.end(), p.category) == mCats.end()) mCats.push_back(p.category);
        }
        // the default's folder first, then by name
        std::sort(mCats.begin(), mCats.end(), [](const std::string &a, const std::string &b) { return a == "Init" ? b != "Init" : b == "Init" ? false : a < b; });
        mPreset = -1;
        for (int i = 0; i < (int)mPresets.size(); ++i)
            if (!playing.empty() && mPresets[(size_t)i].name == playing) mPreset = i;
        if (mCat >= categoryCount()) mCat = 0;
    }

    void PulsarDeck::attach(AnalogFace *face)
    {
        mFace = face;
        if (!face) return;
        // the face's nameplate carries what an instrument needs (Solaris R-UI-23): the preset between two steps, Save and
        // Save As beside it (P-UI-8), the tempo and the keys' octave after them, the level at the right
        face->presetName = [this] { return mNaming ? mDraft + "_" : mError.empty() ? mPresetName : mError; };
        face->presetEditing = [this] { return mNaming; };
        face->onPresetStep = [this](int dir) { stepPreset(dir); };
        face->onPresetOpen = [this] { openBrowser(!mBrowser); };
        face->onPresetSave = [this] { save(); };
        face->onPresetSaveAs = [this] { saveAs(); };
        face->statusText = [this] {
            return std::to_string((int)std::lround(mHost.tempo())) + " " + tr("BPM") + "  \xC2\xB7  C" + std::to_string(mOctave);
        };
        face->level = [this] { return mMeter.value(); };
    }

    void PulsarDeck::setGeometry(double W, double top, double faceX, double faceY)
    {
        mW = W;
        mTop = top;
        mFaceX = faceX;
        mFaceY = faceY;
    }

    double PulsarDeck::faceLeft() const { return mFaceX + (mFace ? mFace->originX() : 0.0); }
    double PulsarDeck::faceRight() const { return faceLeft() + (mFace && mFace->designWidth > 0.0 ? mFace->designWidth : mW); }
    double PulsarDeck::keysX() const { return faceLeft() + kCheek + kPad + kPanelW; }
    double PulsarDeck::whiteW() const { return std::max(4.0, (faceRight() - kCheek - kPad - keysX()) / kWhites); }

    Rect PulsarDeck::wheelRect(int which) const
    {
        return Rect{faceLeft() + kCheek + kPad + 14.0 + which * 66.0, mTop + 16.25, 56.0, kDeckH - 16.25 - kPad - 6.5};
    }

    Rect PulsarDeck::keyRect(int note) const
    {
        if (note < kFirstNote || note >= kFirstNote + kKeys) return Rect{};
        const double top = mTop + 9.75, h = kDeckH - 9.75 - kPad, ww = whiteW();
        if (!isBlack(note)) return Rect{keysX() + whiteIndex(note) * ww, top, ww, h};
        const double bw = ww * 0.62;
        return Rect{keysX() + (whiteIndex(note) + 1) * ww - bw * 0.5, top, bw, h * 0.62};
    }

    int PulsarDeck::keyAt(double x, double y) const
    {
        for (int pass = 0; pass < 2; ++pass) // the black keys lie over the white ones
            for (int n = kFirstNote; n < kFirstNote + kKeys; ++n)
                if (isBlack(n) == (pass == 0) && keyRect(n).contains(Point{x, y})) return n;
        return -1;
    }

    Rect PulsarDeck::presetKey(int dir) const
    {
        if (!mFace) return Rect{};
        Rect r = mFace->presetRect(dir);
        r.x += mFaceX;
        r.y += mFaceY;
        return r;
    }

    Rect PulsarDeck::saveRect(int which) const
    {
        if (!mFace) return Rect{};
        Rect r = mFace->presetSaveRect(which);
        r.x += mFaceX;
        r.y += mFaceY;
        return r;
    }

    bool PulsarDeck::contains(double x, double y) const
    {
        return (y >= mTop && y < mTop + kDeckH) || (mBrowser && browserRect().contains(Point{x, y}));
    }

    double PulsarDeck::pressAmount(int note) const
    {
        return note >= kFirstNote && note < kFirstNote + kKeys ? mPress[(size_t)(note - kFirstNote)].value() : 0.0;
    }

    void PulsarDeck::hold(int note, int velocity)
    {
        if (note < 0 || note > 127) return;
        if (mHeld[(size_t)note]++ == 0) mHost.note(note, velocity);
    }

    void PulsarDeck::release(int note)
    {
        if (note < 0 || note > 127 || mHeld[(size_t)note] == 0) return;
        if (--mHeld[(size_t)note] == 0) mHost.note(note, 0);
    }

    bool PulsarDeck::stepPreset(int dir)
    {
        if (mPresets.empty()) return false;
        const int n = (int)mPresets.size();
        const int next = mPreset < 0 ? (dir > 0 ? 0 : n - 1) : ((mPreset + dir) % n + n) % n;
        return loadPreset(next);
    }

    bool PulsarDeck::loadPreset(int next)
    {
        if (next < 0 || next >= (int)mPresets.size()) return false;
        std::string name, err;
        if (!mHost.loadPreset(mPresets[(size_t)next], name, err))
        {
            mError = mPresets[(size_t)next].name + ": " + err; // shown where the name is; the sound is as it was
            return false;
        }
        mError.clear();
        mPreset = next;
        mPresetName = name.empty() ? mPresets[(size_t)next].name : name;
        return true;
    }

    // ── P-UI-8: Init, Save, Save As ──
    bool PulsarDeck::save()
    {
        mNaming = false;
        const PulsarPreset *cur = mPreset >= 0 && mPreset < (int)mPresets.size() ? &mPresets[(size_t)mPreset] : nullptr;
        if (!cur || cur->init || cur->factory) { saveAs(); return false; } // the default and the shipped: a copy, named
        std::string err;
        if (!mHost.savePreset(cur->name, true, err)) { mError = err; return false; }
        mError.clear();
        reloadPresets();
        return true;
    }

    void PulsarDeck::saveAs()
    {
        const std::string suggest = mPreset >= 0 && mPreset < (int)mPresets.size() && !mPresets[(size_t)mPreset].init ? mPresets[(size_t)mPreset].name : std::string();
        if (mHost.askName(suggest, [this](const std::string &n) { if (!n.empty()) commitName(n); })) return;
        mNaming = true;          // typed into the nameplate: Enter saves, Escape lets go
        mDraft = suggest;
        mError.clear();
    }

    bool PulsarDeck::commitName(const std::string &raw)
    {
        mNaming = false;
        std::string name = raw;
        const auto a = name.find_first_not_of(' '), b = name.find_last_not_of(' ');
        name = a == std::string::npos ? std::string() : name.substr(a, b - a + 1);
        if (name.empty()) return false;
        if (name == "Init") { mError = "\"Init\" is the default \xE2\x80\x94 save under another name"; return false; }
        bool mine = false;
        for (const auto &p : mPresets) mine |= p.name == name && !p.factory && !p.init;
        std::string err;
        if (!mHost.savePreset(name, mine, err)) { mError = err; return false; } // a user's own of that name: written over
        mError.clear();
        reloadPresets();
        for (int i = 0; i < (int)mPresets.size(); ++i)
            if (mPresets[(size_t)i].name == name && !mPresets[(size_t)i].factory) mPreset = i;
        mPresetName = name;
        return true;
    }

    // ── the browser (P-UI-6) ──
    std::vector<int> PulsarDeck::inCategory(int k) const
    {
        std::vector<int> out;
        if (k < 0 || k >= categoryCount()) return out;
        for (int i = 0; i < (int)mPresets.size(); ++i)
            if (mPresets[(size_t)i].category == mCats[(size_t)k]) out.push_back(i);
        return out;
    }
    int PulsarDeck::categorySize(int k) const { return (int)inCategory(k).size(); }

    void PulsarDeck::openBrowser(bool open)
    {
        mBrowser = open && !mPresets.empty();
        if (!mBrowser) return;
        mListScroll = 0.0; // it opens on the folder of the preset that is playing
        if (mPreset >= 0)
            for (int k = 0; k < categoryCount(); ++k)
                if (mCats[(size_t)k] == mPresets[(size_t)mPreset].category) mCat = k;
    }

    Rect PulsarDeck::browserRect() const
    {
        const Rect bar = presetKey(0);
        return Rect{bar.x, bar.bottom() + 6.5, 468.0, 13.0 + 12 * 26.0};
    }
    Rect PulsarDeck::categoryRect(int k) const
    {
        const Rect b = browserRect();
        return Rect{b.x + 6.5, b.y + 6.5 + k * 26.0, 169.0, 24.0};
    }
    Rect PulsarDeck::presetRowRect(int row) const
    {
        const Rect b = browserRect();
        return Rect{b.x + 182.0, b.y + 6.5 + row * 26.0 - mListScroll, b.w - 188.5, 24.0};
    }
    std::string PulsarDeck::presetRowName(int row) const
    {
        const auto rows = inCategory(mCat);
        return row >= 0 && row < (int)rows.size() ? mPresets[(size_t)rows[(size_t)row]].name : std::string();
    }

    bool PulsarDeck::pointer(int kind, double x, double y, int button, double timeMs)
    {
        mNowMs = timeMs;
        const Point p{x, y};
        if (mNaming && kind == 0 && !presetKey(0).contains(p)) mNaming = false; // a press elsewhere lets the name go
        if (mBrowser)
        {
            // the browser has the pointer while it is open: a folder, a preset, or — anywhere else — shut
            if (kind != 0) return true;
            if (!browserRect().contains(p))
            {
                mBrowser = false;
                return presetKey(0).contains(p); // the name itself: just shut (not shut-and-open); elsewhere the press goes on
            }
            for (int k = 0; k < categoryCount(); ++k)
                if (categoryRect(k).contains(p)) { mCat = k; mListScroll = 0.0; return true; }
            const auto rows = inCategory(mCat);
            for (int r = 0; r < (int)rows.size(); ++r)
                if (presetRowRect(r).contains(p) && presetRowRect(r).y >= browserRect().y)
                {
                    loadPreset(rows[(size_t)r]);
                    mBrowser = false;
                    return true;
                }
            return true;
        }
        const bool inDeck = y >= mTop && y < mTop + kDeckH;
        if (kind == 0)
        {
            if (!inDeck || button != 0) return false;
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
        if (mWheel >= 0 && kind != 2)
        {
            // a wheel is the hand's while held: the top is all the way up
            const Rect r = wheelRect(mWheel);
            const double up = std::clamp((r.bottom() - y) / std::max(1.0, r.h), 0.0, 1.0);
            if (mWheel == 0) { mBend.set(2.0 * up - 1.0); mHost.bend(mBend.value()); }
            else { mMod = up; mHost.mod(mMod); }
            return true;
        }
        if (kind == 1 && mPointerNote >= 0)
        {
            // a slide along the keybed: each key as the pointer reaches it
            const int n = keyAt(x, y);
            if (n != mPointerNote && n >= 0)
            {
                release(mPointerNote);
                mPointerNote = n;
                hold(n, 100);
            }
            return true;
        }
        if (kind == 2 && (mPointerNote >= 0 || mWheel >= 0))
        {
            if (mPointerNote >= 0) release(mPointerNote);
            mPointerNote = -1;
            if (mWheel == 0)
            {
                mBend.animateTo(0.0, 140.0, Easing::EaseOutCubic, timeMs); // the pitch wheel springs home
                mHost.bend(0.0);
            }
            mWheel = -1;
            return true;
        }
        return kind == 0 && inDeck;
    }

    bool PulsarDeck::wheel(double x, double y, double notches)
    {
        (void)x;
        if (!mBrowser) return y >= mTop && y < mTop + kDeckH;
        const double all = categorySize(mCat) * 26.0, room = browserRect().h - 13.0; // a long folder's list scrolls
        mListScroll = std::clamp(mListScroll + notches * 52.0, 0.0, std::max(0.0, all - room));
        return true;
    }

    bool PulsarDeck::key(int ch, bool down)
    {
        if (mNaming)
        {
            if (!down) return true;
            if (ch == 27) mNaming = false;
            else if (ch == 13 || ch == 10) commitName(mDraft);
            else if (ch == 8) { if (!mDraft.empty()) mDraft.pop_back(); }
            else if (ch >= 32 && ch < 127 && ch != '/' && ch != '\\' && mDraft.size() < 40) mDraft.push_back((char)ch);
            return true;
        }
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        if (ch < 0 || ch > 127) return false;
        if (down && (ch == 'z' || ch == 'x')) { mOctave = std::clamp(mOctave + (ch == 'z' ? -1 : 1), 1, 7); return true; }
        if (down && (ch == ',' || ch == '.')) { stepPreset(ch == ',' ? -1 : 1); return true; }
        if (down && (ch == '-' || ch == '=')) { mHost.setTempo(mHost.tempo() + (ch == '-' ? -1.0 : 1.0)); return true; }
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

    void PulsarDeck::render(IRenderTarget &t, double nowMs)
    {
        mNowMs = nowMs;
        mMeter.animateTo(mHost.level(), 60.0, Easing::EaseOutCubic, nowMs);
        mMeter.update(nowMs);
        mBend.update(nowMs);
        deck(t, nowMs);
        browser(t, nowMs);
    }

    void PulsarDeck::deck(IRenderTarget &t, double nowMs)
    {
        const double y0 = mTop, W = mW, H = kDeckH;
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

        // ── the wheels: pitch (it springs home) and modulation, in a pane of glass ──
        const Rect pane{faceLeft() + kCheek + kPad, y0 + 9.75, 150.0, H - 9.75 - kPad};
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
            const double gy = r.bottom() - 5.0 - v * (r.h - 10.0); // where it is: a bar of light across the track
            rr(t, Rect{r.x + 3.0, gy - 5.0, r.w - 6.0, 10.0}, 4.0);
            t.setFill(neon::a(wv == 0 ? neon::cyan() : neon::magenta(), 0.25));
            t.fillPath();
            rr(t, Rect{r.x + 5.0, gy - 1.5, r.w - 10.0, 3.0}, 1.5);
            t.setFill(wv == 0 ? neon::cyan() : neon::magenta());
            t.fillPath();
        }

        // ── the keybed: a key's top, and its front face under it; a key held has travelled down and fills with light ──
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
                if (down) mPress[i].set(1.0);                                         // struck: there this frame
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
            rr(t, Rect{r.x + 1.5, r.y, r.w + 2.0 - 1.5 * p, r.h + 3.5 - 2.5 * p}, 2.5); // its shadow on the white keys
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
        t.setLinearFill(0.0, y0 + 9.5, 0.0, y0 + 20.0, neon::a(neon::bgOuter(), 0.55), neon::a(neon::bgOuter(), 0.0)); // the slip's shade
        box(t, Rect{kx, y0 + 9.5, kWhites * ww, 10.5});
        t.fillPath();
    }

    void PulsarDeck::browser(IRenderTarget &t, double nowMs)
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
        rr(t, Rect{b.x - 4.0, b.y - 2.0, b.w + 8.0, b.h + 10.0}, 16.0); // a pane of dark glass under the preset's name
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
            const Color fc = on ? neon::magenta() : neon::a(neon::muted(), 0.9); // a folder: its tab and its body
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
