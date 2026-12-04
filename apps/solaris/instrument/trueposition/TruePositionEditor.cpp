#include "TruePositionEditor.h"
#include "../../../interstellar/app/widgets/TextFit.h"
#include "../../../../core/DigitalSignalProcessing/src/device/Device.h" // the parameters' ranges and tapers: the registry's own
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
        // the original editor's geometry (PluginEditor.cpp): 1000 × 340, a gap of 15 between its cards, 5 px corners
        constexpr double kGap = 15.0;
        constexpr double kCorner = 5.0;
        constexpr double kStroke = 3.0;       // XyzPad's mThickness
        constexpr double kThumb = 20.0;       // XyzPad's thumbWidth
        constexpr double kSliderH = 25.0;     // its sliderHeight
        // XyzPad's zRatio: how much of the room's depth shows as the oblique axis
        const double kZRatio = (1.0 / std::sqrt(2.0)) / (1.0 / std::sqrt(2.0) + 2.0);
        // JUCE's rotary defaults: 1.2π … 2.8π, from twelve o'clock, clockwise
        constexpr double kArcFrom = 1.2 * kPi, kArcTo = 2.8 * kPi;
        constexpr double kTurnPx = 200.0;     // a drag this far is a knob's whole turn (Ctrl: 5× finer)
        // hover ids
        enum { kHoverPad = 0, kHoverSize = 1, kHoverKnob = 4, kHoverKeep = 10 };

        const char *const kKnobParams[TruePositionEditor::kKnobs] = {"mix.dry", "mix.wet", "reverb.mix", "reverb.decay", "cut.low", "cut.high"};
        const char *const kKnobLabels[TruePositionEditor::kKnobs] = {N_("dry"), N_("wet"), N_("reverb"), N_("decay"), N_("Low cut"), N_("High cut")};
        const int kKnobColour[TruePositionEditor::kKnobs] = {0, 1, 2, 3, 3, 3};
        const char *const kSourceParams[3] = {"source.x", "source.y", "source.z"};
        const char *const kRoomParams[3] = {"room.x", "room.y", "room.z"};

        Color brighter(Color c, double k) // JUCE's Colour::brighter, as its editor used it
        {
            const double f = 1.0 / (1.0 + k);
            c.r = 1.0 - (1.0 - c.r) * f;
            c.g = 1.0 - (1.0 - c.g) * f;
            c.b = 1.0 - (1.0 - c.b) * f;
            return c;
        }
        Color darker(Color c, double k)
        {
            const double f = 1.0 / (1.0 + k);
            c.r *= f; c.g *= f; c.b *= f;
            return c;
        }
        void line(IRenderTarget &t, Point a, Point b, const Color &c, double w)
        {
            t.setStroke(c, w);
            t.beginPath(); t.moveTo(a.x, a.y); t.lineTo(b.x, b.y); t.strokePath();
        }
        /** XyzPad's drawDashedLine: dashes and gaps of four strokes. */
        void dashed(IRenderTarget &t, Point a, Point b, const Color &c, double w)
        {
            const double len = std::hypot(b.x - a.x, b.y - a.y), dash = 4.0 * w;
            if (len <= 0.0) return;
            const double ux = (b.x - a.x) / len, uy = (b.y - a.y) / len;
            t.setStroke(c, w);
            t.beginPath();
            for (double s = 0.0; s < len; s += 2.0 * dash)
            {
                const double e = std::min(len, s + dash);
                t.moveTo(a.x + ux * s, a.y + uy * s);
                t.lineTo(a.x + ux * e, a.y + uy * e);
            }
            t.strokePath();
        }
        void arc(IRenderTarget &t, double cx, double cy, double r, double from, double to, const Color &c, double w)
        {
            if (std::fabs(to - from) < 1e-4) return;
            const int n = std::max(2, (int)std::ceil(std::fabs(to - from) / (kPi / 48.0)));
            t.setStroke(c, w);
            t.beginPath();
            for (int k = 0; k <= n; ++k)
            {
                const double a = from + (to - from) * k / n - 0.5 * kPi; // from twelve o'clock
                if (k == 0) t.moveTo(cx + r * std::cos(a), cy + r * std::sin(a));
                else t.lineTo(cx + r * std::cos(a), cy + r * std::sin(a));
            }
            t.strokePath();
            // rounded ends: a disc at each (PathStrokeType::rounded)
            for (double a : {from - 0.5 * kPi, to - 0.5 * kPi}) drawCircle(t, cx + r * std::cos(a), cy + r * std::sin(a), 0.5 * w, Paint::filled(c));
        }
        void centred(IRenderTarget &t, const std::string &s, double cx, double cy, double px, const char *font, const Color &c)
        {
            t.setFill(c);
            t.drawText(s, cx - 0.5 * t.measureText(s, px, font), textfit::baseline(cy, px), px, font);
        }
        // the cards, as the original laid them out
        Rect padCard() { return Rect{5.0, 7.5, 323.0, 323.0}; }
        Rect sizeCard() { return Rect{343.0, 7.5, 649.0, 196.0}; }
        Rect mixCard() { return Rect{343.0, 218.5, 190.0, 114.0}; }
        Rect reverbCard() { return Rect{548.0, 218.5, 260.0, 114.0}; }
        Rect cutCard() { return Rect{823.0, 218.5, 169.0, 114.0}; }
    }

    const char *TruePositionEditor::knobParam(int k) { return k >= 0 && k < kKnobs ? kKnobParams[k] : ""; }

    TruePositionEditor::TruePositionEditor(PositionAccess &access) : mAccess(access)
    {
        width.set(kWidth);
        height.set(kHeight);
        for (const char *p : kSourceParams) mShown[p];
        for (const char *p : kRoomParams) mShown[p];
        for (const char *p : kKnobParams) mShown[p];
    }

    const ParamSpec *TruePositionEditor::spec(const std::string &param) const
    {
        static const DeviceType *t = DeviceRegistry::find("trueposition");
        if (!t) return nullptr;
        const int i = t->paramIndex(param);
        return i >= 0 ? &t->params[(size_t)i] : nullptr;
    }
    double TruePositionEditor::norm(const std::string &param, double v) const
    {
        const ParamSpec *s = spec(param);
        return s ? normalizedFromValue(*s, v) : 0.0;
    }
    double TruePositionEditor::denorm(const std::string &param, double n) const
    {
        const ParamSpec *s = spec(param);
        return s ? valueFromNormalized(*s, std::clamp(n, 0.0, 1.0)) : 0.0;
    }
    double TruePositionEditor::live(const std::string &param) const
    {
        const auto h = mHand.find(param);
        if (h != mHand.end()) return h->second;
        const auto it = mShown.find(param);
        return it == mShown.end() ? mAccess.value(param) : it->second.v.value();
    }
    double TruePositionEditor::shown(const std::string &param) const { return live(param); }

    void TruePositionEditor::advance(double nowMs)
    {
        Segment::advance(nowMs);
        mNowMs = nowMs;
        // every value drawn eases toward what the host holds (a preset, undo, automation); the first placement is set
        for (auto &kv : mShown)
        {
            Shown &s = kv.second;
            const double want = mAccess.value(kv.first);
            if (!s.placed) { s.v.set(want); s.goal = want; s.placed = true; }
            else if (want != s.goal)
            {
                if (mHand.count(kv.first)) s.v.set(want); // the hand's: it is already drawn there
                else s.v.animateTo(want, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs);
                s.goal = want;
            }
            s.v.update(nowMs);
        }
        const double keep = mAccess.value("keepgain") >= 0.5 ? 1.0 : 0.0;
        if (mKeepGoal < 0.0) { mKeep.set(keep); mKeepGoal = keep; }
        else if (keep != mKeepGoal) { mKeep.animateTo(keep, motion::kHoverMs, Easing::EaseOutCubic, nowMs); mKeepGoal = keep; }
        mKeep.update(nowMs);
        mHover.advance(nowMs);
    }

    // ── geometry ────────────────────────────────────────────────────────────────────────────

    Rect TruePositionEditor::padRect() const
    {
        const Rect c = padCard();
        return Rect{c.x + 0.5 * kGap, c.y + kGap, c.w - kGap, c.h - 2.0 * kGap - 8.0}; // the hint's line under it
    }

    void TruePositionEditor::cubeDims(double d[3], double &x0, double &y0) const
    {
        // XyzPad::updateView: the room's three lengths, scaled to fill the pad — the depth drawn as an oblique axis of
        // zRatio of its length; the front face's top-left corner (x0, y0)
        const Rect p = padRect();
        const double bx = live("room.x"), by = live("room.y"), bz = live("room.z");
        if ((bx + bz * kZRatio) / p.w > (by + bz * kZRatio) / p.h)
        {
            const double k = p.w / (bx + bz * kZRatio);
            d[0] = bx * k; d[1] = by * k; d[2] = p.w - d[0];
        }
        else
        {
            const double k = p.h / (by + bz * kZRatio);
            d[0] = bx * k; d[1] = by * k; d[2] = p.h - d[1];
        }
        x0 = p.x + (p.w - (d[0] + d[2])) * 0.5;
        y0 = p.y + (p.h - (d[1] + d[2])) * 0.5 + d[2];
    }

    Point TruePositionEditor::project(double x, double y, double z) const
    {
        // XyzPad::valueToCoordinate: +z goes back — up and to the right by the oblique axis
        double d[3], x0, y0;
        cubeDims(d, x0, y0);
        const double zt = d[2] * (z + 1.0) * 0.5;
        return Point{zt + x0 + (x + 1.0) * 0.5 * d[0], (y0 + d[1]) - (y + 1.0) * 0.5 * d[1] - zt};
    }
    Point TruePositionEditor::sourcePoint() const { return project(live("source.x"), live("source.y"), live("source.z")); }
    Point TruePositionEditor::listenerPoint() const { return project(0.0, 0.0, 0.0); }

    Rect TruePositionEditor::sizeRect(int axis) const
    {
        const Rect c = sizeCard();
        const double rowH = (c.h - 2.0 * 10.0) / 3.0;
        return Rect{c.x + kGap, c.y + 10.0 + axis * rowH + 0.62 * rowH - 0.5 * kSliderH, c.w - 2.0 * kGap, kSliderH};
    }
    Rect TruePositionEditor::sizeThumb(int axis) const
    {
        const Rect r = sizeRect(axis);
        const double v = norm(kRoomParams[axis], live(kRoomParams[axis]));
        return Rect{r.x + v * (r.w - r.h), r.y, r.h, r.h};
    }
    Rect TruePositionEditor::knobRect(int k) const
    {
        const Rect c = k < 2 ? mixCard() : k < 4 ? reverbCard() : cutCard();
        const int i = k % 2;
        const double d = 72.0;
        const double left = k < 2 ? c.x + 15.0 : k < 4 ? c.x + 12.0 : c.x + 9.0;
        const double step = k < 2 ? 88.0 : k < 4 ? 84.0 : 80.0;
        return Rect{left + i * step, c.y + 10.0, d, d};
    }
    Rect TruePositionEditor::keepGainRect() const
    {
        const Rect c = reverbCard();
        return Rect{c.right() - 92.0, c.y + 48.0, 84.0, 26.0};
    }

    // ── the hand ────────────────────────────────────────────────────────────────────────────

    bool TruePositionEditor::handleGesture(const Gesture &g, const Point &local)
    {
        switch (g.type)
        {
        case Gesture::Type::Move:
        {
            int h = -1;
            if (padRect().contains(local)) h = kHoverPad;
            for (int a = 0; a < 3; ++a)
                if (sizeRect(a).contains(local)) h = kHoverSize + a;
            for (int k = 0; k < kKnobs; ++k)
                if (knobRect(k).contains(local)) h = kHoverKnob + k;
            if (keepGainRect().contains(local)) h = kHoverKeep;
            mHover.setHovered(h);
            return true;
        }
        case Gesture::Type::Down:
        {
            mHold = Hold::None;
            mHeld = -1;
            mLast = local;
            if (padRect().contains(local)) { mHold = Hold::Pad; return true; }
            for (int a = 0; a < 3; ++a)
                if (sizeRect(a).contains(local))
                {
                    // the thumb taken where it was grabbed (it never jumps); the track elsewhere: the thumb comes there
                    const Rect r = sizeRect(a), th = sizeThumb(a);
                    mHold = Hold::Size;
                    mHeld = a;
                    mGrab = th.contains(local) ? local.x - (th.x + 0.5 * th.w) : 0.0;
                    const double n = (local.x - mGrab - r.x - 0.5 * r.h) / std::max(1.0, r.w - r.h);
                    const double v = denorm(kRoomParams[a], n);
                    mHand[kRoomParams[a]] = v;
                    mAccess.set({{kRoomParams[a], v}});
                    return true;
                }
            for (int k = 0; k < kKnobs; ++k)
                if (knobRect(k).contains(local))
                {
                    mHold = Hold::Knob;
                    mHeld = k;
                    mPressValue = norm(kKnobParams[k], live(kKnobParams[k]));
                    return true;
                }
            return true;
        }
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
        {
            const double dx = local.x - mLast.x, dy = local.y - mLast.y;
            const double fine = g.ctrl ? 0.2 : 1.0;
            if (mHold == Hold::Pad)
            {
                // XyzPad::mouseDrag: the pointer's travel over the cube's face — Shift moves back and front instead
                double d[3], x0, y0;
                cubeDims(d, x0, y0);
                double v[3] = {live("source.x"), live("source.y"), live("source.z")};
                if (g.shift) v[2] += dx / std::max(1.0, d[0]) - dy / std::max(1.0, d[1]);
                else
                {
                    v[0] += 2.0 * dx / std::max(1.0, d[0]);
                    v[1] -= 2.0 * dy / std::max(1.0, d[1]);
                }
                std::vector<std::pair<std::string, double>> set;
                for (int a = 0; a < 3; ++a)
                {
                    v[a] = std::clamp(v[a], -1.0, 1.0);
                    if (v[a] != live(kSourceParams[a])) set.push_back({kSourceParams[a], v[a]});
                    mHand[kSourceParams[a]] = v[a];
                }
                if (!set.empty()) mAccess.set(set);
            }
            else if (mHold == Hold::Size)
            {
                const Rect r = sizeRect(mHeld);
                const std::string p = kRoomParams[mHeld];
                const double n = fine < 1.0 ? norm(p, live(p)) + fine * dx / std::max(1.0, r.w - r.h)
                                            : (local.x - mGrab - r.x - 0.5 * r.h) / std::max(1.0, r.w - r.h);
                const double v = denorm(p, n);
                if (v != live(p)) { mHand[p] = v; mAccess.set({{p, v}}); }
            }
            else if (mHold == Hold::Knob)
            {
                // RotaryHorizontalVerticalDrag: up or right turns it up
                const std::string p = kKnobParams[mHeld];
                mPressValue = std::clamp(mPressValue + fine * (dx - dy) / kTurnPx, 0.0, 1.0);
                const double v = denorm(p, mPressValue);
                if (v != live(p)) { mHand[p] = v; mAccess.set({{p, v}}); }
            }
            mLast = local;
            return true;
        }
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            mHold = Hold::None;
            mHeld = -1;
            mHand.clear(); // let go: what the host holds is drawn — where the hand left it
            return true;
        case Gesture::Type::Click:
        case Gesture::Type::DoubleClick:
        {
            if (keepGainRect().contains(local))
            {
                mAccess.set({{"keepgain", mAccess.value("keepgain") >= 0.5 ? 0.0 : 1.0}});
                return true;
            }
            for (int k = 0; k < kKnobs; ++k)
                if (knobRect(k).contains(local) && g.type == Gesture::Type::DoubleClick)
                    if (const ParamSpec *s = spec(kKnobParams[k])) mAccess.set({{kKnobParams[k], s->def}}); // its default
            return true;
        }
        default:
            return Segment::handleGesture(g, local);
        }
    }

    // ── the picture ─────────────────────────────────────────────────────────────────────────

    void TruePositionEditor::onPaint(IRenderTarget &t) const
    {
        drawRoundedRect(t, Rect{0, 0, width.value(), height.value()}, 0.0, Paint::filled(gyrus::background()));
        for (const Rect &c : {padCard(), sizeCard(), mixCard(), reverbCard(), cutCard()})
            drawRoundedRect(t, c, kCorner, Paint::filled(gyrus::card()));
        paintPad(t);
        for (int a = 0; a < 3; ++a) paintSize(t, a);
        for (int k = 0; k < kKnobs; ++k) paintKnob(t, k);
        // decay's milliseconds, on the original's two-segment leader
        {
            const Rect k = knobRect(Decay);
            const Point a{k.right() - 6.0, k.y + 22.0}, b{k.right() + 6.0, k.y + 10.0}, c{k.right() + 16.0, k.y + 10.0};
            line(t, a, b, gyrus::white(), 2.0);
            line(t, b, c, gyrus::white(), 2.0);
            char ms[32];
            std::snprintf(ms, sizeof ms, "%.0fms", live("reverb.decay"));
            t.setFill(gyrus::white());
            t.drawText(ms, c.x + 4.0, textfit::baseline(c.y, 13.0), 13.0, font::sansSemiBold());
        }
        // Keep gain: the words, orange when on (ToggleButtonText)
        {
            const Rect r = keepGainRect();
            const double on = mKeep.value(), hv = mHover.amount(kHoverKeep);
            const Color off = lerpColor(gyrus::a(gyrus::white(), 0.45), gyrus::a(gyrus::white(), 0.7), hv);
            centred(t, tr("Keep gain"), r.x + 0.5 * r.w, r.y + 0.5 * r.h, 13.0, font::sansSemiBold(), lerpColor(off, brighter(gyrus::axis(2), 0.1), on));
        }
    }

    void TruePositionEditor::paintBoxIcon(IRenderTarget &t, const Rect &r, int axis, double size) const
    {
        // BoxIcon: a small oblique box, half a unit each way and `size` along its axis
        double s[3] = {0.5, 0.5, 0.5};
        s[axis] = size;
        const double k = r.h / (1.0 + 0.5);
        const double w = s[0] * k, h = s[1] * k, dz = s[2] * k * 0.5;
        const double x = r.x + (r.w - (w + dz)) * 0.5, y = r.y + (r.h - (h + dz)) * 0.5 + dz;
        const Color c = gyrus::a(gyrus::white(), 0.55);
        t.setStroke(c, 1.2);
        t.beginPath();
        t.moveTo(x, y); t.lineTo(x + w, y); t.lineTo(x + w, y + h); t.lineTo(x, y + h); t.closePath();
        t.moveTo(x, y); t.lineTo(x + dz, y - dz); t.lineTo(x + w + dz, y - dz); t.lineTo(x + w, y);
        t.moveTo(x + w + dz, y - dz); t.lineTo(x + w + dz, y + h - dz); t.lineTo(x + w, y + h);
        t.strokePath();
    }

    void TruePositionEditor::paintPad(IRenderTarget &t) const
    {
        double d[3], x0, y0;
        cubeDims(d, x0, y0);
        const Color border = darker(gyrus::white(), 0.1), front = brighter(border, 0.1);
        const Point bl{x0, y0 + d[1]}, tl{x0, y0}, tp{x0 + d[0], y0}, br{x0 + d[0], y0 + d[1]};
        const Point o{d[2], -d[2]};
        auto off = [&](Point p) { return Point{p.x + o.x, p.y + o.y}; };
        // the back face: its far edges solid, its near ones (bottom, left) dashed — they are behind; the depth edges
        // likewise: the bottom-right solid, the bottom-left dashed
        line(t, off(tl), off(tp), border, kStroke);
        line(t, off(tp), off(br), border, kStroke);
        dashed(t, off(bl), off(tl), border, kStroke);
        dashed(t, off(br), off(bl), border, kStroke);
        line(t, br, off(br), border, kStroke);
        dashed(t, bl, off(bl), border, kStroke);
        // the guide lines: from the source to each wall's plane, thin
        const double sx = live("source.x"), sy = live("source.y"), sz = live("source.z");
        const Point s = project(sx, sy, sz);
        for (const Point &w : {project(sx, sy, -1), project(sx, sy, 1), project(-1, sy, sz), project(1, sy, sz), project(sx, -1, sz), project(sx, 1, sz)})
            line(t, s, w, border, 0.5 * kStroke);
        // the z axis's colour, a third of the way back from the near corner
        line(t, Point{bl.x + 0.75, bl.y - 0.75}, Point{bl.x + 0.75 + d[2] / 3.0, bl.y - 0.75 - d[2] / 3.0}, gyrus::axis(2), kStroke);
        // the two dots — the nearer over the farther; the source glows a little when the pad is hovered or held
        const Point l = listenerPoint();
        const double lit = std::max(mHover.amount(kHoverPad), mHold == Hold::Pad ? 1.0 : 0.0);
        auto drawSource = [&] {
            if (lit > 0.001) drawCircle(t, s.x, s.y, 0.5 * kThumb + 5.0, Paint::filled(gyrus::a(Color{1, 1, 1, 1}, 0.12 * lit)));
            drawCircle(t, s.x, s.y, 0.5 * kThumb, Paint::filled(Color{1, 1, 1, 1}));
        };
        auto drawListener = [&] { drawCircle(t, l.x, l.y, 0.5 * kThumb, Paint::filled(gyrus::axis(0))); };
        if (sz > 0.0) { drawSource(); drawListener(); }
        else { drawListener(); drawSource(); }
        // the front face, over the dots
        line(t, bl, tl, front, kStroke);
        line(t, tl, tp, front, kStroke);
        line(t, tp, br, front, kStroke);
        line(t, br, bl, front, kStroke);
        line(t, tl, off(tl), front, kStroke);
        line(t, tp, off(tp), front, kStroke);
        // x and y's colours along the near corner's edges
        line(t, Point{bl.x, bl.y - 0.75}, Point{bl.x + d[0] / 3.0, bl.y - 0.75}, gyrus::axis(0), kStroke);
        line(t, Point{bl.x + 0.75, bl.y}, Point{bl.x + 0.75, bl.y - d[1] / 3.0}, gyrus::axis(1), kStroke);
        // its tooltip, said where it is wanted
        const Rect c = padCard();
        t.setFill(gyrus::a(gyrus::white(), 0.35 + 0.35 * mHover.amount(kHoverPad)));
        const std::string hint = tr("Shift: front / back");
        t.drawText(hint, c.right() - 8.0 - t.measureText(hint, 10.0, font::sans()), c.bottom() - 6.0, 10.0, font::sans());
    }

    void TruePositionEditor::paintSize(IRenderTarget &t, int a) const
    {
        const Rect r = sizeRect(a), th = sizeThumb(a);
        const Color axis = gyrus::axis(a), track = darker(axis, 0.2);
        // the metres, over the track, in its colour
        char m[32];
        std::snprintf(m, sizeof m, "%.2fm", live(kRoomParams[a]));
        centred(t, m, r.x + 0.5 * r.w, r.y - 13.0, 13.0, font::sansSemiBold(), brighter(axis, 0.2));
        // a box at each end: thin on its axis, then long
        paintBoxIcon(t, Rect{r.x, r.y - 25.0, 20.0, 20.0}, a, 0.2);
        paintBoxIcon(t, Rect{r.right() - 20.0, r.y - 25.0, 20.0, 20.0}, a, 1.0);
        // CleanSlider: a pill outline, its fill to the thumb, the thumb a disc
        const double hv = mHover.amount(kHoverSize + a);
        const Rect pill{r.x + 1.0, r.y + 1.0, r.w - 2.0, r.h - 2.0};
        drawRoundedRect(t, pill, radius::pill(), Paint::stroked(track, 2.0));
        drawRoundedRect(t, Rect{pill.x, pill.y, th.right() - pill.x, pill.h}, radius::pill(), Paint::filled(track));
        drawCircle(t, th.x + 0.5 * th.w, th.y + 0.5 * th.h, 0.5 * th.h + 1.5 * hv, Paint::filled(axis));
    }

    void TruePositionEditor::paintKnob(IRenderTarget &t, int k) const
    {
        // LookAndFeelOfTruePosition::drawRotarySlider: the bounds less 10, an unlit arc, the lit arc in white, a needle
        const Rect b = knobRect(k);
        const double cx = b.x + 0.5 * b.w, cy = b.y + 0.5 * b.h;
        const double radius = 0.5 * std::min(b.w, b.h) - 10.0;
        const double lw = std::min(8.0, radius * 0.5), ar = radius - 0.5 * lw;
        const double v = norm(kKnobParams[k], live(kKnobParams[k]));
        const double to = kArcFrom + v * (kArcTo - kArcFrom);
        const double hv = std::max(mHover.amount(kHoverKnob + k), mHold == Hold::Knob && mHeld == k ? 1.0 : 0.0);
        arc(t, cx, cy, ar, kArcFrom, kArcTo, lerpColor(gyrus::knobTrack(), brighter(gyrus::knobTrack(), 0.25), hv), lw);
        arc(t, cx, cy, ar, kArcFrom, to, gyrus::white(), lw);
        const double tr = ar - lw;
        line(t, Point{cx, cy}, Point{cx + tr * std::cos(to - 0.5 * kPi), cy + tr * std::sin(to - 0.5 * kPi)}, gyrus::axis(kKnobColour[k]), 0.5 * lw);
        // its name under it, bold; its value under that while the hand is near
        centred(t, ::arstro::solaris_ui::tr(kKnobLabels[k]), cx, b.bottom() + 9.0, 13.0, font::sansSemiBold(), gyrus::white());
        if (hv > 0.001)
        {
            char s[32];
            const double x = live(kKnobParams[k]);
            if (k == Decay) std::snprintf(s, sizeof s, "%.0f ms", x);
            else if (k >= LowCut) std::snprintf(s, sizeof s, x >= 1000.0 ? "%.1f kHz" : "%.0f Hz", x >= 1000.0 ? x / 1000.0 : x);
            else std::snprintf(s, sizeof s, "%.0f %%", 100.0 * x);
            centred(t, s, cx, b.bottom() + 24.0, 10.0, font::mono(), gyrus::a(gyrus::white(), 0.7 * hv));
        }
    }
}
}
