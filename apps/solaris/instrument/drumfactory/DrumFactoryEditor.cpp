#include "DrumFactoryEditor.h"
#include "../../../interstellar/app/widgets/TextFit.h"
#include "../../../../core/DigitalSignalProcessing/src/instrument/DrumFactory.h" // the recipes and the fade: the engine's own
#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>

namespace arstro
{
namespace solaris_ui
{
    using namespace artboard;
    namespace textfit = interstellar_v1::textfit;

    namespace
    {
        constexpr double kX0 = 208.0, kX1 = 1108.0;           // the main column
        constexpr double kRulerY = 58.0, kRulerH = 20.0;
        constexpr double kWaveY = 80.0, kWaveH = 250.0;
        constexpr double kToneTitleY = 340.0, kToneY = 366.0, kToneH = 140.0;
        constexpr double kOverY = 516.0, kOverH = 36.0;
        constexpr double kSliderY = 566.0;
        constexpr double kKeysY = 612.0, kKeysH = 96.0;
        constexpr int kKey0 = 24, kKeyN = 25;                 // C1 … C3
        constexpr double kMinSpan = 48.0;                     // samples: the closest the view comes
        const char *kNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        double hzOf(double n) { return 440.0 * std::pow(2.0, (n - 69.0) / 12.0); }
        double noteOf(double f) { return 69.0 + 12.0 * std::log2(f / 440.0); }
        bool black(int n) { const int s = ((n % 12) + 12) % 12; return s == 1 || s == 3 || s == 6 || s == 8 || s == 10; }
        Color fade(Color c, double a) { c.a *= a; return c; }
        /** A note's colour on the ruler and the lane: its pitch class round the wheel, muted to sit in the dark. */
        Color hueOf(double note)
        {
            const double h = std::fmod((((int)std::lround(note) % 12) + 12) % 12 * 30.0 + 18.0, 360.0) / 60.0, s = 0.55, l = 0.52;
            const double c = (1.0 - std::fabs(2.0 * l - 1.0)) * s, x = c * (1.0 - std::fabs(std::fmod(h, 2.0) - 1.0)), m = l - c / 2.0;
            double r = 0, g = 0, b = 0;
            if (h < 1) { r = c; g = x; } else if (h < 2) { r = x; g = c; } else if (h < 3) { g = c; b = x; }
            else if (h < 4) { g = x; b = c; } else if (h < 5) { r = x; b = c; } else { r = c; b = x; }
            return Color{r + m, g + m, b + m, 1.0};
        }
        void line(IRenderTarget &t, double x0, double y0, double x1, double y1, const Color &c, double w = 1.0)
        {
            t.setStroke(c, w);
            t.beginPath(); t.moveTo(x0, y0); t.lineTo(x1, y1); t.strokePath();
        }
        struct Button { std::string name, label; Rect r; };
        /** The bar's controls, left to right: what each is called (for a test), what it says, where it is. */
        std::vector<Button> barButtons()
        {
            std::vector<Button> b;
            double x = 208.0;
            auto add = [&](const char *name, const char *label, double w) { b.push_back({name, label, Rect{x, 9.0, w, 26.0}}); x += w + 4.0; };
            add("play", "Play", 60); x += 8;
            add("blank", "New blank", 72);
            add("pencil", "Pencil", 54); add("smooth", "Smooth", 58); add("level", "Level", 48); add("fade", "Fade out", 62);
            add("shape", "", 84); add("nofade", "No fade", 56); x += 8;
            add("normalize", "Normalize", 72);
            // the guide and the root: a step either side of a readout, at the right
            x = kX1 - 244.0;
            add("guide-", "", 20); x += 74; add("guide+", "", 20); x += 12;
            add("root-", "", 20); x += 74; add("root+", "", 20);
            return b;
        }
        std::vector<Button> toneButtons()
        {
            std::vector<Button> b;
            double x = kX1 - 330.0;
            auto add = [&](const char *name, const char *label, double w) { b.push_back({name, label, Rect{x, kToneTitleY - 2.0, w, 24.0}}); x += w + 6.0; };
            add("snap", "Snap all to notes", 120); add("even", "Even out", 70); add("tail", "Tail to one note", 108);
            return b;
        }
        const char *kShapes[4] = {"smooth", "linear", "fast", "slow"};
    }

    DrumFactoryEditor::DrumFactoryEditor(DrumAccess &access) : mA(access)
    {
        clipToBounds = true;
        width.set(kWidth);
        height.set(kHeight);
        pull();
    }

    int DrumFactoryEditor::root() const { return (int)std::lround(mA.value("root")); }
    int DrumFactoryEditor::kickCount() const { return (int)DrumFactory::kicks().size(); }

    std::string DrumFactoryEditor::noteName(double note) const
    {
        const int n = (int)std::lround(note);
        return std::string(kNames[((n % 12) + 12) % 12]) + std::to_string(n / 12 - 1 - (n < 0 && n % 12 ? 1 : 0));
    }

    // ── the sound ───────────────────────────────────────────────────────────────────────────

    void DrumFactoryEditor::pull()
    {
        mWork = mA.sample();
        mRate = mA.sampleRate() > 0.0 ? mA.sampleRate() : 48000.0;
        mRevision = mA.sampleRevision();
        mCyclesDirty = true;
        if (mViewSpan <= 1.0 || mViewSpan > (double)mWork.size()) { mViewA = 0.0; mViewSpan = std::max(kMinSpan, (double)mWork.size()); }
        clampView();
        mWaveIn.set(0.35);                                     // a sound replaced from outside fades in (design rule §1)
        mWaveIn.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, mNowMs);
    }

    void DrumFactoryEditor::commitWork()
    {
        mCyclesDirty = true;
        mA.commit(mWork, mRate, drawnRoot(root()));
        mRevision = mA.sampleRevision();                       // our own: no fade-in for what the hand just did
    }

    const std::vector<DrumFactoryEditor::Cycle> &DrumFactoryEditor::cycles() const
    {
        if (!mCyclesDirty) return mCycles;
        mCycles.clear();
        long last = -1;
        for (long i = 1; i < (long)mWork.size(); ++i)
            if (mWork[(size_t)i - 1] < 0.0f && mWork[(size_t)i] >= 0.0f)
            {
                if (last >= 0 && i - last > 20) mCycles.push_back({last, i, noteOf(mRate / (double)(i - last))});
                last = i;
            }
        mCyclesDirty = false;
        return mCycles;
    }

    int DrumFactoryEditor::drawnRoot(int fallback) const
    {
        const auto &cs = cycles();
        if (cs.empty()) return fallback;
        std::vector<double> tail;
        for (size_t k = cs.size() - std::min<size_t>(6, cs.size()); k < cs.size(); ++k) tail.push_back(cs[k].note);
        std::sort(tail.begin(), tail.end());
        return std::clamp((int)std::lround(tail[tail.size() / 2]), 12, 96);
    }

    void DrumFactoryEditor::retune(const std::function<double(const Cycle &, int)> &target)
    {
        // each cycle resampled to its target note's length (a straight line between samples); the rest kept
        const auto cs = cycles();
        if (cs.empty()) return;
        std::vector<float> out(mWork.begin(), mWork.begin() + cs.front().a);
        for (size_t k = 0; k < cs.size(); ++k)
        {
            const Cycle &c = cs[k];
            const double want = target(c, (int)k);
            const long len0 = c.b - c.a, len1 = std::isnan(want) ? len0 : std::max(8L, (long)std::lround(mRate / hzOf(want)));
            for (long i = 0; i < len1; ++i)
            {
                const double x = (double)i * (double)len0 / (double)len1;
                const long j = (long)x;
                const double f = x - (double)j;
                const float a = mWork[(size_t)(c.a + j)], b = mWork[(size_t)std::min<long>(c.a + j + 1, (long)mWork.size() - 1)];
                out.push_back((float)(a + (b - a) * f));
            }
        }
        out.insert(out.end(), mWork.begin() + cs.back().b, mWork.end());
        const double ratio = (double)out.size() / std::max<double>(1.0, (double)mWork.size());
        mWork.swap(out);
        mCyclesDirty = true;
        if (mA.value("fade.length") > 0.0) // the fade stays on the same part of the sound
        {
            mA.set("fade.start", std::round(mA.value("fade.start") * ratio));
            mA.set("fade.length", std::round(mA.value("fade.length") * ratio));
        }
        clampView();
    }

    void DrumFactoryEditor::loadKick(int k)
    {
        const auto &kick = DrumFactory::kicks()[(size_t)k];
        mRate = mA.sampleRate() > 0.0 ? mA.sampleRate() : 48000.0;
        mWork = DrumFactory::renderKick(kick, mRate);
        mCyclesDirty = true;
        mViewA = 0.0;
        mViewSpan = (double)mWork.size();
        if (mA.value("fade.length") > 0.0) mA.set("fade.length", 0.0); // a kick starts with no fade (a line only when there was one)
        mA.commit(mWork, mRate, kick.root());
        mRevision = mA.sampleRevision();
        mA.play(kick.root(), 110);
    }

    double DrumFactoryEditor::fadeA() const { return mFading ? std::min(mFadeFrom, mFadeTo) : mA.value("fade.start") * mRate / 1000.0; }
    double DrumFactoryEditor::fadeB() const
    {
        return mFading ? std::max(mFadeFrom, mFadeTo) : (mA.value("fade.start") + mA.value("fade.length")) * mRate / 1000.0;
    }

    // ── the view ────────────────────────────────────────────────────────────────────────────

    Rect DrumFactoryEditor::waveRect() const { return Rect{kX0, kWaveY, kX1 - kX0, kWaveH}; }
    Rect DrumFactoryEditor::toneRect() const { return Rect{kX0, kToneY, kX1 - kX0, kToneH}; }
    Rect DrumFactoryEditor::overviewRect() const { return Rect{kX0, kOverY, kX1 - kX0, kOverH}; }
    double DrumFactoryEditor::xOfSample(double i) const { return kX0 + (i - mViewA) / mViewSpan * (kX1 - kX0); }
    double DrumFactoryEditor::sampleAt(double x) const { return mViewA + (x - kX0) / (kX1 - kX0) * mViewSpan; }

    void DrumFactoryEditor::clampView()
    {
        const double n = std::max(kMinSpan, (double)mWork.size());
        mViewSpan = std::clamp(mViewSpan, kMinSpan, n);
        mViewA = std::clamp(mViewA, 0.0, n - mViewSpan);
    }

    void DrumFactoryEditor::zoomAt(double x, double factor)
    {
        // the sample under the pointer stays under the pointer
        const double at = sampleAt(x);
        mViewSpan *= factor;
        clampView();
        mViewA = at - (x - kX0) / (kX1 - kX0) * mViewSpan;
        clampView();
    }

    void DrumFactoryEditor::wheel(Point local, double notches, bool ctrl)
    {
        if (local.x < kX0 - 6.0)
        {
            // R-UI-27: over the list — it scrolls, a row a notch, never past its ends
            const double most = std::max(0.0, kindRows() * 28.0 - listRect().h);
            mListScroll = std::clamp(mListScroll - notches * 28.0, 0.0, most);
            return;
        }
        if (ctrl) zoomAt(std::clamp(local.x, kX0, kX1), std::pow(1.25, -notches)); // wheel up: closer
        else { mViewA -= notches * mViewSpan * 0.12; clampView(); }
    }

    Rect DrumFactoryEditor::toolRect(const std::string &name) const
    {
        for (const auto &b : barButtons())
            if (b.name == name) return b.r;
        for (const auto &b : toneButtons())
            if (b.name == name) return b.r;
        return Rect{};
    }
    // R-UI-27: over a hundred recipes — the list shows one kind at a time, scrolled by the wheel
    Rect DrumFactoryEditor::listRect() const { return Rect{12.0, 76.0, 184.0, 18 * 28.0}; } // to the root's readout under it
    Rect DrumFactoryEditor::kindRect(int dir) const
    {
        return dir < 0 ? Rect{12.0, 50.0, 22.0, 20.0} : dir > 0 ? Rect{174.0, 50.0, 22.0, 20.0} : Rect{36.0, 50.0, 136.0, 20.0};
    }
    std::string DrumFactoryEditor::kindName() const { return DrumFactory::kinds()[(size_t)mKind]; }
    int DrumFactoryEditor::kindRows() const
    {
        int n = 0;
        for (const auto &k : DrumFactory::kicks()) n += k.kind == kindName() ? 1 : 0;
        return n;
    }
    void DrumFactoryEditor::setKind(int k)
    {
        const int n = (int)DrumFactory::kinds().size();
        mKind = ((k % n) + n) % n;
        mListScroll = 0.0;
    }
    Rect DrumFactoryEditor::kickRect(int k) const
    {
        const auto &all = DrumFactory::kicks();
        if (k < 0 || k >= (int)all.size() || all[(size_t)k].kind != kindName()) return Rect{};
        int row = 0;
        for (int i = 0; i < k; ++i) row += all[(size_t)i].kind == kindName() ? 1 : 0;
        const Rect l = listRect();
        const Rect r{l.x, l.y + row * 28.0 - mListScroll, l.w, 26.0};
        return r.y < l.y - 0.5 || r.bottom() > l.bottom() + 0.5 ? Rect{} : r;
    }
    Rect DrumFactoryEditor::sliderRect(const std::string &param) const
    {
        const int i = param == "tune" ? 0 : param == "volume" ? 1 : param == "velocity" ? 2 : -1;
        return i < 0 ? Rect{} : Rect{kX0 + 70.0 + i * 300.0, kSliderY + 9.0, 150.0, 16.0};
    }
    Rect DrumFactoryEditor::keyRect(int note) const
    {
        if (note < kKey0 || note >= kKey0 + kKeyN) return Rect{};
        int whites = 0;
        for (int n = kKey0; n < kKey0 + kKeyN; ++n) whites += black(n) ? 0 : 1;
        const double ww = (kX1 - kX0) / whites;
        int w = 0;
        for (int n = kKey0; n < note; ++n) w += black(n) ? 0 : 1;
        if (!black(note)) return Rect{kX0 + w * ww, kKeysY, ww, kKeysH};
        return Rect{kX0 + w * ww - ww * 0.31, kKeysY, ww * 0.62, kKeysH * 0.6};
    }

    // ── editing ─────────────────────────────────────────────────────────────────────────────

    void DrumFactoryEditor::editAt(Point local, bool first)
    {
        if (mWork.empty()) return;
        const double mid = kWaveY + kWaveH * 0.5, amp = kWaveH * 0.5 - 8.0;
        const long n = (long)mWork.size();
        const long i = std::clamp((long)std::lround(sampleAt(local.x)), 0L, n - 1);
        const double v = std::clamp((mid - local.y) / amp, -1.0, 1.0);
        const long li = first || !mHasLast ? i : std::clamp((long)std::lround(sampleAt(mLast.x)), 0L, n - 1);
        const double lv = first || !mHasLast ? v : mLastValue;
        const long lo = std::min(i, li), hi = std::max(i, li);
        if (mTool == Tool::Pencil)
            for (long k = lo; k <= hi; ++k)
            {
                const double tk = hi == lo ? 1.0 : (double)(k - li) / (double)(i - li);
                mWork[(size_t)k] = (float)(lv + (v - lv) * tk);
            }
        else if (mTool == Tool::Smooth)
        {
            const long reach = std::max(4L, (long)std::lround(mViewSpan / (kX1 - kX0) * 6.0));
            for (int pass = 0; pass < 3; ++pass)
                for (long k = std::max(1L, lo - reach); k < std::min(n - 1, hi + reach); ++k)
                    mWork[(size_t)k] = (mWork[(size_t)k - 1] + 2.0f * mWork[(size_t)k] + mWork[(size_t)k + 1]) / 4.0f;
        }
        else if (mTool == Tool::Level && !first)
        {
            const double gain = std::exp((mLast.y - local.y) / 120.0); // up: louder
            const long reach = std::max(40L, (long)std::lround(mViewSpan / (kX1 - kX0) * 40.0));
            for (long k = std::max(0L, i - reach); k < std::min(n, i + reach); ++k)
                mWork[(size_t)k] = (float)std::clamp(mWork[(size_t)k] * gain, -1.0, 1.0);
        }
        mCyclesDirty = true;
        mLast = local;
        mLastValue = v;
        mHasLast = true;
    }

    void DrumFactoryEditor::press(const std::string &name)
    {
        if (name == "play") mA.play(root(), 110);
        else if (name == "pencil") mTool = Tool::Pencil;
        else if (name == "smooth") mTool = Tool::Smooth;
        else if (name == "level") mTool = Tool::Level;
        else if (name == "fade") mTool = Tool::Fade;
        else if (name == "shape") mA.set("fade.shape", (double)(((int)std::lround(mA.value("fade.shape")) + 1) % 4));
        else if (name == "nofade") mA.set("fade.length", 0.0);
        else if (name == "blank")
        {
            // silence to draw into, and a guide to draw against
            mWork.assign((size_t)std::lround(0.45 * mRate), 0.0f);
            mViewA = 0.0;
            mViewSpan = std::max(kMinSpan, mRate * 0.06); // a few cycles of a low note: room for a hand
            if (!mGuide) mGuide = root();
            if (mA.value("fade.length") > 0.0) mA.set("fade.length", 0.0);
            commitWork();
        }
        else if (name == "normalize")
        {
            float peak = 0.0f;
            for (float x : mWork) peak = std::max(peak, std::fabs(x));
            if (peak > 0.0f)
                for (auto &x : mWork) x *= 0.95f / peak;
            commitWork();
        }
        else if (name == "snap") { retune([](const Cycle &c, int) { return std::round(c.note); }); commitWork(); }
        else if (name == "even")
        {
            std::vector<double> ns;
            for (const auto &c : cycles()) ns.push_back(c.note);
            retune([ns](const Cycle &, int k) {
                const int n = (int)ns.size();
                return (ns[(size_t)std::max(0, k - 1)] + 2.0 * ns[(size_t)k] + ns[(size_t)std::min(n - 1, k + 1)]) / 4.0;
            });
            commitWork();
        }
        else if (name == "tail")
        {
            const int r = drawnRoot(root()), from = (int)(cycles().size() * 0.35);
            retune([r, from](const Cycle &, int k) { return k >= from ? (double)r : std::numeric_limits<double>::quiet_NaN(); });
            commitWork();
        }
        else if (name == "guide-") mGuide = mGuide <= 24 ? 0 : mGuide - 1;
        else if (name == "guide+") mGuide = mGuide == 0 ? 24 : std::min(72, mGuide + 1);
        else if (name == "root-") mA.set("root", std::max(12, root() - 1));
        else if (name == "root+") mA.set("root", std::min(96, root() + 1));
    }

    bool DrumFactoryEditor::handleGesture(const Gesture &g, const Point &local)
    {
        const Rect wave = waveRect(), tone = toneRect(), over = overviewRect();
        switch (g.type)
        {
        case Gesture::Type::Move:
            mHover = wave.contains(local) ? sampleAt(local.x) : -1.0;
            return true;
        case Gesture::Type::Scroll:
            wheel(local, -g.delta.y / 40.0, g.ctrl);
            return true;
        case Gesture::Type::Down:
        {
            mDown = local;
            mHasLast = false;
            mMode = Mode::None;
            if (g.ctrl && (wave.contains(local) || tone.contains(local) || over.contains(local))) { mMode = Mode::Pan; mPanStart = mViewA; return true; }
            if (over.contains(local))
            {
                mMode = Mode::Overview;
                mViewA = (local.x - kX0) / (kX1 - kX0) * (double)mWork.size() - mViewSpan * 0.5;
                clampView();
                return true;
            }
            if (wave.contains(local))
            {
                mMode = Mode::Draw;
                if (mTool == Tool::Fade) { mFading = true; mFadeFrom = mFadeTo = std::clamp(sampleAt(local.x), 0.0, (double)mWork.size()); }
                else editAt(local, true);
                return true;
            }
            if (tone.contains(local)) { mMode = Mode::Tone; return handleGesture(Gesture{Gesture::Type::Drag, g.pos, g.pos}, local); }
            for (const char *p : {"tune", "volume", "velocity"})
                if (Rect r = sliderRect(p); Rect{r.x - 4, r.y - 6, r.w + 8, r.h + 12}.contains(local)) { mMode = Mode::Slider; mSlider = p; return handleGesture(Gesture{Gesture::Type::Drag, g.pos, g.pos}, local); }
            for (int n = kKey0; n < kKey0 + kKeyN; ++n) // the black keys first: they lie over the white
                if (black(n) && keyRect(n).contains(local)) { mA.play(n, 110); return true; }
            for (int n = kKey0; n < kKey0 + kKeyN; ++n)
                if (!black(n) && keyRect(n).contains(local)) { mA.play(n, 110); return true; }
            return true;
        }
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
            if (mMode == Mode::Pan)
            {
                mViewA = mPanStart - (local.x - mDown.x) / (kX1 - kX0) * mViewSpan; // the sound follows the hand
                clampView();
            }
            else if (mMode == Mode::Overview)
            {
                mViewA = (local.x - kX0) / (kX1 - kX0) * (double)mWork.size() - mViewSpan * 0.5;
                clampView();
            }
            else if (mMode == Mode::Draw)
            {
                if (mFading) mFadeTo = std::clamp(sampleAt(local.x), 0.0, (double)mWork.size());
                else editAt(local, false);
            }
            else if (mMode == Mode::Tone)
            {
                // the cycle under the pointer onto the note under it (Alt: between notes)
                const auto &cs = cycles();
                if (cs.empty()) return true;
                double lo = 1e9, hi = -1e9;
                for (const auto &c : cs) { lo = std::min(lo, c.note); hi = std::max(hi, c.note); }
                lo = std::floor(lo) - 3.0; hi = std::ceil(hi) + 3.0;
                if (hi - lo < 14.0) hi = lo + 14.0;
                const double note = lo + (kToneY + kToneH - 8.0 - local.y) / (kToneH - 16.0) * (hi - lo), want = g.alt ? note : std::round(note);
                const double at = sampleAt(local.x);
                for (size_t k = 0; k < cs.size(); ++k)
                    if (at >= cs[k].a && at < cs[k].b && std::fabs(cs[k].note - want) > 0.004)
                    {
                        const int hit = (int)k;
                        retune([hit, want](const Cycle &, int i) { return i == hit ? want : std::numeric_limits<double>::quiet_NaN(); });
                        break;
                    }
            }
            else if (mMode == Mode::Slider)
            {
                const Rect r = sliderRect(mSlider);
                const double u = std::clamp((local.x - r.x) / r.w, 0.0, 1.0);
                const double lo = mSlider == "tune" ? -100.0 : mSlider == "volume" ? -60.0 : 0.0, hi = mSlider == "tune" ? 100.0 : mSlider == "volume" ? 6.0 : 1.0;
                const double v = lo + (hi - lo) * u;
                mA.set(mSlider, mSlider == "velocity" ? std::round(v * 100.0) / 100.0 : std::round(v * 10.0) / 10.0);
            }
            return true;
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            if (mMode == Mode::Draw)
            {
                if (mFading)
                {
                    // the fade: from where the hand went down to where it came up — kept apart from the samples
                    const double a = fadeA(), b = fadeB();
                    mFading = false;
                    if (b - a > mRate * 0.002)
                    {
                        mA.set("fade.start", std::round(a / mRate * 1000.0 * 10.0) / 10.0);
                        mA.set("fade.length", std::round((b - a) / mRate * 1000.0 * 10.0) / 10.0);
                    }
                }
                else commitWork();
            }
            else if (mMode == Mode::Tone) { commitWork(); mA.play(root(), 110); }
            mMode = Mode::None;
            return true;
        case Gesture::Type::Click:
            for (const auto &b : barButtons())
                if (b.r.contains(local)) { press(b.name); return true; }
            for (const auto &b : toneButtons())
                if (b.r.contains(local)) { press(b.name); return true; }
            if (kindRect(-1).contains(local)) { setKind(mKind - 1); return true; }
            if (kindRect(1).contains(local)) { setKind(mKind + 1); return true; }
            for (int k = 0; k < kickCount(); ++k)
                if (kickRect(k).contains(local)) { loadKick(k); return true; }
            return true;
        default:
            return false;
        }
    }

    void DrumFactoryEditor::advance(double nowMs)
    {
        mNowMs = nowMs;
        if (mA.sampleRevision() != mRevision && mMode != Mode::Draw && mMode != Mode::Tone) pull(); // replaced outside (a preset, undo)
        mWaveIn.update(nowMs);
        Segment::advance(nowMs);
    }

    // ── paint ───────────────────────────────────────────────────────────────────────────────

    void DrumFactoryEditor::onPaint(IRenderTarget &t) const
    {
        const double W = width.value(), H = height.value();
        drawRoundedRect(t, Rect{0, 0, W, H}, 0.0, Paint::filled(palette::background()));
        line(t, 0, 44.5, W, 44.5, palette::border());
        line(t, 200.5, 45, 200.5, H, palette::border());
        // the name, and the maker's
        t.setFill(palette::foreground());
        t.drawText("DRUM FACTORY", 16.0, 22.0, 13.0, font::sansSemiBold(), 0.12 * 13.0);
        t.setFill(palette::mutedForeground());
        t.drawText("by arstro", 16.0, 35.0, 9.5, font::sans());
        drawCircle(t, 66.0, 31.5, 2.0, Paint::filled(palette::primary()));
        // the bar
        auto arrow = [&](const Rect &r, int dir, const Color &c) {
            // a step: a triangle (the embedded face has no arrows)
            const double cx = r.x + r.w * 0.5, cy = r.y + r.h * 0.5;
            t.setFill(c);
            t.beginPath(); t.moveTo(cx + 3.5 * dir, cy); t.lineTo(cx - 2.5 * dir, cy - 4.0); t.lineTo(cx - 2.5 * dir, cy + 4.0); t.closePath();
            t.fillPath();
        };
        auto button = [&](const Button &b, bool lit, const std::string &label) {
            drawRoundedRect(t, b.r, radius::control(), Paint::filledStroked(lit ? palette::primaryAlpha(0.18) : palette::card(), lit ? palette::primary() : palette::border(), 1.0));
            if (label.empty()) { arrow(b.r, b.name.back() == '-' ? -1 : 1, palette::foreground()); return; }
            const std::string s = textfit::ellipsize(t, label, b.r.w - 8.0, 11.0, font::sans());
            t.setFill(lit ? palette::foreground() : palette::foreground());
            t.drawText(s, b.r.x + (b.r.w - t.measureText(s, 11.0, font::sans())) * 0.5, textfit::baseline(b.r.y + b.r.h * 0.5, 11.0), 11.0, font::sans());
        };
        const int shape = std::clamp((int)std::lround(mA.value("fade.shape")), 0, 3);
        for (const auto &b : barButtons())
        {
            const bool lit = (b.name == "pencil" && mTool == Tool::Pencil) || (b.name == "smooth" && mTool == Tool::Smooth) ||
                             (b.name == "level" && mTool == Tool::Level) || (b.name == "fade" && mTool == Tool::Fade) || b.name == "play";
            if (b.name == "play")
            {
                drawRoundedRect(t, b.r, radius::control(), Paint::filled(palette::primary()));
                const double tw = t.measureText(b.label, 11.0, font::sansSemiBold()), x0 = b.r.x + (b.r.w - tw - 12.0) * 0.5;
                arrow(Rect{x0 - 2.0, b.r.y, 10.0, b.r.h}, 1, palette::primaryForeground());
                t.setFill(palette::primaryForeground());
                t.drawText(b.label, x0 + 12.0, textfit::baseline(b.r.y + b.r.h * 0.5, 11.0), 11.0, font::sansSemiBold());
                continue;
            }
            button(b, lit && b.name != "play", b.name == "shape" ? std::string("fade: ") + kShapes[shape] : b.label);
        }
        // the guide's and the root's readouts between their steps
        auto readout = [&](const char *label, const std::string &value, const Rect &left) {
            const Rect r{left.right() + 3.0, left.y, 68.0, left.h};
            drawRoundedRect(t, r, radius::control(), Paint::filledStroked(surface::screenBg(), palette::border(), 1.0));
            t.setFill(palette::mutedForeground());
            t.drawText(label, r.x + 7.0, textfit::baseline(r.y + r.h * 0.5, 8.5), 8.5, font::sansSemiBold(), 0.1 * 8.5);
            t.setFill(palette::primary());
            t.drawText(value, r.right() - 7.0 - t.measureText(value, 11.0, font::mono()), textfit::baseline(r.y + r.h * 0.5, 11.0), 11.0, font::mono());
        };
        readout("GUIDE", mGuide ? noteName(mGuide) : std::string("off"), toolRect("guide-"));
        readout("ROOT", noteName(root()), toolRect("root-"));
        // the recipes, one kind at a time (R-UI-27): its name between two steps, then its list
        for (int dir = -1; dir <= 1; dir += 2)
        {
            const Rect st = kindRect(dir);
            drawRoundedRect(t, st, radius::control(), Paint::filledStroked(surface::screenBg(), palette::border(), 1.0));
            const double ax = st.x + st.w * 0.5, ay = st.y + st.h * 0.5;
            t.setFill(palette::mutedForeground());
            t.beginPath(); t.moveTo(ax + 3.5 * dir, ay); t.lineTo(ax - 2.5 * dir, ay - 4.5); t.lineTo(ax - 2.5 * dir, ay + 4.5); t.closePath();
            t.fillPath();
        }
        {
            const Rect kr = kindRect(0);
            std::string kn = kindName();
            for (auto &c : kn) c = (char)std::toupper((unsigned char)c);
            kn += "  \xC2\xB7  " + std::to_string(kindRows());
            t.setFill(palette::primary());
            t.drawText(kn, kr.x + (kr.w - t.measureText(kn, 9.5, font::sansSemiBold()) - (double)kn.size() * 0.14 * 9.5) * 0.5, textfit::baseline(kr.y + kr.h * 0.5, 9.5), 9.5,
                       font::sansSemiBold(), 0.14 * 9.5);
        }
        for (int k = 0; k < kickCount(); ++k)
        {
            const Rect r = kickRect(k);
            if (r.w <= 0.0) continue;
            const auto &kk = DrumFactory::kicks()[(size_t)k];
            t.setFill(palette::foreground());
            t.drawText(textfit::ellipsize(t, kk.name, r.w - 44.0, 11.5, font::sans()), r.x + 6.0, textfit::baseline(r.y + r.h * 0.5, 11.5), 11.5, font::sans());
            const std::string tag = kk.tuned() ? noteName(kk.root()) : kk.tag; // a tuned drum's note; else where it is from
            t.setFill(palette::mutedForeground());
            t.drawText(tag, r.right() - 6.0 - t.measureText(tag, 9.5, font::mono()), textfit::baseline(r.y + r.h * 0.5, 9.5), 9.5, font::mono());
        }
        {
            // more than the list holds: a thumb at its right says where it is
            const Rect l = listRect();
            const double all = kindRows() * 28.0;
            if (all > l.h + 0.5)
            {
                const double th = std::max(18.0, l.h * l.h / all), ty = l.y + (l.h - th) * mListScroll / (all - l.h);
                drawRoundedRect(t, Rect{l.right() + 2.0, ty, 3.0, th}, 1.5, Paint::filled(palette::border()));
            }
        }
        t.setFill(palette::mutedForeground());
        t.drawText("Click a drum to start from it.", 16.0, 660.0, 10.0, font::sans());
        t.drawText("Wheel here scrolls the list.", 16.0, 676.0, 10.0, font::sans());
        t.drawText("Ctrl+wheel zooms, Ctrl+drag moves.", 16.0, 692.0, 10.0, font::sans());

        // ── the wave and its ruler ──
        const auto &cs = cycles();
        const double a = mViewA, b = mViewA + mViewSpan;
        const Rect wave = waveRect(), ruler{kX0, kRulerY, kX1 - kX0, kRulerH};
        drawRoundedRect(t, Rect{kX0, kRulerY, kX1 - kX0, kWaveY + kWaveH - kRulerY}, radius::control(), Paint::filledStroked(surface::screenBg(), palette::border(), 1.0));
        t.save();
        t.clipRect(kX0 + 1, kRulerY + 1, kX1 - kX0 - 2, kWaveY + kWaveH - kRulerY - 2);
        for (size_t k = 0; k < cs.size(); ++k)
        {
            const double x0 = xOfSample((double)cs[k].a), x1 = xOfSample((double)cs[k].b);
            if (x1 < kX0 || x0 > kX1) continue;
            const Color c = hueOf(cs[k].note);
            drawRoundedRect(t, Rect{x0, ruler.y + 2, std::max(1.0, x1 - x0 - 1.0), ruler.h - 4}, 0.0, Paint::filled(fade(c, k % 2 ? 0.55 : 0.8)));
            drawRoundedRect(t, Rect{x0, wave.y, x1 - x0, wave.h}, 0.0, Paint::filled(fade(c, 0.06)));
            if (x1 - x0 > 30.0)
            {
                const int cents = (int)std::lround((cs[k].note - std::round(cs[k].note)) * 100.0);
                std::string s = noteName(cs[k].note);
                if (x1 - x0 > 64.0) s += (cents >= 0 ? " +" : " ") + std::to_string(cents);
                t.setFill(Color{0.05, 0.05, 0.06, 1.0});
                t.drawText(s, x0 + 4.0, textfit::baseline(ruler.y + ruler.h * 0.5, 9.5), 9.5, font::mono());
            }
        }
        const double mid = wave.y + wave.h * 0.5, amp = wave.h * 0.5 - 8.0;
        line(t, kX0, mid, kX1, mid, palette::whiteAlpha(0.08));
        // the guide: a line every cycle of its note — what to draw against
        if (mGuide)
        {
            const double len = mRate / hzOf(mGuide);
            if (len / mViewSpan * (kX1 - kX0) > 5.0)
                for (double s = std::ceil(a / len) * len; s < b; s += len) line(t, xOfSample(s), wave.y, xOfSample(s), wave.bottom(), palette::whiteAlpha(0.12));
            t.setFill(palette::mutedForeground());
            char gb[64];
            std::snprintf(gb, sizeof gb, "guide %s \xC2\xB7 %.1f Hz", noteName(mGuide).c_str(), hzOf(mGuide));
            t.drawText(gb, kX0 + 8.0, wave.y + 13.0, 9.5, font::mono());
        }
        // the fade: the stretch it covers, its curve
        const double fa = fadeA(), fb = fadeB();
        if (fb - fa > 1.0)
        {
            const double x0 = xOfSample(fa), x1 = xOfSample(fb);
            drawRoundedRect(t, Rect{x0, wave.y, std::max(0.0, kX1 - x0), wave.h}, 0.0, Paint::filled(palette::primaryAlpha(0.07)));
            line(t, x0, wave.y, x0, wave.bottom(), palette::primaryAlpha(0.7));
            line(t, x1, wave.y, x1, wave.bottom(), palette::primaryAlpha(0.7));
            t.setStroke(palette::primary(), 1.2);
            t.beginPath();
            for (int k = 0; k <= 40; ++k)
            {
                const double u = k / 40.0, x = x0 + (x1 - x0) * u, y = wave.y + 6.0 + (1.0 - DrumFactory::fadeGain((DrumFactory::FadeShape)shape, u)) * (mid - wave.y - 12.0);
                if (k == 0) t.moveTo(x, y); else t.lineTo(x, y);
            }
            t.strokePath();
            char fbuf[64];
            std::snprintf(fbuf, sizeof fbuf, "fade out \xC2\xB7 %.0f ms", (fb - fa) / mRate * 1000.0);
            t.setFill(palette::primary());
            t.drawText(fbuf, x0 + 6.0, wave.bottom() - 9.0, 9.5, font::mono());
        }
        // ghost lines: one cycle of the nearest notes from the pointer — what this cycle would be
        if (mHover >= 0.0 && mMode == Mode::None)
        {
            double near = noteOf(110.0);
            for (const auto &c : cs)
                if (mHover >= c.a && mHover < c.b) near = c.note;
            if (mGuide) near = mGuide;
            const int n0 = (int)std::lround(near);
            line(t, xOfSample(mHover), wave.y, xOfSample(mHover), wave.bottom(), palette::whiteAlpha(0.25));
            for (int j = -1; j <= 1; ++j)
            {
                const double x = xOfSample(mHover + mRate / hzOf(n0 + j));
                line(t, x, wave.y, x, wave.bottom(), j == 0 ? palette::primaryAlpha(0.8) : palette::whiteAlpha(0.18));
                t.setFill(j == 0 ? palette::primary() : palette::mutedForeground());
                t.drawText(noteName(n0 + j), x + 3.0, wave.bottom() - 10.0 - (j + 1) * 12.0, 9.5, font::mono());
            }
        }
        // the wave: a line through the samples — or, far out, each pixel's span of them
        const double per = mViewSpan / (kX1 - kX0);
        t.setStroke(fade(palette::primary(), mWaveIn.value()), 1.4);
        t.beginPath();
        bool started = false;
        if (per <= 1.0)
        {
            for (long i = std::max(0L, (long)a - 1); i <= std::min((long)mWork.size() - 1, (long)b + 1); ++i)
            {
                const double x = xOfSample((double)i), y = mid - mWork[(size_t)i] * amp;
                if (!started) { t.moveTo(x, y); started = true; } else t.lineTo(x, y);
            }
            t.strokePath();
            if (per < 0.25) // the samples themselves, far enough apart to be taken
                for (long i = std::max(0L, (long)a); i <= std::min((long)mWork.size() - 1, (long)b); ++i)
                    drawCircle(t, xOfSample((double)i), mid - mWork[(size_t)i] * amp, 2.0, Paint::filled(palette::primary()));
        }
        else
        {
            for (int px = 0; px < (int)(kX1 - kX0); ++px)
            {
                const long s0 = (long)(a + px * per), s1 = std::min((long)mWork.size(), (long)(a + (px + 1) * per) + 1);
                float lo = 2.0f, hi = -2.0f;                       // the pixel's own span of samples, not from the middle line
                for (long i = std::max(0L, s0); i < s1; ++i) { lo = std::min(lo, mWork[(size_t)i]); hi = std::max(hi, mWork[(size_t)i]); }
                if (hi < lo) continue;
                t.moveTo(kX0 + px + 0.5, mid - hi * amp);
                t.lineTo(kX0 + px + 0.5, mid - lo * amp + 0.5);
            }
            t.strokePath();
        }
        t.restore();
        // what the ruler counted
        t.setFill(palette::mutedForeground());
        t.drawText("DRAW THE WAVE", kX0, 51.0, 9.0, font::sansSemiBold(), 0.16 * 9.0);
        std::string count = cs.empty() ? std::string("nothing drawn yet \xE2\x80\x94 a cycle is counted each time the wave rises through the middle")
                                       : std::to_string(cs.size()) + " cycles \xC2\xB7 " + noteName(cs.front().note) + " \xE2\x86\x92 " + noteName(cs.back().note);
        t.setFill(palette::primary());
        t.drawText(count, kX1 - t.measureText(count, 9.5, font::mono()), 51.0, 9.5, font::mono());

        // ── the tone curve ──
        t.setFill(palette::mutedForeground());
        t.drawText("TONE CURVE", kX0, kToneTitleY + 14.0, 9.0, font::sansSemiBold(), 0.16 * 9.0);
        t.drawText("drag a cycle onto a note line \xE2\x80\x94 the wave is re-timed (Alt: between notes)", kX0 + 92.0, kToneTitleY + 14.0, 10.0, font::sans());
        for (const auto &bt : toneButtons()) button(bt, false, bt.label);
        const Rect tone = toneRect();
        drawRoundedRect(t, tone, radius::control(), Paint::filledStroked(surface::screenBg(), palette::border(), 1.0));
        double lo = 24.0, hi = 60.0;
        if (!cs.empty())
        {
            lo = 1e9; hi = -1e9;
            for (const auto &c : cs) { lo = std::min(lo, c.note); hi = std::max(hi, c.note); }
            lo = std::floor(lo) - 3.0; hi = std::ceil(hi) + 3.0;
            if (hi - lo < 14.0) hi = lo + 14.0;
        }
        auto Y = [&](double n) { return tone.bottom() - 8.0 - (n - lo) / (hi - lo) * (tone.h - 16.0); };
        t.save();
        t.clipRect(tone.x + 1, tone.y + 1, tone.w - 2, tone.h - 2);
        for (int n = (int)lo; n <= (int)hi; ++n)
        {
            const bool c = ((n % 12) + 12) % 12 == 0;
            line(t, tone.x + 30.0, Y(n), tone.right(), Y(n), c ? palette::whiteAlpha(0.14) : black(n) ? palette::whiteAlpha(0.025) : palette::whiteAlpha(0.06));
            if (c || (hi - lo < 20.0 && !black(n)) || n == root())
            {
                t.setFill(n == root() ? palette::primary() : palette::mutedForeground());
                t.drawText(noteName(n), tone.x + 4.0, textfit::baseline(Y(n), 9.0), 9.0, font::mono());
            }
        }
        for (const auto &c : cs)
        {
            const double x0 = xOfSample((double)c.a), x1 = xOfSample((double)c.b);
            if (x1 < kX0 + 30.0 || x0 > kX1) continue;
            const double off = std::fabs(c.note - std::round(c.note));
            if (off >= 0.06) line(t, (x0 + x1) * 0.5, Y(c.note), (x0 + x1) * 0.5, Y(std::round(c.note)), palette::whiteAlpha(0.2)); // a thread to its line
            line(t, std::max(kX0 + 30.0, x0), Y(c.note), x1 - 1.0, Y(c.note), off < 0.06 ? hueOf(c.note) : fade(hueOf(c.note), 0.7), off < 0.06 ? 3.0 : 2.0);
        }
        if (cs.empty())
        {
            t.setFill(palette::mutedForeground());
            t.drawText("Draw a few cycles above and their notes appear here.", tone.x + 40.0, textfit::baseline(tone.y + tone.h * 0.5, 11.0), 11.0, font::sans());
        }
        t.restore();

        // ── the whole sound, and the part in view ──
        const Rect over = overviewRect();
        drawRoundedRect(t, over, radius::control(), Paint::filledStroked(surface::screenBg(), palette::border(), 1.0));
        if (!mWork.empty())
        {
            const double n = (double)mWork.size(), vx = over.x + mViewA / n * over.w, vw = std::max(3.0, mViewSpan / n * over.w);
            drawRoundedRect(t, Rect{vx, over.y + 1, vw, over.h - 2}, 2.0, Paint::filledStroked(palette::primaryAlpha(0.14), palette::primary(), 1.0));
            t.setStroke(palette::mutedForeground(), 1.0);
            t.beginPath();
            for (int px = 0; px < (int)over.w; ++px)
            {
                const long s0 = (long)(px / over.w * n), s1 = (long)((px + 1) / over.w * n) + 1;
                float m = 0.0f;
                for (long i = s0; i < std::min((long)mWork.size(), s1); ++i) m = std::max(m, std::fabs(mWork[(size_t)i]));
                t.moveTo(over.x + px + 0.5, over.y + over.h * 0.5 - m * (over.h * 0.5 - 3.0));
                t.lineTo(over.x + px + 0.5, over.y + over.h * 0.5 + m * (over.h * 0.5 - 3.0) + 0.5);
            }
            t.strokePath();
        }

        // ── the output ──
        auto slider = [&](const char *p, const char *label, const std::string &text, double u) {
            const Rect r = sliderRect(p);
            t.setFill(palette::mutedForeground());
            t.drawText(label, r.x - 70.0, textfit::baseline(r.y + r.h * 0.5, 9.0), 9.0, font::sansSemiBold(), 0.12 * 9.0);
            drawRoundedRect(t, Rect{r.x, r.y + r.h * 0.5 - 2.0, r.w, 4.0}, 2.0, Paint::filled(palette::whiteAlpha(0.09)));
            drawRoundedRect(t, Rect{r.x, r.y + r.h * 0.5 - 2.0, r.w * u, 4.0}, 2.0, Paint::filled(palette::primary()));
            drawCircle(t, r.x + r.w * u, r.y + r.h * 0.5, 6.0, Paint::filledStroked(palette::foreground(), palette::background(), 1.5));
            t.setFill(palette::foreground());
            t.drawText(text, r.right() + 10.0, textfit::baseline(r.y + r.h * 0.5, 10.5), 10.5, font::mono());
        };
        char tb[32], vb[32], wb[32];
        std::snprintf(tb, sizeof tb, "%+.0f ct", mA.value("tune"));
        std::snprintf(vb, sizeof vb, "%.1f dB", mA.value("volume"));
        std::snprintf(wb, sizeof wb, "%.0f %%", mA.value("velocity") * 100.0);
        slider("tune", "TUNE", tb, (mA.value("tune") + 100.0) / 200.0);
        slider("volume", "VOLUME", vb, (mA.value("volume") + 60.0) / 66.0);
        slider("velocity", "VELOCITY", wb, mA.value("velocity"));

        // ── the keys: the root marked; a key plays the sound from its root ──
        t.setFill(palette::mutedForeground());
        t.drawText("PLAY IT AT ANY NOTE", 16.0, kKeysY + 12.0, 9.0, font::sansSemiBold(), 0.16 * 9.0);
        char rb[48];
        std::snprintf(rb, sizeof rb, "root %s \xC2\xB7 %.1f Hz", noteName(root()).c_str(), hzOf(root()));
        t.setFill(palette::primary());
        t.drawText(rb, 16.0, kKeysY + 30.0, 10.5, font::mono());
        for (int pass = 0; pass < 2; ++pass)
            for (int n = kKey0; n < kKey0 + kKeyN; ++n)
            {
                if (black(n) != (pass == 1)) continue;
                const Rect r = keyRect(n);
                drawRoundedRect(t, Rect{r.x + 0.5, r.y, r.w - 1.0, r.h}, 2.0, Paint::filled(black(n) ? palette::card() : Color{0.85, 0.85, 0.86, 1.0}));
                if (n == root()) drawRoundedRect(t, Rect{r.x + 2.0, r.bottom() - 5.0, r.w - 4.0, 3.0}, 1.0, Paint::filled(palette::primary()));
                if (n % 12 == 0)
                {
                    const std::string s = noteName(n);
                    t.setFill(Color{0.33, 0.33, 0.35, 1.0});
                    t.drawText(s, r.x + (r.w - t.measureText(s, 9.0, font::mono())) * 0.5, r.bottom() - 10.0, 9.0, font::mono());
                }
            }
    }
}
}
