#include "PulsarLab.h"
#include "../../../app/widgets/AnalogFace.h" // responseDb: the filter's own documented curve
#include "../../../app/widgets/ParamFormat.h"
#include "../../../app/widgets/ParamMenu.h"
#include "../../../../interstellar/app/widgets/TextFit.h"
#include "../../../../../core/DigitalSignalProcessing/src/functional/MonotoneCurve.h" // an LFO's curve: the function the engine plays
#include "generator/Wavetable.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace arstro
{
namespace solaris_ui
{
    using namespace artboard;
    namespace textfit = interstellar_v1::textfit;
    using paramfmt::formatValue;
    using paramfmt::fromUnit;
    using paramfmt::storeText;
    using paramfmt::toUnit;

    namespace
    {
        constexpr double kPi = 3.14159265358979323846;
        // the lab's own hues (app/Theme.h `lab::` — one per kind of thing, said there)
        Color cBg() { return lab::bg(); }
        Color cPanel() { return lab::panel(); }
        Color cWell() { return lab::well(); }
        Color cLine() { return lab::line(); }
        Color cLine2() { return lab::line2(); }
        Color cText() { return lab::text(); }
        Color cMuted() { return lab::muted(); }
        Color cDim() { return lab::dim(); }
        Color cLevel() { return lab::level(); }
        Color cEnv() { return lab::env(); }
        Color cLfo() { return lab::lfo(); }
        Color cMacro() { return lab::macro(); }
        Color cKey() { return lab::key(); }
        Color A(Color c, double a) { c.a *= a; return c; }

        constexpr double kTop = 40.0, kBody = 452.0;      // the top bar's bottom; the band's top
        // R-UI-36e (the user chose it from five): ONE WALL, ONE FLOOR. The sources are the whole top left — the two oscillators
        // and, under them, the sub's strip — up to a wall at 660 that runs to the bottom of the page; the filter and the amp
        // share a row over the modulation and its macros (a second wall at 960), and the floor at 452 runs from edge to edge
        constexpr double kWall = 660.0, kWall2 = 960.0, kMid = 246.0;
        constexpr double kOscY = 64.0, kOscH = 149.0, kSubY = 362.0, kOscScreenW = 378.0;
        constexpr double kRackW = 250.0, kFxW = 410.0, kFxPic = 190.0;
        const Rect kEq{846.0, 504.0, 150.0, 82.0};
        const Rect kRange{1008.0, 504.0, 160.0, 124.0};
        
        
        
        

        struct Slot { const char *prefix, *title; };
        const Slot kRack[] = {{"dist", "Distortion"}, {"crush", "Crusher"}, {"vowel", "Vowel"}, {"fxfilter", "FX Filter"}, {"comp", "Multiband"},
                              {"pump", "Pump"}, {"phaser", "Phaser"}, {"flanger", "Flanger"}, {"chorus", "Chorus"}, {"delay", "Delay"},
                              {"reverb", "Reverb"}, {"tone", "Tone"}, {"width", "Width"}};
        const char *slotTitle(const std::string &p)
        {
            for (const auto &s : kRack)
                if (p == s.prefix) return s.title;
            return "";
        }

        void text(IRenderTarget &t, const std::string &s, double x, double base, double size, const std::string &font, const Color &c, double track = 0.0)
        {
            t.setFill(c);
            t.drawText(s, x, base, size, font, track);
        }
        double textW(IRenderTarget &t, const std::string &s, double size, const std::string &font, double track = 0.0) { return t.measureText(s, size, font, track); }
        void textR(IRenderTarget &t, const std::string &s, double right, double base, double size, const std::string &font, const Color &c)
        {
            text(t, s, right - textW(t, s, size, font), base, size, font, c);
        }
        void textC(IRenderTarget &t, const std::string &s, double cx, double base, double size, const std::string &font, const Color &c)
        {
            text(t, s, cx - 0.5 * textW(t, s, size, font), base, size, font, c);
        }
        void fill(IRenderTarget &t, const Rect &r, const Color &c)
        {
            t.setFill(c);
            t.beginPath();
            t.moveTo(r.x, r.y); t.lineTo(r.right(), r.y); t.lineTo(r.right(), r.bottom()); t.lineTo(r.x, r.bottom());
            t.closePath();
            t.fillPath();
        }
        void stroke(IRenderTarget &t, const Rect &r, const Color &c, double w = 1.0)
        {
            t.setStroke(c, w);
            t.beginPath();
            t.moveTo(r.x + 0.5, r.y + 0.5); t.lineTo(r.right() - 0.5, r.y + 0.5); t.lineTo(r.right() - 0.5, r.bottom() - 0.5); t.lineTo(r.x + 0.5, r.bottom() - 0.5);
            t.closePath();
            t.strokePath();
        }
        void line(IRenderTarget &t, double x0, double y0, double x1, double y1, const Color &c, double w = 1.0)
        {
            t.setStroke(c, w);
            t.beginPath();
            t.moveTo(x0, y0); t.lineTo(x1, y1);
            t.strokePath();
        }
        void poly(IRenderTarget &t, const std::vector<Point> &p, const Color &c, double w)
        {
            if (p.size() < 2) return;
            t.setStroke(c, w);
            t.beginPath();
            t.moveTo(p[0].x, p[0].y);
            for (size_t k = 1; k < p.size(); ++k) t.lineTo(p[k].x, p[k].y);
            t.strokePath();
        }
        /** A dial's arc as a polyline: `a` … `b` of its 270° travel (0 lower left, clockwise). */
        void arc(IRenderTarget &t, double cx, double cy, double r, double a, double b, const Color &c, double w)
        {
            if (b < a) std::swap(a, b);
            if (b - a < 1e-4) return;
            const double from = 0.75 * kPi + 1.5 * kPi * a, to = 0.75 * kPi + 1.5 * kPi * b;
            const int n = std::max(2, (int)std::ceil((to - from) / (kPi / 40.0)));
            t.setStroke(c, w);
            t.beginPath();
            for (int k = 0; k <= n; ++k)
            {
                const double ang = from + (to - from) * k / n, x = cx + r * std::cos(ang), y = cy + r * std::sin(ang);
                if (k == 0) t.moveTo(x, y);
                else t.lineTo(x, y);
            }
            t.strokePath();
        }
        /** A step's arrow (the suite's font has no triangle): drawn. */
        void tri(IRenderTarget &t, double cx, double cy, int dir, const Color &c)
        {
            t.setFill(c);
            t.beginPath();
            t.moveTo(cx + 3.0 * dir, cy); t.lineTo(cx - 2.5 * dir, cy - 3.5); t.lineTo(cx - 2.5 * dir, cy + 3.5);
            t.closePath();
            t.fillPath();
        }
        void screen(IRenderTarget &t, const Rect &r)
        {
            fill(t, r, cWell());
            stroke(t, r, cLine());
        }
        /** A major section: its number, its name. */
        void major(IRenderTarget &t, const char *n, const std::string &title, double x, double y)
        {
            text(t, n, x + 12.0, y + 20.0, 10.0, font::mono(), cMuted());
            text(t, title, x + 12.0 + std::max(22.0, textW(t, n, 10.0, font::mono()) + 9.0), y + 20.5, 12.0, font::sansSemiBold(), cText(), 2.2);
        }
        /** A minor heading: small, muted, a rule to the right. */
        void minor(IRenderTarget &t, const std::string &title, double x, double base, double right, const std::string &extra = std::string())
        {
            text(t, title, x, base, 9.0, font::sansMedium(), cMuted(), 1.4);
            double at = x + textW(t, title, 9.0, font::sansMedium(), 1.4) + 8.0;
            if (!extra.empty())
            {
                text(t, extra, at, base, 9.0, font::sans(), cDim());
                at += textW(t, extra, 9.0, font::sans()) + 8.0;
            }
            if (right > at) line(t, at, base - 3.0, right, base - 3.0, cLine());
        }

        std::string suffixOf(const std::string &n) { const auto d = n.rfind('.'); return d == std::string::npos ? n : n.substr(d + 1); }
        std::string prefixOf(const std::string &n) { const auto d = n.find('.'); return d == std::string::npos ? std::string() : n.substr(0, d); }
        // the short names a player reads on the face — words, so the table's (lang/*.strings); named here for the table
        [[maybe_unused]] const char *const kWords[] = {N_("noise"), N_("oct"), N_("semi"), N_("fine"), N_("pos"), N_("width"), N_("uni"), N_("det"), N_("blend"), N_("sprd"), N_("level"), N_("res"), N_("drv"), N_("atk"), N_("dec"), N_("sus"), N_("rel"), N_("vol"), N_("rate"), N_("fbk"), N_("hicut"), N_("thr"), N_("key"), N_("vel"), N_("amt"), N_("env>pos"), N_("cutoff"), N_("tone"), N_("mix"), N_("depth"), N_("size"), N_("time"), N_("bits"), N_("vowel"), N_("ratio"), N_("gain"), N_("low"), N_("high"), N_("glide"), N_("bend"), N_("drift"), N_("pitch"), N_("amp"), N_("fade"), N_("mode"), N_("phase"), N_("tri"), N_("harm"), N_("form"), N_("sqr"), N_("lp24"), N_("lp12"), N_("bp12"), N_("hp12"), N_("4 bar"), N_("2 bar"), N_("free"), N_("out")};
        /** A parameter's name on the face: short, lower case (the user: "position -> pos, drive -> drv"). */
        std::string shortName(const std::string &param)
        {
            static const std::pair<const char *, const char *> k[] = {
                {"octave", "oct"}, {"position", "pos"}, {"unison", "uni"}, {"detune", "det"}, {"spread", "sprd"}, {"resonance", "res"}, {"drive", "drv"},
                {"attack", "atk"}, {"decay", "dec"}, {"sustain", "sus"}, {"release", "rel"}, {"volume", "vol"}, {"feedback", "fbk"}, {"highcut", "hicut"},
                {"threshold", "thr"}, {"keytrack", "key"}, {"velocity", "vel"}, {"amount", "amt"}, {"posenv", "env>pos"}, {"noise", "noise"}};
            const std::string s = suffixOf(param);
            for (const auto &e : k)
                if (s == e.first) return tr(e.second);
            return tr(s); // (the table's: a short name is a word a player reads — lang/*.strings)
        }
        std::string shortChoice(const std::string &c)
        {
            static const std::pair<const char *, const char *> k[] = {
                {"triangle", "tri"}, {"harmonics", "harm"}, {"formant", "form"}, {"square", "sqr"}, {"lowpass 24", "lp24"}, {"lowpass 12", "lp12"},
                {"bandpass 12", "bp12"}, {"highpass 12", "hp12"}, {"4 bars", "4 bar"}, {"2 bars", "2 bar"}};
            for (const auto &e : k)
                if (c == e.first) return tr(e.second);
            return c;
        }
        Color sourceColor(const std::string &s)
        {
            if (s.rfind("env", 0) == 0) return cEnv();
            if (s.rfind("lfo", 0) == 0) return cLfo();
            if (s.rfind("macro", 0) == 0) return cMacro();
            if (s == "vel" || s == "pitch") return cKey();
            return cMuted(); // the mod wheel
        }
        void sourceRange(const std::string &s, double &lo, double &hi)
        {
            lo = 0.0; hi = 1.0;
            if (s.rfind("lfo", 0) == 0 || s == "pitch") lo = -1.0;
        }
        /** "env 1" ↔ env1, "mod wheel" ↔ wheel: a source as an equation writes it. */
        std::string token(const std::string &source)
        {
            if (source == "mod wheel") return "wheel";
            std::string o;
            for (char c : source)
                if (c != ' ') o.push_back(c);
            return o;
        }
        std::string quoted(const std::string &v) { return v.find(' ') != std::string::npos ? "\"" + v + "\"" : v; }
        double waveAt(const std::string &w, double p)
        {
            p -= std::floor(p);
            if (w == "saw") return 2.0 * p - 1.0;
            if (w == "pulse" || w == "square") return p < 0.5 ? 1.0 : -1.0;
            if (w == "triangle") return 1.0 - 4.0 * std::fabs(p - 0.5);
            return std::sin(2.0 * kPi * p);
        }
        Rect cell(const Rect &area, int cols, int k, double h = 60.0)
        {
            const double w = area.w / cols;
            return Rect{area.x + w * (k % cols), area.y + (k / cols) * (h + (area.h > h ? (area.h - 2.0 * h) : 0.0)), w, h};
        }
    }

    PulsarLab::PulsarLab(PulsarLabHost host) : mHost(std::move(host))
    {
        width.set(kW);
        height.set(kH);
    }

    // ── the model ───────────────────────────────────────────────────────────────────────────

    void PulsarLab::bind(const solaris::DeviceModel &d, const std::vector<solaris::BindingModel> &bindings)
    {
        mTables = d.tables;
        mLastChanged = d.lastChanged;
        mLabels.clear();
        for (const auto &kv : d.labels) mLabels[kv.first] = kv.second;
        if (mOrder.size() != d.params.size())
        {
            mOrder.clear();
            for (const auto &p : d.params) mOrder.push_back(p.name);
        }
        for (const auto &p : d.params)
        {
            Prm &q = mP[p.name];
            q.spec = p;
            q.bound = !p.formula.empty();
            double v = p.value;
            if (q.bound)
                for (const auto &b : bindings) // a bound value: what it evaluates to now (R-MIX-16)
                    if (b.address == d.id + "." + p.name) v = b.live;
            q.pos = p.choices.empty() ? toUnit(p, v) : 0.0;
        }
        // the routes, by what they move (the page asks for a control's every frame: read once here)
        mRoutes.clear();
        for (int k = 1; k <= kSlots; ++k)
        {
            const std::string m = "mod" + std::to_string(k);
            if (choice(m + ".source") <= 0 || choice(m + ".dest") <= 0) continue;
            mRoutes[choiceName(m + ".dest")].push_back(Term{k, choiceName(m + ".source"), value(m + ".amount")});
        }
        if (mFxSel.empty() || std::find_if(std::begin(kRack), std::end(kRack), [&](const Slot &s) { return mFxSel == s.prefix; }) == std::end(kRack))
        {
            const auto r = rack();
            mFxSel = r.empty() ? std::string() : r.front();
        }
        layout();
    }

    const PulsarLab::Prm *PulsarLab::prm(const std::string &n) const { const auto it = mP.find(n); return it == mP.end() ? nullptr : &it->second; }
    PulsarLab::Prm *PulsarLab::prm(const std::string &n) { const auto it = mP.find(n); return it == mP.end() ? nullptr : &it->second; }
    double PulsarLab::value(const std::string &n, double fb) const { const Prm *p = prm(n); return p ? p->spec.value : fb; }
    double PulsarLab::live(const std::string &n, double fb) const { const Prm *p = prm(n); return p ? (p->spec.choices.empty() ? fromUnit(p->spec, p->shown.value()) : p->spec.value) : fb; }
    int PulsarLab::choice(const std::string &n) const { return (int)std::lround(value(n)); }
    std::string PulsarLab::choiceName(const std::string &n) const
    {
        const Prm *p = prm(n);
        const int k = choice(n);
        return p && k >= 0 && k < (int)p->spec.choices.size() ? p->spec.choices[(size_t)k] : std::string();
    }
    double PulsarLab::litAmount(const std::string &n) const { const Prm *p = prm(n); return p ? p->lit.value() : 0.0; }
    std::string PulsarLab::readout(const std::string &n) const
    {
        const Prm *p = prm(n);
        if (!p) return std::string();
        if (p->bound) return bindingText(p->spec.formula);
        if (!p->spec.choices.empty()) return choiceName(n);
        return formatValue(p->spec, p->spec.value);
    }
    double PulsarLab::shownPos(const std::string &n) const { const Prm *p = prm(n); return p ? p->shown.value() : 0.0; }
    int PulsarLab::macroCount() const { return std::clamp((int)std::lround(value("macro.count", 4.0)), 4, 20); }

    std::vector<PulsarLab::Term> PulsarLab::terms(const std::string &param) const
    {
        const auto it = mRoutes.find(param);
        return it == mRoutes.end() ? std::vector<Term>() : it->second;
    }
    void PulsarLab::queue(const std::string &assignments)
    {
        // R-UI-36b: the hand moves the CONTROL every event; the song hears of it a frame at most — the newest value only
        mPending = assignments;
        if (mNow - mSentAt >= kSendMs) flush();
    }
    void PulsarLab::flush()
    {
        if (mPending.empty()) return;
        const std::string line = std::move(mPending);
        mPending.clear();
        mSentAt = mNow;
        if (mHost.set) mHost.set(line);
    }
    void PulsarLab::wheel(Scroll &sc, int step)
    {
        sc.to += step;
        layout(); // (it holds `to` inside the list)
        sc.at.animateTo((double)sc.to, motion::kCatchUpMs, Easing::EaseOutCubic, mNow);
    }
    std::string PulsarLab::macroName(int k) const
    {
        const auto it = mLabels.find("macro." + std::to_string(k));
        return it != mLabels.end() && !it->second.empty() ? it->second : "macro " + std::to_string(k);
    }
    int PulsarLab::routeCount(const std::string &param) const { return (int)terms(param).size(); }
    bool PulsarLab::routable(const std::string &param) const
    {
        const Prm *d = prm("mod1.dest");
        return d && std::find(d->spec.choices.begin(), d->spec.choices.end(), param) != d->spec.choices.end();
    }
    void PulsarLab::route(const std::string &param, const std::string &source)
    {
        if (!routable(param)) return;
        for (const auto &t : terms(param))
            if (t.source == source) return; // it moves it already
        for (int k = 1; k <= kSlots; ++k)
        {
            const std::string m = "mod" + std::to_string(k);
            if (choice(m + ".source") > 0 && choice(m + ".dest") > 0) continue;
            send(m + ".source=" + quoted(source) + " " + m + ".dest=" + param + " " + m + ".amount=" + (source.rfind("lfo", 0) == 0 ? "0.2" : "0.4"));
            mSel = param;
            return;
        }
    }
    std::string PulsarLab::equation(const std::string &param) const
    {
        std::string o;
        char b[32];
        for (const auto &t : terms(param))
        {
            o += o.empty() ? (t.amount < 0 ? "-" : "") : (t.amount < 0 ? " - " : " + ");
            std::snprintf(b, sizeof b, "%.2f", std::fabs(t.amount));
            o += token(t.source) + "*" + b;
        }
        return o;
    }
    bool PulsarLab::setEquation(const std::string &param, const std::string &typed)
    {
        // a sum of sources, each scaled: [+|-] [n *] source [* n] … — the three parameters of a route, written as text
        mEqError.clear();
        const Prm *src = prm("mod1.source");
        if (!src || !routable(param)) { mEqError = tr(N_("this control cannot be modulated")); return false; }
        std::string s;
        for (char c : typed)
            if (!std::isspace((unsigned char)c)) s.push_back((char)std::tolower((unsigned char)c));
        std::vector<std::pair<std::string, double>> want;
        size_t i = 0;
        auto number = [&](double &v) {
            size_t n = 0;
            try { v = std::stod(s.substr(i), &n); } catch (...) { return false; }
            i += n;
            return n > 0;
        };
        while (i < s.size())
        {
            double sign = 1.0, coef = 1.0;
            if (s[i] == '+') ++i;
            else if (s[i] == '-') { sign = -1.0; ++i; }
            if (i < s.size() && (std::isdigit((unsigned char)s[i]) || s[i] == '.'))
            {
                if (!number(coef) || i >= s.size() || s[i] != '*') { mEqError = fillIn(tr(N_("not understood: {1}")), typed); return false; }
                ++i;
            }
            size_t j = i;
            while (j < s.size() && std::isalnum((unsigned char)s[j])) ++j;
            const std::string tok = s.substr(i, j - i);
            std::string source;
            for (size_t k = 1; k < src->spec.choices.size(); ++k)
                if (token(src->spec.choices[k]) == tok) source = src->spec.choices[k];
            if (source.empty()) { mEqError = fillIn(tr(N_("not understood: {1}")), tok.empty() ? typed : tok); return false; }
            i = j;
            if (i < s.size() && s[i] == '*')
            {
                ++i;
                double c2 = 1.0;
                if (!number(c2)) { mEqError = fillIn(tr(N_("not understood: {1}")), typed); return false; }
                coef *= c2;
            }
            want.emplace_back(source, std::clamp(sign * coef, -1.0, 1.0));
        }
        // the slots it has are written over first, then free ones; what is left of its own is cleared — ONE line
        std::vector<int> slots;
        for (const auto &t : terms(param)) slots.push_back(t.slot);
        for (int k = 1; k <= kSlots && slots.size() < want.size(); ++k)
        {
            const std::string m = "mod" + std::to_string(k);
            if ((choice(m + ".source") <= 0 || choice(m + ".dest") <= 0) && std::find(slots.begin(), slots.end(), k) == slots.end()) slots.push_back(k);
        }
        if (slots.size() < want.size()) { mEqError = tr(N_("no free route: all 32 are in use")); return false; }
        std::string out;
        for (size_t k = 0; k < slots.size(); ++k)
        {
            const std::string m = "mod" + std::to_string(slots[k]);
            if (!out.empty()) out += " ";
            if (k < want.size()) out += m + ".source=" + quoted(want[k].first) + " " + m + ".dest=" + param + " " + m + ".amount=" + storeText(std::round(want[k].second * 100.0) / 100.0, false);
            else out += m + ".source=none " + m + ".dest=none " + m + ".amount=0";
        }
        if (!out.empty()) send(out);
        return true;
    }

    std::vector<std::string> PulsarLab::rack() const
    {
        // in it: put there, or switched on (a song from before the rack) — in the order of the slots' places
        std::vector<std::string> in;
        for (const auto &s : kRack)
            if (choice(std::string(s.prefix) + ".rack") > 0 || choice(std::string(s.prefix) + ".on") > 0) in.push_back(s.prefix);
        std::stable_sort(in.begin(), in.end(), [this](const std::string &a, const std::string &b) {
            const double pa = value(a + ".place"), pb = value(b + ".place");
            if (pa != pb) return pa < pb;
            const Prm *qa = prm(a + ".place"), *qb = prm(b + ".place");
            return (qa ? qa->spec.def : 0.0) < (qb ? qb->spec.def : 0.0);
        });
        return in;
    }

    std::vector<std::string> PulsarLab::voiceParams() const
    {
        // everything the page does not show, so nothing of the instrument is out of reach (the VOICE sheet)
        static const char *groups[] = {"voice", "vibrato", "penv", "lfo", "fenv"};
        static const char *extra[] = {"filter.env", "filter.keytrack", "filter.velocity", "osc1.posenv", "osc2.posenv", "velocity"};
        std::vector<std::string> out;
        for (const auto &n : mOrder)
        {
            bool take = false;
            for (const char *g : groups) take |= prefixOf(n) == g;
            for (const char *e : extra) take |= n == e;
            if (take) out.push_back(n);
        }
        return out;
    }

    // ── presets ─────────────────────────────────────────────────────────────────────────────

    void PulsarLab::reloadPresets()
    {
        // what plays is known by its NAME: a preset just saved is in the host's list only once the host has read it again
        const std::string playing = mPreset >= 0 && mPreset < (int)mPresets.size() ? mPresets[(size_t)mPreset].name : mPresetName;
        mPresets = mPresetHost ? mPresetHost->presets() : std::vector<PulsarPreset>();
        bool hasInit = false;
        for (const auto &q : mPresets) hasInit |= q.init;
        if (mPresetHost && !hasInit)
        {
            PulsarPreset init; // the default is always there to go back to (R-PRESET-4)
            init.name = "Init"; init.init = true;
            mPresets.insert(mPresets.begin(), init);
        }
        mCats.clear();
        for (auto &q : mPresets)
        {
            if (q.category.empty()) q.category = q.init ? "Init" : "User";
            if (std::find(mCats.begin(), mCats.end(), q.category) == mCats.end()) mCats.push_back(q.category);
        }
        // the default's folder first, then by name — and in a folder, by name: the order a step walks
        std::sort(mCats.begin(), mCats.end(), [](const std::string &a, const std::string &b) { return a == "Init" ? b != "Init" : b == "Init" ? false : a < b; });
        std::stable_sort(mPresets.begin(), mPresets.end(), [](const PulsarPreset &a, const PulsarPreset &b) { return a.name < b.name; });
        mPreset = -1;
        for (int i = 0; i < (int)mPresets.size(); ++i)
            if (!playing.empty() && mPresets[(size_t)i].name == playing) mPreset = i;
        if (mPreset < 0 && mPresetHost && mPresetName == "Init") mPresetName = mPresetHost->startName();
        if (mCat >= (int)mCats.size()) mCat = 0;
    }
    std::vector<int> PulsarLab::inFolder(int k) const
    {
        std::vector<int> out;
        if (k < 0 || k >= (int)mCats.size()) return out;
        for (int i = 0; i < (int)mPresets.size(); ++i)
            if (mPresets[(size_t)i].category == mCats[(size_t)k]) out.push_back(i);
        return out;
    }
    std::vector<std::string> PulsarLab::folderPresets(int k) const
    {
        std::vector<std::string> out;
        for (int i : inFolder(k)) out.push_back(mPresets[(size_t)i].name);
        return out;
    }
    bool PulsarLab::loadPreset(int index)
    {
        if (!mPresetHost || index < 0 || index >= (int)mPresets.size()) return false;
        std::string shown, err;
        if (!mPresetHost->loadPreset(mPresets[(size_t)index], shown, err)) { mPresetError = mPresets[(size_t)index].name + ": " + err; return false; }
        mPreset = index;
        mPresetName = shown.empty() ? mPresets[(size_t)index].name : shown;
        mPresetError.clear();
        for (int k = 0; k < (int)mCats.size(); ++k)
            if (mCats[(size_t)k] == mPresets[(size_t)index].category) mCat = k;
        return true;
    }
    bool PulsarLab::stepPreset(int dir)
    {
        // within the playing preset's folder (the one shown when none plays), in the listed order; it stops at the ends
        reloadPresets();
        int folder = mCat;
        if (mPreset >= 0)
            for (int k = 0; k < (int)mCats.size(); ++k)
                if (mCats[(size_t)k] == mPresets[(size_t)mPreset].category) folder = k;
        const auto in = inFolder(folder);
        if (in.empty()) return false;
        const auto at = std::find(in.begin(), in.end(), mPreset);
        int next;
        if (at == in.end()) next = dir > 0 ? 0 : (int)in.size() - 1;
        else next = (int)(at - in.begin()) + (dir > 0 ? 1 : -1);
        if (next < 0 || next >= (int)in.size()) return false;
        const bool ok = loadPreset(in[(size_t)next]);
        layout();
        return ok;
    }
    bool PulsarLab::saveAs(const std::string &raw)
    {
        std::string name = raw;
        const auto a = name.find_first_not_of(' '), b = name.find_last_not_of(' ');
        name = a == std::string::npos ? std::string() : name.substr(a, b - a + 1);
        if (!mPresetHost || name.empty()) return false;
        bool mine = false;
        for (const auto &q : mPresets)
        {
            if (q.name != name) continue;
            if (q.init) { mPresetError = tr(N_("Init is the default: save under another name")); return false; }
            if (q.factory) { mPresetError = tr(N_("a factory preset has that name: save under another")); return false; }
            mine = true;
        }
        if (name == "Init") { mPresetError = tr(N_("Init is the default: save under another name")); return false; }
        std::string err;
        if (!mPresetHost->savePreset(name, mine, err)) { mPresetError = err; return false; } // the user's own of that name: written over
        mPresetError.clear();
        mPresetName = name;
        mPreset = -1; // what plays now is the one just named (found by that name once the host lists it)
        reloadPresets();
        for (int i = 0; i < (int)mPresets.size(); ++i)
            if (mPresets[(size_t)i].name == name && !mPresets[(size_t)i].factory) mPreset = i;
        if (mPreset >= 0)
            for (int k = 0; k < (int)mCats.size(); ++k)
                if (mCats[(size_t)k] == mPresets[(size_t)mPreset].category) mCat = k;
        layout();
        return true;
    }
    bool PulsarLab::savePreset()
    {
        reloadPresets(); // (a save changes the machine's presets, not the song: no model change brings the list — read now)
        const PulsarPreset *cur = mPreset >= 0 && mPreset < (int)mPresets.size() ? &mPresets[(size_t)mPreset] : nullptr;
        if (cur && !cur->init && !cur->factory) return saveAs(cur->name); // the user's own: written over
        // the default and the shipped are never written over: a copy, named
        if (!mHost.ask)
        {
            // no keys to type on (the touch screen): the copy names itself — "<name> 2", "<name> 3" …
            const std::string base = cur && !cur->init ? cur->name : std::string("My Sound");
            for (int k = 2; k < 100; ++k)
            {
                const std::string name = base + " " + std::to_string(k);
                bool taken = false;
                for (const auto &q : mPresets) taken |= q.name == name;
                if (!taken) return saveAs(name);
            }
            return false;
        }
        if (mHost.ask)
        {
            const Point at = worldTransform().apply(Point{mSaveAsR.x, mSaveAsR.bottom()});
            mHost.ask(cur && !cur->init ? cur->name + " 2" : std::string("My Sound"), at, [this](const std::string &typed) { if (!typed.empty()) saveAs(typed); });
        }
        return false;
    }
    Rect PulsarLab::presetStepRect(int dir) const { return dir < 0 ? mPrev : mNext; }
    Rect PulsarLab::presetNameRect() const { return mName; }
    Rect PulsarLab::saveRect(int which) const { return which == 0 ? mSaveR : mSaveAsR; }
    Rect PulsarLab::folderRect(int k) const
    {
        for (const auto &h : mOver)
            if (h.kind == Hit::Folder && h.i == k) return h.r;
        return Rect{};
    }
    Rect PulsarLab::presetRowRect(const std::string &name) const
    {
        for (const auto &h : mOver)
            if (h.kind == Hit::PresetRow && h.a == name) return h.r;
        return Rect{};
    }

    // ── where things are ────────────────────────────────────────────────────────────────────

    void PulsarLab::layout()
    {
        if (mCompact) { layoutCompact(); return; }
        mHits.clear();
        mOver.clear();
        mInto = &mHits;
        add(Hit::PresetStep, mPrev, std::string(), -1);
        add(Hit::Presets, mName);
        add(Hit::PresetStep, mNext, std::string(), 1);
        add(Hit::Save, mSaveR);
        add(Hit::SaveAs, mSaveAsR);
        add(Hit::Voice, Rect{1082.0, 7.0, 54.0, 26.0});
        add(Hit::Help, Rect{1142.0, 7.0, 26.0, 26.0});
        mBar = mHits.size();
        mPlot = Rect{kWall + 12.0, 88.0, kWall2 - kWall - 24.0, 70.0};
        mCutoff = Rect{mPlot.x, mPlot.bottom(), mPlot.w, 16.0};
        mLfoScreen = Rect{kWall + 12.0, kMid + 54.0, kWall2 - kWall - 24.0, 84.0}; // the one screen of 04: the envelope's, or the LFO's
        mSync = Rect{kWall + 112.0, kMid + 172.0, kWall2 - kWall - 124.0, 14.0};
        mMacroList = Rect{kWall2 + 12.0, kMid + 24.0, kW - kWall2 - 24.0, 168.0}; // eight rows
        mRackList = Rect{0.0, 482.0, kRackW, 154.0};
        // 01 sources
        for (int o = 0; o < 2; ++o)
        {
            const std::string osc = o == 0 ? "osc1" : "osc2";
            const double y0 = kOscY + o * kOscH;
            add(Hit::Step, Rect{118.0, y0 + 3.0, 20.0, 18.0}, osc + ".wave", -1); // its wave: in its title's row
            add(Hit::Name, Rect{138.0, y0 + 3.0, 100.0, 18.0}, osc + ".wave");
            add(Hit::Step, Rect{238.0, y0 + 3.0, 20.0, 18.0}, osc + ".wave", 1);
            static const char *names[] = {"octave", "semi", "fine", "position", "width", "unison", "detune", "blend", "spread", "level"};
            for (int k = 0; k < 10; ++k)
                add(Hit::Dial, Rect{kOscScreenW + 20.0 + (k % 5) * 50.0, y0 + 24.0 + (k / 5) * 62.0, 50.0, 60.0}, osc + "." + names[k]);
        }
        // the sub's strip: its wave drawn, its wave and octave as keys, its level and the noise at the end
        for (int k = 0; k < 4; ++k) add(Hit::Choice, Rect{226.0 + k * 56.0, kSubY + 26.0, 56.0, 20.0}, "sub.wave", k);
        for (int k = 0; k < 2; ++k) add(Hit::Choice, Rect{226.0 + k * 112.0, kSubY + 56.0, 112.0, 20.0}, "sub.octave", k);
        add(Hit::Dial, Rect{470.0, kSubY + 24.0, 89.0, 60.0}, "sub.level");
        add(Hit::Dial, Rect{559.0, kSubY + 24.0, 89.0, 60.0}, "sub.noise");
        // 02 filter, 03 amp
        add(Hit::Slider, mCutoff, "filter.cutoff");
        for (int k = 0; k < 5; ++k) add(Hit::Choice, Rect{mPlot.x + k * mPlot.w / 5.0, 66.0, mPlot.w / 5.0, 18.0}, "filter.mode", k);
        add(Hit::Dial, Rect{kWall2 - 132.0, 184.0, 60.0, 60.0}, "filter.res");
        add(Hit::Dial, Rect{kWall2 - 72.0, 184.0, 60.0, 60.0}, "filter.drive");
        {
            static const char *names[] = {"amp.attack", "amp.decay", "amp.sustain", "amp.release", "volume"};
            for (int k = 0; k < 5; ++k) add(Hit::Dial, Rect{kWall2 + 12.0 + k * 39.2, 184.0, 39.2, 60.0}, names[k]);
        }
        // 04 modulation: one row of tabs (three envelopes, three LFOs), one screen, the controls of the one shown
        add(Hit::Chip, Rect{kWall2 - 114.0, kMid + 7.0, 46.0, 18.0}, "vel");
        add(Hit::Chip, Rect{kWall2 - 64.0, kMid + 7.0, 52.0, 18.0}, "pitch");
        for (int k = 0; k < 3; ++k)
        {
            add(Hit::EnvTab, Rect{kWall + 12.0 + k * 46.0, kMid + 30.0, 46.0, 20.0}, "env " + std::to_string(k + 1), k);
            add(Hit::LfoTab, Rect{kWall + 12.0 + (3 + k) * 46.0, kMid + 30.0, 46.0, 20.0}, "lfo " + std::to_string(k + 1), k);
        }
        if (!mModLfo)
        {
            const std::string e = "env" + std::to_string(mEnvTab + 1);
            static const char *names[] = {"attack", "decay", "sustain", "release"};
            for (int k = 0; k < 4; ++k) add(Hit::Dial, Rect{kWall + 12.0 + k * 69.0, kMid + 142.0, 69.0, 60.0}, e + "." + names[k]);
        }
        else
        {
            const std::string l = "lfo" + std::to_string(mLfoTab + 1);
            add(Hit::LfoScreen, mLfoScreen, l);
            if (choice(l + ".sync") == 0) add(Hit::Dial, Rect{kWall + 12.0, kMid + 142.0, 88.0, 60.0}, l + ".rate");
            add(Hit::Sync, mSync, l + ".sync");
        }
        {
            const int n = macroCount(), rows = n + (n < 20 ? 1 : 0), shown = (int)(mMacroList.h / mMacroRowH);
            mMacroS.to = std::clamp(mMacroS.to, 0, std::max(0, rows - shown));
            for (int m = 0; m < rows; ++m)
            {
                const Rect r{mMacroList.x, mMacroList.y + ((double)m - mMacroS.at.value()) * mMacroRowH, mMacroList.w, mMacroRowH};
                if (r.bottom() <= mMacroList.y || r.y >= mMacroList.bottom()) continue;
                if (m >= n) { add(Hit::AddMacro, r, std::string(), 0, mMacroList); continue; }
                add(Hit::Chip, Rect{r.x + 4.0, r.y + 3.0, 26.0, 15.0}, "macro " + std::to_string(m + 1), 0, mMacroList);
                add(Hit::MacroName, Rect{r.x + 34.0, r.y + 1.0, 56.0, mMacroRowH - 2.0}, "macro." + std::to_string(m + 1), m + 1, mMacroList);
                add(Hit::MacroBar, Rect{r.x + 94.0, r.y + 4.0, mMacroList.w - 132.0, 13.0}, "macro." + std::to_string(m + 1), m + 1, mMacroList);
            }
        }
        // 05 effects
        {
            const auto in = rack();
            if (!mFxSel.empty() && std::find(in.begin(), in.end(), mFxSel) == in.end()) mFxSel = in.empty() ? std::string() : in.front();
            if (mFxSel.empty() && !in.empty()) mFxSel = in.front();
            const int rows = (int)in.size() + (in.size() < 13 ? 1 : 0), shown = (int)(mRackList.h / mRackRowH);
            mRackS.to = std::clamp(mRackS.to, 0, std::max(0, rows - shown));
            for (int m = 0; m < rows; ++m)
            {
                const Rect r{mRackList.x, mRackList.y + ((double)m - mRackS.at.value()) * mRackRowH, mRackList.w, mRackRowH};
                if (r.bottom() <= mRackList.y || r.y >= mRackList.bottom()) continue;
                if (m >= (int)in.size()) { add(Hit::AddEffect, r, std::string(), 0, mRackList); continue; }
                add(Hit::RackSwitch, Rect{r.x + 200.0, r.y + 5.0, 22.0, 12.0}, in[(size_t)m], 0, mRackList);
                add(Hit::RackRemove, Rect{r.x + 228.0, r.y + 2.0, 16.0, 18.0}, in[(size_t)m], 0, mRackList);
                add(Hit::RackRow, r, in[(size_t)m], m, mRackList);
            }
            if (!mFxSel.empty())
            {
                // its controls: beside its picture, two rows
                std::vector<std::string> ps;
                for (const auto &n : mOrder)
                {
                    const std::string sfx = suffixOf(n);
                    if (prefixOf(n) == mFxSel && sfx != "on" && sfx != "place" && sfx != "rack") ps.push_back(n);
                }
                const int cols = ps.size() <= 4 ? 2 : (int)((ps.size() + 1) / 2);
                const double fx0 = kRackW + 12.0 + kFxPic + 8.0, cw = (kRackW + kFxW - 12.0 - fx0) / cols;
                for (int k = 0; k < (int)ps.size(); ++k)
                {
                    const std::string &n = ps[(size_t)k];
                    const Rect c{fx0 + (k % cols) * cw, 486.0 + (k / cols) * 74.0, cw, 60.0};
                    const Prm *p = prm(n);
                    if (p && !p->spec.choices.empty())
                    {
                        add(Hit::Step, Rect{c.x, c.y, c.w * 0.5, c.h}, n, -1);
                        add(Hit::Step, Rect{c.x + c.w * 0.5, c.y, c.w * 0.5, c.h}, n, 1);
                    }
                    else add(Hit::Dial, c, n);
                }
            }
        }
        // 06 control
        {
            const auto ts = terms(mSel);
            for (size_t k = 0; k < ts.size() && k < 6; ++k)
            {
                const double y = 504.0 + (double)k * 20.0;
                add(Hit::TermBar, Rect{kWall + 74.0, y + 3.0, 50.0, 13.0}, "mod" + std::to_string(ts[k].slot) + ".amount", ts[k].slot);
                add(Hit::TermRemove, Rect{kWall + 162.0, y, 14.0, 20.0}, std::string(), ts[k].slot);
            }
            add(Hit::Equation, kEq);
        }
        if (mHelpOn) return; // the tutorial is over everything: only the bar answers
        mInto = &mOver;
        if (mBrowserOn)
        {
            // the browser is over the page: its folders, the presets of the one chosen — and nothing under it answers
            for (int k = 0; k < (int)mCats.size() && k < 13; ++k) add(Hit::Folder, Rect{mBrowserR.x, mBrowserR.y + 6.0 + k * mBrowseRow, mFolderW, mBrowseRow}, mCats[(size_t)k], k);
            const auto in = inFolder(mCat);
            const Rect list{mBrowserR.x + mFolderW, mBrowserR.y + 6.0, mBrowserR.w - mFolderW, mBrowserR.h - 12.0};
            const int shown = (int)(list.h / mBrowseRow);
            mPresetS.to = std::clamp(mPresetS.to, 0, std::max(0, (int)in.size() - shown));
            for (int k = 0; k < (int)in.size(); ++k)
            {
                const Rect r{list.x, list.y + ((double)k - mPresetS.at.value()) * mBrowseRow, list.w, mBrowseRow};
                if (r.bottom() > list.y && r.y < list.bottom()) add(Hit::PresetRow, r, mPresets[(size_t)in[(size_t)k]].name, in[(size_t)k], list);
            }
            mInto = &mHits;
            return;
        }
        if (mVoiceOn)
        {
            const auto vp = voiceParams();
            const int cols = 9;
            for (size_t k = 0; k < vp.size(); ++k)
            {
                const Rect c{mVoiceSheet.x + 12.0 + (double)(k % cols) * 62.0, mVoiceSheet.y + 40.0 + (double)(k / cols) * 72.0, 62.0, 64.0};
                const Prm *p = prm(vp[k]);
                if (p && !p->spec.choices.empty())
                {
                    add(Hit::Step, Rect{c.x, c.y, c.w * 0.5, c.h}, vp[k], -1);
                    add(Hit::Step, Rect{c.x + c.w * 0.5, c.y, c.w * 0.5, c.h}, vp[k], 1);
                }
                else add(Hit::Dial, c, vp[k]);
            }
        }
        mInto = &mHits;
    }

    const PulsarLab::Hit *PulsarLab::hitAt(const Point &p, bool sourcesOnly) const
    {
        auto takes = [&](const Hit &h) {
            if (sourcesOnly && h.kind != Hit::Dial && h.kind != Hit::Slider) return false;
            return h.r.contains(p) && (h.clip.w <= 0.0 || h.clip.contains(p));
        };
        for (size_t k = 0; k < mBar && k < mHits.size(); ++k)
            if (takes(mHits[k])) return &mHits[k];
        if (mHelpOn) return nullptr;
        if (mSheetOn && !mBrowserOn && !mVoiceOn)
        {
            // the MOD sheet covers part of the section: what is on it answers there; the strip under it still does
            for (const auto &h : mOver)
                if (takes(h)) return &h;
            if (mSheetR.contains(p)) return nullptr;
        }
        if (mBrowserOn || mVoiceOn)
        {
            // a sheet is over the page: what is on it answers, and nothing under it does
            for (const auto &h : mOver)
                if (takes(h)) return &h;
            return nullptr;
        }
        for (size_t k = mBar; k < mHits.size(); ++k)
            if (takes(mHits[k])) return &mHits[k];
        return nullptr;
    }
    const PulsarLab::Hit *PulsarLab::find(Hit::Kind k, const std::string &a, int i) const
    {
        for (const auto *list : {&mOver, &mHits})
            for (const auto &h : *list)
                if (h.kind == k && h.a == a && (i == 0 || h.i == i)) return &h;
        return nullptr;
    }
    Rect PulsarLab::controlRect(const std::string &param) const
    {
        if (const Hit *h = find(Hit::Dial, param)) return h->r;
        if (const Hit *h = find(Hit::Slider, param)) return h->r;
        // a choice: its picker, or its row of keys (their union)
        Rect u;
        for (const auto *list : {&mOver, &mHits})
        for (const auto &h : *list)
            if ((h.kind == Hit::Name || h.kind == Hit::Choice || h.kind == Hit::Step) && h.a == param)
            {
                if (u.w <= 0.0) u = h.r;
                else
                {
                    const double x0 = std::min(u.x, h.r.x), y0 = std::min(u.y, h.r.y), x1 = std::max(u.right(), h.r.right()), y1 = std::max(u.bottom(), h.r.bottom());
                    u = Rect{x0, y0, x1 - x0, y1 - y0};
                }
            }
        return u;
    }
    Rect PulsarLab::sourceRect(const std::string &s) const
    {
        for (const auto &h : mHits)
            if ((h.kind == Hit::Chip || h.kind == Hit::EnvTab || h.kind == Hit::LfoTab) && h.a == s) return h.r;
        return Rect{};
    }
    Rect PulsarLab::equationRect() const { return kEq; }
    Rect PulsarLab::addMacroRect() const { for (const auto &h : mHits) if (h.kind == Hit::AddMacro) return h.r; return Rect{}; }
    Rect PulsarLab::macroNameRect(int k) const { const Hit *h = find(Hit::MacroName, "macro." + std::to_string(k)); return h ? h->r : Rect{}; }
    Rect PulsarLab::macroBarRect(int k) const { const Hit *h = find(Hit::MacroBar, "macro." + std::to_string(k)); return h ? h->r : Rect{}; }
    Rect PulsarLab::rackRowRect(const std::string &s) const { const Hit *h = find(Hit::RackRow, s); return h ? h->r : Rect{}; }
    Rect PulsarLab::rackSwitchRect(const std::string &s) const { const Hit *h = find(Hit::RackSwitch, s); return h ? h->r : Rect{}; }
    Rect PulsarLab::rackRemoveRect(const std::string &s) const { const Hit *h = find(Hit::RackRemove, s); return h ? h->r : Rect{}; }
    Rect PulsarLab::addEffectRect() const { for (const auto &h : mHits) if (h.kind == Hit::AddEffect) return h.r; return Rect{}; }
    Rect PulsarLab::helpRect() const { for (const auto &h : mHits) if (h.kind == Hit::Help) return h.r; return Rect{}; }
    Rect PulsarLab::voiceRect() const { for (const auto &h : mHits) if (h.kind == Hit::Voice) return h.r; return Rect{}; }
    Rect PulsarLab::envTabRect(int k) const { for (const auto &h : mHits) if (h.kind == Hit::EnvTab && h.i == k) return h.r; return Rect{}; }
    Rect PulsarLab::lfoTabRect(int k) const { for (const auto &h : mHits) if (h.kind == Hit::LfoTab && h.i == k) return h.r; return Rect{}; }
    Rect PulsarLab::lfoScreenRect() const { return mLfoScreen; }
    Rect PulsarLab::syncRect() const { return mSync; }
    Rect PulsarLab::choiceRect(const std::string &param, int k) const
    {
        for (const auto &h : mHits)
            if (h.kind == Hit::Choice && h.a == param && h.i == k) return h.r;
        return Rect{};
    }
    Rect PulsarLab::stepRect(const std::string &param, int dir) const
    {
        for (const auto &h : mHits)
            if (h.kind == Hit::Step && h.a == param && h.i == dir) return h.r;
        return Rect{};
    }

    void PulsarLab::advance(double nowMs)
    {
        mNow = nowMs;
        for (auto &kv : mP)
        {
            Prm &p = kv.second;
            if (!p.placed) { p.shown.set(p.pos); p.posLast = p.pos; p.placed = true; }
            if (kv.first != mDrag && p.pos != p.posLast)
            {
                p.shown.animateTo(p.pos, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs); // a value it does not control
                p.posLast = p.pos;
            }
            p.shown.update(nowMs);
            const bool on = kv.first == mLastChanged;
            if (on != p.litLast)
            {
                p.lit.animateTo(on ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs); // R-WIN-2: the last change, lit
                p.litLast = on;
            }
            p.lit.update(nowMs);
        }
        if (!mPending.empty() && nowMs - mSentAt >= kSendMs) flush(); // a held control's newest value, a frame at most
        bool scrolling = false;
        for (Scroll *sc : {&mMacroS, &mRackS, &mPresetS})
        {
            scrolling |= sc->at.isAnimating();
            sc->at.update(nowMs);
        }
        if (scrolling) layout(); // the rows are where the eased scroll puts them
        mSheet.update(nowMs);
        mHelp.update(nowMs);
        mBrowser.update(nowMs);
        mVoice.update(nowMs);
        mDropLight.update(nowMs);
    }

    std::vector<Point> PulsarLab::lfoPoints(int k) const
    {
        const std::string l = "lfo" + std::to_string(k + 1);
        const int n = std::clamp((int)std::lround(value(l + ".points", 4.0)), 2, 8);
        std::vector<Point> out;
        for (int q = 1; q <= n; ++q) out.push_back(Point{value(l + ".p" + std::to_string(q) + "x"), value(l + ".p" + std::to_string(q) + "y")});
        return out;
    }

    // ── the hand ────────────────────────────────────────────────────────────────────────────

    void PulsarLab::openMenu(const std::string &param, Point world)
    {
        if (!mHost.menu) return;
        std::vector<cosmo_v2::ContextMenu::Item> items;
        const Prm *src = prm("mod1.source");
        if (routable(param) && src)
        {
            const int macros = macroCount();
            for (size_t k = 1; k < src->spec.choices.size(); ++k)
            {
                const std::string s = src->spec.choices[k];
                if (s == "mod wheel") continue;
                if (s.rfind("macro ", 0) == 0 && std::atoi(s.c_str() + 6) > macros) continue;
                cosmo_v2::ContextMenu::Item it;
                it.label = fillIn(tr(N_("Modulate by {1}")), s);
                if (s.rfind("macro ", 0) == 0 && macroName(std::atoi(s.c_str() + 6)) != s) it.label += "  \xC2\xB7  " + macroName(std::atoi(s.c_str() + 6));
                it.action = [this, param, s] { route(param, s); layout(); };
                for (const auto &t : terms(param)) it.enabled = it.enabled && t.source != s;
                items.push_back(std::move(it));
                if (s == "lfo 3" || s == "env 3" || s == "macro " + std::to_string(macros)) items.push_back(cosmo_v2::ContextMenu::Item::sep());
            }
            items.push_back(cosmo_v2::ContextMenu::Item::sep());
            cosmo_v2::ContextMenu::Item clear;
            clear.label = tr(N_("Clear modulation"));
            clear.enabled = routeCount(param) > 0;
            clear.action = [this, param] { setEquation(param, ""); };
            items.push_back(std::move(clear));
        }
        const Prm *p = prm(param);
        if (p)
        {
            cosmo_v2::ContextMenu::Item reset;
            reset.label = tr(N_("Reset to default"));
            const std::string line = param + "=" + (p->spec.choices.empty() ? storeText(p->spec.def, p->spec.integer) : quoted(p->spec.choices[(size_t)std::clamp((int)p->spec.def, 0, (int)p->spec.choices.size() - 1)]));
            reset.action = [this, line] { send(line); };
            items.push_back(std::move(reset));
        }
        if (mHost.more)
        {
            auto extra = mHost.more(param, world);
            if (!extra.empty() && !items.empty()) items.push_back(cosmo_v2::ContextMenu::Item::sep());
            for (auto &it : extra) items.push_back(std::move(it));
        }
        mHost.menu(std::move(items), world);
    }

    bool PulsarLab::handleGesture(const Gesture &g, const Point &local)
    {
        auto setPos = [&](const std::string &name, double pos) {
            Prm *p = prm(name);
            if (!p) return;
            const double v = fromUnit(p->spec, std::clamp(pos, 0.0, 1.0)), turn = toUnit(p->spec, v);
            p->shown.set(turn); // the control is the pointer's (direct manipulation)
            p->pos = p->posLast = turn;
            const std::string textv = storeText(v, p->spec.integer);
            if (textv != mSent) { mSent = textv; queue(name + "=" + textv); }
        };
        auto setChoice = [&](const std::string &name, int k) {
            const Prm *p = prm(name);
            if (!p || p->spec.choices.empty()) return;
            k = std::clamp(k, 0, (int)p->spec.choices.size() - 1);
            if (k != choice(name)) send(name + "=" + quoted(p->spec.choices[(size_t)k]));
        };
        auto barPos = [&](const Rect &r) { return std::clamp((local.x - r.x) / std::max(1.0, r.w), 0.0, 1.0); };
        auto dragHeld = [&]() {
            if (mDragKind == Hit::Dial) setPos(mDrag, mPressPos + (mPressY - local.y) / kTurnPx * (g.shift ? 0.2 : 1.0));
            else if (mDragKind == Hit::Slider || mDragKind == Hit::MacroBar) setPos(mDrag, barPos(mDragRect));
            else if (mDragKind == Hit::TermBar)
            {
                const std::string v = storeText(std::round((barPos(mDragRect) * 2.0 - 1.0) * 100.0) / 100.0, false);
                if (v != mSent) { mSent = v; queue(mDrag + "=" + v); }
            }
            else if (mDragKind == Hit::Sync)
            {
                const Prm *p = prm(mDrag);
                if (p) setChoice(mDrag, (int)std::lround(barPos(mDragRect) * ((int)p->spec.choices.size() - 1)));
            }
        };
        const std::string lfo = "lfo" + std::to_string(mLfoTab + 1);
        auto lfoXY = [&](double &x, double &y) {
            x = std::clamp((local.x - mLfoScreen.x - 8.0) / (mLfoScreen.w - 16.0), 0.0, 1.0);
            y = std::clamp(-(local.y - mLfoScreen.y - mLfoScreen.h * 0.5) / (mLfoScreen.h * 0.5 - 9.0), -1.0, 1.0);
        };
        auto sendCurve = [&](const std::vector<Point> &pts) {
            std::string out = lfo + ".shape=custom " + lfo + ".points=" + std::to_string(pts.size());
            for (size_t k = 0; k < pts.size(); ++k)
                out += " " + lfo + ".p" + std::to_string(k + 1) + "x=" + storeText(pts[k].x, false) + " " + lfo + ".p" + std::to_string(k + 1) + "y=" + storeText(pts[k].y, false);
            send(out);
        };
        auto nearestPoint = [&](const std::vector<Point> &pts) {
            int best = -1;
            double bd = 10.0;
            for (size_t k = 0; k < pts.size(); ++k)
            {
                const double px = mLfoScreen.x + 8.0 + pts[k].x * (mLfoScreen.w - 16.0), py = mLfoScreen.y + mLfoScreen.h * 0.5 - pts[k].y * (mLfoScreen.h * 0.5 - 9.0);
                const double d = std::hypot(px - local.x, py - local.y);
                if (d < bd) { bd = d; best = (int)k; }
            }
            return best;
        };

        switch (g.type)
        {
        case Gesture::Type::Down:
        {
            mDrag.clear(); mSrcPress.clear(); mSrcDrag.clear(); mSrcTarget.clear(); mRowDrag.clear(); mRowTarget.clear();
            mPoint = -1;
            mSent.clear();
            mListDrag = nullptr;
            mListMoved = false;
            mListDragY = local.y;
            if (g.button != PointerButton::Left) return true; // the other buttons hold nothing: a right-click is its menu
            const Hit *h = hitAt(local);
            if (!h) return true;
            switch (h->kind)
            {
            case Hit::Dial:
                mSel = h->a;
                if (!(prm(h->a) && prm(h->a)->bound)) { mDrag = h->a; mDragKind = Hit::Dial; mPressY = local.y; } // bound: its menu clears it
                mPressPos = prm(h->a) ? prm(h->a)->pos : 0.0;
                layout();
                break;
            case Hit::Slider: case Hit::MacroBar: case Hit::TermBar: case Hit::Sync:
                if (h->kind == Hit::Slider) mSel = h->a;
                if (prm(h->a) && prm(h->a)->bound) { layout(); break; }
                mDrag = h->a; mDragKind = h->kind; mDragRect = h->r;
                dragHeld();
                if (h->kind == Hit::Slider) layout();
                break;
            case Hit::LfoScreen:
                if (choiceName(lfo + ".shape") != "custom") sendCurve(lfoPoints(mLfoTab)); // drawn by hand from here on
                else mPoint = nearestPoint(lfoPoints(mLfoTab));
                break;
            case Hit::EnvTab: case Hit::LfoTab: case Hit::Chip:
                if (!mCompact) { mSrcPress = h->a; mSrcAt = local; } // (compact: a source is tapped on the MOD sheet, never dragged)
                else if (h->clip.w > 0.0) { mListDrag = &mMacroS; mListRowH = mMacroRowH; }
                break;
            case Hit::RackRow:
                if (!mCompact) { mRowDrag = h->a; mSrcAt = local; }
                else { mListDrag = &mRackS; mListRowH = mRackRowH; }
                break;
            case Hit::MacroName: if (mCompact) { mListDrag = &mMacroS; mListRowH = mMacroRowH; } break;
            case Hit::PresetRow: if (mCompact) { mListDrag = &mPresetS; mListRowH = mBrowseRow; } break;
            default: break;
            }
            return true;
        }
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
        {
            if (mListDrag)
            {
                // R-UI-37: a list under a finger scrolls WITH it (direct manipulation), and settles on a row when let go
                if (!mListMoved && std::fabs(local.y - mListDragY) > 6.0) { mListMoved = true; mListDragAt = mListDrag->at.value(); mListDragY = local.y; }
                if (mListMoved)
                {
                    mListDrag->to = (int)std::lround(mListDragAt - (local.y - mListDragY) / mListRowH);
                    layout(); // (it holds `to` inside the list)
                    mListDrag->at.set(std::clamp(mListDragAt - (local.y - mListDragY) / mListRowH, -0.3, (double)mListDrag->to + 0.3));
                    layout();
                }
                return true;
            }
            if (!mSrcPress.empty())
            {
                if (mSrcDrag.empty() && std::hypot(local.x - mSrcAt.x, local.y - mSrcAt.y) > 4.0)
                {
                    mSrcDrag = mSrcPress;
                    mDropLight.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, mNow);
                }
                if (!mSrcDrag.empty())
                {
                    mSrcAt = local;
                    const Hit *h = hitAt(local, true);
                    mSrcTarget = h && routable(h->a) ? h->a : std::string();
                }
                return true;
            }
            if (!mRowDrag.empty())
            {
                if (std::fabs(local.y - mSrcAt.y) > 4.0)
                {
                    mRowTarget.clear();
                    for (const auto &h : mHits)
                        if (h.kind == Hit::RackRow && h.r.contains(Point{h.r.x + 4.0, local.y})) mRowTarget = h.a;
                }
                return true;
            }
            if (mPoint >= 0)
            {
                auto pts = lfoPoints(mLfoTab);
                if (mPoint < (int)pts.size())
                {
                    double x = 0, y = 0;
                    lfoXY(x, y);
                    pts[(size_t)mPoint].y = std::round(y * 50.0) / 50.0;
                    if (mPoint > 0 && mPoint < (int)pts.size() - 1)
                        pts[(size_t)mPoint].x = std::clamp(std::round(x * 100.0) / 100.0, pts[(size_t)mPoint - 1].x + 0.02, pts[(size_t)mPoint + 1].x - 0.02);
                    const std::string pre = lfo + ".p" + std::to_string(mPoint + 1);
                    const std::string out = pre + "x=" + storeText(pts[(size_t)mPoint].x, false) + " " + pre + "y=" + storeText(pts[(size_t)mPoint].y, false);
                    if (out != mSent) { mSent = out; queue(out); }
                }
                return true;
            }
            if (!mDrag.empty()) dragHeld();
            return true;
        }
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
        {
            flush(); // where the hand let go is what the song has
            if (mListDrag && mListMoved) mListDrag->at.animateTo((double)mListDrag->to, motion::kCatchUpMs, Easing::EaseOutCubic, mNow);
            if (!mSrcDrag.empty())
            {
                if (!mSrcTarget.empty()) route(mSrcTarget, mSrcDrag); // let go over a control: that source moves it
                mDropLight.animateTo(0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, mNow);
            }
            if (!mRowDrag.empty() && !mRowTarget.empty() && mRowTarget != mRowDrag)
            {
                // dropped ON a row: it takes that row's place — after it when it came from above, before it from below
                const auto in = rack();
                moveInRack(mRowDrag, mRowTarget, std::find(in.begin(), in.end(), mRowDrag) < std::find(in.begin(), in.end(), mRowTarget));
            }
            mDrag.clear(); mSrcPress.clear(); mSrcDrag.clear(); mSrcTarget.clear(); mRowDrag.clear(); mRowTarget.clear();
            mPoint = -1;
            return true;
        }
        case Gesture::Type::Click:
        {
            if (mListMoved) { mListMoved = false; mListDrag = nullptr; return true; } // a scroll is not a tap on what was under it
            const Hit *h = hitAt(local);
            auto browse = [&](bool on) {
                mBrowserOn = on;
                mBrowser.animateTo(on ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, mNow);
                if (on) { reloadPresets(); { mPresetS.to = 0; mPresetS.at.set(0.0); } if (mPreset >= 0) for (int k = 0; k < (int)mCats.size(); ++k) if (mCats[(size_t)k] == mPresets[(size_t)mPreset].category) mCat = k; }
                layout();
            };
            if (mBrowserOn && (!h || (h->kind != Hit::Folder && h->kind != Hit::PresetRow && h->kind != Hit::Presets && h->kind != Hit::PresetStep &&
                                      h->kind != Hit::Save && h->kind != Hit::SaveAs)))
            {
                browse(false); // a click anywhere else lets it go, and does nothing more
                return true;
            }
            if (!h) return true;
            switch (h->kind)
            {
            case Hit::Tab: showSection(h->a); break;
            case Hit::Nudge:
                if (Prm *p = prm(mSel); p && !p->bound && p->spec.choices.empty())
                {
                    // a fine step: a whole one for a whole-number parameter, a hundredth of the travel for the rest
                    const double v = p->spec.integer ? std::clamp(p->spec.value + h->i, p->spec.min, p->spec.max) : fromUnit(p->spec, std::clamp(p->pos + 0.01 * h->i, 0.0, 1.0));
                    send(mSel + "=" + storeText(v, p->spec.integer));
                }
                break;
            case Hit::Sheet:
                mSheetOn = !mSheetOn;
                mSheet.animateTo(mSheetOn ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, mNow);
                layout();
                break;
            case Hit::Toggle:
            {
                // a source tapped: on, it moves the control (the first free route); tapped again, that route is let go
                int slot = 0;
                for (const auto &tm : terms(mSel))
                    if (tm.source == h->a) slot = tm.slot;
                if (slot > 0) { const std::string m = "mod" + std::to_string(slot); send(m + ".source=none " + m + ".dest=none " + m + ".amount=0"); }
                else route(mSel, h->a);
                break;
            }
            case Hit::RackMove:
            {
                const auto in = rack();
                const auto at = std::find(in.begin(), in.end(), h->a);
                if (at == in.end()) break;
                const int k = (int)(at - in.begin()) + h->i;
                if (k >= 0 && k < (int)in.size()) moveInRack(h->a, in[(size_t)k], h->i > 0);
                break;
            }
            case Hit::Layout: if (onFullLayout) onFullLayout(); break;
            case Hit::PresetStep: stepPreset(h->i); break;
            case Hit::Folder: mCat = h->i; { mPresetS.to = 0; mPresetS.at.set(0.0); } layout(); break;
            case Hit::PresetRow: if (loadPreset(h->i)) browse(false); break;
            case Hit::Save: savePreset(); break;
            case Hit::SaveAs:
                if (!mHost.ask && mPresetHost)
                {
                    const PulsarPreset *cur = mPreset >= 0 && mPreset < (int)mPresets.size() ? &mPresets[(size_t)mPreset] : nullptr;
                    const std::string base = cur && !cur->init ? cur->name : std::string("My Sound");
                    for (int k = 2; k < 100; ++k)
                    {
                        bool taken = false;
                        for (const auto &q : mPresets) taken |= q.name == base + " " + std::to_string(k);
                        if (!taken) { saveAs(base + " " + std::to_string(k)); break; }
                    }
                }
                else if (mHost.ask && mPresetHost)
                {
                    const PulsarPreset *cur = mPreset >= 0 && mPreset < (int)mPresets.size() ? &mPresets[(size_t)mPreset] : nullptr;
                    mHost.ask(cur && !cur->init ? cur->name + " 2" : std::string("My Sound"), g.pos, [this](const std::string &typed) { if (!typed.empty()) saveAs(typed); });
                }
                break;
            case Hit::Step: setChoice(h->a, choice(h->a) + h->i); break;
            case Hit::Choice: setChoice(h->a, h->i); break;
            case Hit::Name:
                if (mHost.menu)
                    if (const Prm *p = prm(h->a))
                    {
                        std::vector<cosmo_v2::ContextMenu::Item> items;
                        const std::string name = h->a;
                        for (size_t k = 0; k < p->spec.choices.size(); ++k)
                        {
                            if (name != "sub.wave" && k == 4) items.push_back(cosmo_v2::ContextMenu::Item::sep()); // shapes, a rule, tables
                            cosmo_v2::ContextMenu::Item it;
                            const std::string c = p->spec.choices[k];
                            it.label = c;
                            if ((int)k == choice(name)) it.shortcut = "\xC2\xB7";
                            it.action = [this, name, c] { send(name + "=" + quoted(c)); };
                            items.push_back(std::move(it));
                        }
                        mHost.menu(std::move(items), g.pos);
                    }
                break;
            case Hit::EnvTab: mEnvTab = h->i; mModLfo = false; layout(); break;
            case Hit::LfoTab: mLfoTab = h->i; mModLfo = true; layout(); break;
            case Hit::AddMacro: send("macro.count=" + std::to_string(std::min(20, macroCount() + 1))); break;
            case Hit::MacroName:
                if (mHost.ask && mHost.label)
                {
                    // R-INST-19: its name, typed — the device's, kept in the song
                    const std::string param = h->a;
                    const auto it = mLabels.find(param);
                    mHost.ask(it == mLabels.end() ? std::string() : it->second, g.pos, [this, param](const std::string &typed) { mHost.label(param, typed); });
                }
                break;
            case Hit::RackRow: mFxSel = h->a; layout(); break;
            case Hit::RackSwitch: send(h->a + ".on=" + (choice(h->a + ".on") > 0 ? "off" : "on") + " " + h->a + ".rack=on"); break;
            case Hit::RackRemove: send(h->a + ".on=off " + h->a + ".rack=off"); break;
            case Hit::AddEffect:
                if (!mHost.menu)
                {
                    // a host with no menu (the touch screen): the next effect not in the rack, at its end
                    const auto in = rack();
                    for (const auto &sl : kRack)
                        if (std::find(in.begin(), in.end(), std::string(sl.prefix)) == in.end())
                        {
                            const std::string p = sl.prefix;
                            double last = 0.0;
                            for (const auto &q : in) last = std::max(last, value(q + ".place"));
                            send(p + ".rack=on " + p + ".on=on " + p + ".place=" + std::to_string(std::min(13, (int)std::lround(last) + (in.empty() ? 1 : 1))));
                            mFxSel = p;
                            break;
                        }
                }
                else
                {
                    std::vector<cosmo_v2::ContextMenu::Item> items;
                    const auto in = rack();
                    for (const auto &s : kRack)
                    {
                        const std::string p = s.prefix;
                        if (std::find(in.begin(), in.end(), p) != in.end()) continue;
                        // added at the END of the rack: after the last one in it
                        double last = 0.0;
                        for (const auto &q : in) last = std::max(last, value(q + ".place"));
                        const int place = std::min(13, (int)std::lround(last) + (in.empty() ? 0 : 1));
                        cosmo_v2::ContextMenu::Item it;
                        it.label = s.title;
                        it.action = [this, p, place] {
                            send(p + ".rack=on " + p + ".on=on" + (place >= 1 ? " " + p + ".place=" + std::to_string(place) : std::string()));
                            mFxSel = p;
                        };
                        items.push_back(std::move(it));
                    }
                    mHost.menu(std::move(items), g.pos);
                }
                break;
            case Hit::TermRemove:
            {
                const std::string m = "mod" + std::to_string(h->i);
                send(m + ".source=none " + m + ".dest=none " + m + ".amount=0");
                break;
            }
            case Hit::Equation:
                if (mHost.ask && routable(mSel))
                {
                    const std::string param = mSel;
                    mHost.ask(equation(param), g.pos, [this, param](const std::string &typed) { setEquation(param, typed); });
                }
                break;
            case Hit::Help:
                mHelpOn = !mHelpOn; mVoiceOn = false;
                mHelp.animateTo(mHelpOn ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, mNow);
                mVoice.animateTo(0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, mNow);
                layout();
                break;
            case Hit::Voice:
                mVoiceOn = !mVoiceOn; mHelpOn = false;
                mVoice.animateTo(mVoiceOn ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, mNow);
                mHelp.animateTo(0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, mNow);
                layout();
                break;
            case Hit::Presets:
                if (mPresetHost) browse(!mBrowserOn);
                else if (mHost.presets) mHost.presets(g.pos);
                break;
            default: break;
            }
            return true;
        }
        case Gesture::Type::DoubleClick:
        {
            const Hit *h = hitAt(local);
            if (!h) return true;
            if (h->kind != Hit::Dial && h->kind != Hit::Slider && h->kind != Hit::LfoScreen)
            {
                // a key tapped twice quickly is two taps (a fine step, a preset step): only a control has a double-click
                Gesture again = g;
                again.type = Gesture::Type::Click;
                return handleGesture(again, local);
            }
            if (h->kind == Hit::Dial || h->kind == Hit::Slider)
            {
                if (const Prm *p = prm(h->a)) send(h->a + "=" + storeText(p->spec.def, p->spec.integer)); // its default
            }
            else if (h->kind == Hit::LfoScreen && choiceName(lfo + ".shape") == "custom")
            {
                auto pts = lfoPoints(mLfoTab);
                const int k = nearestPoint(pts);
                if (k > 0 && k < (int)pts.size() - 1) pts.erase(pts.begin() + k); // a point double-clicked: gone
                else if (k < 0 && pts.size() < 8)
                {
                    Point np;
                    lfoXY(np.x, np.y);
                    np.x = std::round(np.x * 100.0) / 100.0;
                    np.y = std::round(np.y * 50.0) / 50.0;
                    pts.push_back(np);
                    std::stable_sort(pts.begin(), pts.end(), [](const Point &a, const Point &b) { return a.x < b.x; });
                }
                else return true;
                sendCurve(pts);
            }
            return true;
        }
        case Gesture::Type::RightClick:
        {
            const Hit *h = hitAt(local);
            if (h && (h->kind == Hit::Dial || h->kind == Hit::Slider || h->kind == Hit::Name || h->kind == Hit::Choice || h->kind == Hit::Step))
            {
                const std::string param = h->a; // (layout rebuilds the hits)
                if (h->kind == Hit::Dial || h->kind == Hit::Slider) { mSel = param; layout(); }
                openMenu(param, g.pos);
            }
            return true;
        }
        case Gesture::Type::Scroll:
        {
            const int step = g.delta.y > 0 ? -1 : g.delta.y < 0 ? 1 : 0;
            if (mBrowserOn) { if (mBrowserR.contains(local)) wheel(mPresetS, step * 3); }
            else if (mVoiceOn || mHelpOn) {}
            else if (mMacroList.contains(local)) wheel(mMacroS, step);
            else if (mRackList.contains(local)) wheel(mRackS, step);
            return true;
        }
        default: return true;
        }
    }

    // ── drawing ─────────────────────────────────────────────────────────────────────────────

    void PulsarLab::paintDial(IRenderTarget &t, const Hit &h) const
    {
        const Prm *p = prm(h.a);
        if (!p) return;
        const Rect &c = h.r;
        // a cell of the page is 60 high with a 12 px ring; a compact cell is a finger's: the ring grows with it
        const bool big = c.h > 70.0;
        const double R = big ? std::clamp(std::min(c.w, c.h - 40.0) * 0.36, 16.0, 34.0) : 12.0;
        const double cx = c.x + c.w * 0.5, cy = big ? c.y + (c.h - 36.0) * 0.5 : c.y + 20.0, pos = p->shown.value();
        const std::string sfx = suffixOf(h.a);
        const bool level = sfx == "level" || h.a == "sub.noise" || h.a == "volume";
        const Color ink = level ? cLevel() : cText();
        if (big) stroke(t, Rect{c.x, c.y, c.w + 1.0, c.h + 1.0}, cLine());
        if (p->lit.value() > 0.001) fill(t, Rect{c.x + 1.0, c.y, c.w - 2.0, c.h}, A(cText(), 0.06 * p->lit.value()));
        if (h.a == mSel) stroke(t, Rect{c.x + 1.0, c.y + (big ? 1.0 : 0.0), c.w - 2.0, c.h - (big ? 1.0 : 0.0)}, A(cText(), big ? 0.9 : 0.55));
        if (!mSrcDrag.empty() && routable(h.a)) stroke(t, Rect{c.x + 1.0, c.y, c.w - 2.0, c.h}, A(sourceColor(mSrcDrag), (h.a == mSrcTarget ? 1.0 : 0.35) * mDropLight.value()));
        const double wd = big ? 3.0 : 2.0;
        arc(t, cx, cy, R, 0.0, 1.0, cLine2(), wd);
        arc(t, cx, cy, R, 0.0, std::max(pos, 0.004), ink, level ? wd + 0.6 : wd);
        const double ang = 0.75 * kPi + 1.5 * kPi * pos;
        line(t, cx, cy, cx + R * 0.62 * std::cos(ang), cy + R * 0.62 * std::sin(ang), ink, big ? 2.0 : 1.5);
        int ring = 0;
        for (const auto &tm : terms(h.a))
        {
            // each source: from the value to where it can take it, in its colour
            double lo = 0, hi = 1;
            sourceRange(tm.source, lo, hi);
            arc(t, cx, cy, R + (big ? 5.0 : 4.0) + ring * (big ? 3.4 : 2.6), std::clamp(pos + tm.amount * lo, 0.0, 1.0), std::clamp(pos + tm.amount * hi, 0.0, 1.0), sourceColor(tm.source), big ? 2.4 : 1.8);
            if (++ring >= 3) break;
        }
        const double ly = big ? cy + R + 22.0 : c.y + 47.0, vy = big ? ly + 15.0 : c.y + 58.0, ls = big ? 12.0 : 9.5, vs = big ? 11.5 : 9.0;
        textC(t, shortName(h.a), cx, ly, ls, font::sans(), cMuted());
        // a bound control says what decides it (R-MIX-16), in the accent; its dial is where that puts it now
        if (p->bound) textC(t, textfit::ellipsize(t, bindingText(p->spec.formula, 9), c.w - 2.0, vs, font::mono()), cx, vy, vs, font::mono(), palette::primary());
        else textC(t, formatValue(p->spec, fromUnit(p->spec, pos)), cx, vy, vs, font::mono(), cText());
    }

    void PulsarLab::paintOsc(IRenderTarget &t, const std::string &osc, const Rect &r) const
    {
        screen(t, r);
        const Prm *w = prm(osc + ".wave");
        if (!w) return;
        const int k = choice(osc + ".wave");
        const std::string name = choiceName(osc + ".wave");
        const Rect in{r.x + 5.0, r.y + 5.0, r.w - 10.0, r.h - 10.0};
        if (k < 4)
        {
            std::vector<Point> pts;
            for (int q = 0; q <= 120; ++q) pts.push_back(Point{in.x + in.w * q / 120.0, in.y + in.h * 0.5 - waveAt(name, q / 120.0) * in.h * 0.38});
            line(t, in.x, in.y + in.h * 0.5, in.right(), in.y + in.h * 0.5, cLine());
            poly(t, pts, cText(), 1.5);
            return;
        }
        // a table: its frames one behind another, the frame at the LIVE position lit
        const solaris::TableModel *own = nullptr;
        for (const auto &tb : mTables)
            if (tb.name == osc && tb.frames > 0 && tb.mesh) own = &tb;
        const bool user = name == "user" && own;
        const Wavetable &built = Wavetable::builtIn(name == "user" ? 0 : k - 4);
        const int frames = user ? own->meshFrames : built.frames(), points = 72;
        auto at = [&](int f, int q) -> double {
            if (user) return (double)(*own->mesh)[(size_t)f * own->meshPoints + (size_t)q * own->meshPoints / points];
            int n = 0;
            const float *lv = built.level(f, 0, n);
            return lv && n > 0 ? (double)lv[(size_t)q * n / points] : 0.0;
        };
        const int show = std::min(frames, 18);
        const double dx = in.w * 0.22, dy = in.h * 0.42, wd = in.w - dx - 2.0, amp = in.h * 0.16, x0 = in.x + 1.0, y0 = in.bottom() - 2.0 - amp;
        const double pos = std::clamp(shownPos(osc + ".position"), 0.0, 1.0), lit = pos * (frames - 1);
        auto ridge = [&](const std::vector<double> &y, double depth, bool on) {
            const double ox = x0 + dx * depth, oy = y0 - dy * depth;
            t.setFill(cWell());
            t.beginPath();
            t.moveTo(ox, oy + amp + 2.0);
            for (int q = 0; q < points; ++q) t.lineTo(ox + wd * q / (points - 1), oy - y[(size_t)q] * amp);
            t.lineTo(ox + wd, oy + amp + 2.0);
            t.closePath();
            t.fillPath();
            std::vector<Point> pts;
            for (int q = 0; q < points; ++q) pts.push_back(Point{ox + wd * q / (points - 1), oy - y[(size_t)q] * amp});
            poly(t, pts, on ? cText() : A(cDim(), 0.95 - 0.4 * depth), on ? 1.8 : 1.0);
        };
        std::vector<double> y((size_t)points), ly((size_t)points);
        const int a = std::min(frames - 1, (int)std::floor(lit)), b = std::min(frames - 1, a + 1);
        for (int q = 0; q < points; ++q) ly[(size_t)q] = (1.0 - (lit - a)) * at(a, q) + (lit - a) * at(b, q);
        const double litDepth = frames > 1 ? lit / (frames - 1) : 0.0;
        bool done = false;
        for (int s = show - 1; s >= 0; --s)
        {
            const double depth = show > 1 ? (double)s / (show - 1) : 0.0;
            if (!done && depth < litDepth) { ridge(ly, litDepth, true); done = true; }
            const int f = frames > 1 ? (int)std::lround(depth * (frames - 1)) : 0;
            for (int q = 0; q < points; ++q) y[(size_t)q] = at(f, q);
            ridge(y, depth, false);
        }
        if (!done) ridge(ly, litDepth, true);
        textR(t, std::to_string(user ? own->frames : frames), in.right(), in.y + 8.0, 8.5, font::mono(), cDim());
        if (user && !own->label.empty()) text(t, textfit::ellipsize(t, own->label, in.w - 30.0, 8.5, font::mono()), in.x, in.y + 8.0, 8.5, font::mono(), cMuted());
    }

    void PulsarLab::paintFilter(IRenderTarget &t, const Rect &r) const
    {
        screen(t, r);
        const std::string mode = choiceName("filter.mode");
        const double fc = live("filter.cutoff", 1000.0), res = live("filter.res", 0.0);
        auto xOf = [&](double hz) { return r.x + r.w * std::log(hz / 20.0) / std::log(1000.0); };
        std::vector<Point> pts;
        for (int q = 0; q <= 148; ++q)
        {
            const double hz = 20.0 * std::pow(1000.0, q / 148.0);
            const double db = mode == "off" ? 0.0 : std::clamp(AnalogFace::responseDb(mode, hz / fc, res) * (mode == "lowpass 24" ? 2.0 : 1.0), -42.0, 24.0);
            pts.push_back(Point{r.x + r.w * q / 148.0, r.y + r.h * (0.34 - db / 66.0 * 0.66)});
        }
        t.save();
        t.clipRect(r.x + 1.0, r.y + 1.0, r.w - 2.0, r.h - 2.0);
        t.setFill(A(cText(), 0.07));
        t.beginPath();
        t.moveTo(r.x, r.bottom());
        for (const auto &p : pts) t.lineTo(p.x, p.y);
        t.lineTo(r.right(), r.bottom());
        t.closePath();
        t.fillPath();
        poly(t, pts, cText(), 1.5);
        line(t, xOf(fc), r.y, xOf(fc), r.bottom(), A(cText(), 0.4));
        t.restore();
    }

    void PulsarLab::paintEnv(IRenderTarget &t, const std::string &e, const Rect &r, const Color &c) const
    {
        screen(t, r);
        // each stage's width grows with the root of its time: a short attack is still seen beside a long release
        auto w = [&](const char *s) { return 0.04 + 0.2 * std::sqrt(std::clamp(live(e + "." + s, 0.0), 0.0, 10000.0) / 10000.0); };
        const double a = w("attack"), d = w("decay"), rl = w("release"), sus = std::clamp(live(e + ".sustain", 0.0), 0.0, 1.0);
        const double hold = std::max(0.1, 0.94 - a - d - rl - 0.28) + 0.28 - 0.1, total = a + d + hold + rl;
        const double X = r.x + 6.0, W = r.w - 12.0, B = r.bottom() - 5.0, Hh = r.h - 11.0;
        std::vector<Point> pts = {{X, B}, {X + W * a / total, B - Hh}, {X + W * (a + d) / total, B - Hh * sus}, {X + W * (a + d + hold) / total, B - Hh * sus}, {X + W, B}};
        poly(t, pts, c, 1.5);
    }

    void PulsarLab::paintLfo(IRenderTarget &t, const Rect &r) const
    {
        screen(t, r);
        const std::string l = "lfo" + std::to_string(mLfoTab + 1), shape = choiceName(l + ".shape");
        auto X = [&](double x) { return r.x + 8.0 + x * (r.w - 16.0); };
        auto Y = [&](double y) { return r.y + r.h * 0.5 - y * (r.h * 0.5 - 9.0); };
        for (int q = 1; q < 4; ++q) line(t, X(q / 4.0), r.y + 1.0, X(q / 4.0), r.bottom() - 1.0, cLine());
        line(t, r.x + 1.0, Y(0.0), r.right() - 1.0, Y(0.0), cLine());
        const auto pts = lfoPoints(mLfoTab);
        double xs[8], ys[8];
        for (size_t k = 0; k < pts.size() && k < 8; ++k) { xs[k] = pts[k].x; ys[k] = pts[k].y; }
        auto at = [&](double x) -> double {
            if (shape == "custom") return monotoneCurve(xs, ys, (int)pts.size(), x);
            if (shape == "triangle") return 1.0 - 4.0 * std::fabs(x - 0.5);
            if (shape == "saw down") return 1.0 - 2.0 * x;
            if (shape == "saw up") return 2.0 * x - 1.0;
            if (shape == "square") return x < 0.5 ? 1.0 : -1.0;
            if (shape == "random") return std::sin(40.0 * std::floor(x * 8.0) + 1.3);
            return std::sin(2.0 * kPi * x);
        };
        std::vector<Point> curve;
        for (int q = 0; q <= 160; ++q) curve.push_back(Point{X(q / 160.0), Y(at(q / 160.0))});
        t.setFill(A(cLfo(), 0.10));
        t.beginPath();
        t.moveTo(X(0.0), Y(0.0));
        for (const auto &p : curve) t.lineTo(p.x, p.y);
        t.lineTo(X(1.0), Y(0.0));
        t.closePath();
        t.fillPath();
        poly(t, curve, cLfo(), 1.6);
        if (shape == "custom")
            for (const auto &p : pts)
            {
                const Rect hd{X(p.x) - 3.5, Y(p.y) - 3.5, 7.0, 7.0};
                fill(t, hd, cWell());
                stroke(t, hd, cLfo(), 1.5);
            }
        else textR(t, tr(N_("click to draw")), r.right() - 6.0, r.y + 11.0, 8.5, font::sans(), cDim());
    }

    void PulsarLab::paintFx(IRenderTarget &t, const std::string &s, const Rect &r, bool mini) const
    {
        if (!mini) screen(t, r);
        const double pad = mini ? 1.0 : 6.0, X = r.x + pad, W = r.w - 2.0 * pad, cy = r.y + r.h * 0.5, Hh = r.h * 0.5 - (mini ? 2.0 : 8.0);
        const Color ink = mini ? cMuted() : cText();
        auto pos = [&](const char *p) { const Prm *q = prm(s + "." + p); return q ? q->shown.value() : 0.5; };
        auto curve = [&](const std::function<double(double)> &f, int n = 120, const Color *c = nullptr, double w = 1.4) {
            std::vector<Point> pts;
            for (int q = 0; q <= n; ++q) pts.push_back(Point{X + W * q / n, cy - std::clamp(f((double)q / n), -1.0, 1.0) * Hh});
            poly(t, pts, c ? *c : ink, mini ? 1.0 : w);
        };
        if (!mini) line(t, r.x + 1.0, cy, r.right() - 1.0, cy, cLine());
        const Color faint = cLine2();
        if (s == "dist") { if (!mini) curve([](double x) { return x * 2.0 - 1.0; }, 2, &faint, 1.0); curve([&](double x) { return std::tanh((x * 2.0 - 1.0) * (1.0 + pos("drive") * 9.0)) * 0.9; }); }
        else if (s == "crush") { const double st = 2.0 + pos("bits") * 10.0; curve([&](double x) { return std::round(std::sin(4.0 * kPi * x) * st) / st * 0.85; }, 200); }
        else if (s == "vowel") { const double v = pos("vowel"); curve([&](double x) { return -0.7 + 1.5 * std::exp(-std::pow((x - (0.2 + v * 0.2)) * 14.0, 2.0)) + 1.1 * std::exp(-std::pow((x - (0.5 + v * 0.3)) * 14.0, 2.0)); }, 160); }
        else if (s == "fxfilter") { const double c = pos("cutoff"); curve([&](double x) { return std::max(-1.0, -std::max(0.0, (x - c) * 9.0) * 0.4 + pos("res") * 0.8 * std::exp(-std::pow((x - c) * 9.0, 2.0) * 6.0)); }, 160); }
        else if (s == "comp") { const double th = pos("threshold") * 1.6 - 0.8, ra = 1.0 + pos("ratio") * 7.0; if (!mini) curve([](double x) { return x * 2.0 - 1.0; }, 2, &faint, 1.0); curve([&](double x) { const double v = x * 2.0 - 1.0; return v < th ? v : th + (v - th) / ra; }); }
        else if (s == "pump") { const double dp = pos("depth"); curve([&](double x) { const double p = std::fmod(x * 4.0, 1.0); return (1.0 - dp * std::exp(-p * 5.0)) * 1.6 - 0.8; }, 240); }
        else if (s == "phaser" || s == "flanger") { const double n = s == "phaser" ? 4.0 : 9.0; curve([&](double x) { return std::fabs(std::cos(kPi * x * n + pos("rate") * 3.0)) * 1.5 * (0.4 + pos("depth") * 0.6) - 0.7; }, 240); }
        else if (s == "chorus") { for (int v = mini ? 0 : 2; v >= 0; --v) { const Color c = v ? cDim() : ink; curve([&](double x) { return std::sin(2.0 * kPi * (x * 3.0 + v * pos("depth") * 0.18)) * 0.7; }, 160, &c); } }
        else if (s == "delay")
        {
            const double fb = 0.25 + pos("feedback") * 0.7;
            for (int n = 0; n < 9; ++n)
            {
                const double h = std::pow(fb, n) * 2.0 * Hh, x = X + 4.0 + n * (W - 8.0) / 9.0 * (0.5 + pos("time"));
                if (x < X + W - 2.0) fill(t, Rect{x, r.bottom() - (mini ? 2.0 : 8.0) - h, mini ? 1.5 : 3.0, h}, ink);
            }
        }
        else if (s == "reverb")
        {
            const double dc = 1.0 + (1.0 - pos("decay")) * 6.0;
            const int n = mini ? 22 : 100;
            for (int q = 0; q < n; ++q)
            {
                const double x = (double)q / n, wob = std::sin(q * 12.9898) * 43758.5453, h = std::exp(-x * dc) * 2.0 * Hh * (0.5 + 0.5 * std::fabs(wob - std::floor(wob)));
                fill(t, Rect{X + x * W, cy - h * 0.5, mini ? 1.0 : 1.5, std::max(1.0, h)}, A(ink, 0.8));
            }
        }
        else if (s == "tone") curve([&](double x) { return (x < 0.3 ? (pos("low") - 0.5) * 1.4 * (1.0 - x / 0.3) : 0.0) + (x > 0.7 ? (pos("high") - 0.5) * 1.4 * ((x - 0.7) / 0.3) : 0.0); }, 160);
        else if (s == "width")
        {
            const double w = pos("width"), rx = Hh * (0.25 + w * 1.5), ry = Hh * 0.9;
            std::vector<Point> pts;
            for (int q = 0; q <= 48; ++q) pts.push_back(Point{r.x + r.w * 0.5 + std::min(rx, W * 0.5) * std::cos(2.0 * kPi * q / 48.0), cy + ry * std::sin(2.0 * kPi * q / 48.0)});
            poly(t, pts, ink, mini ? 1.0 : 1.4);
        }
    }

    void PulsarLab::paintControl(IRenderTarget &t) const
    {
        const double x0 = kWall;
        major(t, "06", tr(N_("CONTROL")), x0, kBody);
        const Prm *p = prm(mSel);
        if (!p) return;
        textR(t, mSel + "  \xC2\xB7  " + formatValue(p->spec, fromUnit(p->spec, p->shown.value())), kW - 12.0, kBody + 20.0, 10.0, font::mono(), cText());
        const auto ts = terms(mSel);
        minor(t, tr(N_("MODULATED BY")), x0 + 12.0, 498.0, x0 + 174.0, std::to_string(ts.size()));
        if (ts.empty())
        {
            // said in the column's width, wrapped by words
            const std::string why = routable(mSel) ? tr(N_("Nothing yet. Right-click the control, or drag a source onto it.")) : tr(N_("This control is not one a source can move."));
            std::string lineText;
            double y = 518.0;
            for (size_t i = 0; i <= why.size();)
            {
                const size_t sp = why.find(' ', i);
                const std::string w = why.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
                if (!lineText.empty() && textW(t, lineText + " " + w, 9.5, font::sans()) > 160.0)
                {
                    text(t, lineText, x0 + 12.0, y, 9.5, font::sans(), cMuted());
                    y += 13.0;
                    lineText = w;
                }
                else lineText += (lineText.empty() ? "" : " ") + w;
                if (sp == std::string::npos) break;
                i = sp + 1;
            }
            text(t, lineText, x0 + 12.0, y, 9.5, font::sans(), cMuted());
        }
        for (size_t k = 0; k < ts.size() && k < 6; ++k)
        {
            const double y = 504.0 + (double)k * 20.0;
            const Color c = sourceColor(ts[k].source);
            fill(t, Rect{x0 + 12.0, y + 6.0, 7.0, 7.0}, c);
            text(t, token(ts[k].source), x0 + 26.0, y + 13.5, 10.0, font::mono(), cText());
            const Rect bar{x0 + 74.0, y + 3.0, 50.0, 13.0};
            fill(t, bar, cWell());
            stroke(t, bar, cLine());
            const double mid = bar.x + bar.w * 0.5, w = bar.w * 0.5 * std::fabs(ts[k].amount);
            fill(t, Rect{ts[k].amount >= 0 ? mid : mid - w, bar.y + 1.0, std::max(1.0, w), bar.h - 2.0}, c);
            char b[16];
            std::snprintf(b, sizeof b, "%+.2f", ts[k].amount);
            textR(t, b, x0 + 160.0, y + 13.5, 9.0, font::mono(), cText());
            text(t, "\xC3\x97", x0 + 165.0, y + 14.0, 11.0, font::sans(), cMuted());
        }
        line(t, kEq.x - 5.5, 486.0, kEq.x - 5.5, kH, cLine());
        minor(t, tr(N_("EQUATION")), kEq.x, 498.0, kEq.right());
        fill(t, kEq, cWell());
        stroke(t, kEq, mEqError.empty() ? cLine2() : cLevel());
        {
            // the equation, wrapped at its plus and minus signs
            const std::string eq = equation(mSel);
            std::vector<std::string> lines(1);
            size_t from = 0;
            for (size_t i = 0; i <= eq.size(); ++i)
                if (i == eq.size() || (i > 0 && (eq[i] == '+' || eq[i] == '-') && eq[i - 1] == ' '))
                {
                    const std::string piece = eq.substr(from, i - from);
                    if (textW(t, lines.back() + piece, 10.0, font::mono()) > kEq.w - 14.0 && !lines.back().empty()) lines.push_back(std::string());
                    lines.back() += piece;
                    from = i;
                }
            for (size_t k = 0; k < lines.size() && k < 4; ++k) text(t, lines[k], kEq.x + 7.0, kEq.y + 15.0 + (double)k * 13.0, 10.0, font::mono(), cText());
            if (eq.empty()) text(t, "env1*0.5 + lfo1*0.2", kEq.x + 7.0, kEq.y + 15.0, 10.0, font::mono(), cDim());
        }
        text(t, textfit::ellipsize(t, mEqError.empty() ? tr(N_("Added to the value. Click to edit.")) : mEqError, kEq.w, 9.0, font::sans()), kEq.x, kEq.bottom() + 13.0, 9.0, font::sans(), mEqError.empty() ? cMuted() : cLevel());
        text(t, "env1\xE2\x80\xA6" "3  lfo1\xE2\x80\xA6" "3  vel  pitch", kEq.x, kEq.bottom() + 26.0, 8.5, font::mono(), cDim());
        text(t, "macro1\xE2\x80\xA6" + std::to_string(macroCount()), kEq.x, kEq.bottom() + 38.0, 8.5, font::mono(), cDim());
        line(t, kRange.x - 5.5, 486.0, kRange.x - 5.5, kH, cLine());
        // the range: each source's reach in its colour, the total underneath
        const double pos = p->shown.value();
        double tlo = 0.0, thi = 0.0;
        auto X = [&](double v) { return kRange.x + std::clamp(v, 0.0, 1.0) * kRange.w; };
        const Rect box{kRange.x, kRange.y, kRange.w, kRange.h - 16.0};
        fill(t, box, cWell());
        stroke(t, box, cLine());
        for (size_t k = 0; k < ts.size() && k < 6; ++k)
        {
            double lo = 0, hi = 1;
            sourceRange(ts[k].source, lo, hi);
            const double a = pos + ts[k].amount * lo, b = pos + ts[k].amount * hi;
            tlo += std::min(ts[k].amount * lo, ts[k].amount * hi);
            thi += std::max(ts[k].amount * lo, ts[k].amount * hi);
            fill(t, Rect{X(std::min(a, b)), box.y + 8.0 + (double)k * 12.0, std::max(1.0, X(std::max(a, b)) - X(std::min(a, b))), 6.0}, sourceColor(ts[k].source));
        }
        fill(t, Rect{X(pos + tlo), box.bottom() + 5.0, std::max(1.0, X(pos + thi) - X(pos + tlo)), 4.0}, cText());
        line(t, X(pos), box.y, X(pos), box.bottom() + 12.0, cText(), 1.5);
        minor(t, tr(N_("RANGE")), kRange.x, 498.0, kW - 12.0,
              formatValue(p->spec, fromUnit(p->spec, std::clamp(pos + tlo, 0.0, 1.0))) + " \xE2\x80\xA6 " + formatValue(p->spec, fromUnit(p->spec, std::clamp(pos + thi, 0.0, 1.0))));
    }

    void PulsarLab::paintHelp(IRenderTarget &t) const
    {
        const double a = mHelp.value();
        if (a <= 0.001) return;
        t.pushLayer(a);
        const double W = designW(), H = designH(), top = mCompact ? 44.0 : kTop;
        fill(t, Rect{0.0, top, W, H - top}, A(cBg(), 0.95));
        text(t, tr(N_("HOW TO USE PULSAR")), 28.0, top + 34.0, 13.0, font::sansSemiBold(), cText(), 2.4);
        text(t, tr(N_("click ? again to close")), 250.0, top + 34.0, 11.0, font::sans(), cMuted());
        static const char *title[] = {N_("Read it left to right"), N_("Turn a control"), N_("Modulate anything"), N_("Read the rings"), N_("Use 06 Control"), N_("Macros, velocity and pitch")};
        static const char *body[] = {
            N_("01 Sources make the sound, 02 Filter shapes it, 03 Amp sets its level over time, 04 Modulation moves things, 05 Effects come last, 06 Control shows what moves the control you clicked."),
            N_("Drag a dial up or down. Hold Shift for fine steps. Double-click to reset. The cutoff is a slider under the filter plot: drag it sideways."),
            N_("Right-click a control and pick a source, or drag a source onto it: an ENV or LFO tab, the number of a macro, vel or pitch. Amber is an envelope, cyan an LFO, violet a macro, green the keys."),
            N_("Each source draws an outer arc on the dial: from the value to where that source can push it. More arcs, more sources."),
            N_("Click a control to select it. 06 Control lists its sources and amounts, and the same thing as an equation you can type, with its range drawn."),
            N_("Add up to 20 macros. vel and pitch are the note you play: drop them on a control so harder or higher notes change it.")};
        for (int k = 0; k < 6; ++k)
        {
            const double cw = (W - 56.0 - 28.0) / 3.0, ch = mCompact ? 178.0 : 136.0;
            const Rect c{28.0 + (k % 3) * (cw + 14.0), top + 54.0 + (k / 3) * (ch + 14.0), cw, ch};
            fill(t, c, cPanel());
            stroke(t, c, cLine2());
            text(t, std::to_string(k + 1), c.x + 14.0, c.y + 22.0, 10.0, font::mono(), cMuted());
            text(t, tr(title[k]), c.x + 14.0, c.y + 42.0, 12.5, font::sansSemiBold(), cText());
            // the body, wrapped by words
            std::string words = tr(body[k]), lineText;
            double y = c.y + 62.0;
            size_t i = 0;
            while (i <= words.size())
            {
                const size_t sp = words.find(' ', i);
                const std::string w = words.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
                if (!lineText.empty() && textW(t, lineText + " " + w, 11.0, font::sans()) > c.w - 28.0)
                {
                    text(t, lineText, c.x + 14.0, y, 11.0, font::sans(), cMuted());
                    y += 15.0;
                    lineText = w;
                }
                else lineText += (lineText.empty() ? "" : " ") + w;
                if (sp == std::string::npos) break;
                i = sp + 1;
            }
            text(t, lineText, c.x + 14.0, y, 11.0, font::sans(), cMuted());
        }
        t.popLayer();
    }

    void PulsarLab::paintVoice(IRenderTarget &t) const
    {
        const double a = mVoice.value();
        if (a <= 0.001) return;
        t.pushLayer(a);
        fill(t, Rect{mCompact ? 76.0 : 0.0, mCompact ? 44.0 : kTop, designW(), designH()}, A(cBg(), 0.72));
        fill(t, mVoiceSheet, cPanel());
        stroke(t, mVoiceSheet, cText());
        major(t, "00", tr(N_("VOICE")), mVoiceSheet.x, mVoiceSheet.y);
        textR(t, tr(N_("how the keys play, and what the page leaves out")), mVoiceSheet.right() - 12.0, mVoiceSheet.y + 20.0, 9.5, font::sans(), cMuted());
        if (mVoiceOn)
        {
            std::string lastChoice;
            for (const auto &h : mOver)
            {
                if (h.kind == Hit::Dial && mVoiceSheet.contains(Point{h.r.x + 1.0, h.r.y + 1.0}))
                {
                    paintDial(t, h);
                    textC(t, prefixOf(h.a).empty() ? tr(N_("out")) : prefixOf(h.a), h.r.x + h.r.w * 0.5, h.r.y + 69.0, 8.0, font::mono(), cDim());
                }
                else if (h.kind == Hit::Step && h.i == -1 && h.a != lastChoice && mVoiceSheet.contains(Point{h.r.x + 1.0, h.r.y + 1.0}))
                {
                    lastChoice = h.a;
                    const Rect c{h.r.x, h.r.y, h.r.w * 2.0, h.r.h};
                    const Rect box{c.x + 4.0, c.y + 8.0, c.w - 8.0, 24.0};
                    stroke(t, box, cLine2());
                    textC(t, textfit::ellipsize(t, shortChoice(choiceName(h.a)), box.w - 6.0, 9.5, font::mono()), c.x + c.w * 0.5, box.y + 16.0, 9.5, font::mono(), cText());
                    textC(t, shortName(h.a), c.x + c.w * 0.5, c.y + 47.0, 9.5, font::sans(), cMuted());
                    textC(t, prefixOf(h.a), c.x + c.w * 0.5, c.y + 69.0, 8.0, font::mono(), cDim());
                }
            }
        }
        t.popLayer();
    }

    void PulsarLab::onPaint(IRenderTarget &t) const
    {
        if (mCompact) { paintCompact(t); return; }
        fill(t, Rect{0.0, 0.0, kW, kH}, cBg());
        fill(t, Rect{0.0, kTop, kWall, kBody - kTop}, cPanel()); // the sources: the one lighter block — the eye's first stop
        // the top bar
        text(t, "PULSAR", 16.0, 25.5, 14.0, font::sansSemiBold(), cText(), 4.6);
        text(t, tr(N_("WAVETABLE SYNTHESIZER")), 118.0, 25.0, 9.0, font::sans(), cMuted(), 1.2);
        {
            const Rect vr = voiceRect(), hr = helpRect();
            const PulsarPreset *cur = mPreset >= 0 && mPreset < (int)mPresets.size() ? &mPresets[(size_t)mPreset] : nullptr;
            stroke(t, Rect{mPrev.x, mPrev.y, mNext.right() - mPrev.x, mPrev.h}, mBrowserOn ? cText() : cLine());
            tri(t, mPrev.x + 12.0, mPrev.y + 13.0, -1, cMuted());
            tri(t, mNext.x + 12.0, mNext.y + 13.0, 1, cMuted());
            const std::string shown = !mPresetError.empty() ? mPresetError : mPresetName;
            textC(t, textfit::ellipsize(t, shown, mName.w - 8.0, 10.5, font::mono()), mName.x + mName.w * 0.5, mName.y + 17.0, 10.5, font::mono(), mPresetError.empty() ? cText() : cLevel());
            stroke(t, mSaveR, cLine());
            textC(t, tr(N_("save")), mSaveR.x + mSaveR.w * 0.5, mSaveR.y + 17.0, 10.0, font::mono(), cur && !cur->init && !cur->factory ? cText() : cMuted());
            stroke(t, mSaveAsR, cLine());
            textC(t, tr(N_("save as")), mSaveAsR.x + mSaveAsR.w * 0.5, mSaveAsR.y + 17.0, 10.0, font::mono(), cText());
            stroke(t, vr, mVoiceOn ? cText() : cLine());
            textC(t, tr(N_("voice")), vr.x + vr.w * 0.5, vr.y + 17.0, 10.0, font::mono(), mVoiceOn ? cText() : cMuted());
            stroke(t, hr, mHelpOn ? cText() : cLine());
            textC(t, "?", hr.x + hr.w * 0.5, hr.y + 18.0, 12.0, font::sansSemiBold(), mHelpOn ? cText() : cMuted());
        }
        line(t, 0.0, kTop + 0.5, kW, kTop + 0.5, cLine());
        line(t, kWall + 0.5, kTop, kWall + 0.5, kH, cLine());
        line(t, kWall2 + 0.5, kTop, kWall2 + 0.5, kBody, cLine());
        line(t, kWall, kMid + 0.5, kW, kMid + 0.5, cLine());
        line(t, 0.0, kBody + 0.5, kW, kBody + 0.5, cLine());
        line(t, kRackW + 0.5, kBody, kRackW + 0.5, kH, cLine());

        // 01 sources
        major(t, "01", tr(N_("SOURCES")), 0.0, kTop);
        for (int o = 0; o < 2; ++o)
        {
            const std::string osc = o == 0 ? "osc1" : "osc2";
            const double y0 = kOscY + o * kOscH;
            line(t, 0.0, y0 - 0.5, kWall, y0 - 0.5, cLine());
            text(t, tr(o == 0 ? N_("OSCILLATOR 1") : N_("OSCILLATOR 2")), 12.0, y0 + 15.0, 9.0, font::sansMedium(), cMuted(), 1.4);
            const Rect pk{118.0, y0 + 3.0, 140.0, 18.0};
            fill(t, pk, cWell());
            stroke(t, pk, cLine2());
            tri(t, pk.x + 10.0, pk.y + 9.0, -1, cMuted());
            tri(t, pk.right() - 10.0, pk.y + 9.0, 1, cMuted());
            textC(t, shortChoice(choiceName(osc + ".wave")), pk.x + pk.w * 0.5, pk.y + 13.0, 10.0, font::mono(), cText());
            const std::string kind = choice(osc + ".wave") >= 4 ? tr(N_("wavetable")) : tr(N_("shape"));
            text(t, kind, 266.0, y0 + 15.0, 9.0, font::sans(), cDim());
            line(t, 274.0 + textW(t, kind, 9.0, font::sans()), y0 + 12.0, kWall - 12.0, y0 + 12.0, cLine());
            paintOsc(t, osc, Rect{12.0, y0 + 24.0, kOscScreenW, 120.0});
        }
        line(t, 0.0, kSubY - 0.5, kWall, kSubY - 0.5, cLine());
        minor(t, tr(N_("SUB")), 12.0, kSubY + 15.0, kWall - 12.0);
        {
            const Rect sr{12.0, kSubY + 24.0, 158.0, 60.0};
            screen(t, sr);
            std::vector<Point> pts;
            const std::string w = choiceName("sub.wave");
            for (int q = 0; q <= 96; ++q) pts.push_back(Point{sr.x + 6.0 + (sr.w - 12.0) * q / 96.0, sr.y + sr.h * 0.5 - sr.h * 0.36 * waveAt(w, q / 96.0)});
            poly(t, pts, cText(), 1.4);
            text(t, tr(N_("wave")), 182.0, kSubY + 40.0, 9.0, font::mono(), cMuted());
            text(t, tr(N_("octave")), 182.0, kSubY + 70.0, 9.0, font::mono(), cMuted());
        }
        // the keys of the page: the sub's wave and octave, the filter's type
        for (const auto &h : mHits)
            if (h.kind == Hit::Choice)
            {
                const Prm *m = prm(h.a);
                if (!m || h.i >= (int)m->spec.choices.size()) continue;
                const bool on = h.i == choice(h.a);
                if (on) fill(t, h.r, cText());
                stroke(t, Rect{h.r.x, h.r.y, h.r.w + 1.0, h.r.h}, cLine2());
                textC(t, shortChoice(m->spec.choices[(size_t)h.i]), h.r.x + h.r.w * 0.5, h.r.y + h.r.h * 0.5 + 3.5, 9.5, font::mono(), on ? cBg() : cMuted());
            }
        // 02 filter, 03 amp
        major(t, "02", tr(N_("FILTER")), kWall, kTop);
        paintFilter(t, mPlot);
        {
            const Prm *p = prm("filter.cutoff");
            const double pos = p ? p->shown.value() : 0.5;
            fill(t, mCutoff, cPanel());
            stroke(t, mCutoff, mSel == "filter.cutoff" ? A(cText(), 0.6) : cLine());
            if (!mSrcDrag.empty()) stroke(t, mCutoff, A(sourceColor(mSrcDrag), (mSrcTarget == "filter.cutoff" ? 1.0 : 0.35) * mDropLight.value()));
            int row = 0;
            for (const auto &tm : terms("filter.cutoff"))
            {
                double lo = 0, hi = 1;
                sourceRange(tm.source, lo, hi);
                const double a = std::clamp(pos + tm.amount * lo, 0.0, 1.0), b = std::clamp(pos + tm.amount * hi, 0.0, 1.0);
                fill(t, Rect{mCutoff.x + std::min(a, b) * mCutoff.w, mCutoff.bottom() - 4.0 - row * 4.0, std::max(1.0, std::fabs(b - a) * mCutoff.w), 3.0}, sourceColor(tm.source));
                if (++row >= 3) break;
            }
            fill(t, Rect{mCutoff.x + pos * mCutoff.w - 3.5, mCutoff.y - 1.0, 7.0, mCutoff.h + 2.0}, cText());
            static const std::pair<double, const char *> ticks[] = {{20.0, "20"}, {100.0, "100"}, {1000.0, "1k"}, {10000.0, "10k"}, {20000.0, "20k"}};
            for (const auto &tk : ticks)
            {
                const double x = mCutoff.x + mCutoff.w * std::log(tk.first / 20.0) / std::log(1000.0), w = textW(t, tk.second, 8.0, font::mono());
                text(t, tk.second, tk.first <= 20.0 ? x : tk.first >= 20000.0 ? x - w : x - w * 0.5, mCutoff.bottom() + 11.0, 8.0, font::mono(), cDim());
            }
            text(t, shortName("filter.cutoff"), mPlot.x, 210.0, 9.0, font::mono(), cMuted());
            if (p && p->bound) text(t, bindingText(p->spec.formula), mPlot.x, 234.0, 17.0, font::mono(), palette::primary());
            else if (p) text(t, formatValue(p->spec, fromUnit(p->spec, pos)), mPlot.x, 234.0, 17.0, font::mono(), cText());
            if (p && p->lit.value() > 0.001) fill(t, mCutoff, A(cText(), 0.10 * p->lit.value()));
        }
        major(t, "03", tr(N_("AMP")), kWall2, kTop);
        paintEnv(t, "amp", Rect{kWall2 + 12.0, 66.0, kW - kWall2 - 24.0, 112.0}, cText());
        // 04 modulation
        major(t, "04", tr(N_("MODULATION")), kWall, kMid);
        for (const auto &h : mHits)
        {
            if (h.kind == Hit::Chip)
            {
                const bool macro = h.a.rfind("macro", 0) == 0;
                const bool clipped = h.clip.w > 0.0;
                if (clipped) { t.save(); t.clipRect(h.clip.x, h.clip.y, h.clip.w, h.clip.h); }
                fill(t, h.r, cPanel());
                stroke(t, h.r, h.a == mSrcDrag ? sourceColor(h.a) : cLine2());
                fill(t, Rect{h.r.x + 5.0, h.r.y + (h.r.h - 7.0) * 0.5, 7.0, 7.0}, sourceColor(h.a));
                text(t, macro ? h.a.substr(6) : h.a, h.r.x + 16.0, h.r.y + h.r.h * 0.5 + 3.5, 9.5, font::mono(), cText());
                if (clipped) t.restore();
            }
            else if (h.kind == Hit::EnvTab || h.kind == Hit::LfoTab)
            {
                const bool on = h.kind == Hit::EnvTab ? !mModLfo && h.i == mEnvTab : mModLfo && h.i == mLfoTab;
                stroke(t, Rect{h.r.x, h.r.y, h.r.w + 1.0, h.r.h}, h.a == mSrcDrag ? sourceColor(h.a) : cLine());
                if (on) { fill(t, Rect{h.r.x + 1.0, h.r.y + 1.0, h.r.w - 1.0, h.r.h - 2.0}, cWell()); line(t, h.r.x, h.r.bottom() - 0.5, h.r.right(), h.r.bottom() - 0.5, cText()); }
                fill(t, Rect{h.r.x + 5.0, h.r.y + 6.5, 7.0, 7.0}, sourceColor(h.a));
                std::string up;
                for (char ch : h.a) if (ch != ' ') up += (char)std::toupper((unsigned char)ch);
                text(t, up, h.r.x + 16.0, h.r.y + 14.0, 9.5, font::sansMedium(), on ? cText() : cMuted(), 0.6);
            }
        }
        if (!mModLfo) paintEnv(t, "env" + std::to_string(mEnvTab + 1), mLfoScreen, cEnv());
        else
        {
            paintLfo(t, mLfoScreen);
            const std::string l = "lfo" + std::to_string(mLfoTab + 1);
            const Prm *s = prm(l + ".sync");
            const int k = choice(l + ".sync"), n = s ? (int)s->spec.choices.size() : 1;
            if (k > 0)
            {
                textC(t, shortChoice(choiceName(l + ".sync")), kWall + 56.0, kMid + 168.0, 15.0, font::mono(), cLfo());
                textC(t, tr(N_("beat")), kWall + 56.0, kMid + 187.0, 9.5, font::sans(), cMuted());
            }
            text(t, tr(N_("sync")), mSync.x, mSync.y - 5.0, 9.0, font::mono(), cMuted());
            textR(t, k > 0 ? shortChoice(choiceName(l + ".sync")) : tr(N_("free")), mSync.right(), mSync.y - 5.0, 9.0, font::mono(), cText());
            fill(t, mSync, cWell());
            stroke(t, mSync, cLine());
            fill(t, Rect{mSync.x + 1.0, mSync.y + 1.0, std::max(2.0, (mSync.w - 2.0) * k / std::max(1, n - 1)), mSync.h - 2.0}, cLfo());
        }
        minor(t, tr(N_("MACROS")), kWall2 + 12.0, kMid + 16.0, kW - 12.0, fillIn(tr(N_("{1} of 20")), std::to_string(macroCount())));
        t.save();
        t.clipRect(mMacroList.x, mMacroList.y, mMacroList.w, mMacroList.h);
        for (const auto &h : mHits)
        {
            if (h.kind == Hit::MacroBar)
            {
                const Prm *p = prm(h.a);
                const double y = h.r.y - 4.0;
                line(t, mMacroList.x, y + mMacroRowH - 0.5, mMacroList.right(), y + mMacroRowH - 0.5, cLine());
                text(t, textfit::ellipsize(t, macroName(h.i), 54.0, 10.0, font::sans()), mMacroList.x + 36.0, y + 14.0, 10.0, font::sans(), cText());
                fill(t, h.r, cWell());
                stroke(t, h.r, cLine());
                if (p)
                {
                    fill(t, Rect{h.r.x + 1.0, h.r.y + 1.0, (h.r.w - 2.0) * p->shown.value(), h.r.h - 2.0}, cMacro());
                    textR(t, formatValue(p->spec, fromUnit(p->spec, p->shown.value())), mMacroList.right() - 6.0, y + 14.0, 9.0, font::mono(), cText());
                }
            }
            else if (h.kind == Hit::AddMacro) textC(t, tr(N_("+ Add macro")), h.r.x + h.r.w * 0.5, h.r.y + 14.0, 10.0, font::sans(), cMuted());
        }
        t.restore();
        stroke(t, mMacroList, cLine());
        // 05 effects
        const auto in = rack();
        major(t, "05", tr(N_("EFFECTS")), 0.0, kBody);
        textR(t, fillIn(tr(N_("{1} of 13")), std::to_string(in.size())), kRackW - 12.0, kBody + 20.0, 10.0, font::sans(), cMuted());
        line(t, 0.0, mRackList.y - 0.5, kRackW, mRackList.y - 0.5, cLine());
        t.save();
        t.clipRect(mRackList.x, mRackList.y, mRackList.w, mRackList.h);
        for (const auto &h : mHits)
        {
            if (h.kind == Hit::RackRow)
            {
                const Rect &r = h.r;
                const bool on = choice(h.a + ".on") > 0;
                if (h.a == mFxSel) { fill(t, r, cWell()); fill(t, Rect{r.x, r.y, 2.0, r.h}, cText()); }
                if (h.a == mRowTarget && !mRowDrag.empty() && mRowDrag != h.a) line(t, r.x, r.y + 0.5, r.right(), r.y + 0.5, cLevel(), 2.0);
                line(t, r.x, r.bottom() - 0.5, r.right(), r.bottom() - 0.5, cLine());
                text(t, "::", r.x + 8.0, r.y + 14.5, 10.0, font::mono(), cDim());
                text(t, std::to_string(h.i + 1), r.x + 24.0, r.y + 14.5, 9.0, font::mono(), cMuted());
                text(t, slotTitle(h.a), r.x + 42.0, r.y + 15.0, 11.0, font::sans(), on ? cText() : cMuted());
                paintFx(t, h.a, Rect{r.x + 140.0, r.y + 3.0, 50.0, 16.0}, true);
                const Rect sw{r.x + 200.0, r.y + 5.0, 22.0, 12.0};
                stroke(t, sw, cLine2());
                fill(t, Rect{on ? sw.right() - 10.0 : sw.x + 2.0, sw.y + 2.0, 8.0, sw.h - 4.0}, on ? cText() : cDim());
                text(t, "\xC3\x97", r.x + 232.0, r.y + 15.5, 12.0, font::sans(), cMuted());
            }
            else if (h.kind == Hit::AddEffect) textC(t, tr(N_("+ Add effect")), h.r.x + h.r.w * 0.5, h.r.y + 15.0, 10.0, font::sans(), cMuted());
        }
        t.restore();
        if (!mFxSel.empty())
        {
            const auto at = std::find(in.begin(), in.end(), mFxSel);
            const bool on = choice(mFxSel + ".on") > 0;
            std::string title = slotTitle(mFxSel);
            for (auto &ch : title) ch = (char)std::toupper((unsigned char)ch);
            major(t, ("05." + std::to_string((int)(at - in.begin()) + 1)).c_str(), title, kRackW, kBody);
            textR(t, on ? tr(N_("on")) : tr(N_("bypassed")), kRackW + kFxW - 12.0, kBody + 20.0, 10.0, font::sans(), cMuted());
            paintFx(t, mFxSel, Rect{kRackW + 12.0, 484.0, kFxPic, 144.0}, false);
            std::string lastChoice;
            for (const auto &h : mHits)
                if (h.kind == Hit::Step && h.i == -1 && prefixOf(h.a) == mFxSel && h.a != lastChoice)
                {
                    lastChoice = h.a;
                    const Rect c{h.r.x, h.r.y, h.r.w * 2.0, h.r.h};
                    const Rect box{c.x + 4.0, c.y + 8.0, c.w - 8.0, 24.0};
                    stroke(t, box, cLine2());
                    textC(t, textfit::ellipsize(t, shortChoice(choiceName(h.a)), box.w - 6.0, 9.5, font::mono()), c.x + c.w * 0.5, box.y + 16.0, 9.5, font::mono(), cText());
                    textC(t, shortName(h.a), c.x + c.w * 0.5, c.y + 47.0, 9.5, font::sans(), cMuted());
                }
        }
        else
        {
            major(t, "05.\xE2\x80\x93", tr(N_("NO EFFECT")), kRackW, kBody);
            text(t, tr(N_("Add one from the list.")), kRackW + 12.0, 506.0, 10.0, font::sans(), cMuted());
        }
        // every dial on the page (a sheet over the page draws its own, over this: the page stays as it is under it)
        for (const auto &h : mHits)
            if (h.kind == Hit::Dial) paintDial(t, h);
        paintControl(t);
        // a source in the hand
        if (!mSrcDrag.empty())
        {
            const std::string label = token(mSrcDrag);
            const Rect chip{mSrcAt.x + 8.0, mSrcAt.y - 20.0, textW(t, label, 10.0, font::mono()) + 22.0, 18.0};
            fill(t, chip, cPanel());
            stroke(t, chip, sourceColor(mSrcDrag));
            fill(t, Rect{chip.x + 5.0, chip.y + 5.5, 7.0, 7.0}, sourceColor(mSrcDrag));
            text(t, label, chip.x + 16.0, chip.y + 13.0, 10.0, font::mono(), cText());
        }
        paintVoice(t);
        paintBrowser(t);
        paintHelp(t);
    }

    void PulsarLab::paintBrowser(IRenderTarget &t) const
    {
        const double a = mBrowser.value();
        if (a <= 0.001) return;
        t.pushLayer(a);
        fill(t, mBrowserR, cPanel());
        stroke(t, mBrowserR, cText());
        line(t, mBrowserR.x + mFolderW + 0.5, mBrowserR.y, mBrowserR.x + mFolderW + 0.5, mBrowserR.bottom(), cLine());
        const std::string playing = mPreset >= 0 && mPreset < (int)mPresets.size() ? mPresets[(size_t)mPreset].name : std::string();
        if (mBrowserOn)
            for (const auto &h : mOver)
            {
                if (h.kind == Hit::Folder)
                {
                    const bool on = h.i == mCat;
                    if (on) fill(t, Rect{h.r.x + 1.0, h.r.y, h.r.w - 1.0, h.r.h}, cText());
                    text(t, textfit::ellipsize(t, h.a, h.r.w - 44.0, 10.5, font::sans()), h.r.x + 10.0, h.r.y + h.r.h * 0.5 + 4.0, mCompact ? 13.0 : 10.5, font::sans(), on ? cBg() : cText());
                    textR(t, std::to_string(inFolder(h.i).size()), h.r.right() - 8.0, h.r.y + h.r.h * 0.5 + 4.0, 9.0, font::mono(), on ? cBg() : cDim());
                }
                else if (h.kind == Hit::PresetRow)
                {
                    t.save();
                    t.clipRect(h.clip.x, h.clip.y, h.clip.w, h.clip.h);
                    const bool on = h.a == playing;
                    if (on) fill(t, Rect{h.r.x + 1.0, h.r.y, 2.0, h.r.h}, cLevel());
                    text(t, textfit::ellipsize(t, h.a, h.r.w - 70.0, 10.5, font::mono()), h.r.x + 12.0, h.r.y + h.r.h * 0.5 + 4.0, mCompact ? 13.0 : 10.5, font::mono(), on ? cText() : cMuted());
                    if (h.i >= 0 && h.i < (int)mPresets.size() && mPresets[(size_t)h.i].factory) textR(t, tr(N_("factory")), h.r.right() - 10.0, h.r.y + h.r.h * 0.5 + 4.0, 8.5, font::sans(), cDim());
                    t.restore();
                }
            }
        t.popLayer();
    }

    // ── R-UI-37: the compact layout ─────────────────────────────────────────────────────────

    void PulsarLab::moveInRack(const std::string &slot, const std::string &target, bool after)
    {
        // the rack reordered: every slot's place written as the order now is — ONE line, only what moved
        std::vector<std::string> all;
        for (const auto &sl : kRack) all.push_back(sl.prefix);
        std::stable_sort(all.begin(), all.end(), [this](const std::string &a, const std::string &b) {
            const double pa = value(a + ".place"), pb = value(b + ".place");
            if (pa != pb) return pa < pb;
            return prm(a + ".place")->spec.def < prm(b + ".place")->spec.def;
        });
        if (std::find(all.begin(), all.end(), slot) == all.end() || std::find(all.begin(), all.end(), target) == all.end() || slot == target) return;
        all.erase(std::find(all.begin(), all.end(), slot));
        auto at = std::find(all.begin(), all.end(), target);
        all.insert(after ? at + 1 : at, slot);
        std::string out;
        for (size_t k = 0; k < all.size(); ++k)
            if ((int)std::lround(value(all[k] + ".place")) != (int)k + 1) out += (out.empty() ? "" : " ") + all[k] + ".place=" + std::to_string(k + 1);
        if (!out.empty()) send(out);
    }

    void PulsarLab::setCompact(bool compact)
    {
        mCompact = compact;
        width.set(designW());
        height.set(designH());
        if (compact)
        {
            mPrev = Rect{104.0, 5.0, 44.0, 34.0}; mName = Rect{148.0, 5.0, 250.0, 34.0}; mNext = Rect{398.0, 5.0, 44.0, 34.0};
            mSaveR = Rect{448.0, 5.0, 56.0, 34.0}; mSaveAsR = Rect{508.0, 5.0, 74.0, 34.0};
            mBrowserR = Rect{104.0, 42.0, 560.0, 352.0};
            mVoiceSheet = Rect{86.0, 50.0, 704.0, 344.0};
            mFolderW = 180.0; mBrowseRow = 44.0; mMacroRowH = 56.0; mRackRowH = 56.0;
            if (mSel == "filter.cutoff") mSel = "osc1.level";
        }
        layout();
    }
    void PulsarLab::showSection(const std::string &id)
    {
        mTab = id;
        if (mSheetOn) { mSheetOn = false; mSheet.animateTo(0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, mNow); }
        layout();
    }
    Rect PulsarLab::sectionRect(const std::string &id) const { const Hit *h = find(Hit::Tab, id); return h ? h->r : Rect{}; }
    Rect PulsarLab::nudgeRect(int dir) const { for (const auto &h : mHits) if (h.kind == Hit::Nudge && h.i == dir) return h.r; return Rect{}; }
    Rect PulsarLab::modRect() const { for (const auto &h : mHits) if (h.kind == Hit::Sheet) return h.r; return Rect{}; }
    Rect PulsarLab::toggleRect(const std::string &source) const { for (const auto &h : mOver) if (h.kind == Hit::Toggle && h.a == source) return h.r; return Rect{}; }
    Rect PulsarLab::rackMoveRect(const std::string &slot, int dir) const { for (const auto &h : mHits) if (h.kind == Hit::RackMove && h.a == slot && h.i == dir) return h.r; return Rect{}; }
    Rect PulsarLab::layoutRect() const { for (const auto &h : mHits) if (h.kind == Hit::Layout) return h.r; return Rect{}; }

    namespace
    {
        constexpr double cTop = 44.0, cRail = 76.0, cStrip = 404.0;      // the bar's bottom, the rail's right, the strip's top
        const Rect cMain{86.0, 54.0, 704.0, 340.0};                       // a section's area
        struct Sec { const char *id, *num, *title; };
        const Sec cSecs[] = {{"osc1", "01", N_("OSC 1")}, {"osc2", "01", N_("OSC 2")}, {"sub", "01", N_("SUB")}, {"filter", "02", N_("FILTER")},
                             {"amp", "03", N_("AMP")}, {"mod", "04", N_("MOD")}, {"macro", "04", N_("MACRO")}, {"fx", "05", N_("FX")}};
    }

    void PulsarLab::layoutCompact()
    {
        mHits.clear();
        mOver.clear();
        mInto = &mHits;
        add(Hit::PresetStep, mPrev, std::string(), -1);
        add(Hit::Presets, mName);
        add(Hit::PresetStep, mNext, std::string(), 1);
        add(Hit::Save, mSaveR);
        add(Hit::SaveAs, mSaveAsR);
        add(Hit::Voice, Rect{588.0, 5.0, 60.0, 34.0});
        add(Hit::Help, Rect{652.0, 5.0, 44.0, 34.0});
        if (onFullLayout) add(Hit::Layout, Rect{700.0, 5.0, 90.0, 34.0});
        const double railH = (kCompactH - cTop) / 8.0;
        for (int k = 0; k < 8; ++k) add(Hit::Tab, Rect{0.0, cTop + k * railH, cRail, railH}, cSecs[k].id);
        mBar = mHits.size(); // the bar and the rail answer under any sheet
        auto grid = [&](const Rect &area, int cols, const std::vector<std::string> &names) {
            const int rows = ((int)names.size() + cols - 1) / cols;
            const double w = area.w / cols, hh = area.h / std::max(1, rows);
            for (size_t k = 0; k < names.size(); ++k)
            {
                const Rect cell{area.x + w * (double)(k % cols), area.y + hh * (double)(k / cols), w, hh};
                const Prm *p = prm(names[k]);
                if (p && !p->spec.choices.empty())
                {
                    add(Hit::Step, Rect{cell.x, cell.y, cell.w * 0.5, cell.h}, names[k], -1);
                    add(Hit::Step, Rect{cell.x + cell.w * 0.5, cell.y, cell.w * 0.5, cell.h}, names[k], 1);
                }
                else add(Hit::Dial, cell, names[k]);
            }
        };
        auto picker = [&](const Rect &r, const std::string &param) {
            add(Hit::Step, Rect{r.x, r.y, 48.0, r.h}, param, -1);
            add(Hit::Name, Rect{r.x + 48.0, r.y, r.w - 96.0, r.h}, param);
            add(Hit::Step, Rect{r.right() - 48.0, r.y, 48.0, r.h}, param, 1);
        };
        mPlot = mCutoff = mLfoScreen = mSync = mMacroList = mRackList = Rect{};
        if (mTab == "osc1" || mTab == "osc2")
        {
            picker(Rect{cMain.x, cMain.bottom() - 44.0, 230.0, 44.0}, mTab + ".wave");
            grid(Rect{cMain.x + 240.0, cMain.y, cMain.w - 240.0, cMain.h}, 5,
                 {mTab + ".octave", mTab + ".semi", mTab + ".fine", mTab + ".position", mTab + ".width", mTab + ".unison", mTab + ".detune", mTab + ".blend", mTab + ".spread", mTab + ".level"});
        }
        else if (mTab == "sub")
        {
            picker(Rect{cMain.x, cMain.bottom() - 44.0, 230.0, 44.0}, "sub.wave");
            add(Hit::Choice, Rect{cMain.x + 240.0, cMain.y + 18.0, 132.0, 56.0}, "sub.octave", 0);
            add(Hit::Choice, Rect{cMain.x + 372.0, cMain.y + 18.0, 132.0, 56.0}, "sub.octave", 1);
            add(Hit::Dial, Rect{cMain.x + 240.0, cMain.y + 84.0, 264.0, cMain.h - 84.0}, "sub.level");
            add(Hit::Dial, Rect{cMain.x + 514.0, cMain.y + 18.0, 190.0, cMain.h - 18.0}, "sub.noise");
        }
        else if (mTab == "filter")
        {
            mPlot = Rect{cMain.x, cMain.y, 544.0, 212.0};
            mCutoff = Rect{cMain.x, cMain.y + 212.0, 544.0, 36.0};
            add(Hit::Slider, mCutoff, "filter.cutoff");
            for (int k = 0; k < 5; ++k) add(Hit::Choice, Rect{cMain.x + k * 544.0 / 5.0, cMain.bottom() - 44.0, 544.0 / 5.0, 44.0}, "filter.mode", k);
            grid(Rect{cMain.x + 554.0, cMain.y + 66.0, 150.0, cMain.h - 66.0}, 1, {"filter.res", "filter.drive"});
        }
        else if (mTab == "amp") grid(Rect{cMain.x, cMain.bottom() - 150.0, cMain.w, 150.0}, 5, {"amp.attack", "amp.decay", "amp.sustain", "amp.release", "volume"});
        else if (mTab == "mod")
        {
            const std::string e = "env" + std::to_string(mEnvTab + 1), l = "lfo" + std::to_string(mLfoTab + 1);
            for (int k = 0; k < 3; ++k)
            {
                add(Hit::EnvTab, Rect{cMain.x + k * 115.0, cMain.y, 115.0, 40.0}, "env " + std::to_string(k + 1), k);
                add(Hit::LfoTab, Rect{cMain.x + 355.0 + k * 116.3, cMain.y, 116.3, 40.0}, "lfo " + std::to_string(k + 1), k);
            }
            grid(Rect{cMain.x, cMain.bottom() - 118.0, 345.0, 118.0}, 4, {e + ".attack", e + ".decay", e + ".sustain", e + ".release"});
            mLfoScreen = Rect{cMain.x + 355.0, cMain.y + 44.0, 349.0, 170.0};
            add(Hit::LfoScreen, mLfoScreen, l);
            mSync = Rect{cMain.x + 367.0, cMain.bottom() - 52.0, 220.0, 32.0};
            add(Hit::Sync, mSync, l + ".sync");
            if (choice(l + ".sync") == 0) add(Hit::Dial, Rect{cMain.right() - 104.0, cMain.bottom() - 118.0, 104.0, 118.0}, l + ".rate");
        }
        else if (mTab == "macro")
        {
            mMacroList = cMain;
            const int n = macroCount(), rows = n + (n < 20 ? 1 : 0), shown = (int)(mMacroList.h / mMacroRowH);
            mMacroS.to = std::clamp(mMacroS.to, 0, std::max(0, rows - shown));
            for (int m = 0; m < rows; ++m)
            {
                const Rect r{mMacroList.x, mMacroList.y + ((double)m - mMacroS.at.value()) * mMacroRowH, mMacroList.w, mMacroRowH};
                if (r.bottom() <= mMacroList.y || r.y >= mMacroList.bottom()) continue;
                if (m >= n) { add(Hit::AddMacro, r, std::string(), 0, mMacroList); continue; }
                add(Hit::MacroBar, Rect{r.x + 230.0, r.y + 10.0, 390.0, 36.0}, "macro." + std::to_string(m + 1), m + 1, mMacroList);
                add(Hit::Chip, Rect{r.x + 10.0, r.y + 11.0, 44.0, 34.0}, "macro " + std::to_string(m + 1), 0, mMacroList);
                add(Hit::MacroName, Rect{r.x + 60.0, r.y, 164.0, mMacroRowH}, "macro." + std::to_string(m + 1), m + 1, mMacroList);
            }
        }
        else if (mTab == "fx")
        {
            const auto in = rack();
            if (!mFxSel.empty() && std::find(in.begin(), in.end(), mFxSel) == in.end()) mFxSel = in.empty() ? std::string() : in.front();
            if (mFxSel.empty() && !in.empty()) mFxSel = in.front();
            mRackList = Rect{cMain.x, cMain.y, 340.0, cMain.h};
            const int rows = (int)in.size() + (in.size() < 13 ? 1 : 0), shown = (int)(mRackList.h / mRackRowH);
            mRackS.to = std::clamp(mRackS.to, 0, std::max(0, rows - shown));
            for (int m = 0; m < rows; ++m)
            {
                const Rect r{mRackList.x, mRackList.y + ((double)m - mRackS.at.value()) * mRackRowH, mRackList.w, mRackRowH};
                if (r.bottom() <= mRackList.y || r.y >= mRackList.bottom()) continue;
                if (m >= (int)in.size()) { add(Hit::AddEffect, r, std::string(), 0, mRackList); continue; }
                add(Hit::RackMove, Rect{r.x + 164.0, r.y + 8.0, 40.0, 40.0}, in[(size_t)m], -1, mRackList);
                add(Hit::RackMove, Rect{r.x + 206.0, r.y + 8.0, 40.0, 40.0}, in[(size_t)m], 1, mRackList);
                add(Hit::RackSwitch, Rect{r.x + 252.0, r.y + 15.0, 44.0, 26.0}, in[(size_t)m], 0, mRackList);
                add(Hit::RackRemove, Rect{r.x + 300.0, r.y + 8.0, 40.0, 40.0}, in[(size_t)m], 0, mRackList);
                add(Hit::RackRow, r, in[(size_t)m], m, mRackList);
            }
            if (!mFxSel.empty())
            {
                std::vector<std::string> names;
                for (const auto &n : mOrder)
                {
                    const std::string sfx = suffixOf(n);
                    if (prefixOf(n) == mFxSel && sfx != "on" && sfx != "place" && sfx != "rack") names.push_back(n);
                }
                grid(Rect{cMain.x + 350.0, cMain.bottom() - 120.0, cMain.w - 350.0, 120.0}, std::max(1, (int)names.size()), names);
            }
        }
        // the strip: 06 Control
        add(Hit::Nudge, Rect{226.0, cStrip + 16.0, 44.0, 44.0}, std::string(), -1);
        add(Hit::Nudge, Rect{274.0, cStrip + 16.0, 44.0, 44.0}, std::string(), 1);
        add(Hit::Sheet, Rect{324.0, cStrip + 16.0, 88.0, 44.0});
        if (mHelpOn) return;
        mInto = &mOver;
        if (mBrowserOn)
        {
            for (int k = 0; k < (int)mCats.size() && k < 8; ++k) add(Hit::Folder, Rect{mBrowserR.x, mBrowserR.y + k * mBrowseRow, mFolderW, mBrowseRow}, mCats[(size_t)k], k);
            const auto in = inFolder(mCat);
            const Rect list{mBrowserR.x + mFolderW, mBrowserR.y, mBrowserR.w - mFolderW, mBrowserR.h};
            mPresetS.to = std::clamp(mPresetS.to, 0, std::max(0, (int)in.size() - (int)(list.h / mBrowseRow)));
            for (int k = 0; k < (int)in.size(); ++k)
            {
                const Rect r{list.x, list.y + ((double)k - mPresetS.at.value()) * mBrowseRow, list.w, mBrowseRow};
                if (r.bottom() > list.y && r.y < list.bottom()) add(Hit::PresetRow, r, mPresets[(size_t)in[(size_t)k]].name, in[(size_t)k], list);
            }
        }
        else if (mVoiceOn)
        {
            std::vector<std::string> vp = voiceParams();
            const int cols = 8;
            const double w = (mVoiceSheet.w - 16.0) / cols, hh = 74.0;
            for (size_t k = 0; k < vp.size(); ++k)
            {
                const Rect cell{mVoiceSheet.x + 8.0 + w * (double)(k % cols), mVoiceSheet.y + 34.0 + hh * (double)(k / cols), w, hh};
                const Prm *p = prm(vp[k]);
                if (p && !p->spec.choices.empty())
                {
                    add(Hit::Step, Rect{cell.x, cell.y, cell.w * 0.5, cell.h}, vp[k], -1);
                    add(Hit::Step, Rect{cell.x + cell.w * 0.5, cell.y, cell.w * 0.5, cell.h}, vp[k], 1);
                }
                else add(Hit::Dial, cell, vp[k]);
            }
        }
        else if (mSheetOn)
        {
            // the MOD sheet: every source a chip to tap; under them each route's amount
            std::vector<std::string> sources = {"env 1", "env 2", "env 3", "lfo 1", "lfo 2", "lfo 3"};
            for (int k = 1; k <= macroCount(); ++k) sources.push_back("macro " + std::to_string(k));
            sources.push_back("vel");
            sources.push_back("pitch");
            const auto ts = terms(mSel);
            const int perRow = 8, chipRows = ((int)sources.size() + perRow - 1) / perRow, bars = std::min<int>((int)ts.size(), 3);
            const double hh = 30.0 + chipRows * 42.0 + bars * 40.0 + 6.0;
            mSheetR = Rect{cRail, cStrip - hh, kCompactW - cRail, hh};
            const double cw = (mSheetR.w - 20.0) / perRow;
            for (size_t k = 0; k < sources.size(); ++k)
                add(Hit::Toggle, Rect{mSheetR.x + 10.0 + cw * (double)(k % perRow), mSheetR.y + 28.0 + 42.0 * (double)(k / perRow), cw - 6.0, 36.0}, sources[k]);
            for (int k = 0; k < bars; ++k)
                add(Hit::TermBar, Rect{mSheetR.x + 90.0, mSheetR.y + 30.0 + chipRows * 42.0 + k * 40.0, mSheetR.w - 170.0, 32.0}, "mod" + std::to_string(ts[(size_t)k].slot) + ".amount", ts[(size_t)k].slot);
        }
        mInto = &mHits;
    }

    void PulsarLab::paintCompact(IRenderTarget &t) const
    {
        fill(t, Rect{0.0, 0.0, kCompactW, kCompactH}, cBg());
        fill(t, Rect{cRail, cStrip, kCompactW - cRail, kCompactH - cStrip}, cPanel());
        auto key = [&](const Rect &r, const std::string &label, bool on, bool dim = false) {
            if (on) fill(t, r, cText());
            stroke(t, r, cLine2());
            textC(t, label, r.x + r.w * 0.5, r.y + r.h * 0.5 + 4.0, 11.0, font::mono(), on ? cBg() : dim ? cMuted() : cText());
        };
        auto pick = [&](const Rect &r, const std::string &param) {
            stroke(t, r, cLine2());
            tri(t, r.x + 24.0, r.y + r.h * 0.5, -1, cMuted());
            tri(t, r.right() - 24.0, r.y + r.h * 0.5, 1, cMuted());
            textC(t, shortChoice(choiceName(param)), r.x + r.w * 0.5, r.y + r.h * 0.5 + 4.5, 13.0, font::mono(), cText());
        };
        // the bar
        text(t, "PULSAR", 10.0, 27.5, 14.0, font::sansSemiBold(), cText(), 4.2);
        {
            const PulsarPreset *cur = mPreset >= 0 && mPreset < (int)mPresets.size() ? &mPresets[(size_t)mPreset] : nullptr;
            stroke(t, Rect{mPrev.x, mPrev.y, mNext.right() - mPrev.x, mPrev.h}, mBrowserOn ? cText() : cLine2());
            tri(t, mPrev.x + 22.0, mPrev.y + 17.0, -1, cMuted());
            tri(t, mNext.x + 22.0, mNext.y + 17.0, 1, cMuted());
            const std::string shown = !mPresetError.empty() ? mPresetError : mPresetName;
            textC(t, textfit::ellipsize(t, shown, mName.w - 8.0, 12.0, font::mono()), mName.x + mName.w * 0.5, mName.y + 21.0, 12.0, font::mono(), mPresetError.empty() ? cText() : cLevel());
            key(mSaveR, tr(N_("save")), false, !(cur && !cur->init && !cur->factory));
            key(mSaveAsR, tr(N_("save as")), false);
            key(Rect{588.0, 5.0, 60.0, 34.0}, tr(N_("voice")), mVoiceOn, true);
            key(Rect{652.0, 5.0, 44.0, 34.0}, "?", mHelpOn, true);
            if (onFullLayout) key(Rect{700.0, 5.0, 90.0, 34.0}, tr(N_("full face")), false, true);
        }
        line(t, 0.0, cTop + 0.5, kCompactW, cTop + 0.5, cLine());
        // the rail: the sections, in the signal's order
        for (const auto &h : mHits)
            if (h.kind == Hit::Tab)
            {
                const bool on = h.a == mTab;
                const Sec *sec = nullptr;
                for (const auto &q : cSecs)
                    if (h.a == q.id) sec = &q;
                if (on) fill(t, h.r, cText());
                line(t, h.r.x, h.r.bottom() - 0.5, h.r.right(), h.r.bottom() - 0.5, cLine());
                if (!sec) continue;
                text(t, sec->num, h.r.x + 10.0, h.r.y + h.r.h * 0.5 - 4.0, 9.0, font::mono(), on ? cBg() : cDim());
                text(t, tr(sec->title), h.r.x + 10.0, h.r.y + h.r.h * 0.5 + 11.0, 10.5, font::sansMedium(), on ? cBg() : cMuted(), 1.2);
            }
        line(t, cRail + 0.5, cTop, cRail + 0.5, kCompactH, cLine());
        line(t, cRail, cStrip + 0.5, kCompactW, cStrip + 0.5, cLine());
        // the section
        if (mTab == "osc1" || mTab == "osc2")
        {
            paintOsc(t, mTab, Rect{cMain.x, cMain.y, 230.0, cMain.h - 52.0});
            pick(Rect{cMain.x, cMain.bottom() - 44.0, 230.0, 44.0}, mTab + ".wave");
        }
        else if (mTab == "sub")
        {
            const Rect sc{cMain.x, cMain.y, 230.0, cMain.h - 52.0};
            screen(t, sc);
            std::vector<Point> pts;
            for (int q = 0; q <= 120; ++q) pts.push_back(Point{sc.x + 6.0 + (sc.w - 12.0) * q / 120.0, sc.y + sc.h * 0.5 - waveAt(choiceName("sub.wave"), q / 120.0) * sc.h * 0.36});
            poly(t, pts, cText(), 1.6);
            pick(Rect{cMain.x, cMain.bottom() - 44.0, 230.0, 44.0}, "sub.wave");
            minor(t, tr(N_("SUB")), cMain.x + 240.0, cMain.y + 10.0, cMain.x + 504.0, tr(N_("octave")));
            minor(t, tr(N_("NOISE")), cMain.x + 514.0, cMain.y + 10.0, cMain.right());
            if (const Prm *so = prm("sub.octave"))
                for (int k = 0; k < 2 && k < (int)so->spec.choices.size(); ++k) key(Rect{cMain.x + 240.0 + k * 132.0, cMain.y + 18.0, 132.0, 56.0}, so->spec.choices[(size_t)k], k == choice("sub.octave"), true);
        }
        else if (mTab == "filter")
        {
            paintFilter(t, mPlot);
            const Prm *p = prm("filter.cutoff");
            const double pos = p ? p->shown.value() : 0.5;
            fill(t, mCutoff, cPanel());
            stroke(t, mCutoff, mSel == "filter.cutoff" ? cText() : cLine2());
            int row = 0;
            for (const auto &tm : terms("filter.cutoff"))
            {
                double lo = 0, hi = 1;
                sourceRange(tm.source, lo, hi);
                const double a = std::clamp(pos + tm.amount * lo, 0.0, 1.0), b = std::clamp(pos + tm.amount * hi, 0.0, 1.0);
                fill(t, Rect{mCutoff.x + std::min(a, b) * mCutoff.w, mCutoff.bottom() - 6.0 - row * 6.0, std::max(1.0, std::fabs(b - a) * mCutoff.w), 4.0}, sourceColor(tm.source));
                if (++row >= 3) break;
            }
            fill(t, Rect{mCutoff.x + pos * mCutoff.w - 7.0, mCutoff.y - 1.0, 14.0, mCutoff.h + 2.0}, cText());
            static const std::pair<double, const char *> ticks[] = {{20.0, "20"}, {100.0, "100"}, {1000.0, "1k"}, {10000.0, "10k"}, {20000.0, "20k"}};
            for (const auto &tk : ticks)
            {
                const double x = mCutoff.x + mCutoff.w * std::log(tk.first / 20.0) / std::log(1000.0), w = textW(t, tk.second, 9.5, font::mono());
                text(t, tk.second, tk.first <= 20.0 ? x : tk.first >= 20000.0 ? x - w : x - w * 0.5, mCutoff.bottom() + 13.0, 9.5, font::mono(), cDim());
            }
            if (const Prm *m = prm("filter.mode"))
                for (int k = 0; k < (int)m->spec.choices.size() && k < 5; ++k)
                    key(Rect{cMain.x + k * 544.0 / 5.0, cMain.bottom() - 44.0, 544.0 / 5.0, 44.0}, shortChoice(m->spec.choices[(size_t)k]), k == choice("filter.mode"), true);
            const Rect rd{cMain.x + 554.0, cMain.y, 150.0, 56.0};
            stroke(t, rd, cLine());
            text(t, shortName("filter.cutoff"), rd.x + 10.0, rd.y + 18.0, 10.0, font::mono(), cMuted());
            if (p) text(t, p->bound ? bindingText(p->spec.formula) : formatValue(p->spec, fromUnit(p->spec, pos)), rd.x + 10.0, rd.y + 43.0, 19.0, font::mono(), p->bound ? palette::primary() : cText());
        }
        else if (mTab == "amp") paintEnv(t, "amp", Rect{cMain.x, cMain.y, cMain.w, cMain.h - 160.0}, cText());
        else if (mTab == "mod")
        {
            paintEnv(t, "env" + std::to_string(mEnvTab + 1), Rect{cMain.x, cMain.y + 44.0, 345.0, 170.0}, cEnv());
            paintLfo(t, mLfoScreen);
            for (const auto &h : mHits)
                if (h.kind == Hit::EnvTab || h.kind == Hit::LfoTab)
                {
                    const bool on = h.i == (h.kind == Hit::EnvTab ? mEnvTab : mLfoTab);
                    stroke(t, Rect{h.r.x, h.r.y, h.r.w + 1.0, h.r.h}, cLine2());
                    if (on) line(t, h.r.x, h.r.bottom() - 0.5, h.r.right(), h.r.bottom() - 0.5, cText(), 2.0);
                    fill(t, Rect{h.r.x + 30.0, h.r.y + 15.5, 9.0, 9.0}, sourceColor(h.a));
                    std::string up = h.a;
                    for (auto &ch : up) ch = (char)std::toupper((unsigned char)ch);
                    text(t, up, h.r.x + 46.0, h.r.y + 24.5, 11.0, font::sansMedium(), on ? cText() : cMuted(), 0.8);
                }
            const std::string l = "lfo" + std::to_string(mLfoTab + 1);
            const Prm *sp = prm(l + ".sync");
            const int k = choice(l + ".sync"), n = sp ? (int)sp->spec.choices.size() : 1;
            stroke(t, Rect{cMain.x + 355.0, cMain.bottom() - 118.0, 349.0, 118.0}, cLine());
            text(t, tr(N_("sync")), mSync.x, mSync.y - 8.0, 10.0, font::mono(), cMuted());
            textR(t, k > 0 ? shortChoice(choiceName(l + ".sync")) : tr(N_("free")), mSync.right(), mSync.y - 8.0, 10.0, font::mono(), cText());
            fill(t, mSync, cWell());
            stroke(t, mSync, cLine2());
            fill(t, Rect{mSync.x + 1.0, mSync.y + 1.0, std::max(3.0, (mSync.w - 2.0) * k / std::max(1, n - 1)), mSync.h - 2.0}, cLfo());
            if (k > 0)
            {
                textC(t, shortChoice(choiceName(l + ".sync")), cMain.right() - 52.0, cMain.bottom() - 62.0, 20.0, font::mono(), cLfo());
                textC(t, tr(N_("beat")), cMain.right() - 52.0, cMain.bottom() - 38.0, 12.0, font::sans(), cMuted());
            }
        }
        else if (mTab == "macro")
        {
            t.save();
            t.clipRect(mMacroList.x, mMacroList.y, mMacroList.w, mMacroList.h);
            for (const auto &h : mHits)
            {
                if (h.kind == Hit::MacroBar)
                {
                    const Prm *p = prm(h.a);
                    const double y = h.r.y - 10.0;
                    line(t, mMacroList.x, y + mMacroRowH - 0.5, mMacroList.right(), y + mMacroRowH - 0.5, cLine());
                    const Rect chip{mMacroList.x + 10.0, y + 11.0, 44.0, 34.0};
                    stroke(t, chip, cLine2());
                    fill(t, Rect{chip.x + 8.0, chip.y + 12.5, 9.0, 9.0}, cMacro());
                    text(t, std::to_string(h.i), chip.x + 24.0, chip.y + 22.0, 12.0, font::mono(), cText());
                    text(t, textfit::ellipsize(t, macroName(h.i), 160.0, 13.0, font::sans()), mMacroList.x + 64.0, y + 33.0, 13.0, font::sans(), cText());
                    fill(t, h.r, cWell());
                    stroke(t, h.r, cLine2());
                    if (p)
                    {
                        fill(t, Rect{h.r.x + 1.0, h.r.y + 1.0, (h.r.w - 2.0) * p->shown.value(), h.r.h - 2.0}, cMacro());
                        textR(t, formatValue(p->spec, fromUnit(p->spec, p->shown.value())), mMacroList.right() - 12.0, y + 33.0, 12.0, font::mono(), cText());
                    }
                }
                else if (h.kind == Hit::AddMacro) textC(t, tr(N_("+ Add macro")) + "  \xC2\xB7  " + fillIn(tr(N_("{1} of 20")), std::to_string(macroCount())), h.r.x + h.r.w * 0.5, h.r.y + 33.0, 13.0, font::sans(), cMuted());
            }
            t.restore();
            stroke(t, mMacroList, cLine());
        }
        else if (mTab == "fx")
        {
            const auto in = rack();
            t.save();
            t.clipRect(mRackList.x, mRackList.y, mRackList.w, mRackList.h);
            for (const auto &h : mHits)
            {
                if (h.kind == Hit::RackRow)
                {
                    const Rect &r = h.r;
                    const bool on = choice(h.a + ".on") > 0;
                    if (h.a == mFxSel) { fill(t, r, cWell()); fill(t, Rect{r.x, r.y, 3.0, r.h}, cText()); }
                    line(t, r.x, r.bottom() - 0.5, r.right(), r.bottom() - 0.5, cLine());
                    text(t, std::to_string(h.i + 1), r.x + 12.0, r.y + 33.0, 11.0, font::mono(), cMuted());
                    text(t, textfit::ellipsize(t, slotTitle(h.a), 120.0, 13.0, font::sans()), r.x + 34.0, r.y + 33.0, 13.0, font::sans(), on ? cText() : cMuted());
                    for (int dir = -1; dir <= 1; dir += 2)
                    {
                        const Rect b{r.x + (dir < 0 ? 164.0 : 206.0), r.y + 8.0, 40.0, 40.0};
                        stroke(t, b, cLine2());
                        // (an arrow up, an arrow down: drawn)
                        t.setFill(cMuted());
                        t.beginPath();
                        t.moveTo(b.x + 20.0, b.y + 20.0 + 5.0 * dir); t.lineTo(b.x + 14.0, b.y + 20.0 - 4.0 * dir); t.lineTo(b.x + 26.0, b.y + 20.0 - 4.0 * dir);
                        t.closePath();
                        t.fillPath();
                    }
                    const Rect sw{r.x + 252.0, r.y + 15.0, 44.0, 26.0};
                    stroke(t, sw, cLine2());
                    fill(t, Rect{on ? sw.right() - 19.0 : sw.x + 3.0, sw.y + 3.0, 16.0, sw.h - 6.0}, on ? cText() : cDim());
                    textC(t, "\xC3\x97", r.x + 320.0, r.y + 34.0, 16.0, font::sans(), cMuted());
                }
                else if (h.kind == Hit::AddEffect) textC(t, tr(N_("+ Add effect")), h.r.x + h.r.w * 0.5, h.r.y + 33.0, 13.0, font::sans(), cMuted());
            }
            t.restore();
            stroke(t, mRackList, cLine());
            if (!mFxSel.empty())
            {
                const auto at = std::find(in.begin(), in.end(), mFxSel);
                std::string title = slotTitle(mFxSel);
                for (auto &ch : title) ch = (char)std::toupper((unsigned char)ch);
                minor(t, "05." + std::to_string((int)(at - in.begin()) + 1) + "  " + title, cMain.x + 350.0, cMain.y + 10.0, cMain.right(), choice(mFxSel + ".on") > 0 ? std::string() : tr(N_("bypassed")));
                paintFx(t, mFxSel, Rect{cMain.x + 350.0, cMain.y + 18.0, cMain.w - 350.0, cMain.h - 148.0}, false);
            }
            else text(t, tr(N_("Add one from the list.")), cMain.x + 350.0, cMain.y + 20.0, 12.0, font::sans(), cMuted());
        }
        // a choice in a cell (an effect's mode): its name in a box, a step either side
        {
            std::string last;
            for (const auto &h : mHits)
                if (h.kind == Hit::Step && h.i == -1 && h.a != last && h.r.h > 70.0)
                {
                    last = h.a;
                    const Rect cell{h.r.x, h.r.y, h.r.w * 2.0, h.r.h};
                    stroke(t, Rect{cell.x, cell.y, cell.w + 1.0, cell.h + 1.0}, cLine());
                    const Rect box{cell.x + 8.0, cell.y + cell.h * 0.5 - 30.0, cell.w - 16.0, 36.0};
                    stroke(t, box, cLine2());
                    textC(t, textfit::ellipsize(t, shortChoice(choiceName(h.a)), box.w - 8.0, 11.0, font::mono()), cell.x + cell.w * 0.5, box.y + 22.0, 11.0, font::mono(), cText());
                    textC(t, shortName(h.a), cell.x + cell.w * 0.5, box.bottom() + 20.0, 12.0, font::sans(), cMuted());
                }
        }
        for (const auto &h : mHits)
            if (h.kind == Hit::Dial) paintDial(t, h);
        // the strip: 06 Control — what was touched last, a fine step either way, what moves it
        if (const Prm *p = prm(mSel))
        {
            text(t, mSel, cRail + 10.0, cStrip + 26.0, 10.0, font::mono(), cMuted());
            text(t, p->bound ? bindingText(p->spec.formula) : p->spec.choices.empty() ? formatValue(p->spec, fromUnit(p->spec, p->shown.value())) : choiceName(mSel), cRail + 10.0, cStrip + 52.0, 18.0, font::mono(), cText());
            key(Rect{226.0, cStrip + 16.0, 44.0, 44.0}, "\xE2\x88\x92", false);
            key(Rect{274.0, cStrip + 16.0, 44.0, 44.0}, "+", false);
            const auto ts = terms(mSel);
            key(Rect{324.0, cStrip + 16.0, 88.0, 44.0}, "MOD \xC2\xB7 " + std::to_string(ts.size()), mSheetOn);
            double x = 422.0;
            t.save();
            t.clipRect(420.0, cStrip + 1.0, kCompactW - 420.0, kCompactH - cStrip - 1.0);
            for (const auto &tm : ts)
            {
                char b[16];
                std::snprintf(b, sizeof b, " %+.2f", tm.amount);
                const std::string label = token(tm.source) + b;
                const Rect chip{x, cStrip + 21.0, textW(t, label, 11.0, font::mono()) + 30.0, 34.0};
                stroke(t, chip, sourceColor(tm.source));
                fill(t, Rect{chip.x + 9.0, chip.y + 12.5, 9.0, 9.0}, sourceColor(tm.source));
                text(t, label, chip.x + 24.0, chip.y + 22.0, 11.0, font::mono(), cText());
                x = chip.right() + 6.0;
            }
            if (ts.empty()) text(t, routable(mSel) ? tr(N_("nothing moves it yet: tap MOD")) : tr(N_("This control is not one a source can move.")), x, cStrip + 43.0, 11.0, font::sans(), cMuted());
            t.restore();
        }
        // the MOD sheet
        if (mSheet.value() > 0.001)
        {
            t.pushLayer(mSheet.value());
            fill(t, mSheetR, cPanel());
            line(t, mSheetR.x, mSheetR.y + 0.5, mSheetR.right(), mSheetR.y + 0.5, cText());
            text(t, fillIn(tr(N_("WHAT MOVES {1}: TAP A SOURCE ON OR OFF")), mSel), mSheetR.x + 10.0, mSheetR.y + 18.0, 10.0, font::sansMedium(), cMuted(), 1.2);
            const auto ts = terms(mSel);
            for (const auto &h : mOver)
            {
                if (h.kind == Hit::Toggle)
                {
                    bool on = false;
                    for (const auto &tm : ts) on |= tm.source == h.a;
                    fill(t, h.r, cBg());
                    stroke(t, h.r, on ? sourceColor(h.a) : cLine2(), on ? 2.0 : 1.0);
                    fill(t, Rect{h.r.x + 8.0, h.r.y + 13.5, 9.0, 9.0}, sourceColor(h.a));
                    text(t, textfit::ellipsize(t, h.a.rfind("macro ", 0) == 0 ? "m" + h.a.substr(6) : token(h.a), h.r.w - 26.0, 11.0, font::mono()), h.r.x + 22.0, h.r.y + 23.0, 11.0, font::mono(), cText());
                }
                else if (h.kind == Hit::TermBar)
                    for (const auto &tm : ts)
                        if (tm.slot == h.i)
                        {
                            text(t, token(tm.source), mSheetR.x + 10.0, h.r.y + 21.0, 11.0, font::mono(), sourceColor(tm.source));
                            fill(t, h.r, cWell());
                            stroke(t, h.r, cLine2());
                            const double mid = h.r.x + h.r.w * 0.5, w = h.r.w * 0.5 * std::fabs(tm.amount);
                            fill(t, Rect{tm.amount >= 0 ? mid : mid - w, h.r.y + 1.0, std::max(1.0, w), h.r.h - 2.0}, sourceColor(tm.source));
                            char b[16];
                            std::snprintf(b, sizeof b, "%+.2f", tm.amount);
                            textR(t, b, mSheetR.right() - 12.0, h.r.y + 21.0, 11.0, font::mono(), cText());
                        }
            }
            t.popLayer();
        }
        paintVoice(t);
        paintBrowser(t);
        paintHelp(t);
    }

    // ── a host with no scene of its own: the face drawn and driven directly ───────────────

    void PulsarLab::renderInto(IRenderTarget &t, double w, double h, double nowMs)
    {
        advance(nowMs);
        const double sc = std::min(w / designW(), h / designH()), ox = (w - designW() * sc) * 0.5, oy = (h - designH() * sc) * 0.5;
        t.save();
        t.setTransform(Transform{sc, 0.0, 0.0, sc, ox, oy});
        onPaint(t);
        t.restore();
    }
    void PulsarLab::pointerIn(int kind, double x, double y, int button, double w, double h, double timeMs)
    {
        mNow = timeMs;
        const double sc = std::min(w / designW(), h / designH()), ox = (w - designW() * sc) * 0.5, oy = (h - designH() * sc) * 0.5;
        const Point p{(x - ox) / sc, (y - oy) / sc};
        Gesture g;
        g.pos = p;
        g.button = button == 0 ? PointerButton::Left : PointerButton::Right;
        if (kind == 0)
        {
            mDown = true; mMoved = false; mDownAt = p;
            g.type = Gesture::Type::Down; g.start = p;
            handleGesture(g, p);
        }
        else if (kind == 1)
        {
            if (!mDown) return;
            if (std::hypot(p.x - mDownAt.x, p.y - mDownAt.y) > 4.0) mMoved = true;
            g.type = Gesture::Type::Drag; g.start = mDownAt;
            handleGesture(g, p);
        }
        else if (mDown)
        {
            mDown = false;
            g.type = Gesture::Type::Up; g.start = mDownAt;
            handleGesture(g, p);
            if (!mMoved)
            {
                // twice on the same spot, quickly: a double-click (two taps on two controls are two clicks)
                static thread_local Point lastAt{};
                const bool twice = timeMs - mLastClickMs < 350.0 && std::hypot(p.x - lastAt.x, p.y - lastAt.y) < 8.0;
                lastAt = p;
                mLastClickMs = twice ? -1e9 : timeMs;
                g.type = button != 0 ? Gesture::Type::RightClick : twice ? Gesture::Type::DoubleClick : Gesture::Type::Click;
                handleGesture(g, p);
            }
        }
    }
    void PulsarLab::wheelIn(double x, double y, double notches, double w, double h)
    {
        const double sc = std::min(w / designW(), h / designH()), ox = (w - designW() * sc) * 0.5, oy = (h - designH() * sc) * 0.5;
        Gesture g;
        g.type = Gesture::Type::Scroll;
        g.pos = Point{(x - ox) / sc, (y - oy) / sc};
        g.delta = Point{0.0, -notches * 40.0};
        handleGesture(g, g.pos);
    }
}
}
