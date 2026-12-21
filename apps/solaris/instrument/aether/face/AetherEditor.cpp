#include "AetherEditor.h"
#include "../../../../interstellar/app/widgets/TextFit.h"
#include "../dsp/Aether.h"  // the delay each mode costs: the engine's own number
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
        constexpr double kBarH = 34.0, kTilesH = 112.0, kHeadH = 36.0;
        constexpr double kBodyY = kBarH + kTilesH + kHeadH, kPad = 10.0;
        constexpr double kTileW = 80.0, kTileH = 96.0, kTileGap = 6.0;
        constexpr double kPictureW = 260.0, kFaderW = 74.0, kGroupGap = 8.0;
        constexpr double kTurnPx = 200.0; // a knob: a drag this far is its whole range (Shift: 5× finer)
        constexpr double kArcFrom = 0.75 * kPi, kArcTo = 2.25 * kPi;
        constexpr double kSendMs = 33.0, kHistoryMs = 50.0;
        constexpr double kFloorDb = -80.0;

        const char *const kLabels[AetherEditor::kModules] = {N_("Gate"), N_("Tune"), N_("De-ess"), N_("EQ"), N_("Compress"), N_("Warmth"),
                                                              N_("Chorus"), N_("Harmony"), N_("Delay"), N_("Reverb"), N_("Output")};
        const bool kBuilt[AetherEditor::kModules] = {true, false, false, false, false, false, false, false, false, false, false};
        const bool kSend[AetherEditor::kModules] = {false, false, false, false, false, false, true, true, true, true, false};
        const char *const kAll[] = {"mode", "gate.on", "gate.amount", "gate.threshold", "gate.range", "gate.attack", "gate.hold", "gate.release", "gate.lookahead"};

        Color fade(Color c, double a) { c.a *= a; return c; }
        void text(IRenderTarget &t, const std::string &s, double x, double cy, double px, const char *font, const Color &c, double track = 0.0)
        {
            t.setFill(c);
            t.drawText(s, x, textfit::baseline(cy, px), px, font, track);
        }
        void centred(IRenderTarget &t, const std::string &s, double cx, double cy, double px, const char *font, const Color &c)
        {
            text(t, s, cx - 0.5 * t.measureText(s, px, font), cy, px, font, c);
        }
        void caps(IRenderTarget &t, const std::string &s, double x, double cy, const Color &c, int align = 0, double px = 8.0)
        {
            std::string up = s;
            for (char &ch : up) ch = (char)std::toupper((unsigned char)ch);
            const double track = 0.13 * px;
            const double w = t.measureText(up, px, font::sansSemiBold(), track);
            text(t, up, align == 0 ? x : align == 1 ? x - 0.5 * w : x - w, cy, px, font::sansSemiBold(), c, track);
        }
        std::string valueText(const std::string &p, double v)
        {
            char s[32];
            if (p == "gate.amount") std::snprintf(s, sizeof s, "%.0f %%", v * 100.0);
            else if (p == "gate.attack" || p == "gate.hold" || p == "gate.release" || p == "gate.lookahead")
                std::snprintf(s, sizeof s, v < 10.0 ? "%.1f ms" : "%.0f ms", v);
            else std::snprintf(s, sizeof s, "%s%.1f dB", v < -0.04 ? "\xE2\x88\x92" : v > 0.04 ? "+" : "", std::fabs(v));
            return s;
        }
        /** A phrase to show when there is nothing to read: two sung lines and the room between them, dB. */
        double examplePhrase(int i, int n)
        {
            const double x = (double)i / std::max(1, n - 1);
            const double a = std::exp(-std::pow((x - 0.24) / 0.13, 2.0)), b = std::exp(-std::pow((x - 0.74) / 0.11, 2.0));
            const double ripple = 3.0 * std::sin(i * 1.9) + 2.0 * std::sin(i * 0.7);
            return -62.0 + 48.0 * std::max(a, b) + ripple;
        }
        void arc(IRenderTarget &t, double cx, double cy, double rad, double a0, double a1, const Color &c, double w)
        {
            if (a1 - a0 < 1e-4) return;
            const int n = std::max(2, (int)std::ceil((a1 - a0) / (kPi / 36.0)));
            t.setStroke(c, w);
            t.beginPath();
            for (int i = 0; i <= n; ++i)
            {
                const double a = a0 + (a1 - a0) * i / n;
                if (i == 0) t.moveTo(cx + rad * std::cos(a), cy + rad * std::sin(a));
                else t.lineTo(cx + rad * std::cos(a), cy + rad * std::sin(a));
            }
            t.strokePath();
        }
        double knobRadius(int size) { return size == 2 ? 40.0 : size == 1 ? 26.0 : 16.0; }
        Rect sliderTrack(const Rect &r) { return Rect{r.x + 2.0, r.y + 30.0, r.w - 4.0, 4.0}; }
        Rect faderTrack(const Rect &r) { return Rect{r.x + 0.5 * r.w - 2.0, r.y + 34.0, 4.0, r.h - 34.0 - 34.0}; }
    }

    bool AetherEditor::built(int module) { return module >= 0 && module < kModules && kBuilt[module]; }
    const char *AetherEditor::moduleLabel(int module) { return kLabels[std::clamp(module, 0, kModules - 1)]; }

    AetherEditor::AetherEditor(AetherAccess &access) : mAccess(access)
    {
        width.set(kWidth);
        height.set(kHeight);
        for (const char *p : kAll) mShown[p];
        layout();
    }

    const ParamSpec *AetherEditor::spec(const std::string &param) const
    {
        static const DeviceType *t = DeviceRegistry::find("aether");
        if (!t) return nullptr;
        const int i = t->paramIndex(param);
        return i >= 0 ? &t->params[(size_t)i] : nullptr;
    }
    double AetherEditor::norm(const std::string &param, double v) const
    {
        const ParamSpec *s = spec(param);
        return s ? normalizedFromValue(*s, v) : 0.0;
    }
    double AetherEditor::denorm(const std::string &param, double n) const
    {
        const ParamSpec *s = spec(param);
        return s ? valueFromNormalized(*s, std::clamp(n, 0.0, 1.0)) : 0.0;
    }
    double AetherEditor::live(const std::string &param) const
    {
        const auto h = mHand.find(param);
        if (h != mHand.end()) return h->second;
        const auto it = mShown.find(param);
        return it == mShown.end() || !it->second.placed ? mAccess.value(param) : it->second.v.value();
    }
    double AetherEditor::shown(const std::string &param) const { return live(param); }
    std::string AetherEditor::latencyText() const
    {
        char s[32];
        std::snprintf(s, sizeof s, "%.0f ms", Aether::latencyMs(mAccess.value("mode") >= 0.5));
        return s;
    }

    // ── geometry: ONE list, read by the painting and by the gestures ──
    Rect AetherEditor::modeRect(int which) const { return Rect{96.0 + which * 78.0, 7.0, 76.0, 20.0}; }
    Rect AetherEditor::tileRect(int m) const { return Rect{kPad + m * (kTileW + kTileGap), kBarH + 8.0, kTileW, kTileH}; }
    Rect AetherEditor::powerRect() const { return Rect{118.0, kBarH + kTilesH + 9.0, 32.0, 18.0}; }
    Rect AetherEditor::pictureRect() const { return Rect{kPad + 12.0, kBodyY + 4.0 + 12.0, kPictureW - 24.0, 250.0 - 12.0 - 24.0}; }
    Rect AetherEditor::controlRect(const std::string &param) const
    {
        for (const Hit &h : mHits)
            if (h.param == param && (h.kind == Kind::Knob || h.kind == Kind::Slider || h.kind == Kind::Fader)) return h.rect;
        return Rect{0, 0, 0, 0};
    }
    void AetherEditor::layout()
    {
        mHits.clear();
        for (int i = 0; i < 2; ++i) mHits.push_back(Hit{Kind::Mode, modeRect(i), "mode", i, 0, i == 0 ? N_("Realtime") : N_("Full"), false});
        for (int m = 0; m < kModules; ++m) mHits.push_back(Hit{Kind::Tile, tileRect(m), std::string(), m, 0, kLabels[m], false});
        // the chosen module's panel — the Gate (design-options-4.html LAY.gate): "Opens at" 1.1, "Envelope" 1.9, its Amount
        const double y = kBodyY + 4.0, h = 250.0 - 12.0;
        const double x0 = kPad + kPictureW + kGroupGap, x1 = kWidth - kPad - kFaderW - kGroupGap;
        const double w1 = std::floor((x1 - x0 - kGroupGap) * 1.1 / 3.0), w2 = x1 - x0 - kGroupGap - w1;
        const Rect g1{x0, y, w1, h}, g2{x0 + w1 + kGroupGap, y, w2, h}, gf{kWidth - kPad - kFaderW, y, kFaderW, h};
        mHits.push_back(Hit{Kind::Power, powerRect(), "gate.on", 0, 0, "", false});
        mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 8.0, g1.y + 26.0, g1.w - 16.0, 140.0}, "gate.threshold", 0, 2, N_("Threshold"), false});
        mHits.push_back(Hit{Kind::Slider, Rect{g1.x + 14.0, g1.y + 178.0, g1.w - 28.0, 48.0}, "gate.lookahead", 0, 0, N_("Look-ahead"), true});
        const char *const knobs[3] = {"gate.attack", "gate.hold", "gate.release"};
        const char *const names[3] = {N_("Attack"), N_("Hold"), N_("Release")};
        const double kw = (g2.w - 16.0) / 3.0;
        for (int i = 0; i < 3; ++i) mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0 + i * kw, g2.y + 26.0, kw, 140.0}, knobs[i], 0, 1, names[i], false});
        mHits.push_back(Hit{Kind::Slider, Rect{g2.x + 14.0, g2.y + 178.0, g2.w - 28.0, 48.0}, "gate.range", 0, 0, N_("Range"), false});
        mHits.push_back(Hit{Kind::Fader, gf, "gate.amount", 0, 0, N_("Amount"), false});
    }
    int AetherEditor::hitAt(const Point &p) const
    {
        for (int i = (int)mHits.size() - 1; i >= 0; --i)
            if (mHits[(size_t)i].rect.contains(p)) return i;
        return -1;
    }
    bool AetherEditor::locked(const Hit &h) const { return h.fullOnly && mAccess.value("mode") < 0.5; }

    // ── state ──
    void AetherEditor::flush()
    {
        if (mQueue.empty()) return;
        std::vector<std::pair<std::string, double>> v(mQueue.begin(), mQueue.end());
        mQueue.clear();
        mLastSendMs = mNowMs;
        mAccess.set(v);
    }
    void AetherEditor::advance(double nowMs)
    {
        Segment::advance(nowMs);
        mNowMs = nowMs;
        if (!mQueue.empty() && nowMs - mLastSendMs >= kSendMs) flush(); // a drag's edits: the newest, once a frame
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
        const int mode = mAccess.value("mode") >= 0.5 ? 1 : 0, on = mAccess.value("gate.on") >= 0.5 ? 1 : 0;
        if (mode != mModeGoal)
        {
            if (!mPlaced) mMode.set(mode);
            else mMode.animateTo(mode, motion::kSlideMs, Easing::EaseOutCubic, nowMs);
            mModeGoal = mode;
        }
        if (on != mPowerGoal)
        {
            if (!mPlaced) mPower.set(on);
            else mPower.animateTo(on, motion::kSlideMs, Easing::EaseOutCubic, nowMs);
            mPowerGoal = on;
        }
        mMode.update(nowMs);
        mPower.update(nowMs);
        // the gate's readings, remembered every 50 ms; the picture slides between two of them
        double level = -120.0, gain = 0.0;
        // a stopped song's reading is exactly 0: nothing to read (a detector's own silence is −120)
        const bool has = mAccess.reading("gate.level", level) && mAccess.reading("gate.gain", gain) && level != 0.0;
        if (!has && nowMs - mLastHistoryMs > 1000.0) mHistory = 0; // long enough without one: back to the example
        if (has && nowMs - mLastHistoryMs >= kHistoryMs)
        {
            if (mHistory == kHistory)
            {
                std::copy(mLevel.begin() + 1, mLevel.end(), mLevel.begin());
                std::copy(mGain.begin() + 1, mGain.end(), mGain.begin());
                --mHistory;
            }
            mLevel[(size_t)mHistory] = (float)level;
            mGain[(size_t)mHistory] = (float)gain;
            ++mHistory;
            mLastHistoryMs = nowMs;
        }
        mHasReading = false;
        for (int i = 0; i < mHistory; ++i) mHasReading = mHasReading || mLevel[(size_t)i] > kFloorDb;
        mScroll = mHasReading ? std::clamp((nowMs - mLastHistoryMs) / kHistoryMs, 0.0, 1.0) : 0.0;
        mHover.advance(nowMs);
        mPlaced = true;
    }

    // ── gestures ──
    bool AetherEditor::handleGesture(const Gesture &g, const Point &local)
    {
        switch (g.type)
        {
        case Gesture::Type::Move:
        {
            const int h = hitAt(local);
            const bool dead = h >= 0 && ((mHits[(size_t)h].kind == Kind::Tile && !built(mHits[(size_t)h].index)) || locked(mHits[(size_t)h]));
            mHover.setHovered(dead ? -1 : h);
            return true;
        }
        case Gesture::Type::Down:
        {
            mHeld = -1;
            if (g.button != PointerButton::Left) return true; // the right button is the menu, never a drag
            const int h = hitAt(local);
            if (h >= 0)
            {
                const Hit &hit = mHits[(size_t)h];
                const bool drags = hit.kind == Kind::Knob || hit.kind == Kind::Slider || hit.kind == Kind::Fader;
                if (drags && !locked(hit)) { mHeld = h; mPressNorm = norm(hit.param, live(hit.param)); }
            }
            mLast = local;
            return true;
        }
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
        {
            if (mHeld < 0) return true;
            const Hit &hit = mHits[(size_t)mHeld];
            const double fine = g.shift ? 0.2 : 1.0, dx = local.x - mLast.x, dy = local.y - mLast.y;
            mLast = local;
            const double step = hit.kind == Kind::Knob ? (dx - dy) / kTurnPx : hit.kind == Kind::Slider ? dx / sliderTrack(hit.rect).w : -dy / faderTrack(hit.rect).h;
            mPressNorm = std::clamp(mPressNorm + fine * step, 0.0, 1.0);
            const double v = denorm(hit.param, mPressNorm);
            if (v != live(hit.param)) { mHand[hit.param] = v; mQueue[hit.param] = v; }
            return true;
        }
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            flush();
            for (const auto &kv : mHand) // where the pointer let go is where it stays: no ease back
            {
                Shown &s = mShown[kv.first];
                s.v.set(kv.second);
                s.goal = kv.second;
                s.placed = true;
            }
            mHeld = -1;
            mHand.clear();
            return true;
        case Gesture::Type::Click:
        case Gesture::Type::DoubleClick:
        {
            const int h = hitAt(local);
            if (h < 0) return true;
            const Hit &hit = mHits[(size_t)h];
            if (hit.kind == Kind::Mode) { if ((mAccess.value("mode") >= 0.5 ? 1 : 0) != hit.index) mAccess.set({{"mode", (double)hit.index}}); }
            else if (hit.kind == Kind::Tile) { if (built(hit.index)) mSelected = hit.index; }
            else if (hit.kind == Kind::Power) mAccess.set({{hit.param, mAccess.value(hit.param) >= 0.5 ? 0.0 : 1.0}});
            else if (g.type == Gesture::Type::DoubleClick && !locked(hit))
                if (const ParamSpec *s = spec(hit.param)) mAccess.set({{hit.param, s->def}}); // its default
            return true;
        }
        case Gesture::Type::RightClick:
        {
            const int h = hitAt(local);
            if (h >= 0 && !mHits[(size_t)h].param.empty()) mAccess.menu(mHits[(size_t)h].param, g.pos);
            return true;
        }
        default:
            return Segment::handleGesture(g, local);
        }
    }

    // ── painting ──
    void AetherEditor::paintGatePicture(IRenderTarget &t, const Rect &r, int bars, double alpha) const
    {
        const Color hue = aether::hue(Gate);
        const double thr = live("gate.threshold"), closed = live("gate.range") * live("gate.amount");
        auto Y = [&](double d) { return r.bottom() - std::clamp((d - kFloorDb) / -kFloorDb, 0.0, 1.0) * r.h; };
        const double bw = r.w / bars;
        for (int i = 0; i < bars; ++i)
        {
            double level, gain;
            if (mHasReading)
            {
                const int k = mHistory - bars + i;
                if (k < 0) continue;
                level = mLevel[(size_t)k];
                gain = mGain[(size_t)k];
            }
            else
            {
                level = examplePhrase(i, bars);
                gain = level >= thr ? 0.0 : closed;
            }
            // the picture slides one bar between two readings: the oldest fades out, the newest in
            const double edge = !mHasReading ? 1.0 : i == 0 ? 1.0 - mScroll : i == bars - 1 ? mScroll : 1.0;
            const double x = r.x + (i - (mHasReading ? mScroll : 0.0)) * bw;
            const double a = alpha * edge * (mHasReading ? 1.0 : 0.55);
            const double top = Y(level), out = Y(level + gain);
            if (gain < -0.5 && out - top > 0.5) // what the gate took: a ghost above what is left
                drawRoundedRect(t, Rect{x, top, std::max(1.0, bw - 1.0), out - top}, 0.0, Paint::filled(aether::a(hue, 0.16 * a)));
            if (r.bottom() - out > 0.5)
                drawRoundedRect(t, Rect{x, out, std::max(1.0, bw - 1.0), r.bottom() - out}, 0.0, Paint::filled(aether::a(hue, (gain < -0.5 ? 0.38 : 0.95) * a)));
        }
        // the threshold: a dashed line across
        const double ty = std::round(Y(thr)) + 0.5;
        t.setStroke(aether::a(aether::thumb(), 0.75 * alpha), 1.0);
        t.beginPath();
        for (double x = r.x; x < r.right(); x += 6.0) { t.moveTo(x, ty); t.lineTo(std::min(r.right(), x + 3.0), ty); }
        t.strokePath();
    }

    void AetherEditor::onPaint(IRenderTarget &t) const
    {
        drawRoundedRect(t, Rect{0, 0, kWidth, kHeight}, 0.0, Paint::filled(palette::card()));
        // ── the bar: the name, the mode, what it costs ──
        caps(t, tr(N_("Aether")), kPad + 2.0, 0.5 * kBarH, palette::foreground(), 0, 10.0);
        {
            const Rect a = modeRect(0), b = modeRect(1);
            drawRoundedRect(t, Rect{a.x - 2.0, a.y - 2.0, b.right() - a.x + 4.0, a.h + 4.0}, radius::control(), Paint::filled(palette::segmentedBg()));
            const double at = mMode.value();
            drawRoundedRect(t, Rect{a.x + (b.x - a.x) * at, a.y, a.w, a.h}, radius::hairline(), Paint::filled(aether::mode()));
            for (int i = 0; i < 2; ++i)
            {
                const Rect r = modeRect(i);
                const double lit = i == 0 ? 1.0 - at : at, hv = mHover.amount(i);
                if (hv > 0.001 && lit < 0.5) drawRoundedRect(t, r, radius::hairline(), Paint::filled(palette::whiteAlpha(0.07 * hv)));
                centred(t, tr(mHits[(size_t)i].label), r.x + 0.5 * r.w, r.y + 0.5 * r.h, 10.0, font::sansSemiBold(),
                        lerpColor(palette::mutedForeground(), aether::ink(), lit));
            }
            text(t, latencyText(), b.right() + 14.0, 0.5 * kBarH, 10.0, font::mono(), palette::mutedForeground());
        }
        drawRoundedRect(t, Rect{0, kBarH - 1.0, kWidth, 1.0}, 0.0, Paint::filled(palette::border()));
        // ── the tiles: the chain, a hue a module ──
        for (int m = 0; m < kModules; ++m)
        {
            const Rect r = tileRect(m);
            const Color hue = aether::hue(m);
            const bool is = built(m), sel = m == mSelected;
            const double hv = mHover.amount(2 + m);
            drawRoundedRect(t, r, radius::control(), Paint::filled(aether::a(hue, is ? (sel ? 0.16 : 0.08) + 0.05 * hv : 0.035)));
            if (sel) drawRoundedRect(t, Rect{r.x, r.bottom() - 2.0, r.w, 2.0}, 0.0, Paint::filled(hue));
            caps(t, tr(kLabels[m]), r.x + 8.0, r.y + 13.0, aether::a(hue, is ? 1.0 : 0.45));
            if (!is)
            {
                centred(t, tr(N_("soon")), r.x + 0.5 * r.w, r.y + 0.5 * r.h + 4.0, 9.5, font::sans(), fade(palette::mutedForeground(), 0.6));
                if (kSend[m]) caps(t, tr(N_("Send")), r.right() - 7.0, r.bottom() - 10.0, aether::a(hue, 0.35), 2, 7.0);
                continue;
            }
            const double on = mPower.value();
            drawCircle(t, r.right() - 11.0, r.y + 13.0, 3.0, Paint::filled(lerpColor(aether::track(), hue, on)));
            paintGatePicture(t, Rect{r.x + 8.0, r.y + 25.0, r.w - 16.0, 32.0}, 16, 0.35 + 0.65 * on);
            text(t, valueText("gate.threshold", live("gate.threshold")), r.x + 8.0, r.y + 70.0, 10.0, font::mono(), palette::foreground());
            const Rect bar{r.x + 8.0, r.y + 83.0, r.w - 16.0, 3.0};
            drawRoundedRect(t, bar, radius::pill(), Paint::filled(aether::track()));
            const double am = std::clamp(live("gate.amount"), 0.0, 1.0);
            if (am * bar.w > 0.5) drawRoundedRect(t, Rect{bar.x, bar.y, am * bar.w, bar.h}, radius::pill(), Paint::filled(hue));
        }
        drawRoundedRect(t, Rect{0, kBarH + kTilesH - 1.0, kWidth, 1.0}, 0.0, Paint::filled(palette::border()));
        // ── the chosen module: its head ──
        const Color hue = aether::hue(mSelected);
        const double headY = kBarH + kTilesH, on = mPower.value();
        drawRoundedRect(t, Rect{0, headY, kWidth, kHeadH}, 0.0, Paint::filled(aether::a(hue, 0.07)));
        drawRoundedRect(t, Rect{kPad, headY + 9.0, 3.0, 18.0}, radius::pill(), Paint::filled(hue));
        text(t, tr(kLabels[mSelected]), kPad + 12.0, headY + 0.5 * kHeadH, 14.0, font::sansSemiBold(), hue);
        {
            const Rect p = powerRect();
            const int id = 2 + kModules;
            drawRoundedRect(t, p, radius::pill(), Paint::filled(lerpColor(aether::track(), hue, on)));
            if (mHover.amount(id) > 0.001) drawRoundedRect(t, p, radius::pill(), Paint::filled(palette::whiteAlpha(0.10 * mHover.amount(id))));
            drawCircle(t, p.x + 9.0 + (p.w - 18.0) * on, p.y + 0.5 * p.h, 6.0, Paint::filled(lerpColor(aether::thumb(), aether::ink(), on)));
            text(t, tr(N_("Closes the microphone between phrases")), p.right() + 14.0, headY + 0.5 * kHeadH, 11.0, font::sans(), palette::mutedForeground());
        }
        // ── its picture ──
        const double dim = 0.4 + 0.6 * on;
        drawRoundedRect(t, Rect{kPad, kBodyY + 4.0, kPictureW, 250.0 - 12.0}, radius::control(), Paint::filled(aether::well()));
        paintGatePicture(t, pictureRect(), kHistory - 1, dim);
        // ── its controls: groups by what they do, sizes by what matters ──
        struct Group { const char *title; int first, last; };
        const int base = 2 + kModules + 1; // the first control's place in the list
        const Group groups[3] = {{N_("Opens at"), base, base + 1}, {N_("Envelope"), base + 2, base + 5}, {"", base + 6, base + 6}};
        for (const Group &gr : groups)
        {
            Rect u = mHits[(size_t)gr.first].rect;
            for (int i = gr.first; i <= gr.last; ++i)
            {
                const Rect &q = mHits[(size_t)i].rect;
                const double x0 = std::min(u.x, q.x), x1 = std::max(u.right(), q.right());
                u.x = x0; u.w = x1 - x0;
            }
            const bool fader = gr.title[0] == 0;
            const Rect box = fader ? u : Rect{u.x - (gr.first == base ? 8.0 : 8.0), kBodyY + 4.0, u.w + 16.0, 250.0 - 12.0};
            drawRoundedRect(t, box, radius::control(), Paint::filled(palette::whiteAlpha(0.03)));
            if (!fader) caps(t, tr(gr.title), box.x + 10.0, box.y + 13.0, aether::a(hue, 0.85));
        }
        for (size_t i = (size_t)base; i < mHits.size(); ++i)
        {
            const Hit &h = mHits[i];
            const Rect &r = h.rect;
            const bool lock = h.fullOnly;
            const double a = dim * (lock ? fullOnlyLit() : 1.0);
            const double hv = locked(h) ? 0.0 : std::max(mHover.amount((int)i), mHeld == (int)i ? 1.0 : 0.0);
            const double n = norm(h.param, live(h.param));
            const std::string value = lock && mMode.value() < 0.5 ? tr(N_("Full only")) : valueText(h.param, live(h.param));
            if (h.kind == Kind::Knob)
            {
                const double rad = knobRadius(h.size), cx = r.x + 0.5 * r.w, cy = r.y + 53.0;
                const double w = h.size == 2 ? 6.0 : 4.0, ang = kArcFrom + (kArcTo - kArcFrom) * n;
                if (hv > 0.001) drawCircle(t, cx, cy, rad + 8.0, Paint::filled(palette::whiteAlpha(0.05 * hv)));
                drawCircle(t, cx, cy, rad - w - 3.0, Paint::filled(palette::whiteAlpha(0.05)));
                arc(t, cx, cy, rad, kArcFrom, kArcTo, aether::track(), w);
                arc(t, cx, cy, rad, kArcFrom, ang, aether::a(hue, a), w);
                t.setStroke(aether::a(aether::thumb(), a), h.size == 2 ? 3.0 : 2.0);
                t.beginPath();
                t.moveTo(cx + (rad - w - 14.0 > 4.0 ? rad - w - 14.0 : 4.0) * std::cos(ang), cy + (rad - w - 14.0 > 4.0 ? rad - w - 14.0 : 4.0) * std::sin(ang));
                t.lineTo(cx + (rad - w - 5.0) * std::cos(ang), cy + (rad - w - 5.0) * std::sin(ang));
                t.strokePath();
                caps(t, tr(h.label), cx, cy + rad + 16.0, fade(palette::mutedForeground(), a), 1, h.size == 2 ? 9.0 : 8.0);
                centred(t, value, cx, cy + rad + 31.0, h.size == 2 ? 13.0 : 10.5, font::mono(), fade(palette::foreground(), a));
            }
            else if (h.kind == Kind::Slider)
            {
                const Rect tr_ = sliderTrack(r);
                caps(t, tr(h.label), r.x + 2.0, r.y + 11.0, fade(palette::mutedForeground(), a));
                text(t, value, r.right() - 2.0 - t.measureText(value, 10.0, font::mono()), r.y + 11.0, 10.0, font::mono(), fade(palette::foreground(), a));
                drawRoundedRect(t, tr_, radius::pill(), Paint::filled(aether::track()));
                if (n * tr_.w > 0.5) drawRoundedRect(t, Rect{tr_.x, tr_.y, n * tr_.w, tr_.h}, radius::pill(), Paint::filled(aether::a(hue, a)));
                const double tx = tr_.x + n * tr_.w, ty = tr_.y + 0.5 * tr_.h;
                if (hv > 0.001) drawCircle(t, tx, ty, 11.0, Paint::filled(palette::whiteAlpha(0.10 * hv)));
                drawCircle(t, tx, ty, 6.0, Paint::filled(aether::a(aether::thumb(), a)));
            }
            else if (h.kind == Kind::Fader)
            {
                const Rect f = faderTrack(r);
                caps(t, tr(h.label), r.x + 0.5 * r.w, r.y + 13.0, aether::a(hue, 0.85), 1);
                drawRoundedRect(t, f, radius::pill(), Paint::filled(aether::track()));
                const double fy = f.bottom() - n * f.h;
                if (f.bottom() - fy > 0.5) drawRoundedRect(t, Rect{f.x, fy, f.w, f.bottom() - fy}, radius::pill(), Paint::filled(aether::a(hue, a)));
                if (hv > 0.001) drawRoundedRect(t, Rect{f.x - 16.0, fy - 9.0, 36.0, 18.0}, radius::control(), Paint::filled(palette::whiteAlpha(0.10 * hv)));
                drawRoundedRect(t, Rect{f.x - 12.0, fy - 5.0, 28.0, 10.0}, radius::hairline(), Paint::filled(aether::a(aether::thumb(), a)));
                centred(t, value, r.x + 0.5 * r.w, r.bottom() - 15.0, 10.5, font::mono(), fade(palette::foreground(), a));
            }
        }
    }
}
}
