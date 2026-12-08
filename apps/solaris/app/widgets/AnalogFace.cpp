#include "generator/Wavetable.h"
#include <complex>
#include "AnalogFace.h"
#include "DevicePanel.h"
#include "ParamFormat.h"
#include "ParamMenu.h"
#include "../../../interstellar/app/widgets/TextFit.h"
#include "../../../../core/DigitalSignalProcessing/src/functional/MonotoneCurve.h" // the LFO's own curve: the function the engine plays
#include <algorithm>
#include <cctype>
#include <cmath>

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
        constexpr double kArc0 = 0.75 * kPi;   // a dial's minimum: 135° (lower left), screen angles clockwise from +x
        constexpr double kArcSpan = 1.5 * kPi; // … its travel: 270°
        Color fade(Color c, double a) { c.a *= a; return c; }

        std::string suffixOf(const std::string &name)
        {
            const auto dot = name.find('.');
            return dot == std::string::npos ? name : name.substr(dot + 1);
        }
        std::string prefixOf(const std::string &name)
        {
            const auto dot = name.find('.');
            return dot == std::string::npos ? std::string() : name.substr(0, dot);
        }
        std::string upper(std::string s)
        {
            for (auto &c : s) c = (char)std::toupper((unsigned char)c);
            return s;
        }
        std::string lower(std::string s)
        {
            for (auto &c : s) c = (char)std::tolower((unsigned char)c);
            return s;
        }
        /** An arc as a polyline (the render target has none): `from` → `to` radians, screen-clockwise. */
        void arc(IRenderTarget &t, double cx, double cy, double r, double from, double to, const Color &c, double w)
        {
            if (std::fabs(to - from) < 1e-4) return;
            const int n = std::max(2, (int)std::ceil(std::fabs(to - from) / (kPi / 48.0)));
            t.setStroke(c, w);
            t.beginPath();
            for (int k = 0; k <= n; ++k)
            {
                const double a = from + (to - from) * k / n;
                if (k == 0) t.moveTo(cx + r * std::cos(a), cy + r * std::sin(a));
                else t.lineTo(cx + r * std::cos(a), cy + r * std::sin(a));
            }
            t.strokePath();
        }
        /** One cycle of a wave by its choice's name, at phase p ∈ [0,1): −1 … 1. Unknown: a sine. */
        double waveAt(const std::string &name, double p, double width = 0.5)
        {
            p -= std::floor(p);
            if (name == "saw") return 2.0 * p - 1.0;
            if (name == "square") return p < 0.5 ? 1.0 : -1.0;
            if (name == "pulse") return p < width ? 1.0 : -1.0;   // the analog synth's (R-INST-13): a square with a width
            if (name == "triangle") return 1.0 - 4.0 * std::fabs(p - 0.5);
            return std::sin(2.0 * kPi * p);
        }
        /** A choice's key face: its shape when the face knows the name (a wave, a filter), else nothing. */
        bool drawGlyph(IRenderTarget &t, const std::string &choice, const Rect &r, const Color &c)
        {
            const std::string n = lower(choice);
            const double x0 = r.x, x1 = r.right(), y0 = r.y, y1 = r.bottom(), cy = (y0 + y1) * 0.5, h = (y1 - y0) * 0.5;
            t.setStroke(c, 1.3);
            t.beginPath();
            if (n == "sine" || n == "saw" || n == "square" || n == "triangle" || n == "pulse")
            {
                const int steps = 24;
                for (int k = 0; k <= steps; ++k)
                {
                    const double p = (double)k / steps;
                    double v = waveAt(n, p);
                    if (n == "saw" && k == steps) v = 1.0;
                    const double x = x0 + p * (x1 - x0), y = cy - v * h;
                    if (k == 0) t.moveTo(x, y);
                    else if ((n == "square" || n == "pulse") && (k == steps / 2)) { t.lineTo(x, cy - h); t.lineTo(x, cy + h); }
                    else t.lineTo(x, y);
                }
                if (n == "saw") t.lineTo(x1, cy + h);
                t.strokePath();
                return true;
            }
            if (n == "off") // a filter switched out: a flat line
            {
                t.moveTo(x0, cy); t.lineTo(x1, cy);
                t.strokePath();
                return true;
            }
            if (n.rfind("lowpass", 0) == 0 || n.rfind("highpass", 0) == 0 || n.rfind("bandpass", 0) == 0 || n == "notch")
            {
                const int steps = 24;
                for (int k = 0; k <= steps; ++k)
                {
                    const double p = (double)k / steps, w = std::pow(2.0, (p - 0.5) * 6.0); // three octaves either side
                    const double db = std::clamp(AnalogFace::responseDb(n, w, 0.35), -24.0, 12.0);
                    const double x = x0 + p * (x1 - x0), y = y0 + (12.0 - db) / 36.0 * (y1 - y0);
                    if (k == 0) t.moveTo(x, y);
                    else t.lineTo(x, y);
                }
                t.strokePath();
                return true;
            }
            return false;
        }
    }

    namespace
    {
        /** A choice's word on a Neon key (R-UI-23): short capitals, as a panel prints them. */
        std::string keyWord(const std::string &choice)
        {
            static const std::pair<const char *, const char *> known[] = {
                {"triangle", N_("TRI")}, {"square", N_("SQR")}, {"lowpass 24", N_("LP24")}, {"lowpass 12", N_("LP12")}, {"bandpass 12", N_("BP")}, {"highpass 12", N_("HP")},
                {"lowpass", N_("LP")}, {"bandpass", N_("BP")}, {"highpass", N_("HP")}, {"legato", N_("LEG")}, {"random", N_("RND")}};
            const std::string n = lower(choice);
            for (const auto &k : known)
                if (n == k.first) return tr(k.second); // the face's own abbreviation: the table's
            return upper(choice);
        }
        /** … and a knob's label where its cell is narrow: the registry's word, shortened the way a panel shortens it. */
        std::string shortLabel(const std::string &label, double room)
        {
            if (room >= 62.0) return label;
            static const std::pair<const char *, const char *> known[] = {
                {"Pulse Width", N_("Width")}, {"Semitone", N_("Semi")}, {"Resonance", N_("Res")}, {"Envelope", N_("Env")}, {"Env to Position", N_("Env Pos")}, {"Key Track", N_("Key")},
                {"Velocity", N_("Vel")}, {"Bend Range", N_("Bend")}, {"Position", N_("Pos")}};
            for (const auto &k : known)
                if (label == k.first) return tr(k.second); // the face's own word now, not the registry's: the table's
            return label;
        }
    }

    double AnalogFace::responseDb(const std::string &mode, double w, double res)
    {
        // the analog synth's ladder (DSP AnalogSynth (A10)–(A14)): four poles and a feedback k = 4.4·res —
        // H = N(s)/((1 + s)⁴ + k), N by the mode; "off" is flat
        if (mode == "off") return 0.0;
        if (mode == "lowpass 24" || mode == "lowpass 12" || mode == "bandpass 12" || mode == "highpass 12")
        {
            const std::complex<double> s1(1.0, w), s2 = s1 * s1, jw(0.0, w);
            const double kf = 4.4 * std::clamp(res, 0.0, 1.0);
            std::complex<double> n = (1.0 + 0.5 * kf);                       // (A13): half the passband given back
            if (mode == "lowpass 12") n *= s2;
            else if (mode == "bandpass 12") n *= 2.0 * jw * s2;
            else if (mode == "highpass 12") n *= jw * jw * s2;
            return 20.0 * std::log10(std::max(std::abs(n / (s2 * s2 + kf)), 1e-6));
        }
        // StateVariableFilter (S4)/(S5): the analog prototype, s = j·w, D = s² + k·s + 1, k = 1/Q
        const double q = 0.7071 * std::pow(2.0, 5.5 * std::clamp(res, 0.0, 1.0)), k = 1.0 / q;
        const double re = 1.0 - w * w, im = k * w, d = std::sqrt(re * re + im * im);
        double mag = 1.0 / d;                                  // lowpass
        if (mode == "highpass") mag = w * w / d;
        else if (mode == "bandpass") mag = w / d;              // the band output: its peak gain is Q
        else if (mode == "notch") mag = std::fabs(re) / d;
        return 20.0 * std::log10(std::max(mag, 1e-6));
    }

    AnalogFace::AnalogFace(DevicePanel &owner) : mOwner(owner) { clipToBounds = true; }

    void AnalogFace::build(const solaris::DeviceModel &d)
    {
        // modules in the registry's order of first appearance, the ungrouped last
        std::vector<std::string> order;
        for (const auto &p : d.params)
            if (std::find(order.begin(), order.end(), prefixOf(p.name)) == order.end()) order.push_back(prefixOf(p.name));
        const auto none = std::find(order.begin(), order.end(), std::string());
        if (none != order.end()) { order.erase(none); order.push_back(std::string()); }
        // R-UI-20: with pages, the modules in the registry's GROUP order (the pages', a rack in its signal's order)
        bool paged = false;
        for (const auto &g : d.groups) paged |= !g.page.empty();
        if (paged)
        {
            std::vector<std::string> byGroup;
            for (const auto &g : d.groups)
                if (std::find(order.begin(), order.end(), g.prefix) != order.end() && std::find(byGroup.begin(), byGroup.end(), g.prefix) == byGroup.end())
                    byGroup.push_back(g.prefix);
            for (const auto &o : order)
                if (std::find(byGroup.begin(), byGroup.end(), o) == byGroup.end()) byGroup.push_back(o);
            order = byGroup;
        }
        for (const auto &prefix : order)
        {
            Section s;
            s.prefix = prefix;
            s.title = prefix.empty() ? say("Main") : upper(prefix); // words, or the registry's prefix (data)
            for (const auto &g : d.groups)
                if (g.prefix == prefix)
                {
                    if (!g.label.empty()) s.title = g.label; // the registry's title (REQ-device-10)
                    if (paged)
                    {
                        auto it = std::find(mPages.begin(), mPages.end(), g.page);
                        if (it == mPages.end()) { mPages.push_back(g.page); it = mPages.end() - 1; }
                        s.page = (int)(it - mPages.begin());
                    }
                }
            for (const auto &p : d.params)
                if (prefixOf(p.name) == prefix)
                {
                    Control c;
                    c.spec = p;
                    c.section = (int)mSections.size();
                    c.knob = p.choices.empty();
                    c.selector = hardware() && (int)p.choices.size() > kSelectorOver;
                    c.power = hardware() && !prefix.empty() && p.name == prefix + ".on" && p.choices.size() == 2 && lower(p.choices[0]) == "off" && lower(p.choices[1]) == "on";
                    if (c.power) --s.switches; // it sits in the title: no row of its own (the count below adds it back)
                    {
                        // R-UI-23: `points`, `p1x`, `p1y` … are an LFO's curve, edited on its screen
                        const std::string tail = suffixOf(p.name);
                        c.curve = hardware() && (tail == "points" || (tail.size() == 3 && tail[0] == 'p' && std::isdigit((unsigned char)tail[1]) && (tail[2] == 'x' || tail[2] == 'y')));
                        if (c.curve) --s.knobs;
                    }
                    s.controls.push_back((int)mControls.size());
                    (c.knob ? s.knobs : s.switches)++;
                    mControls.push_back(std::move(c));
                }
            mSections.push_back(std::move(s));
        }
        // a module's screen, by what its parameters say it is
        for (int si = 0; si < sectionCount(); ++si)
        {
            Section &s = mSections[(size_t)si];
            const int wave = find(s.prefix, "wave", si);
            if (wave >= 0 && !mControls[(size_t)wave].knob) s.screen = Screen::Wave;
            else if (find(s.prefix, "cutoff", si) >= 0 && find(s.prefix, "res", si) >= 0 && (!hardware() || find(s.prefix, "mode", si) >= 0)) s.screen = Screen::Filter; // (Hardware: only a module that IS a filter — the wavetable layer has a cutoff too)
            else if (find(s.prefix, "attack", si) >= 0 && find(s.prefix, "decay", si) >= 0 && find(s.prefix, "sustain", si) >= 0 &&
                     find(s.prefix, "release", si) >= 0)
                s.screen = Screen::Envelope;
            else if (hardware() && find(s.prefix, "shape", si) >= 0 && find(s.prefix, "rate", si) >= 0 && find(s.prefix, "on", si) < 0) s.screen = Screen::Lfo; // (an LFO, not an effect that has a shape)
            // R-UI-22: a designed module — its stack, its knob columns
            for (const auto &fp : fixed)
                for (size_t m = 0; m < fp.modules.size(); ++m)
                    for (size_t k = 0; k < fp.modules[m].prefixes.size(); ++k)
                        if (fp.modules[m].prefixes[k] == s.prefix)
                        {
                            s.fixedCols = fp.modules[m].cols;
                            if (fp.modules[m].prefixes.size() > 1)
                            {
                                // one stack per designed module of several groups; its number is the first group's section
                                int id = -1;
                                for (int o = 0; o < si && id < 0; ++o)
                                    if (mSections[(size_t)o].stack >= 0 && mSections[(size_t)o].prefix == fp.modules[m].prefixes[0]) id = mSections[(size_t)o].stack;
                                if (id < 0) { id = (int)mStackTab.size(); mStackTab.push_back(0); mStackBox.push_back(Rect{}); }
                                s.stack = id;
                                s.stackIndex = (int)k;
                            }
                        }
            s.cols = s.fixedCols > 0 ? std::min(s.fixedCols, std::max(1, s.knobs))
                   : s.knobs <= maxCols() ? std::max(1, s.knobs) : std::min(maxCols(), (s.knobs + 1) / 2);
            s.rows = s.knobs == 0 ? 0 : (s.knobs + s.cols - 1) / s.cols;
            double inner = s.knobs > 0 ? s.cols * cellW() : 0.0;
            for (int i : s.controls)
                if (mControls[(size_t)i].power) continue;
                else if (mControls[(size_t)i].selector) inner = std::max(inner, kSelectorW);
                else if (!mControls[(size_t)i].knob)
                {
                    const double n = (double)std::max<size_t>(1, mControls[(size_t)i].spec.choices.size());
                    inner = std::max(inner, n * kKeyMinW + (n - 1.0) * kKeyGap);
                }
            if (s.screen != Screen::None) inner = std::max(inner, 2.0 * cellW());
            for (int i : s.controls)
                if (mControls[(size_t)i].power) inner = std::max(inner, 1.3 * cellW()); // room for its title beside its lamp key
            s.naturalW = inner + 2.0 * kPad;
            s.naturalH = kTitleH + (s.screen != Screen::None ? kScreenH + kGap : 0.0) + s.switches * switchH() + s.rows * cellH() + kPad;
        }
        // R-UI-22: which groups are the matrix's sources (by their titles), and what it may move
        const int src = controlIndex("mod1.source"), dst = controlIndex("mod1.dest");
        if (src >= 0 && dst >= 0)
        {
            mDestNames = mControls[(size_t)dst].spec.choices;
            const auto &names = mControls[(size_t)src].spec.choices;
            for (auto &s : mSections)
                for (size_t k = 1; k < names.size(); ++k)
                    if (lower(s.title) == lower(names[k])) s.source = (int)k;
        }
        bind(d, {});
    }

    bool AnalogFace::visible(const Section &s) const
    {
        if (pageCount() > 0 && s.page != mPage) return false;
        return s.stack < 0 || mStackTab[(size_t)s.stack] == s.stackIndex;
    }

    void AnalogFace::setStackTab(int stack, int k)
    {
        if (stack < 0 || stack >= (int)mStackTab.size() || k < 0 || k == mStackTab[(size_t)stack]) return;
        mStackTab[(size_t)stack] = k;
        if (mWidth > 0.0) layoutFor(mWidth);
    }

    Rect AnalogFace::stackTabRect(int section) const
    {
        const Section &s = mSections[(size_t)section];
        if (s.stack < 0 || (pageCount() > 0 && s.page != mPage)) return Rect{};
        const Rect b = mStackBox[(size_t)s.stack];
        return Rect{b.x + kPad + (neon() ? 16.25 : 0.0) + s.stackIndex * 45.5, b.y - scroll + 3.25, 42.25, kTitleH - 3.25};
    }

    Rect AnalogFace::screenRect(int section) const
    {
        const Section &s = mSections[(size_t)section];
        if (s.hidden || s.screen == Screen::None) return Rect{};
        return Rect{s.box.x + kPad, s.box.y - scroll + kTitleH, s.screenW > 0.0 ? s.screenW : s.box.w - 2.0 * kPad, s.screenH};
    }

    Rect AnalogFace::curveInner(int section) const
    {
        const Rect r = screenRect(section);
        return Rect{r.x + 4.0, r.y + 5.0, r.w - 8.0, r.h - 10.0};
    }

    bool AnalogFace::customCurve(int section) const
    {
        const Section &s = mSections[(size_t)section];
        if (s.screen != Screen::Lfo) return false;
        const int sh = find(s.prefix, "shape", section);
        return sh >= 0 && mControls[(size_t)sh].choice < (int)mControls[(size_t)sh].spec.choices.size() &&
               mControls[(size_t)sh].spec.choices[(size_t)mControls[(size_t)sh].choice] == "custom";
    }

    int AnalogFace::curvePoints(int section) const
    {
        const int c = find(mSections[(size_t)section].prefix, "points", section);
        return c >= 0 ? std::clamp((int)std::lround(mControls[(size_t)c].spec.value), 2, 8) : 0;
    }

    Point AnalogFace::curvePoint(int section, int k) const
    {
        const std::string &pre = mSections[(size_t)section].prefix, q = "p" + std::to_string(k + 1);
        const int cx = find(pre, (q + "x").c_str(), section), cy = find(pre, (q + "y").c_str(), section);
        return cx >= 0 && cy >= 0 ? Point{mControls[(size_t)cx].spec.value, mControls[(size_t)cy].spec.value} : Point{};
    }

    Rect AnalogFace::curveHandleRect(int section, int k) const
    {
        if (!customCurve(section) || k < 0 || k >= curvePoints(section)) return Rect{};
        const Rect in = curveInner(section);
        const Point p = curvePoint(section, k);
        return Rect{in.x + p.x * in.w - 7.0, in.y + in.h * 0.5 - p.y * (in.h * 0.5 - 2.0) - 7.0, 14.0, 14.0};
    }

    void AnalogFace::sendCurve(int section, const std::vector<Point> &pts) const
    {
        // the whole curve in ONE line: the count, then each point
        if (!mOwner.onCommand) return;
        const std::string pre = mOwner.device() + "." + mSections[(size_t)section].prefix + ".";
        std::string line = "set " + pre + "points=" + std::to_string(pts.size());
        for (size_t k = 0; k < pts.size(); ++k)
            line += " " + pre + "p" + std::to_string(k + 1) + "x=" + storeText(pts[k].x, false) + " " + pre + "p" + std::to_string(k + 1) + "y=" + storeText(pts[k].y, false);
        mOwner.onCommand(line);
    }

    Rect AnalogFace::presetRect(int dir) const
    {
        if (!neon() || !presetName) return Rect{};
        const Rect bar{mOriginX + sideInset() + 286.0, kPad + 5.0 - scroll, 214.5, 26.0};
        return dir < 0 ? Rect{bar.x, bar.y, 26.0, bar.h} : dir > 0 ? Rect{bar.right() - 26.0, bar.y, 26.0, bar.h} : bar;
    }

    Rect AnalogFace::presetSaveRect(int which) const
    {
        if (!onPresetSave || presetRect(0).w <= 0.0) return Rect{};
        const Rect bar = presetRect(0);
        return which == 0 ? Rect{bar.right() + 6.5, bar.y, 45.5, bar.h} : Rect{bar.right() + 6.5 + 45.5 + 4.0, bar.y, 61.75, bar.h};
    }

    Rect AnalogFace::modDotRect(int i) const
    {
        if (i < 0 || i >= controlCount() || !mControls[(size_t)i].knob || mControls[(size_t)i].modSlot == 0) return Rect{};
        const Rect d = dialRect(i);
        if (d.w <= 0.0) return Rect{};
        return Rect{d.right() - 6.5, d.y - 3.25, 13.0, 13.0};
    }

    int AnalogFace::modSlotOf(const std::string &param) const
    {
        const int i = controlIndex(param);
        return i >= 0 ? mControls[(size_t)i].modSlot : 0;
    }

    double AnalogFace::modAmountOf(const std::string &param) const
    {
        const int i = controlIndex(param);
        return i >= 0 ? mControls[(size_t)i].modAmount : 0.0;
    }

    void AnalogFace::refreshMods()
    {
        if (mDestNames.empty()) return;
        for (auto &c : mControls) { c.modSlot = 0; c.modAmount = 0.0; }
        for (int k = 1; k <= 64; ++k)
        {
            const std::string m = "mod" + std::to_string(k);
            const int s = controlIndex(m + ".source"), d = controlIndex(m + ".dest"), a = controlIndex(m + ".amount");
            if (s < 0 || d < 0 || a < 0) break;
            const Control &dc = mControls[(size_t)d];
            if (mControls[(size_t)s].choice <= 0 || dc.choice <= 0 || dc.choice >= (int)mDestNames.size()) continue;
            const int target = controlIndex(mDestNames[(size_t)dc.choice]);
            if (target < 0) continue;
            Control &tc = mControls[(size_t)target];
            if (tc.modSlot == 0) tc.modSlot = k;
            tc.modAmount += mControls[(size_t)a].spec.value;
        }
    }

    void AnalogFace::assign(int section, int control)
    {
        // a badge dropped on a knob: the slot that already joins the two, or the first free one — ONE line
        const Section &src = mSections[(size_t)section];
        const Control &knob = mControls[(size_t)control];
        const auto it = std::find(mDestNames.begin(), mDestNames.end(), knob.spec.name);
        if (src.source < 0 || it == mDestNames.end()) return;
        const int dest = (int)(it - mDestNames.begin());
        int slot = 0, free = 0;
        for (int k = 1; k <= 64; ++k)
        {
            const std::string m = "mod" + std::to_string(k);
            const int s = controlIndex(m + ".source"), d = controlIndex(m + ".dest");
            if (s < 0 || d < 0) break;
            if (mControls[(size_t)s].choice == src.source && mControls[(size_t)d].choice == dest && slot == 0) slot = k;
            if ((mControls[(size_t)s].choice == 0 || mControls[(size_t)d].choice == 0) && free == 0) free = k;
        }
        if (slot == 0) slot = free;
        if (slot == 0 || !mOwner.onCommand) return; // every slot taken: nothing changes (the Matrix page frees one)
        const std::string m = mOwner.device() + ".mod" + std::to_string(slot);
        const int sc = controlIndex("mod1.source");
        std::string name = mControls[(size_t)sc].spec.choices[(size_t)src.source];
        if (name.find(' ') != std::string::npos) name = "\"" + name + "\"";
        mOwner.onCommand("set " + m + ".source=" + name + " " + m + ".dest=" + knob.spec.name + " " + m + ".amount=" + storeText(kModAmount, false));
    }

    int AnalogFace::find(const std::string &prefix, const std::string &suffix, int si) const
    {
        for (int i : mSections[(size_t)si].controls)
            if (mControls[(size_t)i].spec.name == (prefix.empty() ? suffix : prefix + "." + suffix)) return i;
        return -1;
    }

    bool AnalogFace::tableSection(int si) const
    {
        // an oscillator that reads tables: it has a wave and a position (REQ-pulsar-12)
        if (si < 0 || si >= sectionCount()) return false;
        const std::string &p = mSections[(size_t)si].prefix;
        return find(p, "wave", si) >= 0 && find(p, "position", si) >= 0;
    }

    bool AnalogFace::tableShown(int si) const
    {
        if (!tableSection(si)) return false;
        const Control &w = mControls[(size_t)find(mSections[(size_t)si].prefix, "wave", si)];
        return !w.knob && w.choice >= kShapes;
    }

    void AnalogFace::bind(const solaris::DeviceModel &d, const std::vector<solaris::BindingModel> &bindings)
    {
        mLastChanged = d.lastChanged;
        mTables = d.tables;
        for (int i = 0; i < controlCount(); ++i)
        {
            Control &c = mControls[(size_t)i];
            for (const auto &p : d.params)
                if (p.name == c.spec.name)
                {
                    c.spec.value = p.value;
                    c.spec.formula = p.formula;
                    c.spec.text = p.text;
                }
            c.bound = !c.spec.formula.empty();
            double v = c.spec.value;
            if (c.bound)
                for (const auto &b : bindings) // a bound value: what it evaluates to now (R-MIX-16)
                    if (b.address == mOwner.device() + "." + c.spec.name) v = b.live;
            if (i == mDrag) continue; // a gesture in flight outranks the model
            if (c.knob) c.turn = toUnit(c.spec, v);
            else c.choice = std::clamp((int)std::lround(c.spec.value), 0, std::max(0, (int)c.spec.choices.size() - 1));
        }
        refreshMods();
    }

    void AnalogFace::placeInside(Section &s)
    {
        // a Hardware screen takes the height its module has to spare, so a short module beside a tall one shows a
        // larger curve, not a gap (R-UI-20)
        s.screenH = kScreenH + (hardware() && s.screen != Screen::None ? std::min(97.5, std::max(0.0, s.box.h - s.naturalH)) : 0.0);
        const double innerX = s.box.x + kPad, innerW = s.box.w - 2.0 * kPad;
        s.screenW = 0.0;
        if (s.side && s.screen != Screen::None)
        {
            // R-UI-26: the screen takes the height the module has (over one row of switches), the knobs a column at its
            // right, the switches one row under both
            const int sw = std::max(0, s.switches);
            s.screenW = innerW - cellW() - kGap;
            s.screenH = std::max(kScreenH, s.box.h - kTitleH - kPad - (sw > 0 ? kGap + switchH() : 0.0));
            const double top = s.box.y + kTitleH;
            int k = 0, n = 0;
            for (int ci : s.controls)
            {
                Control &c = mControls[(size_t)ci];
                if (c.power) c.cell = neon() ? Rect{s.box.x + kPad - 3.25, s.box.y + (kTitleH - 16.25) * 0.5 + 1.0, 16.25, 16.25}
                                             : Rect{s.box.right() - kPad - 9.75 - kPowerW, s.box.y + (kTitleH - 16.25) * 0.5 + 1.0, kPowerW, 16.25};
                else if (!c.knob)
                {
                    const double w = (innerW - (sw - 1) * kGap) / std::max(1, sw);
                    c.cell = Rect{innerX + k * (w + kGap), top + s.screenH + kGap, w, switchH()};
                    ++k;
                }
            }
            const double colH = s.knobs * cellH(), y0 = top + std::max(0.0, (s.screenH - colH) * 0.5);
            for (int ci : s.controls)
                if (mControls[(size_t)ci].knob && !mControls[(size_t)ci].curve)
                {
                    mControls[(size_t)ci].cell = Rect{innerX + s.screenW + kGap, y0 + n * cellH(), cellW(), cellH()};
                    ++n;
                }
            return;
        }
        // inside: the screen, the switches, then the knobs centred in what is left
        double cy = s.box.y + kTitleH + (s.screen != Screen::None ? s.screenH + kGap : 0.0);
        for (int ci : s.controls)
            if (mControls[(size_t)ci].power)
            {
                // a narrow module's key is its lamp alone, so its title still fits beside it
                const double pw = s.box.w < 2.0 * cellW() ? kPowerNarrowW : kPowerW;
                mControls[(size_t)ci].cell = neon() ? Rect{s.box.x + kPad - 3.25, s.box.y + (kTitleH - 16.25) * 0.5 + 1.0, 16.25, 16.25} // Neon: the lamp before the title IS the switch
                                                    : Rect{s.box.right() - kPad - 9.75 - pw, s.box.y + (kTitleH - 16.25) * 0.5 + 1.0, pw, 16.25};
            }
            else if (!mControls[(size_t)ci].knob)
            {
                mControls[(size_t)ci].cell = Rect{innerX, cy, innerW, switchH()};
                cy += switchH();
            }
        const double gridH = s.rows * cellH(), room = s.box.bottom() - kPad - cy;
        cy += std::max(0.0, (room - gridH) * 0.5);
        const double cw = s.cols > 0 ? innerW / s.cols : innerW;
        int n = 0;
        for (int ci : s.controls)
            if (mControls[(size_t)ci].knob && !mControls[(size_t)ci].curve)
            {
                mControls[(size_t)ci].cell = Rect{innerX + (n % s.cols) * cw, cy + (n / s.cols) * cellH(), cw, cellH()};
                ++n;
            }
    }

    double AnalogFace::layoutFor(double width)
    {
        mWidth = width;
        // R-UI-22: a designed face is laid out at its own width whatever the window's, centred in a wider one
        mLayoutW = designWidth > 0.0 ? designWidth : width;
        mOriginX = designWidth > 0.0 ? std::max(0.0, std::floor((width - designWidth) * 0.5)) : 0.0;
        // R-UI-20: only the page shown has modules (and, of a stack, the tab shown); the rest have no box, no controls
        std::vector<size_t> vis;
        for (size_t k = 0; k < mSections.size(); ++k)
        {
            Section &s = mSections[k];
            s.hidden = !visible(s);
            if (!s.hidden) { vis.push_back(k); continue; }
            s.box = Rect{};
            for (int ci : s.controls) mControls[(size_t)ci].cell = Rect{};
        }
        // a designed page: every module where the design says
        const FixedPage *design = nullptr;
        for (const auto &fp : fixed)
            if (pageCount() > 0 && fp.page == mPages[(size_t)mPage]) design = &fp;
        if (design)
        {
            double bottom = 0.0;
            for (const auto &m : design->modules)
            {
                const Rect box{mOriginX + m.x, m.y, m.w, m.h};
                bottom = std::max(bottom, box.bottom());
                for (size_t k : vis)
                {
                    Section &s = mSections[k];
                    if (std::find(m.prefixes.begin(), m.prefixes.end(), s.prefix) == m.prefixes.end()) continue;
                    s.box = box;
                    s.side = m.side;
                    if (s.stack >= 0) mStackBox[(size_t)s.stack] = box;
                    placeInside(s);
                }
            }
            mContentH = bottom + kPad;
            return mContentH;
        }
        // modules flow into rows; a row shares its spare width (in proportion) and its height
        const double side = sideInset();
        const double avail = std::max(0.0, mLayoutW - 2.0 * side);
        double y = topInset();
        size_t i = 0;
        while (i < vis.size())
        {
            size_t j = i;
            double used = 0.0;
            while (j < vis.size())
            {
                const double w = mSections[vis[j]].naturalW + (j > i ? kGap : 0.0);
                if (j > i && used + w > avail + 1e-6) break;
                used += w;
                ++j;
            }
            double natural = 0.0, rowH = 0.0;
            for (size_t k = i; k < j; ++k)
            {
                natural += mSections[vis[k]].naturalW;
                rowH = std::max(rowH, mSections[vis[k]].naturalH);
            }
            const double spare = std::max(0.0, avail - (natural + (double)(j - i - 1) * kGap));
            double x = side + mOriginX;
            for (size_t k = i; k < j; ++k)
            {
                Section &s = mSections[vis[k]];
                const double w = j - i == 1 ? std::max(s.naturalW, avail) : s.naturalW + spare * s.naturalW / std::max(1.0, natural);
                s.box = Rect{x, y, std::min(w, std::max(s.naturalW, avail)), rowH};
                x += s.box.w + kGap;
                placeInside(s);
            }
            y += rowH + kGap;
            i = j;
        }
        mContentH = vis.empty() ? 0.0 : y - kGap + kPad;
        return mContentH;
    }

    double AnalogFace::tallestPage(double width)
    {
        if (pageCount() == 0) return layoutFor(width);
        const int was = mPage;
        double h = 0.0;
        for (int k = 0; k < pageCount(); ++k)
        {
            mPage = k;
            h = std::max(h, layoutFor(width));
        }
        mPage = was;
        layoutFor(width);
        return h;
    }

    void AnalogFace::setPage(int k, bool eased)
    {
        if (k < 0 || k >= pageCount() || k == page()) return;
        if (!eased)
        {
            mPage = k;
            mPageNext = -1;
            mPageFade.set(1.0);
            mTabAt.set((double)k);
            if (mWidth > 0.0) layoutFor(mWidth);
            return;
        }
        mPageNext = k; // the page leaving fades out first (`advance` swaps them at the bottom)
        mPageFade.animateTo(0.0, motion::kCrossFadeMs * 0.5, Easing::EaseOutCubic, mNowMs);
        mTabAt.animateTo((double)k, motion::kSlideMs, Easing::EaseOutCubic, mNowMs);
    }

    void AnalogFace::showPageOf(const std::string &param)
    {
        const int i = controlIndex(param);
        if (i < 0) return;
        const Section &s = mSections[(size_t)mControls[(size_t)i].section];
        if (pageCount() > 0) setPage(s.page, false);
        if (s.stack >= 0) setStackTab(s.stack, s.stackIndex);
    }

    Rect AnalogFace::tabRect(int k) const
    {
        if (k < 0 || k >= pageCount()) return Rect{};
        const double w = 61.75, h = kKeysH, gap = kKeyGap, total = pageCount() * w + (pageCount() - 1) * gap;
        const double x0 = mOriginX + (mLayoutW > 0.0 ? mLayoutW : mWidth) - sideInset() - 78.0 - total; // left of the maker's name and the lamp
        return Rect{x0 + k * (w + gap), kPad + 9.75 - scroll, w, h};
    }

    Rect AnalogFace::stepRect(int i, int dir) const
    {
        if (!isSelector(i)) return Rect{};
        const Rect b = dialRect(i);
        return dir < 0 ? Rect{b.x, b.y, kStepW, b.h} : Rect{b.right() - kStepW, b.y, kStepW, b.h};
    }

    void AnalogFace::advance(double nowMs)
    {
        mNowMs = nowMs;
        for (int i = 0; i < controlCount(); ++i)
        {
            Control &c = mControls[(size_t)i];
            const bool on = c.spec.name == mLastChanged;
            if (!c.placed)
            {
                // nowhere to travel from: placed
                c.shown.set(c.turn);
                c.turnLast = c.turn;
                c.light.set((double)c.choice);
                c.choiceLast = c.choice;
                c.lit.set(on ? 1.0 : 0.0);
                c.litLast = on;
                c.placed = true;
            }
            if (i != mDrag && c.turn != c.turnLast)
            {
                c.shown.animateTo(c.turn, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs); // a value it does not control
                c.turnLast = c.turn;
            }
            if (c.choice != c.choiceLast)
            {
                c.light.animateTo((double)c.choice, motion::kSlideMs, Easing::EaseOutCubic, nowMs);
                c.choiceLast = c.choice;
            }
            if (on != c.litLast)
            {
                c.lit.animateTo(on ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
                c.litLast = on;
            }
            c.shown.update(nowMs);
            c.light.update(nowMs);
            c.lit.update(nowMs);
        }
        mPageFade.update(nowMs);
        mTabAt.update(nowMs);
        if (mPageNext >= 0 && mPageFade.value() <= 0.001)
        {
            mPage = mPageNext; // the old page has gone: the new one arrives
            mPageNext = -1;
            mPageFade.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
            if (mWidth > 0.0) layoutFor(mWidth);
        }
        if (!isHovered() && mDrag < 0) mHover.clear();
        mHover.advance(nowMs);
        Segment::advance(nowMs);
    }

    // ── geometry ────────────────────────────────────────────────────────────────────────────

    int AnalogFace::controlIndex(const std::string &param) const
    {
        for (int i = 0; i < controlCount(); ++i)
            if (mControls[(size_t)i].spec.name == param) return i;
        return -1;
    }

    std::string AnalogFace::controlParam(int i) const { return i >= 0 && i < controlCount() ? mControls[(size_t)i].spec.name : std::string(); }

    Rect AnalogFace::controlRect(int i) const
    {
        if (i < 0 || i >= controlCount()) return Rect{};
        Rect r = mControls[(size_t)i].cell;
        r.y -= scroll;
        return r;
    }

    Rect AnalogFace::dialRect(int i) const
    {
        const Rect c = controlRect(i);
        if (c.w <= 0) return c;
        if (mControls[(size_t)i].power) return c;
        if (mControls[(size_t)i].selector)
        {
            const double w = std::min(c.w, kSelectorW);
            return Rect{c.x + (c.w - w) * 0.5, c.y + 3.25, w, kKeysH};
        }
        if (!mControls[(size_t)i].knob)
        {
            const Rect k0 = keyRect(i, 0), kn = keyRect(i, (int)mControls[(size_t)i].spec.choices.size() - 1);
            return Rect{k0.x, k0.y, kn.right() - k0.x, k0.h};
        }
        return Rect{c.x + (c.w - dial()) * 0.5, c.y + 3.25, dial(), dial()};
    }

    Rect AnalogFace::keyRect(int i, int choice) const
    {
        if (i < 0 || i >= controlCount() || mControls[(size_t)i].knob || mControls[(size_t)i].selector) return Rect{};
        const Rect c = controlRect(i);
        if (c.w <= 0) return Rect{};
        if (mControls[(size_t)i].power) return c; // the one key: either choice is it
        const double n = (double)std::max<size_t>(1, mControls[(size_t)i].spec.choices.size());
        const double kw = std::clamp((c.w - (n - 1.0) * kKeyGap) / n, kKeyMinW * 0.5, kKeyMaxW);
        const double total = n * kw + (n - 1.0) * kKeyGap, x0 = c.x + (c.w - total) * 0.5;
        return Rect{x0 + choice * (kw + kKeyGap), c.y + 3.25, kw, kKeysH};
    }

    double AnalogFace::contentTop(int i) const { return i >= 0 && i < controlCount() ? mControls[(size_t)i].cell.y : 0.0; }

    Rect AnalogFace::sectionRect(int s) const
    {
        Rect r = mSections[(size_t)s].box;
        r.y -= scroll;
        return r;
    }

    double AnalogFace::sectionTop(const std::string &prefix) const
    {
        for (const auto &s : mSections)
            if (s.prefix == prefix) return s.box.y;
        return -1.0;
    }

    int AnalogFace::controlAt(const Point &local) const
    {
        for (int i = 0; i < controlCount(); ++i)
        {
            const Rect r = mControls[(size_t)i].knob ? controlRect(i) : dialRect(i);
            if (r.contains(local)) return i;
        }
        return -1;
    }

    double AnalogFace::turnLive(const std::string &param) const
    {
        const int i = controlIndex(param);
        return i >= 0 ? mControls[(size_t)i].shown.value() : 0.0;
    }

    double AnalogFace::turnTarget(const std::string &param) const
    {
        const int i = controlIndex(param);
        return i >= 0 ? mControls[(size_t)i].turn : 0.0;
    }

    double AnalogFace::lightLive(const std::string &param) const
    {
        const int i = controlIndex(param);
        return i >= 0 ? mControls[(size_t)i].light.value() : 0.0;
    }

    double AnalogFace::litAmount(const std::string &param) const
    {
        const int i = controlIndex(param);
        return i >= 0 ? mControls[(size_t)i].lit.value() : 0.0;
    }

    double AnalogFace::liveValue(int i) const
    {
        const Control &c = mControls[(size_t)i];
        if (!c.knob) return c.light.value();
        return fromUnit(c.spec, c.shown.value());
    }

    std::string AnalogFace::valueText(const std::string &param) const
    {
        const int i = controlIndex(param);
        if (i < 0) return std::string();
        const Control &c = mControls[(size_t)i];
        if (c.bound) return bindingText(c.spec.formula);
        if (!c.knob) return c.choice >= 0 && c.choice < (int)c.spec.choices.size() ? c.spec.choices[(size_t)c.choice] : std::string();
        return formatValue(c.spec, fromUnit(c.spec, c.shown.value()));
    }

    // ── gestures: one `set` per step, as a slider's ─────────────────────────────────────────

    void AnalogFace::send(const Control &c, const std::string &value) const
    {
        // a choice's name may hold a space ("lowpass 12", "saw down", "4 bars"): quoted, or the grammar reads the
        // second word as another address and refuses the line (D-31)
        const std::string v = value.find(' ') != std::string::npos ? "\"" + value + "\"" : value;
        if (mOwner.onCommand) mOwner.onCommand("set " + mOwner.device() + "." + c.spec.name + "=" + v);
    }

    bool AnalogFace::handleGesture(const Gesture &g, const Point &local)
    {
        switch (g.type)
        {
        case Gesture::Type::Move:
            if (mDrag < 0) mHover.setHovered(controlAt(local));
            return true;
        case Gesture::Type::Down:
        {
            // R-UI-22: a knob's modulation dot, then a source's badge, before the knob under either
            mModDrag = mSrcPress = -1;
            for (int k = 0; k < controlCount(); ++k)
                if (mControls[(size_t)k].modSlot > 0 && modDotRect(k).contains(local))
                {
                    const int a = controlIndex("mod" + std::to_string(mControls[(size_t)k].modSlot) + ".amount");
                    mModDrag = k;
                    mPressY = local.y;
                    mModStart = a >= 0 ? mControls[(size_t)a].spec.value : 0.0;
                    mSent.clear();
                    mPress = -1;
                    return true;
                }
            // a source's tab: pressed, it may be dragged onto a knob (a click still shows its group) — R-UI-23
            for (int si = 0; si < sectionCount(); ++si)
                if (mSections[(size_t)si].source >= 0 && sourceRect(si).contains(local))
                {
                    mSrcPress = si;
                    mPress = -1;
                    return true;
                }
            // a point of an LFO's own curve
            mCurveSec = mCurvePt = -1;
            for (int si = 0; si < sectionCount(); ++si)
                if (!mSections[(size_t)si].hidden && customCurve(si))
                    for (int k = 0; k < curvePoints(si); ++k)
                        if (curveHandleRect(si, k).contains(local))
                        {
                            mCurveSec = si;
                            mCurvePt = k;
                            mSent.clear();
                            mPress = -1;
                            return true;
                        }
            const int i = controlAt(local);
            mPress = i >= 0 && (mControls[(size_t)i].knob || mControls[(size_t)i].selector) && !mControls[(size_t)i].bound ? i : -1; // a bound knob is its formula's
            if (mPress >= 0)
            {
                mPressChoice = mControls[(size_t)mPress].choice;
                mPressY = local.y;
                mPressTurn = mControls[(size_t)mPress].shown.value(); // where it is DRAWN: a drag never jumps
                mSent.clear();
            }
            return true;
        }
        case Gesture::Type::DragStart:
            if (mPress >= 0) mDrag = mPress;
            if (mSrcPress >= 0) mSrcDrag = mSrcPress;
            [[fallthrough]];
        case Gesture::Type::Drag:
        {
            if (mModDrag >= 0)
            {
                // the dot dragged: that slot's amount, up for more — one line a step that moved it
                const double amount = std::clamp(mModStart + (mPressY - local.y) / kModPx * (g.shift ? 0.2 : 1.0), -1.0, 1.0);
                const std::string text = storeText(std::round(amount * 100.0) / 100.0, false);
                if (text != mSent && mOwner.onCommand)
                {
                    mSent = text;
                    mOwner.onCommand("set " + mOwner.device() + ".mod" + std::to_string(mControls[(size_t)mModDrag].modSlot) + ".amount=" + text);
                }
                return true;
            }
            if (mCurveSec >= 0)
            {
                // a handle in the hand: where the pointer is, between its neighbours — its x and y, one line a step
                const Rect in = curveInner(mCurveSec);
                const int n = curvePoints(mCurveSec);
                const double lo = mCurvePt > 0 ? curvePoint(mCurveSec, mCurvePt - 1).x : 0.0, hi = mCurvePt < n - 1 ? curvePoint(mCurveSec, mCurvePt + 1).x : 1.0;
                const double x = std::round(std::clamp((local.x - in.x) / std::max(1.0, in.w), lo, hi) * 1000.0) / 1000.0;
                const double y = std::round(std::clamp((in.y + in.h * 0.5 - local.y) / std::max(1.0, in.h * 0.5 - 2.0), -1.0, 1.0) * 1000.0) / 1000.0;
                const std::string pre = mOwner.device() + "." + mSections[(size_t)mCurveSec].prefix + ".p" + std::to_string(mCurvePt + 1);
                const std::string line = "set " + pre + "x=" + storeText(x, false) + " " + pre + "y=" + storeText(y, false);
                if (line != mSent && mOwner.onCommand)
                {
                    mSent = line;
                    mOwner.onCommand(line);
                }
                return true;
            }
            if (mSrcDrag >= 0)
            {
                // a tab in the hand: it follows the pointer, and the knob under it — if the matrix may move it — is the target
                mSrcPos = local;
                mSrcTarget = -1;
                const int k = controlAt(local);
                if (k >= 0 && mControls[(size_t)k].knob && std::find(mDestNames.begin(), mDestNames.end(), mControls[(size_t)k].spec.name) != mDestNames.end())
                    mSrcTarget = k;
                return true;
            }
            if (mDrag < 0) return true;
            Control &c = mControls[(size_t)mDrag];
            if (c.selector)
            {
                // a selector dragged as a knob: up is the next choice, a choice every kStepPx
                const int n = (int)c.spec.choices.size();
                const int k = std::clamp(mPressChoice + (int)std::lround((mPressY - local.y) / kStepPx), 0, n - 1);
                if (k != c.choice)
                {
                    c.choice = k;
                    send(c, c.spec.choices[(size_t)k]);
                }
                return true;
            }
            // up turns it up; Shift is five times finer; the knob is the pointer's (direct manipulation)
            const double d = (mPressY - local.y) / kTurnPx * (g.shift ? 0.2 : 1.0);
            const double v = fromUnit(c.spec, std::clamp(mPressTurn + d, 0.0, 1.0));
            const double turn = toUnit(c.spec, v);
            c.shown.set(turn);
            c.turn = c.turnLast = turn;
            const std::string text = storeText(v, c.spec.integer);
            if (text != mSent)
            {
                mSent = text;
                send(c, text);
            }
            return true;
        }
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            if (mSrcDrag >= 0 && mSrcTarget >= 0) assign(mSrcDrag, mSrcTarget); // let go over a knob: it is moved by that source
            mSrcDrag = mSrcPress = mSrcTarget = mModDrag = mCurveSec = mCurvePt = -1;
            mDrag = -1;
            mPress = -1;
            return true;
        case Gesture::Type::Click:
        {
            // a tab: that page (R-UI-20) — the view's, no line
            for (int k = 0; k < pageCount(); ++k)
                if (tabRect(k).contains(local)) { setPage(k); return true; }
            // … and a stacked module's tab: that group (R-UI-22)
            for (int si = 0; si < sectionCount(); ++si)
                if (mSections[(size_t)si].stack >= 0 && stackTabRect(si).contains(local))
                {
                    setStackTab(mSections[(size_t)si].stack, mSections[(size_t)si].stackIndex);
                    return true;
                }
            // the nameplate's preset steps (a host's: R-UI-23)
            if (onPresetStep && presetRect(-1).contains(local)) { onPresetStep(-1); return true; }
            if (onPresetStep && presetRect(1).contains(local)) { onPresetStep(1); return true; }
            if (onPresetOpen && presetRect(0).contains(local)) { onPresetOpen(); return true; }
            if (onPresetSave && presetSaveRect(0).contains(local)) { onPresetSave(); return true; }      // P-UI-8
            if (onPresetSaveAs && presetSaveRect(1).contains(local)) { onPresetSaveAs(); return true; }
            // a switch's key: that choice, one line
            const int i = controlAt(local);
            if (i < 0 || mControls[(size_t)i].knob) return true;
            const Control &c = mControls[(size_t)i];
            if (c.power)
            {
                if (!c.bound) send(c, c.spec.choices[(size_t)(c.choice == 0 ? 1 : 0)]); // the module's lamp key: off ↔ on, one line
                return true;
            }
            if (c.selector)
            {
                // a selector's step: the choice before or after, one line
                const int n = (int)c.spec.choices.size();
                const bool onStep = stepRect(i, -1).contains(local) || stepRect(i, 1).contains(local);
                const int k = stepRect(i, -1).contains(local) ? c.choice - 1 : stepRect(i, 1).contains(local) ? c.choice + 1 : c.choice;
                if (k >= 0 && k < n && k != c.choice && !c.bound) send(c, c.spec.choices[(size_t)k]);
                else if (!onStep && !c.bound && mOwner.onMenu && mOwner.onCommand)
                {
                    // its NAME clicked: every choice as a list, the one chosen marked — an oscillator's shapes, a rule,
                    // then its tables (R-UI-35). A choice is the same one `set` line a step sends.
                    std::vector<cosmo_v2::ContextMenu::Item> items;
                    const bool osc = tableSection(c.section);
                    const std::string address = mOwner.device() + "." + c.spec.name;
                    DevicePanel *owner = &mOwner;
                    for (int q = 0; q < n; ++q)
                    {
                        if (osc && q == kShapes) items.push_back(cosmo_v2::ContextMenu::Item::sep());
                        cosmo_v2::ContextMenu::Item it;
                        const std::string name = c.spec.choices[(size_t)q];
                        it.label = name;
                        if (osc && name == "user")
                            for (const auto &tb : mTables)
                                if (tb.name == mSections[(size_t)c.section].prefix && tb.frames > 0 && !tb.label.empty()) it.label = "user \xC2\xB7 " + tb.label;
                        if (q == c.choice) it.shortcut = "\xC2\xB7";
                        it.action = [owner, address, name] { if (owner->onCommand) owner->onCommand("set " + address + "=" + name); };
                        items.push_back(std::move(it));
                    }
                    mOwner.onMenu(std::move(items), g.pos);
                }
                return true;
            }
            for (int k = 0; k < (int)c.spec.choices.size(); ++k)
                if (keyRect(i, k).contains(local) && k != c.choice) send(c, c.spec.choices[(size_t)k]);
            return true;
        }
        case Gesture::Type::DoubleClick:
        {
            // a modulation dot double-clicked: its slot is cleared — one line
            for (int k = 0; k < controlCount(); ++k)
                if (mControls[(size_t)k].modSlot > 0 && modDotRect(k).contains(local))
                {
                    const std::string m = mOwner.device() + ".mod" + std::to_string(mControls[(size_t)k].modSlot);
                    if (mOwner.onCommand) mOwner.onCommand("set " + m + ".source=none " + m + ".dest=none " + m + ".amount=0.0");
                    return true;
                }
            // R-UI-23: an LFO's screen — make it custom; on a handle, take the point away; on the curve, put one there
            for (int si = 0; si < sectionCount(); ++si)
            {
                const Section &sec = mSections[(size_t)si];
                if (sec.hidden || sec.screen != Screen::Lfo || !screenRect(si).contains(local)) continue;
                if (!customCurve(si))
                {
                    const int sh = find(sec.prefix, "shape", si);
                    const auto &names = mControls[(size_t)sh].spec.choices;
                    if (std::find(names.begin(), names.end(), "custom") != names.end()) send(mControls[(size_t)sh], "custom");
                    return true;
                }
                std::vector<Point> pts;
                for (int k = 0; k < curvePoints(si); ++k) pts.push_back(curvePoint(si, k));
                int hit = -1;
                for (int k = 0; k < (int)pts.size(); ++k)
                    if (curveHandleRect(si, k).contains(local)) hit = k;
                const Rect in = curveInner(si);
                if (hit >= 0)
                {
                    if (pts.size() <= 2) return true; // a curve is two points at least
                    pts.erase(pts.begin() + hit);
                }
                else
                {
                    if (pts.size() >= 8) return true;
                    Point np{std::round(std::clamp((local.x - in.x) / std::max(1.0, in.w), 0.0, 1.0) * 1000.0) / 1000.0,
                             std::round(std::clamp((in.y + in.h * 0.5 - local.y) / std::max(1.0, in.h * 0.5 - 2.0), -1.0, 1.0) * 1000.0) / 1000.0};
                    size_t at = 0;
                    while (at < pts.size() && pts[at].x <= np.x) ++at;
                    pts.insert(pts.begin() + (long)at, np);
                }
                sendCurve(si, pts);
                return true;
            }
            const int i = controlAt(local);
            if (i >= 0 && mControls[(size_t)i].knob && !mControls[(size_t)i].bound)
                send(mControls[(size_t)i], storeText(mControls[(size_t)i].spec.def, mControls[(size_t)i].spec.integer)); // the default
            else if (i >= 0 && mControls[(size_t)i].selector && !mControls[(size_t)i].bound && !stepRect(i, -1).contains(local) && !stepRect(i, 1).contains(local))
            {
                const Control &c = mControls[(size_t)i];
                const int k = std::clamp((int)std::lround(c.spec.def), 0, (int)c.spec.choices.size() - 1);
                if (k != c.choice) send(c, c.spec.choices[(size_t)k]); // its display double-clicked: the default
            }
            return true;
        }
        case Gesture::Type::RightClick:
        {
            const int i = controlAt(local);
            if (i >= 0) mOwner.openParamMenuFor(mControls[(size_t)i].spec, mControls[(size_t)i].choice, g.pos); // R-WIN-3
            return true;
        }
        default:
            return false; // the wheel scrolls the panel
        }
    }

    // ── paint ───────────────────────────────────────────────────────────────────────────────

    void AnalogFace::paintKnob(IRenderTarget &t, const Control &c, int i, const Rect &cell) const
    {
        const double hv = mHover.amount(i), lit = c.lit.value(), turn = c.shown.value();
        const bool active = i == mDrag;
        const double cx = cell.x + cell.w * 0.5, cy = cell.y + 3.25 + dial() * 0.5, R = dial() * 0.5;
        // the last change: a halo
        if (lit > 0.001) drawCircle(t, cx, cy, R + 2.5, Paint::stroked(palette::primaryAlpha(0.55 * lit), 2.0));
        // the track, and the value's arc in the accent — from the minimum, or from zero when the range spans it
        arc(t, cx, cy, R - 1.5, kArc0, kArc0 + kArcSpan, surface::knobTrack(), 3.0);
        double origin = 0.0;
        if (c.spec.min < 0.0 && c.spec.max > 0.0) origin = toUnit(c.spec, 0.0);
        const Color arcC = c.bound ? palette::primaryAlpha(0.55) : palette::primary();
        arc(t, cx, cy, R - 1.5, kArc0 + kArcSpan * std::min(origin, turn), kArc0 + kArcSpan * std::max(origin, turn), arcC, 3.0);
        // detents: a whole-number range of a few steps clicks
        if (c.spec.integer && c.spec.max - c.spec.min >= 1.0 && c.spec.max - c.spec.min <= 12.0)
        {
            const int n = (int)std::lround(c.spec.max - c.spec.min);
            for (int k = 0; k <= n; ++k)
            {
                const double a = kArc0 + kArcSpan * (double)k / n;
                const bool here = std::fabs((double)k / n - turn) < 0.5 / n;
                drawCircle(t, cx + (R + 3.5) * std::cos(a), cy + (R + 3.5) * std::sin(a), 1.1,
                           Paint::filled(here ? palette::primary() : palette::whiteAlpha(0.28)));
            }
        }
        // the cap, and its pointer
        const double capR = R - 6.0;
        // a cap lit from above, as a moulded knob is — between two of the theme's greys, brighter under the pointer
        const Color capTop = lerpColor(lerpColor(surface::knobCap(), palette::foreground(), 0.10), palette::foreground(), 0.06 * hv);
        t.setRadialFill(cx - 0.35 * capR, cy - 0.45 * capR, 1.6 * capR, capTop, surface::moduleBg());
        t.beginPath();
        for (int k = 0; k <= 48; ++k)
        {
            const double a = 2.0 * kPi * k / 48.0;
            if (k == 0) t.moveTo(cx + capR * std::cos(a), cy + capR * std::sin(a));
            else t.lineTo(cx + capR * std::cos(a), cy + capR * std::sin(a));
        }
        t.closePath();
        t.fillPath();
        drawCircle(t, cx, cy, capR, Paint::stroked(palette::whiteAlpha(active ? 0.24 : 0.09), 1.0));
        const double a = kArc0 + kArcSpan * turn;
        t.setStroke(palette::foreground(), 2.0);
        t.beginPath();
        t.moveTo(cx + 0.3 * capR * std::cos(a), cy + 0.3 * capR * std::sin(a));
        t.lineTo(cx + 0.92 * capR * std::cos(a), cy + 0.92 * capR * std::sin(a));
        t.strokePath();
        // its label and its value, or its binding
        const double ly = cell.y + 3.25 + dial() + 13.0;
        const std::string label = textfit::ellipsize(t, c.spec.label, cell.w - 4.0, 10.0, font::sans());
        t.setFill(lerpColor(palette::mutedForeground(), palette::foreground(), std::max(hv, active ? 1.0 : 0.0)));
        t.drawText(label, cx - t.measureText(label, 10.0, font::sans()) * 0.5, ly, 10.0, font::sans());
        const std::string value = textfit::ellipsize(t, c.bound ? bindingText(c.spec.formula) : formatValue(c.spec, fromUnit(c.spec, turn)), cell.w - 4.0, 9.0, font::mono());
        t.setFill(c.bound ? palette::primary() : active ? palette::foreground() : palette::mutedForeground());
        t.drawText(value, cx - t.measureText(value, 9.0, font::mono()) * 0.5, ly + 12.0, 9.0, font::mono());
    }

    void AnalogFace::paintSwitch(IRenderTarget &t, const Control &c, int i, const Rect &cell) const
    {
        const int n = (int)c.spec.choices.size();
        if (n <= 0) return;
        const double light = c.light.value(), hv = mHover.amount(i);
        for (int k = 0; k < n; ++k)
            drawRoundedRect(t, keyRect(i, k), radius::control(), Paint::filled(lerpColor(surface::knobCap(), palette::popover(), 0.5 * hv)));
        // the light slides from key to key (design rule §1)
        const Rect a = keyRect(i, 0), b = keyRect(i, std::min(n - 1, 1));
        const double step = n > 1 ? b.x - a.x : 0.0;
        const Rect lr{a.x + light * step, a.y, a.w, a.h};
        drawRoundedRect(t, lr, radius::control(), Paint::filledStroked(palette::primaryAlpha(0.18), palette::primary(), 1.0));
        for (int k = 0; k < n; ++k)
        {
            const Rect kr = keyRect(i, k);
            const double on = std::max(0.0, 1.0 - std::fabs(light - k));
            const Color ink = lerpColor(palette::mutedForeground(), palette::primary(), on);
            const Rect inner{kr.x + 6.5, kr.y + 5.5, kr.w - 13.0, kr.h - 11.0};
            if (!drawGlyph(t, c.spec.choices[(size_t)k], inner, ink))
            {
                const std::string s = textfit::ellipsize(t, c.spec.choices[(size_t)k], kr.w - 4.0, 9.0, font::sans());
                t.setFill(lerpColor(palette::mutedForeground(), palette::foreground(), on));
                t.drawText(s, kr.x + (kr.w - t.measureText(s, 9.0, font::sans())) * 0.5, textfit::baseline(kr.y + kr.h * 0.5, 9.0), 9.0, font::sans());
            }
        }
        // its label, and the chosen name
        const std::string chosen = c.choice >= 0 && c.choice < n ? c.spec.choices[(size_t)c.choice] : std::string();
        const std::string label = textfit::ellipsize(t, c.spec.label + " \xC2\xB7 " + chosen, cell.w, 10.0, font::sans());
        t.setFill(lerpColor(palette::mutedForeground(), palette::foreground(), hv));
        t.drawText(label, cell.x + (cell.w - t.measureText(label, 10.0, font::sans())) * 0.5, a.bottom() + 13.0, 10.0, font::sans());
    }

    void AnalogFace::paintScreen(IRenderTarget &t, const Section &s, int si, const Rect &r) const
    {
        if (neon())
        {
            // glass that glows: a soft halo of the light behind it, then the dark display
            drawRoundedRect(t, Rect{r.x - 2.0, r.y - 2.0, r.w + 4.0, r.h + 4.0}, 10.0, Paint::filled(neon::a(neon::magenta(), 0.07)));
            drawRoundedRect(t, r, 8.0, Paint::filledStroked(neon::display(), neon::a(neon::magenta(), 0.3), 1.0));
        }
        else drawRoundedRect(t, r, radius::control(), Paint::filledStroked(surface::screenBg(), palette::whiteAlpha(0.06), 1.0));
        t.save();
        t.clipRect(r.x + 1.0, r.y + 1.0, r.w - 2.0, r.h - 2.0);
        t.setStroke(surface::screenGrid(), 1.0);
        for (int k = 1; k < 4; ++k)
        {
            t.beginPath(); t.moveTo(r.x + r.w * k / 4.0, r.y); t.lineTo(r.x + r.w * k / 4.0, r.bottom()); t.strokePath();
        }
        t.beginPath(); t.moveTo(r.x, r.y + r.h * 0.5); t.lineTo(r.right(), r.y + r.h * 0.5); t.strokePath();
        const Rect in{r.x + 4.0, r.y + 5.0, r.w - 8.0, r.h - 10.0};
        auto value = [&](const char *suffix, double fallback) {
            const int i = find(s.prefix, suffix, si);
            return i >= 0 ? liveValue(i) : fallback;
        };
        auto curve = [&](const std::vector<Point> &pts, bool fill) {
            if (pts.size() < 2) return;
            if (fill)
            {
                t.setFill(trace(0.12));
                t.beginPath();
                t.moveTo(pts.front().x, in.bottom());
                for (const auto &p : pts) t.lineTo(p.x, p.y);
                t.lineTo(pts.back().x, in.bottom());
                t.closePath();
                t.fillPath();
            }
            t.setStroke(trace(), 1.5);
            t.beginPath();
            t.moveTo(pts[0].x, pts[0].y);
            for (size_t k = 1; k < pts.size(); ++k) t.lineTo(pts[k].x, pts[k].y);
            t.strokePath();
        };
        if (s.screen == Screen::Wave && tableShown(si))
        {
            // R-UI-35: a table — its frames one behind another (the far ones up and to the right), the frame at the
            // position lit; the position is the LIVE one, so the lit frame moves as the knob eases
            const int wi = find(s.prefix, "wave", si);
            const Control &w = mControls[(size_t)wi];
            const std::string chosen = w.spec.choices[(size_t)w.choice];
            const solaris::TableModel *own = nullptr;
            for (const auto &tb : mTables)
                if (tb.name == s.prefix && tb.frames > 0 && tb.mesh) own = &tb;
            const bool user = chosen == "user" && own;
            const arstro::Wavetable &built = arstro::Wavetable::builtIn(chosen == "user" ? 0 : w.choice - kShapes);
            const int frames = user ? own->meshFrames : built.frames(), points = 96;
            int builtN = 0;
            auto at = [&](int f, int k) -> double {
                if (user) return (double)(*own->mesh)[(size_t)f * own->meshPoints + (size_t)k * own->meshPoints / points];
                const float *lv = built.level(f, 0, builtN);
                return lv && builtN > 0 ? (double)lv[(size_t)k * builtN / points] : 0.0;
            };
            const int show = std::min(frames, 28);
            const double dx = in.w * 0.24, dy = in.h * 0.44, wdt = in.w - dx - 4.0, amp = in.h * 0.17, x0 = in.x + 2.0, y0 = in.bottom() - 2.0 - amp;
            const double pos = std::clamp(value("position", 0.0), 0.0, 1.0), lit = pos * (frames - 1);
            const Color glass = neon() ? neon::display() : surface::screenBg();
            auto ridge = [&](const std::vector<double> &y, double depth, bool on) {
                const double ox = x0 + dx * depth, oy = y0 - dy * depth;
                t.setFill(glass); // what is behind this frame is hidden by it
                t.beginPath();
                t.moveTo(ox, oy + amp + 3.0);
                for (int k = 0; k < points; ++k) t.lineTo(ox + wdt * k / (points - 1), oy - y[(size_t)k] * amp);
                t.lineTo(ox + wdt, oy + amp + 3.0);
                t.closePath();
                t.fillPath();
                t.setStroke(on ? (neon() ? neon::magenta() : palette::primary()) : trace(0.75 - 0.5 * depth), on ? 2.0 : 1.0);
                t.beginPath();
                for (int k = 0; k < points; ++k)
                {
                    const double px = ox + wdt * k / (points - 1), py = oy - y[(size_t)k] * amp;
                    if (k == 0) t.moveTo(px, py);
                    else t.lineTo(px, py);
                }
                t.strokePath();
            };
            std::vector<double> y((size_t)points), ly((size_t)points);
            {
                const int a = std::min(frames - 1, (int)std::floor(lit)), b = std::min(frames - 1, a + 1);
                const double f = lit - a;
                for (int k = 0; k < points; ++k) ly[(size_t)k] = (1.0 - f) * at(a, k) + f * at(b, k);
            }
            const double litDepth = frames > 1 ? lit / (frames - 1) : 0.0;
            bool done = false;
            for (int q = show - 1; q >= 0; --q)
            {
                const double depth = show > 1 ? (double)q / (show - 1) : 0.0;
                if (!done && depth < litDepth) { ridge(ly, litDepth, true); done = true; }
                const int f = frames > 1 ? (int)std::lround(depth * (frames - 1)) : 0;
                for (int k = 0; k < points; ++k) y[(size_t)k] = at(f, k);
                ridge(y, depth, false);
            }
            if (!done) ridge(ly, litDepth, true);
            {
                // … and the lit frame once more over everything, faint: the frames in front never hide where it is
                const double ox = x0 + dx * litDepth, oy = y0 - dy * litDepth;
                Color c = neon() ? neon::magenta() : palette::primary();
                c.a = 0.45;
                t.setStroke(c, 1.5);
                t.beginPath();
                for (int k = 0; k < points; ++k)
                {
                    const double px = ox + wdt * k / (points - 1), py = oy - ly[(size_t)k] * amp;
                    if (k == 0) t.moveTo(px, py);
                    else t.lineTo(px, py);
                }
                t.strokePath();
            }
            // what it is: the sound it was made from and the note found; its frames
            std::string name;
            if (user)
            {
                name = own->label;
                if (own->hz > 0)
                {
                    static const char *notes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
                    const int m = (int)std::lround(69.0 + 12.0 * std::log2(own->hz / 440.0));
                    name += (name.empty() ? "" : " \xC2\xB7 ") + std::string(notes[((m % 12) + 12) % 12]) + std::to_string(m / 12 - 1);
                }
            }
            const std::string count = std::to_string(user ? own->frames : frames);
            const double cw = t.measureText(count, 9.0, font::mono());
            t.setFill(neon() ? neon::muted() : palette::mutedForeground());
            t.drawText(count, in.right() - cw - 2.0, in.y + 9.0, 9.0, font::mono());
            if (!name.empty())
            {
                t.setFill(trace());
                t.drawText(textfit::ellipsize(t, name, in.w - cw - 14.0, 9.0, font::mono()), in.x + 2.0, in.y + 9.0, 9.0, font::mono());
            }
        }
        else if (s.screen == Screen::Wave)
        {
            // the oscillator: its wave (the switch's light morphs between shapes), its level, its pitch, its voices
            const int wi = find(s.prefix, "wave", si);
            const Control &w = mControls[(size_t)wi];
            const double light = w.light.value();
            const int a = std::clamp((int)std::floor(light), 0, (int)w.spec.choices.size() - 1), b = std::min(a + 1, (int)w.spec.choices.size() - 1);
            const double f = light - a, level = std::clamp(value("level", 1.0), 0.0, 1.0);
            const double cycles = std::clamp(2.0 * std::pow(2.0, value("octave", 0.0) * 0.5 + value("semi", 0.0) / 24.0), 1.0, 6.0);
            const bool knob = find(s.prefix, "unison", si) >= 0;   // the analog synth: voices 1…7, a detune knob 0…1
            const int voices = std::max(1, (int)std::lround(value(knob ? "unison" : "voices", 1.0)));
            const double spread = knob ? value("detune", 0.0) * 0.6 : value("detune", 0.0) / 100.0, pw = value("width", 0.5);
            for (int v = voices - 1; v >= 0; --v)
            {
                // a unison voice drifts by the detune: drawn behind the first, fainter
                const double off = voices > 1 ? (v - (voices - 1) * 0.5) * spread * 0.18 : 0.0;
                std::vector<Point> pts;
                for (int k = 0; k <= 160; ++k)
                {
                    const double p = (double)k / 160.0, ph = p * cycles + off;
                    const double y = (1.0 - f) * waveAt(w.spec.choices[(size_t)a], ph, pw) + f * waveAt(w.spec.choices[(size_t)b], ph, pw);
                    pts.push_back(Point{in.x + p * in.w, in.y + in.h * 0.5 - y * level * in.h * 0.45});
                }
                if (v == 0) curve(pts, false);
                else
                {
                    t.setStroke(trace(0.3), 1.0);
                    t.beginPath();
                    t.moveTo(pts[0].x, pts[0].y);
                    for (size_t k = 1; k < pts.size(); ++k) t.lineTo(pts[k].x, pts[k].y);
                    t.strokePath();
                }
            }
        }
        else if (s.screen == Screen::Filter)
        {
            // the filter: the DSP's own prototype (responseDb), its mode morphing as the switch's light slides;
            // where the envelope sweeps the cutoff, marked under it
            const int mi = find(s.prefix, "mode", si);
            const double fc = std::max(1.0, value("cutoff", 1000.0)), res = value("res", 0.0);
            constexpr double kLo = 20.0, kHi = 20000.0, kTop = 32.0, kBottom = -30.0;
            auto xOf = [&](double hz) { return in.x + in.w * std::log(hz / kLo) / std::log(kHi / kLo); };
            auto yOf = [&](double db) { return in.y + (kTop - std::clamp(db, kBottom, kTop)) / (kTop - kBottom) * in.h; };
            t.setStroke(palette::whiteAlpha(0.08), 1.0);
            t.beginPath(); t.moveTo(in.x, yOf(0.0)); t.lineTo(in.right(), yOf(0.0)); t.strokePath();
            std::vector<Point> pts;
            for (int k = 0; k <= 160; ++k)
            {
                const double hz = kLo * std::pow(kHi / kLo, (double)k / 160.0);
                double db = responseDb("lowpass", hz / fc, res);
                if (mi >= 0)
                {
                    const Control &m = mControls[(size_t)mi];
                    const double light = m.light.value();
                    const int a = std::clamp((int)std::floor(light), 0, (int)m.spec.choices.size() - 1), b = std::min(a + 1, (int)m.spec.choices.size() - 1);
                    const double f = light - a;
                    db = (1.0 - f) * responseDb(m.spec.choices[(size_t)a], hz / fc, res) + f * responseDb(m.spec.choices[(size_t)b], hz / fc, res);
                }
                pts.push_back(Point{xOf(hz), yOf(db)});
            }
            t.setStroke(palette::whiteAlpha(0.14), 1.0);
            t.beginPath(); t.moveTo(xOf(fc), in.y); t.lineTo(xOf(fc), in.bottom()); t.strokePath();
            curve(pts, true);
            if (find(s.prefix, "env", si) >= 0)
            {
                const double to = std::clamp(fc * std::pow(2.0, value("env", 0.0)), kLo, kHi), yb = in.bottom() - 2.0;
                t.setStroke(trace(0.6), 1.5);
                t.beginPath(); t.moveTo(xOf(fc), yb); t.lineTo(xOf(to), yb); t.strokePath();
                drawCircle(t, xOf(to), yb, 2.0, Paint::filled(trace()));
            }
        }
        else if (s.screen == Screen::Envelope)
        {
            // the envelope: linear stages, as the library's ADSR; a stage's width grows with the root of its time
            const double A = std::max(0.0, value("attack", 0.0)), D = std::max(0.0, value("decay", 0.0)), S = std::clamp(value("sustain", 1.0), 0.0, 1.0),
                         Rl = std::max(0.0, value("release", 0.0));
            const double wa = std::sqrt(A + 1.0), wd = std::sqrt(D + 1.0), wr = std::sqrt(Rl + 1.0), hold = in.w * 0.22;
            const double scale = (in.w - hold) / std::max(1e-6, wa + wd + wr);
            const double x0 = in.x, x1 = x0 + wa * scale, x2 = x1 + wd * scale, x3 = x2 + hold, x4 = x3 + wr * scale;
            const double top = in.y + 2.0, bottom = in.bottom(), sy = bottom - S * (bottom - top);
            curve({Point{x0, bottom}, Point{x1, top}, Point{x2, sy}, Point{x3, sy}, Point{x4, bottom}}, true);
            t.setStroke(palette::whiteAlpha(0.12), 1.0);
            t.beginPath(); t.moveTo(x3, in.y); t.lineTo(x3, in.bottom()); t.strokePath(); // the note-off
        }
        else if (s.screen == Screen::Lfo)
        {
            // two cycles of the LFO's shape, morphing as the selector's light arrives; random: a step a half-cycle
            const int si2 = find(s.prefix, "shape", si);
            const auto &names = mControls[(size_t)si2].spec.choices;
            const double at = mControls[(size_t)si2].light.value();
            const int k0 = std::clamp((int)std::floor(at), 0, (int)names.size() - 1), k1 = std::min((int)names.size() - 1, k0 + 1);
            const double mix = at - k0;
            auto shape = [](const std::string &n, double p) {
                p -= std::floor(p);
                if (n == "sine") return std::sin(2.0 * kPi * p);
                if (n == "triangle") return 1.0 - 4.0 * std::fabs(p - 0.5);
                if (n == "saw down") return 1.0 - 2.0 * p;
                if (n == "saw up" || n == "saw") return 2.0 * p - 1.0;
                if (n == "square") return p < 0.5 ? 1.0 : -1.0;
                static const double steps[4] = {0.55, -0.7, 0.15, -0.3}; // random: what one might be
                return steps[(int)(p * 2.0) % 4];
            };
            if (customCurve(si))
            {
                // its own curve: ONE cycle, the engine's function through its points, and a handle a point
                const int n = curvePoints(si);
                double xs[8], ys[8];
                for (int k = 0; k < n; ++k)
                {
                    const Point q = curvePoint(si, k);
                    xs[k] = k > 0 ? std::max(xs[k - 1], q.x) : q.x;
                    ys[k] = q.y;
                }
                std::vector<Point> line;
                for (int k = 0; k <= 120; ++k)
                {
                    const double p = k / 120.0, v = std::clamp(monotoneCurve(xs, ys, n, p), -1.0, 1.0);
                    line.push_back(Point{in.x + in.w * p, in.y + in.h * 0.5 - v * (in.h * 0.5 - 2.0)});
                }
                curve(line, true);
                t.restore(); // the handles may sit on the screen's edge: outside its clip
                for (int k = 0; k < n; ++k)
                {
                    const Rect h = curveHandleRect(si, k);
                    const bool held = si == mCurveSec && k == mCurvePt;
                    const double hx = h.x + 7.0, hy = h.y + 7.0;
                    drawCircle(t, hx, hy, held ? 6.5 : 5.0, Paint::filled(trace(held ? 0.4 : 0.22)));
                    drawCircle(t, hx, hy, held ? 4.0 : 3.2, Paint::filledStroked(neon() ? neon::display() : surface::screenBg(), trace(), 1.6));
                }
                return;
            }
            std::vector<Point> pts;
            const int steps = 96;
            for (int k = 0; k <= steps; ++k)
            {
                const double p = 2.0 * k / steps;
                const double a = shape(names[(size_t)k0], p), b = shape(names[(size_t)k1], p);
                if (names[(size_t)k0] == "random" && mix < 0.5) { /* steps: hold */ }
                const double v = a + (b - a) * mix;
                pts.push_back(Point{in.x + in.w * k / steps, in.y + in.h * 0.5 - v * (in.h * 0.5 - 2.0)});
            }
            // a random LFO holds a value a cycle: redraw its steps across both cycles
            if (names[(size_t)std::lround(at)] == "random" && mix < 0.01)
            {
                pts.clear();
                static const double held[5] = {0.55, -0.7, 0.15, -0.3, 0.8};
                for (int k = 0; k < 4; ++k)
                {
                    const double y = in.y + in.h * 0.5 - held[k] * (in.h * 0.5 - 2.0);
                    pts.push_back(Point{in.x + in.w * k / 4.0, y});
                    pts.push_back(Point{in.x + in.w * (k + 1) / 4.0, y});
                }
            }
            curve(pts, false);
        }
        t.restore();
    }

    void AnalogFace::onPaint(IRenderTarget &t) const
    {
        const double H = height.value();
        const bool hw = hardware();
        if (hw) paintChassis(t);
        if (pageCount() > 0) paintTabs(t);
        const double fadeIn = pageCount() > 0 ? mPageFade.value() : 1.0;
        if (fadeIn < 0.999) t.pushLayer(fadeIn); // R-UI-20: a page leaves and arrives through its opacity
        for (int si = 0; si < sectionCount(); ++si)
        {
            const Section &s = mSections[(size_t)si];
            if (s.hidden) continue;
            const Rect box = sectionRect(si);
            if (box.bottom() < 0.0 || box.y > H) continue;
            if (hw) paintPlate(t, s, box);
            else drawRoundedRect(t, box, radius::control(), Paint::filledStroked(surface::moduleBg(), palette::border(), 1.0));
            // the module's title, a faceplate's: tracked capitals, a rule running on from it
            if (!hw)
            {
            const std::string title = textfit::ellipsize(t, solaris_strings::upper(::arstro::solaris_ui::shown(s.title)), box.w - 2.0 * kPad, 9.0, font::sansSemiBold());
            const double ty = box.y + kTitleH * 0.5;
            t.setFill(palette::mutedForeground());
            t.drawText(title, box.x + kPad, textfit::baseline(ty, 9.0), 9.0, font::sansSemiBold(), 0.13 * 9.0);
            const double tx = box.x + kPad + t.measureText(title, 9.0, font::sansSemiBold()) + (double)title.size() * 0.13 * 9.0 + 6.5;
            if (tx < box.right() - kPad)
            {
                t.setStroke(palette::whiteAlpha(0.1), 1.0);
                t.beginPath(); t.moveTo(tx, ty); t.lineTo(box.right() - kPad, ty); t.strokePath();
            }
            }
            if (s.screen != Screen::None)
            {
                const Rect screen{box.x + kPad, box.y + kTitleH, s.screenW > 0.0 ? s.screenW : box.w - 2.0 * kPad, s.screenH};
                paintScreen(t, s, si, screen);
                if (hw) paintGlass(t, screen);
            }
            for (int i : s.controls)
            {
                const Control &c = mControls[(size_t)i];
                if (c.curve) continue; // an LFO's points: on its screen
                const Rect cell = controlRect(i);
                if (cell.bottom() < 0.0 || cell.y > H) continue;
                if (c.knob) hw ? paintKnobHardware(t, c, i, cell) : paintKnob(t, c, i, cell);
                else if (c.power) paintPower(t, c, i, cell);
                else if (c.selector) paintSelector(t, c, i, cell);
                else hw ? paintSwitchHardware(t, c, i, cell) : paintSwitch(t, c, i, cell);
            }
        }
        if (fadeIn < 0.999) t.popLayer();
        if (mSrcDrag >= 0)
        {
            // the badge in the hand: its source's name, at the pointer
            const std::string name = solaris_strings::upper(mSections[(size_t)mSrcDrag].title);
            const double w = t.measureText(name, 9.0, font::sansSemiBold()) + 18.0;
            const Rect g{mSrcPos.x + 9.0, mSrcPos.y - 21.0, w, 18.0};
            drawRoundedRect(t, Rect{g.x - 3.0, g.y - 3.0, g.w + 6.0, g.h + 6.0}, 12.0, Paint::filled(neon::a(neon::cyan(), 0.22)));
            drawRoundedRect(t, g, 9.0, Paint::filledStroked(neon::a(neon::bgOuter(), 0.92), neon::cyan(), 1.0));
            t.setFill(palette::foreground());
            t.drawText(name, g.x + 9.0, textfit::baseline(g.y + g.h * 0.5, 9.0), 9.0, font::sansSemiBold());
        }
        // R-UI-11: Show IDs — each address over its label
        const double ids = mOwner.idsShown();
        if (ids > 0.001)
            for (int i = 0; i < controlCount(); ++i)
            {
                const Rect cell = controlRect(i);
                if (cell.w <= 0.0 || cell.bottom() < 0.0 || cell.y > H) continue;
                const std::string address = mOwner.device() + "." + mControls[(size_t)i].spec.name;
                const double px = 8.0, w = std::min(cell.w + 8.0, t.measureText(address, px, font::mono()) + 8.0);
                const double y = mControls[(size_t)i].knob ? cell.y + 3.25 + dial() + 3.0 : cell.y + 3.25 + kKeysH + 3.0;
                const Rect b{cell.x + (cell.w - w) * 0.5, y, w, 13.0};
                drawRoundedRect(t, b, radius::control(), Paint::filledStroked(fade(palette::popover(), 0.97 * ids), palette::primaryAlpha(0.45 * ids), 1.0));
                t.setFill(fade(palette::primary(), ids));
                t.drawText(textfit::ellipsize(t, address, b.w - 6.0, px, font::mono()), b.x + 3.0, textfit::baseline(b.y + b.h * 0.5, px), px, font::mono());
            }
        // the face's own scroll bar, only when there is somewhere to scroll (R6)
        if (mContentH > H + 0.5)
        {
            const double th = std::max(18.0, H * H / mContentH), ty = (H - th) * (scroll / (mContentH - H));
            drawRoundedRect(t, Rect{width.value() - 5.0, ty, 3.0, th}, radius::pill(), Paint::filled(palette::whiteAlpha(0.18)));
        }
    }

    // ── the Hardware skin (R-UI-19) ─────────────────────────────────────────────────────────
    //
    // A machine seen from the front, in PARALLEL projection (nothing leans toward a vanishing point: a knob at the
    // edge is drawn as the one in the middle), under one light from above and a little to the left. Depth is said
    // three ways and only three: a thing that stands up casts a shadow down and to the right; a face turned to the
    // light is brighter at its top than at its bottom; an edge that catches the light has a thin bright line and
    // the edge opposite a dark one. The materials are this skin's own (a painted plate is not a theme surface);
    // every LIGHT on it — an LED arc, a lit key, a trace — is the theme's accent, so the panel is still Solaris's.
    namespace
    {
        void discPath(IRenderTarget &t, double cx, double cy, double r)
        {
            t.beginPath();
            for (int k = 0; k < 40; ++k)
            {
                const double a = 2.0 * kPi * k / 40.0;
                if (k == 0) t.moveTo(cx + r, cy);
                else t.lineTo(cx + r * std::cos(a), cy + r * std::sin(a));
            }
            t.closePath();
        }
        void roundPath(IRenderTarget &t, const Rect &r, double rad)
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
        void line(IRenderTarget &t, double x0, double y0, double x1, double y1, const Color &c, double w)
        {
            t.setStroke(c, w);
            t.beginPath(); t.moveTo(x0, y0); t.lineTo(x1, y1); t.strokePath();
        }
        /** A screw head: a domed disc lit from above, its slot at an angle of its own. */
        void screw(IRenderTarget &t, double cx, double cy, double angle)
        {
            const double r = 3.0;
            discPath(t, cx + 0.6, cy + 1.0, r + 0.6);
            t.setFill(machine::black(0.45));
            t.fillPath();
            t.setRadialFill(cx - 0.9, cy - 1.1, 2.0 * r, machine::screwLight(), machine::screwDark());
            discPath(t, cx, cy, r);
            t.fillPath();
            line(t, cx - (r - 0.6) * std::cos(angle), cy - (r - 0.6) * std::sin(angle), cx + (r - 0.6) * std::cos(angle),
                 cy + (r - 0.6) * std::sin(angle), machine::black(0.7), 1.1);
        }
    }

    Color AnalogFace::trace(double alpha) const { return neon() ? neon::a(neon::cyan(), alpha) : palette::primaryAlpha(alpha); }

    void AnalogFace::paintChassis(IRenderTarget &t) const
    {
        const double W = width.value(), H = height.value();
        if (neon())
        {
            // R-UI-21: the panel is a dark room lit from its upper left — violet falling to black
            t.setFill(neon::bgOuter());
            t.beginPath(); t.moveTo(0, 0); t.lineTo(W, 0); t.lineTo(W, H); t.lineTo(0, H); t.closePath();
            t.fillPath();
            t.setRadialFill(W * 0.16, -scroll, std::max(W, H) * 0.95, neon::bgInner(), neon::a(neon::bgOuter(), 0.0));
            t.beginPath(); t.moveTo(0, 0); t.lineTo(W, 0); t.lineTo(W, H); t.lineTo(0, H); t.closePath();
            t.fillPath();
            // where a cheek would be: a rail of light, magenta running to cyan down each side
            for (int side = 0; side < 2; ++side)
            {
                const double x = side == 0 ? kCheekW * 0.5 : W - kCheekW * 0.5;
                t.setLinearFill(0.0, 0.0, 0.0, H, neon::a(neon::magenta(), 0.16), neon::a(neon::cyan(), 0.16));
                t.beginPath(); t.moveTo(x - 4.0, 0); t.lineTo(x + 4.0, 0); t.lineTo(x + 4.0, H); t.lineTo(x - 4.0, H); t.closePath();
                t.fillPath();
                t.setLinearFill(0.0, 0.0, 0.0, H, neon::magenta(), neon::cyan());
                t.beginPath(); t.moveTo(x - 0.75, 0); t.lineTo(x + 0.75, 0); t.lineTo(x + 0.75, H); t.lineTo(x - 0.75, H); t.closePath();
                t.fillPath();
            }
            const double top = -scroll;
            if (top + kBrandH + kPad > 0.0)
            {
                const double x = mOriginX + sideInset() + 3.25, base = top + kPad + 21.0;
                const std::string name = upper(brand.empty() ? std::string("synth") : brand);
                const double track = 0.3 * 19.0;
                t.setFill(palette::foreground());
                t.drawText(name, x, base, 19.0, font::sansSemiBold(), track);
                const double nw = t.measureText(name, 19.0, font::sansSemiBold()) + (double)name.size() * track;
                t.setLinearFill(x + nw + 6.5, 0.0, x + nw + 46.0, 0.0, neon::magenta(), neon::cyan());
                roundPath(t, Rect{x + nw + 6.5, base - 8.0, 39.0, 3.0}, 1.5);
                t.fillPath();
                const std::string what = solaris_strings::upper(tr("Analog \xC2\xB7 Wavetable")); // what the instrument is: its name's second line
                t.setFill(neon::a(neon::muted(), 0.9));
                t.drawText(what, x + nw + 55.0, base - 3.5, 8.0, font::sansSemiBold(), 0.18 * 8.0);
                if (presetName)
                {
                    // the preset: dark glass edged in light, its name, a step either side (a host's — R-UI-23)
                    const Rect bar = presetRect(0);
                    roundPath(t, bar, 8.0);
                    t.setFill(neon::display());
                    t.fillPath();
                    roundPath(t, bar, 8.0);
                    t.setStroke(neon::glass(0.16), 1.0);
                    t.strokePath();
                    for (int dir = -1; dir <= 1; dir += 2)
                    {
                        const Rect st = presetRect(dir);
                        const double ax = st.x + st.w * 0.5, ay = st.y + st.h * 0.5;
                        t.setFill(neon::a(neon::muted(), 0.95));
                        t.beginPath(); t.moveTo(ax + 3.2 * dir, ay); t.lineTo(ax - 2.4 * dir, ay - 4.0); t.lineTo(ax - 2.4 * dir, ay + 4.0); t.closePath();
                        t.fillPath();
                    }
                    const bool typing = presetEditing && presetEditing();
                    if (typing)
                    {
                        // P-UI-8: a name being typed — the bar is a field, edged in the other light
                        roundPath(t, bar, 8.0);
                        t.setStroke(neon::cyan(), 1.0);
                        t.strokePath();
                    }
                    const std::string pn = textfit::ellipsize(t, presetName(), bar.w - 60.0, 12.0, font::mono());
                    t.setFill(typing ? neon::cyan() : neon::magenta());
                    t.drawText(pn, bar.x + 30.0, textfit::baseline(bar.y + bar.h * 0.5, 12.0), 12.0, font::mono());
                    double statusX = bar.right() + 13.0;
                    for (int k = 0; k < 2 && onPresetSave; ++k)
                    {
                        // P-UI-8: Save · Save As — word keys of the same glass
                        const Rect sb = presetSaveRect(k);
                        roundPath(t, sb, 8.0);
                        t.setFill(neon::glass(0.06));
                        t.fillPath();
                        roundPath(t, sb, 8.0);
                        t.setStroke(neon::glass(0.16), 1.0);
                        t.strokePath();
                        const std::string w = solaris_strings::upper(tr(k == 0 ? N_("Save") : N_("Save As")));
                        t.setFill(neon::a(neon::text(), 0.9));
                        t.drawText(w, sb.x + (sb.w - t.measureText(w, 8.0, font::sansSemiBold()) - (double)w.size() * 0.12 * 8.0) * 0.5, textfit::baseline(sb.y + sb.h * 0.5, 8.0), 8.0, font::sansSemiBold(), 0.12 * 8.0);
                        statusX = sb.right() + 13.0;
                    }
                    if (statusText)
                    {
                        t.setFill(neon::a(neon::muted(), 0.85));
                        t.drawText(statusText(), statusX, textfit::baseline(bar.y + bar.h * 0.5, 9.0), 9.0, font::mono());
                    }
                }
                if (level)
                {
                    // the level: eight bars at the far right, lit from the left as it rises (−42 … 0 dBFS, 6 dB a bar)
                    const double db = 20.0 * std::log10(std::max(1e-5, level()));
                    const double right = mOriginX + (mLayoutW > 0.0 ? mLayoutW : W) - sideInset();
                    for (int k = 0; k < 8; ++k)
                    {
                        const double on = std::clamp((db - (-42.0 + 6.0 * k)) / 6.0 + 1.0, 0.0, 1.0);
                        roundPath(t, Rect{right - (8 - k) * 7.0, base - 14.0, 5.0, 14.0}, 1.0);
                        t.setFill(lerpColor(neon::a(neon::magenta(), 0.18), k == 7 ? palette::destructive() : neon::magenta(), on));
                        t.fillPath();
                    }
                }
            }
            return;
        }
        // the plate: anodised, brighter toward the light, brushed along its length
        t.setLinearFill(0.0, 0.0, 0.0, H, machine::chassisTop(), machine::chassisBottom());
        t.beginPath(); t.moveTo(0, 0); t.lineTo(W, 0); t.lineTo(W, H); t.lineTo(0, H); t.closePath();
        t.fillPath();
        t.setStroke(palette::whiteAlpha(0.016), 1.0);
        t.beginPath();
        for (double y = 0.5 - std::fmod(scroll, 3.0); y < H; y += 3.0) { t.moveTo(kCheekW, y); t.lineTo(W - kCheekW, y); }
        t.strokePath();
        // the nameplate (it scrolls with the modules): the name printed, what it is under it, a lamp that is on
        const double top = -scroll;
        if (top + kBrandH + kPad > 0.0)
        {
            const double x = sideInset() + 3.25, base = top + kPad + 21.0;
            const std::string name = upper(brand.empty() ? std::string("synth") : brand);
            const double track = 0.34 * 19.0;
            t.setFill(machine::silk());
            t.drawText(name, x, base, 19.0, font::sansSemiBold(), track);
            const double nw = t.measureText(name, 19.0, font::sansSemiBold()) + (double)name.size() * track;
            line(t, x + nw + 6.5, base - 6.5, x + nw + 6.5 + 26.0, base - 6.5, palette::primary(), 2.0);
            const std::string what = solaris_strings::upper(::arstro::solaris_ui::shown(say("Analog polyphonic synthesizer")));
            t.setFill(machine::ink(0.5));
            t.drawText(what, x + nw + 6.5 + 26.0 + 9.75, base - 3.5, 8.0, font::sansSemiBold(), 0.18 * 8.0);
            const double lx = W - sideInset() - 9.75, ly = base - 6.5;
            t.setRadialFill(lx, ly, 11.0, palette::primaryAlpha(0.55), palette::primaryAlpha(0.0));
            discPath(t, lx, ly, 11.0);
            t.fillPath();
            t.setRadialFill(lx - 0.8, ly - 0.8, 4.0, lerpColor(palette::primary(), palette::foreground(), 0.55), palette::primary());
            discPath(t, lx, ly, 3.0);
            t.fillPath();
            const std::string maker = "arstro";
            t.setFill(machine::ink(0.42));
            t.drawText(maker, lx - 13.0 - t.measureText(maker, 10.0, font::sansSemiBold()), base - 3.0, 10.0, font::sansSemiBold());
        }
        // the cheeks: wood, rounded toward the light at its middle, the grain running its length; each throws a
        // shadow onto the plate beside it
        for (int side = 0; side < 2; ++side)
        {
            const double x0 = side == 0 ? 0.0 : W - kCheekW, mid = x0 + kCheekW * 0.45;
            t.setLinearFill(x0, 0.0, mid, 0.0, machine::woodDark(), machine::woodLight());
            t.beginPath(); t.moveTo(x0, 0); t.lineTo(mid, 0); t.lineTo(mid, H); t.lineTo(x0, H); t.closePath();
            t.fillPath();
            t.setLinearFill(mid, 0.0, x0 + kCheekW, 0.0, machine::woodLight(), machine::woodDark());
            t.beginPath(); t.moveTo(mid, 0); t.lineTo(x0 + kCheekW, 0); t.lineTo(x0 + kCheekW, H); t.lineTo(mid, H); t.closePath();
            t.fillPath();
            for (int g = 0; g < 5; ++g)
            {
                const double gx = x0 + 2.5 + g * (kCheekW - 5.0) / 4.0, sway = (g % 2 ? 1.6 : -1.3) * (side ? -1.0 : 1.0);
                Color c = machine::woodGrain();
                c.a = 0.28 + 0.1 * (g % 3);
                t.setStroke(c, g % 2 ? 0.8 : 1.2);
                t.beginPath();
                t.moveTo(gx, 0.0);
                t.cubicTo(gx + sway, H * 0.3, gx - sway, H * 0.65, gx + 0.5 * sway, H);
                t.strokePath();
            }
            line(t, side == 0 ? 0.5 : W - 0.5, 0.0, side == 0 ? 0.5 : W - 0.5, H, palette::whiteAlpha(0.10), 1.0);
            const double sx = side == 0 ? kCheekW : W - kCheekW, dir = side == 0 ? 1.0 : -1.0;
            t.setLinearFill(sx, 0.0, sx + dir * 9.0, 0.0, machine::black(side == 0 ? 0.5 : 0.28), machine::black(0.0));
            t.beginPath(); t.moveTo(sx, 0); t.lineTo(sx + dir * 9.0, 0); t.lineTo(sx + dir * 9.0, H); t.lineTo(sx, H); t.closePath();
            t.fillPath();
        }
    }

    void AnalogFace::paintPlate(IRenderTarget &t, const Section &s, const Rect &box) const
    {
        if (neon())
        {
            // a pane of glass over the room: barely there, its edge catching the light at the top
            bool power = false, on = true;
            for (int ci : s.controls)
                if (mControls[(size_t)ci].power) { power = true; on = mControls[(size_t)ci].choice == 1; }
            roundPath(t, box, 12.0);
            t.setFill(neon::glass(0.045));
            t.fillPath();
            t.setLinearFill(0.0, box.y, 0.0, box.y + 46.0, neon::glass(0.05), neon::glass(0.0));
            roundPath(t, Rect{box.x, box.y, box.w, 46.0}, 12.0);
            t.fillPath();
            roundPath(t, box, 12.0);
            t.setStroke(neon::glass(0.13), 1.0);
            t.strokePath();
            const double ty = box.y + kTitleH * 0.5 + 1.0;
            const int self = (int)(&s - mSections.data());
            if (!power)
            {
                // the lamp before every module's name (one with a switch draws its own: `paintPower`)
                const double lx = box.x + kPad + 4.5;
                t.setRadialFill(lx, ty, 7.0, neon::a(neon::magenta(), 0.5), neon::a(neon::magenta(), 0.0));
                discPath(t, lx, ty, 7.0);
                t.fillPath();
                discPath(t, lx, ty, 3.0);
                t.setFill(neon::magenta());
                t.fillPath();
            }
            if (s.stack >= 0)
            {
                // a stack: a word per group, the one shown white over a short line of light — nothing else
                for (int o = 0; o < sectionCount(); ++o)
                {
                    const Section &other = mSections[(size_t)o];
                    if (other.stack != s.stack) continue;
                    const Rect tr = stackTabRect(o);
                    const bool on = o == self;
                    const std::string name = solaris_strings::upper(::arstro::solaris_ui::shown(other.title));
                    t.setFill(on ? palette::foreground() : neon::a(neon::muted(), 0.85));
                    t.drawText(name, tr.x + 3.25, textfit::baseline(ty, 9.0), 9.0, font::sansSemiBold(), 0.12 * 9.0);
                    if (on)
                    {
                        const double tw = t.measureText(name, 9.0, font::sansSemiBold()) + (double)name.size() * 0.12 * 9.0;
                        t.setLinearFill(tr.x + 3.25, 0.0, tr.x + 3.25 + tw, 0.0, neon::magenta(), neon::cyan());
                        roundPath(t, Rect{tr.x + 3.25, ty + 8.0, tw - 1.0, 1.5}, 0.75);
                        t.fillPath();
                    }
                }
                return;
            }
            const double left = box.x + kPad + 16.25, right = box.right() - kPad - 3.25;
            const std::string title = textfit::ellipsize(t, solaris_strings::upper(::arstro::solaris_ui::shown(s.title)), right - left, 9.0, font::sansSemiBold());
            t.setFill(power && !on ? neon::a(neon::muted(), 0.9) : neon::title()); // a module switched off says so in its name
            t.drawText(title, left, textfit::baseline(ty, 9.0), 9.0, font::sansSemiBold(), 0.16 * 9.0);
            const double tx = left + t.measureText(title, 9.0, font::sansSemiBold()) + (double)title.size() * 0.16 * 9.0 + 6.5;
            if (tx < right) line(t, tx, ty, right, ty, neon::a(neon::magenta(), 0.26), 1.0);
            return;
        }
        const double rad = 5.0;
        // it stands off the chassis: a soft shadow below and to the right
        roundPath(t, Rect{box.x + 1.0, box.y + 3.5, box.w + 1.5, box.h + 1.0}, rad + 1.5);
        t.setFill(machine::black(0.22));
        t.fillPath();
        roundPath(t, Rect{box.x + 0.5, box.y + 1.5, box.w + 0.5, box.h + 0.5}, rad);
        t.setFill(machine::black(0.38));
        t.fillPath();
        t.setLinearFill(0.0, box.y, 0.0, box.bottom(), machine::plateTop(), machine::plateBottom());
        roundPath(t, box, rad);
        t.fillPath();
        roundPath(t, box, rad);
        t.setStroke(machine::plateEdge(), 1.0);
        t.strokePath();
        line(t, box.x + rad, box.y + 1.0, box.right() - rad, box.y + 1.0, palette::whiteAlpha(0.15), 1.0);   // the edge that catches the light
        line(t, box.x + rad, box.bottom() - 1.0, box.right() - rad, box.bottom() - 1.0, machine::black(0.4), 1.0);  // … and the one that does not
        // four screws, each slot where its turn stopped (by the module's name, so it never moves)
        unsigned h = 2166136261u;
        for (char ch : s.prefix) h = (h ^ (unsigned char)ch) * 16777619u;
        const double in = 7.5;
        const double sx[4] = {box.x + in, box.right() - in, box.x + in, box.right() - in};
        const double sy[4] = {box.y + in, box.y + in, box.bottom() - in, box.bottom() - in};
        for (int k = 0; k < 4; ++k) screw(t, sx[k], sy[k], (double)((h >> (k * 5)) % 31) * kPi / 31.0);
        // its name, printed
        bool power = false;
        for (int ci : s.controls) power |= mControls[(size_t)ci].power;
        const double left = box.x + kPad + 9.75, right = box.right() - kPad - 9.75 - (power ? (box.w < 2.0 * cellW() ? kPowerNarrowW : kPowerW) + 6.5 : 0.0);
        const std::string title = textfit::ellipsize(t, solaris_strings::upper(::arstro::solaris_ui::shown(s.title)), right - left, 9.0, font::sansSemiBold());
        const double ty = box.y + kTitleH * 0.5 + 1.0;
        t.setFill(machine::ink(0.82));
        t.drawText(title, left, textfit::baseline(ty, 9.0), 9.0, font::sansSemiBold(), 0.16 * 9.0);
        const double tx = left + t.measureText(title, 9.0, font::sansSemiBold()) + (double)title.size() * 0.16 * 9.0 + 6.5;
        if (tx < right) line(t, tx, ty, right, ty, machine::ink(0.16), 1.0);
    }

    void AnalogFace::paintKnobHardware(IRenderTarget &t, const Control &c, int i, const Rect &cell) const
    {
        const double hv = mHover.amount(i), lit = c.lit.value(), turn = c.shown.value();
        const bool active = i == mDrag;
        const double cx = cell.x + cell.w * 0.5, cy = cell.y + 3.25 + dial() * 0.5, R = dial() * 0.5;
        const double a = kArc0 + kArcSpan * turn;
        if (neon())
        {
            // a ring of light round a dark cap: the value is how far the ring is lit — magenta, or cyan for a
            // knob the matrix can only reach (a bound one is dimmer)
            const double r = R - 3.0;
            double origin = 0.0;
            if (c.spec.min < 0.0 && c.spec.max > 0.0) origin = toUnit(c.spec, 0.0);
            const double from = kArc0 + kArcSpan * std::min(origin, turn), to = kArc0 + kArcSpan * std::max(origin, turn);
            // a knob of a module that MOVES things (an LFO, an envelope, the macros) is cyan; of one that makes or shapes
            // the sound, magenta — and each leans to the other while it is in the hand or was the last change
            const Section &own = mSections[(size_t)c.section];
            const bool mover = own.source >= 0 || own.prefix == "macro";
            const Color lightC = lerpColor(mover ? neon::cyan() : neon::magenta(), mover ? neon::magenta() : neon::cyan(), std::max(lit, active ? 1.0 : 0.0));
            const double glow = c.bound ? 0.5 : 1.0;
            arc(t, cx, cy, r, kArc0, kArc0 + kArcSpan, neon::glass(0.11), 2.5);
            arc(t, cx, cy, r, from, to, neon::a(lightC, 0.16 * glow), 11.0);
            arc(t, cx, cy, r, from, to, neon::a(lightC, 0.32 * glow), 6.5);
            arc(t, cx, cy, r, from, to, neon::a(lightC, glow), 2.6);
            if (c.modSlot > 0)
            {
                // R-UI-22: something moves it — the reach, as a second arc outside the ring, and the dot that sets it
                const double reach = std::clamp(turn + c.modAmount, 0.0, 1.0);
                arc(t, cx, cy, r + 4.5, kArc0 + kArcSpan * std::min(turn, reach), kArc0 + kArcSpan * std::max(turn, reach), neon::cyan(), 1.6);
                const Rect dot = modDotRect(i);
                const double dx = dot.x + dot.w * 0.5, dy = dot.y + dot.h * 0.5;
                t.setRadialFill(dx, dy, 8.0, neon::a(neon::cyan(), i == mModDrag ? 0.8 : 0.45), neon::a(neon::cyan(), 0.0));
                discPath(t, dx, dy, 8.0);
                t.fillPath();
                discPath(t, dx, dy, 3.4);
                t.setFill(neon::cyan());
                t.fillPath();
            }
            if (mSrcDrag >= 0 && std::find(mDestNames.begin(), mDestNames.end(), c.spec.name) != mDestNames.end())
                drawCircle(t, cx, cy, R + 1.5, Paint::stroked(neon::a(neon::cyan(), i == mSrcTarget ? 1.0 : 0.3), i == mSrcTarget ? 2.0 : 1.0)); // where a badge may land
            const double capR = R - 9.0;
            t.setRadialFill(cx - 0.3 * capR, cy - 0.4 * capR, 1.5 * capR, lerpColor(neon::capLight(), neon::text(), 0.1 * hv), neon::capDark());
            discPath(t, cx, cy, capR);
            t.fillPath();
            drawCircle(t, cx, cy, capR, Paint::stroked(neon::glass(active ? 0.4 : 0.16), 1.0));
            const double px = cx + 0.62 * capR * std::cos(a), py = cy + 0.62 * capR * std::sin(a);
            t.setRadialFill(px, py, 6.0, neon::a(lightC, 0.55), neon::a(lightC, 0.0));
            discPath(t, px, py, 6.0);
            t.fillPath();
            discPath(t, px, py, 2.1);
            t.setFill(lerpColor(lightC, palette::foreground(), 0.45));
            t.fillPath();
            const double ly = cell.y + 3.25 + dial() + 13.0;
            const std::string label = textfit::ellipsize(t, shortLabel(c.spec.label, cell.w), cell.w - 2.0, 10.0, font::sans());
            t.setFill(lerpColor(neon::a(neon::text(), 0.78), palette::foreground(), std::max(hv, active ? 1.0 : 0.0)));
            t.drawText(label, cx - t.measureText(label, 10.0, font::sans()) * 0.5, ly, 10.0, font::sans());
            const std::string value = textfit::ellipsize(t, c.bound ? bindingText(c.spec.formula) : formatValue(c.spec, fromUnit(c.spec, turn)), cell.w - 4.0, 9.0, font::mono());
            t.setFill(neon::a(neon::cyan(), c.bound || active ? 1.0 : 0.72));
            t.drawText(value, cx - t.measureText(value, 9.0, font::mono()) * 0.5, ly + 12.0, 9.0, font::mono());
            return;
        }
        if (lit > 0.001) drawCircle(t, cx, cy, R + 2.5, Paint::stroked(palette::primaryAlpha(0.5 * lit), 1.5));
        // the scale printed round it: a tick a tenth of the turn — or one a step, for a few whole steps
        const bool steps = c.spec.integer && c.spec.max - c.spec.min >= 1.0 && c.spec.max - c.spec.min <= 12.0;
        const int n = steps ? (int)std::lround(c.spec.max - c.spec.min) : 10;
        for (int k = 0; k <= n; ++k)
        {
            const double ta = kArc0 + kArcSpan * (double)k / n;
            const bool here = steps && std::fabs((double)k / n - turn) < 0.5 / n;
            const bool major = steps || k == 0 || k == n || k == n / 2;
            line(t, cx + (R + 1.0) * std::cos(ta), cy + (R + 1.0) * std::sin(ta), cx + (R + (major ? 4.0 : 2.8)) * std::cos(ta),
                 cy + (R + (major ? 4.0 : 2.8)) * std::sin(ta), here ? palette::primary() : machine::ink(major ? 0.42 : 0.22), here ? 1.6 : 1.0);
        }
        // the value: an arc of LEDs in a groove — from the minimum, or from zero when the range spans it
        arc(t, cx, cy, R - 1.75, kArc0, kArc0 + kArcSpan, machine::black(0.62), 3.5);
        double origin = 0.0;
        if (c.spec.min < 0.0 && c.spec.max > 0.0) origin = toUnit(c.spec, 0.0);
        const double from = kArc0 + kArcSpan * std::min(origin, turn), to = kArc0 + kArcSpan * std::max(origin, turn);
        const double glow = c.bound ? 0.55 : 1.0;
        arc(t, cx, cy, R - 1.75, from, to, palette::primaryAlpha(0.22 * glow), 6.5);
        arc(t, cx, cy, R - 1.75, from, to, palette::primaryAlpha(glow), 2.2);
        // the knob stands on the plate: its shadow falls down and to the right
        const double skirtR = R - 5.0, capR = R - 8.0, lift = 2.0 + 0.6 * hv;
        t.setRadialFill(cx + 2.5, cy + 5.0, skirtR + 6.0, machine::black(0.62), machine::black(0.0));
        discPath(t, cx + 2.5, cy + 5.0, skirtR + 6.0);
        t.fillPath();
        // the skirt: a flared metal foot, brighter where it faces the light
        t.setLinearFill(cx, cy - skirtR, cx, cy + skirtR, machine::skirtTop(), machine::skirtBottom());
        discPath(t, cx, cy, skirtR);
        t.fillPath();
        drawCircle(t, cx, cy, skirtR, Paint::stroked(machine::black(0.75), 1.0));
        arc(t, cx, cy, skirtR - 0.8, 1.05 * kPi, 1.7 * kPi, palette::whiteAlpha(0.22), 1.0);
        // the cap: a cylinder — its side seen under its top, the top lifted toward the eye
        discPath(t, cx, cy + 1.2, capR + 0.4);
        t.setFill(machine::capSide());
        t.fillPath();
        const double ty = cy - lift;
        t.setLinearFill(cx, ty - capR, cx, ty + capR, lerpColor(machine::capTop(), palette::foreground(), 0.08 * hv), machine::capBottom());
        discPath(t, cx, ty, capR);
        t.fillPath();
        // its knurled grip turns with it
        for (int k = 0; k < 18; ++k)
        {
            const double ka = a + 2.0 * kPi * k / 18.0;
            const double facing = 0.5 - 0.5 * std::sin(ka); // 1 at the top of the screen, where the light is
            line(t, cx + 0.76 * capR * std::cos(ka), ty + 0.76 * capR * std::sin(ka), cx + 0.98 * capR * std::cos(ka),
                 ty + 0.98 * capR * std::sin(ka), k % 2 ? machine::black(0.42) : palette::whiteAlpha(0.05 + 0.16 * facing), 1.0);
        }
        // the top face, domed, the light caught on its upper left
        t.setRadialFill(cx - 0.3 * capR, ty - 0.38 * capR, 1.25 * capR, lerpColor(machine::faceLight(), palette::foreground(), 0.12 * hv), machine::faceDark());
        discPath(t, cx, ty, 0.72 * capR);
        t.fillPath();
        arc(t, cx, ty, capR - 0.5, 1.1 * kPi, 1.62 * kPi, palette::whiteAlpha(active ? 0.5 : 0.32), 1.0);
        // the pointer: a white line inlaid from the centre to the grip
        line(t, cx + 0.12 * capR * std::cos(a), ty + 0.12 * capR * std::sin(a), cx + 0.96 * capR * std::cos(a), ty + 0.96 * capR * std::sin(a),
             machine::black(0.55), 3.2);
        line(t, cx + 0.12 * capR * std::cos(a), ty + 0.12 * capR * std::sin(a), cx + 0.96 * capR * std::cos(a), ty + 0.96 * capR * std::sin(a),
             palette::foreground(), 1.7);
        // its label and its value (or its binding), printed on the plate
        const double ly = cell.y + 3.25 + dial() + 13.0;
        const std::string label = textfit::ellipsize(t, c.spec.label, cell.w - 4.0, 10.0, font::sans());
        t.setFill(machine::ink(0.62 + 0.38 * std::max(hv, active ? 1.0 : 0.0)));
        t.drawText(label, cx - t.measureText(label, 10.0, font::sans()) * 0.5, ly, 10.0, font::sans());
        const std::string value = textfit::ellipsize(t, c.bound ? bindingText(c.spec.formula) : formatValue(c.spec, fromUnit(c.spec, turn)), cell.w - 4.0, 9.0, font::mono());
        t.setFill(c.bound || active ? palette::primary() : lerpColor(machine::ink(0.42), palette::primary(), 0.35));
        t.drawText(value, cx - t.measureText(value, 9.0, font::mono()) * 0.5, ly + 12.0, 9.0, font::mono());
    }

    void AnalogFace::paintSwitchHardware(IRenderTarget &t, const Control &c, int i, const Rect &cell) const
    {
        const int n = (int)c.spec.choices.size();
        if (n <= 0) return;
        const double light = c.light.value(), hv = mHover.amount(i);
        if (neon())
        {
            // glass keys: the chosen one fills with light, which slides from key to key (design rule §1)
            for (int k = 0; k < n; ++k)
            {
                const Rect kr = keyRect(i, k);
                const double on = std::max(0.0, 1.0 - std::fabs(light - k));
                if (on > 0.001)
                {
                    roundPath(t, Rect{kr.x - 2.5, kr.y - 2.5, kr.w + 5.0, kr.h + 5.0}, 10.0);
                    t.setFill(neon::a(neon::magenta(), 0.13 * on));
                    t.fillPath();
                }
                roundPath(t, kr, 7.0);
                t.setFill(lerpColor(neon::glass(0.05 + 0.04 * hv), neon::a(neon::magenta(), 0.24), on));
                t.fillPath();
                roundPath(t, kr, 7.0);
                t.setStroke(lerpColor(neon::glass(0.16), neon::magenta(), on), 1.0);
                t.strokePath();
                // a word, as the panel prints it (R-UI-23): SAW · PULSE · TRI · SINE, LP24 · LP12 · BP · HP
                const std::string word = textfit::ellipsize(t, keyWord(c.spec.choices[(size_t)k]), kr.w - 4.0, 8.5, font::sansSemiBold());
                t.setFill(lerpColor(neon::muted(), palette::foreground(), on));
                t.drawText(word, kr.x + (kr.w - t.measureText(word, 8.5, font::sansSemiBold())) * 0.5, textfit::baseline(kr.y + kr.h * 0.5, 8.5), 8.5, font::sansSemiBold());
            }
            return;
        }
        for (int k = 0; k < n; ++k)
        {
            const Rect kr = keyRect(i, k);
            const double on = std::max(0.0, 1.0 - std::fabs(light - k)); // the light slides from key to key (design rule §1)
            // a key stands a little off the plate; the lit one is pressed in, so its shadow is shorter
            roundPath(t, Rect{kr.x + 0.5, kr.y + 2.5 - 1.2 * on, kr.w + 0.5, kr.h}, 3.5);
            t.setFill(machine::black(0.5));
            t.fillPath();
            t.setLinearFill(0.0, kr.y, 0.0, kr.bottom(), lerpColor(machine::keyTop(), palette::foreground(), 0.07 * hv), machine::keyBottom());
            roundPath(t, kr, 3.0);
            t.fillPath();
            if (on > 0.001)
            {
                roundPath(t, kr, 3.0);
                t.setFill(palette::primaryAlpha(0.16 * on));
                t.fillPath();
            }
            roundPath(t, kr, 3.0);
            t.setStroke(lerpColor(machine::black(0.8), palette::primary(), 0.55 * on), 1.0);
            t.strokePath();
            line(t, kr.x + 3.0, kr.y + 1.0, kr.right() - 3.0, kr.y + 1.0, palette::whiteAlpha(0.16 - 0.08 * on), 1.0);
            // its lamp: a bar set into the top of the key
            const double lw = std::min(12.0, kr.w - 10.0), lx = kr.x + (kr.w - lw) * 0.5, lyy = kr.y + 3.5;
            if (on > 0.001)
            {
                roundPath(t, Rect{lx - 3.0, lyy - 2.5, lw + 6.0, 7.0}, 3.5);
                t.setFill(palette::primaryAlpha(0.3 * on));
                t.fillPath();
            }
            roundPath(t, Rect{lx, lyy, lw, 2.0}, 1.0);
            t.setFill(lerpColor(machine::black(0.7), lerpColor(palette::primary(), palette::foreground(), 0.35), on));
            t.fillPath();
            const Color inkC = lerpColor(machine::ink(0.5), palette::foreground(), on);
            const Rect inner{kr.x + 6.5, kr.y + 8.5, kr.w - 13.0, kr.h - 12.5};
            // a shape where the choice has one — but a slot's off / on are words: "off" is not a filter switched out here
            const bool words = n == 2 && lower(c.spec.choices[0]) == "off" && lower(c.spec.choices[1]) == "on";
            if (words || !drawGlyph(t, c.spec.choices[(size_t)k], inner, lerpColor(machine::ink(0.5), palette::primary(), on)))
            {
                const std::string s = textfit::ellipsize(t, c.spec.choices[(size_t)k], kr.w - 4.0, 9.0, font::sans());
                t.setFill(inkC);
                t.drawText(s, kr.x + (kr.w - t.measureText(s, 9.0, font::sans())) * 0.5, textfit::baseline(kr.y + kr.h * 0.5 + 2.5, 9.0), 9.0, font::sans());
            }
        }
        const Rect first = keyRect(i, 0);
        const std::string chosen = c.choice >= 0 && c.choice < n ? c.spec.choices[(size_t)c.choice] : std::string();
        const std::string label = textfit::ellipsize(t, c.spec.label + " \xC2\xB7 " + chosen, cell.w, 10.0, font::sans());
        t.setFill(machine::ink(0.62 + 0.38 * hv));
        t.drawText(label, cell.x + (cell.w - t.measureText(label, 10.0, font::sans())) * 0.5, first.bottom() + 13.0, 10.0, font::sans());
    }

    void AnalogFace::paintGlass(IRenderTarget &t, const Rect &r) const
    {
        if (neon())
        {
            // one soft reflection across the display, nothing else: the light is the trace's
            t.save();
            t.clipRect(r.x, r.y, r.w, r.h);
            t.setLinearFill(r.x, r.y, r.x + r.w * 0.5, r.y + r.h, neon::glass(0.06), neon::glass(0.0));
            t.beginPath();
            t.moveTo(r.x + r.w * 0.06, r.y); t.lineTo(r.x + r.w * 0.5, r.y); t.lineTo(r.x + r.w * 0.3, r.bottom()); t.lineTo(r.x - r.w * 0.14, r.bottom());
            t.closePath();
            t.fillPath();
            t.restore();
            return;
        }
        // the screen is SET INTO the plate: the bezel's top lip shades it, its bottom lip catches the light, and
        // the glass over it carries one soft reflection
        t.save();
        t.clipRect(r.x, r.y, r.w, r.h);
        t.setLinearFill(0.0, r.y, 0.0, r.y + 9.0, machine::black(0.6), machine::black(0.0));
        t.beginPath(); t.moveTo(r.x, r.y); t.lineTo(r.right(), r.y); t.lineTo(r.right(), r.y + 9.0); t.lineTo(r.x, r.y + 9.0); t.closePath();
        t.fillPath();
        t.setLinearFill(r.x, 0.0, r.x + 6.0, 0.0, machine::black(0.4), machine::black(0.0));
        t.beginPath(); t.moveTo(r.x, r.y); t.lineTo(r.x + 6.0, r.y); t.lineTo(r.x + 6.0, r.bottom()); t.lineTo(r.x, r.bottom()); t.closePath();
        t.fillPath();
        t.setLinearFill(r.x, r.y, r.x + r.w * 0.5, r.y + r.h, palette::whiteAlpha(0.075), palette::whiteAlpha(0.0));
        t.beginPath();
        t.moveTo(r.x + r.w * 0.06, r.y); t.lineTo(r.x + r.w * 0.5, r.y); t.lineTo(r.x + r.w * 0.3, r.bottom()); t.lineTo(r.x - r.w * 0.14, r.bottom());
        t.closePath();
        t.fillPath();
        t.restore();
        line(t, r.x + 2.0, r.y - 0.5, r.right() - 2.0, r.y - 0.5, machine::black(0.7), 1.0);
        line(t, r.x + 2.0, r.bottom() + 0.5, r.right() - 2.0, r.bottom() + 0.5, palette::whiteAlpha(0.13), 1.0);
    }

    void AnalogFace::paintTabs(IRenderTarget &t) const
    {
        // the pages' keys, in the nameplate: the lit one is where the eased light is (it slides from tab to tab)
        const double at = mTabAt.value();
        for (int k = 0; k < pageCount(); ++k)
        {
            const Rect r = tabRect(k);
            if (r.bottom() < 0.0) continue;
            const double on = std::max(0.0, 1.0 - std::fabs(at - k));
            if (neon())
            {
                // R-UI-22: a word a page, the one shown white — and ONE short line of light under the row, sliding
                const std::string name = solaris_strings::upper(mPages[(size_t)k]);
                const double tw = t.measureText(name, 10.0, font::sansSemiBold()) + (double)name.size() * 0.16 * 10.0;
                t.setFill(lerpColor(neon::a(neon::muted(), 0.9), palette::foreground(), on));
                t.drawText(name, r.x + (r.w - tw) * 0.5, textfit::baseline(r.y + r.h * 0.5, 10.0), 10.0, font::sansSemiBold(), 0.16 * 10.0);
                if (k == pageCount() - 1)
                {
                    const Rect first = tabRect(0);
                    const double ux = first.x + at * (first.w + kKeyGap) + first.w * 0.5 - 13.0;
                    t.setLinearFill(ux, 0.0, ux + 26.0, 0.0, neon::magenta(), neon::cyan());
                    roundPath(t, Rect{ux, first.bottom() + 1.0, 26.0, 2.0}, 1.0);
                    t.fillPath();
                }
                continue;
            }
            roundPath(t, Rect{r.x + 0.5, r.y + 2.5 - 1.2 * on, r.w + 0.5, r.h}, 3.5);
            t.setFill(machine::black(0.5));
            t.fillPath();
            t.setLinearFill(0.0, r.y, 0.0, r.bottom(), machine::keyTop(), machine::keyBottom());
            roundPath(t, r, 3.0);
            t.fillPath();
            if (on > 0.001)
            {
                roundPath(t, r, 3.0);
                t.setFill(palette::primaryAlpha(0.2 * on));
                t.fillPath();
            }
            roundPath(t, r, 3.0);
            t.setStroke(lerpColor(machine::black(0.8), palette::primary(), 0.6 * on), 1.0);
            t.strokePath();
            line(t, r.x + 3.0, r.y + 1.0, r.right() - 3.0, r.y + 1.0, palette::whiteAlpha(0.16 - 0.08 * on), 1.0);
            const std::string name = solaris_strings::upper(mPages[(size_t)k]);
            const double tw = t.measureText(name, 9.0, font::sansSemiBold()) + (double)name.size() * 0.14 * 9.0;
            t.setFill(lerpColor(machine::ink(0.55), palette::foreground(), on));
            t.drawText(name, r.x + (r.w - tw) * 0.5, textfit::baseline(r.y + r.h * 0.5, 9.0), 9.0, font::sansSemiBold(), 0.14 * 9.0);
        }
    }

    void AnalogFace::paintSelector(IRenderTarget &t, const Control &c, int i, const Rect &cell) const
    {
        const int n = (int)c.spec.choices.size();
        if (n <= 0) return;
        const double hv = mHover.amount(i), lit = c.lit.value();
        const Rect b = dialRect(i);
        if (neon())
        {
            roundPath(t, b, 8.0);
            t.setFill(neon::display());
            t.fillPath();
            roundPath(t, b, 8.0);
            t.setStroke(lerpColor(neon::a(neon::magenta(), 0.3), neon::cyan(), std::max(lit, i == mDrag ? 1.0 : 0.0)), 1.0);
            t.strokePath();
            for (int dir = -1; dir <= 1; dir += 2)
            {
                const Rect s = stepRect(i, dir);
                const bool can = dir < 0 ? c.choice > 0 : c.choice < n - 1;
                const double cx = s.x + s.w * 0.5, cy = s.y + s.h * 0.5;
                t.setFill(neon::a(neon::text(), can ? 0.55 + 0.4 * hv : 0.15));
                t.beginPath();
                t.moveTo(cx + 3.2 * dir, cy); t.lineTo(cx - 2.4 * dir, cy - 4.0); t.lineTo(cx - 2.4 * dir, cy + 4.0);
                t.closePath();
                t.fillPath();
            }
            const std::string chosen = c.choice >= 0 && c.choice < n ? c.spec.choices[(size_t)c.choice] : std::string();
            const double arrived = std::clamp(1.0 - std::fabs(c.light.value() - c.choice), 0.25, 1.0);
            const std::string text = textfit::ellipsize(t, c.bound ? bindingText(c.spec.formula) : chosen, b.w - 2.0 * kStepW - 4.0, 10.0, font::mono());
            t.setFill(neon::a(neon::cyan(), arrived));
            t.drawText(text, b.x + (b.w - t.measureText(text, 10.0, font::mono())) * 0.5, textfit::baseline(b.y + b.h * 0.5, 10.0), 10.0, font::mono());
            return; // no caption: what it shows says what it is
        }
        // a small display set into the plate, a step either side
        if (lit > 0.001) drawRoundedRect(t, Rect{b.x - 2.0, b.y - 2.0, b.w + 4.0, b.h + 4.0}, 5.0, Paint::stroked(palette::primaryAlpha(0.5 * lit), 1.5));
        roundPath(t, b, 3.0);
        t.setFill(surface::screenBg());
        t.fillPath();
        t.setLinearFill(0.0, b.y, 0.0, b.y + 7.0, machine::black(0.55), machine::black(0.0));
        roundPath(t, Rect{b.x, b.y, b.w, 7.0}, 3.0);
        t.fillPath();
        roundPath(t, b, 3.0);
        t.setStroke(lerpColor(machine::black(0.85), palette::primary(), i == mDrag ? 0.6 : 0.0), 1.0);
        t.strokePath();
        line(t, b.x + 2.0, b.bottom() + 0.5, b.right() - 2.0, b.bottom() + 0.5, palette::whiteAlpha(0.13), 1.0);
        for (int dir = -1; dir <= 1; dir += 2)
        {
            const Rect s = stepRect(i, dir);
            const bool can = dir < 0 ? c.choice > 0 : c.choice < n - 1;
            const double cx = s.x + s.w * 0.5, cy = s.y + s.h * 0.5;
            t.setFill(machine::ink(can ? 0.5 + 0.4 * hv : 0.15));
            t.beginPath();
            t.moveTo(cx + 3.2 * dir, cy); t.lineTo(cx - 2.4 * dir, cy - 4.0); t.lineTo(cx - 2.4 * dir, cy + 4.0);
            t.closePath();
            t.fillPath();
        }
        // what is chosen, in the display's light — arriving as the eased light does (design rule §1)
        const std::string chosen = c.choice >= 0 && c.choice < n ? c.spec.choices[(size_t)c.choice] : std::string();
        const double arrived = std::clamp(1.0 - std::fabs(c.light.value() - c.choice), 0.25, 1.0);
        const std::string text = textfit::ellipsize(t, c.bound ? bindingText(c.spec.formula) : chosen, b.w - 2.0 * kStepW - 4.0, 10.0, font::mono());
        t.setFill(palette::primaryAlpha(arrived));
        t.drawText(text, b.x + (b.w - t.measureText(text, 10.0, font::mono())) * 0.5, textfit::baseline(b.y + b.h * 0.5, 10.0), 10.0, font::mono());
        const std::string label = textfit::ellipsize(t, c.spec.label, cell.w, 10.0, font::sans());
        t.setFill(machine::ink(0.62 + 0.38 * hv));
        t.drawText(label, cell.x + (cell.w - t.measureText(label, 10.0, font::sans())) * 0.5, b.bottom() + 13.0, 10.0, font::sans());
    }

    void AnalogFace::paintPower(IRenderTarget &t, const Control &c, int i, const Rect &cell) const
    {
        if (neon())
        {
            // the lamp before the module's name IS its switch: lit while it is on, a ring while it is off
            const double on = std::clamp(c.light.value(), 0.0, 1.0), hv = mHover.amount(i);
            const double lx = cell.x + 7.75, ly = cell.y + cell.h * 0.5;
            if (on > 0.001)
            {
                t.setRadialFill(lx, ly, 8.0, neon::a(neon::magenta(), 0.55 * on), neon::a(neon::magenta(), 0.0));
                discPath(t, lx, ly, 8.0);
                t.fillPath();
            }
            discPath(t, lx, ly, 3.4);
            t.setFill(lerpColor(neon::glass(0.08 + 0.1 * hv), neon::magenta(), on));
            t.fillPath();
            drawCircle(t, lx, ly, 3.4, Paint::stroked(lerpColor(neon::a(neon::muted(), 0.9), neon::magenta(), on), 1.0));
            return;
        }
        // the module's own switch: a small key in its title whose lamp is the module's state
        const double on = std::clamp(c.light.value(), 0.0, 1.0), hv = mHover.amount(i);
        roundPath(t, Rect{cell.x + 0.5, cell.y + 2.0 - on, cell.w + 0.5, cell.h}, 3.5);
        t.setFill(machine::black(0.5));
        t.fillPath();
        t.setLinearFill(0.0, cell.y, 0.0, cell.bottom(), lerpColor(machine::keyTop(), palette::foreground(), 0.07 * hv), machine::keyBottom());
        roundPath(t, cell, 3.0);
        t.fillPath();
        roundPath(t, cell, 3.0);
        t.setStroke(lerpColor(machine::black(0.8), palette::primary(), 0.55 * on), 1.0);
        t.strokePath();
        const double lx = cell.w < kPowerW ? cell.x + cell.w * 0.5 : cell.x + 7.5, ly = cell.y + cell.h * 0.5;
        if (on > 0.001)
        {
            t.setRadialFill(lx, ly, 7.0, palette::primaryAlpha(0.6 * on), palette::primaryAlpha(0.0));
            discPath(t, lx, ly, 7.0);
            t.fillPath();
        }
        discPath(t, lx, ly, 2.4);
        t.setFill(lerpColor(machine::black(0.75), lerpColor(palette::primary(), palette::foreground(), 0.35), on));
        t.fillPath();
        if (cell.w < kPowerW) return; // the lamp alone
        const std::string word = solaris_strings::upper(c.spec.choices[(size_t)c.choice]);
        t.setFill(lerpColor(machine::ink(0.5), palette::foreground(), on));
        t.drawText(word, cell.x + 13.5, textfit::baseline(ly, 8.0), 8.0, font::sansSemiBold(), 0.08 * 8.0);
    }
}
}
