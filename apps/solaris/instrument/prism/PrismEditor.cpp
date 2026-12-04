#include "PrismEditor.h"
#include "../../../interstellar/app/widgets/TextFit.h"
#include "../../../../core/DigitalSignalProcessing/src/equalizer/Prism.h" // the shapes and their curves: the library's own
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
        constexpr double kBarH = 32.0, kPlotW = 750.0, kPad = 13.0;
        constexpr double kEdge = 14.0;          // the plot's top and bottom margin: the scale's ends sit this far in
        constexpr double kHit = 13.0;           // a dot is taken within this
        constexpr double kFloorDb = -84.0;      // the spectrum's floor: the plot's bottom (0 dB its top)
        constexpr double kCurveRate = 48000.0;  // the curves are drawn as at 48 kHz (they differ only near Nyquist)
        constexpr int kCurvePoints = 251;       // one every 3 px
        enum { kHoverMode = 100, kHoverHears = 110, kHoverShape = 120, kHoverRemove = 130, kHoverOn = 131, kHoverValue = 140 };
        const char *const kValueFields[3] = {"freq", "gain", "q"};

        const char *const kShapeNames[6] = {N_("Bell"), N_("Low shelf"), N_("High shelf"), N_("Low cut"), N_("High cut"), N_("Notch")};
        const char *const kHearsNames[3] = {N_("Stereo"), N_("Mid"), N_("Side")};
        bool hasGain(int shape) { return shape <= 2; } // a bell and the shelves

        Rect inspector() { return Rect{kPlotW, kBarH, PrismEditor::kWidth - kPlotW, PrismEditor::kHeight - kBarH}; }
        Color fade(Color c, double a) { c.a *= a; return c; }
        void text(IRenderTarget &t, const std::string &s, double x, double cy, double px, const char *font, const Color &c, double tracking = 0.0)
        {
            t.setFill(c);
            t.drawText(s, x, textfit::baseline(cy, px), px, font, tracking);
        }
        void textRight(IRenderTarget &t, const std::string &s, double right, double cy, double px, const char *font, const Color &c)
        {
            text(t, s, right - t.measureText(s, px, font), cy, px, font, c);
        }
        void textCentred(IRenderTarget &t, const std::string &s, double cx, double cy, double px, const char *font, const Color &c)
        {
            text(t, s, cx - 0.5 * t.measureText(s, px, font), cy, px, font, c);
        }
        void label(IRenderTarget &t, const std::string &s, double x, double cy, const Color &c) // a section's small capitals
        {
            std::string up = s;
            for (char &ch : up) ch = (char)std::toupper((unsigned char)ch);
            text(t, up, x, cy, 9.0, font::sansSemiBold(), c, 0.13 * 9.0);
        }
        std::string hzText(double hz)
        {
            char s[32];
            if (hz < 1000.0) std::snprintf(s, sizeof s, hz < 100.0 ? "%.1f Hz" : "%.0f Hz", hz);
            else std::snprintf(s, sizeof s, "%.2f kHz", hz / 1000.0);
            return s;
        }
        std::string dbText(double db)
        {
            char s[32];
            std::snprintf(s, sizeof s, "%s%.1f dB", db < -0.05 ? "\xE2\x88\x92" : "+", std::fabs(db));
            return s;
        }
        double magDb(const double c[5], double hz)
        {
            Biquad::Coeffs k;
            k.b0 = c[0]; k.b1 = c[1]; k.b2 = c[2]; k.a1 = c[3]; k.a2 = c[4];
            return Biquad::magnitudeDb(k, hz, kCurveRate);
        }
        void design(double out[5], int shape, double hz, double q, double gain)
        {
            const Biquad::Coeffs k = Biquad::design(Prism::typeOf((Prism::Shape)shape), hz, q, gain, kCurveRate);
            out[0] = k.b0; out[1] = k.b1; out[2] = k.b2; out[3] = k.a1; out[4] = k.a2;
        }
    }

    PrismEditor::PrismEditor(PrismAccess &access) : mAccess(access)
    {
        width.set(kWidth);
        height.set(kHeight);
        mSpec.fill(-120.0);
        mSpecWant.fill(-120.0);
    }

    std::string PrismEditor::name(int band, const char *field) const { return "band" + std::to_string(band + 1) + "." + field; }
    double PrismEditor::value(int band, const char *field) const { return mAccess.value(name(band, field)); }

    Rect PrismEditor::plotRect() const { return Rect{0.0, kBarH, kPlotW, kHeight - kBarH}; }
    Rect PrismEditor::modeRect(int mode) const { return Rect{kPad + 2.0 + mode * 46.0, 7.0, 44.0, 18.0}; }
    Rect PrismEditor::onRect() const { const Rect r = inspector(); return Rect{r.right() - kPad - 16.0, r.y + 6.0, 16.0, 16.0}; }
    Rect PrismEditor::hearsRect(int h) const
    {
        const Rect r = inspector();
        const double w = (r.w - 2.0 * kPad - 4.0) / 3.0;
        return Rect{r.x + kPad + 2.0 + h * w, r.y + 122.0, w - 2.0, 22.0};
    }
    Rect PrismEditor::shapeRect(int s) const
    {
        const Rect r = inspector();
        const double w = (r.w - 2.0 * kPad - 4.0) / 3.0;
        return Rect{r.x + kPad + 2.0 + (s % 3) * w, r.y + 178.0 + (s / 3) * 26.0, w - 2.0, 22.0};
    }
    Rect PrismEditor::valueRect(const std::string &field) const
    {
        const Rect r = inspector();
        const double x0 = r.x + kPad - 4.0, w = r.w - 2.0 * kPad + 8.0;
        if (field == "freq") return Rect{x0, r.y + 33.0, w, 26.0};
        if (field == "gain") return Rect{x0, r.y + 64.0, w, 16.0};
        if (field == "q") return Rect{x0, r.y + 80.0, w, 16.0};
        if (field == "hears") return Rect{r.x + kPad, r.y + 120.0, r.w - 2.0 * kPad, 26.0};
        if (field == "shape") return Rect{r.x + kPad, r.y + 176.0, r.w - 2.0 * kPad, 52.0};
        return Rect{0, 0, 0, 0};
    }
    Rect PrismEditor::addressRect(int row) const
    {
        const Rect r = inspector();
        return Rect{r.x + kPad - 4.0, r.y + 258.0 + row * 16.0, r.w - 2.0 * kPad + 8.0, 16.0};
    }
    std::string PrismEditor::paramAt(const Point &local) const
    {
        if (Rect{kPad, 5.0, 96.0, 22.0}.contains(local)) return "mode";
        if (mSel < 0) return std::string();
        if (onRect().contains(local)) return name(mSel, "on");
        for (const char *f : {"freq", "gain", "q", "hears", "shape"})
            if (valueRect(f).contains(local)) return name(mSel, f);
        for (int i = 0; i < 3; ++i)
            if (addressRect(i).contains(local)) return name(mSel, kValueFields[i]);
        return std::string();
    }

    Rect PrismEditor::removeRect() const { const Rect r = inspector(); return Rect{r.x + kPad, r.bottom() - kPad - 26.0, r.w - 2.0 * kPad, 26.0}; }

    double PrismEditor::xOf(double hz) const { const Rect p = plotRect(); return p.x + std::log(std::max(1.0, hz) / 20.0) / std::log(1000.0) * p.w; }
    double PrismEditor::hzAt(double x) const { const Rect p = plotRect(); return std::clamp(20.0 * std::pow(1000.0, (x - p.x) / p.w), 20.0, 20000.0); }
    double PrismEditor::yOf(double db) const { const Rect p = plotRect(); return p.y + 0.5 * p.h - db / mRange.value() * (0.5 * p.h - kEdge); }
    double PrismEditor::shownHz(int band) const { return std::exp(mBand[(size_t)band].logHz.value()); }
    Point PrismEditor::bandPoint(int band) const
    {
        const Band &b = mBand[(size_t)band];
        // a shape giving way to another: the dot travels between where each would put it
        const double g = (hasGain(b.shape) ? b.gain.value() : 0.0) * b.shapeMix.value() + (hasGain(b.shapeWas) ? b.gain.value() : 0.0) * (1.0 - b.shapeMix.value());
        return Point{xOf(shownHz(band)), yOf(g)};
    }
    int PrismEditor::litBands() const
    {
        int n = 0;
        for (int b = 0; b < kBands; ++b) n += value(b, "on") >= 0.5 ? 1 : 0;
        return n;
    }
    int PrismEditor::bandAt(const Point &p) const
    {
        int best = -1;
        double d = kHit;
        for (int b = 0; b < kBands; ++b)
        {
            if (value(b, "on") < 0.5) continue;
            const Point at = bandPoint(b);
            const double k = std::hypot(at.x - p.x, at.y - p.y);
            if (k < d) { d = k; best = b; }
        }
        return best;
    }
    double PrismEditor::bandDb(int band, double hz) const
    {
        const Band &b = mBand[(size_t)band];
        const double mix = b.shapeMix.value();
        double db = magDb(b.co, hz);
        if (mix < 0.999) db = db * mix + magDb(b.coWas, hz) * (1.0 - mix);
        return db * b.on.value();
    }
    double PrismEditor::curveDb(bool side, double hz) const
    {
        double db = 0.0;
        for (int b = 0; b < kBands; ++b)
        {
            const Band &k = mBand[(size_t)b];
            if (k.on.value() < 1e-4) continue;
            db += bandDb(b, hz) * (side ? 1.0 - k.mid.value() : 1.0 - k.side.value());
        }
        return db;
    }
    Color PrismEditor::bandColour(int band) const
    {
        const Band &b = mBand[(size_t)band];
        return lerpColor(lerpColor(prism::stereo(), prism::mid(), b.mid.value()), prism::side(), b.side.value());
    }

    void PrismEditor::advance(double nowMs)
    {
        Segment::advance(nowMs);
        const double dt = mLastMs < 0.0 ? 0.0 : std::clamp(nowMs - mLastMs, 0.0, 100.0);
        mLastMs = mNowMs = nowMs;
        double peak = 0.0;
        for (int i = 0; i < kBands; ++i)
        {
            Band &b = mBand[(size_t)i];
            double hz = value(i, "freq"), gain = value(i, "gain"), q = value(i, "q");
            // a bound value is drawn as it plays: where its formula puts it now
            mAccess.live(name(i, "freq"), hz);
            mAccess.live(name(i, "gain"), gain);
            mAccess.live(name(i, "q"), q);
            hz = std::clamp(hz, 20.0, 20000.0);
            gain = std::clamp(gain, -kWideDb, kWideDb);
            q = std::clamp(q, 0.1, 18.0);
            const int on = value(i, "on") >= 0.5 ? 1 : 0, hears = (int)std::lround(value(i, "hears")), shape = std::clamp((int)std::lround(value(i, "shape")), 0, 5);
            // every value drawn eases toward what the host holds — except the first placement, a value in the hand, and a
            // band that is not there yet (it appears where it is, it does not fly in from where it last was)
            const bool snap = !mPlaced || b.hand || b.on.value() < 0.01;
            auto follow = [&](AnimatedProperty &p, double want, double &goal) {
                if (!mPlaced || want != goal)
                {
                    if (snap) p.set(want);
                    else p.animateTo(want, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs);
                    goal = want;
                }
                p.update(nowMs);
            };
            double logHz = std::log(std::max(1.0, hz)), logQ = std::log(std::max(0.01, q));
            double goalLogHz = std::log(std::max(1.0, b.goalHz > 0 ? b.goalHz : 1.0)), goalLogQ = std::log(std::max(0.01, b.goalQ > 0 ? b.goalQ : 0.01));
            follow(b.logHz, logHz, goalLogHz);
            follow(b.gain, gain, b.goalGain);
            follow(b.logQ, logQ, goalLogQ);
            b.goalHz = hz;
            b.goalQ = q;
            if (shape != b.shape || !mPlaced)
            {
                b.shapeWas = snap ? shape : b.shape;
                b.shape = shape;
                if (snap) b.shapeMix.set(1.0);
                else { b.shapeMix.set(0.0); b.shapeMix.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs); }
            }
            b.shapeMix.update(nowMs);
            if (hears != b.goalHears)
            {
                const double m = hears == 1 ? 1.0 : 0.0, s = hears == 2 ? 1.0 : 0.0;
                if (snap) { b.mid.set(m); b.side.set(s); }
                else
                {
                    b.mid.animateTo(m, motion::kSelectMs, Easing::EaseOutCubic, nowMs);
                    b.side.animateTo(s, motion::kSelectMs, Easing::EaseOutCubic, nowMs);
                }
                b.goalHears = hears;
            }
            b.mid.update(nowMs);
            b.side.update(nowMs);
            if (on != b.goalOn)
            {
                if (!mPlaced) b.on.set(on);
                else b.on.animateTo(on, motion::kScrollMs, Easing::EaseOutCubic, nowMs);
                b.goalOn = on;
            }
            b.on.update(nowMs);
            const int picked = i == mSel ? 1 : 0;
            if (picked != b.goalPicked) { b.picked.animateTo(picked, motion::kSelectMs, Easing::EaseOutCubic, nowMs); b.goalPicked = picked; }
            b.picked.update(nowMs);
            // this frame's curve: the biquad of the values DRAWN (and the old shape's, while it gives way)
            const double sHz = std::exp(b.logHz.value()), sQ = std::exp(b.logQ.value());
            design(b.co, b.shape, sHz, sQ, b.gain.value());
            if (b.shapeMix.value() < 0.999) design(b.coWas, b.shapeWas, sHz, sQ, b.gain.value());
            if (on && hasGain(shape)) peak = std::max(peak, std::fabs(gain));
        }
        // the scale: ±12, opened to ±24 once a band passes ±12, closed again a dB inside
        const bool wide = peak > kNarrowDb ? true : peak < kNarrowDb - 1.0 ? false : mWide;
        if (!mPlaced) mRange.set(wide ? kWideDb : kNarrowDb);
        else if (wide != mWide) mRange.animateTo(wide ? kWideDb : kNarrowDb, motion::kReflowMs, Easing::EaseOutCubic, nowMs);
        mWide = wide;
        mRange.update(nowMs);
        const int mode = mAccess.value("mode") >= 0.5 ? 1 : 0;
        if (mode != mModeGoal)
        {
            if (!mPlaced) mMode.set(mode);
            else mMode.animateTo(mode, motion::kSlideMs, Easing::EaseOutCubic, nowMs);
            mModeGoal = mode;
        }
        mMode.update(nowMs);
        // the chosen band's details: there while one is chosen — and a band switched off elsewhere is no longer chosen
        if (mSel >= 0 && value(mSel, "on") < 0.5 && mDrag < 0) mSel = -1;
        if (mSel >= 0) mShown = mSel;
        const int panel = mSel >= 0 ? 1 : 0;
        if (!mPlaced) mPanel.set(panel);
        else if (panel != mPanelGoal) mPanel.animateTo(panel, motion::kScrollMs, Easing::EaseOutCubic, nowMs);
        mPanelGoal = panel;
        mPanel.update(nowMs);
        // the output's spectrum: read thirty times a second, drawn quick up and slow down
        if (nowMs - mSpecAt >= 30.0)
        {
            mSpecAt = nowMs;
            float db[kSpectrum];
            const bool heard = mAccess.spectrum(db, kSpectrum);
            for (int i = 0; i < kSpectrum; ++i) mSpecWant[(size_t)i] = heard ? std::max(-120.0, (double)db[i]) : -120.0;
            if (heard != mSpecHeard || !mPlaced)
            {
                if (!mPlaced) mSpecLit.set(heard ? 1.0 : 0.0);
                else mSpecLit.animateTo(heard ? 1.0 : 0.0, heard ? motion::kScrollMs : 600.0, Easing::EaseOutCubic, nowMs);
                mSpecHeard = heard;
            }
        }
        mSpecLit.update(nowMs);
        const double up = 1.0 - std::exp(-dt / 35.0), down = 1.0 - std::exp(-dt / 260.0);
        for (int i = 0; i < kSpectrum; ++i)
        {
            double &s = mSpec[(size_t)i];
            const double want = mSpecWant[(size_t)i];
            s += (want - s) * (want > s ? up : down);
        }
        mHover.advance(nowMs);
        mPlaced = true;
    }

    void PrismEditor::addBand(double hz, double gain)
    {
        for (int b = 0; b < kBands; ++b)
            if (value(b, "on") < 0.5)
            {
                // ONE edit: the first band that is off, lit where the pointer is
                mAccess.set({{name(b, "on"), 1.0}, {name(b, "shape"), 0.0}, {name(b, "freq"), hz}, {name(b, "gain"), gain}, {name(b, "q"), 1.0}, {name(b, "hears"), 0.0}});
                mSel = b;
                return;
            }
    }

    bool PrismEditor::handleGesture(const Gesture &g, const Point &local)
    {
        const Rect plot = plotRect();
        switch (g.type)
        {
        case Gesture::Type::Move:
        {
            int h = -1;
            if (plot.contains(local)) h = bandAt(local);
            for (int i = 0; i < 2; ++i)
                if (modeRect(i).contains(local)) h = kHoverMode + i;
            if (mSel >= 0)
            {
                for (int i = 0; i < 3; ++i)
                    if (hearsRect(i).contains(local)) h = kHoverHears + i;
                for (int i = 0; i < 6; ++i)
                    if (shapeRect(i).contains(local)) h = kHoverShape + i;
                if (removeRect().contains(local)) h = kHoverRemove;
                for (int i = 0; i < 3; ++i)
                {
                    if (valueRect(kValueFields[i]).contains(local)) h = kHoverValue + i;
                    if (addressRect(i).contains(local)) h = kHoverValue + 3 + i;
                }
                if (onRect().contains(local)) h = kHoverOn;
            }
            mHover.setHovered(h);
            return true;
        }
        case Gesture::Type::Down:
            mDrag = plot.contains(local) ? bandAt(local) : -1;
            if (mDrag >= 0) { mSel = mDrag; mLastY = local.y; }
            return true;
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
        {
            if (mDrag < 0) return true;
            Band &b = mBand[(size_t)mDrag];
            std::vector<std::pair<std::string, double>> set;
            const double hz = hzAt(local.x);
            if (hz != b.goalHz) set.push_back({name(mDrag, "freq"), hz});
            if (hasGain(b.shape))
            {
                // the pointer's TRAVEL, at the scale as it is drawn now: the value never jumps as the scale opens
                const double gain = std::clamp(b.goalGain + (mLastY - local.y) / (0.5 * plot.h - kEdge) * mRange.value(), -kWideDb, kWideDb);
                if (gain != b.goalGain) set.push_back({name(mDrag, "gain"), gain});
            }
            mLastY = local.y;
            b.hand = true;
            for (const auto &kv : set) // in the hand: drawn where the pointer put it, this frame
                if (kv.first == name(mDrag, "freq")) { b.goalHz = kv.second; b.logHz.set(std::log(kv.second)); }
                else { b.goalGain = kv.second; b.gain.set(kv.second); }
            if (!set.empty()) mAccess.set(set);
            return true;
        }
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            if (mDrag >= 0) mBand[(size_t)mDrag].hand = false;
            mDrag = -1;
            return true;
        case Gesture::Type::Click:
        case Gesture::Type::DoubleClick:
        {
            const bool twice = g.type == Gesture::Type::DoubleClick;
            if (plot.contains(local))
            {
                const int b = bandAt(local);
                if (b >= 0)
                {
                    mSel = b;
                    if (twice && hasGain(mBand[(size_t)b].shape)) mAccess.set({{name(b, "gain"), 0.0}}); // flat again
                }
                else if (twice)
                {
                    const double gain = std::clamp((plot.y + 0.5 * plot.h - local.y) / (0.5 * plot.h - kEdge) * mRange.value(), -mRange.value(), mRange.value());
                    addBand(hzAt(local.x), std::round(gain * 10.0) / 10.0);
                }
                else mSel = -1;
                return true;
            }
            for (int i = 0; i < 2; ++i)
                if (modeRect(i).contains(local))
                {
                    if ((mAccess.value("mode") >= 0.5 ? 1 : 0) != i) mAccess.set({{"mode", (double)i}});
                    return true;
                }
            if (mSel < 0) return true;
            if (onRect().contains(local)) { mAccess.set({{name(mSel, "on"), 0.0}}); mSel = -1; return true; }
            if (removeRect().contains(local)) { mAccess.set({{name(mSel, "on"), 0.0}}); mSel = -1; return true; }
            for (int i = 0; i < 3; ++i)
                if (hearsRect(i).contains(local)) { mAccess.set({{name(mSel, "hears"), (double)i}}); return true; }
            for (int i = 0; i < 6; ++i)
                if (shapeRect(i).contains(local)) { mAccess.set({{name(mSel, "shape"), (double)i}}); return true; }
            return true;
        }
        case Gesture::Type::RightClick:
        {
            // a value: its parameter's menu
            const std::string param = paramAt(local);
            if (!param.empty()) { mAccess.menu(param, g.pos); return true; }
            const int b = plot.contains(local) ? bandAt(local) : -1;
            if (b < 0) return true;
            mAccess.set({{name(b, "on"), 0.0}});
            if (mSel == b) mSel = -1;
            return true;
        }
        case Gesture::Type::Scroll:
        {
            const int b = plot.contains(local) ? bandAt(local) : -1;
            if (b < 0) return Segment::handleGesture(g, local);
            // a notch is 40 (App::wheel); up narrows it
            const double q = std::clamp(value(b, "q") * std::exp(-g.delta.y / 40.0 * 0.14), 0.1, 18.0);
            mSel = b;
            mAccess.set({{name(b, "q"), q}});
            return true;
        }
        default:
            return Segment::handleGesture(g, local);
        }
    }

    void PrismEditor::paintBar(IRenderTarget &t) const
    {
        drawRoundedRect(t, Rect{0, 0, kWidth, kBarH}, 0.0, Paint::filled(palette::card()));
        drawRoundedRect(t, Rect{0, kBarH - 1.0, kWidth, 1.0}, 0.0, Paint::filled(palette::border()));
        // IIR | FIR: a mode picked — a segmented fill
        drawRoundedRect(t, Rect{kPad, 5.0, 96.0, 22.0}, radius::hairline(), Paint::filled(palette::segmentedBg()));
        static const char *const kModes[2] = {"IIR", "FIR"};
        for (int i = 0; i < 2; ++i)
        {
            const Rect r = modeRect(i);
            const double lit = modeLit(i), hv = mHover.amount(kHoverMode + i);
            if (lit > 0.001) drawRoundedRect(t, r, radius::hairline(), Paint::filled(fade(palette::secondary(), lit)));
            if (hv > 0.001) drawRoundedRect(t, r, radius::hairline(), Paint::filled(palette::whiteAlpha(0.07 * hv * (1.0 - lit))));
            textCentred(t, kModes[i], r.x + 0.5 * r.w, r.y + 0.5 * r.h, 10.0, font::sansMedium(), lerpColor(palette::mutedForeground(), palette::foreground(), lit));
        }
        const double x = kPad + 96.0 + kPad, fir = mMode.value();
        if (fir < 0.999) text(t, tr(N_("Minimum phase · no latency")), x, 0.5 * kBarH, 10.0, font::sans(), fade(palette::mutedForeground(), 1.0 - fir));
        if (fir > 0.001) text(t, tr(N_("Linear phase · its latency is compensated")), x, 0.5 * kBarH, 10.0, font::sans(), fade(palette::mutedForeground(), fir));
        char s[48];
        std::snprintf(s, sizeof s, tr(N_("%d of 24 bands")).c_str(), litBands());
        textRight(t, s, kWidth - kPad, 0.5 * kBarH, 10.0, font::mono(), palette::mutedForeground());
    }

    void PrismEditor::paintPlot(IRenderTarget &t) const
    {
        const Rect p = plotRect();
        drawRoundedRect(t, p, 0.0, Paint::filled(palette::curvePlotBg()));
        t.save();
        t.clipRect(p.x, p.y, p.w, p.h);
        // the grid: a line a third of a decade, the decades stronger; the scale's lines every 6 dB
        for (double f : {20.0, 30.0, 40.0, 50.0, 60.0, 70.0, 80.0, 90.0, 100.0, 200.0, 300.0, 400.0, 500.0, 600.0, 700.0, 800.0, 900.0, 1000.0, 2000.0,
                         3000.0, 4000.0, 5000.0, 6000.0, 7000.0, 8000.0, 9000.0, 10000.0})
        {
            const bool major = f == 100.0 || f == 1000.0 || f == 10000.0;
            const double x = std::round(xOf(f)) + 0.5;
            t.setStroke(palette::whiteAlpha(major ? 0.07 : 0.028), 1.0);
            t.beginPath(); t.moveTo(x, p.y); t.lineTo(x, p.bottom()); t.strokePath();
        }
        static const std::pair<double, const char *> kHz[] = {{50, "50"}, {100, "100"}, {200, "200"}, {500, "500"}, {1000, "1k"}, {2000, "2k"}, {5000, "5k"}, {10000, "10k"}};
        for (const auto &f : kHz) text(t, f.second, xOf(f.first) + 4.0, p.bottom() - 9.0, 9.0, font::mono(), palette::mutedForeground());
        const double wide = (mRange.value() - kNarrowDb) / (kWideDb - kNarrowDb); // 0 at ±12, 1 at ±24
        for (int g = -24; g <= 24; g += 6)
        {
            const double y = std::round(yOf(g)) + 0.5;
            if (y < p.y + 4.0 || y > p.bottom() - 4.0) continue;
            t.setStroke(palette::whiteAlpha(g == 0 ? 0.14 : 0.04), 1.0);
            t.beginPath(); t.moveTo(p.x, y); t.lineTo(p.right(), y); t.strokePath();
            if (g == 0) continue;
            char s[16];
            std::snprintf(s, sizeof s, "%s%d", g > 0 ? "+" : "\xE2\x88\x92", std::abs(g));
            const double a = g % 12 ? 1.0 - wide : 1.0; // the 6 dB lines' numbers give way as the scale opens
            if (a > 0.01) textRight(t, s, p.right() - 6.0, y - 7.0, 9.0, font::mono(), fade(palette::mutedForeground(), a));
        }
        // what comes OUT, behind everything: its own scale, −84 dB at the floor, 0 at the top
        const double lit = mSpecLit.value();
        if (lit > 0.001)
        {
            auto sy = [&](double db) { return p.bottom() - std::clamp((db - kFloorDb) / -kFloorDb, 0.0, 1.0) * p.h; };
            for (int pass = 0; pass < 2; ++pass)
            {
                t.beginPath();
                if (pass == 0) t.moveTo(p.x, p.bottom());
                for (int i = 0; i < kSpectrum; ++i)
                {
                    const double x = p.x + p.w * i / (kSpectrum - 1), y = sy(mSpec[(size_t)i]);
                    if (pass == 1 && i == 0) t.moveTo(x, y);
                    else t.lineTo(x, y);
                }
                if (pass == 0)
                {
                    t.lineTo(p.right(), p.bottom());
                    t.closePath();
                    t.setFill(palette::whiteAlpha(0.05 * lit));
                    t.fillPath();
                }
                else
                {
                    t.setStroke(palette::whiteAlpha(0.10 * lit), 1.0);
                    t.strokePath();
                }
            }
        }
        // the curves, from the values drawn
        double xs[kCurvePoints], mid[kCurvePoints], side[kCurvePoints], one[kCurvePoints];
        double split = 0.0; // 0 … 1: how far the mid and the side have parted
        for (int b = 0; b < kBands; ++b) split = std::max(split, mBand[(size_t)b].on.value() * std::max(mBand[(size_t)b].mid.value(), mBand[(size_t)b].side.value()));
        const int chosen = mShown >= 0 && mBand[(size_t)mShown].picked.value() > 0.001 ? mShown : -1;
        for (int i = 0; i < kCurvePoints; ++i)
        {
            xs[i] = p.x + p.w * i / (kCurvePoints - 1);
            const double hz = hzAt(xs[i]);
            mid[i] = curveDb(false, hz);
            side[i] = split > 1e-4 ? curveDb(true, hz) : mid[i];
            one[i] = chosen >= 0 ? bandDb(chosen, hz) : 0.0;
        }
        const double y0 = yOf(0.0);
        auto body = [&](const double *db, const Color &c) {
            t.beginPath();
            t.moveTo(p.x, y0);
            for (int i = 0; i < kCurvePoints; ++i) t.lineTo(xs[i], yOf(db[i]));
            t.lineTo(p.right(), y0);
            t.closePath();
            t.setFill(c);
            t.fillPath();
        };
        auto trace = [&](const double *db, const Color &c, double w) {
            if (c.a < 0.004) return;
            t.setStroke(c, w);
            t.beginPath();
            for (int i = 0; i < kCurvePoints; ++i)
                if (i == 0) t.moveTo(xs[i], yOf(db[i]));
                else t.lineTo(xs[i], yOf(db[i]));
            t.strokePath();
        };
        if (chosen >= 0) body(one, fade(bandColour(chosen), 0.10 * mBand[(size_t)chosen].picked.value()));
        body(mid, fade(prism::mid(), 0.16));
        body(side, fade(prism::side(), 0.16));
        trace(side, fade(prism::side(), split), 1.5);
        trace(mid, fade(prism::mid(), split), 1.5);
        trace(mid, fade(prism::stereo(), 1.0 - split), 1.5);
        // the bands
        for (int b = 0; b < kBands; ++b)
        {
            const Band &k = mBand[(size_t)b];
            const double on = k.on.value();
            if (on < 0.01) continue;
            const Point at = bandPoint(b);
            const double ring = std::max(k.picked.value() * 0.10, mHover.amount(b) * 0.06);
            if (ring > 0.001) drawCircle(t, at.x, at.y, 11.0, Paint::filled(palette::whiteAlpha(ring * on)));
            drawCircle(t, at.x, at.y, 5.5 * on, Paint::filledStroked(fade(bandColour(b), on), fade(palette::curvePlotBg(), on), 2.0));
            char s[8];
            std::snprintf(s, sizeof s, "%d", b + 1);
            textCentred(t, s, at.x, at.y - 15.0, 9.0, font::monoMedium(), fade(lerpColor(palette::secondaryForeground(), palette::foreground(), k.picked.value()), on));
            if (!mAccess.bound(name(b, "gain")).empty()) text(t, "\xC6\x92", at.x + 9.0, at.y, 10.0, font::monoMedium(), fade(palette::primary(), on));
        }
        t.restore();
    }

    void PrismEditor::paintInspector(IRenderTarget &t) const
    {
        const Rect r = inspector();
        drawRoundedRect(t, r, 0.0, Paint::filled(palette::card()));
        drawRoundedRect(t, Rect{r.x, r.y, 1.0, r.h}, 0.0, Paint::filled(palette::border()));
        const double x0 = r.x + kPad, x1 = r.right() - kPad, a = mPanel.value();
        if (a < 0.999)
        {
            label(t, tr(N_("No band chosen")), x0, r.y + 14.0, fade(palette::mutedForeground(), 1.0 - a));
            text(t, tr(N_("Click a band, or double-click")), x0, r.y + 38.0, 11.0, font::sans(), fade(palette::mutedForeground(), 1.0 - a));
            text(t, tr(N_("the plot to add one.")), x0, r.y + 54.0, 11.0, font::sans(), fade(palette::mutedForeground(), 1.0 - a));
        }
        if (a < 0.001 || mShown < 0) return;
        const int n = mShown;
        const Band &b = mBand[(size_t)n];
        const Color fg = fade(palette::foreground(), a), dim = fade(palette::mutedForeground(), a);
        char s[48];
        std::snprintf(s, sizeof s, tr(N_("Band %d")).c_str(), n + 1);
        label(t, s, x0, r.y + 14.0, fade(bandColour(n), a));
        // its switch: lit — a click puts the band out
        {
            const Rect o = onRect();
            const double hv = mHover.amount(kHoverOn);
            drawCircle(t, o.x + 0.5 * o.w, o.y + 0.5 * o.h, 4.5, Paint::filledStroked(fade(palette::secondaryForeground(), a * b.on.value()), fade(lerpColor(palette::secondaryForeground(), palette::foreground(), hv), a), 1.0));
        }
        // the values with a menu: a wash under the hand
        for (int i = 0; i < 6; ++i)
        {
            const double hv = mHover.amount(kHoverValue + i);
            if (hv > 0.001) drawRoundedRect(t, i < 3 ? valueRect(kValueFields[i]) : addressRect(i - 3), radius::control(), Paint::filled(palette::whiteAlpha(0.07 * hv * a)));
        }
        text(t, hzText(std::exp(b.logHz.value())), x0, r.y + 46.0, 18.0, font::monoMedium(), fg, -0.02 * 18.0);
        label(t, tr(N_("Gain")), x0, r.y + 72.0, dim);
        textRight(t, hasGain(b.shape) ? dbText(b.gain.value()) : "\xE2\x80\x94", x1, r.y + 72.0, 11.0, font::mono(), fg);
        label(t, tr(N_("Q")), x0, r.y + 88.0, dim);
        std::snprintf(s, sizeof s, "%.2f", std::exp(b.logQ.value()));
        textRight(t, s, x1, r.y + 88.0, 11.0, font::mono(), fg);
        // what it hears, its shape: segmented fills (a mode picked)
        auto cell = [&](const Rect &c, const std::string &words, double lit, int hover, double px) {
            const double hv = mHover.amount(hover);
            if (lit > 0.001) drawRoundedRect(t, c, radius::hairline(), Paint::filled(fade(palette::secondary(), lit * a)));
            if (hv > 0.001) drawRoundedRect(t, c, radius::hairline(), Paint::filled(palette::whiteAlpha(0.07 * hv * (1.0 - lit) * a)));
            textCentred(t, textfit::ellipsize(t, words, c.w - 4.0, px, font::sans()), c.x + 0.5 * c.w, c.y + 0.5 * c.h, px, font::sans(),
                        fade(lerpColor(palette::mutedForeground(), palette::foreground(), lit), a));
        };
        label(t, tr(N_("Hears")), x0, r.y + 110.0, dim);
        drawRoundedRect(t, Rect{x0, r.y + 120.0, x1 - x0, 26.0}, radius::hairline(), Paint::filled(fade(palette::segmentedBg(), a)));
        const double hearsLit[3] = {(1.0 - b.mid.value()) * (1.0 - b.side.value()), b.mid.value(), b.side.value()};
        for (int i = 0; i < 3; ++i) cell(hearsRect(i), tr(kHearsNames[i]), hearsLit[i], kHoverHears + i, 10.0);
        label(t, tr(N_("Shape")), x0, r.y + 166.0, dim);
        drawRoundedRect(t, Rect{x0, r.y + 176.0, x1 - x0, 52.0}, radius::hairline(), Paint::filled(fade(palette::segmentedBg(), a)));
        for (int i = 0; i < 6; ++i)
            cell(shapeRect(i), tr(kShapeNames[i]), (i == b.shape ? b.shapeMix.value() : 0.0) + (i == b.shapeWas ? 1.0 - b.shapeMix.value() : 0.0), kHoverShape + i, 9.0);
        // its addresses, and what each is bound to
        label(t, tr(N_("Addresses")), x0, r.y + 248.0, dim);
        static const char *const kFields[3] = {"freq", "gain", "q"};
        for (int i = 0; i < 3; ++i)
        {
            const double y = r.y + 266.0 + i * 16.0;
            const std::string f = mAccess.bound(name(n, kFields[i]));
            const std::string right = f.empty() ? "\xE2\x80\x94" : "\xC6\x92 " + f;
            const std::string rightFit = textfit::ellipsize(t, right, 0.5 * (x1 - x0), 10.0, font::mono());
            const double rw = t.measureText(rightFit, 10.0, font::mono());
            text(t, textfit::ellipsize(t, mAccess.address(name(n, kFields[i])), x1 - x0 - rw - 8.0, 10.0, font::mono()), x0, y, 10.0, font::mono(), dim);
            textRight(t, rightFit, x1, y, 10.0, font::mono(), f.empty() ? dim : fade(palette::primary(), a));
        }
        {
            const Rect c = removeRect();
            const double hv = mHover.amount(kHoverRemove);
            drawRoundedRect(t, c, radius::control(), Paint::filledStroked(fade(lerpColor(palette::secondary(), palette::popover(), hv), a), fade(palette::border(), a), 1.0));
            textCentred(t, tr(N_("Remove")), c.x + 0.5 * c.w, c.y + 0.5 * c.h, 11.0, font::sans(), fg);
        }
    }

    void PrismEditor::onPaint(IRenderTarget &t) const
    {
        drawRoundedRect(t, Rect{0, 0, kWidth, kHeight}, 0.0, Paint::filled(palette::background()));
        paintPlot(t);
        paintInspector(t);
        paintBar(t);
    }
}
}
