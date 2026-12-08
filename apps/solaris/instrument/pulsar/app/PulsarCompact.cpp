#include "PulsarCompact.h"
#include "Theme.h"
#include "widgets/ParamFormat.h"
#include "../interstellar/app/widgets/TextFit.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace arstro
{
namespace pulsar
{
    using namespace artboard;
    using namespace arstro::solaris_ui;
    namespace textfit = interstellar_v1::textfit;

    namespace
    {
        constexpr double kPi = 3.14159265358979323846;
        constexpr double kArc0 = 0.75 * kPi, kArcSpan = 1.5 * kPi; // a dial: 270° from the lower left, as the face's
        constexpr double kTurnPx = 200.0;                          // a drag this far (design px) is the whole turn
        constexpr double kStepPx = 14.0;                           // … and this far sideways is one choice of a long one
        constexpr double kRowH = 46.0;                             // a preset's row in the browser

        /** Which tab a parameter group is on, and what its key says. The ONLY table here: every control is the registry's. */
        struct GroupDef { const char *prefix, *tab, *name; };
        const GroupDef kGroups[] = {
            {"osc1", "OSC", "OSC 1"}, {"osc2", "OSC", "OSC 2"}, {"sub", "OSC", "SUB & NOISE"},
            {"filter", "FILTER", "FILTER"}, {"fenv", "FILTER", "FILTER ENVELOPE"},
            {"amp", "ENV", "AMP"}, {"penv", "ENV", "PITCH"}, {"env1", "ENV", "ENV 1"}, {"env2", "ENV", "ENV 2"}, {"env3", "ENV", "ENV 3"},
            {"lfo", "LFO", "LFO"}, {"vibrato", "LFO", "VIBRATO"}, {"lfo1", "LFO", "LFO 1"}, {"lfo2", "LFO", "LFO 2"}, {"lfo3", "LFO", "LFO 3"},
            {"macro", "MATRIX", "MACROS"}, {"mod1", "MATRIX", "1"}, {"mod2", "MATRIX", "2"}, {"mod3", "MATRIX", "3"}, {"mod4", "MATRIX", "4"},
            {"mod5", "MATRIX", "5"}, {"mod6", "MATRIX", "6"}, {"mod7", "MATRIX", "7"}, {"mod8", "MATRIX", "8"},
            {"dist", "FX", "DIST"}, {"vowel", "FX", "VOWEL"}, {"comp", "FX", "COMP"}, {"pump", "FX", "PUMP"}, {"chorus", "FX", "CHORUS"},
            {"delay", "FX", "DELAY"}, {"reverb", "FX", "REVERB"}, {"tone", "FX", "TONE"}, {"crush", "FX", "CRUSH"}, {"fxfilter", "FX", "FILTER"},
            {"phaser", "FX", "PHASER"}, {"flanger", "FX", "FLANGE"}, {"width", "FX", "WIDTH"},
            {"voice", "VOICE", "VOICE"}, {"", "VOICE", "OUTPUT"},
        };
        const char *kTabOrder[] = {"OSC", "FILTER", "ENV", "LFO", "MATRIX", "FX", "VOICE"};

        std::string upper(std::string s)
        {
            for (auto &c : s) c = (char)std::toupper((unsigned char)c);
            return s;
        }
        /** A point of an LFO's own curve (`lfo1.points`, `.p3x`): drawn into in the full window, no knob anywhere. */
        bool curveParam(const std::string &name)
        {
            const auto dot = name.find('.');
            if (dot == std::string::npos || name.compare(0, 3, "lfo") != 0 || dot != 4) return false;
            const std::string tail = name.substr(dot + 1);
            return tail == "points" || (tail.size() == 3 && tail[0] == 'p' && std::isdigit((unsigned char)tail[1]) && (tail[2] == 'x' || tail[2] == 'y'));
        }
        solaris::ParamModel modelOf(const ParamSpec &s)
        {
            solaris::ParamModel m;
            m.name = s.name; m.label = s.label; m.unit = s.unit;
            m.min = s.min; m.max = s.max; m.def = s.def;
            m.logScale = s.logScale; m.integer = s.integer;
            return m;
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
        void fillRR(IRenderTarget &t, const Rect &r, double rad, const Color &c) { rr(t, r, rad); t.setFill(c); t.fillPath(); }
        void strokeRR(IRenderTarget &t, const Rect &r, double rad, const Color &c, double w) { rr(t, r, rad); t.setStroke(c, w); t.strokePath(); }
        void line(IRenderTarget &t, double x0, double y0, double x1, double y1, const Color &c, double w)
        {
            t.setStroke(c, w);
            t.beginPath(); t.moveTo(x0, y0); t.lineTo(x1, y1); t.strokePath();
        }
        void arcPath(IRenderTarget &t, double cx, double cy, double r, double from, double to)
        {
            const int n = std::max(2, (int)std::ceil(std::fabs(to - from) / (kPi / 48.0)));
            t.beginPath();
            for (int k = 0; k <= n; ++k)
            {
                const double a = from + (to - from) * k / n;
                if (k == 0) t.moveTo(cx + r * std::cos(a), cy + r * std::sin(a));
                else t.lineTo(cx + r * std::cos(a), cy + r * std::sin(a));
            }
        }
        void arc(IRenderTarget &t, double cx, double cy, double r, double from, double to, const Color &c, double w)
        {
            if (std::fabs(to - from) < 1e-4) return;
            arcPath(t, cx, cy, r, from, to);
            t.setStroke(c, w);
            t.strokePath();
        }
        void disc(IRenderTarget &t, double cx, double cy, double r)
        {
            arcPath(t, cx, cy, r, 0.0, 2.0 * kPi);
            t.closePath();
        }
        void centred(IRenderTarget &t, const std::string &s, const Rect &r, double px, const char *f, const Color &c, double spacing = 0.0)
        {
            const std::string shown = textfit::ellipsize(t, s, r.w - 4.0, px, f);
            t.setFill(c);
            t.drawText(shown, r.x + (r.w - t.measureText(shown, px, f, spacing)) * 0.5, textfit::baseline(r.y + r.h * 0.5, px), px, f, spacing);
        }
        /** A pane of glass: what a module is in the full window. */
        void pane(IRenderTarget &t, const Rect &r, double k)
        {
            fillRR(t, r, 14.0 * k, neon::glass(0.045));
            strokeRR(t, r, 14.0 * k, neon::glass(0.13), 1.0);
        }
        /** A key: `on` 0 … 1 its light. */
        void key(IRenderTarget &t, const Rect &r, const std::string &label, double on, double k, double px = 11.0)
        {
            fillRR(t, r, 9.0 * k, lerpColor(neon::glass(0.06), neon::a(neon::magenta(), 0.26), on));
            strokeRR(t, r, 9.0 * k, lerpColor(neon::glass(0.16), neon::magenta(), on), 1.0);
            centred(t, label, r, px * k, font::sansSemiBold(), lerpColor(neon::a(neon::text(), 0.85), palette::foreground(), on), 0.6 * k);
        }
        /** A dial in its cell, its label and its reading under it. `zero`: where its arc begins (a range across zero: at zero). */
        void knob(IRenderTarget &t, const Rect &cell, double turn, double zero, const std::string &label, const std::string &value, bool held, double dim, double k)
        {
            const double d = std::max(20.0 * k, std::min({cell.w - 20.0 * k, cell.h - 42.0 * k, 96.0 * k}));
            const double cx = cell.x + cell.w * 0.5, cy = cell.y + 6.0 * k + d * 0.5, r = d * 0.5 - 5.0 * k;
            const Color light = held ? neon::cyan() : neon::magenta();
            const double from = kArc0 + kArcSpan * std::min(zero, turn), to = kArc0 + kArcSpan * std::max(zero, turn);
            arc(t, cx, cy, r, kArc0, kArc0 + kArcSpan, neon::glass(0.11), 3.0 * k);
            arc(t, cx, cy, r, from, to, neon::a(light, 0.16 * dim), 13.0 * k);
            arc(t, cx, cy, r, from, to, neon::a(light, 0.32 * dim), 7.5 * k);
            arc(t, cx, cy, r, from, to, neon::a(light, dim), 3.2 * k);
            const double cap = r - 8.0 * k;
            t.setRadialFill(cx - cap * 0.3, cy - cap * 0.4, cap * 1.5, neon::capLight(), neon::capDark());
            disc(t, cx, cy, cap);
            t.fillPath();
            disc(t, cx, cy, cap);
            t.setStroke(neon::glass(held ? 0.3 : 0.1), 1.0);
            t.strokePath();
            const double a = kArc0 + kArcSpan * turn, px = cx + (cap - 9.0 * k) * std::cos(a), py = cy + (cap - 9.0 * k) * std::sin(a);
            t.setFill(neon::a(light, 0.3 + 0.7 * dim));
            disc(t, px, py, 3.4 * k);
            t.fillPath();
            const double ly = cy + d * 0.5 + 4.0 * k;
            centred(t, label, Rect{cell.x, ly, cell.w, 16.0 * k}, 12.0 * k, font::sans(), neon::a(neon::text(), 0.92));
            centred(t, value, Rect{cell.x, ly + 16.0 * k, cell.w, 14.0 * k}, 10.5 * k, font::mono(), neon::a(neon::cyan(), 0.5 + 0.5 * dim));
        }
        void triangle(IRenderTarget &t, double cx, double cy, double s, int dir, const Color &c)
        {
            t.setFill(c);
            t.beginPath();
            t.moveTo(cx - dir * s * 0.5, cy - s);
            t.lineTo(cx + dir * s * 0.6, cy);
            t.lineTo(cx - dir * s * 0.5, cy + s);
            t.closePath();
            t.fillPath();
        }
    }

    // ── the gear's sheet ────────────────────────────────────────────────────────────────────
    Rect LayoutSheet::rect() const { return Rect{mRight - kW * mK, mTop, kW * mK, kH * mK}; }
    Rect LayoutSheet::layoutKey(int which) const
    {
        const Rect r = rect();
        return Rect{r.x + (16.0 + which * 144.0) * mK, r.y + 30.0 * mK, 136.0 * mK, 46.0 * mK};
    }
    Rect LayoutSheet::tempoKey(int dir) const
    {
        const Rect r = rect();
        return Rect{dir < 0 ? r.x + 16.0 * mK : r.right() - 76.0 * mK, r.y + 102.0 * mK, 60.0 * mK, 46.0 * mK};
    }
    int LayoutSheet::press(const Point &p)
    {
        if (!rect().contains(p)) { mOpen = false; return -1; }
        for (int k = 0; k < 2; ++k)
            if (layoutKey(k).contains(p)) return k;
        if (tempoKey(-1).contains(p)) return 2;
        if (tempoKey(1).contains(p)) return 3;
        return 4;
    }
    void LayoutSheet::render(IRenderTarget &t, double nowMs, bool compactNow, double bpm)
    {
        if (mOpen != mLast)
        {
            mFade.animateTo(mOpen ? 1.0 : 0.0, 140.0, Easing::EaseOutCubic, nowMs); // it arrives and leaves through its opacity
            mLast = mOpen;
        }
        mFade.update(nowMs);
        if (mFade.value() <= 0.001) return;
        const Rect r = rect();
        const double k = mK;
        t.pushLayer(mFade.value());
        fillRR(t, Rect{r.x - 4.0 * k, r.y - 2.0 * k, r.w + 8.0 * k, r.h + 10.0 * k}, 18.0 * k, neon::a(neon::bgOuter(), 0.55));
        fillRR(t, r, 14.0 * k, neon::a(neon::display(), 0.985));
        strokeRR(t, r, 14.0 * k, neon::a(neon::magenta(), 0.45), 1.0);
        t.setFill(neon::title());
        t.drawText("LAYOUT", r.x + 16.0 * k, r.y + 21.0 * k, 10.0 * k, font::sansSemiBold(), 1.6 * k);
        key(t, layoutKey(0), "FULL", compactNow ? 0.0 : 1.0, k, 12.0);
        key(t, layoutKey(1), "COMPACT", compactNow ? 1.0 : 0.0, k, 12.0);
        t.setFill(neon::title());
        t.drawText("TEMPO", r.x + 16.0 * k, r.y + 93.0 * k, 10.0 * k, font::sansSemiBold(), 1.6 * k);
        key(t, tempoKey(-1), "\xE2\x88\x92", 0.0, k, 18.0);
        key(t, tempoKey(1), "+", 0.0, k, 18.0);
        const Rect mid{tempoKey(-1).right(), tempoKey(-1).y, tempoKey(1).x - tempoKey(-1).right(), tempoKey(-1).h};
        centred(t, std::to_string((int)std::lround(bpm)) + " BPM", mid, 15.0 * k, font::mono(), neon::cyan());
        t.popLayer();
    }

    void drawGear(IRenderTarget &t, const Rect &r, double lit)
    {
        const double cx = r.x + r.w * 0.5, cy = r.y + r.h * 0.5, R = std::min(r.w, r.h) * 0.2;
        const Color c = lerpColor(neon::a(neon::text(), 0.75), neon::cyan(), lit);
        for (int k = 0; k < 8; ++k)
        {
            const double a = k * kPi / 4.0;
            line(t, cx + R * 0.95 * std::cos(a), cy + R * 0.95 * std::sin(a), cx + R * 1.42 * std::cos(a), cy + R * 1.42 * std::sin(a), c, std::max(2.0, R * 0.42));
        }
        arc(t, cx, cy, R * 0.82, 0.0, 2.0 * kPi, c, std::max(1.6, R * 0.34));
    }

    // ── one thing at a time ─────────────────────────────────────────────────────────────────
    void PulsarCompact::Swap::to(int n, double nowMs, bool eased)
    {
        if (n == (next >= 0 ? next : cur)) return;
        if (!eased) { cur = n; next = -1; leaving = false; fade.set(1.0); return; }
        next = n;
        leaving = true;
        fade.animateTo(0.0, 90.0, Easing::EaseOutCubic, nowMs);
    }
    bool PulsarCompact::Swap::update(double nowMs)
    {
        fade.update(nowMs);
        if (leaving && !fade.isAnimating())
        {
            cur = next;
            next = -1;
            leaving = false;
            fade.animateTo(1.0, 140.0, Easing::EaseOutCubic, nowMs);
            return true;
        }
        return false;
    }

    // ── built from the registry ─────────────────────────────────────────────────────────────
    PulsarCompact::PulsarCompact(PulsarEngine &engine, PulsarDeck &deck) : mEngine(engine), mDeck(deck)
    {
        const DeviceType &type = engine.type();
        const int n = (int)type.params.size();
        mShown.resize((size_t)n);
        mGoal.assign((size_t)n, -1e9);
        for (const char *title : kTabOrder) mTabs.push_back(Tab{title, {}});
        auto tabOf = [&](const std::string &title) {
            for (int k = 0; k < (int)mTabs.size(); ++k)
                if (mTabs[(size_t)k].title == title) return k;
            mTabs.push_back(Tab{title, {}});
            return (int)mTabs.size() - 1;
        };
        // the groups the table names, in its order; then any it does not, as the registry gives them, on MORE
        for (const auto &g : kGroups) mGroups.push_back(Group{g.prefix, g.name, {}, -1});
        std::vector<std::string> tabName;
        for (const auto &g : kGroups) tabName.push_back(g.tab);
        for (int p = 0; p < n; ++p)
        {
            const std::string &name = type.params[(size_t)p].name;
            if (curveParam(name)) continue;
            const auto dot = name.find('.');
            const std::string prefix = dot == std::string::npos ? std::string() : name.substr(0, dot);
            {
                // REQ-pulsar-18: what the lab face added — macros 5 … 20, routes 9 … 32, the rack's places — is not on
                // this small screen (thirty-two route keys would not be finger-sized); a host's shell still reaches it
                const std::string tail = dot == std::string::npos ? std::string() : name.substr(dot + 1);
                if (tail == "place" || tail == "rack" || name == "macro.count") continue;
                if (prefix == "macro" && std::atoi(tail.c_str()) > 4) continue;
                if (prefix.rfind("mod", 0) == 0 && prefix.size() > 3 && std::atoi(prefix.c_str() + 3) > 8) continue;
            }
            int gi = -1;
            for (int g = 0; g < (int)mGroups.size(); ++g)
                if (mGroups[(size_t)g].prefix == prefix) gi = g;
            if (gi < 0)
            {
                std::string title = prefix;
                for (const auto &gl : type.groupLabels)
                    if (gl.first == prefix) title = gl.second;
                mGroups.push_back(Group{prefix, upper(title), {}, -1});
                tabName.push_back("MORE");
                gi = (int)mGroups.size() - 1;
            }
            mGroups[(size_t)gi].params.push_back(p);
            if (dot != std::string::npos && name.substr(dot + 1) == "on" && type.params[(size_t)p].choices.size() == 2) mGroups[(size_t)gi].power = p;
        }
        for (int g = 0; g < (int)mGroups.size(); ++g)
            if (!mGroups[(size_t)g].params.empty()) mTabs[(size_t)tabOf(tabName[(size_t)g])].groups.push_back(g);
        mTabs.erase(std::remove_if(mTabs.begin(), mTabs.end(), [](const Tab &t) { return t.groups.empty(); }), mTabs.end());
        mTabGroup.assign(mTabs.size(), 0);

        // PLAY's eight: what a player reaches for. An effect's knob is its mix, and its switch: at nothing it is off.
        auto idx = [&](const char *name) { return type.paramIndex(name); };
        mPlay[0] = PlayKnob{"Attack", idx("amp.attack"), -1};
        mPlay[1] = PlayKnob{"Release", idx("amp.release"), -1};
        mPlay[2] = PlayKnob{"Glide", idx("voice.glide"), -1};
        mPlay[3] = PlayKnob{"Volume", idx("volume"), -1};
        mPlay[4] = PlayKnob{"Drive", idx("filter.drive"), -1};
        mPlay[5] = PlayKnob{"Filter Env", idx("filter.env"), -1};
        mPlay[6] = PlayKnob{"Delay", idx("delay.mix"), idx("delay.on")};
        mPlay[7] = PlayKnob{"Reverb", idx("reverb.mix"), idx("reverb.on")};
        mCutoff = idx("filter.cutoff");
        mRes = idx("filter.res");
        mFilterMode = idx("filter.mode");
        for (double &g : mPlayGoal) g = -1e9; // (nothing drawn yet: the first frame is where the engine is)
        mPadGoalX = mPadGoalY = -1e9;
        layoutPage();
    }

    void PulsarCompact::setSize(double w, double h)
    {
        mW = std::max(160.0, w);
        mH = std::max(96.0, h);
        mK = std::min(mW / kDesignW, mH / kDesignH);
        mOx = (mW - kDesignW * mK) * 0.5;
        mOy = (mH - kDesignH * mK) * 0.5;
    }

    void PulsarCompact::setScreen(int s) { mScreen.to(s == Edit ? Edit : Play, mNowMs, true); }

    void PulsarCompact::showGroup(int tab, int group, bool eased)
    {
        tab = std::clamp(tab, 0, tabCount() - 1);
        group = std::clamp(group, 0, (int)mTabs[(size_t)tab].groups.size() - 1);
        mTabGroup[(size_t)tab] = group;
        mPage.to(tab * 100 + group, mNowMs, eased);
        if (!eased) { mPageTab = tab; mPageGroup = group; mTabGoal = -1; layoutPage(); }
    }

    /** The page's controls in design units: its switches in a row (wrapping), its knobs in a grid filling what is left. */
    void PulsarCompact::layoutPage()
    {
        mCtls.clear();
        if (mTabs.empty()) return;
        const Group &g = mGroups[(size_t)mTabs[(size_t)mPageTab].groups[(size_t)mPageGroup]];
        const double x0 = 12.0, y0 = 108.0, W = 776.0, H = 314.0, gap = 14.0, rowH = 68.0;
        double x = x0, y = y0;
        std::vector<int> knobs;
        bool any = false;
        for (int p : g.params)
        {
            const ParamSpec &s = spec(p);
            if (!s.isChoice()) { knobs.push_back(p); continue; }
            Ctl c;
            c.param = p;
            if ((int)s.choices.size() <= 5)
            {
                size_t longest = 2;
                for (const auto &ch : s.choices) longest = std::max(longest, ch.size());
                c.kind = Ctl::Keys;
                c.keyW = std::clamp(longest * 7.6 + 24.0, 64.0, 112.0);
                c.w = c.keyW * (double)s.choices.size();
            }
            else
            {
                c.kind = Ctl::Step;
                c.w = 236.0;
            }
            if (any && x + c.w > x0 + W + 0.5) { x = x0; y += rowH; }
            c.x = x; c.y = y; c.h = rowH - 6.0;
            x += c.w + gap;
            any = true;
            mCtls.push_back(c);
        }
        const double top = any ? y + rowH + 4.0 : y0;
        const int n = (int)knobs.size();
        if (n == 0) return;
        const int cols = n <= 6 ? n : std::min(6, (n + 1) / 2), rws = (n + cols - 1) / cols;
        const double cellW = std::min(150.0, W / cols), cellH = std::min(170.0, (y0 + H - top) / rws);
        const double left = x0 + (W - cellW * cols) * 0.5, gridTop = top + std::max(0.0, (y0 + H - top - cellH * rws) * 0.35);
        for (int i = 0; i < n; ++i)
        {
            Ctl c;
            c.kind = Ctl::Knob;
            c.param = knobs[(size_t)i];
            c.x = left + (i % cols) * cellW; c.y = gridTop + (i / cols) * cellH; c.w = cellW; c.h = cellH;
            mCtls.push_back(c);
        }
    }

    // ── values ──────────────────────────────────────────────────────────────────────────────
    double PulsarCompact::turnOf(int p) const { return p < 0 ? 0.0 : normalizedFromValue(spec(p), mEngine.value(p)); }
    void PulsarCompact::setTurn(int p, double turn)
    {
        if (p >= 0) mEngine.set(p, valueFromNormalized(spec(p), std::clamp(turn, 0.0, 1.0)));
    }
    double PulsarCompact::playTurn(int i) const
    {
        const PlayKnob &k = mPlay[i];
        if (k.on >= 0 && mEngine.value(k.on) < 0.5) return 0.0;
        return turnOf(k.param);
    }
    void PulsarCompact::setPlayTurn(int i, double turn)
    {
        const PlayKnob &k = mPlay[i];
        turn = std::clamp(turn, 0.0, 1.0);
        if (k.on >= 0)
        {
            const bool on = turn > 0.005; // an effect turned down to nothing is switched off, turned up it is on
            if ((mEngine.value(k.on) >= 0.5) != on) mEngine.set(k.on, on ? 1.0 : 0.0);
            if (!on) return;
        }
        setTurn(k.param, turn);
    }
    std::string PulsarCompact::text(int p, double turn) const
    {
        if (p < 0) return std::string();
        const ParamSpec &s = spec(p);
        return paramfmt::formatValue(modelOf(s), valueFromNormalized(s, std::clamp(turn, 0.0, 1.0)));
    }

    void PulsarCompact::follow(double nowMs)
    {
        auto ease = [&](AnimatedProperty &shown, double &goal, double target, bool direct) {
            if (target != goal)
            {
                if (direct || goal < -1e8) shown.set(target); // the hand's: exactly where it is; the first frame: there
                else shown.animateTo(target, 140.0, Easing::EaseOutCubic, nowMs);
                goal = target;
            }
            shown.update(nowMs);
        };
        for (int i = 0; i < kPlayKnobs; ++i) ease(mPlayShown[i], mPlayGoal[i], playTurn(i), mHold == Hold::PlayKnob && mHeld == i);
        ease(mPadX, mPadGoalX, turnOf(mCutoff), mHold == Hold::Pad);
        ease(mPadY, mPadGoalY, turnOf(mRes), mHold == Hold::Pad);
        for (const Ctl &c : mCtls)
        {
            const size_t p = (size_t)c.param;
            const double target = c.kind == Ctl::Knob ? turnOf(c.param) : mEngine.value(c.param);
            ease(mShown[p], mGoal[p], target, mHold == Hold::Knob && mHeld == c.param);
        }
        // the level's lamps: toward what is heard, 40 ms a step of 1/e
        const double dt = std::clamp(nowMs - mMeterMs, 0.0, 200.0);
        mMeterMs = nowMs;
        mMeter += (std::clamp(mEngine.level(), 0.0, 1.0) - mMeter) * (1.0 - std::exp(-dt / 40.0));
    }

    // ── where things are ────────────────────────────────────────────────────────────────────
    Rect PulsarCompact::presetKey(int dir) const
    {
        if (dir < 0) return D(150.0, 6.0, 44.0, 40.0);
        if (dir > 0) return D(426.0, 6.0, 44.0, 40.0);
        return D(194.0, 6.0, 232.0, 40.0);
    }
    Rect PulsarCompact::screenKey(int which) const { return D(482.0 + which * 76.0, 6.0, 70.0, 40.0); }
    Rect PulsarCompact::gearRect() const { return D(744.0, 4.0, 44.0, 44.0); }
    Rect PulsarCompact::padRect() const { return D(22.0, 92.0, 310.0, 336.0); }
    Point PulsarCompact::padDot() const
    {
        const Rect r = padRect(); // (its light stays whole at the edges: the travel is inset by its size)
        const double m = 12.0 * mK;
        return Point{r.x + m + mPadX.value() * (r.w - 2.0 * m), r.bottom() - m - mPadY.value() * (r.h - 2.0 * m)};
    }
    Rect PulsarCompact::playKnobRect(int i) const { return D(352.0 + (i % 4) * 109.0, 62.0 + (i / 4) * 206.0 + 30.0, 109.0, 166.0); }
    std::string PulsarCompact::playKnobParam(int i) const { return mPlay[i].param >= 0 ? spec(mPlay[i].param).name : std::string(); }
    double PulsarCompact::playKnobTurn(int i) const { return mPlayShown[i].value(); }
    Rect PulsarCompact::tabRect(int k) const
    {
        const double w = 776.0 / std::max(1, tabCount());
        return D(12.0 + k * w, 430.0, w - 4.0, 44.0);
    }
    Rect PulsarCompact::groupRect(int g) const
    {
        const double w = std::min(190.0, 776.0 / std::max(1, groupCount()));
        return D(12.0 + g * w, 60.0, w - 4.0, 40.0);
    }
    std::string PulsarCompact::groupPrefix(int g) const { return mGroups[(size_t)mTabs[(size_t)mPageTab].groups[(size_t)g]].prefix; }
    std::string PulsarCompact::controlParam(int i) const { return spec(mCtls[(size_t)i].param).name; }
    int PulsarCompact::controlIndex(const std::string &param) const
    {
        for (int i = 0; i < controlCount(); ++i)
            if (controlParam(i) == param) return i;
        return -1;
    }
    Rect PulsarCompact::controlRect(int i) const
    {
        const Ctl &c = mCtls[(size_t)i];
        return D(c.x, c.y, c.w, c.h);
    }
    Rect PulsarCompact::choiceRect(int i, int choice) const
    {
        const Ctl &c = mCtls[(size_t)i];
        if (c.kind != Ctl::Keys) return Rect{};
        return D(c.x + choice * c.keyW, c.y + 18.0, c.keyW - 4.0, c.h - 18.0);
    }
    Rect PulsarCompact::stepRect(int i, int dir) const
    {
        const Ctl &c = mCtls[(size_t)i];
        if (c.kind != Ctl::Step) return Rect{};
        return D(dir < 0 ? c.x : c.x + c.w - 48.0, c.y + 18.0, 48.0, c.h - 18.0);
    }
    double PulsarCompact::knobTurn(const std::string &param) const
    {
        const int p = mEngine.type().paramIndex(param);
        return p < 0 ? 0.0 : mShown[(size_t)p].value();
    }
    Rect PulsarCompact::categoryRect(int k) const
    {
        const double h = std::min(44.0, 412.0 / std::max(1, mDeck.categoryCount()));
        return D(12.0, 62.0 + k * h, 200.0, h - 4.0);
    }
    Rect PulsarCompact::listRect() const { return D(224.0, 112.0, 564.0, 362.0); }
    Rect PulsarCompact::presetRowRect(int row) const { return D(224.0, 112.0 + row * kRowH - mListScroll, 564.0, kRowH - 4.0); }
    std::string PulsarCompact::presetRowName(int row) const
    {
        const auto r = rows();
        return row >= 0 && row < (int)r.size() ? mDeck.presetList()[(size_t)r[(size_t)row]].name : std::string();
    }
    Rect PulsarCompact::saveRect(int which) const { return D(which == 0 ? 520.0 : 628.0, 64.0, which == 0 ? 100.0 : 160.0, 40.0); }
    double PulsarCompact::listMax() const { return std::max(0.0, (double)rows().size() * kRowH - 362.0); }

    void PulsarCompact::openBrowser(bool open)
    {
        mBrowser = open && !mDeck.presetList().empty();
        if (!mBrowser) return;
        mListScroll = 0.0; // it opens on the folder of the preset that is playing, that preset in sight
        const int cur = mDeck.preset();
        if (cur < 0) return;
        for (int k = 0; k < mDeck.categoryCount(); ++k)
            if (mDeck.categoryName(k) == mDeck.presetList()[(size_t)cur].category) mCat = k;
        const auto r = rows();
        for (int i = 0; i < (int)r.size(); ++i)
            if (r[(size_t)i] == cur) mListScroll = std::clamp(i * kRowH - 3.0 * kRowH, 0.0, listMax());
    }

    /** No keyboard to type a name on: the copy is named after what it was made from — "Wide Supersaw 2", then 3 … */
    void PulsarCompact::saveAsNew()
    {
        const auto &list = mDeck.presetList();
        const int cur = mDeck.preset();
        std::string base = cur >= 0 && cur < (int)list.size() && !list[(size_t)cur].init ? list[(size_t)cur].name : std::string("My Sound");
        const auto sp = base.find_last_of(' ');
        if (sp != std::string::npos && sp + 1 < base.size() && std::all_of(base.begin() + (long)sp + 1, base.end(), [](char c) { return std::isdigit((unsigned char)c); }))
            base = base.substr(0, sp); // a copy of a copy counts on: "… 2" → "… 3"
        for (int n = 2; n < 1000; ++n)
        {
            const std::string name = base + " " + std::to_string(n);
            bool taken = false;
            for (const auto &p : list) taken |= p.name == name;
            if (taken) continue;
            mDeck.saveAsName(name);
            break;
        }
        openBrowser(true); // its folder, the new preset in sight
    }

    // ── the hand ────────────────────────────────────────────────────────────────────────────
    void PulsarCompact::pointer(int kind, double x, double y, int button, double timeMs)
    {
        mNowMs = timeMs;
        const Point p{x, y};
        if (kind == 0)
        {
            if (button != 0) return;
            mHold = Hold::None;
            mHeld = -1;
            mMoved = false;
            mPressX = x;
            mPressY = y;
            if (mSheet.open())
            {
                const int hit = mSheet.press(p);
                if (hit == 0 || hit == 1) { mSheet.setOpen(false); if (onLayout) onLayout(hit == 1); }
                else if (hit == 2 || hit == 3) mEngine.setTempo(mEngine.tempo() + (hit == 2 ? -1.0 : 1.0));
                return; // outside: it shut, and the press was only that
            }
            // the bar
            if (gearRect().contains(p)) { mSheet.setOpen(true); return; }
            if (presetKey(-1).contains(p)) { mDeck.stepPreset(-1); return; }
            if (presetKey(1).contains(p)) { mDeck.stepPreset(1); return; }
            if (presetKey(0).contains(p)) { openBrowser(!mBrowser); return; }
            for (int k = 0; k < 2; ++k)
                if (screenKey(k).contains(p)) { mBrowser = false; setScreen(k); return; }
            if (mBrowser)
            {
                if (saveRect(0).contains(p))
                {
                    const auto &list = mDeck.presetList();
                    const int cur = mDeck.preset();
                    if (cur >= 0 && cur < (int)list.size() && !list[(size_t)cur].init && !list[(size_t)cur].factory) mDeck.save();
                    else saveAsNew(); // P-UI-8: the default and the shipped are never written over — a copy
                    return;
                }
                if (saveRect(1).contains(p)) { saveAsNew(); return; }
                for (int k = 0; k < mDeck.categoryCount(); ++k)
                    if (categoryRect(k).contains(p)) { mCat = k; mListScroll = 0.0; return; }
                if (listRect().contains(p)) { mHold = Hold::List; mPressScroll = mListScroll; }
                return;
            }
            if (screen() == Play)
            {
                if (padRect().contains(p)) { mHold = Hold::Pad; pointer(1, x, y, 0, timeMs); return; }
                for (int i = 0; i < kPlayKnobs; ++i)
                    if (playKnobRect(i).contains(p))
                    {
                        if (mLastTap == 1000 + i && timeMs - mLastTapMs < 380.0 && mPlay[i].param >= 0)
                        {
                            // a second tap: back to its default (an effect's: off)
                            if (mPlay[i].on >= 0) mEngine.set(mPlay[i].on, spec(mPlay[i].on).def);
                            mEngine.set(mPlay[i].param, spec(mPlay[i].param).def);
                            mLastTap = -1;
                            return;
                        }
                        mHold = Hold::PlayKnob;
                        mHeld = i;
                        mPressTurn = playTurn(i);
                        return;
                    }
                return;
            }
            // EDIT
            for (int k = 0; k < tabCount(); ++k)
                if (tabRect(k).contains(p)) { showGroup(k, mTabGroup[(size_t)k]); return; }
            if (mPage.next < 0) // (a page on its way out takes nothing)
            {
                for (int g = 0; g < groupCount(); ++g)
                    if (groupRect(g).contains(p)) { showGroup(mPageTab, g); return; }
                for (int i = 0; i < controlCount(); ++i)
                {
                    const Ctl &c = mCtls[(size_t)i];
                    if (!controlRect(i).contains(p)) continue;
                    const ParamSpec &s = spec(c.param);
                    if (c.kind == Ctl::Keys)
                    {
                        for (int ch = 0; ch < (int)s.choices.size(); ++ch)
                            if (choiceRect(i, ch).contains(p)) mEngine.set(c.param, ch);
                    }
                    else if (c.kind == Ctl::Step)
                    {
                        const int n = (int)s.choices.size(), cur = (int)std::lround(mEngine.value(c.param));
                        if (stepRect(i, -1).contains(p)) mEngine.set(c.param, std::max(0, cur - 1));
                        else if (stepRect(i, 1).contains(p)) mEngine.set(c.param, std::min(n - 1, cur + 1));
                        else { mHold = Hold::Step; mHeld = i; mPressChoice = cur; }
                    }
                    else
                    {
                        if (mLastTap == c.param && timeMs - mLastTapMs < 380.0) { mEngine.set(c.param, s.def); mLastTap = -1; return; }
                        mHold = Hold::Knob;
                        mHeld = c.param;
                        mPressTurn = turnOf(c.param);
                    }
                    return;
                }
            }
            return;
        }
        if (kind == 1)
        {
            if (std::fabs(x - mPressX) > 6.0 * mK || std::fabs(y - mPressY) > 6.0 * mK) mMoved = true;
            const double up = (mPressY - y) / (kTurnPx * mK);
            if (mHold == Hold::PlayKnob) setPlayTurn(mHeld, mPressTurn + up);
            else if (mHold == Hold::Knob) setTurn(mHeld, mPressTurn + up);
            else if (mHold == Hold::Pad)
            {
                const Rect r = padRect();
                const double m = 12.0 * mK;
                setTurn(mCutoff, (x - r.x - m) / std::max(1.0, r.w - 2.0 * m));
                setTurn(mRes, (r.bottom() - m - y) / std::max(1.0, r.h - 2.0 * m));
            }
            else if (mHold == Hold::Step)
            {
                const Ctl &c = mCtls[(size_t)mHeld];
                const int n = (int)spec(c.param).choices.size();
                mEngine.set(c.param, std::clamp(mPressChoice + (int)std::trunc((x - mPressX) / (kStepPx * mK)), 0, n - 1));
            }
            else if (mHold == Hold::List) mListScroll = std::clamp(mPressScroll + (mPressY - y) / mK, 0.0, listMax());
            return;
        }
        // release
        if (mHold == Hold::List && !mMoved)
        {
            // a tap on a row: that preset plays, and the browser stays — the next one is a tap away
            const auto r = rows();
            for (int i = 0; i < (int)r.size(); ++i)
                if (presetRowRect(i).contains(p) && listRect().contains(p)) mDeck.loadPreset(r[(size_t)i]);
        }
        if ((mHold == Hold::Knob || mHold == Hold::PlayKnob) && !mMoved)
        {
            mLastTap = mHold == Hold::Knob ? mHeld : 1000 + mHeld;
            mLastTapMs = timeMs;
        }
        else mLastTap = -1;
        mHold = Hold::None;
        mHeld = -1;
    }

    void PulsarCompact::wheel(double x, double y, double notches)
    {
        if (mBrowser && listRect().contains(Point{x, y})) mListScroll = std::clamp(mListScroll + notches * kRowH, 0.0, listMax());
    }

    // ── the picture ─────────────────────────────────────────────────────────────────────────
    void PulsarCompact::render(IRenderTarget &t, double nowMs)
    {
        mNowMs = nowMs;
        mScreen.update(nowMs);
        if (mPage.update(nowMs))
        {
            mPageTab = mPage.cur / 100;
            mPageGroup = mPage.cur % 100;
            layoutPage();
        }
        const int tabGoal = mPage.next >= 0 ? mPage.next / 100 : mPageTab; // the tabs' light slides to where it is going
        if (tabGoal != mTabGoal)
        {
            if (mTabGoal < 0) mTabAt.set(tabGoal);
            else mTabAt.animateTo(tabGoal, 160.0, Easing::EaseOutCubic, nowMs);
            mTabGoal = tabGoal;
        }
        mTabAt.update(nowMs);
        follow(nowMs);

        // the same dark room as the full window (Solaris R-UI-21)
        t.setFill(neon::bgOuter());
        t.beginPath(); t.moveTo(0, 0); t.lineTo(mW, 0); t.lineTo(mW, mH); t.lineTo(0, mH); t.closePath();
        t.fillPath();
        t.setRadialFill(mW * 0.16, 0.0, std::max(mW, mH) * 0.95, neon::bgInner(), neon::a(neon::bgOuter(), 0.0));
        t.beginPath(); t.moveTo(0, 0); t.lineTo(mW, 0); t.lineTo(mW, mH); t.lineTo(0, mH); t.closePath();
        t.fillPath();

        if (mBrowser != mBrowserLast)
        {
            mBrowserFade.animateTo(mBrowser ? 1.0 : 0.0, 140.0, Easing::EaseOutCubic, nowMs);
            mBrowserLast = mBrowser;
        }
        mBrowserFade.update(nowMs);
        const double b = mBrowserFade.value();
        if (b < 0.999)
        {
            t.pushLayer(mScreen.fade.value() * (1.0 - b));
            if (mScreen.cur == Play) play(t);
            else edit(t);
            t.popLayer();
        }
        if (b > 0.001)
        {
            t.pushLayer(b);
            browser(t);
            t.popLayer();
        }
        bar(t);
        mSheet.place(D(788.0, 0, 0, 0).x, D(0, 54.0, 0, 0).y, mK);
        mSheet.render(t, nowMs, true, mEngine.tempo());
    }

    void PulsarCompact::bar(IRenderTarget &t)
    {
        const double k = mK;
        t.setFill(palette::foreground());
        t.drawText("PULSAR", D(16.0, 0, 0, 0).x, textfit::baseline(D(0, 26.0, 0, 0).y, 17.0 * k), 17.0 * k, font::sansSemiBold(), 4.0 * k);
        t.setLinearFill(D(16.0, 0, 0, 0).x, 0.0, D(120.0, 0, 0, 0).x, 0.0, neon::magenta(), neon::cyan());
        rr(t, D(16.0, 40.0, 104.0, 2.0), 1.0);
        t.fillPath();

        // the preset between its two steps; its name opens the browser
        const Rect whole = D(150.0, 6.0, 320.0, 40.0);
        fillRR(t, whole, 10.0 * k, neon::display());
        strokeRR(t, whole, 10.0 * k, mBrowser ? neon::cyan() : neon::glass(0.16), 1.0);
        triangle(t, presetKey(-1).x + presetKey(-1).w * 0.5, whole.y + whole.h * 0.5, 6.0 * k, -1, neon::a(neon::muted(), 0.95));
        triangle(t, presetKey(1).x + presetKey(1).w * 0.5, whole.y + whole.h * 0.5, 6.0 * k, 1, neon::a(neon::muted(), 0.95));
        const std::string name = mDeck.lastError().empty() ? mDeck.presetName() : mDeck.lastError();
        centred(t, name, presetKey(0), 14.0 * k, font::mono(), mDeck.lastError().empty() ? neon::magenta() : palette::destructive());

        const int going = screen();
        key(t, screenKey(0), "PLAY", !mBrowser && going == Play ? 1.0 : 0.0, k, 12.0);
        key(t, screenKey(1), "EDIT", !mBrowser && going == Edit ? 1.0 : 0.0, k, 12.0);

        // the level: eight lamps, the last red
        const double lv = mMeter;
        for (int i = 0; i < 8; ++i)
        {
            const double on = std::clamp(lv * 8.0 - i, 0.0, 1.0);
            fillRR(t, D(642.0 + i * 11.5, 17.0, 8.5, 18.0), 2.0 * k, lerpColor(neon::a(neon::magenta(), 0.18), i == 7 ? palette::destructive() : neon::magenta(), on));
        }
        drawGear(t, gearRect(), mSheet.amount());
        line(t, D(12.0, 0, 0, 0).x, D(0, 53.5, 0, 0).y, D(788.0, 0, 0, 0).x, D(0, 53.5, 0, 0).y, neon::glass(0.08), 1.0);
    }

    void PulsarCompact::play(IRenderTarget &t)
    {
        const double k = mK;
        // ── the pad: cutoff across, resonance up ──
        const Rect card = D(12.0, 62.0, 330.0, 406.0), r = padRect();
        pane(t, card, k);
        t.setFill(neon::title());
        t.drawText("CUTOFF  \xC3\x97  RESONANCE", card.x + 12.0 * k, card.y + 20.0 * k, 10.0 * k, font::sansSemiBold(), 1.6 * k);
        fillRR(t, r, 10.0 * k, neon::display());
        strokeRR(t, r, 10.0 * k, mHold == Hold::Pad ? neon::cyan() : neon::a(neon::magenta(), 0.3), 1.0);
        t.save();
        t.clipRect(r.x, r.y, r.w, r.h);
        for (int g = 1; g < 4; ++g)
        {
            line(t, r.x + r.w * g / 4.0, r.y, r.x + r.w * g / 4.0, r.bottom(), neon::glass(0.05), 1.0);
            line(t, r.x, r.y + r.h * g / 4.0, r.right(), r.y + r.h * g / 4.0, neon::glass(0.05), 1.0);
        }
        const bool off = mFilterMode >= 0 && spec(mFilterMode).choices[(size_t)std::lround(mEngine.value(mFilterMode))] == "off";
        const Point dot = padDot();
        const double live = off ? 0.3 : 1.0;
        line(t, r.x, dot.y, r.right(), dot.y, neon::a(neon::cyan(), 0.22 * live), 1.0);
        line(t, dot.x, r.y, dot.x, r.bottom(), neon::a(neon::cyan(), 0.22 * live), 1.0);
        t.setRadialFill(dot.x, dot.y, 34.0 * k, neon::a(neon::magenta(), 0.5 * live), neon::a(neon::magenta(), 0.0));
        disc(t, dot.x, dot.y, 34.0 * k);
        t.fillPath();
        t.setFill(neon::a(mHold == Hold::Pad ? neon::cyan() : neon::magenta(), live));
        disc(t, dot.x, dot.y, 9.0 * k);
        t.fillPath();
        t.restore();
        if (off) centred(t, "FILTER OFF", r, 12.0 * k, font::sansSemiBold(), neon::a(neon::muted(), 0.9), 1.6 * k);
        const Rect foot = D(22.0, 436.0, 310.0, 24.0);
        t.setFill(neon::cyan());
        t.drawText(text(mCutoff, mPadX.value()), foot.x, textfit::baseline(foot.y + foot.h * 0.5, 11.0 * k), 11.0 * k, font::mono());
        const std::string res = text(mRes, mPadY.value());
        t.drawText(res, foot.right() - t.measureText(res, 11.0 * k, font::mono()), textfit::baseline(foot.y + foot.h * 0.5, 11.0 * k), 11.0 * k, font::mono());

        // ── the eight ──
        const char *titles[2] = {"SHAPE", "COLOUR  &  SPACE"};
        for (int row = 0; row < 2; ++row)
        {
            const Rect c = D(352.0, 62.0 + row * 206.0, 436.0, 200.0);
            pane(t, c, k);
            t.setFill(neon::title());
            t.drawText(titles[row], c.x + 12.0 * k, c.y + 20.0 * k, 10.0 * k, font::sansSemiBold(), 1.6 * k);
        }
        for (int i = 0; i < kPlayKnobs; ++i)
        {
            const PlayKnob &pk = mPlay[i];
            if (pk.param < 0) continue;
            const ParamSpec &s = spec(pk.param);
            const double turn = mPlayShown[i].value();
            const bool effectOff = pk.on >= 0 && mEngine.value(pk.on) < 0.5;
            const double zero = s.min < 0.0 && s.max > 0.0 ? normalizedFromValue(s, 0.0) : 0.0;
            knob(t, playKnobRect(i), turn, zero, pk.label, effectOff ? std::string("off") : text(pk.param, turn), mHold == Hold::PlayKnob && mHeld == i, effectOff ? 0.35 : 1.0, k);
        }
    }

    void PulsarCompact::edit(IRenderTarget &t)
    {
        const double k = mK;
        // ── the tab's groups, and this group's controls: they change through their opacity ──
        t.pushLayer(mPage.fade.value());
        const Tab &tab = mTabs[(size_t)mPageTab];
        for (int g = 0; g < groupCount(); ++g)
        {
            const Group &grp = mGroups[(size_t)tab.groups[(size_t)g]];
            const Rect r = groupRect(g);
            const bool on = g == mPageGroup;
            fillRR(t, r, 9.0 * k, on ? neon::a(neon::cyan(), 0.14) : neon::glass(0.04));
            strokeRR(t, r, 9.0 * k, on ? neon::cyan() : neon::glass(0.12), 1.0);
            const bool lamp = grp.power >= 0;
            const double lit = lamp && mEngine.value(grp.power) >= 0.5 ? 1.0 : 0.0;
            if (lamp && r.w > 70.0 * k)
            {
                // a module's own switch shows on its key: lit, it sounds
                t.setFill(lerpColor(neon::glass(0.18), neon::magenta(), lit));
                disc(t, r.x + 11.0 * k, r.y + r.h * 0.5, 3.2 * k);
                t.fillPath();
            }
            const double inset = lamp && r.w > 70.0 * k ? 14.0 * k : 0.0;
            centred(t, grp.name, Rect{r.x + inset, r.y, r.w - inset, r.h}, 10.5 * k, font::sansSemiBold(),
                    on ? palette::foreground() : lamp && lit < 0.5 ? neon::a(neon::muted(), 0.8) : neon::a(neon::text(), 0.9), 0.6 * k);
            if (lamp && r.w <= 70.0 * k && lit > 0.5) line(t, r.x + 10.0 * k, r.bottom() - 4.0 * k, r.right() - 10.0 * k, r.bottom() - 4.0 * k, neon::magenta(), 2.0 * k);
        }
        for (int i = 0; i < controlCount(); ++i)
        {
            const Ctl &c = mCtls[(size_t)i];
            const ParamSpec &s = spec(c.param);
            const Rect cell = controlRect(i);
            if (c.kind == Ctl::Knob)
            {
                const double turn = mShown[(size_t)c.param].value();
                const double zero = s.min < 0.0 && s.max > 0.0 ? normalizedFromValue(s, 0.0) : 0.0;
                knob(t, cell, turn, zero, s.label, text(c.param, turn), mHold == Hold::Knob && mHeld == c.param, 1.0, k);
                continue;
            }
            t.setFill(neon::a(neon::muted(), 0.95));
            t.drawText(upper(s.label), cell.x + 2.0 * k, cell.y + 11.0 * k, 9.5 * k, font::sansSemiBold(), 1.2 * k);
            if (c.kind == Ctl::Keys)
            {
                const double at = mShown[(size_t)c.param].value(); // the light slides from the old choice to the new
                for (int ch = 0; ch < (int)s.choices.size(); ++ch)
                    key(t, choiceRect(i, ch), upper(s.choices[(size_t)ch]), std::clamp(1.0 - std::fabs(at - ch), 0.0, 1.0), k, 10.5);
            }
            else
            {
                const Rect body = D(c.x, c.y + 18.0, c.w, c.h - 18.0);
                fillRR(t, body, 9.0 * k, neon::display());
                strokeRR(t, body, 9.0 * k, mHold == Hold::Step && mHeld == i ? neon::cyan() : neon::glass(0.16), 1.0);
                const int cur = std::clamp((int)std::lround(mEngine.value(c.param)), 0, (int)s.choices.size() - 1);
                triangle(t, stepRect(i, -1).x + stepRect(i, -1).w * 0.5, body.y + body.h * 0.5, 6.0 * k, -1, neon::a(neon::muted(), cur > 0 ? 0.95 : 0.3));
                triangle(t, stepRect(i, 1).x + stepRect(i, 1).w * 0.5, body.y + body.h * 0.5, 6.0 * k, 1, neon::a(neon::muted(), cur + 1 < (int)s.choices.size() ? 0.95 : 0.3));
                centred(t, s.choices[(size_t)cur], Rect{body.x + 48.0 * k, body.y, body.w - 96.0 * k, body.h}, 12.5 * k, font::mono(), neon::cyan());
            }
        }
        t.popLayer();

        // ── the tabs along the bottom: the light slides to the one shown ──
        for (int n = 0; n < tabCount(); ++n)
        {
            const Rect r = tabRect(n);
            const double on = std::clamp(1.0 - std::fabs(mTabAt.value() - n), 0.0, 1.0);
            fillRR(t, r, 10.0 * k, lerpColor(neon::glass(0.05), neon::a(neon::magenta(), 0.26), on));
            strokeRR(t, r, 10.0 * k, lerpColor(neon::glass(0.14), neon::magenta(), on), 1.0);
            centred(t, mTabs[(size_t)n].title, r, 11.5 * k, font::sansSemiBold(), lerpColor(neon::a(neon::text(), 0.85), palette::foreground(), on), 1.2 * k);
        }
    }

    void PulsarCompact::browser(IRenderTarget &t)
    {
        const double k = mK;
        const auto &list = mDeck.presetList();
        for (int c = 0; c < mDeck.categoryCount(); ++c)
        {
            const Rect r = categoryRect(c);
            const bool on = c == mCat;
            fillRR(t, r, 9.0 * k, on ? neon::a(neon::magenta(), 0.24) : neon::glass(0.04));
            strokeRR(t, r, 9.0 * k, on ? neon::magenta() : neon::glass(0.1), 1.0);
            const std::string count = std::to_string(mDeck.categorySize(c));
            const double cw = t.measureText(count, 10.0 * k, font::mono());
            t.setFill(on ? palette::foreground() : neon::a(neon::text(), 0.88));
            t.drawText(textfit::ellipsize(t, mDeck.categoryName(c), r.w - 36.0 * k - cw, 13.0 * k, font::sansSemiBold()), r.x + 14.0 * k, textfit::baseline(r.y + r.h * 0.5, 13.0 * k), 13.0 * k, font::sansSemiBold());
            t.setFill(neon::a(neon::muted(), 0.9));
            t.drawText(count, r.right() - 12.0 * k - cw, textfit::baseline(r.y + r.h * 0.5, 10.0 * k), 10.0 * k, font::mono());
        }
        // what Save would do, said where it is done
        const int cur = mDeck.preset();
        const bool mine = cur >= 0 && cur < (int)list.size() && !list[(size_t)cur].init && !list[(size_t)cur].factory;
        t.setFill(neon::title());
        t.drawText(upper(mDeck.categoryCount() > 0 ? mDeck.categoryName(mCat) : std::string()), D(228.0, 0, 0, 0).x, textfit::baseline(D(0, 84.0, 0, 0).y, 11.0 * k), 11.0 * k, font::sansSemiBold(), 1.6 * k);
        key(t, saveRect(0), "SAVE", 0.0, k, 11.0);
        key(t, saveRect(1), mine ? "SAVE AS NEW" : "SAVE A COPY", 0.0, k, 11.0);

        const Rect lr = listRect();
        t.save();
        t.clipRect(lr.x, lr.y, lr.w, lr.h);
        const auto r = rows();
        for (int i = 0; i < (int)r.size(); ++i)
        {
            const Rect row = presetRowRect(i);
            if (row.bottom() < lr.y || row.y > lr.bottom()) continue;
            const bool playing = r[(size_t)i] == cur;
            fillRR(t, row, 9.0 * k, playing ? neon::a(neon::cyan(), 0.14) : neon::glass(0.03));
            if (playing) strokeRR(t, row, 9.0 * k, neon::a(neon::cyan(), 0.6), 1.0);
            t.setFill(playing ? neon::cyan() : neon::a(neon::text(), 0.92));
            t.drawText(textfit::ellipsize(t, list[(size_t)r[(size_t)i]].name, row.w - 28.0 * k, 14.0 * k, font::sans()), row.x + 14.0 * k, textfit::baseline(row.y + row.h * 0.5, 14.0 * k), 14.0 * k, font::sans());
        }
        t.restore();
        // where the list is, when it is longer than the screen
        if (listMax() > 0.0)
        {
            const double all = (double)r.size() * kRowH, share = 362.0 / all, at = mListScroll / all;
            fillRR(t, D(790.0, 112.0 + at * 362.0, 3.0, share * 362.0), 1.5 * k, neon::a(neon::cyan(), 0.5));
        }
    }
}
}
