#include "EntangleEditor.h"
#include "../../../../interstellar/app/widgets/TextFit.h"
#include "../dsp/Entangle.h" // the RT60 the loops run: the field draws what is heard
#include "device/Device.h"   // the parameters' ranges and tapers: the device's own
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
        constexpr double kPi = 3.14159265358979323846;
        constexpr double kPad = 13.0;
        constexpr double kAxisH = 18.0, kTopPad = 10.0, kRightAxis = 34.0;
        constexpr double kArcFrom = 0.75 * kPi, kArcTo = 2.25 * kPi; // a knob's travel, from lower left, clockwise
        constexpr double kTurnPx = 180.0;                           // a drag this far is a whole turn (Shift: 5× finer)
        constexpr double kHit = 14.0;
        constexpr double kBassHz = 100.0;                           // where the bass handle sits on the field
        constexpr double kRateForCurves = 48000.0;
        enum { kHoverKnob = 0, kHoverHandle = 20 };

        const char *const kKnobParams[EntangleEditor::kKnobs] = {"size", "diffusion", "width", "modulation", "dry", "wet"};
        const char *const kKnobLabels[EntangleEditor::kKnobs] = {N_("Size"), N_("Diffusion"), N_("Width"), N_("Modulation"), N_("Dry"), N_("Wet")};
        const char *const kHandleParams[EntangleEditor::kHandles] = {"predelay", "decay", "bass", "damping", "lowcut", "highcut"};
        const char *const kHandleLabels[EntangleEditor::kHandles] = {N_("Pre-delay"), N_("Decay"), N_("Bass"), N_("Damping"), N_("Low cut"), N_("High cut")};
        const char *const kAll[12] = {"predelay", "size", "diffusion", "decay", "bass", "damping", "lowcut", "highcut", "width", "modulation", "dry", "wet"};

        Color fade(Color c, double a) { c.a *= a; return c; }
        void text(IRenderTarget &t, const std::string &s, double x, double cy, double px, const char *font, const Color &c)
        {
            t.setFill(c);
            t.drawText(s, x, textfit::baseline(cy, px), px, font);
        }
        void centred(IRenderTarget &t, const std::string &s, double cx, double cy, double px, const char *font, const Color &c)
        {
            text(t, s, cx - 0.5 * t.measureText(s, px, font), cy, px, font, c);
        }
        std::string valueText(const std::string &param, double v)
        {
            char s[32];
            if (param == "predelay") std::snprintf(s, sizeof s, "%.0f ms", v);
            else if (param == "decay") std::snprintf(s, sizeof s, "%.2f s", v);
            else if (param == "bass") std::snprintf(s, sizeof s, "%.2f \xC3\x97", v);
            else if (param == "damping" || param == "lowcut" || param == "highcut")
                std::snprintf(s, sizeof s, v < 1000.0 ? "%.0f Hz" : "%.1f kHz", v < 1000.0 ? v : v / 1000.0);
            else std::snprintf(s, sizeof s, "%.0f %%", v);
            return s;
        }
        Entangle::Params paramsOf(const std::function<double(const char *)> &v)
        {
            Entangle::Params p;
            p.predelayMs = v("predelay");
            p.size = v("size") / 100.0;
            p.diffusion = v("diffusion") / 100.0;
            p.decayS = v("decay");
            p.bass = v("bass");
            p.dampingHz = v("damping");
            p.lowCutHz = v("lowcut");
            p.highCutHz = v("highcut");
            p.width = v("width") / 100.0;
            p.modulation = v("modulation") / 100.0;
            p.dry = v("dry") / 100.0;
            p.wet = v("wet") / 100.0;
            return p;
        }
        // (E12) the wet cuts as the field shows them: 12 dB an octave past each
        double cutDb(double f, double low, double high)
        {
            return (f < low ? -12.0 * std::log2(low / f) : 0.0) + (f > high ? -12.0 * std::log2(f / high) : 0.0);
        }
    }

    const char *EntangleEditor::knobParam(int k) { return kKnobParams[std::clamp(k, 0, kKnobs - 1)]; }
    const char *EntangleEditor::handleParam(int h) { return kHandleParams[std::clamp(h, 0, kHandles - 1)]; }

    EntangleEditor::EntangleEditor(EntangleAccess &access) : mAccess(access)
    {
        width.set(kWidth);
        height.set(kHeight);
        for (const char *p : kAll) mShown[p];
        mPixels.assign((size_t)(kCols * kRows * 4), 0);
    }
    EntangleEditor::~EntangleEditor() = default;

    const ParamSpec *EntangleEditor::spec(const std::string &param) const
    {
        static const DeviceType *t = DeviceRegistry::find("entangle");
        if (!t) return nullptr;
        const int i = t->paramIndex(param);
        return i >= 0 ? &t->params[(size_t)i] : nullptr;
    }
    double EntangleEditor::norm(const std::string &param, double v) const
    {
        const ParamSpec *s = spec(param);
        return s ? normalizedFromValue(*s, v) : 0.0;
    }
    double EntangleEditor::denorm(const std::string &param, double n) const
    {
        const ParamSpec *s = spec(param);
        return s ? valueFromNormalized(*s, std::clamp(n, 0.0, 1.0)) : 0.0;
    }
    double EntangleEditor::live(const std::string &param) const
    {
        const auto h = mHand.find(param);
        if (h != mHand.end()) return h->second;
        const auto it = mShown.find(param);
        return it == mShown.end() || !it->second.placed ? mAccess.value(param) : it->second.v.value();
    }
    double EntangleEditor::shown(const std::string &param) const { return live(param); }
    double EntangleEditor::rt60(double hz) const
    {
        return Entangle::rt60At(paramsOf([this](const char *p) { return live(p); }), hz, kRateForCurves);
    }

    // ── geometry ──
    Rect EntangleEditor::knobRect(int k) const
    {
        const double cw = (kKnobsW - 2.0 * kPad) / 2.0, ch = (kHeight - 2.0 * kPad) / 3.0;
        return Rect{kPad + (k % 2) * cw, kPad + (k / 2) * ch, cw, ch};
    }
    Rect EntangleEditor::fieldRect() const { return Rect{kKnobsW, 0.0, kWidth - kKnobsW, kHeight}; }
    double EntangleEditor::spanS() const
    {
        return std::clamp((live("predelay") / 1000.0 + live("decay") * std::max(1.0, live("bass"))) * 1.12, 1.5, 14.0);
    }
    double EntangleEditor::xOfTime(double s) const
    {
        const Rect f = fieldRect();
        return f.x + s / spanS() * (f.w - kRightAxis);
    }
    double EntangleEditor::yOfHz(double hz) const
    {
        const Rect f = fieldRect();
        const double top = f.y + kTopPad, bottom = f.bottom() - kAxisH;
        return bottom - std::log(std::max(hz, 20.0) / 20.0) / std::log(1000.0) * (bottom - top);
    }
    double EntangleEditor::hzAtY(double y) const
    {
        const Rect f = fieldRect();
        const double top = f.y + kTopPad, bottom = f.bottom() - kAxisH;
        return std::clamp(20.0 * std::pow(1000.0, (bottom - y) / (bottom - top)), 20.0, 20000.0);
    }
    Point EntangleEditor::handlePoint(int h) const
    {
        const double pre = live("predelay") / 1000.0;
        const Rect f = fieldRect();
        switch (h)
        {
        case PreDelay: return Point{xOfTime(pre), f.y + kTopPad + 12.0};
        case Decay: return Point{xOfTime(pre + rt60(1000.0)), yOfHz(1000.0)};
        case Bass: return Point{xOfTime(pre + rt60(kBassHz)), yOfHz(kBassHz)};
        case Damping: return Point{xOfTime(pre + rt60(live("damping"))), yOfHz(live("damping"))};
        case LowCut: return Point{f.right() - kRightAxis - 22.0, yOfHz(live("lowcut"))};
        default: return Point{f.right() - kRightAxis - 22.0, yOfHz(live("highcut"))};
        }
    }
    int EntangleEditor::knobAt(const Point &p) const
    {
        for (int k = 0; k < kKnobs; ++k)
            if (knobRect(k).contains(p)) return k;
        return -1;
    }
    int EntangleEditor::handleAt(const Point &p) const
    {
        int best = -1;
        double d = kHit;
        for (int h = 0; h < kHandles; ++h)
        {
            const Point q = handlePoint(h);
            const double k = std::hypot(q.x - p.x, q.y - p.y);
            if (k < d) { d = k; best = h; }
        }
        return best;
    }

    // ── state ──
    void EntangleEditor::advance(double nowMs)
    {
        Segment::advance(nowMs);
        mNowMs = nowMs;
        for (auto &kv : mShown)
        {
            Shown &s = kv.second;
            const double want = mAccess.value(kv.first);
            if (!s.placed) { s.v.set(want); s.goal = want; s.placed = true; }
            else if (want != s.goal)
            {
                if (mHand.count(kv.first)) s.v.set(want);
                else s.v.animateTo(want, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs);
                s.goal = want;
            }
            s.v.update(nowMs);
        }
        mHover.advance(nowMs);
        computeField();
    }

    void EntangleEditor::computeField()
    {
        // the picture only changes when a value drawn does: key it by them
        char key[256];
        std::snprintf(key, sizeof key, "%.4g %.4g %.4g %.4g %.4g %.4g %.4g %.4g", live("predelay"), live("size"), live("decay"), live("bass"),
                      live("damping"), live("lowcut"), live("highcut"), live("wet"));
        if (mFieldKey == key) return;
        mFieldKey = key;
        ++mFieldRev;
        const Entangle::Params p = paramsOf([this](const char *k) { return live(k); });
        const double span = spanS(), pre = p.predelayMs / 1000.0, wet = 0.4 + 0.6 * p.wet;
        const Color hot = palette::primary(), white = palette::foreground();
        for (int j = 0; j < kRows; ++j)
        {
            const double f = 20.0 * std::pow(1000.0, 1.0 - (double)j / (kRows - 1));
            const double rt = Entangle::rt60At(p, f, kRateForCurves), cut = cutDb(f, p.lowCutHz, p.highCutHz);
            for (int i = 0; i < kCols; ++i)
            {
                const double t = (i + 0.5) / kCols * span - pre;
                double a = t < 0.0 ? 0.0 : std::max(0.0, 1.0 + (-60.0 * t / rt + cut) / 60.0);
                a *= a;
                const double w = a * a; // the loudest is whitest
                uint8_t *px = &mPixels[(size_t)((j * kCols + i) * 4)];
                px[0] = (uint8_t)std::lround(255.0 * (hot.r + (white.r - hot.r) * w));
                px[1] = (uint8_t)std::lround(255.0 * (hot.g + (white.g - hot.g) * w));
                px[2] = (uint8_t)std::lround(255.0 * (hot.b + (white.b - hot.b) * w));
                px[3] = (uint8_t)std::lround(255.0 * std::min(1.0, a * 1.15) * wet);
            }
        }
    }

    // ── gestures ──
    bool EntangleEditor::handleGesture(const Gesture &g, const Point &local)
    {
        switch (g.type)
        {
        case Gesture::Type::Move:
        {
            int h = -1;
            const int k = knobAt(local), hd = handleAt(local);
            if (k >= 0) h = kHoverKnob + k;
            if (hd >= 0) h = kHoverHandle + hd;
            mHover.setHovered(h);
            return true;
        }
        case Gesture::Type::Down:
            mHeldKnob = knobAt(local);
            mHeldHandle = mHeldKnob < 0 ? handleAt(local) : -1;
            mLast = local;
            if (mHeldKnob >= 0) mPressNorm = norm(kKnobParams[mHeldKnob], live(kKnobParams[mHeldKnob]));
            return true;
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
        {
            const double fine = g.shift ? 0.2 : 1.0, dx = local.x - mLast.x, dy = local.y - mLast.y;
            mLast = local;
            if (mHeldKnob >= 0)
            {
                const std::string p = kKnobParams[mHeldKnob];
                mPressNorm = std::clamp(mPressNorm + fine * (dx - dy) / kTurnPx, 0.0, 1.0);
                const double v = denorm(p, mPressNorm);
                if (v != live(p)) { mHand[p] = v; mAccess.set({{p, v}}); }
                return true;
            }
            if (mHeldHandle < 0) return true;
            const std::string p = kHandleParams[mHeldHandle];
            const double t = std::max(0.0, (local.x - fieldRect().x) / (fieldRect().w - kRightAxis) * spanS());
            const double pre = live("predelay") / 1000.0;
            double v = live(p);
            switch (mHeldHandle)
            {
            case PreDelay: v = t * 1000.0; break;
            case Decay: v = live("decay") * std::max(0.05, t - pre) / std::max(1e-3, rt60(1000.0)); break; // RT60 ∝ decay (E6)
            case Bass: v = live("bass") * std::max(0.05, t - pre) / std::max(1e-3, rt60(kBassHz)); break;  // one step toward it
            case Damping: case LowCut: case HighCut: v = hzAtY(local.y); break;
            default: break;
            }
            if (const ParamSpec *s = spec(p)) v = s->clamp(v);
            if (v != live(p)) { mHand[p] = v; mAccess.set({{p, v}}); }
            return true;
        }
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            mHeldKnob = mHeldHandle = -1;
            mHand.clear();
            return true;
        case Gesture::Type::DoubleClick:
        {
            const int k = knobAt(local), h = handleAt(local);
            const char *p = k >= 0 ? kKnobParams[k] : h >= 0 ? kHandleParams[h] : nullptr;
            if (p)
                if (const ParamSpec *s = spec(p)) mAccess.set({{p, s->def}}); // its default
            return true;
        }
        case Gesture::Type::RightClick:
        {
            const int k = knobAt(local), h = handleAt(local);
            if (k >= 0) mAccess.menu(kKnobParams[k], g.pos);
            else if (h >= 0) mAccess.menu(kHandleParams[h], g.pos);
            return true;
        }
        default:
            return Segment::handleGesture(g, local);
        }
    }

    // ── painting ──
    void EntangleEditor::paintKnob(IRenderTarget &t, int k) const
    {
        const Rect r = knobRect(k);
        const std::string p = kKnobParams[k];
        const double hv = std::max(mHover.amount(kHoverKnob + k), mHeldKnob == k ? 1.0 : 0.0);
        if (hv > 0.001) drawRoundedRect(t, Rect{r.x + 2, r.y + 2, r.w - 4, r.h - 4}, radius::control(), Paint::filled(palette::whiteAlpha(0.07 * hv)));
        const double cx = r.x + 0.5 * r.w, cy = r.y + 0.42 * r.h, rad = 17.0;
        auto arc = [&](double from, double to, const Color &c, double w) {
            if (to - from < 1e-4) return;
            const int n = std::max(2, (int)std::ceil((to - from) / (kPi / 40.0)));
            t.setStroke(c, w);
            t.beginPath();
            for (int i = 0; i <= n; ++i)
            {
                const double a = from + (to - from) * i / n;
                if (i == 0) t.moveTo(cx + rad * std::cos(a), cy + rad * std::sin(a));
                else t.lineTo(cx + rad * std::cos(a), cy + rad * std::sin(a));
            }
            t.strokePath();
        };
        const double n = norm(p, live(p)), a = kArcFrom + (kArcTo - kArcFrom) * n;
        arc(kArcFrom, kArcTo, palette::secondary(), 3.0);
        arc(kArcFrom, a, palette::foreground(), 3.0);
        t.setStroke(palette::primary(), 2.0);
        t.beginPath(); t.moveTo(cx, cy); t.lineTo(cx + 11.0 * std::cos(a), cy + 11.0 * std::sin(a)); t.strokePath();
        std::string label = tr(kKnobLabels[k]);
        for (char &c : label) c = (char)std::toupper((unsigned char)c);
        t.setFill(palette::mutedForeground());
        t.drawText(label, cx - 0.5 * t.measureText(label, 9.0, font::sansSemiBold(), 0.13 * 9.0), textfit::baseline(cy + rad + 12.0, 9.0), 9.0, font::sansSemiBold(), 0.13 * 9.0);
        centred(t, valueText(p, live(p)), cx, cy + rad + 25.0, 10.0, font::mono(), palette::foreground());
    }

    void EntangleEditor::paintField(IRenderTarget &t) const
    {
        const Rect f = fieldRect();
        drawRoundedRect(t, f, 0.0, Paint::filled(palette::curvePlotBg()));
        drawRoundedRect(t, Rect{f.x, f.y, 1.0, f.h}, 0.0, Paint::filled(palette::border()));
        t.save();
        t.clipRect(f.x + 1, f.y, f.w - 1, f.h);
        const double plotW = f.w - kRightAxis, top = f.y + kTopPad, bottom = f.bottom() - kAxisH;
        // the picture: uploaded once, again when it changed
        if (mImageTarget != &t || mImageId == 0)
        {
            mImageId = t.registerImage(mPixels.data(), kCols, kRows);
            mImageTarget = &t;
            mImageRev = mFieldRev;
        }
        else if (mImageRev != mFieldRev)
        {
            t.updateImage(mImageId, mPixels.data(), kCols, kRows);
            mImageRev = mFieldRev;
        }
        t.drawImage(mImageId, Rect{f.x, top, plotW, bottom - top});
        // the axes: frequencies right, seconds below
        for (const auto &fr : {std::make_pair(50.0, "50"), std::make_pair(200.0, "200"), std::make_pair(1000.0, "1k"), std::make_pair(5000.0, "5k"), std::make_pair(20000.0, "20k")})
        {
            const double y = std::round(yOfHz(fr.first)) + 0.5;
            t.setStroke(palette::whiteAlpha(0.04), 1.0);
            t.beginPath(); t.moveTo(f.x, y); t.lineTo(f.x + plotW, y); t.strokePath();
            text(t, fr.second, f.x + plotW + 6.0, y, 9.0, font::mono(), palette::mutedForeground());
        }
        const double span = spanS(), step = span > 6.0 ? 2.0 : span > 3.0 ? 1.0 : 0.5;
        for (double s = step; s < span; s += step)
        {
            const double x = std::round(xOfTime(s)) + 0.5;
            t.setStroke(palette::whiteAlpha(0.05), 1.0);
            t.beginPath(); t.moveTo(x, top); t.lineTo(x, bottom); t.strokePath();
            char lbl[16];
            std::snprintf(lbl, sizeof lbl, s == std::floor(s) ? "%.0f s" : "%.1f s", s);
            text(t, lbl, x + 4.0, bottom + 9.0, 9.0, font::mono(), palette::mutedForeground());
        }
        // where each frequency reaches −60 dB
        const double pre = live("predelay") / 1000.0;
        t.setStroke(palette::whiteAlpha(0.55), 1.0);
        t.beginPath();
        for (int j = 0; j <= 48; ++j)
        {
            const double hz = 20.0 * std::pow(1000.0, j / 48.0), x = xOfTime(pre + rt60(hz)), y = yOfHz(hz);
            if (j == 0) t.moveTo(x, y);
            else t.lineTo(x, y);
        }
        t.strokePath();
        // the cuts (dashed) and the pre-delay
        auto dashedH = [&](double y) {
            t.setStroke(palette::whiteAlpha(0.3), 1.0);
            t.beginPath();
            for (double x = f.x; x < f.x + plotW; x += 8.0) { t.moveTo(x, y); t.lineTo(std::min(x + 4.0, f.x + plotW), y); }
            t.strokePath();
        };
        dashedH(yOfHz(live("lowcut")));
        dashedH(yOfHz(live("highcut")));
        {
            const double x = xOfTime(pre);
            t.setStroke(palette::whiteAlpha(0.3), 1.0);
            t.beginPath();
            for (double y = top; y < bottom; y += 8.0) { t.moveTo(x, y); t.lineTo(x, std::min(y + 4.0, bottom)); }
            t.strokePath();
        }
        // the handles: a dot, its name and its value
        for (int h = 0; h < kHandles; ++h)
        {
            const Point q = handlePoint(h);
            const double hv = std::max(mHover.amount(kHoverHandle + h), mHeldHandle == h ? 1.0 : 0.0);
            if (hv > 0.001) drawCircle(t, q.x, q.y, 11.0, Paint::filled(palette::whiteAlpha(0.1 * hv)));
            drawCircle(t, q.x, q.y, 5.0, Paint::filledStroked(palette::foreground(), palette::curvePlotBg(), 2.0));
            const std::string words = tr(kHandleLabels[h]) + " " + valueText(kHandleParams[h], live(kHandleParams[h]));
            const double w = t.measureText(words, 9.0, font::monoMedium());
            const bool left = q.x + 10.0 + w > f.x + plotW;
            // the bass point sits near the low cut's line: its words go under the dot, the others' over it
            const double ly = h == Bass ? q.y + 12.0 : q.y - 9.0;
            text(t, words, left ? q.x - 10.0 - w : q.x + 10.0, ly, 9.0, font::monoMedium(), fade(palette::secondaryForeground(), 0.85 + 0.15 * hv));
        }
        t.restore();
    }

    void EntangleEditor::onPaint(IRenderTarget &t) const
    {
        drawRoundedRect(t, Rect{0, 0, kWidth, kHeight}, 0.0, Paint::filled(palette::background()));
        drawRoundedRect(t, Rect{0, 0, kKnobsW, kHeight}, 0.0, Paint::filled(palette::card()));
        for (int k = 0; k < kKnobs; ++k) paintKnob(t, k);
        paintField(t);
    }
}
}
