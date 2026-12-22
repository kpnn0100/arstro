#include "AetherEditor.h"
#include "../../../../interstellar/app/widgets/TextFit.h"
#include "../dsp/Aether.h"  // the delay each mode costs: the engine's own number
#include "device/Device.h"  // the parameters' ranges and tapers: the device's own
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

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
        constexpr double kSendMs = 33.0, kHistoryMs = 50.0, kFollowMs = 40.0;
        constexpr double kFloorDb = -80.0;

        const char *const kLabels[AetherEditor::kModules] = {N_("Gate"), N_("Tune"), N_("De-ess"), N_("EQ"), N_("Compress"), N_("Warmth"),
                                                              N_("Chorus"), N_("Harmony"), N_("Delay"), N_("Reverb"), N_("Output")};
        const bool kBuilt[AetherEditor::kModules] = {true, true, true, true, true, true, true, true, true, true, false};
        const bool kSend[AetherEditor::kModules] = {false, false, false, false, false, false, true, true, true, true, false};
        const char *const kAll[] = {"mode", "gate.on", "gate.amount", "gate.threshold", "gate.range", "gate.attack", "gate.hold", "gate.release", "gate.lookahead",
                                    "tune.on", "tune.amount", "tune.speed", "tune.humanize", "tune.vibrato", "tune.transpose", "tune.fine", "tune.reference", "tune.formantshift",
                                    "deess.on", "deess.amount", "deess.frequency", "deess.threshold", "deess.range", "deess.lookahead",
                                    "eq.on", "eq.amount", "eq.lowcut", "eq.body", "eq.bodygain", "eq.presence", "eq.presencegain", "eq.air", "eq.airgain",
                                    "comp.on", "comp.amount", "comp.threshold", "comp.ratio", "comp.attack", "comp.release", "comp.knee", "comp.makeup", "comp.mix", "comp.lookahead",
                                    "warm.on", "warm.amount", "warm.drive", "warm.tone", "warm.mix",
                                    "chorus.on", "chorus.send", "chorus.rate", "chorus.depth", "chorus.delay", "chorus.width", "chorus.lowcut",
                                    "harmony.on", "harmony.send", "harmony.humanize", "harmony.timing", "harmony.formantshift", "harmony.lowcut", "harmony.width",
                                    "delay.on", "delay.send", "delay.time", "delay.feedback", "delay.width", "delay.lowcut", "delay.highcut", "delay.duck",
                                    "reverb.on", "reverb.send", "reverb.size", "reverb.decay", "reverb.predelay", "reverb.lowcut", "reverb.highcut", "reverb.width", "reverb.duck"};
        const char *const kOn[AetherEditor::kModules] = {"gate.on", "tune.on", "deess.on", "eq.on", "comp.on", "warm.on", "chorus.on", "harmony.on", "delay.on", "reverb.on", ""};
        const char *const kAmount[AetherEditor::kModules] = {"gate.amount", "tune.amount", "deess.amount", "eq.amount", "comp.amount", "warm.amount", "chorus.send", "harmony.send", "delay.send", "reverb.send", ""};
        const char *const kAbout[AetherEditor::kModules] = {N_("Closes the microphone between phrases"), N_("Pulls each note onto the scale"), N_("Turns \"s\" and \"sh\" down while they last"), N_("Low cut, body, presence and air"), N_("Evens loud and quiet"), N_("A soft saturation: colour, not loudness"), N_("A doubled, wider voice"), N_("Voices you add, at any interval"), N_("Echoes in the song's time"), N_("A room around it"), ""};
        // an interval in steps of the scale, by its size: 0 the same note again, 7 an octave, 14 two
        const char *const kIntervals[15] = {N_("double"), N_("2nd"), N_("3rd"), N_("4th"), N_("5th"), N_("6th"), N_("7th"), N_("octave"),
                                            N_("9th"), N_("10th"), N_("11th"), N_("12th"), N_("13th"), N_("14th"), N_("2 octaves")};
        constexpr int kPlaces = arstro::aether::Harmony::kVoices;
        std::string voiceParam(int voice, const char *what) { return "harmony.v" + std::to_string(voice + 1) + "." + what; }
        std::string intervalText(int steps, const char *gap)
        {
            const std::string word = tr(kIntervals[std::min(14, std::abs(steps))]);
            return steps == 0 ? word : std::string(steps > 0 ? "+" : "\xE2\x88\x92") + gap + word;
        }
        const char *const kNotes[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        const unsigned kScaleMasks[10] = {0xAB5, 0x5AD, 0x9AD, 0x6AD, 0x6B5, 0x295, 0x4A9, 0x4E9, 0xFFF, 0x001}; // dsp/Tune.cpp's (AE-2b)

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
            const char *sign = v < -0.004 ? "\xE2\x88\x92" : v > 0.004 ? "+" : "";
            if (p == "gate.amount" || p == "tune.amount" || p == "deess.amount" || p == "eq.amount" || p == "comp.amount" || p == "warm.amount" || p == "chorus.send" || p == "harmony.send" || p == "delay.send" || p == "reverb.send") std::snprintf(s, sizeof s, "%.0f %%", v * 100.0);
            else if (p == "tune.humanize" || p == "tune.vibrato" || p == "comp.mix" || p == "warm.mix" || p == "warm.tone" || p == "chorus.depth" || p == "chorus.width" || p == "harmony.humanize" || p == "harmony.width" || p == "delay.feedback" || p == "delay.width" || p == "reverb.size" || p == "reverb.width") std::snprintf(s, sizeof s, "%.0f %%", v);
            else if (p == "deess.frequency") std::snprintf(s, sizeof s, "%.1f kHz", v / 1000.0);
            else if (p == "eq.lowcut" || p == "eq.body" || p == "eq.presence" || p == "eq.air" || p == "chorus.lowcut" || p == "harmony.lowcut" || p == "delay.lowcut" || p == "delay.highcut" || p == "reverb.lowcut" || p == "reverb.highcut") std::snprintf(s, sizeof s, v < 1000.0 ? "%.0f Hz" : "%.1f kHz", v < 1000.0 ? v : v / 1000.0);
            else if (p == "reverb.decay") std::snprintf(s, sizeof s, "%.1f s", v);
            else if (p == "chorus.rate") std::snprintf(s, sizeof s, "%.2f Hz", v);
            else if (p == "comp.ratio") std::snprintf(s, sizeof s, v < 9.95 ? "%.1f:1" : "%.0f:1", v);
            else if (p == "deess.range" || p == "comp.knee" || p == "warm.drive" || p == "delay.duck" || p == "reverb.duck") std::snprintf(s, sizeof s, "%.1f dB", v);
            else if (p == "tune.transpose") std::snprintf(s, sizeof s, "%s%.0f st", sign, std::fabs(v));
            else if (p == "tune.formantshift" || p == "harmony.formantshift") std::snprintf(s, sizeof s, "%s%.1f st", sign, std::fabs(v));
            else if (p == "tune.fine" || (p.size() > 7 && p.compare(p.size() - 7, 7, ".detune") == 0)) std::snprintf(s, sizeof s, "%s%.0f ct", sign, std::fabs(v));
            else if (p == "tune.reference") std::snprintf(s, sizeof s, "%.1f Hz", v);
            else if (p == "gate.attack" || p == "gate.hold" || p == "gate.release" || p == "gate.lookahead" || p == "tune.speed" || p == "deess.lookahead" || p == "comp.attack" || p == "comp.release" || p == "comp.lookahead" || p == "chorus.delay" || p == "harmony.timing" || p == "delay.time" || p == "reverb.predelay")
                std::snprintf(s, sizeof s, v < 10.0 ? "%.1f ms" : "%.0f ms", v);
            else if (p.size() > 4 && p.compare(p.size() - 4, 4, ".pan") == 0)
                std::snprintf(s, sizeof s, std::fabs(v) < 0.5 ? "C" : v < 0.0 ? "L %.0f" : "R %.0f", std::fabs(v));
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
        double knobRadius(int size) { return size == 3 ? 58.0 : size == 2 ? 40.0 : size == 1 ? 26.0 : 16.0; }
        Rect sliderTrack(const Rect &r) { return Rect{r.x + 2.0, r.y + std::min(30.0, r.h - 8.0), r.w - 4.0, 4.0}; }
        /** An example to show when there is no pitch to read: a line sung a little off two notes, and wavering. */
        double exampleSung(int i, int n)
        {
            const double x = (double)i / std::max(1, n - 1);
            const double note = x < 0.48 ? 69.0 : 72.0;
            const double slide = x < 0.48 ? -0.45 * std::exp(-x * 9.0) : -0.6 * std::exp(-(x - 0.48) * 9.0);
            return note + slide - 0.28 + 0.16 * std::sin(i * 0.9);
        }
        /** De-ess's picture: 80 Hz … 16 kHz, and an example voice over it (0 … 1) — its vowels low, its "s" near 7 kHz. */
        double essHz(double u) { return 80.0 * std::pow(200.0, u); }
        double exampleSpectrum(double u)
        {
            auto hill = [u](double at, double wide, double tall) { return tall * std::exp(-std::pow((u - at) / wide, 2.0)); };
            return hill(0.24, 0.15, 0.78) + hill(0.53, 0.10, 0.50) + hill(0.845, 0.085, 0.80);
        }
        void triangle(IRenderTarget &t, double cx, double cy, double s, bool left, const Color &c)
        {
            t.setFill(c);
            t.beginPath();
            t.moveTo(cx + (left ? -s : s), cy);
            t.lineTo(cx + (left ? s : -s) * 0.6, cy - s);
            t.lineTo(cx + (left ? s : -s) * 0.6, cy + s);
            t.closePath();
            t.fillPath();
        }
        Rect faderTrack(const Rect &r) { return Rect{r.x + 0.5 * r.w - 2.0, r.y + 34.0, 4.0, r.h - 34.0 - 34.0}; }
    }

    bool AetherEditor::built(int module) { return module >= 0 && module < kModules && kBuilt[module]; }
    const char *AetherEditor::moduleLabel(int module) { return kLabels[std::clamp(module, 0, kModules - 1)]; }

    AetherEditor::AetherEditor(AetherAccess &access) : mAccess(access)
    {
        width.set(kWidth);
        height.set(kHeight);
        for (const char *p : kAll) mShown[p];
        for (int i = 0; i < kPlaces; ++i)
            for (const char *what : {"interval", "level", "pan", "detune"}) mShown[voiceParam(i, what)];
        mRowGoal.fill(-1);
        mSingsGoal.fill(-1);
        mOnGoal.fill(-1);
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
    Rect AetherEditor::pictureRect() const { return Rect{kPad + 12.0, kBodyY + 4.0 + 12.0, kPictureW - 24.0, mSelected == Harmony ? 62.0 : 250.0 - 12.0 - 24.0}; }
    Rect AetherEditor::controlRect(const std::string &param) const
    {
        for (const Hit &h : mHits)
            if (h.param == param && (h.kind == Kind::Knob || h.kind == Kind::Slider || h.kind == Kind::Fader || h.kind == Kind::Stepper || h.kind == Kind::Switch ||
                                    h.kind == Kind::Dot || h.kind == Kind::Interval || h.kind == Kind::Mini || h.kind == Kind::Number)) return h.rect;
        return Rect{0, 0, 0, 0};
    }
    Rect AetherEditor::segRect(const std::string &param, int choice) const
    {
        for (const Hit &h : mHits)
            if (h.kind == Kind::Seg && h.param == param && h.index == choice) return h.rect;
        return Rect{0, 0, 0, 0};
    }
    Rect AetherEditor::chipRect(int semitone) const
    {
        for (const Hit &h : mHits)
            if (h.kind == Kind::Chip && h.index == semitone) return h.rect;
        return Rect{0, 0, 0, 0};
    }
    double AetherEditor::lit(const std::string &param, int index) const
    {
        for (size_t i = 0; i < mHits.size() && i < mLit.size(); ++i)
            if (mHits[i].param == param && mHits[i].index == index && (mHits[i].kind == Kind::Seg || mHits[i].kind == Kind::Chip || mHits[i].kind == Kind::Switch))
                return mLit[i].value();
        return 0.0;
    }
    // ── Harmony's list: eight places, two abreast (REQ-aether-24) ──
    Rect AetherEditor::placeRect(int i) const
    {
        const double x0 = kPad + kPictureW + kGroupGap + 8.0, x1 = kWidth - kPad - kFaderW - kGroupGap - 8.0, y0 = kBodyY + 4.0 + 26.0;
        const double w = std::floor((x1 - x0 - 8.0) / 2.0), h = 46.0;
        return Rect{x0 + (i % 2) * (w + 8.0), y0 + (i / 2) * (h + 6.0), w, h};
    }
    Rect AetherEditor::voicePart(int i, Kind part, int which) const
    {
        const Rect r = placeRect(i);
        const double cy = r.y + 0.5 * r.h;
        switch (part)
        {
        case Kind::Dot: return Rect{r.x + 3.0, cy - 13.0, 22.0, 26.0};
        case Kind::Interval: return Rect{r.x + 27.0, cy - 13.0, 94.0, 26.0};
        case Kind::Mini: return Rect{r.x + 127.0 + which * 55.0, cy - 17.0, 49.0, 34.0};
        case Kind::Number: return Rect{r.x + 231.0, cy - 13.0, 32.0, 26.0};
        case Kind::Remove: return Rect{r.right() - 19.0, cy - 13.0, 18.0, 26.0};
        default: return r;
        }
    }
    Rect AetherEditor::removeRect(int i) const { return (voices() >> i) & 1 ? voicePart(i, Kind::Remove) : Rect{0, 0, 0, 0}; }
    int AetherEditor::voices() const
    {
        int taken = 0;
        for (int i = 0; i < kPlaces; ++i)
            if (mAccess.value(voiceParam(i, "on")) >= 0.5) taken |= 1 << i;
        return taken;
    }
    void AetherEditor::addVoice()
    {
        // the first free place takes the first interval of the usual ones nobody sings yet — and Harmony is on: one edit
        const int taken = voices();
        int at = 0, count = 0;
        while (at < kPlaces && (taken >> at) & 1) ++at;
        if (at == kPlaces) return;
        int interval = 2;
        for (int n : {2, 4, -3, 7, -7, -5, 5, 9})
        {
            bool sung = false;
            for (int i = 0; i < kPlaces; ++i)
                if ((taken >> i) & 1) sung = sung || (int)std::lround(mAccess.value(voiceParam(i, "interval"))) == n;
            if (!sung) { interval = n; break; }
        }
        for (int i = 0; i < kPlaces; ++i) count += (taken >> i) & 1;
        std::vector<std::pair<std::string, double>> v;
        if (mAccess.value("harmony.on") < 0.5) v.emplace_back("harmony.on", 1.0);
        v.insert(v.end(), {{voiceParam(at, "on"), 1.0}, {voiceParam(at, "interval"), (double)interval}, {voiceParam(at, "level"), -8.0},
                           {voiceParam(at, "pan"), count % 2 ? 45.0 : -45.0}, {voiceParam(at, "detune"), 0.0}});
        mAccess.set(v);
    }
    void AetherEditor::removeVoice(int voice)
    {
        // the later ones move up a place, the last taken falls free: one edit, only what differs
        const int taken = voices();
        std::vector<std::pair<std::string, double>> v;
        int to = voice;
        for (int i = voice + 1; i < kPlaces; ++i)
        {
            if (!((taken >> i) & 1)) continue;
            for (const char *what : {"on", "interval", "level", "pan", "detune"})
            {
                const double have = mAccess.value(voiceParam(to, what)), want = mAccess.value(voiceParam(i, what));
                if (have != want) v.emplace_back(voiceParam(to, what), want);
            }
            to = i;
        }
        v.emplace_back(voiceParam(to, "on"), 0.0);
        mAccess.set(v);
    }
    double AetherEditor::hoverOf(Kind kind, const std::string &param, int index) const
    {
        for (size_t i = (size_t)mFirstControl; i < mHits.size(); ++i)
            if (mHits[i].kind == kind && mHits[i].param == param && mHits[i].index == index)
                return std::max(mHover.amount((int)i), mHeld == (int)i ? 1.0 : 0.0);
        return 0.0;
    }
    unsigned AetherEditor::scaleMask() const
    {
        const int scale = std::clamp((int)std::lround(mAccess.value("tune.scale")), 0, 9);
        if (scale != 9) return kScaleMasks[scale];
        unsigned m = 1u;
        for (int i = 1; i < 12; ++i)
            if (mAccess.value("tune.note" + std::to_string(i)) >= 0.5) m |= 1u << i;
        return m;
    }
    std::string AetherEditor::scaleText() const
    {
        const ParamSpec *sc = spec("tune.scale");
        const int key = std::clamp((int)std::lround(mAccess.value("tune.key")), 0, 11), scale = (int)std::lround(mAccess.value("tune.scale"));
        return std::string(kNotes[key]) + " " + (sc && scale >= 0 && scale < (int)sc->choices.size() ? sc->choices[(size_t)scale] : std::string());
    }
    int AetherEditor::litGoal(const Hit &h) const
    {
        if (h.kind == Kind::Seg) return (int)std::lround(mAccess.value(h.param)) == h.index ? 1 : 0;
        if (h.kind == Kind::Chip) return (scaleMask() >> h.index) & 1u ? 1 : 0;
        if (h.kind == Kind::Switch) return mAccess.value(h.param) >= 0.5 ? 1 : 0;
        return 0;
    }
    void AetherEditor::select(int module, double nowMs)
    {
        if (!built(module) || module == mSelected) return;
        mSelected = module;
        layout();
        mPanel.set(0.0); // the new panel fades in
        mPanel.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
    }
    void AetherEditor::layout()
    {
        mHits.clear();
        mGroups.clear();
        for (int i = 0; i < 2; ++i) mHits.push_back(Hit{Kind::Mode, modeRect(i), "mode", i, 0, i == 0 ? N_("Realtime") : N_("Full"), false});
        for (int m = 0; m < kModules; ++m) mHits.push_back(Hit{Kind::Tile, tileRect(m), std::string(), m, 0, kLabels[m], false});
        mHits.push_back(Hit{Kind::Power, powerRect(), kOn[mSelected], 0, 0, "", false});
        mFirstControl = (int)mHits.size();
        const double y = kBodyY + 4.0, h = 250.0 - 12.0, x0 = kPad + kPictureW + kGroupGap;
        if (mSelected == Gate)
        {
            // design-options-4.html LAY.gate: "Opens at" 1.1, "Envelope" 1.9, its Amount at the right edge
            const double x1 = kWidth - kPad - kFaderW - kGroupGap;
            const double w1 = std::floor((x1 - x0 - kGroupGap) * 1.1 / 3.0), w2 = x1 - x0 - kGroupGap - w1;
            const Rect g1{x0, y, w1, h}, g2{x0 + w1 + kGroupGap, y, w2, h}, gf{kWidth - kPad - kFaderW, y, kFaderW, h};
            mGroups = {{N_("Opens at"), g1}, {N_("Envelope"), g2}, {"", gf}};
            mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 8.0, g1.y + 26.0, g1.w - 16.0, 140.0}, "gate.threshold", 0, 2, N_("Threshold"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g1.x + 14.0, g1.y + 178.0, g1.w - 28.0, 48.0}, "gate.lookahead", 0, 0, N_("Look-ahead"), true});
            const char *const knobs[3] = {"gate.attack", "gate.hold", "gate.release"};
            const char *const names[3] = {N_("Attack"), N_("Hold"), N_("Release")};
            const double kw = (g2.w - 16.0) / 3.0;
            for (int i = 0; i < 3; ++i) mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0 + i * kw, g2.y + 26.0, kw, 140.0}, knobs[i], 0, 1, names[i], false});
            mHits.push_back(Hit{Kind::Slider, Rect{g2.x + 14.0, g2.y + 178.0, g2.w - 28.0, 48.0}, "gate.range", 0, 0, N_("Range"), false});
            mHits.push_back(Hit{Kind::Fader, gf, "gate.amount", 0, 0, N_("Amount"), false});
        }
        else if (mSelected == Tune)
        {
            // LAY.pitch: "Key and scale" 2.3, "Correction" 1.9, "Pitch and formant" 1.4 — no fader: Amount is a big knob
            const double x1 = kWidth - kPad, all = x1 - x0 - 2.0 * kGroupGap;
            const double w1 = std::floor(all * 2.3 / 5.6), w2 = std::floor(all * 1.9 / 5.6), w3 = all - w1 - w2;
            const Rect g1{x0, y, w1, h}, g2{x0 + w1 + kGroupGap, y, w2, h}, g3{x0 + w1 + w2 + 2.0 * kGroupGap, y, w3, h};
            mGroups = {{N_("Key and scale"), g1}, {N_("Correction"), g2}, {N_("Pitch and formant"), g3}};
            mHits.push_back(Hit{Kind::Stepper, Rect{g1.x + 10.0, g1.y + 28.0, 84.0, 32.0}, "tune.key", 0, 0, "", false});
            mHits.push_back(Hit{Kind::Stepper, Rect{g1.x + 100.0, g1.y + 28.0, g1.w - 110.0, 32.0}, "tune.scale", 0, 0, "", false});
            const double cw = (g1.w - 20.0 - 11.0 * 3.0) / 12.0;
            for (int i = 0; i < 12; ++i) mHits.push_back(Hit{Kind::Chip, Rect{g1.x + 10.0 + i * (cw + 3.0), g1.y + 72.0, cw, 84.0}, "tune.chip", i, 0, "", false});
            const double sw = (g1.w - 20.0) / 4.0;
            for (int i = 0; i < 4; ++i) mHits.push_back(Hit{Kind::Seg, Rect{g1.x + 10.0 + i * sw, g1.y + 190.0, sw, 36.0}, "tune.range", i, 0, N_("Voice"), false});
            const double kw = (g2.w - 16.0) / 2.0;
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0, g2.y + 22.0, kw, 140.0}, "tune.amount", 0, 2, N_("Amount"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0 + kw, g2.y + 22.0, kw, 140.0}, "tune.speed", 0, 2, N_("Retune speed"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g2.x + 14.0, g2.y + 166.0, g2.w - 28.0, 32.0}, "tune.humanize", 0, 0, N_("Humanize"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g2.x + 14.0, g2.y + 201.0, g2.w - 28.0, 32.0}, "tune.vibrato", 0, 0, N_("Keep vibrato"), false});
            const double mw = (g3.w - 12.0) / 2.0;
            mHits.push_back(Hit{Kind::Knob, Rect{g3.x + 6.0, g3.y + 22.0, mw, 90.0}, "tune.transpose", 0, 1, N_("Transpose"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g3.x + 6.0 + mw, g3.y + 22.0, mw, 90.0}, "tune.fine", 0, 1, N_("Fine tune"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g3.x + 6.0, g3.y + 112.0, mw, 68.0}, "tune.reference", 0, 0, N_("Ref A"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g3.x + 6.0 + mw, g3.y + 112.0, mw, 68.0}, "tune.formantshift", 0, 0, N_("Formant"), false});
            mHits.push_back(Hit{Kind::Switch, Rect{g3.x + 10.0, g3.y + 183.0, g3.w - 20.0, 22.0}, "tune.formant", 0, 0, N_("Keep formant"), false});
            // its name sits to the left of the row, inside the group (no room over it)
            const double tx = g3.x + 10.0 + 58.0, tw = (g3.right() - 10.0 - tx) / 2.0;
            for (int i = 0; i < 2; ++i) mHits.push_back(Hit{Kind::Seg, Rect{tx + i * tw, g3.y + 209.0, tw, 24.0}, "tune.tracking", i, 0, N_("Tracking"), true});
        }
        else if (mSelected == DeEss)
        {
            // LAY.deess: "Where" 1.2, "How much" 1.8, its Amount at the right edge
            const double x1 = kWidth - kPad - kFaderW - kGroupGap;
            const double w1 = std::floor((x1 - x0 - kGroupGap) * 1.2 / 3.0), w2 = x1 - x0 - kGroupGap - w1;
            const Rect g1{x0, y, w1, h}, g2{x0 + w1 + kGroupGap, y, w2, h}, gf{kWidth - kPad - kFaderW, y, kFaderW, h};
            mGroups = {{N_("Where"), g1}, {N_("How much"), g2}, {"", gf}};
            mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 8.0, g1.y + 26.0, g1.w - 16.0, 140.0}, "deess.frequency", 0, 2, N_("Frequency"), false});
            const double sw = (g1.w - 28.0) / 2.0;
            for (int i = 0; i < 2; ++i) mHits.push_back(Hit{Kind::Seg, Rect{g1.x + 14.0 + i * sw, g1.y + 190.0, sw, 36.0}, "deess.band", i, 0, N_("Band"), false});
            const double kw = (g2.w - 16.0) / 2.0;
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0, g2.y + 26.0, kw, 106.0}, "deess.threshold", 0, 1, N_("Threshold"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0 + kw, g2.y + 26.0, kw, 106.0}, "deess.range", 0, 1, N_("Range"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g2.x + 14.0, g2.y + 142.0, g2.w - 28.0, 44.0}, "deess.lookahead", 0, 0, N_("Look-ahead"), true});
            mHits.push_back(Hit{Kind::Switch, Rect{g2.x + 14.0, g2.y + 196.0, g2.w - 28.0, 28.0}, "deess.listen", 0, 0, N_("Listen"), false});
            mHits.push_back(Hit{Kind::Fader, gf, "deess.amount", 0, 0, N_("Amount"), false});
        }
        else if (mSelected == Eq)
        {
            // LAY.eq: "Low cut" 1.3; Body, Presence, Air 0.8 each — a gain fader over a small frequency knob; Amount at the edge
            const double x1 = kWidth - kPad - kFaderW - kGroupGap, all = x1 - x0 - 3.0 * kGroupGap;
            const double w1 = std::floor(all * 1.3 / 3.7), wb = (all - w1) / 3.0;
            const Rect g1{x0, y, w1, h}, gf{kWidth - kPad - kFaderW, y, kFaderW, h};
            mGroups = {{N_("Low cut"), g1}};
            mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 8.0, g1.y + 24.0, g1.w - 16.0, 100.0}, "eq.lowcut", 0, 1, N_("Frequency"), false});
            const double sw = (g1.w - 20.0) / 3.0;
            for (int i = 0; i < 3; ++i) mHits.push_back(Hit{Kind::Seg, Rect{g1.x + 10.0 + i * sw, g1.y + 152.0, sw, 34.0}, "eq.slope", i, 0, N_("Slope per octave"), false});
            mHits.push_back(Hit{Kind::Switch, Rect{g1.x + 10.0, g1.y + 199.0, g1.w - 20.0, 28.0}, "eq.linear", 0, 0, N_("Linear phase"), true});
            const char *const names[3] = {N_("Body"), N_("Presence"), N_("Air")};
            const char *const gains[3] = {"eq.bodygain", "eq.presencegain", "eq.airgain"};
            const char *const freqs[3] = {"eq.body", "eq.presence", "eq.air"};
            for (int i = 0; i < 3; ++i)
            {
                const Rect g{g1.right() + kGroupGap + i * (wb + kGroupGap), y, wb, h};
                mGroups.push_back({names[i], g});
                mHits.push_back(Hit{Kind::Fader, Rect{g.x + 0.5 * g.w - 0.5 * kFaderW, g.y, kFaderW, 168.0}, gains[i], 0, 0, "", false});
                mHits.push_back(Hit{Kind::Knob, Rect{g.x + 8.0, g.y + 168.0, g.w - 16.0, 68.0}, freqs[i], 0, 0, N_("Frequency"), false});
            }
            mGroups.push_back({"", gf});
            mHits.push_back(Hit{Kind::Fader, gf, "eq.amount", 0, 0, N_("Amount"), false});
        }
        else if (mSelected == Compress)
        {
            // LAY.comp: "Level" 1.6, "Time" 1.2, "Output" 1.2, its Amount at the right edge
            const double x1 = kWidth - kPad - kFaderW - kGroupGap, all = x1 - x0 - 2.0 * kGroupGap;
            const double w1 = std::floor(all * 0.4), w2 = std::floor(all * 0.3), w3 = all - w1 - w2;
            const Rect g1{x0, y, w1, h}, g2{g1.right() + kGroupGap, y, w2, h}, g3{g2.right() + kGroupGap, y, w3, h}, gf{kWidth - kPad - kFaderW, y, kFaderW, h};
            mGroups = {{N_("Level"), g1}, {N_("Time"), g2}, {N_("Output"), g3}, {"", gf}};
            const double k1 = (g1.w - 16.0) / 2.0, k2 = (g2.w - 12.0) / 2.0;
            mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 8.0, g1.y + 26.0, k1, 140.0}, "comp.threshold", 0, 2, N_("Threshold"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 8.0 + k1, g1.y + 26.0, k1, 140.0}, "comp.ratio", 0, 2, N_("Ratio"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g1.x + 14.0, g1.y + 178.0, g1.w - 28.0, 48.0}, "comp.knee", 0, 0, N_("Knee"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 6.0, g2.y + 26.0, k2, 140.0}, "comp.attack", 0, 1, N_("Attack"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 6.0 + k2, g2.y + 26.0, k2, 140.0}, "comp.release", 0, 1, N_("Release"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g2.x + 14.0, g2.y + 178.0, g2.w - 28.0, 48.0}, "comp.lookahead", 0, 0, N_("Look-ahead"), true});
            mHits.push_back(Hit{Kind::Knob, Rect{g3.x + 8.0, g3.y + 22.0, g3.w - 16.0, 100.0}, "comp.makeup", 0, 1, N_("Makeup"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g3.x + 14.0, g3.y + 126.0, g3.w - 28.0, 40.0}, "comp.mix", 0, 0, N_("Mix"), false});
            const double sw = (g3.w - 20.0) / 3.0;
            for (int i = 0; i < 3; ++i) mHits.push_back(Hit{Kind::Seg, Rect{g3.x + 10.0 + i * sw, g3.y + 192.0, sw, 34.0}, "comp.style", i, 0, N_("Style"), false});
            mHits.push_back(Hit{Kind::Fader, gf, "comp.amount", 0, 0, N_("Amount"), false});
        }
        else if (mSelected == Warmth)
        {
            // LAY.warm: "Drive" 1 — the module's one big thing, so the biggest knob — "Character" 1.7, its Amount at the right edge
            const double x1 = kWidth - kPad - kFaderW - kGroupGap;
            const double w1 = std::floor((x1 - x0 - kGroupGap) / 2.7), w2 = x1 - x0 - kGroupGap - w1;
            const Rect g1{x0, y, w1, h}, g2{x0 + w1 + kGroupGap, y, w2, h}, gf{kWidth - kPad - kFaderW, y, kFaderW, h};
            mGroups = {{N_("Drive"), g1}, {N_("Character"), g2}, {"", gf}};
            mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 8.0, g1.y + 26.0, g1.w - 16.0, 200.0}, "warm.drive", 0, 3, N_("Drive"), false});
            const double sw = (g2.w - 28.0) / 3.0;
            for (int i = 0; i < 3; ++i) mHits.push_back(Hit{Kind::Seg, Rect{g2.x + 14.0 + i * sw, g2.y + 44.0, sw, 34.0}, "warm.type", i, 0, N_("Type"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g2.x + 14.0, g2.y + 88.0, g2.w - 28.0, 42.0}, "warm.tone", 0, 0, N_("Tone"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g2.x + 14.0, g2.y + 132.0, g2.w - 28.0, 42.0}, "warm.mix", 0, 0, N_("Mix"), false});
            for (int i = 0; i < 3; ++i) mHits.push_back(Hit{Kind::Seg, Rect{g2.x + 14.0 + i * sw, g2.y + 194.0, sw, 34.0}, "warm.oversampling", i, 0, N_("Oversampling"), true});
            mHits.push_back(Hit{Kind::Fader, gf, "warm.amount", 0, 0, N_("Amount"), false});
        }
        else if (mSelected == Chorus)
        {
            // LAY.chorus: "Movement" 1.5 — Rate and Depth, the two that matter, as big as they go — "Voices" 1.5, its Send at the right edge
            const double x1 = kWidth - kPad - kFaderW - kGroupGap;
            const double w1 = std::floor((x1 - x0 - kGroupGap) / 2.0), w2 = x1 - x0 - kGroupGap - w1;
            const Rect g1{x0, y, w1, h}, g2{x0 + w1 + kGroupGap, y, w2, h}, gf{kWidth - kPad - kFaderW, y, kFaderW, h};
            mGroups = {{N_("Movement"), g1}, {N_("Voices"), g2}, {"", gf}};
            const double k1 = (g1.w - 12.0) / 2.0, k2 = (g2.w - 16.0) / 2.0, sw = (g2.w - 28.0) / 3.0;
            mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 6.0, g1.y + 26.0, k1, 200.0}, "chorus.rate", 0, 3, N_("Rate"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 6.0 + k1, g1.y + 26.0, k1, 200.0}, "chorus.depth", 0, 3, N_("Depth"), false});
            for (int i = 0; i < 3; ++i) mHits.push_back(Hit{Kind::Seg, Rect{g2.x + 14.0 + i * sw, g2.y + 28.0, sw, 38.0}, "chorus.voices", i, 0, "", false}); // the group's title names it
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0, g2.y + 76.0, k2, 100.0}, "chorus.delay", 0, 1, N_("Delay time"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0 + k2, g2.y + 76.0, k2, 100.0}, "chorus.lowcut", 0, 0, N_("Low cut"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g2.x + 14.0, g2.y + 182.0, g2.w - 28.0, 46.0}, "chorus.width", 0, 0, N_("Width"), false});
            mHits.push_back(Hit{Kind::Fader, gf, "chorus.send", 0, 0, N_("Send"), false});
        }
        else if (mSelected == Harmony)
        {
            // LAY.harmony: what all the voices share, small, under the picture; the voices themselves the most room; its Send
            const Rect g1{kPad, y + 94.0, kPictureW, h - 94.0}, g2{x0, y, kWidth - kPad - kFaderW - kGroupGap - x0, h}, gf{kWidth - kPad - kFaderW, y, kFaderW, h};
            mGroups = {{"", g1}, {N_("Voices"), g2}, {"", gf}};
            const char *const knobs[4] = {"harmony.humanize", "harmony.timing", "harmony.formantshift", "harmony.lowcut"};
            const char *const names[4] = {N_("Humanize"), N_("Timing"), N_("Formant"), N_("Low cut")};
            const double kw = (g1.w - 8.0) / 4.0;
            for (int i = 0; i < 4; ++i) mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 4.0 + i * kw, g1.y + 2.0, kw, 72.0}, knobs[i], 0, 0, names[i], false});
            mHits.push_back(Hit{Kind::Slider, Rect{g1.x + 12.0, g1.y + 74.0, g1.w - 24.0, 40.0}, "harmony.width", 0, 0, N_("Width"), false});
            mHits.push_back(Hit{Kind::Switch, Rect{g1.x + 12.0, g1.y + 115.0, g1.w - 24.0, 26.0}, "harmony.formant", 0, 0, N_("Keep formant"), false});
            mListed = voices();
            for (int i = 0; i < kPlaces; ++i)
            {
                if (!((mListed >> i) & 1)) { mHits.push_back(Hit{Kind::Add, placeRect(i), std::string(), i, 0, "", false}); continue; }
                mHits.push_back(Hit{Kind::Dot, voicePart(i, Kind::Dot), voiceParam(i, "on"), i, 0, "", false});
                mHits.push_back(Hit{Kind::Interval, voicePart(i, Kind::Interval), voiceParam(i, "interval"), i, 0, "", false});
                mHits.push_back(Hit{Kind::Mini, voicePart(i, Kind::Mini, 0), voiceParam(i, "level"), i, 0, "", false});
                mHits.push_back(Hit{Kind::Mini, voicePart(i, Kind::Mini, 1), voiceParam(i, "pan"), i, 0, "", false});
                mHits.push_back(Hit{Kind::Number, voicePart(i, Kind::Number), voiceParam(i, "detune"), i, 0, "", false});
                mHits.push_back(Hit{Kind::Remove, voicePart(i, Kind::Remove), std::string(), i, 0, "", false});
            }
            mHits.push_back(Hit{Kind::Fader, gf, "harmony.send", 0, 0, N_("Send"), false});
        }
        else if (mSelected == Delay)
        {
            // LAY.delay: "Time" 1.7 — the song's, in notes, or free — "Repeats" 1.1, Feedback the big one, "Tone" 1.4; its Send
            const double room = kWidth - kPad - kFaderW - kGroupGap - x0 - 2.0 * kGroupGap;
            const double w1 = std::floor(room * 1.7 / 4.2), w2 = std::floor(room * 1.1 / 4.2), w3 = room - w1 - w2;
            const Rect g1{x0, y, w1, h}, g2{g1.right() + kGroupGap, y, w2, h}, g3{g2.right() + kGroupGap, y, w3, h}, gf{kWidth - kPad - kFaderW, y, kFaderW, h};
            mGroups = {{N_("Time"), g1}, {N_("Repeats"), g2}, {N_("Tone"), g3}, {"", gf}};
            mHits.push_back(Hit{Kind::Switch, Rect{g1.x + 14.0, g1.y + 28.0, g1.w - 28.0, 28.0}, "delay.sync", 0, 0, N_("Tempo sync"), false});
            const double sw = (g1.w - 28.0) / 3.0, k3 = (g3.w - 12.0) / 3.0;
            for (int i = 0; i < 6; ++i) mHits.push_back(Hit{Kind::Seg, Rect{g1.x + 14.0 + (i % 3) * sw, g1.y + 68.0 + (i / 3) * 38.0, sw, 38.0}, "delay.note", i, 0, "", false});
            mHits.push_back(Hit{Kind::Slider, Rect{g1.x + 14.0, g1.y + 172.0, g1.w - 28.0, 48.0}, "delay.time", 0, 0, N_("Free time"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 4.0, g2.y + 26.0, g2.w - 8.0, 158.0}, "delay.feedback", 0, 3, N_("Feedback"), false});
            mHits.push_back(Hit{Kind::Switch, Rect{g2.x + 14.0, g2.y + 194.0, g2.w - 28.0, 28.0}, "delay.pingpong", 0, 0, N_("Ping-pong"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g3.x + 6.0, g3.y + 36.0, k3, 110.0}, "delay.duck", 0, 1, N_("Duck"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g3.x + 6.0 + k3, g3.y + 36.0, k3, 110.0}, "delay.lowcut", 0, 0, N_("Low cut"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g3.x + 6.0 + 2.0 * k3, g3.y + 36.0, k3, 110.0}, "delay.highcut", 0, 0, N_("High cut"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g3.x + 14.0, g3.y + 172.0, g3.w - 28.0, 48.0}, "delay.width", 0, 0, N_("Width"), false});
            mHits.push_back(Hit{Kind::Fader, gf, "delay.send", 0, 0, N_("Send"), false});
        }
        else if (mSelected == Reverb)
        {
            // LAY.reverb: "Space" 1.8 — which, how large, how long: Size and Decay big — "Shape" 1.3; its Send
            const double room = kWidth - kPad - kFaderW - kGroupGap - x0 - kGroupGap;
            const double w1 = std::floor(room * 1.8 / 3.1), w2 = room - w1;
            const Rect g1{x0, y, w1, h}, g2{g1.right() + kGroupGap, y, w2, h}, gf{kWidth - kPad - kFaderW, y, kFaderW, h};
            mGroups = {{N_("Space"), g1}, {N_("Shape"), g2}, {"", gf}};
            const double sw = (g1.w - 28.0) / 4.0, k1 = (g1.w - 16.0) / 2.0, k2 = (g2.w - 16.0) / 2.0, qw = (g1.w - 28.0 - 62.0) / 2.0;
            for (int i = 0; i < 4; ++i) mHits.push_back(Hit{Kind::Seg, Rect{g1.x + 14.0 + i * sw, g1.y + 28.0, sw, 34.0}, "reverb.type", i, 0, "", false});
            mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 8.0, g1.y + 68.0, k1, 128.0}, "reverb.size", 0, 2, N_("Size"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g1.x + 8.0 + k1, g1.y + 68.0, k1, 128.0}, "reverb.decay", 0, 2, N_("Decay"), false});
            for (int i = 0; i < 2; ++i) mHits.push_back(Hit{Kind::Seg, Rect{g1.x + 14.0 + 62.0 + i * qw, g1.y + 202.0, qw, 26.0}, "reverb.quality", i, 0, N_("Quality"), true});
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0, g2.y + 20.0, k2, 90.0}, "reverb.predelay", 0, 1, N_("Pre-delay"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0 + k2, g2.y + 20.0, k2, 90.0}, "reverb.duck", 0, 1, N_("Duck"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0, g2.y + 119.0, k2, 68.0}, "reverb.lowcut", 0, 0, N_("Low cut"), false});
            mHits.push_back(Hit{Kind::Knob, Rect{g2.x + 8.0 + k2, g2.y + 119.0, k2, 68.0}, "reverb.highcut", 0, 0, N_("High cut"), false});
            mHits.push_back(Hit{Kind::Slider, Rect{g2.x + 14.0, g2.y + 190.0, g2.w - 28.0, 44.0}, "reverb.width", 0, 0, N_("Width"), false});
            mHits.push_back(Hit{Kind::Fader, gf, "reverb.send", 0, 0, N_("Send"), false});
        }
        mLit.assign(mHits.size(), AnimatedProperty{0.0});
        mLitGoal.assign(mHits.size(), 0);
        for (size_t i = 0; i < mHits.size(); ++i) { mLitGoal[i] = litGoal(mHits[i]); mLit[i].set(mLitGoal[i]); }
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
        const double dt = nowMs - mNowMs;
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
        const int mode = mAccess.value("mode") >= 0.5 ? 1 : 0;
        if (mode != mModeGoal)
        {
            if (!mPlaced) mMode.set(mode);
            else mMode.animateTo(mode, motion::kSlideMs, Easing::EaseOutCubic, nowMs);
            mModeGoal = mode;
        }
        mMode.update(nowMs);
        mPanel.update(nowMs);
        for (int m = 0; m < kModules; ++m)
        {
            if (!kBuilt[m]) continue;
            const int on = mAccess.value(kOn[m]) >= 0.5 ? 1 : 0;
            if (on != mOnGoal[(size_t)m])
            {
                if (!mPlaced) mOn[(size_t)m].set(on);
                else mOn[(size_t)m].animateTo(on, motion::kSlideMs, Easing::EaseOutCubic, nowMs);
                mOnGoal[(size_t)m] = on;
            }
            mOn[(size_t)m].update(nowMs);
        }
        {
            // Delay's and Reverb's pictures, eased as a whole: how far apart the echoes are, how long the tail is
            auto ease = [&](AnimatedProperty &p, double &goal, double want, bool held) {
                if (want != goal) { if (!mPlaced || held) p.set(want); else p.animateTo(want, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs); goal = want; }
                p.update(nowMs);
            };
            auto turn = [&](AnimatedProperty &p, int &goal, int want) {
                if (want != goal) { if (!mPlaced) p.set(want); else p.animateTo(want, motion::kSlideMs, Easing::EaseOutCubic, nowMs); goal = want; }
                p.update(nowMs);
            };
            auto now = [&](const char *p) { const auto h = mHand.find(p); return h != mHand.end() ? h->second : mAccess.value(p); };
            const bool sync = mAccess.value("delay.sync") >= 0.5 && !mHand.count("delay.time");
            ease(mEcho, mEchoGoal, sync ? arstro::aether::Echo::beats((int)std::lround(mAccess.value("delay.note"))) / 4.0 : now("delay.time") / 2000.0, mHand.count("delay.time") > 0);
            turn(mSync, mSyncGoal, sync ? 1 : 0);
            turn(mPing, mPingGoal, mAccess.value("delay.pingpong") >= 0.5 ? 1 : 0);
            arstro::aether::Room::Params room;
            room.type = (int)std::lround(mAccess.value("reverb.type"));
            room.size = 0.01 * now("reverb.size");
            room.decayS = now("reverb.decay");
            const bool held = mHand.count("reverb.size") || mHand.count("reverb.decay");
            if (mTailGoal[0] != room.decayS || mTailGoal[2] != room.size + 10.0 * room.type) // the highs' time is worked out only when it moved
            {
                mTailGoal[2] = room.size + 10.0 * room.type;
                const double want[3] = {room.decayS, arstro::aether::Room::rt60At(room, 10000.0, 48000.0), 0.35 + 0.6 * arstro::aether::Room::network(room, false).size};
                for (int i = 0; i < 3; ++i)
                    if (!mPlaced || held) mTail[i].set(want[i]);
                    else mTail[i].animateTo(want[i], motion::kCatchUpMs, Easing::EaseOutCubic, nowMs);
                mTailGoal[0] = room.decayS;
            }
            for (auto &p : mTail) p.update(nowMs);
        }
        for (int i = 0; i < kPlaces; ++i)
        {
            const int state = (int)std::lround(mAccess.value(voiceParam(i, "on")));
            auto toward = [&](AnimatedProperty &p, int &goal, int want) {
                if (goal != want) { if (!mPlaced) p.set(want); else p.animateTo(want, motion::kSlideMs, Easing::EaseOutCubic, nowMs); goal = want; }
                p.update(nowMs);
            };
            toward(mRow[(size_t)i], mRowGoal[(size_t)i], state != 0 ? 1 : 0);
            if (state != 0) toward(mSings[(size_t)i], mSingsGoal[(size_t)i], state == 1 ? 1 : 0);
            else mSings[(size_t)i].update(nowMs); // a row leaving keeps its look while it fades
        }
        if (mSelected == Harmony && voices() != mListed) { mHeld = -1; layout(); } // a voice came or went
        for (size_t i = (size_t)mFirstControl; i < mHits.size(); ++i)
        {
            const int goal = litGoal(mHits[i]);
            if (goal != mLitGoal[i]) { mLit[i].animateTo(goal, motion::kSlideMs, Easing::EaseOutCubic, nowMs); mLitGoal[i] = goal; }
            mLit[i].update(nowMs);
        }
        // Tune's readings, likewise: the sung note and the aimed one (0 = no pitch; a stopped song reads 0 too)
        double sung = 0.0, aim = 0.0;
        if (mAccess.reading("tune.pitch", sung) && mAccess.reading("tune.target", aim) && nowMs - mLastTuneMs >= kHistoryMs)
        {
            if (mTuneHistory == kHistory)
            {
                std::copy(mSung.begin() + 1, mSung.end(), mSung.begin());
                std::copy(mAim.begin() + 1, mAim.end(), mAim.begin());
                --mTuneHistory;
            }
            mSung[(size_t)mTuneHistory] = (float)sung;
            mAim[(size_t)mTuneHistory] = (float)aim;
            ++mTuneHistory;
            mLastTuneMs = nowMs;
        }
        mHasPitch = false;
        for (int i = 0; i < mTuneHistory; ++i) mHasPitch = mHasPitch || mSung[(size_t)i] > 1.0;
        // De-ess's readings: the band's level and the cut, eased to each new one (a stopped song's level is exactly 0)
        double ess = 0.0, cut = 0.0;
        mHasEss = mAccess.reading("deess.level", ess) && mAccess.reading("deess.reduction", cut) && ess != 0.0;
        if (!mHasEss) cut = 0.0;
        ess = mHasEss ? std::clamp(ess, -60.0, 0.0) : -60.0; // the meter's own range
        const double toward = 1.0 - std::exp(-std::max(0.0, dt) / kFollowMs);
        mEssLevel += (ess - mEssLevel) * toward;
        mEssCut += (cut - mEssCut) * toward;
        if (std::fabs(ess - mEssLevel) < 0.01) mEssLevel = ess;
        if (std::fabs(cut - mEssCut) < 0.01) mEssCut = cut;
        // Compress's, the same way
        double heard = 0.0, held = 0.0;
        mHasComp = mAccess.reading("comp.level", heard) && mAccess.reading("comp.reduction", held) && heard != 0.0;
        if (!mHasComp) held = 0.0;
        heard = mHasComp ? std::clamp(heard, -60.0, 0.0) : -60.0;
        mCompLevel += (heard - mCompLevel) * toward;
        mCompCut += (held - mCompCut) * toward;
        if (std::fabs(heard - mCompLevel) < 0.01) mCompLevel = heard;
        if (std::fabs(held - mCompCut) < 0.01) mCompCut = held;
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
        auto dead = [&](int h) {
            const Hit &hit = mHits[(size_t)h];
            return (hit.kind == Kind::Tile && !built(hit.index)) || locked(hit) || (hit.kind == Kind::Chip && hit.index == 0);
        };
        switch (g.type)
        {
        case Gesture::Type::Move:
        {
            const int h = hitAt(local);
            mHover.setHovered(h >= 0 && dead(h) ? -1 : h);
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
                const bool drags = hit.kind == Kind::Knob || hit.kind == Kind::Slider || hit.kind == Kind::Fader ||
                                   hit.kind == Kind::Interval || hit.kind == Kind::Mini || hit.kind == Kind::Number;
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
            const double step = hit.kind == Kind::Knob ? (dx - dy) / kTurnPx : hit.kind == Kind::Interval || hit.kind == Kind::Number ? (dx - dy) / kTurnPx
                                : hit.kind == Kind::Mini ? dx / hit.rect.w : hit.kind == Kind::Slider ? dx / sliderTrack(hit.rect).w : -dy / faderTrack(hit.rect).h;
            mPressNorm = std::clamp(mPressNorm + fine * step, 0.0, 1.0);
            const double v = denorm(hit.param, mPressNorm);
            if (v != live(hit.param))
            {
                mHand[hit.param] = v;
                mQueue[hit.param] = v;
                if (hit.param == "delay.time" && mAccess.value("delay.sync") >= 0.5) mQueue["delay.sync"] = 0.0; // a time set by hand is the time: one edit
            }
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
            if (h < 0 || dead(h)) return true;
            const Hit hit = mHits[(size_t)h]; // a copy: choosing a tile lays the list out again
            switch (hit.kind)
            {
            case Kind::Mode:
                if ((mAccess.value("mode") >= 0.5 ? 1 : 0) != hit.index) mAccess.set({{"mode", (double)hit.index}});
                break;
            case Kind::Tile: select(hit.index, mNowMs); break;
            case Kind::Power:
            case Kind::Switch: mAccess.set({{hit.param, mAccess.value(hit.param) >= 0.5 ? 0.0 : 1.0}}); break;
            case Kind::Seg:
                if (hit.param == "delay.note" && mAccess.value("delay.sync") < 0.5) mAccess.set({{"delay.sync", 1.0}, {hit.param, (double)hit.index}}); // a note chosen is the time
                else if ((int)std::lround(mAccess.value(hit.param)) != hit.index) mAccess.set({{hit.param, (double)hit.index}});
                break;
            case Kind::Dot: mAccess.set({{hit.param, mAccess.value(hit.param) >= 1.5 ? 1.0 : 2.0}}); break; // sings, or muted: it stays in the list
            case Kind::Remove: removeVoice(hit.index); break;
            case Kind::Add: addVoice(); break;
            case Kind::Interval:
            {
                // a step of the scale down or up; it stops at two octaves
                const double cur = std::round(mAccess.value(hit.param)), next = std::clamp(cur + (local.x < hit.rect.x + 0.5 * hit.rect.w ? -1.0 : 1.0), -14.0, 14.0);
                if (next != cur) mAccess.set({{hit.param, next}});
                break;
            }
            case Kind::Stepper:
                if (const ParamSpec *sp = spec(hit.param))
                {
                    // the left half steps back, the right half on; round the end
                    const int n = (int)sp->choices.size(), cur = (int)std::lround(mAccess.value(hit.param));
                    const int next = ((cur + (local.x < hit.rect.x + 0.5 * hit.rect.w ? -1 : 1)) % n + n) % n;
                    mAccess.set({{hit.param, (double)next}});
                }
                break;
            case Kind::Chip:
            {
                // a note clicked: the scale becomes the user's own — the notes shown, this one turned — in ONE edit
                const unsigned mask = scaleMask() ^ (1u << hit.index);
                std::vector<std::pair<std::string, double>> v{{"tune.scale", 9.0}};
                for (int i = 1; i < 12; ++i) v.emplace_back("tune.note" + std::to_string(i), (mask >> i) & 1u ? 1.0 : 0.0);
                mAccess.set(v);
                break;
            }
            default:
                if (g.type == Gesture::Type::DoubleClick)
                    if (const ParamSpec *sp = spec(hit.param)) mAccess.set({{hit.param, sp->def}}); // its default
                break;
            }
            return true;
        }
        case Gesture::Type::RightClick:
        {
            const int h = hitAt(local);
            if (h >= 0 && !mHits[(size_t)h].param.empty() && mHits[(size_t)h].kind != Kind::Chip) mAccess.menu(mHits[(size_t)h].param, g.pos);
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

    void AetherEditor::paintTunePicture(IRenderTarget &t, const Rect &r, int points, double alpha, bool lines) const
    {
        // the sung line (pale) and the line after Tune (the hue) over the scale's notes, seven semitones of them
        const Color hue = aether::hue(Tune);
        const int key = std::clamp((int)std::lround(mAccess.value("tune.key")), 0, 11);
        const unsigned mask = scaleMask();
        const double amount = std::clamp(live("tune.amount"), 0.0, 1.0);
        const bool has = mHasPitch;
        auto sungAt = [&](int i) { return has ? (i + mTuneHistory - points >= 0 ? (double)mSung[(size_t)(i + mTuneHistory - points)] : 0.0) : exampleSung(i, points); };
        auto aimAt = [&](int i) -> double {
            if (has) return i + mTuneHistory - points >= 0 ? (double)mAim[(size_t)(i + mTuneHistory - points)] : 0.0;
            // the example's aim: the scale's nearest note, as the engine would choose
            const double m = exampleSung(i, points);
            int best = (int)std::lround(m);
            double d = 1e9;
            for (int k = (int)std::lround(m) - 6; k <= (int)std::lround(m) + 6; ++k)
                if ((mask >> (((k - key) % 12 + 12) % 12)) & 1u)
                    if (std::fabs(k - m) < d - 1e-9) { d = std::fabs(k - m); best = k; }
            return best;
        };
        // the window: centred on the last note sung
        double centre = 70.5;
        if (has)
            for (int i = points - 1; i >= 0; --i)
                if (sungAt(i) > 1.0) { centre = std::round(sungAt(i)); break; }
        const double span = 7.0, lo = centre - 0.5 * span;
        auto Y = [&](double m) { return r.bottom() - (m - lo) / span * r.h; };
        const double a = alpha * (has ? 1.0 : 0.6);
        if (lines)
            for (int k = (int)std::ceil(lo); k <= (int)std::floor(lo + span); ++k)
            {
                const int rel = ((k - key) % 12 + 12) % 12;
                const bool in = (mask >> rel) & 1u;
                drawRoundedRect(t, Rect{r.x, std::round(Y(k)), r.w, 1.0}, 0.0, Paint::filled(in ? aether::a(hue, (rel == 0 ? 0.55 : 0.28) * alpha) : palette::whiteAlpha(0.04 * alpha)));
                if (in) text(t, kNotes[((k % 12) + 12) % 12], r.x + 2.0, Y(k) - 6.0, 7.5, font::mono(), aether::a(hue, 0.6 * alpha));
            }
        auto X = [&](int i) { return r.x + (r.w - 1.0) * i / std::max(1, points - 1); };
        for (int pass = 0; pass < 2; ++pass)
        {
            t.setStroke(pass == 0 ? aether::a(aether::thumb(), 0.45 * a) : aether::a(hue, a), pass == 0 ? 1.0 : 2.0);
            t.beginPath();
            bool pen = false;
            for (int i = 0; i < points; ++i)
            {
                const double sv = sungAt(i), av = aimAt(i);
                if (sv <= 1.0) { pen = false; continue; } // no pitch: the line is lifted
                const double m = pass == 0 ? sv : sv + amount * (av - sv);
                const double yy = std::clamp(Y(m), r.y, r.bottom());
                if (!pen) t.moveTo(X(i), yy);
                else t.lineTo(X(i), yy);
                pen = true;
            }
            t.strokePath();
        }
    }

    void AetherEditor::paintDeEssPicture(IRenderTarget &t, const Rect &full, double alpha, bool meter) const
    {
        // an example voice's spectrum (pale) and what De-ess leaves of it (the hue): the cut is the engine's own curve
        // (AE-3c) — as deep as it is NOW while the song plays, as deep as it may go (range × amount), dim, when it does not
        const Color hue = aether::hue(DeEss);
        const Rect r{full.x, full.y, full.w - (meter ? 22.0 : 0.0), full.h};
        const double f0 = live("deess.frequency"), most = live("deess.range") * live("deess.amount");
        const double cut = mHasEss ? mEssCut : most, a = alpha * (mHasEss ? 1.0 : 0.6), kSpanDb = 40.0;
        const bool wide = mAccess.value("deess.band") >= 0.5;
        // where it listens: the band's −3 dB edges, f0·(√(1 + 1/4Q²) ± 1/2Q)
        const double half = 0.5 / arstro::aether::DeEss::kQ, mid = std::sqrt(1.0 + half * half);
        auto X = [&](double hz) { return r.x + std::clamp(std::log(hz / 80.0) / std::log(200.0), 0.0, 1.0) * r.w; };
        const double xa = X(f0 * (mid - half)), xb = X(f0 * (mid + half));
        drawRoundedRect(t, Rect{xa, r.y, xb - xa, r.h}, 0.0, Paint::filled(aether::a(hue, 0.13 * alpha)));
        const int n = meter ? 90 : 40;
        for (int pass = 0; pass < 2; ++pass)
        {
            t.setStroke(pass == 0 ? aether::a(aether::thumb(), 0.45 * a) : aether::a(hue, a), pass == 0 ? 1.0 : 2.0);
            t.beginPath();
            for (int i = 0; i <= n; ++i)
            {
                const double u = (double)i / n;
                double v = exampleSpectrum(u);
                if (pass == 1) v += (wide ? -cut : arstro::aether::DeEss::splitGainDb(essHz(u), f0, cut)) / kSpanDb;
                const double x = r.x + u * r.w, y = r.bottom() - 1.0 - std::clamp(v, 0.0, 1.0) * (r.h - 3.0);
                if (i == 0) t.moveTo(x, y);
                else t.lineTo(x, y);
            }
            t.strokePath();
        }
        if (!meter) return;
        // beside it, the band's level against the threshold (−60 … 0 dB): over the line, it is being turned down
        const Rect m{full.right() - 10.0, full.y, 10.0, full.h};
        auto Y = [&](double d) { return m.bottom() - std::clamp((d + 60.0) / 60.0, 0.0, 1.0) * m.h; };
        drawRoundedRect(t, m, radius::hairline(), Paint::filled(aether::a(aether::track(), alpha)));
        const double top = Y(mEssLevel);
        if (m.bottom() - top > 0.5) drawRoundedRect(t, Rect{m.x, top, m.w, m.bottom() - top}, radius::hairline(), Paint::filled(aether::a(hue, 0.85 * alpha)));
        drawRoundedRect(t, Rect{m.x - 4.0, std::round(Y(live("deess.threshold"))) - 1.0, m.w + 4.0, 2.0}, 0.0, Paint::filled(aether::a(aether::thumb(), alpha)));
    }

    double AetherEditor::warmCurve(double x) const
    {
        arstro::aether::Warmth::Params p;
        p.amount = live("warm.amount");
        p.type = (int)std::lround(mAccess.value("warm.type"));
        p.driveDb = live("warm.drive");
        const double most = std::max(std::fabs(arstro::aether::Warmth::curve(p, 1.0)), std::fabs(arstro::aether::Warmth::curve(p, -1.0)));
        return arstro::aether::Warmth::curve(p, x) / most;
    }

    void AetherEditor::paintWarmthPicture(IRenderTarget &t, const Rect &r, double alpha, bool grid) const
    {
        // the engine's curve (AE-6a), in across and out up, as tall as the picture: the more it bends from the straight
        // line, the more colour; a lopsided one (tube) bends more on one side
        const Color hue = aether::hue(Warmth);
        auto X = [&](double v) { return r.x + 0.5 * (v + 1.0) * r.w; };
        auto Y = [&](double v) { return r.bottom() - 0.5 * (std::clamp(v, -1.0, 1.0) + 1.0) * r.h; };
        if (grid)
        {
            drawRoundedRect(t, Rect{std::round(X(0.0)), r.y, 1.0, r.h}, 0.0, Paint::filled(palette::whiteAlpha(0.05 * alpha)));
            drawRoundedRect(t, Rect{r.x, std::round(Y(0.0)), r.w, 1.0}, 0.0, Paint::filled(palette::whiteAlpha(0.05 * alpha)));
        }
        const int n = grid ? 120 : 40;
        std::vector<Point> c((size_t)n + 1);
        for (int i = 0; i <= n; ++i)
        {
            const double v = -1.0 + 2.0 * i / n;
            c[(size_t)i] = Point{X(v), Y(warmCurve(v))};
        }
        if (grid) // the bend itself, filled
        {
            t.setFill(aether::a(hue, 0.18 * alpha));
            t.beginPath();
            t.moveTo(c.front().x, c.front().y);
            for (const Point &p : c) t.lineTo(p.x, p.y);
            t.lineTo(X(1.0), Y(1.0));
            t.lineTo(X(-1.0), Y(-1.0));
            t.closePath();
            t.fillPath();
        }
        t.setStroke(palette::whiteAlpha(0.14 * alpha), 1.0); // what no drive would do
        t.beginPath();
        t.moveTo(X(-1.0), Y(-1.0));
        t.lineTo(X(1.0), Y(1.0));
        t.strokePath();
        t.setStroke(aether::a(hue, alpha), 2.0);
        t.beginPath();
        for (size_t i = 0; i < c.size(); ++i)
            if (i == 0) t.moveTo(c[i].x, c[i].y);
            else t.lineTo(c[i].x, c[i].y);
        t.strokePath();
    }

    double AetherEditor::chorusDelayMs(int voice, double seconds) const
    {
        arstro::aether::Chorus::Params p;
        p.voices = (int)std::lround(mAccess.value("chorus.voices"));
        p.rateHz = live("chorus.rate");
        p.depth = 0.01 * live("chorus.depth");
        p.delayMs = live("chorus.delay");
        return arstro::aether::Chorus::delayMs(p, voice, seconds);
    }

    void AetherEditor::paintChorusPicture(IRenderTarget &t, const Rect &full, double alpha, bool places) const
    {
        // four seconds across, lateness downward: the voice a straight white line at the top, each copy the engine's own
        // delay (AE-7b) under it — more of them, further away, faster, deeper as the knobs say. Under them, where each stands
        const Color hue = aether::hue(Chorus);
        const int voices = arstro::aether::Chorus::count({true, 0.0, (int)std::lround(mAccess.value("chorus.voices"))});
        const Rect r{full.x, full.y, full.w, full.h - (places ? 30.0 : 0.0)};
        const double kSeconds = 4.0;
        arstro::aether::Chorus::Params p;
        p.delayMs = live("chorus.delay");
        const double deepest = std::max(20.0, 1.05 * (p.delayMs * (1.0 + arstro::aether::Chorus::kSpread) + arstro::aether::Chorus::kSwingMs));
        auto Y = [&](double ms) { return r.y + 2.0 + std::clamp(ms / deepest, 0.0, 1.0) * (r.h - 4.0); };
        const int n = places ? 236 : 128;
        for (int v = voices - 1; v >= 0; --v)
        {
            t.setStroke(aether::a(hue, (0.95 - 0.1 * v) * alpha), places ? 1.6 : 1.2);
            t.beginPath();
            for (int i = 0; i <= n; ++i)
            {
                const double u = (double)i / n, yy = Y(chorusDelayMs(v, u * kSeconds));
                if (i == 0) t.moveTo(r.x, yy);
                else t.lineTo(r.x + u * r.w, yy);
            }
            t.strokePath();
        }
        drawRoundedRect(t, Rect{r.x, Y(0.0) - 1.0, r.w, 2.0}, radius::pill(), Paint::filled(aether::a(aether::thumb(), 0.9 * alpha)));
        if (!places) return;
        // left … right: the voice in the middle, a dot a copy
        const double yy = full.bottom() - 8.0, x0 = full.x + 16.0, w = full.w - 32.0;
        text(t, "L", full.x, yy, 9.0, font::mono(), fade(palette::mutedForeground(), alpha));
        text(t, "R", full.right() - t.measureText("R", 9.0, font::mono()), yy, 9.0, font::mono(), fade(palette::mutedForeground(), alpha));
        drawRoundedRect(t, Rect{x0, yy - 1.0, w, 2.0}, radius::pill(), Paint::filled(aether::a(aether::track(), alpha)));
        drawRoundedRect(t, Rect{x0 + 0.5 * w - 1.0, yy - 6.0, 2.0, 12.0}, 0.0, Paint::filled(aether::a(aether::thumb(), 0.9 * alpha)));
        p.voices = (voices - 2) / 2;
        p.width = 0.01 * live("chorus.width");
        for (int v = 0; v < voices; ++v)
            drawCircle(t, x0 + 6.0 + 0.5 * (arstro::aether::Chorus::place(p, v) + 1.0) * (w - 12.0), yy, 4.5, Paint::filled(aether::a(hue, (0.95 - 0.1 * v) * alpha)));
    }

    double AetherEditor::timeLit(const Hit &h) const
    {
        return h.param == "delay.note" ? 0.35 + 0.65 * mSync.value() : h.param == "delay.time" ? 1.0 - 0.65 * mSync.value() : 1.0;
    }
    double AetherEditor::echoAt(int k) const { return k * mEcho.value(); }
    void AetherEditor::paintDelayPicture(IRenderTarget &t, const Rect &r, double alpha, bool beats) const
    {
        // the voice white, then its echoes over a bar of four (or two seconds): as tall as they are loud, 36 dB from the line to
        // the top; crossing sides they stand over the line for the left, under it for the right
        const Color hue = aether::hue(Delay);
        const double mid = r.y + 0.5 * r.h, half = 0.5 * r.h - (beats ? 10.0 : 1.0), wide = beats ? 5.0 : 3.0, x0 = r.x, w = r.w - wide;
        if (beats)
            for (int i = 0; i <= 4; ++i) drawRoundedRect(t, Rect{std::round(x0 + 0.5 * wide + i * w / 4.0), r.y, 1.0, r.h}, 0.0, Paint::filled(palette::whiteAlpha((i % 4 ? 0.06 : 0.12) * alpha)));
        drawRoundedRect(t, Rect{r.x, mid - 0.5, r.w, 1.0}, 0.0, Paint::filled(palette::whiteAlpha(0.18 * alpha)));
        drawRoundedRect(t, Rect{x0, mid - half, wide, 2.0 * half}, radius::pill(), Paint::filled(aether::a(aether::thumb(), alpha)));
        const double send = std::max(1e-4, live("delay.send")), fb = std::max(1e-4, 0.01 * live("delay.feedback")), ping = mPing.value();
        for (int k = 1; k < 80; ++k)
        {
            const double at = echoAt(k), loud = 1.0 + (20.0 * std::log10(send) + 20.0 * (k - 1) * std::log10(fb)) / 36.0;
            if (at > 1.0 || loud < 0.03) break;
            const double up = half * loud * (k % 2 ? 1.0 : 1.0 - ping), down = half * loud * (k % 2 ? 1.0 - ping : 1.0);
            drawRoundedRect(t, Rect{x0 + at * w, mid - up, wide, up + down}, radius::pill(), Paint::filled(aether::a(hue, (0.35 + 0.65 * loud) * alpha)));
        }
        if (beats)
        {
            caps(t, tr(N_("Left")), r.right() - 2.0, r.y + 2.0, fade(palette::mutedForeground(), 0.8 * ping * alpha), 2, 7.0);
            caps(t, tr(N_("Right")), r.right() - 2.0, r.bottom() - 2.0, fade(palette::mutedForeground(), 0.8 * ping * alpha), 2, 7.0);
        }
    }
    double AetherEditor::tailAt(double seconds, bool highs) const
    {
        const double s = seconds - 0.001 * live("reverb.predelay");
        return s < 0.0 ? 0.0 : mTail[2].value() * std::exp(-3.45 * s / std::max(0.05, mTail[highs ? 1 : 0].value())); // half the dB, so its end is seen
    }
    void AetherEditor::paintReverbPicture(IRenderTarget &t, const Rect &r, double alpha, bool seconds) const
    {
        // the voice white; after the pre-delay the room, dying as long as Decay says, its highs sooner; five seconds across
        const Color hue = aether::hue(Reverb);
        constexpr double kSeconds = 5.0;
        const double base = r.bottom() - (seconds ? 12.0 : 1.0), tall = base - r.y, x0 = r.x + 3.0, w = r.right() - x0, from = 0.001 * live("reverb.predelay");
        if (seconds)
            for (int i = 1; i <= 4; ++i)
            {
                const double x = std::round(x0 + i * w / kSeconds);
                drawRoundedRect(t, Rect{x, r.y, 1.0, tall}, 0.0, Paint::filled(palette::whiteAlpha(0.06 * alpha)));
                centred(t, std::to_string(i) + " s", x, r.bottom() - 2.0, 8.5, font::mono(), fade(palette::mutedForeground(), 0.8 * alpha));
            }
        for (int which = 0; which < 2; ++which)
        {
            const int n = seconds ? 120 : 40;
            auto X = [&](int i) { return x0 + (from + (kSeconds - from) * std::pow((double)i / n, 1.5)) / kSeconds * w; };
            auto Y = [&](int i) { return base - tall * tailAt(from + (kSeconds - from) * std::pow((double)i / n, 1.5) + 1e-9, which == 1); };
            t.setFill(aether::a(hue, (which ? 0.32 : 0.18) * alpha));
            t.beginPath();
            t.moveTo(X(0), base);
            for (int i = 0; i <= n; ++i) t.lineTo(X(i), Y(i));
            t.lineTo(X(n), base);
            t.closePath();
            t.fillPath();
            if (which) continue;
            t.setStroke(aether::a(hue, alpha), seconds ? 2.0 : 1.5);
            t.beginPath();
            t.moveTo(X(0), Y(0));
            for (int i = 1; i <= n; ++i) t.lineTo(X(i), Y(i));
            t.strokePath();
        }
        drawRoundedRect(t, Rect{r.x, r.y, seconds ? 4.0 : 2.0, tall}, radius::pill(), Paint::filled(aether::a(aether::thumb(), alpha)));
    }

    void AetherEditor::paintHarmonyPicture(IRenderTarget &t, const Rect &r, double alpha) const
    {
        // the voice in white; each other as far above or below as it sings, where it stands, as bright as it is loud
        const Color hue = aether::hue(Harmony);
        const double mid = r.y + 0.5 * r.h, cx = r.x + 0.5 * r.w, wide = 0.01 * live("harmony.width");
        double far = 4.0;
        for (int i = 0; i < kPlaces; ++i) far = std::max(far, mRow[(size_t)i].value() * (std::fabs(live(voiceParam(i, "interval"))) + 1.0));
        const double step = std::min(r.h / 16.0, (0.5 * r.h - 2.0) / far);
        for (int i = 0; i < kPlaces; ++i)
        {
            const double in = mRow[(size_t)i].value() * (0.2 + 0.8 * mSings[(size_t)i].value());
            if (mRow[(size_t)i].value() < 0.001) continue;
            const double loud = std::clamp((live(voiceParam(i, "level")) + 24.0) / 30.0, 0.0, 1.0), tall = 1.5 + 1.5 * loud;
            const double x = cx + 0.0025 * live(voiceParam(i, "pan")) * wide * r.w, y = mid - live(voiceParam(i, "interval")) * step;
            drawRoundedRect(t, Rect{x - 0.22 * r.w, y - 0.5 * tall, 0.44 * r.w, tall}, radius::pill(), Paint::filled(aether::a(hue, (0.35 + 0.65 * loud) * in * alpha)));
        }
        drawRoundedRect(t, Rect{r.x + 0.15 * r.w, mid - 1.0, 0.7 * r.w, 2.0}, radius::pill(), Paint::filled(aether::a(aether::thumb(), alpha)));
    }

    void AetherEditor::paintVoice(IRenderTarget &t, int i, double alpha) const
    {
        const Rect r = placeRect(i);
        const Color hue = aether::hue(Harmony);
        const double row = mRow[(size_t)i].value(), sing = mSings[(size_t)i].value();
        if (row < 0.999)
        {
            const double a = (1.0 - row) * alpha, hv = hoverOf(Kind::Add, std::string(), i);
            drawRoundedRect(t, Rect{r.x + 0.5, r.y + 0.5, r.w - 1.0, r.h - 1.0}, radius::control(), Paint::stroked(aether::a(lerpColor(aether::track(), hue, 0.6 * hv), a), 1.0));
            if (hv > 0.001) drawRoundedRect(t, r, radius::control(), Paint::filled(aether::a(hue, 0.08 * hv * a)));
            centred(t, tr(N_("+ Add voice")), r.x + 0.5 * r.w, r.y + 0.5 * r.h, 11.0, font::sans(), fade(lerpColor(palette::mutedForeground(), hue, hv), a));
        }
        if (row < 0.001) return;
        const double a = row * alpha, b = a * (0.45 + 0.55 * sing); // a muted voice's row is dim
        drawRoundedRect(t, r, radius::control(), Paint::filled(aether::a(hue, 0.08 * a)));
        drawRoundedRect(t, Rect{r.x, r.y, 2.0, r.h}, 0.0, Paint::filled(aether::a(hue, b)));
        {
            const Rect d = voicePart(i, Kind::Dot);
            const double hv = hoverOf(Kind::Dot, voiceParam(i, "on"), i), cx = d.x + 0.5 * d.w, cy = d.y + 0.5 * d.h;
            if (hv > 0.001) drawCircle(t, cx, cy, 9.0, Paint::filled(palette::whiteAlpha(0.10 * hv * a)));
            drawCircle(t, cx, cy, 5.0, Paint::filled(lerpColor(palette::whiteAlpha(0.2 * a), aether::a(hue, a), sing)));
        }
        {
            const Rect d = voicePart(i, Kind::Interval);
            const std::string p = voiceParam(i, "interval");
            const auto hand = mHand.find(p);
            const int steps = (int)std::lround(hand != mHand.end() ? hand->second : mAccess.value(p));
            drawRoundedRect(t, d, radius::control(), Paint::filled(aether::a(hue, (0.14 + 0.06 * hoverOf(Kind::Interval, p, i)) * a)));
            triangle(t, d.x + 9.0, d.y + 0.5 * d.h, 3.5, true, aether::a(hue, b));
            triangle(t, d.right() - 9.0, d.y + 0.5 * d.h, 3.5, false, aether::a(hue, b));
            centred(t, textfit::ellipsize(t, intervalText(steps, " "), d.w - 30.0, 11.5, font::sansSemiBold()), d.x + 0.5 * d.w, d.y + 0.5 * d.h, 11.5, font::sansSemiBold(), fade(palette::foreground(), b));
        }
        for (int k = 0; k < 2; ++k)
        {
            const Rect d = voicePart(i, Kind::Mini, k);
            const std::string p = voiceParam(i, k == 0 ? "level" : "pan");
            const double n = norm(p, live(p)), from = k == 0 ? 0.0 : 0.5, hv = hoverOf(Kind::Mini, p, i), ty = d.bottom() - 9.0;
            centred(t, valueText(p, live(p)), d.x + 0.5 * d.w, d.y + 9.0, 9.5, font::mono(), fade(palette::foreground(), b));
            drawRoundedRect(t, Rect{d.x, ty - 2.0, d.w, 4.0}, radius::pill(), Paint::filled(palette::whiteAlpha(0.13 * a))); // the plain track is lost on the row's tint
            const double xa = d.x + std::min(n, from) * d.w, xb = d.x + std::max(n, from) * d.w, tx = d.x + 4.5 + n * (d.w - 9.0);
            if (xb - xa > 0.5) drawRoundedRect(t, Rect{xa, ty - 2.0, xb - xa, 4.0}, radius::pill(), Paint::filled(aether::a(hue, b)));
            if (hv > 0.001) drawCircle(t, tx, ty, 8.5, Paint::filled(palette::whiteAlpha(0.10 * hv * a)));
            drawCircle(t, tx, ty, 4.5, Paint::filled(aether::a(aether::thumb(), b)));
        }
        {
            const Rect d = voicePart(i, Kind::Number);
            const std::string p = voiceParam(i, "detune");
            const double hv = hoverOf(Kind::Number, p, i);
            if (hv > 0.001) drawRoundedRect(t, d, radius::control(), Paint::filled(palette::whiteAlpha(0.08 * hv * a)));
            centred(t, valueText(p, live(p)), d.x + 0.5 * d.w, d.y + 0.5 * d.h, 9.5, font::mono(), fade(palette::foreground(), b));
        }
        {
            const Rect d = voicePart(i, Kind::Remove);
            centred(t, "\xC3\x97", d.x + 0.5 * d.w, d.y + 0.5 * d.h, 13.0, font::sans(), fade(lerpColor(palette::mutedForeground(), palette::foreground(), hoverOf(Kind::Remove, std::string(), i)), a));
        }
    }

    double AetherEditor::compCurveDb(double x) const
    {
        arstro::aether::Compress::Params p;
        p.amount = live("comp.amount");
        p.thresholdDb = live("comp.threshold");
        p.ratio = live("comp.ratio");
        p.kneeDb = live("comp.knee");
        return arstro::aether::Compress::curveDb(p, x);
    }

    void AetherEditor::paintCompressPicture(IRenderTarget &t, const Rect &full, double alpha, bool meter) const
    {
        // the engine's curve (AE-5a), in across and out up, −60 … 0 dB; the threshold a dashed line. While the song plays
        // a dot rides it at the level heard, and beside it a bar hangs down by what is taken away (0 … 24 dB)
        const Color hue = aether::hue(Compress);
        const Rect r{full.x, full.y, full.w - (meter ? 22.0 : 0.0), full.h};
        auto X = [&](double d) { return r.x + std::clamp((d + 60.0) / 60.0, 0.0, 1.0) * r.w; };
        auto Y = [&](double d) { return r.bottom() - std::clamp((d + 60.0) / 60.0, 0.0, 1.0) * r.h; };
        t.setStroke(palette::whiteAlpha(0.12 * alpha), 1.0); // what no compression would do
        t.beginPath();
        t.moveTo(r.x, r.bottom());
        t.lineTo(r.right(), r.y);
        t.strokePath();
        const double tx = std::round(X(live("comp.threshold")));
        const double dash = meter ? 5.0 : 3.0;
        for (double yy = r.y; yy < r.bottom(); yy += 2.0 * dash)
            drawRoundedRect(t, Rect{tx, yy, 1.0, std::min(dash, r.bottom() - yy)}, 0.0, Paint::filled(aether::a(aether::thumb(), 0.45 * alpha)));
        const int n = meter ? 120 : 40;
        t.setStroke(aether::a(hue, alpha), 2.0);
        t.beginPath();
        for (int i = 0; i <= n; ++i)
        {
            const double d = -60.0 + 60.0 * i / n;
            if (i == 0) t.moveTo(X(d), Y(compCurveDb(d)));
            else t.lineTo(X(d), Y(compCurveDb(d)));
        }
        t.strokePath();
        if (!meter) return;
        if (mCompLevel > -59.9) drawCircle(t, X(mCompLevel), Y(mCompLevel - mCompCut), 4.0, Paint::filled(aether::a(aether::thumb(), alpha)));
        const Rect m{full.right() - 10.0, full.y, 10.0, full.h};
        drawRoundedRect(t, m, radius::hairline(), Paint::filled(aether::a(aether::track(), alpha)));
        const double deep = std::clamp(mCompCut / 24.0, 0.0, 1.0) * m.h;
        if (deep > 0.5) drawRoundedRect(t, Rect{m.x, m.y, m.w, deep}, radius::hairline(), Paint::filled(aether::a(hue, 0.85 * alpha)));
    }

    double AetherEditor::eqCurveDb(double hz) const
    {
        arstro::aether::Eq::Params p;
        p.amount = live("eq.amount");
        p.lowCutHz = live("eq.lowcut");
        p.slope = (int)std::lround(mAccess.value("eq.slope"));
        p.bodyHz = live("eq.body"); p.bodyDb = live("eq.bodygain");
        p.presenceHz = live("eq.presence"); p.presenceDb = live("eq.presencegain");
        p.airHz = live("eq.air"); p.airDb = live("eq.airgain");
        return arstro::aether::Eq::responseDb(p, hz, 48000.0);
    }

    void AetherEditor::paintEqPicture(IRenderTarget &t, const Rect &r, double alpha, bool marks) const
    {
        // the curve the engine plays (AE-4b), 20 Hz … 20 kHz by ±18 dB, filled to the 0 dB line; its three hills marked
        const Color hue = aether::hue(Eq);
        const double y0 = r.y + 0.5 * r.h, span = 18.0;
        auto X = [&](double hz) { return r.x + std::log(hz / 20.0) / std::log(1000.0) * r.w; };
        auto Y = [&](double d) { return std::clamp(y0 - d / span * 0.5 * r.h, r.y, r.bottom()); };
        if (marks)
        {
            const double at[3] = {100.0, 1000.0, 10000.0};
            const char *const names[3] = {"100", "1k", "10k"};
            for (int i = 0; i < 3; ++i)
            {
                drawRoundedRect(t, Rect{std::round(X(at[i])), r.y, 1.0, r.h}, 0.0, Paint::filled(palette::whiteAlpha(0.05 * alpha)));
                text(t, names[i], X(at[i]) + 4.0, r.bottom() - 5.0, 7.5, font::mono(), fade(palette::mutedForeground(), 0.7 * alpha));
            }
        }
        drawRoundedRect(t, Rect{r.x, std::round(y0), r.w, 1.0}, 0.0, Paint::filled(palette::whiteAlpha(0.12 * alpha)));
        const int n = marks ? 118 : 32;
        std::vector<Point> c((size_t)n + 1);
        for (int i = 0; i <= n; ++i)
        {
            const double u = (double)i / n;
            c[(size_t)i] = Point{r.x + u * r.w, Y(eqCurveDb(20.0 * std::pow(1000.0, u)))};
        }
        t.setFill(aether::a(hue, 0.18 * alpha));
        t.beginPath();
        t.moveTo(r.x, y0);
        for (const Point &p : c) t.lineTo(p.x, p.y);
        t.lineTo(r.right(), y0);
        t.closePath();
        t.fillPath();
        t.setStroke(aether::a(hue, alpha), 2.0);
        t.beginPath();
        for (size_t i = 0; i < c.size(); ++i)
            if (i == 0) t.moveTo(c[i].x, c[i].y);
            else t.lineTo(c[i].x, c[i].y);
        t.strokePath();
        if (marks)
            for (const char *f : {"eq.body", "eq.presence", "eq.air"}) drawCircle(t, X(live(f)), Y(eqCurveDb(live(f))), 4.0, Paint::filled(aether::a(aether::thumb(), alpha)));
    }

    void AetherEditor::onPaint(IRenderTarget &t) const
    {
        drawRoundedRect(t, Rect{0, 0, kWidth, kHeight}, 0.0, Paint::filled(palette::card()));
        // ── the bar: the name, the mode, what it costs; the key and scale ──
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
            const std::string ks = scaleText();
            text(t, ks, kWidth - kPad - 2.0 - t.measureText(ks, 10.5, font::sansSemiBold()), 0.5 * kBarH, 10.5, font::sansSemiBold(),
                 aether::a(aether::hue(Tune), 0.45 + 0.55 * mOn[Tune].value()));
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
            const double on = mOn[(size_t)m].value();
            drawCircle(t, r.right() - 11.0, r.y + 13.0, 3.0, Paint::filled(lerpColor(aether::track(), hue, on)));
            const Rect pic{r.x + 8.0, r.y + 25.0, r.w - 16.0, 32.0};
            std::string readout;
            if (m == Gate) { paintGatePicture(t, pic, 16, 0.35 + 0.65 * on); readout = valueText("gate.threshold", live("gate.threshold")); }
            else if (m == Tune) { paintTunePicture(t, pic, 24, 0.35 + 0.65 * on, false); readout = scaleText(); }
            else if (m == Eq) { paintEqPicture(t, pic, 0.35 + 0.65 * on, false); readout = tr(N_("cut")) + std::string(" ") + valueText("eq.lowcut", live("eq.lowcut")); }
            else if (m == Compress)
            {
                paintCompressPicture(t, pic, 0.35 + 0.65 * on, false);
                char th[16];
                std::snprintf(th, sizeof th, "%s%.0f ", live("comp.threshold") < -0.5 ? "\xE2\x88\x92" : "", std::fabs(live("comp.threshold")));
                readout = th + valueText("comp.ratio", live("comp.ratio")); // "−20 3.0:1": what fits the tile
            }
            else if (m == Warmth)
            {
                paintWarmthPicture(t, pic, 0.35 + 0.65 * on, false);
                const ParamSpec *ty = spec("warm.type");
                const size_t which = (size_t)std::clamp((int)std::lround(mAccess.value("warm.type")), 0, 2);
                char db[16];
                std::snprintf(db, sizeof db, " %.0f dB", live("warm.drive"));
                readout = (ty ? ty->choices[which].substr(0, 4) : std::string()) + db; // "soft clip" is "soft": what fits
            }
            else if (m == Chorus)
            {
                paintChorusPicture(t, pic, 0.35 + 0.65 * on, false);
                const ParamSpec *vs = spec("chorus.voices");
                readout = (vs ? vs->choices[(size_t)std::clamp((int)std::lround(mAccess.value("chorus.voices")), 0, 2)] : std::string());
            }
            else if (m == Harmony)
            {
                paintHarmonyPicture(t, pic, 0.35 + 0.65 * on);
                int sing = 0;
                for (int i = 0; i < kPlaces; ++i)
                    if (std::lround(mAccess.value(voiceParam(i, "on"))) == 1 && ++sing)
                        readout += (readout.empty() ? "" : " ") + intervalText((int)std::lround(mAccess.value(voiceParam(i, "interval"))), "");
                if (sing == 0) readout = tr(N_("no voice"));
                else if (t.measureText(readout, 10.0, font::mono()) > r.w - 14.0) readout = fillIn(tr(N_("{1} voices")), std::to_string(sing)); // what fits the tile
            }
            else if (m == Delay)
            {
                paintDelayPicture(t, pic, 0.35 + 0.65 * on, false);
                const ParamSpec *ns = spec("delay.note");
                readout = mSyncGoal == 0 ? valueText("delay.time", live("delay.time")) : ns ? ns->choices[(size_t)std::clamp((int)std::lround(mAccess.value("delay.note")), 0, 5)] : std::string();
            }
            else if (m == Reverb)
            {
                paintReverbPicture(t, pic, 0.35 + 0.65 * on, false);
                const ParamSpec *ts = spec("reverb.type");
                readout = (ts ? ts->choices[(size_t)std::clamp((int)std::lround(mAccess.value("reverb.type")), 0, 3)] : std::string()) + " " + valueText("reverb.decay", live("reverb.decay"));
            }
            else { paintDeEssPicture(t, pic, 0.35 + 0.65 * on, false); readout = valueText("deess.frequency", live("deess.frequency")); }
            text(t, textfit::ellipsize(t, readout, r.w - 14.0, 10.0, font::mono()), r.x + 8.0, r.y + 70.0, 10.0, font::mono(), palette::foreground());
            const Rect bar{r.x + 8.0, r.y + 83.0, r.w - 16.0, 3.0};
            drawRoundedRect(t, bar, radius::pill(), Paint::filled(aether::track()));
            const double am = std::clamp(live(kAmount[m]), 0.0, 1.0);
            if (am * bar.w > 0.5) drawRoundedRect(t, Rect{bar.x, bar.y, am * bar.w, bar.h}, radius::pill(), Paint::filled(hue));
        }
        drawRoundedRect(t, Rect{0, kBarH + kTilesH - 1.0, kWidth, 1.0}, 0.0, Paint::filled(palette::border()));
        // ── the chosen module: its head ──
        const Color hue = aether::hue(mSelected);
        const double headY = kBarH + kTilesH, on = mOn[(size_t)mSelected].value(), in = mPanel.value();
        drawRoundedRect(t, Rect{0, headY, kWidth, kHeadH}, 0.0, Paint::filled(aether::a(hue, 0.07)));
        drawRoundedRect(t, Rect{kPad, headY + 9.0, 3.0, 18.0}, radius::pill(), Paint::filled(hue));
        text(t, tr(kLabels[mSelected]), kPad + 12.0, headY + 0.5 * kHeadH, 14.0, font::sansSemiBold(), hue);
        {
            const Rect p = powerRect();
            const int id = 2 + kModules;
            drawRoundedRect(t, p, radius::pill(), Paint::filled(lerpColor(aether::track(), hue, on)));
            if (mHover.amount(id) > 0.001) drawRoundedRect(t, p, radius::pill(), Paint::filled(palette::whiteAlpha(0.10 * mHover.amount(id))));
            drawCircle(t, p.x + 9.0 + (p.w - 18.0) * on, p.y + 0.5 * p.h, 6.0, Paint::filled(lerpColor(aether::thumb(), aether::ink(), on)));
            text(t, tr(kAbout[mSelected]), p.right() + 14.0, headY + 0.5 * kHeadH, 11.0, font::sans(), fade(palette::mutedForeground(), in));
        }
        // ── its picture ──
        const double dim = (0.4 + 0.6 * on) * in;
        drawRoundedRect(t, Rect{kPad, kBodyY + 4.0, kPictureW, pictureRect().h + 24.0}, radius::control(), Paint::filled(aether::well()));
        if (mSelected == Gate) paintGatePicture(t, pictureRect(), kHistory - 1, dim);
        else if (mSelected == Tune) paintTunePicture(t, pictureRect(), kHistory, dim, true);
        else if (mSelected == Eq) paintEqPicture(t, pictureRect(), dim, true);
        else if (mSelected == Compress) paintCompressPicture(t, pictureRect(), dim, true);
        else if (mSelected == Warmth) paintWarmthPicture(t, pictureRect(), dim, true);
        else if (mSelected == Chorus) paintChorusPicture(t, pictureRect(), dim, true);
        else if (mSelected == Harmony) paintHarmonyPicture(t, pictureRect(), dim);
        else if (mSelected == Delay) paintDelayPicture(t, pictureRect(), dim, true);
        else if (mSelected == Reverb) paintReverbPicture(t, pictureRect(), dim, true);
        else paintDeEssPicture(t, pictureRect(), dim, true);
        // ── its controls: groups by what they do, sizes by what matters ──
        for (const Group &gr : mGroups)
        {
            drawRoundedRect(t, gr.rect, radius::control(), Paint::filled(palette::whiteAlpha(0.03)));
            if (gr.title[0]) caps(t, tr(gr.title), gr.rect.x + 10.0, gr.rect.y + 13.0, aether::a(hue, 0.85 * in));
        }
        if (mSelected == Harmony)
        {
            // how many, and what they follow, at the list's right edge
            int n = 0;
            for (int i = 0; i < kPlaces; ++i) n += (mListed >> i) & 1;
            const Rect g = mGroups[1].rect;
            const std::string s = fillIn(tr(N_("{1} of 8 \xC2\xB7 they follow Tune: {2}")), std::to_string(n), scaleText());
            text(t, s, g.right() - 10.0 - t.measureText(s, 10.0, font::sans()), g.y + 13.0, 10.0, font::sans(), fade(palette::mutedForeground(), in));
            for (int i = 0; i < kPlaces; ++i) paintVoice(t, i, dim);
        }
        const ParamSpec *keySpec = spec("tune.key");
        const int key = std::clamp((int)std::lround(mAccess.value("tune.key")), 0, 11);
        (void)keySpec;
        for (size_t i = (size_t)mFirstControl; i < mHits.size(); ++i)
        {
            const Hit &h = mHits[i];
            const Rect &r = h.rect;
            const double a = dim * (h.fullOnly ? fullOnlyLit() : timeLit(h));
            const double hv = locked(h) ? 0.0 : std::max(mHover.amount((int)i), mHeld == (int)i ? 1.0 : 0.0);
            const double lit = i < mLit.size() ? mLit[i].value() : 0.0;
            const bool numeric = h.kind == Kind::Knob || h.kind == Kind::Slider || h.kind == Kind::Fader;
            const double n = numeric ? norm(h.param, live(h.param)) : 0.0;
            const std::string value = !numeric ? std::string() : h.fullOnly && mMode.value() < 0.5 ? tr(N_("Full only")) : valueText(h.param, live(h.param));
            if (h.kind == Kind::Knob)
            {
                const double rad = knobRadius(h.size), cx = r.x + 0.5 * r.w, cy = r.y + 0.5 * (r.h - (2.0 * rad + 34.0)) + rad;
                const double w = h.size >= 2 ? 6.0 : h.size == 1 ? 4.0 : 3.0, ang = kArcFrom + (kArcTo - kArcFrom) * n;
                if (hv > 0.001) drawCircle(t, cx, cy, rad + 6.0, Paint::filled(palette::whiteAlpha(0.05 * hv)));
                drawCircle(t, cx, cy, rad - w - 3.0, Paint::filled(palette::whiteAlpha(0.05)));
                arc(t, cx, cy, rad, kArcFrom, kArcTo, aether::track(), w);
                arc(t, cx, cy, rad, kArcFrom, ang, aether::a(hue, a), w);
                const double inner = std::max(3.0, rad - w - 14.0), outer = rad - w - 4.0;
                t.setStroke(aether::a(aether::thumb(), a), h.size >= 2 ? 3.0 : 2.0);
                t.beginPath();
                t.moveTo(cx + inner * std::cos(ang), cy + inner * std::sin(ang));
                t.lineTo(cx + outer * std::cos(ang), cy + outer * std::sin(ang));
                t.strokePath();
                caps(t, tr(h.label), cx, cy + rad + 14.0, fade(palette::mutedForeground(), a), 1, h.size >= 2 ? 9.0 : h.size == 1 ? 8.0 : 7.5);
                centred(t, value, cx, cy + rad + (h.size >= 2 ? 30.0 : 27.0), h.size >= 2 ? 13.0 : h.size == 1 ? 10.5 : 9.5, font::mono(), fade(palette::foreground(), a));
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
                if (h.label[0]) caps(t, tr(h.label), r.x + 0.5 * r.w, r.y + 13.0, aether::a(hue, 0.85 * in), 1);
                drawRoundedRect(t, f, radius::pill(), Paint::filled(aether::track()));
                const double fy = f.bottom() - n * f.h;
                // a gain that goes both ways is filled from its 0 dB, which is marked; an amount from the bottom
                const ParamSpec *fs = spec(h.param);
                const bool both = fs && fs->min < 0.0 && fs->max > 0.0;
                const double from = both ? f.bottom() - norm(h.param, 0.0) * f.h : f.bottom(), ya = std::min(fy, from), yb = std::max(fy, from);
                if (both) drawRoundedRect(t, Rect{f.x - 8.0, std::round(from) - 0.5, 20.0, 1.0}, 0.0, Paint::filled(palette::whiteAlpha(0.25 * a)));
                if (yb - ya > 0.5) drawRoundedRect(t, Rect{f.x, ya, f.w, yb - ya}, radius::pill(), Paint::filled(aether::a(hue, a)));
                if (hv > 0.001) drawRoundedRect(t, Rect{f.x - 16.0, fy - 9.0, 36.0, 18.0}, radius::control(), Paint::filled(palette::whiteAlpha(0.10 * hv)));
                drawRoundedRect(t, Rect{f.x - 12.0, fy - 5.0, 28.0, 10.0}, radius::hairline(), Paint::filled(aether::a(aether::thumb(), a)));
                centred(t, value, r.x + 0.5 * r.w, r.bottom() - 15.0, 10.5, font::mono(), fade(palette::foreground(), a));
            }
            else if (h.kind == Kind::Stepper)
            {
                // ◀ the choice ▶ — drawn: the font has no arrows
                const ParamSpec *sp = spec(h.param);
                const int cur = (int)std::lround(mAccess.value(h.param));
                const std::string word = sp && cur >= 0 && cur < (int)sp->choices.size() ? sp->choices[(size_t)cur] : std::string();
                drawRoundedRect(t, r, radius::control(), Paint::filled(aether::a(hue, (0.14 + 0.06 * hv) * in)));
                triangle(t, r.x + 11.0, r.y + 0.5 * r.h, 4.0, true, aether::a(hue, a));
                triangle(t, r.right() - 11.0, r.y + 0.5 * r.h, 4.0, false, aether::a(hue, a));
                centred(t, textfit::ellipsize(t, word, r.w - 40.0, 12.0, font::sansSemiBold()), r.x + 0.5 * r.w, r.y + 0.5 * r.h, 12.0, font::sansSemiBold(), fade(palette::foreground(), a));
            }
            else if (h.kind == Kind::Chip)
            {
                // a note of the scale: a key, lit when it is in; the key's own cannot be taken out
                const bool root = h.index == 0;
                drawRoundedRect(t, r, radius::hairline(), Paint::filled(lerpColor(aether::track(), aether::a(hue, root ? 1.0 : 0.8), lit)));
                if (hv > 0.001) drawRoundedRect(t, r, radius::hairline(), Paint::filled(palette::whiteAlpha(0.12 * hv)));
                const char *name = kNotes[(key + h.index) % 12];
                centred(t, name, r.x + 0.5 * r.w, r.bottom() - 12.0, std::strlen(name) > 1 ? 7.5 : 9.0, font::sansSemiBold(),
                        fade(lerpColor(palette::mutedForeground(), aether::ink(), lit), a / std::max(0.01, dim) * (0.4 + 0.6 * in)));
                if (root) drawCircle(t, r.x + 0.5 * r.w, r.y + 9.0, 2.0, Paint::filled(aether::a(aether::ink(), in)));
            }
            else if (h.kind == Kind::Seg)
            {
                const ParamSpec *sp = spec(h.param);
                const double asleep = h.fullOnly ? 1.0 - std::clamp((fullOnlyLit() - 0.35) / 0.65, 0.0, 1.0) : 0.0; // 1 in Realtime
                if (h.index == 0)
                {
                    // the row's ground; its name over it, or to its left when the row is a short one
                    Rect all = r;
                    for (const Hit &o : mHits)
                        if (o.kind == Kind::Seg && o.param == h.param) { all.w = std::max(all.w, o.rect.right() - all.x); all.h = std::max(all.h, o.rect.bottom() - all.y); }
                    drawRoundedRect(t, all, radius::control(), Paint::filled(palette::segmentedBg()));
                    if (h.fullOnly && all.h < 28.0) caps(t, tr(h.label), all.x - 58.0, all.y + 0.5 * all.h, fade(palette::mutedForeground(), a), 0, 7.5);
                    else if (h.label[0]) caps(t, tr(h.label), all.x + 2.0, all.y - 10.0, fade(palette::mutedForeground(), a));
                    // asleep, the row says why in place of its choices
                    if (asleep > 0.001) centred(t, tr(N_("Full only")), all.x + 0.5 * all.w, all.y + 0.5 * all.h, 9.5, font::mono(), fade(palette::mutedForeground(), asleep * in));
                }
                const Rect q{r.x + 2.0, r.y + 2.0, r.w - 4.0, r.h - 4.0};
                const double awake = 1.0 - asleep;
                if (lit * awake > 0.001) drawRoundedRect(t, q, radius::hairline(), Paint::filled(aether::a(hue, lit * awake * dim * timeLit(h))));
                if (hv > 0.001) drawRoundedRect(t, q, radius::hairline(), Paint::filled(palette::whiteAlpha(0.08 * hv * (1.0 - lit))));
                const std::string word = sp && h.index < (int)sp->choices.size() ? sp->choices[(size_t)h.index] : std::string();
                if (awake > 0.001) centred(t, word, r.x + 0.5 * r.w, r.y + 0.5 * r.h, 10.0, font::sansSemiBold(), fade(lerpColor(palette::mutedForeground(), aether::ink(), lit), awake * dim * timeLit(h)));
            }
            else if (h.kind == Kind::Switch)
            {
                const Rect p{r.right() - 32.0, r.y + 0.5 * (r.h - 18.0), 32.0, 18.0};
                if (hv > 0.001) drawRoundedRect(t, r, radius::control(), Paint::filled(palette::whiteAlpha(0.05 * hv)));
                caps(t, tr(h.label), r.x + 2.0, r.y + 0.5 * r.h, fade(palette::mutedForeground(), a));
                if (h.fullOnly && mMode.value() < 0.999) // asleep in Realtime: it says why, beside itself
                {
                    const std::string why = tr(N_("Full only"));
                    text(t, why, p.x - 6.0 - t.measureText(why, 9.0, font::mono()), r.y + 0.5 * r.h, 9.0, font::mono(), fade(palette::mutedForeground(), (1.0 - mMode.value()) * dim));
                }
                drawRoundedRect(t, p, radius::pill(), Paint::filled(lerpColor(aether::track(), aether::a(hue, a), lit)));
                drawCircle(t, p.x + 9.0 + (p.w - 18.0) * lit, p.y + 0.5 * p.h, 6.0, Paint::filled(lerpColor(aether::thumb(), aether::ink(), lit)));
            }
        }
    }
}
}
