#include "PulsarApp.h"
#include "Theme.h"
#include "../interstellar/app/widgets/TextFit.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace pulsar
{
    using namespace artboard;
    using namespace arstro::solaris_ui; // the suite's tokens: palette, font, and the Hardware face's materials (`machine`)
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
        const char *kNoteNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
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
        mAccess = std::make_unique<Access>(*this);
        mEditor = std::make_unique<InstrumentEditor>(engine.type(), *mAccess);
        double w = 0, h = 0;
        preferredSize(w, h);
        setSize(w, h);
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

    double PulsarApp::keysX() const { return kCheek + kPanelW; }
    double PulsarApp::whiteW() const { return std::max(4.0, (mW - kCheek - kPad - keysX()) / kWhites); }

    Rect PulsarApp::keyRect(int note) const
    {
        if (note < kFirstNote || note >= kFirstNote + kKeys) return Rect{};
        const double top = editorH() + 16.25, h = kDeckH - 16.25 - kPad, ww = whiteW();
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

    // the deck's six keys, two a row: previous / next beside each readout
    Rect PulsarApp::presetKey(int dir) const { return Rect{kCheek + kPad + (dir < 0 ? 0.0 : 29.25), editorH() + 78.0, 26.0, 22.75}; }
    Rect PulsarApp::tempoKey(int dir) const { return Rect{kCheek + kPad + 71.5 + (dir < 0 ? 0.0 : 29.25), editorH() + 78.0, 26.0, 22.75}; }
    Rect PulsarApp::octaveKey(int dir) const { return Rect{kCheek + kPad + 143.0 + (dir < 0 ? 0.0 : 29.25), editorH() + 78.0, 26.0, 22.75}; }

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
        std::string name, err;
        if (!mEngine.loadPreset(mPresets[(size_t)next].text, name, err))
        {
            mError = mPresets[(size_t)next].name + ": " + err; // shown on the display; the sound is as it was
            return false;
        }
        mError.clear();
        mPreset = next;
        mPresetName = name.empty() ? mPresets[(size_t)next].name : name;
        return true;
    }

    void PulsarApp::pointer(int kind, double x, double y, int button, double timeMs, bool shift, bool ctrl)
    {
        mNowMs = timeMs;
        const bool inDeck = y >= editorH();
        if (kind == 0)
        {
            mInEditor = !inDeck;
            if (inDeck && button == 0)
            {
                const Point p{x, y};
                mDeckPress = presetKey(-1).contains(p) ? 1 : presetKey(1).contains(p) ? 2 : tempoKey(-1).contains(p) ? 3
                           : tempoKey(1).contains(p) ? 4 : octaveKey(-1).contains(p) ? 5 : octaveKey(1).contains(p) ? 6 : 0;
                switch (mDeckPress)
                {
                case 1: stepPreset(-1); break;
                case 2: stepPreset(1); break;
                case 3: mEngine.setTempo(mEngine.tempo() - (shift ? 10.0 : 1.0)); break;
                case 4: mEngine.setTempo(mEngine.tempo() + (shift ? 10.0 : 1.0)); break;
                case 5: mOctave = std::max(1, mOctave - 1); break;
                case 6: mOctave = std::min(7, mOctave + 1); break;
                default:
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
            mDeckPress = 0;
        }
        // the face has the pointer from a press in it until the release, wherever the pointer goes (a knob's drag
        // may run over the deck); a move with no button down goes to whichever it is over, for the hover
        if (mInEditor || (kind == 1 && !inDeck && mPointerNote < 0 && mDeckPress == 0)) mEditor->pointer(kind, x, y, button, timeMs, shift, ctrl);
        if (kind == 2) mInEditor = false;
    }

    void PulsarApp::wheel(double x, double y, double notches, double timeMs)
    {
        if (y < editorH()) mEditor->wheel(x, y, notches, timeMs);
    }

    bool PulsarApp::key(int ch, bool down)
    {
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        if (ch < 0 || ch > 127) return false;
        if (down && (ch == 'z' || ch == 'x')) { mOctave = std::clamp(mOctave + (ch == 'z' ? -1 : 1), 1, 7); return true; }
        if (down && (ch == ',' || ch == '.')) { stepPreset(ch == ',' ? -1 : 1); return true; }
        const int semi = semitoneOf(ch);
        if (semi < 0) return ch == 'z' || ch == 'x' || ch == ',' || ch == '.';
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
        mEditor->render(t, nowMs);
        deck(t, nowMs);
    }

    void PulsarApp::deck(IRenderTarget &t, double nowMs)
    {
        const double y0 = editorH(), W = mW, H = kDeckH;
        // the same plate, the same boards: the deck is the machine's lower half
        t.setLinearFill(0.0, y0, 0.0, y0 + H, machine::chassisTop(), machine::chassisBottom());
        box(t, Rect{0.0, y0, W, H});
        t.fillPath();
        line(t, kCheek, y0 + 0.5, W - kCheek, y0 + 0.5, machine::black(0.55), 1.0);
        line(t, kCheek, y0 + 1.5, W - kCheek, y0 + 1.5, palette::whiteAlpha(0.07), 1.0);
        for (int side = 0; side < 2; ++side)
        {
            const double x0 = side == 0 ? 0.0 : W - kCheek, mid = x0 + kCheek * 0.45;
            t.setLinearFill(x0, 0.0, mid, 0.0, machine::woodDark(), machine::woodLight());
            box(t, Rect{x0, y0, mid - x0, H});
            t.fillPath();
            t.setLinearFill(mid, 0.0, x0 + kCheek, 0.0, machine::woodLight(), machine::woodDark());
            box(t, Rect{mid, y0, x0 + kCheek - mid, H});
            t.fillPath();
            for (int g = 0; g < 5; ++g)
            {
                const double gx = x0 + 2.5 + g * (kCheek - 5.0) / 4.0, sway = (g % 2 ? 1.2 : -1.0);
                Color c = machine::woodGrain();
                c.a = 0.28 + 0.1 * (g % 3);
                t.setStroke(c, g % 2 ? 0.8 : 1.2);
                t.beginPath();
                t.moveTo(gx + 0.5 * sway, y0);
                t.cubicTo(gx + sway, y0 + H * 0.3, gx - sway, y0 + H * 0.65, gx, y0 + H);
                t.strokePath();
            }
        }

        // ── the display: glass set into the plate, the preset's name lit in the accent ──
        const Rect lcd{kCheek + kPad, y0 + 13.0, kPanelW - 2.0 * kPad - 3.25, 52.0};
        rr(t, lcd, 3.0);
        t.setFill(surface::screenBg());
        t.fillPath();
        t.setLinearFill(0.0, lcd.y, 0.0, lcd.y + 9.0, machine::black(0.6), machine::black(0.0));
        box(t, Rect{lcd.x, lcd.y, lcd.w, 9.0});
        t.fillPath();
        line(t, lcd.x + 2.0, lcd.bottom() + 0.5, lcd.right() - 2.0, lcd.bottom() + 0.5, palette::whiteAlpha(0.13), 1.0);
        char head[48];
        if (mPreset >= 0) std::snprintf(head, sizeof head, "PRESET %02d/%02d", mPreset + 1, (int)mPresets.size());
        else std::snprintf(head, sizeof head, "PRESET --/%02d", (int)mPresets.size());
        t.setFill(palette::primaryAlpha(0.6));
        t.drawText(head, lcd.x + 8.0, lcd.y + 17.0, 9.0, font::mono(), 0.9);
        const bool bad = !mError.empty();
        const std::string name = textfit::ellipsize(t, bad ? mError : mPresetName, lcd.w - 16.0, 14.0, font::sansSemiBold());
        t.setFill(bad ? palette::destructive() : palette::primary());
        t.drawText(name, lcd.x + 8.0, lcd.y + 38.0, 14.0, font::sansSemiBold());
        // the level: eight lamps along the display's foot, eased toward what the engine last heard
        mMeter.animateTo(mEngine.level(), 60.0, Easing::EaseOutCubic, nowMs);
        mMeter.update(nowMs);
        const double db = 20.0 * std::log10(std::max(1e-5, mMeter.value()));
        for (int k = 0; k < 8; ++k)
        {
            const double at = -42.0 + 6.0 * k; // −42 … 0 dBFS
            const double on = std::clamp((db - at) / 6.0 + 1.0, 0.0, 1.0);
            const Color lamp = k == 7 ? palette::destructive() : k == 6 ? surface::meterMid() : palette::primary();
            Color c = lerpColor(palette::whiteAlpha(0.07), lamp, on);
            rr(t, Rect{lcd.right() - 8.0 - (8 - k) * 9.0, lcd.y + 9.5, 7.0, 3.0}, 1.0);
            t.setFill(c);
            t.fillPath();
        }

        // ── six keys, and what each pair moves printed over it ──
        char bpm[24], oct[16];
        std::snprintf(bpm, sizeof bpm, "%d BPM", (int)std::lround(mEngine.tempo()));
        std::snprintf(oct, sizeof oct, "OCT C%d", mOctave);
        const struct { Rect minus, plus; const char *label; int id; } pairs[3] = {
            {presetKey(-1), presetKey(1), "PRESET", 1}, {tempoKey(-1), tempoKey(1), bpm, 3}, {octaveKey(-1), octaveKey(1), oct, 5}};
        for (const auto &pr : pairs)
        {
            t.setFill(machine::ink(0.62));
            t.drawText(pr.label, pr.minus.x, pr.minus.bottom() + 13.0, 8.0, font::sansSemiBold(), 0.14 * 8.0);
            for (int d = 0; d < 2; ++d)
            {
                const Rect k = d == 0 ? pr.minus : pr.plus;
                const bool down = mDeckPress == pr.id + d;
                rr(t, Rect{k.x + 0.5, k.y + (down ? 1.0 : 2.5), k.w + 0.5, k.h}, 3.5);
                t.setFill(machine::black(0.5));
                t.fillPath();
                t.setLinearFill(0.0, k.y, 0.0, k.bottom(), down ? machine::keyBottom() : machine::keyTop(), machine::keyBottom());
                rr(t, k, 3.0);
                t.fillPath();
                rr(t, k, 3.0);
                t.setStroke(down ? palette::primaryAlpha(0.7) : machine::black(0.8), 1.0);
                t.strokePath();
                line(t, k.x + 3.0, k.y + 1.0, k.right() - 3.0, k.y + 1.0, palette::whiteAlpha(down ? 0.05 : 0.16), 1.0);
                const double cx = k.x + k.w * 0.5, cy = k.y + k.h * 0.5 + (down ? 0.8 : 0.0);
                const Color ink = down ? palette::primary() : machine::ink(0.8);
                if (pr.id == 1) // previous / next: a triangle
                {
                    const double s = d == 0 ? -1.0 : 1.0;
                    t.setFill(ink);
                    t.beginPath(); t.moveTo(cx + 3.5 * s, cy); t.lineTo(cx - 2.5 * s, cy - 4.0); t.lineTo(cx - 2.5 * s, cy + 4.0); t.closePath();
                    t.fillPath();
                }
                else // less / more: a minus, a plus
                {
                    line(t, cx - 3.5, cy, cx + 3.5, cy, ink, 1.6);
                    if (d == 1) line(t, cx, cy - 3.5, cx, cy + 3.5, ink, 1.6);
                }
            }
        }
        const std::string voices = std::to_string(mEngine.voices()) + (mEngine.voices() == 1 ? " VOICE" : " VOICES");
        t.setFill(machine::ink(0.36));
        t.drawText(voices, kCheek + kPad, y0 + H - kPad - 1.0, 8.0, font::sansSemiBold(), 0.14 * 8.0);

        // ── the keybed: seen from above and a little in front — a key's top, and its front face under it; a key
        //    held has travelled down, so less of its front shows and its top is in its neighbours' shade ──
        const double kx = keysX(), ww = whiteW();
        const Rect bed{kx - 3.25, y0 + 9.75, kWhites * ww + 6.5, H - 9.75 - kPad + 3.25};
        rr(t, bed, 3.0);
        t.setFill(machine::black(0.85));
        t.fillPath();
        line(t, kx, y0 + 14.0, kx + kWhites * ww, y0 + 14.0, palette::primaryAlpha(0.85), 3.0); // the felt along the key slip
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
            t.setLinearFill(0.0, top.y, 0.0, top.bottom(), lerpColor(machine::ivoryTop(), machine::ivoryBottom(), 0.55 * p),
                            lerpColor(machine::ivoryBottom(), palette::primary(), 0.22 * p));
            rr(t, Rect{top.x, top.y - 3.0, top.w, top.h + 3.0}, 2.0);
            t.fillPath();
            // its front face, turned from the light
            t.setLinearFill(0.0, top.bottom(), 0.0, r.bottom(), lerpColor(machine::ivoryBottom(), machine::black(1.0), 0.28), lerpColor(machine::ivoryBottom(), machine::black(1.0), 0.5));
            rr(t, Rect{top.x, top.bottom() - 1.0, top.w, front + 1.0}, 1.5);
            t.fillPath();
            line(t, top.x + 1.0, top.bottom() - 0.5, top.right() - 1.0, top.bottom() - 0.5, palette::whiteAlpha(0.55 - 0.3 * p), 1.0);
            if (((n % 12) + 12) % 12 == 0) // every C says which
            {
                const std::string c = "C" + std::to_string(n / 12 - 1);
                t.setFill(machine::black(0.42));
                t.drawText(c, r.x + (r.w - t.measureText(c, 8.0, font::sans())) * 0.5, top.bottom() - 6.0, 8.0, font::sans());
            }
        }
        for (int n = kFirstNote; n < kFirstNote + kKeys; ++n)
        {
            if (!isBlack(n)) continue;
            const Rect r = keyRect(n);
            const double p = pressAmount(n), front = 8.0 - 5.0 * p;
            // it stands over the white keys: its shadow falls on them, shorter when it is down
            rr(t, Rect{r.x + 1.5, r.y, r.w + 2.0 - 1.5 * p, r.h + 3.5 - 2.5 * p}, 2.0);
            t.setFill(machine::black(0.35));
            t.fillPath();
            t.setLinearFill(0.0, r.y, 0.0, r.bottom(), machine::keyBottom(), machine::black(1.0));
            rr(t, Rect{r.x, r.y - 3.0, r.w, r.h + 3.0}, 2.0);
            t.fillPath();
            const Rect top{r.x + 1.5, r.y, r.w - 3.0, r.h - front};
            t.setLinearFill(0.0, top.y, 0.0, top.bottom(), lerpColor(machine::keyTop(), palette::primary(), 0.35 * p), machine::keyBottom());
            rr(t, Rect{top.x, top.y - 3.0, top.w, top.h + 3.0}, 1.5);
            t.fillPath();
            line(t, top.x + 1.0, top.bottom() - 0.5, top.right() - 1.0, top.bottom() - 0.5, palette::whiteAlpha(0.2 - 0.12 * p), 1.0);
        }
        // the slip's shade over the keys' far end
        t.setLinearFill(0.0, y0 + 15.5, 0.0, y0 + 26.0, machine::black(0.5), machine::black(0.0));
        box(t, Rect{kx, y0 + 15.5, kWhites * ww, 10.5});
        t.fillPath();
        (void)kNoteNames;
    }
}
}
