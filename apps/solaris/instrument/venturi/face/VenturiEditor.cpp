#include "VenturiEditor.h"
#include "../../../../interstellar/app/widgets/TextFit.h"
#include "../dsp/Venturi.h" // the curve the engine runs: the face draws what is heard
#include "device/Device.h"  // the parameters' ranges and tapers: the device's own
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
        constexpr double kNumbersH = 32.0, kPlotH = 204.0, kKnobsH = 56.0, kScH = 22.0, kPad = 6.0;
        constexpr double kLo = -54.0;                 // the plot's floor, dB
        constexpr double kGrRange = 24.0;             // the meter's full scale, dB of reduction
        constexpr double kTurnPx = 180.0;             // a drag this far is a whole turn (Shift: 5× finer)
        constexpr double kArcFrom = 0.75 * kPi, kArcTo = 2.25 * kPi;
        enum { kHoverNumber = 0, kHoverKnob = 10, kHoverSc = 20, kHoverSwitch = 30, kHoverHandle = 40 };

        const char *const kNumberParams[VenturiEditor::kNumbers] = {"threshold", "ratio", "knee"};
        const char *const kNumberLabels[VenturiEditor::kNumbers] = {N_("Threshold"), N_("Ratio"), N_("Knee")};
        const char *const kKnobParams[VenturiEditor::kKnobs] = {"attack", "release", "makeup", "mix"};
        const char *const kKnobLabels[VenturiEditor::kKnobs] = {N_("Attack"), N_("Release"), N_("Makeup"), N_("Mix")};
        const char *const kSwitchParams[VenturiEditor::kSwitches] = {"auto", "sidechain", "detector"};
        const char *const kSwitchLabels[VenturiEditor::kSwitches] = {N_("Auto"), N_("Side chain"), N_("RMS")};
        const char *const kAll[11] = {"threshold", "ratio", "knee", "attack", "release", "makeup", "auto", "mix", "sidechain", "schp", "detector"};

        Color fade(Color c, double a) { c.a *= a; return c; }
        void text(IRenderTarget &t, const std::string &s, double x, double cy, double px, const char *font, const Color &c, double track = 0.0)
        {
            t.setFill(c);
            t.drawText(s, x, textfit::baseline(cy, px), px, font, track);
        }
        void caps(IRenderTarget &t, const std::string &s, double x, double cy, const Color &c, bool centre = false)
        {
            std::string up = s;
            for (char &ch : up) ch = (char)std::toupper((unsigned char)ch);
            const double px = 8.0, track = 0.13 * px;
            const double w = t.measureText(up, px, font::sansSemiBold(), track);
            text(t, up, centre ? x - 0.5 * w : x, cy, px, font::sansSemiBold(), c, track);
        }
        std::string valueText(const std::string &p, double v)
        {
            char s[32];
            if (p == "ratio") std::snprintf(s, sizeof s, "%.1f:1", v);
            else if (p == "attack" || p == "release") std::snprintf(s, sizeof s, v < 10.0 ? "%.1f ms" : "%.0f ms", v);
            else if (p == "mix") std::snprintf(s, sizeof s, "%.0f %%", v);
            else if (p == "schp") std::snprintf(s, sizeof s, "%.0f Hz", v);
            else std::snprintf(s, sizeof s, "%s%.1f dB", v < -0.04 ? "\xE2\x88\x92" : v > 0.04 ? "+" : "", std::fabs(v));
            return s;
        }
    }

    const char *VenturiEditor::numberParam(int n) { return kNumberParams[std::clamp(n, 0, kNumbers - 1)]; }
    const char *VenturiEditor::knobParam(int k) { return kKnobParams[std::clamp(k, 0, kKnobs - 1)]; }
    const char *VenturiEditor::switchParam(int s) { return kSwitchParams[std::clamp(s, 0, kSwitches - 1)]; }

    VenturiEditor::VenturiEditor(VenturiAccess &access) : mAccess(access)
    {
        width.set(kWidth);
        height.set(kHeight);
        for (const char *p : kAll) mShown[p];
    }

    const ParamSpec *VenturiEditor::spec(const std::string &param) const
    {
        static const DeviceType *t = DeviceRegistry::find("venturi");
        if (!t) return nullptr;
        const int i = t->paramIndex(param);
        return i >= 0 ? &t->params[(size_t)i] : nullptr;
    }
    double VenturiEditor::norm(const std::string &param, double v) const
    {
        const ParamSpec *s = spec(param);
        return s ? normalizedFromValue(*s, v) : 0.0;
    }
    double VenturiEditor::denorm(const std::string &param, double n) const
    {
        const ParamSpec *s = spec(param);
        return s ? valueFromNormalized(*s, std::clamp(n, 0.0, 1.0)) : 0.0;
    }
    double VenturiEditor::live(const std::string &param) const
    {
        const auto h = mHand.find(param);
        if (h != mHand.end()) return h->second;
        const auto it = mShown.find(param);
        return it == mShown.end() || !it->second.placed ? mAccess.value(param) : it->second.v.value();
    }
    double VenturiEditor::shown(const std::string &param) const { return live(param); }
    double VenturiEditor::curve(double x) const
    {
        Venturi::Params p;
        p.thresholdDb = live("threshold");
        p.ratio = live("ratio");
        p.kneeDb = live("knee");
        return Venturi::curveDb(p, x);
    }

    // ── geometry ──
    Rect VenturiEditor::numberRect(int n) const { const double w = kWidth / kNumbers; return Rect{n * w, 0.0, w, kNumbersH}; }
    Rect VenturiEditor::plotRect() const
    {
        const double s = kPlotH - 2.0 * 12.0;
        return Rect{12.0, kNumbersH + 12.0, s, s};
    }
    Rect VenturiEditor::meterRect() const { const Rect p = plotRect(); return Rect{p.right() + 8.0, p.y, 6.0, p.h}; }
    Rect VenturiEditor::knobRect(int k) const
    {
        const double w = (kWidth - 2.0 * 4.0) / kKnobs;
        return Rect{4.0 + k * w, kNumbersH + kPlotH, w, kKnobsH};
    }
    Rect VenturiEditor::scRect() const { return Rect{kPad, kNumbersH + kPlotH + kKnobsH, kWidth - 2.0 * kPad, kScH - 2.0}; }
    Rect VenturiEditor::switchRect(int s) const
    {
        const double y = kNumbersH + kPlotH + kKnobsH + kScH + 2.0, w = (kWidth - 2.0 * kPad - 4.0) / kSwitches;
        return Rect{kPad + 2.0 + s * w, y + 2.0, w - 2.0, 18.0};
    }
    Point VenturiEditor::handlePoint(int h) const
    {
        const Rect p = plotRect();
        auto X = [&](double d) { return p.x + (d - kLo) / -kLo * p.w; };
        auto Y = [&](double d) { return p.y + p.h - (d - kLo) / -kLo * p.h; };
        const double T = live("threshold"), W = live("knee");
        const double x = h == Threshold ? T - W / 2.0 : h == Knee ? std::min(0.0, T + W / 2.0) : 0.0;
        return Point{X(x), Y(curve(x))};
    }
    int VenturiEditor::handleAt(const Point &q) const
    {
        int best = -1;
        double d = 12.0;
        for (int h = kHandles - 1; h >= 0; --h) // the ratio's over the knee's over the threshold's
        {
            const Point p = handlePoint(h);
            const double k = std::hypot(p.x - q.x, p.y - q.y);
            if (k < d) { d = k; best = h; }
        }
        return best;
    }
    std::string VenturiEditor::paramAt(const Point &p, bool &isSwitch) const
    {
        isSwitch = false;
        for (int n = 0; n < kNumbers; ++n)
            if (numberRect(n).contains(p)) return kNumberParams[n];
        for (int k = 0; k < kKnobs; ++k)
            if (knobRect(k).contains(p)) return kKnobParams[k];
        if (scRect().contains(p)) return "schp";
        for (int s = 0; s < kSwitches; ++s)
            if (switchRect(s).contains(p)) { isSwitch = true; return kSwitchParams[s]; }
        return std::string();
    }

    // ── state ──
    void VenturiEditor::advance(double nowMs)
    {
        Segment::advance(nowMs);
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
        // the switches and the side chain's row: lit or not, eased
        for (int i = 0; i < kSwitches; ++i)
        {
            const int on = mAccess.value(kSwitchParams[i]) >= 0.5 ? 1 : 0;
            if (on != mSwitchGoal[(size_t)i])
            {
                if (!mPlaced) mSwitch[(size_t)i].set(on);
                else mSwitch[(size_t)i].animateTo(on, motion::kSlideMs, Easing::EaseOutCubic, nowMs);
                mSwitchGoal[(size_t)i] = on;
            }
            mSwitch[(size_t)i].update(nowMs);
        }
        const int sc = mAccess.value("sidechain") >= 0.5 ? 1 : 0;
        if (sc != mScGoal)
        {
            if (!mPlaced) mSc.set(sc ? 1.0 : 0.35);
            else mSc.animateTo(sc ? 1.0 : 0.35, motion::kHoverMs, Easing::EaseOutCubic, nowMs);
            mScGoal = sc;
        }
        mSc.update(nowMs);
        // the readings: followed, never stepped (quick to close, slower to open, as a meter)
        double r = 0.0, l = kLo;
        mAccess.reading("reduction", r);
        if (!mAccess.reading("level", l)) l = kLo;
        auto follow = [&](AnimatedProperty &p, double want, double fastMs, double slowMs, bool fasterWhenLower) {
            const double cur = p.value();
            if (std::fabs(want - cur) < 1e-6) { p.update(nowMs); return; }
            const bool fast = fasterWhenLower ? want < cur : want > cur;
            p.animateTo(want, fast ? fastMs : slowMs, Easing::EaseOutCubic, nowMs);
            p.update(nowMs);
        };
        follow(mReduction, std::min(0.0, r), 40.0, 220.0, true);
        follow(mLevel, std::clamp(l, kLo, 0.0), 30.0, 180.0, false);
        mHover.advance(nowMs);
        mPlaced = true;
    }

    // ── gestures ──
    bool VenturiEditor::handleGesture(const Gesture &g, const Point &local)
    {
        switch (g.type)
        {
        case Gesture::Type::Move:
        {
            int h = -1;
            bool sw = false;
            const std::string p = paramAt(local, sw);
            for (int n = 0; n < kNumbers; ++n) if (p == kNumberParams[n]) h = kHoverNumber + n;
            for (int k = 0; k < kKnobs; ++k) if (p == kKnobParams[k]) h = kHoverKnob + k;
            if (p == "schp") h = kHoverSc;
            for (int s = 0; s < kSwitches; ++s) if (p == kSwitchParams[s]) h = kHoverSwitch + s;
            if (const int hd = handleAt(local); hd >= 0) h = kHoverHandle + hd;
            mHover.setHovered(h);
            return true;
        }
        case Gesture::Type::Down:
        {
            bool sw = false;
            mHeldHandle = handleAt(local);
            mHeld = mHeldHandle < 0 ? paramAt(local, sw) : std::string();
            if (sw) mHeld.clear();
            if (!mHeld.empty()) mPressNorm = norm(mHeld, live(mHeld));
            mLast = local;
            return true;
        }
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
        {
            const double fine = g.shift ? 0.2 : 1.0, dx = local.x - mLast.x, dy = local.y - mLast.y;
            mLast = local;
            if (!mHeld.empty())
            {
                mPressNorm = std::clamp(mPressNorm + fine * (dx - dy) / kTurnPx, 0.0, 1.0);
                const double v = denorm(mHeld, mPressNorm);
                if (v != live(mHeld)) { mHand[mHeld] = v; mAccess.set({{mHeld, v}}); }
                return true;
            }
            if (mHeldHandle < 0) return true;
            const Rect p = plotRect();
            const double xin = std::clamp((local.x - p.x) / p.w * -kLo + kLo, kLo, 0.0);
            const double yout = std::clamp((p.y + p.h - local.y) / p.h * -kLo + kLo, kLo, 0.0);
            std::string param;
            double v = 0.0;
            if (mHeldHandle == Threshold) { param = "threshold"; v = xin + live("knee") / 2.0; }
            else if (mHeldHandle == Knee) { param = "knee"; v = std::max(0.0, (xin - live("threshold")) * 2.0); }
            else { param = "ratio"; v = -live("threshold") / std::max(0.05, yout - live("threshold")); }
            if (const ParamSpec *s = spec(param)) v = s->clamp(v);
            if (v != live(param)) { mHand[param] = v; mAccess.set({{param, v}}); }
            return true;
        }
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            mHeld.clear();
            mHeldHandle = -1;
            mHand.clear();
            return true;
        case Gesture::Type::Click:
        case Gesture::Type::DoubleClick:
        {
            bool sw = false;
            const std::string p = paramAt(local, sw);
            if (sw && g.type == Gesture::Type::Click) { mAccess.set({{p, mAccess.value(p) >= 0.5 ? 0.0 : 1.0}}); return true; }
            if (g.type != Gesture::Type::DoubleClick) return true;
            std::string target = p;
            if (const int h = handleAt(local); h >= 0) target = h == Threshold ? "threshold" : h == Knee ? "knee" : "ratio";
            if (!target.empty() && !sw)
                if (const ParamSpec *s = spec(target)) mAccess.set({{target, s->def}}); // its default
            return true;
        }
        case Gesture::Type::RightClick:
        {
            bool sw = false;
            std::string p = paramAt(local, sw);
            if (const int h = handleAt(local); h >= 0) p = h == Threshold ? "threshold" : h == Knee ? "knee" : "ratio";
            if (!p.empty()) mAccess.menu(p, g.pos);
            return true;
        }
        default:
            return Segment::handleGesture(g, local);
        }
    }

    // ── painting ──
    void VenturiEditor::onPaint(IRenderTarget &t) const
    {
        drawRoundedRect(t, Rect{0, 0, kWidth, kHeight}, 0.0, Paint::filled(palette::card()));
        // the numbers
        for (int n = 0; n < kNumbers; ++n)
        {
            const Rect r = numberRect(n);
            const double hv = std::max(mHover.amount(kHoverNumber + n), mHeld == kNumberParams[n] ? 1.0 : 0.0);
            if (hv > 0.001) drawRoundedRect(t, Rect{r.x + 2, r.y + 2, r.w - 4, r.h - 4}, radius::control(), Paint::filled(palette::whiteAlpha(0.07 * hv)));
            caps(t, tr(kNumberLabels[n]), r.x + 7.0, r.y + 10.0, palette::mutedForeground());
            text(t, valueText(kNumberParams[n], live(kNumberParams[n])), r.x + 7.0, r.y + 22.0, 10.0, font::mono(), palette::foreground());
        }
        drawRoundedRect(t, Rect{0, kNumbersH - 1.0, kWidth, 1.0}, 0.0, Paint::filled(palette::border()));
        // the curve
        drawRoundedRect(t, Rect{0, kNumbersH, kWidth, kPlotH}, 0.0, Paint::filled(palette::curvePlotBg()));
        const Rect p = plotRect();
        auto X = [&](double d) { return p.x + (d - kLo) / -kLo * p.w; };
        auto Y = [&](double d) { return p.y + p.h - (d - kLo) / -kLo * p.h; };
        for (double d : {-48.0, -36.0, -24.0, -12.0})
        {
            drawRoundedRect(t, Rect{std::round(X(d)), p.y, 1.0, p.h}, 0.0, Paint::filled(palette::whiteAlpha(0.035)));
            drawRoundedRect(t, Rect{p.x, std::round(Y(d)), p.w, 1.0}, 0.0, Paint::filled(palette::whiteAlpha(0.035)));
        }
        t.setStroke(palette::whiteAlpha(0.08), 1.0);
        t.beginPath(); t.moveTo(p.x + 0.5, p.y + 0.5); t.lineTo(p.right() - 0.5, p.y + 0.5); t.lineTo(p.right() - 0.5, p.bottom() - 0.5); t.lineTo(p.x + 0.5, p.bottom() - 0.5); t.closePath(); t.strokePath();
        t.setStroke(palette::whiteAlpha(0.16), 1.0); // the unity line, dashed
        t.beginPath();
        for (double d = kLo; d < 0.0; d += 3.0) { t.moveTo(X(d), Y(d)); t.lineTo(X(std::min(0.0, d + 1.2)), Y(std::min(0.0, d + 1.2))); }
        t.strokePath();
        // what the curve takes: filled between it and unity; then the curve
        t.beginPath();
        t.moveTo(X(kLo), Y(kLo));
        for (int i = 0; i <= 108; ++i) t.lineTo(X(kLo + i * 0.5), Y(curve(kLo + i * 0.5)));
        t.lineTo(X(0.0), Y(0.0));
        t.closePath();
        t.setFill(palette::primaryAlpha(0.13));
        t.fillPath();
        t.setStroke(palette::primary(), 2.0);
        t.beginPath();
        for (int i = 0; i <= 108; ++i)
        {
            const double x = kLo + i * 0.5;
            if (i == 0) t.moveTo(X(x), Y(curve(x)));
            else t.lineTo(X(x), Y(curve(x)));
        }
        t.strokePath();
        // the signal riding it
        const double li = mLevel.value();
        if (li > kLo + 0.5) drawCircle(t, X(li), Y(curve(li)), 3.0, Paint::filled(palette::foreground()));
        // the reduction: a bar down the right edge
        const Rect m = meterRect();
        drawRoundedRect(t, m, radius::pill(), Paint::filled(palette::whiteAlpha(0.05)));
        const double f = std::clamp(-mReduction.value() / kGrRange, 0.0, 1.0) * m.h;
        if (f > 0.5) drawRoundedRect(t, Rect{m.x, m.y, m.w, f}, radius::pill(), Paint::filled(palette::primary()));
        // the handles
        for (int h = 0; h < kHandles; ++h)
        {
            const Point q = handlePoint(h);
            const double hv = std::max(mHover.amount(kHoverHandle + h), mHeldHandle == h ? 1.0 : 0.0);
            if (hv > 0.001) drawCircle(t, q.x, q.y, 9.0, Paint::filled(palette::whiteAlpha(0.12 * hv)));
            drawCircle(t, q.x, q.y, 4.0, Paint::filledStroked(palette::foreground(), palette::curvePlotBg(), 1.5));
        }
        drawRoundedRect(t, Rect{0, kNumbersH + kPlotH, kWidth, 1.0}, 0.0, Paint::filled(palette::border()));
        // the knobs
        for (int k = 0; k < kKnobs; ++k)
        {
            const Rect r = knobRect(k);
            const std::string prm = kKnobParams[k];
            const double hv = std::max(mHover.amount(kHoverKnob + k), mHeld == prm ? 1.0 : 0.0);
            if (hv > 0.001) drawRoundedRect(t, Rect{r.x + 1, r.y + 2, r.w - 2, r.h - 4}, radius::control(), Paint::filled(palette::whiteAlpha(0.07 * hv)));
            const double cx = r.x + 0.5 * r.w, cy = r.y + 17.0, rad = 11.0;
            auto arc = [&](double a0, double a1, const Color &c) {
                if (a1 - a0 < 1e-4) return;
                const int n = std::max(2, (int)std::ceil((a1 - a0) / (kPi / 30.0)));
                t.setStroke(c, 2.5);
                t.beginPath();
                for (int i = 0; i <= n; ++i)
                {
                    const double a = a0 + (a1 - a0) * i / n;
                    if (i == 0) t.moveTo(cx + rad * std::cos(a), cy + rad * std::sin(a));
                    else t.lineTo(cx + rad * std::cos(a), cy + rad * std::sin(a));
                }
                t.strokePath();
            };
            const double a = kArcFrom + (kArcTo - kArcFrom) * norm(prm, live(prm));
            arc(kArcFrom, kArcTo, palette::secondary());
            arc(kArcFrom, a, palette::foreground());
            t.setStroke(palette::primary(), 2.0);
            t.beginPath(); t.moveTo(cx, cy); t.lineTo(cx + 7.0 * std::cos(a), cy + 7.0 * std::sin(a)); t.strokePath();
            caps(t, tr(kKnobLabels[k]), cx, r.y + 36.0, palette::mutedForeground(), true);
            const std::string v = valueText(prm, live(prm));
            text(t, v, cx - 0.5 * t.measureText(v, 9.5, font::mono()), r.y + 47.0, 9.5, font::mono(), palette::foreground());
        }
        // the side chain's high-pass: dim while the side chain is off
        {
            const Rect r = scRect();
            const double hv = std::max(mHover.amount(kHoverSc), mHeld == "schp" ? 1.0 : 0.0), a = mSc.value();
            if (hv > 0.001) drawRoundedRect(t, r, radius::control(), Paint::filled(palette::whiteAlpha(0.07 * hv)));
            caps(t, tr(N_("SC high-pass")), r.x + 4.0, r.y + 0.5 * r.h, fade(palette::mutedForeground(), a));
            const std::string v = valueText("schp", live("schp"));
            text(t, v, r.right() - 4.0 - t.measureText(v, 10.0, font::mono()), r.y + 0.5 * r.h, 10.0, font::mono(), fade(palette::foreground(), a));
        }
        // the switches: a segmented row, each lit or not
        drawRoundedRect(t, Rect{kPad, switchRect(0).y - 2.0, kWidth - 2.0 * kPad, 22.0}, radius::hairline(), Paint::filled(palette::segmentedBg()));
        for (int s = 0; s < kSwitches; ++s)
        {
            const Rect r = switchRect(s);
            const double lit = mSwitch[(size_t)s].value(), hv = mHover.amount(kHoverSwitch + s);
            if (lit > 0.001) drawRoundedRect(t, r, radius::hairline(), Paint::filled(fade(palette::secondary(), lit)));
            if (hv > 0.001) drawRoundedRect(t, r, radius::hairline(), Paint::filled(palette::whiteAlpha(0.07 * hv * (1.0 - lit))));
            const std::string w = tr(kSwitchLabels[s]);
            text(t, w, r.x + 0.5 * (r.w - t.measureText(w, 9.5, font::sans())), r.y + 0.5 * r.h, 9.5, font::sans(),
                 lerpColor(palette::mutedForeground(), palette::foreground(), lit));
        }
    }
}
}
