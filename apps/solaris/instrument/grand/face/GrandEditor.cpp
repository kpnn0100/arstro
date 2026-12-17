#include "GrandEditor.h"
#include "../../../../interstellar/app/widgets/TextFit.h"
#include "device/Device.h" // the parameters' ranges and tapers: the device's own
#include <algorithm>
#include <cmath>
#include <cstdint>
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
        // the plan: keys at x ≈ 0, the tail at x ≈ 890; the bass side at y = 22, the treble at y = 394 — seen from
        // the player, the far end 1 / (1 + D) the size of the near
        constexpr double kD = 1.9, kCx = 470.0, kYNear = 414.0, kRise = 330.0, kSpan = 884.0;
        constexpr double kPlanX = 900.0, kPlanY0 = 22.0, kPlanY = 372.0;
        constexpr double kStringsX = 92.0, kWall = 30.0, kBridgeAt = 0.955;
        constexpr double kTurnPx = 170.0;      // a drag this far is a value's whole range (Shift: 5× finer)
        constexpr double kSendMs = 33.0;       // a held control's `set`: at most one a frame
        constexpr double kSheetMs = 320.0;
        constexpr double kMicLow = 40.0, kMicRise = 150.0, kMicTop = 0.5; // a stand's height on the plan; the parameter's top, m
        constexpr double kDialW = 62.0, kDialGap = 38.0, kDialTop = 466.0, kDialR = 19.0;
        constexpr double kArcFrom = 0.75 * kPi, kArcTo = 2.25 * kPi;
        constexpr double kSheetPad = 28.0, kSheetTop = 58.0, kRowH = 18.0, kGroupGap = 16.0, kGroupHead = 17.0;
        enum { kHoverDial = 0, kHoverDetails = 8, kHoverMic = 10, kHoverRow = 20 };

        struct Dial { const char *param, *label; };
        const Dial kDialsOf[GrandEditor::kDials] = {{"hammer.hardness", N_("Tone")}, {"dynamics", N_("Dynamics")}, {"string.sustain", N_("Sustain")},
                                                    {"board.resonance", N_("Resonance")}, {"pedal.sustain", N_("Pedal")}, {"volume", N_("Volume")}};
        struct Row { const char *param, *label; };
        struct Group { const char *label; int column; std::vector<Row> rows; };
        const std::vector<Group> &groups()
        {
            static const std::vector<Group> g = {
                {N_("Hammer"), 0, {{"hammer.hardness", N_("Hardness")}, {"hammer.mass", N_("Mass")}, {"hammer.felt", N_("Felt loss")}, {"hammer.strike", N_("Strike point")}, {"hammer.knock", N_("Knock")}}},
                {N_("Strings"), 0, {{"string.stiffness", N_("Stiffness")}, {"string.stretch", N_("Stretch")}, {"string.unison", N_("Unison")}, {"string.sustain", N_("Sustain")}, {"string.damping", N_("High loss")}, {"string.bloom", N_("Bloom")}}},
                {N_("Soundboard"), 1, {{"board.impedance", N_("Impedance")}, {"board.ring", N_("Ring")}, {"board.resonance", N_("Sympathetic")}, {"board.width", N_("Width")}}},
                {N_("Pedals"), 1, {{"pedal.sustain", N_("Sustain pedal")}, {"pedal.soft", N_("Una corda")}, {"pedal.damper", N_("Damper time")}}},
                {N_("Instrument"), 1, {{"volume", N_("Volume")}, {"tune", N_("Tuning")}, {"dynamics", N_("Dynamics")}}},
                {N_("Microphones"), 1, {{"mic.height", N_("Height")}, {"mic.lalong", N_("Left along")}, {"mic.lacross", N_("Left across")}, {"mic.ralong", N_("Right along")}, {"mic.racross", N_("Right across")}}}};
            return g;
        }
        const char *const kMicAlong[2] = {"mic.lalong", "mic.ralong"};
        const char *const kMicAcross[2] = {"mic.lacross", "mic.racross"};

        struct P3 { double x, y, s; };
        P3 pj(double x, double y, double h = 0.0)
        {
            const double s = 1.0 / (1.0 + x / kPlanX * kD);
            return P3{kCx + ((y - kPlanY0) / kPlanY - 0.5) * kSpan * s, kYNear - kRise * (1.0 - s) / (1.0 - 1.0 / (1.0 + kD)) - h * s, s};
        }
        void unpj(double X, double Y, double &x, double &y)
        {
            const double s = std::max(0.05, 1.0 - (kYNear - Y) / kRise * (1.0 - 1.0 / (1.0 + kD)));
            x = (1.0 / s - 1.0) / kD * kPlanX;
            y = ((X - kCx) / (kSpan * s) + 0.5) * kPlanY + kPlanY0;
        }
        double keyY(int k) { return 46.0 + (k - 21) / 87.0 * 318.0; }
        bool black(int k) { const int m = k % 12; return m == 1 || m == 3 || m == 6 || m == 8 || m == 10; }
        int stringsOf(int k) { return k <= 28 ? 1 : k <= 40 ? 2 : 3; }

        struct Str { double x0, y0, x1, y1; };
        const std::array<Str, GrandEditor::kKeys> &geo()
        {
            static const std::array<Str, GrandEditor::kKeys> g = [] {
                std::array<Str, GrandEditor::kKeys> a{};
                for (int k = 21; k <= 108; ++k)
                {
                    const double y0 = keyY(k);
                    double L, y1;
                    if (k <= 40) { const double u = (k - 21) / 19.0; L = 730.0 - u * 150.0; y1 = y0 + 84.0; } // the bass strings cross over
                    else { const double u = (k - 41) / 67.0; L = 690.0 * (0.075 + 0.925 * std::pow(1.0 - u, 1.85)); y1 = y0 - (1.0 - u) * 22.0; }
                    a[(size_t)(k - 21)] = Str{kStringsX, y0, kStringsX + std::sqrt(std::max(1.0, L * L - (y1 - y0) * (y1 - y0))), y1};
                }
                return a;
            }();
            return g;
        }
        /** The case's inner edge on the plan: the straight bass side, the tail, the treble side's curve. */
        const std::vector<Point> &rim()
        {
            static const std::vector<Point> r = [] {
                std::vector<Point> p{Point{10, 22}};
                auto cub = [&](Point a, Point b, Point c, Point d) {
                    for (int i = 1; i <= 16; ++i)
                    {
                        const double u = i / 16.0, m = 1.0 - u;
                        p.push_back(Point{m * m * m * a.x + 3 * m * m * u * b.x + 3 * m * u * u * c.x + u * u * u * d.x,
                                          m * m * m * a.y + 3 * m * m * u * b.y + 3 * m * u * u * c.y + u * u * u * d.y});
                    }
                };
                for (int i = 1; i <= 10; ++i) p.push_back(Point{10.0 + 790.0 * i / 10.0, 22});
                cub({800, 22}, {860, 22}, {886, 60}, {886, 112});
                cub({886, 112}, {886, 214}, {820, 262}, {700, 270});
                cub({700, 270}, {560, 280}, {470, 316}, {400, 356});
                cub({400, 356}, {360, 380}, {320, 394}, {250, 394});
                for (int i = 1; i <= 6; ++i) p.push_back(Point{250.0 - 240.0 * i / 6.0, 394});
                return p;
            }();
            return r;
        }
        /** Where each key is drawn on the plan: its middle across the keyboard (white keys evenly, black between). */
        const std::array<double, GrandEditor::kKeys> &keyMid()
        {
            static const std::array<double, GrandEditor::kKeys> a = [] {
                std::array<double, GrandEditor::kKeys> m{};
                int wi = 0;
                for (int k = 21; k <= 108; ++k)
                {
                    const double y = 46.0 + wi * (318.0 / 51.4);
                    if (black(k)) m[(size_t)(k - 21)] = y - 3.0;
                    else { m[(size_t)(k - 21)] = y; ++wi; }
                }
                return m;
            }();
            return a;
        }

        Color fade(Color c, double a) { c.a *= a; return c; }
        void text(IRenderTarget &t, const std::string &s, double x, double cy, double px, const char *font, const Color &c, double track = 0.0)
        {
            t.setFill(c);
            t.drawText(s, x, textfit::baseline(cy, px), px, font, track);
        }
        std::string upper(const std::string &s)
        {
            std::string up = s;
            for (char &ch : up) ch = (char)std::toupper((unsigned char)ch);
            return up;
        }
        /** Small capitals, tracked; `align` 0 from x, 1 centred on it, 2 ending at it. */
        void caps(IRenderTarget &t, const std::string &s, double x, double cy, double px, const Color &c, int align = 0)
        {
            const std::string up = upper(s);
            const double track = 0.16 * px, w = t.measureText(up, px, font::sansSemiBold(), track) - track;
            text(t, up, align == 1 ? x - 0.5 * w : align == 2 ? x - w : x, cy, px, font::sansSemiBold(), c, track);
        }
        std::string number(double v)
        {
            char s[32];
            const double a = std::fabs(v);
            std::snprintf(s, sizeof s, a >= 100.0 ? "%.0f" : a >= 10.0 ? "%.1f" : "%.2f", a);
            return (v < 0.0 && std::string(s) != "0.00" ? std::string("\xE2\x88\x92") : std::string()) + s;
        }
        void quad(IRenderTarget &t, const P3 &a, const P3 &b, const P3 &c, const P3 &d)
        {
            t.moveTo(a.x, a.y); t.lineTo(b.x, b.y); t.lineTo(c.x, c.y); t.lineTo(d.x, d.y); t.closePath();
        }
        void box(IRenderTarget &t, double cx, double cy, double w, double h)
        {
            t.moveTo(cx - 0.5 * w, cy - 0.5 * h); t.lineTo(cx + 0.5 * w, cy - 0.5 * h); t.lineTo(cx + 0.5 * w, cy + 0.5 * h); t.lineTo(cx - 0.5 * w, cy + 0.5 * h); t.closePath();
        }
        bool bit(double low, double high, int key)
        {
            const int k = key - GrandEditor::kLowKey;
            return ((((uint64_t)(k < 44 ? low : high)) >> (k % 44)) & 1) != 0;
        }
        const int kRelatives[10] = {12, 19, 24, 28, 31, -12, -19, -24, 7, -7}; // the strings a string's partials are also partials of
        const char *const kNotes[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    }

    const char *GrandEditor::dialParam(int d) { return kDialsOf[std::clamp(d, 0, kDials - 1)].param; }

    GrandEditor::GrandEditor(GrandAccess &access) : mAccess(access)
    {
        width.set(kWidth);
        height.set(kHeight);
        if (const DeviceType *t = DeviceRegistry::find("grand"))
            for (const auto &p : t->params) mShown[p.name];
        mSince.fill(-1e12);
        mLit.fill(0.0);
        mAnswer.fill(0.0);
        mOn.fill(false);
        layout();
    }

    const ParamSpec *GrandEditor::spec(const std::string &param) const
    {
        static const DeviceType *t = DeviceRegistry::find("grand");
        if (!t) return nullptr;
        const int i = t->paramIndex(param);
        return i >= 0 ? &t->params[(size_t)i] : nullptr;
    }
    double GrandEditor::norm(const std::string &param, double v) const
    {
        const ParamSpec *s = spec(param);
        return s ? normalizedFromValue(*s, v) : 0.0;
    }
    double GrandEditor::denorm(const std::string &param, double n) const
    {
        const ParamSpec *s = spec(param);
        return s ? valueFromNormalized(*s, std::clamp(n, 0.0, 1.0)) : 0.0;
    }
    double GrandEditor::val(const std::string &param) const
    {
        const auto h = mHand.find(param);
        if (h != mHand.end()) return h->second;
        const auto it = mShown.find(param);
        return it == mShown.end() || !it->second.placed ? mAccess.value(param) : it->second.v.value();
    }
    double GrandEditor::shown(const std::string &param) const { return val(param); }

    // ── the instrument's laws, simplified (dsp/README.md) — what the picture draws where the engine is not heard ──
    double GrandEditor::strikeAt(int key) const
    {
        return std::clamp((key <= 60 ? 0.125 : 0.125 - 0.055 * (key - 60) / 48.0) * val("hammer.strike"), 0.03, 0.3);
    }
    double GrandEditor::law(int key, double sec) const
    {
        if (sec < 0.0 || sec > 30.0) return 0.0;
        const bool unison = stringsOf(key) > 1;
        const double prompt = 28.0 * std::pow(2.0, (key - 60) / 30.0) / std::max(0.05, val("board.impedance")) * (unison ? 1.0 : 0.35); // dB/s
        const double after = std::clamp(2.2 * std::pow(2.0, (key - 60) / 18.0) / std::max(0.05, val("string.sustain")), 0.2, 40.0);
        const double knee = -(14.0 - 4.5 * val("string.bloom")) - (unison ? 0.0 : 30.0); // where the aftersound takes over, dB
        const double beat = unison ? 0.35 * val("string.unison") : 0.0;                    // Hz
        const double a = std::pow(10.0, -prompt * sec / 20.0);
        const double b = std::pow(10.0, (knee - after * sec) / 20.0) * (1.0 + 0.5 * std::sin(2.0 * kPi * beat * sec));
        return std::clamp(a + std::max(0.0, b), 0.0, 1.0);
    }
    double GrandEditor::damperLift() const
    {
        const double up = val("pedal.sustain");
        return up > 0.3 ? std::min(1.0, (up - 0.3) / 0.7) : 0.0;
    }
    double GrandEditor::stringLit(int key) const { return key >= kLowKey && key <= kHighKey ? mLit[(size_t)(key - kLowKey)] : 0.0; }
    double GrandEditor::stringAnswers(int key) const { return key >= kLowKey && key <= kHighKey ? mAnswer[(size_t)(key - kLowKey)] : 0.0; }
    bool GrandEditor::animating() const
    {
        if (mNow - mStruckMs < 6000.0 || mSheet.isAnimating() || !mQueued.empty()) return true;
        for (int i = 0; i < kKeys; ++i)
            if (mLit[(size_t)i] > 0.004 || mAnswer[(size_t)i] > 0.004) return true;
        return false;
    }
    std::string GrandEditor::readout() const
    {
        char s[96];
        const double hz = val("tune") * std::pow(2.0, (mKey - 69) / 12.0);
        const int n = stringsOf(mKey);
        std::string out = std::string(kNotes[mKey % 12]) + std::to_string(mKey / 12 - 1);
        std::snprintf(s, sizeof s, " \xC2\xB7 %.1f Hz \xC2\xB7 %d ", hz, n);
        out += s;
        out += n > 1 ? tr(N_("strings")) : tr(N_("string"));
        if (mLive && mStrikes > 0.0 && mContact > 0.0)
        {
            std::snprintf(s, sizeof s, " \xC2\xB7 %.1f ms \xC2\xB7 %.0f N", mContact, mForce); // the engine's last blow
            out += s;
        }
        return out;
    }

    // ── geometry ──
    Rect GrandEditor::dialRect(int d) const
    {
        const double total = kDials * kDialW + (kDials - 1) * kDialGap;
        return Rect{std::floor(0.5 * (kWidth - total)) + d * (kDialW + kDialGap), kDialTop, kDialW, 58.0};
    }
    Rect GrandEditor::detailsRect() const { return Rect{kWidth - kSheetPad - 64.0, 16.0, 64.0, 26.0}; }
    Rect GrandEditor::sheetRect() const { return Rect{kWidth - kSheetW * mSheet.value(), 0.0, kSheetW, kHeight}; }
    Rect GrandEditor::rowRect(const std::string &param) const
    {
        for (const Hit &h : mSheetHits)
            if (h.kind == Kind::Row && h.param == param) return h.r;
        return Rect{};
    }
    Point GrandEditor::micPoint(int m) const
    {
        m = std::clamp(m, 0, 1);
        const double h = kMicLow + std::clamp(val("mic.height") / kMicTop, 0.0, 1.0) * kMicRise;
        const P3 p = pj(val(kMicAlong[m]) * kPlanX, val(kMicAcross[m]) * kPlanY + kPlanY0, h);
        return Point{p.x, p.y};
    }
    Point GrandEditor::keyPoint(int key) const
    {
        key = std::clamp(key, kLowKey, kHighKey);
        const P3 p = pj(black(key) ? 22.0 : 6.0, keyMid()[(size_t)(key - kLowKey)], black(key) ? 4.0 : 0.0);
        return Point{p.x, p.y};
    }
    Point GrandEditor::hammerPoint(int key) const
    {
        key = std::clamp(key, kLowKey, kHighKey);
        const Str &s = geo()[(size_t)(key - kLowKey)];
        const double b = strikeAt(key);
        const P3 p = pj(s.x0 + (s.x1 - s.x0) * b, s.y0 + (s.y1 - s.y0) * b + val("pedal.soft") * 1.8, 4.0);
        return Point{p.x, p.y};
    }

    void GrandEditor::layout()
    {
        mPage.clear();
        mSheetHits.clear();
        Hit d;
        d.kind = Kind::Details; d.r = detailsRect();
        mPage.push_back(d);
        for (int i = 0; i < kDials; ++i)
        {
            Hit h;
            h.kind = Kind::Dial; h.r = dialRect(i); h.param = kDialsOf[i].param; h.index = i;
            mPage.push_back(h);
        }
        for (int m = 0; m < 2; ++m)
        {
            const Point p = micPoint(m);
            Hit h;
            h.kind = Kind::Mic; h.r = Rect{p.x - 13.0, p.y - 13.0, 26.0, 26.0}; h.param = kMicAlong[m]; h.index = m;
            mPage.push_back(h);
        }
        // the sheet: two columns of groups, where the sheet is now
        const Rect sh = sheetRect();
        const double colW = (kSheetW - 2.0 * kSheetPad - kSheetPad) * 0.5;
        double y[2] = {kSheetTop, kSheetTop};
        int n = 0;
        for (const Group &g : groups())
        {
            const double x = sh.x + kSheetPad + g.column * (colW + kSheetPad);
            double &at = y[g.column];
            at += kGroupHead;
            for (const Row &r : g.rows)
            {
                Hit h;
                h.kind = Kind::Row; h.r = Rect{x, at, colW, kRowH}; h.param = r.param; h.index = n++;
                mSheetHits.push_back(h);
                at += kRowH;
            }
            at += kGroupGap;
        }
    }
    GrandEditor::Hit GrandEditor::hitAt(const Point &p) const
    {
        if (detailsRect().contains(p)) return mPage.front(); // over the sheet too
        if (mSheet.value() > 0.01 && p.x >= sheetRect().x)
        {
            for (const Hit &h : mSheetHits)
                if (h.r.contains(p)) return h;
            return Hit{}; // the sheet takes what is under it
        }
        for (const Hit &h : mPage)
            if (h.kind == Kind::Mic && std::hypot(h.r.x + 13.0 - p.x, h.r.y + 13.0 - p.y) < 13.0) return h;
        for (const Hit &h : mPage)
            if (h.kind == Kind::Dial && h.r.contains(p)) return h;
        // a key: the black ones lie over the white
        double x = 0.0, y = 0.0;
        unpj(p.x, p.y + 4.0, x, y); // a black key's top is 4 above the plan
        for (int pass = 0; pass < 2; ++pass)
        {
            if (pass == 1) unpj(p.x, p.y, x, y);
            for (int k = kLowKey; k <= kHighKey; ++k)
            {
                if (black(k) != (pass == 0)) continue;
                const double m = keyMid()[(size_t)(k - kLowKey)];
                const bool in = pass == 0 ? (x >= -6.0 && x <= 44.0 && std::fabs(y - m) <= 1.9) : (x >= -22.0 && x <= 44.0 && std::fabs(y - m) <= 3.1);
                if (!in) continue;
                Hit h;
                h.kind = Kind::Key; h.index = k;
                h.r = Rect{x, y, 0, 0}; // where on the key, on the plan: nearer its front edge is a harder blow
                return h;
            }
        }
        return Hit{};
    }

    // ── edits: the hand's value is drawn at once; its `set` goes out at most once a frame ──
    void GrandEditor::edit(const std::string &param, double v)
    {
        if (v == val(param)) return;
        mHand[param] = v;
        mQueued[param] = v;
    }
    void GrandEditor::edit2(const std::string &a, double va, const std::string &b, double vb)
    {
        if (va == val(a) && vb == val(b)) return;
        mHand[a] = va; mHand[b] = vb;
        mQueued[a] = va; mQueued[b] = vb;
    }
    void GrandEditor::flush()
    {
        if (mQueued.empty()) return;
        std::vector<std::pair<std::string, double>> v(mQueued.begin(), mQueued.end());
        mQueued.clear();
        mSentMs = mNow;
        mAccess.set(v);
    }
    void GrandEditor::strike(int key, int velocity, bool local)
    {
        mKey = std::clamp(key, kLowKey, kHighKey);
        mStruckMs = mNow;
        mLetGoMs = -1e12;
        mLocal = local;
        if (local) mAccess.note(mKey, std::clamp(velocity, 1, 127));
    }

    // ── state ──
    void GrandEditor::advance(double nowMs)
    {
        Segment::advance(nowMs);
        const double dt = mPrev < 0.0 ? 0.0 : std::clamp(nowMs - mPrev, 0.0, 100.0);
        mPrev = mNow = nowMs;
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
        mSheet.update(nowMs);
        mHover.advance(nowMs);
        if (!mQueued.empty() && nowMs - mSentMs >= kSendMs) flush();

        // what the engine says: a blow, the strings that ring, the strings that answer
        double strikes = 0.0, key = 0.0, sl = 0.0, sh = 0.0, al = 0.0, ah = 0.0;
        mLive = mAccess.reading("strikes", strikes) && mAccess.reading("key", key) && mAccess.reading("sounding.low", sl) &&
                mAccess.reading("sounding.high", sh) && mAccess.reading("answering.low", al) && mAccess.reading("answering.high", ah);
        if (mLive)
        {
            mAccess.reading("contact", mContact);
            mAccess.reading("force", mForce);
            if (mStrikes >= 0.0 && strikes > mStrikes && key >= kLowKey && key <= kHighKey && !(mLocal && (int)key == mKey && nowMs - mStruckMs < 400.0))
                strike((int)key, 0, false);
            mStrikes = strikes;
        }
        else { mStrikes = -1.0; sl = sh = al = ah = 0.0; }
        const bool heard = sl != 0.0 || sh != 0.0;

        // each string: how brightly it burns, how brightly it answers — eased, never stepped
        const double el = (nowMs - mStruckMs) / 1000.0, lift = damperLift();
        double local = 0.0;
        if (mLocal)
        {
            local = law(mKey, el);
            if (mLetGoMs > -1e11 && lift < 0.5 && mKey <= 88) local *= std::exp(-(nowMs - mLetGoMs) / 90.0); // its damper falls
            if (local < 0.01) local = 0.0;
        }
        const double struck = mLocal ? local : law(mKey, el);
        for (int k = kLowKey; k <= kHighKey; ++k)
        {
            const size_t i = (size_t)(k - kLowKey);
            const bool on = bit(sl, sh, k);
            if (on && !mOn[i]) mSince[i] = k == mKey && nowMs - mStruckMs < 400.0 ? mStruckMs : nowMs;
            mOn[i] = on;
            double want = on ? std::max(0.14, law(k, (nowMs - mSince[i]) / 1000.0)) : 0.0;
            if (k == mKey) want = std::max(want, local);
            mLit[i] += (want - mLit[i]) * (1.0 - std::exp(-dt / (want > mLit[i] ? 25.0 : 140.0)));
            double ans = 0.0;
            if (heard) ans = bit(al, ah, k) ? std::clamp(0.15 + 0.35 * val("board.resonance"), 0.0, 1.0) : 0.0;
            else if (struck > 0.0 && k != mKey && (lift > 0.0 || k > 88))
                for (int r : kRelatives)
                    if (k - mKey == r) ans = std::min(1.0, val("board.resonance") * struck * std::min(1.0, el * 3.0));
            mAnswer[i] += (ans - mAnswer[i]) * (1.0 - std::exp(-dt / 90.0));
        }
        layout();
    }

    // ── gestures ──
    bool GrandEditor::handleGesture(const Gesture &g, const Point &local)
    {
        switch (g.type)
        {
        case Gesture::Type::Move:
        {
            const Hit h = hitAt(local);
            mHover.setHovered(h.kind == Kind::Dial ? kHoverDial + h.index : h.kind == Kind::Details ? kHoverDetails : h.kind == Kind::Mic ? kHoverMic + h.index
                              : h.kind == Kind::Row ? kHoverRow + h.index : -1);
            return true;
        }
        case Gesture::Type::Down:
        {
            mHeld = Hit{};
            mLast = local;
            if (g.button != PointerButton::Left) return true; // the right button is the menu, never a drag
            const Hit h = hitAt(local);
            if (h.kind == Kind::Dial || h.kind == Kind::Row) { mHeld = h; mPressNorm = norm(h.param, val(h.param)); }
            else if (h.kind == Kind::Mic)
            {
                mHeld = h;
                const P3 foot = pj(val(kMicAlong[h.index]) * kPlanX, val(kMicAcross[h.index]) * kPlanY + kPlanY0);
                mMicDy = foot.y - micPoint(h.index).y; // the stand is held by its head and stood by its foot
            }
            else if (h.kind == Kind::Key)
            {
                mDownKey = h.index;
                strike(h.index, (int)std::lround(127.0 - (h.r.x + 22.0) / 66.0 * 80.0), true);
            }
            return true;
        }
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
        {
            const double fine = g.shift ? 0.2 : 1.0, dx = local.x - mLast.x, dy = local.y - mLast.y;
            mLast = local;
            if (mHeld.kind == Kind::Dial || mHeld.kind == Kind::Row)
            {
                mPressNorm = std::clamp(mPressNorm + fine * (mHeld.kind == Kind::Dial ? -dy : dx) / kTurnPx, 0.0, 1.0);
                edit(mHeld.param, denorm(mHeld.param, mPressNorm));
            }
            else if (mHeld.kind == Kind::Mic)
            {
                double x = 0.0, y = 0.0;
                unpj(local.x, local.y + mMicDy, x, y);
                edit2(kMicAlong[mHeld.index], std::clamp(x / kPlanX, 0.14, 0.92), kMicAcross[mHeld.index], std::clamp((y - kPlanY0) / kPlanY, 0.06, 0.94));
            }
            return true;
        }
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            flush();
            mHeld = Hit{};
            mHand.clear();
            if (mDownKey >= 0)
            {
                mAccess.note(mDownKey, 0);
                mLetGoMs = mNow;
                mDownKey = -1;
            }
            return true;
        case Gesture::Type::Click:
        {
            if (hitAt(local).kind != Kind::Details) return true;
            mSheetOpen = !mSheetOpen;
            mSheet.animateTo(mSheetOpen ? 1.0 : 0.0, kSheetMs, Easing::EaseOutCubic, mNow);
            return true;
        }
        case Gesture::Type::DoubleClick:
        {
            const Hit h = hitAt(local);
            if (h.kind == Kind::Dial || h.kind == Kind::Row)
            {
                if (const ParamSpec *s = spec(h.param)) mAccess.set({{h.param, s->def}}); // its default
            }
            else if (h.kind == Kind::Mic)
            {
                const ParamSpec *a = spec(kMicAlong[h.index]), *c = spec(kMicAcross[h.index]);
                if (a && c) mAccess.set({{kMicAlong[h.index], a->def}, {kMicAcross[h.index], c->def}});
            }
            return true;
        }
        case Gesture::Type::RightClick:
        {
            const Hit h = hitAt(local);
            if (h.kind == Kind::Dial || h.kind == Kind::Row || h.kind == Kind::Mic) mAccess.menu(h.param, g.pos);
            return true;
        }
        default:
            return Segment::handleGesture(g, local);
        }
    }

    // ── painting ──
    void GrandEditor::paintPiano(IRenderTarget &t) const
    {
        const auto &G = geo();
        const auto &R = rim();
        const std::string &hot = mHeld.param;
        const bool hotHammer = mHeld.kind != Kind::None && mHeld.kind != Kind::Mic && (hot.rfind("hammer", 0) == 0 || hot == "pedal.soft");
        const bool hotDamper = mHeld.kind != Kind::None && (hot == "pedal.sustain" || hot == "pedal.damper");
        const bool hotBridge = mHeld.kind != Kind::None && hot == "board.impedance";
        const double el = std::max(0.0, (mNow - mStruckMs) / 1000.0);
        auto rimPath = [&](double h) {
            t.beginPath();
            for (size_t i = 0; i < R.size(); ++i)
            {
                const P3 p = pj(R[i].x, R[i].y, h);
                if (i == 0) t.moveTo(p.x, p.y);
                else t.lineTo(p.x, p.y);
            }
            t.closePath();
        };
        // the floor of the case
        rimPath(0.0);
        t.setLinearFill(0.0, 90.0, 0.0, 440.0, grand::floorFar(), grand::floorNear());
        t.fillPath();
        // the rim's inner wall, and its edge
        for (size_t i = 0; i + 1 < R.size(); ++i)
        {
            const Point a = R[i], b = R[i + 1];
            const Color c = grand::wall(std::clamp(0.5 + (b.x - a.x) / 80.0 * 0.5, 0.0, 1.0));
            t.beginPath();
            quad(t, pj(a.x, a.y), pj(b.x, b.y), pj(b.x, b.y, kWall), pj(a.x, a.y, kWall));
            t.setFill(c);
            t.fillPath();
            t.setStroke(c, 0.6);
            t.strokePath();
        }
        t.beginPath();
        for (size_t i = 0; i < R.size(); ++i)
        {
            const P3 p = pj(R[i].x, R[i].y, kWall);
            if (i == 0) t.moveTo(p.x, p.y);
            else t.lineTo(p.x, p.y);
        }
        t.setStroke(palette::whiteAlpha(0.30), 0.9);
        t.strokePath();
        // the bridges
        for (int part = 0; part < 2; ++part)
        {
            const int a = part == 0 ? 41 : 21, b = part == 0 ? 108 : 40;
            t.beginPath();
            for (int k = a; k <= b; ++k)
            {
                const Str &s = G[(size_t)(k - 21)];
                const P3 p = pj(s.x0 + (s.x1 - s.x0) * kBridgeAt, s.y0 + (s.y1 - s.y0) * kBridgeAt, 3.0);
                if (k == a) t.moveTo(p.x, p.y);
                else t.lineTo(p.x, p.y);
            }
            t.setStroke(hotBridge ? palette::primary() : palette::whiteAlpha(0.22), 1.0);
            t.strokePath();
        }
        // the strings at rest: a haze of light, then each a hair — fading into the distance
        auto strings = [&](int a, int b) {
            t.beginPath();
            for (int k = a; k <= b; ++k)
            {
                const Str &s = G[(size_t)(k - 21)];
                const P3 p = pj(s.x0, s.y0, 6.0), q = pj(s.x1, s.y1, 6.0);
                t.moveTo(p.x, p.y);
                t.lineTo(q.x, q.y);
            }
        };
        strings(21, 108);
        t.setStroke(palette::whiteAlpha(0.03), 11.0);
        t.strokePath();
        t.setStroke(palette::whiteAlpha(0.045), 6.0);
        t.strokePath();
        t.setStroke(palette::whiteAlpha(0.07), 2.6);
        t.strokePath();
        strings(41, 108);
        t.setStroke(palette::whiteAlpha(0.62), 0.7);
        t.strokePath();
        strings(21, 40);
        t.setStroke(palette::whiteAlpha(0.74), 1.05);
        t.strokePath();
        t.save();
        rimPath(0.0);
        t.clipPath();
        t.beginPath();
        box(t, 0.5 * kWidth, 0.5 * kHeight, kWidth, kHeight);
        t.setLinearFill(0.0, kYNear - kRise, 0.0, 300.0, fade(grand::stage(), 0.5), fade(grand::stage(), 0.0));
        t.fillPath();
        // the sound in the board: rings from where the struck string meets the bridge
        {
            const Str &s = G[(size_t)(mKey - 21)];
            const double cx = s.x0 + (s.x1 - s.x0) * kBridgeAt, cy = s.y0 + (s.y1 - s.y0) * kBridgeAt;
            const double amp = std::max(mLit[(size_t)(mKey - 21)], mLocal ? 0.0 : law(mKey, el));
            const double life = el < 25.0 ? std::max(amp, std::exp(-el * 1.6 / std::max(0.05, val("board.ring")))) / std::sqrt(std::max(0.05, val("board.impedance"))) : 0.0;
            if (life > 0.01)
            {
                const P3 c = pj(cx, cy);
                t.beginPath();
                box(t, 0.5 * kWidth, 0.5 * kHeight, kWidth, kHeight);
                t.setRadialFill(c.x, c.y, 260.0 * c.s + 60.0, grand::glow(std::min(1.0, 0.26 * life)), grand::glow(0.0));
                t.fillPath();
                for (int i = 0; i < 7; ++i)
                {
                    const double r = std::fmod(el * 150.0 + i * 86.0, 602.0), a = life * std::pow(1.0 - r / 602.0, 1.6) * 0.55;
                    if (a < 0.01) continue;
                    t.beginPath();
                    for (int j = 0; j <= 64; ++j)
                    {
                        const double w = j / 64.0 * 2.0 * kPi;
                        const P3 p = pj(cx + std::cos(w) * r * 1.25, cy + std::sin(w) * r * 0.62);
                        if (j == 0) t.moveTo(p.x, p.y);
                        else t.lineTo(p.x, p.y);
                    }
                    t.setStroke(grand::glow(std::min(1.0, a)), 1.1);
                    t.strokePath();
                }
            }
        }
        t.restore();
        // the strings that answer, then the strings that burn: each shaking as far as it sounds
        auto shaken = [&](int k, double wob) {
            const Str &s = G[(size_t)(k - 21)];
            t.beginPath();
            for (int i = 0; i <= 18; ++i)
            {
                const double q = i / 18.0;
                const P3 p = pj(s.x0 + (s.x1 - s.x0) * q, s.y0 + (s.y1 - s.y0) * q, 6.0 + std::sin(q * kPi) * std::sin(mNow * 0.043 + k) * wob);
                if (i == 0) t.moveTo(p.x, p.y);
                else t.lineTo(p.x, p.y);
            }
        };
        for (int k = kLowKey; k <= kHighKey; ++k)
        {
            const double a = mAnswer[(size_t)(k - 21)];
            if (a < 0.01 || mLit[(size_t)(k - 21)] > a) continue;
            shaken(k, a * 2.2);
            t.setStroke(palette::whiteAlpha(0.10 * a), 5.0);
            t.strokePath();
            t.setStroke(palette::whiteAlpha(std::min(0.95, 0.36 + 0.6 * a)), k <= 40 ? 1.1 : 0.9);
            t.strokePath();
        }
        for (int k = kLowKey; k <= kHighKey; ++k)
        {
            const double g = mLit[(size_t)(k - 21)];
            if (g < 0.01) continue;
            const double b = std::min(1.0, 0.35 + g);
            shaken(k, g * 7.0);
            t.setStroke(grand::burn(0.05 * b), 13.0);
            t.strokePath();
            t.setStroke(grand::burn(0.10 * b), 7.0);
            t.strokePath();
            t.setStroke(grand::burn(0.24 * b), 3.4);
            t.strokePath();
            t.setStroke(grand::burn(b), 1.7);
            t.strokePath();
        }
        // the hammers: a line of felt under the strings, where each meets its own
        const double mass = val("hammer.mass"), soft = val("pedal.soft");
        t.beginPath();
        for (int k = kLowKey; k <= kHighKey; ++k)
        {
            const Str &s = G[(size_t)(k - 21)];
            const double b = strikeAt(k);
            const P3 p = pj(s.x0 + (s.x1 - s.x0) * b, s.y0 + (s.y1 - s.y0) * b + soft * 1.8, 4.0);
            box(t, p.x, p.y, (1.6 + 1.4 * mass) * p.s, 2.4 * p.s);
        }
        t.setFill(hotHammer ? palette::primary() : palette::whiteAlpha(0.55));
        t.fillPath();
        // the dampers: on the strings, or lifted — all of them by the pedal, one by its key
        const double lift = damperLift();
        auto dampers = [&](bool raised) {
            t.beginPath();
            bool any = false;
            for (int k = kLowKey; k <= 88; ++k)
            {
                const bool up = mLit[(size_t)(k - 21)] > 0.3 || k == mDownKey;
                if (up != raised) continue;
                const Str &s = G[(size_t)(k - 21)];
                const double b = strikeAt(k) + 0.05;
                const P3 p = pj(s.x0 + (s.x1 - s.x0) * b + 6.0, s.y0 + (s.y1 - s.y0) * b, 8.0 + (raised ? 1.0 : lift) * 16.0);
                box(t, p.x, p.y, 6.8 * p.s, 3.0 * p.s);
                any = true;
            }
            if (!any) return;
            t.setFill(hotDamper ? palette::primary() : palette::whiteAlpha(0.42 - 0.2 * (raised ? 1.0 : lift)));
            t.fillPath();
        };
        dampers(false);
        dampers(true);
        // the keys
        auto keys = [&](bool blackKeys, bool down) {
            t.beginPath();
            bool any = false;
            for (int k = kLowKey; k <= kHighKey; ++k)
            {
                if (black(k) != blackKeys) continue;
                const bool pressed = k == mDownKey || mLit[(size_t)(k - 21)] > 0.3;
                if (pressed != down) continue;
                const double m = keyMid()[(size_t)(k - 21)];
                if (blackKeys) quad(t, pj(-6, m - 1.7, 4), pj(44, m - 1.7, 4), pj(44, m + 1.7, 4), pj(-6, m + 1.7, 4));
                else { const double h = down ? -3.0 : 0.0; quad(t, pj(-22, m - 2.7, h), pj(44, m - 2.7, h), pj(44, m + 2.7, h), pj(-22, m + 2.7, h)); }
                any = true;
            }
            if (!any) return;
            t.setFill(down ? palette::primary() : blackKeys ? grand::ebony() : palette::whiteAlpha(0.80));
            t.fillPath();
        };
        keys(false, false);
        keys(false, true);
        keys(true, false);
        keys(true, true);
        // the microphones on their stands
        for (int m = 0; m < 2; ++m)
        {
            const double x = val(kMicAlong[m]) * kPlanX, y = val(kMicAcross[m]) * kPlanY + kPlanY0;
            const P3 foot = pj(x, y);
            const Point head = micPoint(m);
            const double hv = std::max(mHover.amount(kHoverMic + m), mHeld.kind == Kind::Mic && mHeld.index == m ? 1.0 : 0.0);
            t.beginPath();
            for (int j = 0; j <= 24; ++j)
            {
                const double w = j / 24.0 * 2.0 * kPi, px = foot.x + std::cos(w) * 9.0 * foot.s, py = foot.y + std::sin(w) * 3.0 * foot.s;
                if (j == 0) t.moveTo(px, py);
                else t.lineTo(px, py);
            }
            t.closePath();
            t.setFill(grand::shade(0.5));
            t.fillPath();
            t.beginPath();
            t.moveTo(foot.x, foot.y);
            t.lineTo(head.x, head.y);
            t.setStroke(palette::whiteAlpha(0.28), 0.8);
            t.strokePath();
            const Color ring = lerpColor(grand::cream(), palette::primary(), hv);
            drawCircle(t, head.x, head.y, 6.5, Paint::filledStroked(grand::micBody(), ring, 1.3));
            drawCircle(t, head.x, head.y, 1.8, Paint::filled(ring));
            text(t, m == 0 ? tr(N_("L")) : tr(N_("R")), head.x + 11.0, head.y, 8.0, font::sansSemiBold(), ring);
        }
        // the dark closes in
        t.beginPath();
        box(t, 0.5 * kWidth, 0.5 * kHeight, kWidth, kHeight);
        t.setRadialFill(470.0, 300.0, 640.0, grand::shade(0.0), grand::shade(0.4));
        t.fillPath();
    }

    void GrandEditor::paintDials(IRenderTarget &t) const
    {
        for (int d = 0; d < kDials; ++d)
        {
            const Rect r = dialRect(d);
            const std::string prm = kDialsOf[d].param;
            const double hv = std::max(mHover.amount(kHoverDial + d), mHeld.kind != Kind::None && mHeld.kind != Kind::Mic && mHeld.param == prm ? 1.0 : 0.0);
            const double cx = r.x + 0.5 * r.w, cy = r.y + 24.0;
            auto arc = [&](double a0, double a1, const Color &c, double w) {
                if (a1 - a0 < 1e-4) return;
                const int n = std::max(2, (int)std::ceil((a1 - a0) / (kPi / 36.0)));
                t.setStroke(c, w);
                t.beginPath();
                for (int i = 0; i <= n; ++i)
                {
                    const double a = a0 + (a1 - a0) * i / n;
                    if (i == 0) t.moveTo(cx + kDialR * std::cos(a), cy + kDialR * std::sin(a));
                    else t.lineTo(cx + kDialR * std::cos(a), cy + kDialR * std::sin(a));
                }
                t.strokePath();
            };
            arc(kArcFrom, kArcTo, palette::whiteAlpha(0.12), 1.2);
            arc(kArcFrom, kArcFrom + (kArcTo - kArcFrom) * norm(prm, val(prm)), lerpColor(palette::foreground(), palette::primary(), hv), 1.6);
            const std::string v = number(val(prm));
            text(t, v, cx - 0.5 * t.measureText(v, 9.0, font::mono()), cy, 9.0, font::mono(), palette::secondaryForeground());
            caps(t, tr(kDialsOf[d].label), cx, r.y + 52.0, 8.0, lerpColor(palette::secondaryForeground(), palette::foreground(), hv), 1);
        }
    }

    void GrandEditor::paintSheet(IRenderTarget &t) const
    {
        const double open = mSheet.value();
        if (open <= 0.001) return;
        const Rect sh = sheetRect();
        t.save();
        t.clipRect(sh.x, 0.0, kWidth - sh.x, kHeight);
        drawRoundedRect(t, Rect{sh.x, 0.0, kSheetW, kHeight}, 0.0, Paint::filled(grand::sheet()));
        drawRoundedRect(t, Rect{sh.x, 0.0, 1.0, kHeight}, 0.0, Paint::filled(palette::border()));
        const double colW = (kSheetW - 2.0 * kSheetPad - kSheetPad) * 0.5;
        double y[2] = {kSheetTop, kSheetTop};
        size_t n = 0;
        for (const Group &g : groups())
        {
            const double x = sh.x + kSheetPad + g.column * (colW + kSheetPad);
            caps(t, tr(g.label), x, y[g.column] + 5.0, 8.0, palette::secondaryForeground());
            y[g.column] += kGroupHead + (double)g.rows.size() * kRowH + kGroupGap;
            for (const Row &row : g.rows)
            {
                const Hit &h = mSheetHits[n++];
                const double hv = std::max(mHover.amount(kHoverRow + h.index), mHeld.kind == Kind::Row && mHeld.param == h.param ? 1.0 : 0.0);
                const ParamSpec *s = spec(h.param);
                const double v = val(h.param);
                std::string vt = number(v);
                if (s && !s->unit.empty()) vt += " " + s->unit;
                const double vw = t.measureText(vt, 10.0, font::mono());
                text(t, textfit::ellipsize(t, tr(row.label), std::max(0.0, h.r.w - vw - 6.0), 10.5, font::sans()), h.r.x, h.r.y + 7.0, 10.5, font::sans(),
                     lerpColor(palette::mutedForeground(), palette::foreground(), hv));
                text(t, vt, h.r.right() - vw, h.r.y + 7.0, 10.0, font::mono(), lerpColor(palette::secondaryForeground(), palette::foreground(), hv));
                drawRoundedRect(t, Rect{h.r.x, h.r.bottom() - 1.0, h.r.w, 1.0}, 0.0, Paint::filled(palette::whiteAlpha(0.07)));
                const double w = std::clamp(norm(h.param, v), 0.0, 1.0) * h.r.w;
                if (w > 0.25) drawRoundedRect(t, Rect{h.r.x, h.r.bottom() - 1.0, w, 1.0}, 0.0, Paint::filled(lerpColor(palette::secondaryForeground(), palette::primary(), hv)));
            }
        }
        t.restore();
    }

    void GrandEditor::onPaint(IRenderTarget &t) const
    {
        t.save();
        t.clipRect(0.0, 0.0, kWidth, kHeight);
        drawRoundedRect(t, Rect{0, 0, kWidth, kHeight}, 0.0, Paint::filled(grand::stage()));
        paintPiano(t);
        text(t, tr(N_("Grand")), 28.0, 34.0, 20.0, font::sans(), palette::foreground(), 0.4);
        text(t, readout(), 28.0, 55.0, 10.0, font::mono(), palette::mutedForeground());
        paintDials(t);
        paintSheet(t);
        // Details, or Close: over the sheet, one word fading into the other
        {
            const Rect r = detailsRect();
            const double open = mSheet.value(), hv = mHover.amount(kHoverDetails);
            const Color c = lerpColor(palette::secondaryForeground(), palette::foreground(), hv);
            if (open < 0.999) caps(t, tr(N_("Details")), r.right(), r.y + 12.0, 9.0, fade(c, 1.0 - open), 2);
            if (open > 0.001) caps(t, tr(N_("Close")), r.right(), r.y + 12.0, 9.0, fade(c, open), 2);
            const double w = 42.0 + (34.0 - 42.0) * open; // the line under the word
            drawRoundedRect(t, Rect{r.right() - w, r.y + 20.0, w, 1.0}, 0.0, Paint::filled(lerpColor(palette::whiteAlpha(0.2), palette::primary(), hv)));
        }
        t.restore();
    }
}
}
