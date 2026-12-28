/*
 *  synos.monitor — the cards: each draws one part of MonitorModel's view (R-MON-1), and the pieces they
 *  share: a graph of received samples, a row of figures, a level.
 *
 *  A card is as high as its content asks and eases to it, so a new thread or a longer reason moves the
 *  page instead of jumping it. Text can only be measured while drawing, so a height that depends on
 *  line breaks is found in the paint and used by the next layout.
 */
#pragma once
#include "MonitorModel.h"
#include "Parts.h"
#include <map>

namespace arstro
{
namespace monitor
{
    using namespace arstro::parts;

    constexpr double kPad = 16.0, kHead = 40.0, kGraphH = 116.0, kFigureH = 48.0;

    /** Second lines: readable at arm's length, quieter than the first. */
    inline artboard::Color quiet() { return mix(palette::mutedForeground(), palette::secondaryForeground(), 0.5); }

    /** A few figures side by side, each over its name. */
    class Figures
    {
    public:
        explicit Figures(std::vector<std::string> names) : mNames(std::move(names)), mValues(mNames.size()), mSub(mNames.size()) {}
        void set(size_t i, const std::string &value) { mValues[i].set(value); }
        /** Another name for the figure, when the name says how it was found. */
        void name(size_t i, const std::string &n) { mSub[i].set(n); }
        void advance(double nowMs)
        {
            for (FadeText &v : mValues) v.advance(nowMs);
            for (FadeText &v : mSub) v.advance(nowMs);
        }
        void paint(artboard::IRenderTarget &t, const artboard::Rect &r, double size = 17.0) const
        {
            const double w = r.w / (double)mNames.size();
            for (size_t i = 0; i < mNames.size(); ++i)
            {
                const double x = r.x + w * (double)i;
                mValues[i].label(t, x, r.y + 14.0, w - 8.0, size, font::monoMedium(), palette::foreground());
                if (mSub[i].text().empty()) words(t, mNames[i], x, r.y + 35.0, w - 8.0, type::caption(), font::sans(), quiet());
                else mSub[i].label(t, x, r.y + 35.0, w - 8.0, type::caption(), font::sans(), quiet());
            }
        }

    private:
        std::vector<std::string> mNames;
        std::vector<FadeText> mValues, mSub;
    };

    /** The samples of the last minutes, 0 to 100 %. The line is broken where nothing was received (R-MON-3). */
    class Graph
    {
    public:
        static constexpr double kWindowMs = 240000, kGapMs = 12000;
        void set(const History &h) { mH = h; }
        void advance(double nowMs)
        {
            if (mH.samples.empty()) return;
            const double newest = mH.samples.back().at;
            if (newest != mTo)
            {
                // It moves on by what has passed; after a long silence there is no way to travel.
                if (mTo < 0 || newest - mTo > kWindowMs) mEnd.set(newest);
                else mEnd.animateTo(newest, motion::move(), artboard::Easing::EaseInOutCubic, nowMs);
                mTo = newest;
            }
            mEnd.update(nowMs);
        }
        void paint(artboard::IRenderTarget &t, const artboard::Rect &r, const artboard::Color &c) const
        {
            const double axis = 34.0, foot = 16.0, w = r.w - axis, h = r.h - foot, end = mEnd.value();
            for (const double level : {0.0, 50.0, 100.0})
            {
                const double y = r.y + 5.0 + (h - 5.0) * (1.0 - level / 100.0);
                fillRounded(t, {r.x, y, w, 1.0}, 0, palette::whiteAlpha(level == 0.0 ? 0.14 : 0.06));
                words(t, std::to_string((int)level), r.x + w + 6.0, y, axis - 6.0, type::micro(), font::mono(), quiet());
            }
            words(t, "4 min ago", r.x, r.y + r.h - 5.0, 80.0, type::micro(), font::sans(), quiet());
            words(t, "now", r.x + w - 40.0, r.y + r.h - 5.0, 40.0, type::micro(), font::sans(), quiet(), Align::Right);
            t.save();
            t.clipRect(r.x, r.y, w, h + 1.0);
            const auto X = [&](double at) { return r.x + w * (1.0 - (end - at) / kWindowMs); };
            const auto Y = [&](double v) { return r.y + 5.0 + (h - 5.0) * (1.0 - std::clamp(v, 0.0, 100.0) / 100.0); };
            const auto &s = mH.samples;
            for (size_t i = 0; i < s.size();)
            {
                if (!s[i].value) { ++i; continue; }
                size_t e = i + 1;
                while (e < s.size() && s[e].value && s[e].at - s[e - 1].at <= kGapMs) ++e;
                if (e - i == 1) fillRounded(t, {X(s[i].at) - 1.5, Y(*s[i].value) - 1.5, 3.0, 3.0}, 1.5, c);
                else
                {
                    t.beginPath();
                    t.moveTo(X(s[i].at), Y(0));
                    for (size_t k = i; k < e; ++k) t.lineTo(X(s[k].at), Y(*s[k].value));
                    t.lineTo(X(s[e - 1].at), Y(0));
                    t.closePath();
                    t.setFill(withAlpha(c, 0.16));
                    t.fillPath();
                    t.beginPath();
                    for (size_t k = i; k < e; ++k) k == i ? t.moveTo(X(s[k].at), Y(*s[k].value)) : t.lineTo(X(s[k].at), Y(*s[k].value));
                    t.setStroke(c, 1.75);
                    t.strokePath();
                }
                i = e;
            }
            t.restore();
        }

    private:
        History mH;
        artboard::Property mEnd{0.0};
        double mTo = -1.0;
    };

    /** A level that glides to what was reported; with nothing reported it is empty and its text says "—". */
    class Level
    {
    public:
        void set(const Number &share)
        {
            mWanted = share ? std::clamp(*share, 0.0, 1.0) : 0.0;
        }
        void advance(double nowMs)
        {
            if (mWanted != mApplied)
            {
                mApplied = mWanted;
                mAt.animateTo(mWanted, motion::move(), artboard::Easing::EaseInOutCubic, nowMs);
            }
            mAt.update(nowMs);
        }
        double value() const { return mAt.value(); }

    private:
        artboard::Property mAt{0.0};
        double mWanted = 0.0, mApplied = 0.0;
    };

    class Card : public artboard::Segment
    {
    public:
        explicit Card(std::string title) : mTitle(std::move(title)) {}
        /** What the content needs at this width. */
        virtual double wants(double w) const = 0;
        virtual void show(const MonitorModel::View &v) = 0;

        /** Glide to a height; the first one is placed, and so is one after the screen changed its width. */
        void aim(double h, double w, double nowMs)
        {
            if (h == mAim && w == mAimW) return;
            if (mAim < 0 || w != mAimW) height.set(h);
            else height.animateTo(h, motion::move(), artboard::Easing::EaseInOutCubic, nowMs);
            mAim = h;
            mAimW = w;
        }
        void advance(double nowMs) override
        {
            mRight.advance(nowMs);
            mCalm.advance(nowMs);
            if (mQuiet != mWasQuiet)
            {
                mWasQuiet = mQuiet;
                mFull.animateTo(mQuiet ? 0.0 : 1.0, motion::fade(), artboard::Easing::EaseInOutSine, nowMs);
            }
            mFull.update(nowMs);
            tick(nowMs);
            artboard::Segment::advance(nowMs);
        }

    protected:
        virtual void tick(double nowMs) { (void)nowMs; }
        virtual void body(artboard::IRenderTarget &t, const artboard::Rect &r) const = 0;

        /** The state of the service this card reads. False: the card is calm and shows no figure. */
        bool ready(Life life, bool available, const std::string &reason, const char *program)
        {
            const bool ok = life == Life::Here && available;
            if (life == Life::Missing) mCalm.set(std::string(program) + " is not running");
            else if (life == Life::Here && !available) mCalm.set(reason);
            else if (!ok) mCalm.set("");
            mQuiet = !ok;
            if (!ok) mRight.set("");
            return ok;
        }
        double shown() const { return mFull.value(); }

        void onPaint(artboard::IRenderTarget &t) const override
        {
            const double w = width.value(), h = height.value();
            fillRounded(t, {0, 0, w, h}, radius::tile(), palette::whiteAlpha(0.045));
            const double titleW = t.measureText(mTitle, type::micro(), font::sansSemiBold(), 0.13 * type::micro());
            words(t, mTitle, kPad, 22.0, w - 2.0 * kPad, type::micro(), font::sansSemiBold(), quiet(), Align::Left, 0.13 * type::micro());
            mRight.label(t, kPad + titleW + 12.0, 22.0, w - 2.0 * kPad - titleW - 12.0 - rightInset(), type::label(), font::monoMedium(), rightInk(), Align::Right);
            t.save();
            t.clipRect(0, 0, w, h);
            const double full = mFull.value();
            if (full < 1.0)
                mCalm.paint([&](const std::string &s, double a) {
                    const auto lines = wrapped(t, s, w - 4.0 * kPad, type::label(), font::sans(), 3);
                    double y = kHead + (h - kHead - kPad) * 0.5 - 9.0 * (double)(lines.size() - 1);
                    for (const std::string &l : lines)
                    {
                        words(t, l, 2.0 * kPad, y, w - 4.0 * kPad, type::label(), font::sans(), withAlpha(palette::secondaryForeground(), a * (1.0 - full)), Align::Center);
                        y += 18.0;
                    }
                });
            if (full > 0.001)
            {
                if (full < 1.0) t.pushLayer(full);
                body(t, {kPad, kHead, w - 2.0 * kPad, h - kHead - kPad});
                if (full < 1.0) t.popLayer();
            }
            t.restore();
        }
        virtual double rightInset() const { return 0.0; }
        virtual artboard::Color rightInk() const { return palette::foreground(); }

        FadeText mRight;

    private:
        std::string mTitle;
        FadeText mCalm;
        artboard::Property mFull{0.0};
        bool mQuiet = true, mWasQuiet = true;
        double mAim = -1.0, mAimW = 0.0;
    };

    class SoundCard : public Card
    {
    public:
        SoundCard() : Card("SOUND · TIME USED OF A BLOCK"), mFigures({"rate", "frames", "delay"}) {}
        double wants(double) const override { return kHead + kGraphH + 12.0 + kFigureH + kPad; }
        void show(const MonitorModel::View &v) override
        {
            const Sound &s = v.sound;
            mGraph.set(v.load);
            if (!ready(s.life, s.available, s.reason, "synos-audio")) return;
            mRight.set(s.load && s.block ? figure(*s.load / 100.0 * *s.block, 2) + " of " + figure(s.block, 2, "ms") : s.running ? kUnknown : "nothing is playing");
            mFigures.set(0, s.rate ? svc::Value(*s.rate / 1000.0).text + " kHz" : kUnknown);
            mFigures.set(1, figure(s.quantum, 0));
            mFigures.set(2, figure(s.latency, 1, "ms"));
            mFigures.name(2, !s.latency ? "delay" : s.estimated ? "estimated delay" : "device's delay");
        }

    protected:
        void tick(double now) override { mGraph.advance(now); mFigures.advance(now); }
        void body(artboard::IRenderTarget &t, const artboard::Rect &r) const override
        {
            mGraph.paint(t, {r.x, r.y, r.w, kGraphH}, signal::audio());
            mFigures.paint(t, {r.x, r.y + kGraphH + 12.0, r.w, kFigureH});
        }

    private:
        Graph mGraph;
        Figures mFigures;
    };

    /** The drop-outs on a line of time, and the newest ones by name. */
    class DropoutCard : public Card
    {
    public:
        static constexpr double kSpanMs = 600000;
        DropoutCard() : Card("DROP-OUTS") {}
        double wants(double) const override { return kHead + kGraphH + 12.0 + kFigureH + kPad; }
        void show(const MonitorModel::View &v) override
        {
            const Sound &s = v.sound;
            mNow = v.now;
            for (const Dropout &d : v.dropouts)
                if (mMarks.empty() || d.at > mMarks.back().d.at) mMarks.push_back({d});
            while (!mMarks.empty() && mNow - mMarks.front().d.at > kSpanMs + 60000) mMarks.pop_front();
            if (!ready(s.life, s.available, s.reason, "synos-audio")) return;
            mRight.set(figure(s.xruns, 0));
            std::array<std::string, 4> said;
            size_t n = 0;
            if (!s.counted) said[n++] = "Nobody counts them now.";
            else if (s.xruns && *s.xruns == 0) said[n++] = "None since synos-audio started.";
            else if (v.dropouts.empty() && !s.lastNode.empty()) said[n++] = "Before Monitor was open, last at " + word(s.lastTime) + ": " + s.lastNode + " was late.";
            for (auto d = v.dropouts.rbegin(); d != v.dropouts.rend() && n < said.size(); ++d)
                said[n++] = d->clock + "  " + word(d->node) + " was late" + (d->count > 1 ? ", " + std::to_string(d->count) + " blocks" : "");
            for (size_t i = 0; i < said.size(); ++i) mSaid[i].set(said[i]);
        }

    protected:
        struct Mark
        {
            Dropout d;
            artboard::Property alpha{0.0};
            bool lit = false;
        };
        void tick(double now) override
        {
            for (FadeText &s : mSaid) s.advance(now);
            for (Mark &m : mMarks)
            {
                if (!m.lit) m.alpha.animateTo(1.0, motion::fade(), artboard::Easing::EaseInOutSine, now);
                m.lit = true;
                m.alpha.update(now);
            }
        }
        void body(artboard::IRenderTarget &t, const artboard::Rect &r) const override
        {
            const double h = 44.0, base = r.y + h;
            for (int minute = 0; minute <= 10; ++minute)
                fillRounded(t, {r.x + (r.w - 1.0) * minute / 10.0, base - (minute % 5 ? 4.0 : 8.0), 1.0, minute % 5 ? 4.0 : 8.0}, 0, palette::whiteAlpha(0.14));
            fillRounded(t, {r.x, base, r.w, 1.0}, 0, palette::whiteAlpha(0.14));
            words(t, "10 min ago", r.x, base + 12.0, 80.0, type::micro(), font::sans(), quiet());
            words(t, "now", r.x + r.w - 40.0, base + 12.0, 40.0, type::micro(), font::sans(), quiet(), Align::Right);
            for (const Mark &m : mMarks)
            {
                const double k = 1.0 - (mNow - m.d.at) / kSpanMs, fade = std::clamp(k / 0.03, 0.0, 1.0);
                if (k < 0.0) continue;
                const double tall = std::min(h - 6.0, 20.0 + 4.0 * m.d.count);
                fillRounded(t, {r.x + (r.w - 3.0) * k, base - tall, 3.0, tall}, 1.5, withAlpha(palette::destructive(), m.alpha.value() * fade));
            }
            double y = base + 40.0;
            for (size_t i = 0; i < mSaid.size(); ++i, y += 24.0)
                mSaid[i].label(t, r.x, y, r.w, type::label(), font::sans(), i ? palette::secondaryForeground() : palette::foreground());
        }

    private:
        std::deque<Mark> mMarks;
        std::array<FadeText, 4> mSaid;
        double mNow = 0.0;
    };

    class ProcessorCard : public Card
    {
    public:
        ProcessorCard() : Card("PROCESSOR · TIME USED"), mFigures({"temperature", "governor", "load, 1 min"}) {}
        double wants(double) const override { return kHead + kGraphH + 12.0 + kFigureH + kPad; }
        void show(const MonitorModel::View &v) override
        {
            const Guard &g = v.guard;
            mGraph.set(v.cpu);
            if (!ready(g.life, g.available, g.reason, "synos-guard")) return;
            mRight.set(figure(g.cpu, 0, "%"));
            mFigures.set(0, figure(g.temp, 1, "°C"));
            mFigures.name(0, g.tempLimit ? "slows at " + figure(g.tempLimit, 0, "°C") : "temperature");
            const bool mixed = g.governor.find(',') != std::string::npos;   // the clusters differ: say so, and which
            mFigures.set(1, mixed ? "mixed" : word(g.governor));
            mFigures.name(1, mixed ? g.governor : "governor");
            mFigures.set(2, figure(g.load, 2));
        }

    protected:
        void tick(double now) override { mGraph.advance(now); mFigures.advance(now); }
        void body(artboard::IRenderTarget &t, const artboard::Rect &r) const override
        {
            mGraph.paint(t, {r.x, r.y, r.w, kGraphH}, palette::primary());
            mFigures.paint(t, {r.x, r.y + kGraphH + 12.0, r.w, kFigureH}, 15.0);
        }

    private:
        Graph mGraph;
        Figures mFigures;
    };

    class CoresCard : public Card
    {
    public:
        CoresCard() : Card("PROCESSOR CORES") {}
        double wants(double) const override { return kHead + kGraphH + 12.0 + kFigureH + kPad; }
        void show(const MonitorModel::View &v) override
        {
            const Guard &g = v.guard;
            if (!ready(g.life, g.available, g.reason, "synos-guard")) return;
            mRight.set(std::to_string(g.cores.size()) + (g.cores.size() == 1 ? " core" : " cores"));
            if (mCores.size() != g.cores.size()) mCores.resize(g.cores.size());
            for (size_t i = 0; i < g.cores.size(); ++i)
            {
                mCores[i].core = g.cores[i];
                mCores[i].level.set(g.cores[i].percent ? Number(*g.cores[i].percent / 100.0) : Number());
                mCores[i].text.set(figure(g.cores[i].percent, 0));
            }
            mHot = g.throttled;
            mNote.set(g.throttled ? "Slowed down" + (g.throttleReason.empty() ? std::string() : ": " + g.throttleReason) : "Running at full pace. Orange: kept for audio.");
            if (!g.throttled && std::none_of(g.cores.begin(), g.cores.end(), [](const Core &c) { return c.audio; })) mNote.set("Running at full pace. No core is kept for audio.");
        }

    protected:
        struct Bar
        {
            Core core;
            Level level;
            FadeText text;
        };
        void tick(double now) override
        {
            for (Bar &b : mCores) { b.level.advance(now); b.text.advance(now); }
            mNote.advance(now);
        }
        void body(artboard::IRenderTarget &t, const artboard::Rect &r) const override
        {
            if (mCores.empty()) return;
            const double tall = kGraphH + 30.0, gap = std::min(6.0, r.w / (double)mCores.size() * 0.2), w = (r.w + gap) / (double)mCores.size();
            const bool roomy = w >= 26.0;
            for (size_t i = 0; i < mCores.size(); ++i)
            {
                const Bar &b = mCores[i];
                const double x = r.x + w * (double)i, bw = w - gap, top = r.y + (roomy ? 16.0 : 0.0), foot = roomy ? 34.0 : 0.0, h = tall - (top - r.y) - foot;
                const artboard::Color c = b.core.audio ? signal::audio() : palette::primary();
                fillRounded(t, {x, top, bw, h}, 6.0, palette::whiteAlpha(0.08));
                const double fill = h * b.level.value();
                t.save();
                t.clipRect(x, top + h - fill, bw, fill);
                fillRounded(t, {x, top, bw, h}, 6.0, c);
                t.restore();
                if (!roomy) continue;
                b.text.label(t, x - 2.0, r.y + 4.0, bw + 4.0, type::micro(), font::mono(), palette::secondaryForeground(), Align::Center);
                words(t, std::to_string(b.core.id), x, top + h + 11.0, bw, type::micro(), font::mono(), quiet(), Align::Center);
                const std::string kind = b.core.audio ? "audio" : b.core.kind == "same" ? "" : b.core.kind;
                words(t, kind, x - 3.0, top + h + 25.0, bw + 6.0, type::micro(), font::sans(), b.core.audio ? signal::audio() : quiet(), Align::Center);
            }
            mNote.label(t, r.x, r.y + tall + 20.0, r.w, type::caption(), font::sans(), mHot ? palette::warning() : quiet());
        }

    private:
        std::vector<Bar> mCores;
        FadeText mNote;
        bool mHot = false;
    };

    class RoomCard : public Card
    {
    public:
        RoomCard() : Card("MEMORY AND DISK") {}
        double wants(double) const override { return kHead + 112.0 + kPad; }
        void show(const MonitorModel::View &v) override
        {
            const Guard &g = v.guard;
            if (!ready(g.life, g.available, g.reason, "synos-guard")) return;
            const Number share = g.memUsed && g.memTotal && *g.memTotal > 0 ? Number(*g.memUsed / *g.memTotal) : Number();
            mLevel.set(share);
            const auto gb = [](const Number &mib) { return mib ? Number(*mib / 1024.0) : Number(); };
            mRight.set(share ? figure(*share * 100.0, 0, "%") : kUnknown);
            mMemory.set(figure(gb(g.memUsed), 1) + " of " + figure(gb(g.memTotal), 1, "GiB") + " in use");
            mDisk.set(figure(g.diskFree, 1, "GB") + " free for recordings");
        }

    protected:
        void tick(double now) override { mLevel.advance(now); mMemory.advance(now); mDisk.advance(now); }
        void body(artboard::IRenderTarget &t, const artboard::Rect &r) const override
        {
            mMemory.label(t, r.x, r.y + 12.0, r.w, type::body(), font::sans(), palette::foreground());
            fillRounded(t, {r.x, r.y + 32.0, r.w, 10.0}, 5.0, palette::whiteAlpha(0.08));
            t.save();
            t.clipRect(r.x, r.y + 32.0, r.w * mLevel.value(), 10.0);
            fillRounded(t, {r.x, r.y + 32.0, r.w, 10.0}, 5.0, palette::primary());
            t.restore();
            mDisk.label(t, r.x, r.y + 76.0, r.w, type::body(), font::sans(), palette::foreground());
            words(t, "Where the media folder is.", r.x, r.y + 97.0, r.w, type::caption(), font::sans(), quiet());
        }

    private:
        Level mLevel;
        FadeText mMemory, mDisk;
    };

    class ClockCard : public Card
    {
    public:
        ClockCard() : Card("CLOCK"), mTempo({"tempo", "signature", "leads"}), mTiming({"latest wake-up", "MIDI spread", "MIDI worst"}) {}
        double wants(double) const override { return kHead + 112.0 + kPad; }
        void show(const MonitorModel::View &v) override
        {
            const Time &c = v.time;
            if (!ready(c.life, c.available, c.reason, "synos-clock")) return;
            mRight.set(c.playing ? "playing" : "stopped");
            mTempo.set(0, c.bpm ? svc::Value(*c.bpm).text + " bpm" : kUnknown);
            mTempo.set(1, word(c.signature));
            mTempo.set(2, !c.midi ? "this clock" : c.locked ? "MIDI" : "MIDI, waiting");
            mTiming.set(0, figure(c.late, 0, "µs"));
            mTiming.set(1, figure(c.jitter, 2, "ms"));
            mTiming.set(2, figure(c.jitterPeak, 2, "ms"));
        }

    protected:
        void tick(double now) override { mTempo.advance(now); mTiming.advance(now); }
        void body(artboard::IRenderTarget &t, const artboard::Rect &r) const override
        {
            mTempo.paint(t, {r.x, r.y, r.w, kFigureH}, 15.0);
            mTiming.paint(t, {r.x, r.y + 62.0, r.w, kFigureH}, 15.0);
        }

    private:
        Figures mTempo, mTiming;
    };

    /** Real time: granted or not and why, and the wake-up jitter measured on request (R-MON-7, R-MON-9). */
    class RealtimeCard : public Card
    {
    public:
        std::shared_ptr<TextButton> button = std::make_shared<TextButton>("Measure");
        RealtimeCard() : Card("REAL TIME"), mFigures({"lowest", "average", "99 % under", "highest"})
        {
            addChild(button);
            button->opacity.set(0.0);
        }
        double wants(double) const override { return kHead + 52.0 + 1.0 + 16.0 + 48.0 + 12.0 + kFigureH + 26.0 + kPad + mExtra; }
        void show(const MonitorModel::View &v) override
        {
            const Guard &g = v.guard;
            mReady = ready(g.life, g.available, g.reason, "synos-guard");
            if (!mReady) return;
            mGranted = g.rtGranted;
            mRight.set(g.rtGranted ? "granted" : "not granted");
            mWhy.set(g.rtGranted ? "Sound and clock threads may run before everything else." : word(g.rtReason));
            mKernel.set("Linux " + word(g.kernel) + (g.kernelRt ? ", a real-time kernel" : ", not a real-time kernel"));
            button->enabled = !g.measuring;
            button->setLabel("Measure");
            mBusy = g.measuring;
            mHint.set(g.measuring ? "Measuring for a few seconds. The figures come at the end."
                      : !g.jitterError.empty() ? "Not measured: " + g.jitterError : "How late a sleeping thread wakes up on the audio cores.");
            const Jitter j = g.jitter.value_or(Jitter());
            mFigures.set(0, figure(j.min, 0, "µs"));
            mFigures.set(1, figure(j.avg, 0, "µs"));
            mFigures.set(2, figure(j.p99, 0, "µs"));
            mFigures.set(3, figure(j.max, 0, "µs"));
            mWithRt = !g.jitter || g.jitter->rt;
            mHow.set(!g.jitter ? "Not measured yet." : j.rt ? "Measured with real-time priority (" + word(j.scheduling) + ", cores " + word(j.cores) + ")." + missed(j)
                                                            : "Measured WITHOUT real-time priority: " + word(j.reason) + "." + missed(j));
        }

    protected:
        static std::string missed(const Jitter &j)
        {
            return j.missed && *j.missed > 0 ? " " + figure(j.missed, 0) + " whole periods were slept through." : "";
        }
        void tick(double now) override
        {
            for (FadeText *f : {&mWhy, &mKernel, &mHint, &mHow}) f->advance(now);
            mFigures.advance(now);
            button->x.set(width.value() - kPad - 104.0);
            button->y.set(kHead + 69.0);
            button->width.set(104.0);
            button->height.set(metric::touchTarget());
            // Dim while it cannot be used; there only as much as the card is.
            const double want = !mReady ? 0.0 : mBusy ? 0.4 : 1.0;
            if (want != mButton) button->opacity.animateTo(mButton = want, motion::fade(), artboard::Easing::EaseInOutSine, now);
            if (!mReady) button->enabled = false;
        }
        artboard::Color rightInk() const override { return mGranted ? palette::success() : palette::warning(); }
        void body(artboard::IRenderTarget &t, const artboard::Rect &r) const override
        {
            mWhy.label(t, r.x, r.y + 10.0, r.w, type::body(), font::sans(), palette::foreground());
            mKernel.label(t, r.x, r.y + 32.0, r.w, type::caption(), font::sans(), quiet());
            fillRounded(t, {r.x, r.y + 52.0, r.w, 1.0}, 0, surface::hairline());
            words(t, "Wake-up jitter", r.x, r.y + 84.0, r.w - 120.0, type::body(), font::sans(), palette::foreground());
            mHint.label(t, r.x, r.y + 104.0, r.w - 120.0, type::caption(), font::sans(), quiet());
            mFigures.paint(t, {r.x, r.y + 129.0, r.w, kFigureH});
            size_t most = 1;
            mHow.paint([&](const std::string &s, double a) {
                const auto lines = wrapped(t, s, r.w, type::caption(), font::sans(), 3);
                for (size_t i = 0; i < lines.size(); ++i)
                    words(t, lines[i], r.x, r.y + 190.0 + 17.0 * (double)i, r.w, type::caption(), font::sans(), withAlpha(mWithRt ? quiet() : palette::warning(), a));
                most = std::max(most, lines.size());
            });
            mExtra = 17.0 * (double)(most - 1);
        }

    private:
        FadeText mWhy, mKernel, mHint, mHow;
        Figures mFigures;
        bool mReady = false, mGranted = false, mBusy = false, mWithRt = true;
        mutable double mExtra = 0.0;   // lines of the explanation past the first, found while drawing
        double mButton = 0.0;
    };

    class ThreadsCard : public Card
    {
    public:
        static constexpr double kRow = 40.0;
        ThreadsCard() : Card("THREADS") {}
        double wants(double) const override { return kHead + 24.0 + kRow * (double)std::max<size_t>(1, mRows.size()) + 8.0; }
        void show(const MonitorModel::View &v) override
        {
            const Guard &g = v.guard;
            if (!ready(g.life, g.available, g.reason, "synos-guard")) return;
            size_t off = 0;
            for (const Thread &t : g.threads) off += !t.asWanted;
            mAllRight = off == 0;
            mRight.set(g.threads.empty() ? "" : off ? std::to_string(off) + " not as wanted" : "all as wanted");
            mRows.resize(g.threads.size());
            for (size_t i = 0; i < mRows.size(); ++i)
            {
                const Thread &t = g.threads[i];
                Row &r = mRows[i];
                r.name.set(t.program == t.name ? t.name : t.program + " · " + t.name);
                r.role.set(t.role.empty() ? "no role" : t.role);
                r.how.set(word(t.scheduling));
                r.where.set(word(t.cores));
                r.want.set(t.asWanted ? "" : "wants " + word(t.wanted) + " on " + word(t.wantedCores));
            }
        }

    protected:
        struct Row { FadeText name, role, how, where, want; };
        void tick(double now) override
        {
            for (Row &r : mRows)
                for (FadeText *f : {&r.name, &r.role, &r.how, &r.where, &r.want}) f->advance(now);
        }
        artboard::Color rightInk() const override { return mAllRight ? palette::secondaryForeground() : palette::warning(); }
        void body(artboard::IRenderTarget &t, const artboard::Rect &r) const override
        {
            // thread | role | scheduling | cores | what it should be
            const double at[] = {0.0, 0.34, 0.48, 0.64, 0.73, 1.0};
            const auto X = [&](int i) { return r.x + r.w * at[i]; };
            const auto W = [&](int i) { return r.w * (at[i + 1] - at[i]) - 10.0; };
            const char *const heads[] = {"thread", "role", "scheduling", "cores", ""};
            for (int i = 0; i < 5; ++i) words(t, heads[i], X(i), r.y + 8.0, W(i), type::caption(), font::sans(), quiet());
            if (mRows.empty()) words(t, "No synos program and no sound graph is running.", r.x, r.y + 24.0 + kRow * 0.5, r.w, type::label(), font::sans(), palette::secondaryForeground());
            double y = r.y + 24.0;
            for (const Row &row : mRows)
            {
                fillRounded(t, {r.x, y, r.w, 1.0}, 0, surface::hairline());
                const double cy = y + kRow * 0.5;
                row.name.label(t, X(0), cy, W(0), type::label(), font::sans(), palette::foreground());
                row.role.label(t, X(1), cy, W(1), type::label(), font::sans(), palette::secondaryForeground());
                row.how.label(t, X(2), cy, W(2), type::label(), font::mono(), palette::foreground());
                row.where.label(t, X(3), cy, W(3), type::label(), font::mono(), palette::foreground());
                row.want.label(t, X(4), cy, W(4) + 10.0, type::label(), font::sans(), palette::warning());
                y += kRow;
            }
        }

    private:
        std::vector<Row> mRows;
        bool mAllRight = true;
    };

    class CheckCard : public Card
    {
    public:
        std::shared_ptr<TextButton> button = std::make_shared<TextButton>("Check again");
        CheckCard() : Card("IS THIS MACHINE READY?")
        {
            addChild(button);
            button->opacity.set(0.0);
        }
        double wants(double) const override { return kHead + 16.0 + std::max(64.0, mTall) + 4.0; }
        void show(const MonitorModel::View &v) override
        {
            const Guard &g = v.guard;
            mReady = ready(g.life, g.available, g.reason, "synos-guard");
            if (!mReady) return;
            mBusy = g.checking;
            size_t bad = 0;
            for (const Check &c : g.checks) bad += c.result != "pass";
            mGood = bad == 0;
            mRight.set(g.checks.empty() ? "" : bad ? std::to_string(bad) + " to look at" : "yes");
            mChecks = g.checks;
        }

    protected:
        double rightInset() const override { return 144.0; }
        artboard::Color rightInk() const override { return mGood ? palette::success() : palette::warning(); }
        void tick(double now) override
        {
            button->x.set(width.value() - 16.0 - 120.0);
            button->y.set(4.0);
            button->width.set(120.0);
            button->height.set(metric::touchTarget());
            button->enabled = mReady && !mBusy;
            const double want = !mReady ? 0.0 : mBusy ? 0.4 : 1.0;
            if (want != mButton) button->opacity.animateTo(mButton = want, motion::fade(), artboard::Easing::EaseInOutSine, now);
        }
        void body(artboard::IRenderTarget &t, const artboard::Rect &r) const override
        {
            static const std::map<std::string, const char *> names = {
                {"kernel_rt", "Real-time kernel"}, {"rtprio", "Real-time priority"}, {"memlock", "Memory kept in RAM"}, {"nice", "Priority of other threads"},
                {"governor", "Processor speed"}, {"thermal", "Heat"}, {"swap", "Swap"}, {"isolated_cores", "Cores for audio alone"},
                {"usb_autosuspend", "USB sound stays awake"}, {"idle_states", "Deep idle states"}};
            const double nameW = std::min(210.0, r.w * 0.3), x = r.x + 20.0 + nameW, w = r.w - 20.0 - nameW - 74.0;
            const double top = r.y + 16.0;
            double y = top;
            for (const Check &c : mChecks)
            {
                const artboard::Color ink = c.result == "pass" ? palette::success() : c.result == "warn" ? palette::warning() : c.result == "fail" ? palette::destructive() : quiet();
                fillRounded(t, {r.x, y, r.w, 1.0}, 0, surface::hairline());
                const double cy = y + 20.0;
                fillRounded(t, {r.x, cy - 4.0, 8.0, 8.0}, 4.0, ink);
                const auto n = names.find(c.name);
                words(t, n == names.end() ? c.name : n->second, r.x + 20.0, cy, nameW - 12.0, type::label(), font::sans(), palette::foreground());
                words(t, c.result, r.x + r.w - 64.0, cy, 64.0, type::label(), font::sans(), ink, Align::Right);
                double line = cy;
                for (const std::string &l : wrapped(t, c.reason, w, type::label(), font::sans(), 3))
                {
                    words(t, l, x, line, w, type::label(), font::sans(), palette::secondaryForeground());
                    line += 18.0;
                }
                if (!c.fix.empty())
                    for (const std::string &l : wrapped(t, c.fix, w, type::caption(), font::mono(), 3))
                    {
                        words(t, l, x, line, w, type::caption(), font::mono(), palette::foreground());
                        line += 17.0;
                    }
                y = line + 4.0;
            }
            mTall = y - top;
        }

    private:
        std::vector<Check> mChecks;
        mutable double mTall = 0.0;
        bool mReady = false, mBusy = false, mGood = true;
        double mButton = 0.0;
    };
}
}
