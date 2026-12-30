#include "LiveView.h"
#include "Dial.h"
#include "MacroPanel.h"
#include "Notation.h"
#include "ParamFormat.h"
#include "ParamMenu.h"
#include "../../../interstellar/app/widgets/Glyphs.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace solaris_ui
{
    using namespace artboard;
    using namespace paramfmt;
    namespace textfit = interstellar_v1::textfit;
    namespace glyph = interstellar_v1::glyph;

    namespace
    {
        constexpr double kRowMin = 56.0, kCellH = 34.0, kCellGap = 9.0, kGap = 6.0, kPadX = 10.0, kAskH = 52.0, kMenuW = 290.0;
        constexpr double kDialTravel = 170.0, kSendMs = 33.0, kReadEvery = 500.0;
        const std::string kDot = "  \xC2\xB7  ";

        /** A pinned number, as the shared formatting wants it. */
        solaris::ParamModel paramOf(const solaris::PinModel &p)
        {
            solaris::ParamModel q;
            q.label = p.label;
            q.unit = p.unit;
            q.min = p.min;
            q.max = p.max;
            q.integer = p.integer;
            q.logScale = p.logScale;
            return q;
        }
        std::string textOf(const solaris::PinModel &p, double v) { return p.unit == "dB" && v <= -119.95 ? "-inf dB" : formatValue(paramOf(p), v); }
        /** Where its bar stands: a fader's from -60 dB, any other over its range. */
        double unitOf(const solaris::PinModel &p, double v)
        {
            if (p.unit == "dB" && p.min <= -119.95) return std::clamp((v + 60.0) / (p.max + 60.0), 0.0, 1.0);
            return toUnit(paramOf(p), v);
        }
        double levelOf(const float (&peak)[2])
        {
            const double a = std::max((double)peak[0], (double)peak[1]);
            return a <= 1e-6 ? 0.0 : std::clamp((20.0 * std::log10(a) + 60.0) / 60.0, 0.0, 1.0);
        }
        Rect cut(const Rect &a, const Rect &b)
        {
            const double x = std::max(a.x, b.x), y = std::max(a.y, b.y);
            return Rect{x, y, std::max(0.0, std::min(a.right(), b.right()) - x), std::max(0.0, std::min(a.bottom(), b.bottom()) - y)};
        }
        void words(IRenderTarget &t, const std::string &s, double x, double cy, double room, double px, const char *family, const Color &c, double align = 0.0)
        {
            if (room <= 4.0 || c.a <= 0.001) return;
            const std::string fit = textfit::ellipsize(t, s, room, px, family);
            t.setFill(c);
            t.drawText(fit, x + (room - t.measureText(fit, px, family)) * align, textfit::baseline(cy, px), px, family);
        }
        bool settled(const LiveAmount &a) { return !a.p.isAnimating(); }
        bool settled(const LiveText &a) { return a.amount() >= 1.0; }
    }

    LiveView::LiveView()
    {
        mAgent = std::make_shared<cosmo_v2::AgentPanel>();
        mAgent->setIntro(say("I can change anything this screen has no room for. Ask in your own words; every change is one step of Undo."));
        mAgent->scaleX.set(kAgentScale);
        mAgent->scaleY.set(kAgentScale);
        mAgent->pivotX.set(0.0);
        mAgent->pivotY.set(0.0);
        addChild(mAgent);
    }

    double LiveView::macH() const { return std::clamp(height.value() * 0.34, 172.0, 300.0); }
    double LiveView::sideW() const { return width.value() >= 1200.0 ? 340.0 : 300.0; }
    double LiveView::linesW() const { return width.value() - (narrow() ? 0.0 : sideW() * mSide.value()); }
    Rect LiveView::padArea() const
    {
        const double in = macH() - 16.0 - kGap;
        return Rect{kPadX, height.value() - macH() + 8.0, width.value() - 2.0 * kPadX, in * 1.1 / 2.1};
    }
    Rect LiveView::dialArea() const
    {
        const Rect p = padArea();
        return Rect{p.x, p.bottom() + kGap, p.w, height.value() - 8.0 - p.bottom() - kGap};
    }

    double LiveView::liveOf(const std::string &address, double own) const
    {
        for (const auto &b : mBindings)
            if (b.address == address) return b.live;
        return own;
    }

    void LiveView::bind(const solaris::AppModel &m)
    {
        if (m.projectPath != mSong) // another song: nothing to travel from
        {
            mSong = m.projectPath;
            mRows.clear();
            mPads.clear();
            mDials.clear();
            mOpen.clear();
            mPlaced = false;
        }
        mBindings = m.bindings;
        mKnobNames = knobsOf(m);
        const auto strip = [&](const std::string &id) -> const solaris::StripModel * {
            for (const auto &s : m.strips)
                if (s.id == id) return &s;
            return nullptr;
        };

        // the lines, in the model's order; one gone shrinks out where it was
        std::vector<Row> rows;
        for (const auto &id : m.liveLines)
        {
            const solaris::StripModel *s = strip(id);
            if (!s) continue;
            Row r;
            for (auto &x : mRows)
                if (x.m.id == id) { r = std::move(x); x.m.id.clear(); break; }
            r.leaving = false;
            r.m = *s;
            r.name.set(s->name);
            r.mute.set(s->mute ? say("Muted") : say("Mute"));
            // what it is, and what feeds it
            std::string sub;
            if (s->kind == "instrument")
            {
                sub = s->devices.empty() ? std::string() : s->devices.front().label;
                const auto add = [&](const std::string &w) { sub += (sub.empty() ? "" : " \xC2\xB7 ") + w; };
                if (!s->midiProblem.empty()) sub = s->midiProblem;
                else if (s->midi.empty()) add(m.armed == s->id ? say("the keyboard") : say("no keyboard"));
                else
                {
                    add(s->midi);
                    for (const auto &p : m.settings.midiPorts)
                        if (p.name == s->midi)
                        {
                            if (p.low > 0 || p.high < 127) add(solaris::pitchName(p.low) + "\xE2\x80\x93" + solaris::pitchName(p.high));
                            if (const int up = p.transpose + p.shift; up != 0) add((up > 0 ? "+" : "") + std::to_string(up));
                        }
                }
            }
            else if (!s->input.empty())
            {
                for (const auto &p : m.ports)
                    if (p.id == s->input) sub = p.name;
                if (s->monitor == "off") sub += " \xC2\xB7 " + say("not heard");
            }
            r.sub.set(sub);
            // its numbers, keyed by address: one that stays keeps its place in time
            for (auto &n : r.numbers) n.leaving = true;
            std::vector<Number> numbers;
            for (const auto &p : m.pins)
            {
                if (p.strip != id) continue;
                Number n;
                for (auto &x : r.numbers)
                    if (x.m.address == p.address) { n = std::move(x); x.m.address.clear(); break; }
                n.leaving = false;
                n.m = p;
                n.name.set(p.label == "Volume" ? say("Volume") : p.label);
                numbers.push_back(std::move(n));
            }
            r.numbers = std::move(numbers);
            rows.push_back(std::move(r));
        }
        for (size_t i = 0; i < mRows.size(); ++i)
            if (!mRows[i].m.id.empty())
            {
                mRows[i].leaving = true;
                rows.insert(rows.begin() + (long)std::min(i, rows.size()), std::move(mRows[i]));
            }
        mRows = std::move(rows);
        if (!mOpen.empty() && std::find(m.liveLines.begin(), m.liveLines.end(), mOpen) == m.liveLines.end()) mOpen.clear();

        // the pads and the dials
        const auto keep = [](auto &was, auto &now) {
            for (auto &x : was)
                if (!x.m.id.empty() && x.a.value() > 0.0) { x.leaving = true; now.push_back(std::move(x)); }
            was = std::move(now);
        };
        std::vector<Pad> pads;
        for (const auto &x : m.macros)
        {
            Pad p;
            bool fresh = true;
            for (auto &w : mPads)
                if (w.m.id == x.id) { p = std::move(w); w.m.id.clear(); fresh = false; break; }
            p.leaving = false;
            if (!fresh && x.runs != p.runs) p.fired = true;
            p.runs = x.runs;
            p.m = x;
            p.name.set(x.name);
            const auto does = !x.problem.empty() ? std::vector<std::string>{x.problem} : x.script.empty() ? std::vector<std::string>{say("nothing yet")}
                                                 : macroItems(m.strips, m.scenes, x.script, true);
            std::string all, more;
            for (size_t i = 0; i < does.size(); ++i)
            {
                all += (i ? "  \xC2\xB7  " : "") + does[i];
                if (i) more += (i > 1 ? "  \xC2\xB7  " : "") + does[i];
            }
            p.does.set(all);
            p.first.set(does.empty() ? std::string() : does[0]);
            p.more.set(more);
            const size_t i = pads.size();
            p.key.set(x.trigger + (i < 6 ? (x.trigger.empty() ? "" : " \xC2\xB7 ") + std::to_string(i + 1) : std::string()));
            pads.push_back(std::move(p));
        }
        keep(mPads, pads);
        std::vector<Dial> dials;
        for (const auto &x : m.knobs)
        {
            Dial d;
            for (auto &w : mDials)
                if (w.m.id == x.id) { d = std::move(w); w.m.id.clear(); break; }
            d.leaving = false;
            d.m = x;
            d.name.set(x.name);
            std::string to;
            for (const auto &l : x.destinations) to += (to.empty() ? "" : " \xC2\xB7 ") + l.owner.substr(0, l.owner.find(" \xC2\xB7 ")) + " " + l.label;
            d.moves.set(!x.formula.empty() ? fillIn(tr("driven by {1}"), bindingText(x.formula)) : to.empty() ? say("moves nothing yet") : to);
            dials.push_back(std::move(d));
        }
        keep(mDials, dials);

        // the monitor's
        std::vector<Port> ports;
        for (const auto &x : m.settings.midiPorts)
        {
            Port p;
            for (auto &w : mPorts)
                if (w.name == x.name) p = w;
            if (p.name.empty()) p.messages = x.messages;
            p.name = x.name;
            p.on = x.on;
            p.connected = x.connected;
            ports.push_back(p);
        }
        mPorts = std::move(ports);
        mInputs.clear();
        for (const auto &id : m.liveLines)
            if (const auto *s = strip(id); s && !s->input.empty())
                for (const auto &p : m.ports)
                    if (p.id == s->input) mInputs.emplace_back(id, p.name);
        mOut = std::string();
        for (const auto &d : m.devices)
            if (d.id == m.settings.output && !m.settings.output.empty()) mOut = d.name;
        if (mOut.empty()) mOut = m.settings.output.empty() ? say("System default") : m.settings.output;

        // the agent, and sentences it can be sent with one tap — about the numbers on this screen
        mAgent->setCurrentAgent(m.settings.agent);
        mAgent->setConversation(m.assist);
        mAgentReady = m.assist.state == "ready" || m.assist.state == "busy";
        mAsks.clear();
        for (const auto &r : mRows)
            for (const auto &n : r.numbers)
                if (!r.leaving && mAsks.size() < 2 && n.m.label != "Volume") { mAsks.push_back(say("More {1} on {2}", n.m.label, r.m.name)); break; }
        mAsks.push_back(say("What changed?"));
        mBusy = true;
    }

    void LiveView::live(const solaris::AppModel &m, double nowMs)
    {
        const double dt = mLiveMs < 0.0 ? 0.0 : std::clamp(nowMs - mLiveMs, 0.0, 100.0);
        mLiveMs = nowMs;
        const auto fall = [&](double &v, double want) { v = want >= v ? want : std::max(want, v - dt / (3.0 * motion::kMeterFallMs)); };
        for (auto &r : mRows)
            for (const auto &s : m.strips)
                if (s.id == r.m.id) fall(r.level, levelOf(s.peak));
        fall(mMasterLevel, levelOf(m.transport.masterPeak));
        for (auto &p : mPorts)
            for (const auto &x : m.settings.midiPorts)
                if (x.name == p.name && x.messages != p.messages) { p.messages = x.messages; p.at = nowMs; }
        if (nowMs - mReadMs < kReadEvery) return;
        mReadMs = nowMs;
        mCpuNow = m.transport.playing || m.transport.monitoring ? m.transport.cpu : 0.0;
        mLufs = m.transport.playing ? m.loudness.shortTerm : m.loudness.live;
        mDelay = m.transport.latencyMs;
        mXruns = m.transport.xruns;
        for (const auto &in : mInputs)
            for (const auto &s : m.strips)
                if (s.id == in.first) mInputDb[s.id] = std::max(s.rms[0], s.rms[1]) > 1e-6f ? 20.0 * std::log10((double)std::max(s.rms[0], s.rms[1])) : -144.0;
    }

    void LiveView::layout()
    {
        const double W = width.value(), H = height.value();
        const bool now = narrow();
        if (!mSideInit || now != mWasNarrow) mSideOpen = !now; // no room beside the rows: it waits behind its tabs
        mSideInit = true;
        mWasNarrow = now;
        const double bodyH = std::max(0.0, H - kBarH - macH()), ask = kAskH * mAskAmt.value();
        mAgent->x.set(W - sideW() * mSide.value());
        mAgent->y.set(kBarH);
        mAgent->width.set(sideW() / kAgentScale);
        mAgent->height.set(std::max(0.0, bodyH - ask) / kAgentScale);
        mAgent->opacity.set(mSide.value() <= 0.001 ? 0.0 : 1.0 - mTabAmt.value());
        mAgent->inputTransparent = mMenuOpen || mTab != 0 || !mSideOpen;
        mAgent->layout();
    }

    void LiveView::flush(double nowMs, bool now)
    {
        if (!mUnsent || mHeld.empty() || (!now && nowMs - mSentMs < kSendMs)) return;
        mUnsent = false;
        mSentMs = nowMs;
        send("set " + mHeld + ".value=" + storeText(mHeldAt, false));
    }

    void LiveView::advance(double nowMs)
    {
        flush(nowMs, false);
        const double W = width.value(), H = height.value();
        const bool sized = W != mWasW || H != mWasH; // the window's own size: followed, not travelled to
        mWasW = W;
        mWasH = H;
        bool busy = false;
        const auto go = [&](LiveAmount &a, double want, double ms) {
            a.to(want, mPlaced ? ms : 0.0, nowMs);
            busy |= !settled(a);
        };
        const auto fade = [&](LiveText &x) { x.advance(nowMs); busy |= !settled(x); };
        go(mSide, mSideOpen ? 1.0 : 0.0, motion::kReflowMs);
        go(mTabAmt, mTab == 1 ? 1.0 : 0.0, motion::kCrossFadeMs);
        go(mMenu, mMenuOpen ? 1.0 : 0.0, mMenuOpen ? motion::kModalOpenMs : motion::kModalCloseMs);
        go(mAskAmt, mAgentReady ? 1.0 : 0.0, motion::kReflowMs);
        go(mCpu, mCpuNow, motion::kCatchUpMs);

        // the rows: an equal share each, never under kRowMin; the open one as much as its numbers ask, or three shares
        const double avail = std::max(0.0, H - kBarH - macH());
        int n = 0;
        for (const auto &r : mRows) n += r.leaving ? 0 : 1;
        const double who = W < 900.0 ? 128.0 : 158.0, room = std::max(60.0, linesW() - 4.0 - who - 14.0 - 24.0 - 74.0);
        const int cols = std::clamp((int)(room / 118.0), 1, 3);
        double openH = 0.0;
        for (const auto &r : mRows)
            if (!r.leaving && r.m.id == mOpen)
            {
                const int lines = ((int)r.numbers.size() + cols - 1) / cols;
                openH = std::max(lines * (kCellH + kCellGap) - kCellGap + 24.0, avail * 3.2 / (n - 1 + 3.2));
            }
        const double each = openH > 0.0 ? (n > 1 ? std::max(kRowMin, (avail - openH) / (n - 1)) : kRowMin) : n > 0 ? std::max(kRowMin, avail / n) : 0.0;
        double content = 0.0;
        for (auto &r : mRows)
        {
            const bool open = r.m.id == mOpen && !r.leaving;
            const double want = r.leaving ? 0.0 : open ? openH : each;
            if (mPlaced) r.h.placed = true; // one that comes later grows in from nothing
            go(r.h, want, sized && !r.leaving ? 0.0 : motion::kReflowMs);
            go(r.off, r.m.audible ? 0.0 : 1.0, motion::kSelectMs);
            for (LiveText *x : {&r.name, &r.sub, &r.mute}) fade(*x);
            const int count = (int)r.numbers.size();
            const int fit = std::max(1, (int)((want - 12.0 + kCellGap) / (kCellH + kCellGap)));
            const int lines = open ? (count + cols - 1) / cols : std::min(fit, (count + cols - 1) / cols);
            if (!r.leaving) go(r.lines, lines, motion::kReflowMs);
            for (int i = 0; i < count; ++i)
            {
                Number &x = r.numbers[(size_t)i];
                const double v = liveOf(x.m.address, x.m.value);
                const double hair = 1e-6 * std::max(1.0, x.m.max - x.m.min);
                if (x.seen && std::fabs(v - x.last) > hair) x.hotAt = nowMs; // whoever moved it
                x.seen = true;
                x.last = v;
                const bool lit = nowMs - x.hotAt < kHotMs;
                go(x.hot, lit ? 1.0 : 0.0, lit ? 80.0 : 600.0);
                go(x.now, v, motion::kCatchUpMs);
                if (mPlaced) x.shown.placed = true;
                go(x.shown, i < lines * cols ? 1.0 : 0.0, motion::kSelectMs);
                fade(x.name);
                busy |= lit; // it has yet to go out
            }
            content += r.h.value();
        }
        mRows.erase(std::remove_if(mRows.begin(), mRows.end(), [](const Row &r) { return r.leaving && r.h.value() <= 0.0; }), mRows.end());
        go(mEmptyRows, n == 0 ? 1.0 : 0.0, motion::kSelectMs);
        mScroll.setExtent(kBarH, avail, content);

        // the pads and the dials: one row while they fit six (four), two rows after, then they scroll
        const auto place = [&](auto &cells, const Rect &area, int most, int least, interstellar_v1::EasedScroll &scroll) {
            int count = 0;
            for (const auto &c : cells) count += c.leaving ? 0 : 1;
            const int across = std::clamp(count, least, most), rows = std::max(1, (count + across - 1) / across);
            const double w = (area.w - (across - 1) * kGap) / across, h = rows == 1 ? area.h : std::max(kTarget, (area.h - kGap) / 2.0);
            scroll.setExtent(area.y, area.h, rows * (h + kGap) - kGap);
            busy |= scroll.advance(nowMs);
            int i = 0;
            for (auto &c : cells)
            {
                if (mPlaced) c.a.placed = true;
                if (!c.leaving)
                {
                    const double ms = sized || !c.x.placed ? 0.0 : motion::kReflowMs;
                    c.x.to(area.x + (i % across) * (w + kGap), ms, nowMs);
                    c.y.to(area.y + (i / across) * (h + kGap), ms, nowMs);
                    c.w.to(w, ms, nowMs);
                    c.h.to(h, ms, nowMs);
                    ++i;
                }
                else for (LiveAmount *p : {&c.x, &c.y, &c.w, &c.h}) p->to(p->last, 0.0, nowMs);
                go(c.a, c.leaving ? 0.0 : 1.0, motion::kSelectMs);
                busy |= !settled(c.x) || !settled(c.y) || !settled(c.w);
            }
            cells.erase(std::remove_if(cells.begin(), cells.end(), [](const auto &c) { return c.leaving && c.a.value() <= 0.0; }), cells.end());
            return count;
        };
        const int pads = place(mPads, padArea(), 6, 3, mPadScroll), dials = place(mDials, dialArea(), 4, 2, mDialScroll);
        for (auto &p : mPads)
        {
            go(p.lit, p.m.engaged || p.m.current ? 1.0 : 0.0, motion::kSelectMs);
            go(p.rest, p.m.on ? 0.0 : 1.0, motion::kSelectMs);
            if (p.fired) { p.flash.p.set(1.0); p.flash.last = 1.0; p.flash.placed = true; p.fired = false; }
            go(p.flash, 0.0, 500.0);
            for (LiveText *x : {&p.name, &p.does, &p.first, &p.more, &p.key}) fade(*x);
        }
        for (auto &d : mDials)
        {
            go(d.turn, d.m.id == mHeld ? mHeldAt : liveOf(d.m.id + ".value", d.m.value), d.m.id == mHeld ? 0.0 : motion::kCatchUpMs);
            for (LiveText *x : {&d.name, &d.moves}) fade(*x);
        }
        go(mEmptyPads, pads == 0 ? 1.0 : 0.0, motion::kSelectMs);
        go(mEmptyDials, dials == 0 ? 1.0 : 0.0, motion::kSelectMs);
        for (auto &p : mPorts) { const bool on = nowMs - p.at < 120.0; go(p.lit, on ? 1.0 : 0.0, on ? 0.0 : 250.0); busy |= on; }

        mMonScroll.setExtent(kBarH, avail, mMonitorH);
        busy |= mScroll.advance(nowMs);
        busy |= mMonScroll.advance(nowMs);
        mHover.advance(nowMs);
        mPlaced = true;
        mBusy = busy;
        layout(); // the panel sits where the eased amounts are NOW
        Segment::advance(nowMs);
    }

    bool LiveView::wantsFrames(const solaris::AppModel &m, double nowMs) const
    {
        if (mBusy || mUnsent) return true;
        const auto moved = [](double was, double now) { return std::fabs(was - now) > 0.004; };
        if (moved(mMasterLevel, levelOf(m.transport.masterPeak))) return true;
        for (const auto &r : mRows)
            for (const auto &s : m.strips)
                if (s.id == r.m.id && moved(r.level, levelOf(s.peak))) return true;
        for (const auto &p : mPorts)
            for (const auto &x : m.settings.midiPorts)
                if (x.name == p.name && x.messages != p.messages) return true;
        return m.transport.monitoring && nowMs - mReadMs >= kReadEvery; // the figures, twice a second
    }

    // ── input ───────────────────────────────────────────────────────────────────────────────────

    const LiveView::Hit *LiveView::hitAt(const Point &p) const
    {
        for (auto it = mHits.rbegin(); it != mHits.rend(); ++it) // what was painted last is on top
            if (it->r.contains(p)) return &*it;
        return nullptr;
    }

    int LiveView::hoverOf(const Hit &h) const
    {
        const auto at = [&](const auto &list, int base) {
            for (size_t i = 0; i < list.size() && i < 60; ++i)
                if (list[i].m.id == h.id) return base + (int)i;
            return -1;
        };
        switch (h.part)
        {
        case kMode: return 0;
        case kPanic: return 1;
        case kAgentTab: return 2;
        case kMonitorTab: return 3;
        case kMenuRow: return 4 + std::atoi(h.id.c_str());
        case kAsk: return 10 + std::atoi(h.id.c_str());
        case kLine: return at(mRows, 20);
        case kMute: return at(mRows, 80);
        case kPad: return at(mPads, 140);
        case kKnob: return at(mDials, 200);
        default: return -1;
        }
    }

    double LiveView::hit(Part part, const std::string &id, const Rect &r, const Rect &within, bool on) const
    {
        const Rect c = cut(r, within);
        if (!on || c.w <= 0.0 || c.h <= 0.0) return 0.0;
        mHits.push_back({part, id, c});
        const int h = hoverOf(mHits.back());
        return h < 0 ? 0.0 : mHover.amount(h);
    }

    Rect LiveView::rectOf(Part part, const std::string &id) const
    {
        for (const auto &h : mHits)
            if (h.part == part && (id.empty() || h.id == id)) return h.r;
        return Rect{};
    }
    double LiveView::openAmount(const std::string &id) const { for (const auto &r : mRows) if (r.m.id == id) return r.h.value(); return 0.0; }
    double LiveView::level(const std::string &id) const { if (id.empty()) return mMasterLevel; for (const auto &r : mRows) if (r.m.id == id) return r.level; return 0.0; }
    double LiveView::hot(const std::string &a) const { for (const auto &r : mRows) for (const auto &n : r.numbers) if (n.m.address == a) return n.hot.value(); return 0.0; }
    double LiveView::numberShown(const std::string &a) const { for (const auto &r : mRows) for (const auto &n : r.numbers) if (n.m.address == a) return n.shown.value(); return 0.0; }
    double LiveView::turned(const std::string &id) const { for (const auto &d : mDials) if (d.m.id == id) return d.turn.value(); return 0.0; }
    double LiveView::padLit(const std::string &id) const { for (const auto &p : mPads) if (p.m.id == id) return p.lit.value(); return 0.0; }
    double LiveView::padFlash(const std::string &id) const { for (const auto &p : mPads) if (p.m.id == id) return p.flash.value(); return 0.0; }

    void LiveView::showTab(int tab)
    {
        if (mSideOpen && mTab == tab) mSideOpen = false;
        else { mTab = tab; mSideOpen = true; }
        mBusy = true;
    }

    bool LiveView::pressKey(int k)
    {
        if (k < '1' || k > '6') return false;
        int i = k - '1';
        for (const auto &p : mPads)
            if (!p.leaving && i-- == 0) { send("macro run " + std::string(p.m.id)); return true; }
        return true; // a pad that is not there: the key is still this screen's
    }

    bool LiveView::dismiss()
    {
        if (!mMenuOpen) return false;
        mMenuOpen = false;
        mBusy = true;
        return true;
    }

    void LiveView::openNumber(const std::string &address, const Point &world) const
    {
        if (!onMenu) return;
        ParamTarget p;
        p.address = address;
        for (const auto &b : mBindings)
            if (b.address == address) p.formula = b.formula;
        for (const auto &r : mRows)
            for (const auto &n : r.numbers)
                if (n.m.address == address)
                {
                    p.value = textOf(n.m, liveOf(address, n.m.value));
                    p.pin = n.m.automatic ? "add" : "delete";
                }
        p.learn = address.rfind("kn_", 0) != 0;
        p.knobs = mKnobNames;
        PropertyHooks h;
        h.command = [this](const std::string &l) { return send(l); };
        h.rename = [this](const std::string &c, Point at, std::function<void(const std::string &)> done) { if (onRename) onRename(c, at, std::move(done)); };
        h.copy = [this](const std::string &t) { if (onCopy) onCopy(t); };
        h.menu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point at) { if (onMenu) onMenu(std::move(items), at); };
        onMenu(paramMenuItems(p, h, world), world);
    }

    bool LiveView::handleGesture(const Gesture &g, const Point &local)
    {
        const Hit *at = hitAt(local);
        const Hit found = at ? *at : Hit{Part(0), std::string(), Rect{}};
        const auto region = [&](const Point &p) {
            const double bottom = height.value() - macH();
            if (p.y >= dialArea().y) return 3;
            if (p.y >= bottom) return 2;
            if (p.y < kBarH) return 0;
            return p.x >= width.value() - sideW() * mSide.value() ? 4 : 1;
        };
        const auto scroll = [&](int where, double by) {
            if (where == 1) mScroll.scrollBy(by);
            if (where == 2) mPadScroll.scrollBy(by);
            if (where == 3) mDialScroll.scrollBy(by);
            if (where == 4 && mTab == 1) mMonScroll.scrollBy(by);
        };
        const bool left = g.button == PointerButton::Left;
        switch (g.type)
        {
        case Gesture::Type::Move:
            mHover.setHovered(at ? hoverOf(found) : -1);
            return true;
        case Gesture::Type::Scroll:
            scroll(region(local), g.delta.y);
            return true;
        case Gesture::Type::Down:
            mHeld.clear();
            mDragged = false;
            mDragScroll = 0;
            if (!left) return true;
            if (mMenuOpen && found.part != kMenuRow && found.part != kMode) { dismiss(); mDragged = true; return true; }
            // a pad sounds as the finger lands, not as it lifts — unless the finger may be about to scroll
            if (found.part == kPad && !mPadScroll.scrollable()) send("macro run " + found.id);
            if (found.part == kKnob)
                for (const auto &d : mDials)
                    if (d.m.id == found.id && d.m.formula.empty() && (!mDialScroll.scrollable() || local.x < d.x.value() + d.h.value() + 12.0))
                    {
                        mHeld = d.m.id;
                        mHeldAt = mHeldFrom = d.m.value;
                        mHeldY = local.y;
                    }
            mDragY = local.y;
            if (mHeld.empty()) mDragScroll = region(local);
            return true;
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
            if (!mHeld.empty())
            {
                const double to = std::clamp(mHeldFrom + (mHeldY - local.y) / kDialTravel, 0.0, 1.0);
                if (to != mHeldAt) { mHeldAt = to; mUnsent = true; }
            }
            else if (mDragScroll) scroll(mDragScroll, mDragY - local.y);
            mDragY = local.y;
            return true;
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            flush(0.0, true); // where the hand let go, whatever was sent on the way
            mHeld.clear();
            return true;
        case Gesture::Type::LongPress:
            if (!left || mDragged) return true;
            [[fallthrough]];
        case Gesture::Type::RightClick:
            if (found.part == kNumber || found.part == kKnob)
            {
                mHeld.clear();
                openNumber(found.part == kKnob ? found.id + ".value" : found.id, g.pos);
            }
            return true;
        case Gesture::Type::Click:
        case Gesture::Type::DoubleClick:
        {
            if (!at || mDragged) return true;
            switch (found.part)
            {
            case kMode: mMenuOpen = !mMenuOpen; mBusy = true; break;
            case kMenuRow:
                if (found.id == "0") dismiss();
                if (found.id == "3") { dismiss(); if (onEdit) onEdit(); }
                break; // the two between are later: the menu stays, and says so
            case kPanic:
                if (send("midi panic") && onNotice) onNotice(say("All notes off"));
                break;
            case kAgentTab: showTab(0); break;
            case kMonitorTab: showTab(1); break;
            case kLine: mOpen = mOpen == found.id ? std::string() : found.id; mBusy = true; break;
            case kMute:
                for (const auto &r : mRows)
                    if (r.m.id == found.id) { send("set " + found.id + ".mute=" + (r.m.mute ? "false" : "true")); break; }
                break;
            case kPad:
                if (mPadScroll.scrollable()) send("macro run " + found.id);
                break;
            case kAsk:
                if (const size_t i = (size_t)std::atoi(found.id.c_str()); i < mAsks.size() && onAsk) onAsk(shown(mAsks[i]));
                break;
            default: break;
            }
            return true;
        }
        default:
            return true;
        }
    }

    void LiveView::accessibles(std::vector<A11yNode> &out)
    {
        for (const auto &h : mHits)
        {
            const Rect r = worldRect(*this, h.r);
            const auto put = [&](const std::string &key, const char *role, const std::string &name, const std::string &value = std::string()) -> A11yNode & {
                out.push_back(a11yNode("live." + key, role, name, r, value));
                return out.back();
            };
            switch (h.part)
            {
            case kMode: put("mode", "menu", tr("Live acoustic")); break;
            case kPanic: put("panic", "button", tr("Panic")); break;
            case kAgentTab: put("agent", "tab", tr("Agent")).checked = mSideOpen && mTab == 0; break;
            case kMonitorTab: put("monitor", "tab", tr("Monitor")).checked = mSideOpen && mTab == 1; break;
            case kMenuRow:
            {
                static const char *names[] = {"Live acoustic", "Live beat", "Live looping", "Edit"};
                const int i = std::atoi(h.id.c_str());
                put("mode." + h.id, "menuitem", tr(names[i])).enabled = i == 0 || i == 3;
                break;
            }
            case kAsk: put("ask." + h.id, "button", shown(mAsks[(size_t)std::atoi(h.id.c_str())])); break;
            case kLine: case kMute:
                for (const auto &x : mRows)
                    if (x.m.id == h.id)
                    {
                        if (h.part == kLine) put(h.id, "button", x.m.name).checked = mOpen == h.id;
                        else put(h.id + ".mute", "toggle", fillIn(tr("{1} mute"), x.m.name)).checked = x.m.mute;
                    }
                break;
            case kPad:
                for (const auto &x : mPads)
                    if (x.m.id == h.id) put(h.id, "button", x.m.name, x.m.trigger).checked = x.m.engaged || x.m.current;
                break;
            case kKnob:
                for (const auto &x : mDials)
                    if (x.m.id == h.id)
                    {
                        A11yNode &n = put(h.id, "slider", x.m.name, number(liveOf(h.id + ".value", x.m.value) * 100.0, 0) + " %");
                        if (x.m.formula.empty())
                            n.step = [this, id = h.id, v = x.m.value](int dir, bool fine) { send("set " + id + ".value=" + storeText(std::clamp(v + dir * (fine ? 0.005 : 0.05), 0.0, 1.0), false)); };
                    }
                break;
            default: break;
            }
        }
    }

    // ── paint ───────────────────────────────────────────────────────────────────────────────────

    void LiveView::onPaint(IRenderTarget &t) const
    {
        mHits.clear();
        const double W = width.value(), H = height.value();
        drawRoundedRect(t, Rect{0, 0, W, H}, 0.0, Paint::filled(palette::background()));
        paintRows(t);
        paintSide(t);
        paintMacros(t);
        paintBar(t);
    }

    void LiveView::paintBar(IRenderTarget &t) const
    {
        const double W = width.value(), cy = kBarH * 0.5, a = 1.0;
        const Rect all{0, 0, W, kBarH};
        drawRoundedRect(t, all, 0.0, Paint::filled(palette::card()));
        glyph::line(t, 0, kBarH - 0.5, W, kBarH - 0.5, palette::border(), 1.0);
        const auto chip = [&](Part part, const std::string &s, double x, double w, double lit, bool caret, bool outlined) {
            const double hv = hit(part, std::string(), Rect{x, 0, w, kBarH}, all);
            const Rect r{x, cy - 16.0, w, 32.0};
            if (outlined)
                drawRoundedRect(t, r, radius::control(), Paint::filledStroked(faded(palette::destructive(), 0.16 * hv), faded(palette::destructive(), 0.45 + 0.4 * hv), 1.0));
            else drawRoundedRect(t, r, radius::control(), Paint::filled(lerpColor(palette::secondary(), palette::switchBackground(), std::max(lit, 0.45 * hv))));
            words(t, s, x + 12.0, cy, w - (caret ? 40.0 : 24.0), 13.0, font::sansMedium(),
                  outlined ? palette::destructive() : lerpColor(palette::secondaryForeground(), palette::white(), std::max(lit, hv)), caret ? 0.0 : 0.5);
            if (caret) glyph::caretDown(t, Rect{x + w - 22.0, cy - 5.0, 10.0, 10.0}, palette::secondaryForeground(), 1.4);
        };
        const auto wide = [&](const std::string &s) { return t.measureText(s, 13.0, font::sansMedium()) + 24.0; };
        const double wm = t.measureText("solaris", 15.0, font::sansSemiBold(), -0.45);
        t.setFill(palette::foreground());
        t.drawText("solaris", 14.0, textfit::baseline(cy, 15.0), 15.0, font::sansSemiBold(), -0.45);
        drawCircle(t, 14.0 + wm + 3.0, cy + 5.0, 1.8, Paint::filled(palette::primary()));
        const std::string mode = tr("Live acoustic"), panic = tr("Panic"), agent = tr("Agent"), monitor = tr("Monitor");
        chip(kMode, mode, 14.0 + wm + 18.0, wide(mode) + 18.0, 1.0, true, false);
        double x = W - 10.0 - wide(monitor);
        chip(kMonitorTab, monitor, x, wide(monitor), mSide.value() * mTabAmt.value(), false, false);
        x -= 6.0 + wide(agent);
        chip(kAgentTab, agent, x, wide(agent), mSide.value() * (1.0 - mTabAmt.value()), false, false);
        x -= 14.0 + wide(panic);
        chip(kPanic, panic, x, wide(panic), 0.0, false, true);
        const std::string cpu = number(mCpu.value() * 100.0, 0) + " %";
        words(t, cpu, x - 56.0, cy, 42.0, 13.0, font::mono(), faded(mCpu.value() > 0.8 ? palette::destructive() : palette::foreground(), a), 1.0);
        words(t, "CPU", x - 90.0, cy, 34.0, 12.0, font::sans(), palette::secondaryForeground());
    }

    void LiveView::paintRows(IRenderTarget &t) const
    {
        const double W = linesW(), H = height.value(), bottom = H - macH();
        const Rect view{0, kBarH, W, std::max(0.0, bottom - kBarH)};
        const double free = narrow() ? W - sideW() * mSide.value() : W; // what the panel covers takes no finger
        const Rect reach{0, view.y, free, view.h};
        t.save();
        t.clipRect(view.x, view.y, view.w, view.h);
        if (const double e = mEmptyRows.value(); e > 0.001)
        {
            const double cy = view.y + view.h * 0.5;
            words(t, tr("No live line yet"), 20.0, cy - 12.0, W - 40.0, 16.0, font::sansSemiBold(), faded(palette::foreground(), e), 0.5);
            words(t, tr("Add an instrument, or a line with an input, in the full window (Edit)."), 20.0, cy + 12.0, W - 40.0, 12.0, font::sans(), faded(palette::secondaryForeground(), e), 0.5);
        }
        const double who = width.value() < 900.0 ? 128.0 : 158.0;
        double y = kBarH - mScroll.value();
        for (const auto &r : mRows)
        {
            const double h = r.h.value();
            if (h <= 0.01) continue;
            if (y + h < view.y || y > view.bottom()) { y += h; continue; }
            t.save();
            t.clipRect(0.0, y, W, h);
            const double cy = y + h * 0.5, dim = 1.0 - 0.6 * r.off.value();
            const Color hue = surface::track(r.m.colour);
            const Rect name{4.0, y, who, h};
            const double nh = hit(kLine, r.m.id, name, reach, !r.leaving);
            if (r.m.id == mOpen) drawRoundedRect(t, Rect{0, y, W, h}, 0.0, Paint::filled(palette::card()));
            if (nh > 0.001) drawRoundedRect(t, name, 0.0, Paint::filled(palette::hoverWash(nh)));
            drawRoundedRect(t, Rect{0, y, 4.0, h}, 0.0, Paint::filled(faded(hue, dim)));
            r.name.draw(t, 16.0, cy - 9.0, who - 18.0, 16.0, font::sansSemiBold(), faded(palette::foreground(), dim));
            r.sub.draw(t, 16.0, cy + 11.0, who - 18.0, 12.0, font::sans(), r.m.midiProblem.empty() ? palette::secondaryForeground() : palette::destructive());
            // its level
            const Rect lev{4.0 + who + 4.0, y + 8.0, 6.0, std::max(0.0, h - 16.0)};
            drawRoundedRect(t, lev, 1.0, Paint::filled(palette::curvePlotBg()));
            const double lh = lev.h * r.level;
            if (lh > 0.5) drawRoundedRect(t, Rect{lev.x, lev.bottom() - lh, lev.w, lh}, 1.0, Paint::filled(r.level >= 0.998 ? surface::meterHigh() : hue));
            // its numbers, three across
            const double x0 = lev.right() + 14.0, room = std::max(60.0, W - 4.0 - who - 14.0 - 24.0 - 74.0);
            const int cols = std::clamp((int)(room / 118.0), 1, 3);
            const double gap = 20.0, cw = (room - (cols - 1) * gap) / cols;
            const double block = r.lines.value() * (kCellH + kCellGap) - kCellGap, top = cy - block * 0.5;
            for (size_t i = 0; i < r.numbers.size(); ++i)
            {
                const Number &n = r.numbers[i];
                const double a = n.shown.value() * dim;
                if (a <= 0.001) continue;
                const Rect c{x0 + (double)(i % (size_t)cols) * (cw + gap), top + (double)(i / (size_t)cols) * (kCellH + kCellGap), cw, kCellH};
                hit(kNumber, n.m.address, Rect{c.x, c.y - 5.0, c.w, c.h + 10.0}, reach, !r.leaving && n.shown.value() > 0.5);
                const double lit = n.hot.value();
                const std::string v = textOf(n.m, n.now.value());
                const double vw = std::min(cw * 0.6, t.measureText(v, 13.0, font::mono()));
                words(t, v, c.right() - vw, c.y + 11.0, vw + 1.0, 13.0, font::mono(), faded(lerpColor(palette::secondaryForeground(), palette::white(), lit), a));
                n.name.draw(t, c.x, c.y + 11.0, cw - vw - 8.0, 12.0, font::sans(), faded(lerpColor(palette::secondaryForeground(), palette::foreground(), lit), a));
                const Rect bar{c.x, c.y + 24.0, cw, 4.0};
                drawRoundedRect(t, bar, 1.0, Paint::filled(faded(palette::curvePlotBg(), a)));
                const double u = unitOf(n.m, n.now.value());
                if (u > 0.002) drawRoundedRect(t, Rect{bar.x, bar.y, bar.w * u, bar.h}, 1.0, Paint::filled(faded(lerpColor(faded(hue, 0.6), palette::primary(), lit), a)));
            }
            // Mute
            const double mh = std::min(48.0, h - 8.0);
            const Rect mute{W - 74.0, cy - mh * 0.5, 64.0, mh};
            const double hv = hit(kMute, r.m.id, mute, reach, !r.leaving);
            drawRoundedRect(t, mute, radius::control(), Paint::filled(lerpColor(palette::secondary(), palette::switchBackground(), std::max(r.m.mute ? r.off.value() : 0.0, 0.45 * hv))));
            r.mute.draw(t, mute.x + 4.0, cy, mute.w - 8.0, 13.0, font::sansMedium(), lerpColor(palette::secondaryForeground(), palette::white(), std::max(r.m.mute ? r.off.value() : 0.0, hv)), 0.5);
            glyph::line(t, 0.0, y + h - 0.5, W, y + h - 0.5, palette::border(), 1.0);
            t.restore();
            y += h;
        }
        mScroll.drawBar(t, free - 2.0);
        t.restore();
    }

    void LiveView::paintSide(IRenderTarget &t) const
    {
        const double s = mSide.value();
        if (s <= 0.001) return;
        const Rect r{width.value() - sideW() * s, kBarH, sideW(), std::max(0.0, height.value() - macH() - kBarH)};
        t.save();
        t.clipRect(r.x, r.y, r.w, r.h);
        drawRoundedRect(t, r, 0.0, Paint::filled(palette::card()));
        if (mTabAmt.value() > 0.001) paintMonitor(t, r, mTabAmt.value());
        // one tap to the agent: sentences about what is on this screen, under its field
        if (const double a = mAskAmt.value() * (1.0 - mTabAmt.value()); a > 0.001)
        {
            double x = r.x + 10.0;
            const double top = r.bottom() - kAskH * mAskAmt.value();
            for (size_t i = mAsks.size(); i-- > 0;) // "What changed?" first: it always fits
            {
                const std::string w = shown(mAsks[i]);
                const double room = r.right() - 10.0 - x, cw = std::min(t.measureText(w, 12.0, font::sans()) + 20.0, room);
                if (room < 70.0) break;
                const double hv = hit(kAsk, std::to_string(i), Rect{x, top + 4.0, cw, kTarget}, r, mTab == 0 && mSideOpen);
                const Rect c{x, top + 9.0, cw, 34.0};
                drawRoundedRect(t, c, radius::control(), Paint::filled(faded(lerpColor(palette::secondary(), palette::switchBackground(), 0.45 * hv), a)));
                words(t, w, x + 10.0, c.y + 17.0, cw - 20.0 + 1.0, 12.0, font::sans(), faded(lerpColor(palette::secondaryForeground(), palette::white(), hv), a));
                x += cw + 6.0;
            }
        }
        glyph::line(t, r.x + 0.5, r.y, r.x + 0.5, r.bottom(), palette::border(), 1.0);
        t.restore();
    }

    void LiveView::paintMonitor(IRenderTarget &t, const Rect &r, double a) const
    {
        const double x = r.x + 14.0, w = r.w - 28.0;
        const Color dim = faded(palette::secondaryForeground(), a), ink = faded(palette::foreground(), a);
        double y = r.y + 10.0 - mMonScroll.value();
        const double from = y;
        const auto title = [&](const std::string &s) { words(t, s, x, y + 9.0, w, 12.0, font::sansSemiBold(), ink); y += 24.0; };
        const auto line = [&](const std::string &k, const std::string &v, const Color &c) {
            const double vw = std::min(w * 0.6, t.measureText(v, 12.5, font::mono()));
            words(t, v, x + w - vw, y + 11.0, vw + 1.0, 12.5, font::mono(), c);
            words(t, k, x, y + 11.0, w - vw - 10.0, 13.0, font::sans(), dim);
            y += 24.0;
        };
        title(tr("Levels"));
        const size_t n = mRows.size() + 1;
        const double gap = 6.0, cw = std::min(60.0, (w - (double)(n - 1) * gap) / (double)n), mh = 64.0;
        for (size_t i = 0; i < n; ++i)
        {
            const bool main = i + 1 == n;
            const double v = main ? mMasterLevel : mRows[i].level, cx = x + (double)i * (cw + gap);
            drawRoundedRect(t, Rect{cx, y, cw, mh}, 1.0, Paint::filled(faded(palette::curvePlotBg(), a)));
            if (v * mh > 0.5)
                drawRoundedRect(t, Rect{cx, y + mh * (1.0 - v), cw, mh * v}, 1.0,
                                Paint::filled(faded(v >= 0.998 ? surface::meterHigh() : main ? palette::foreground() : surface::track(mRows[i].m.colour), a)));
            words(t, main ? tr("Main") : mRows[i].m.name, cx, y + mh + 10.0, cw, 11.0, font::sans(), dim, 0.5);
        }
        y += mh + 30.0;
        title(tr("MIDI in"));
        if (mPorts.empty()) line(tr("No named port yet"), std::string(), dim);
        for (const auto &p : mPorts)
        {
            const bool heard = p.on && p.connected;
            const std::string why = heard ? std::string() : p.on ? tr("not connected") : tr("Off");
            line(p.name, why.empty() ? std::string("  ") : why + "   ", faded(palette::destructive(), a));
            drawCircle(t, x + w - 5.0, y - 13.0, 4.0, Paint::filled(faded(lerpColor(palette::switchBackground(), palette::success(), p.lit.value()), a)));
        }
        y += 8.0;
        title(tr("Sound"));
        line(tr("Out"), shown(mOut), ink);
        const auto db = [](double v) { return v <= -119.0 ? std::string("-inf dB") : number(v, 0) + " dB"; };
        for (const auto &in : mInputs)
        {
            const auto v = mInputDb.find(in.first);
            line(fillIn(tr("In: {1}"), in.second), db(v == mInputDb.end() ? -144.0 : v->second), ink);
        }
        line(tr("Loudness"), mLufs <= -70.0 ? std::string("\xE2\x80\x93") : number(mLufs, 1) + " LUFS", ink);
        line(tr("Latency"), mDelay > 0.0 ? number(mDelay, 1) + " ms" : std::string("\xE2\x80\x93"), ink);
        line(tr("Dropouts"), mXruns < 0 ? std::string("\xE2\x80\x93") : std::to_string(mXruns), mXruns > 0 ? faded(palette::destructive(), a) : ink);
        mMonitorH = y - from + 20.0;
        mMonScroll.drawBar(t, r.right() - 2.0, a);
    }

    void LiveView::paintMacros(IRenderTarget &t) const
    {
        const double W = width.value(), top = height.value() - macH();
        drawRoundedRect(t, Rect{0, top, W, macH()}, 0.0, Paint::filled(palette::card()));
        glyph::line(t, 0, top + 0.5, W, top + 0.5, palette::border(), 1.0);
        const Rect pads = padArea(), dials = dialArea();
        const auto empty = [&](const Rect &r, double a, const std::string &s) {
            if (a <= 0.001) return;
            drawRoundedRect(t, r, radius::control(), Paint::stroked(faded(palette::border(), a), 1.0));
            words(t, s, r.x + 14.0, r.y + r.h * 0.5, r.w - 28.0, 13.0, font::sans(), faded(palette::secondaryForeground(), a), 0.5);
        };
        t.save();
        t.clipRect(pads.x, pads.y, pads.w, pads.h);
        empty(pads, mEmptyPads.value(), tr("No macro yet: Edit, then View \xE2\x80\xBA Show Macros, or ask the agent."));
        for (const auto &p : mPads)
        {
            Rect r = p.rect();
            r.y -= mPadScroll.value();
            const double hv = hit(kPad, p.m.id, r, pads, !p.leaving), a = p.a.value(), lit = p.lit.value(), rest = 1.0 - 0.6 * p.rest.value();
            drawRoundedRect(t, r, radius::control(), Paint::filled(faded(lerpColor(lerpColor(palette::secondary(), palette::switchBackground(), 0.45 * hv), palette::primary(), lit), a)));
            if (p.flash.value() > 0.001)
                drawRoundedRect(t, Rect{r.x + 1.0, r.y + 1.0, r.w - 2.0, r.h - 2.0}, radius::control(), Paint::stroked(faded(palette::white(), p.flash.value() * a), 2.0));
            const Color ink = faded(lerpColor(palette::foreground(), palette::white(), lit), a * rest), sub = faded(lerpColor(palette::secondaryForeground(), palette::white(), lit), a * rest);
            if (r.h < 70.0)
            {
                p.name.draw(t, r.x + 10.0, r.y + r.h * 0.5 - 8.0, r.w - 20.0, 15.0, font::sansSemiBold(), ink);
                p.key.draw(t, r.x + 10.0, r.y + r.h * 0.5 + 11.0, r.w - 20.0, 11.0, font::mono(), sub);
                continue;
            }
            p.name.draw(t, r.x + 12.0, r.y + 19.0, r.w - 24.0, 18.0, font::sansSemiBold(), ink);
            const Color told = p.m.problem.empty() ? sub : faded(lerpColor(palette::destructive(), palette::white(), lit), a);
            if (r.h >= 88.0)
            {
                p.first.draw(t, r.x + 12.0, r.y + 41.0, r.w - 24.0, 12.0, font::sans(), told);
                p.more.draw(t, r.x + 12.0, r.y + 57.0, r.w - 24.0, 12.0, font::sans(), told);
            }
            else p.does.draw(t, r.x + 12.0, r.y + 40.0, r.w - 24.0, 12.0, font::sans(), told);
            p.key.draw(t, r.x + 12.0, r.bottom() - 14.0, r.w - 24.0, 11.0, font::mono(), sub, 1.0);
        }
        mPadScroll.drawBar(t, pads.right());
        t.restore();

        t.save();
        t.clipRect(dials.x, dials.y, dials.w, dials.h);
        empty(dials, mEmptyDials.value(), tr("No macro knob yet: Edit, then View \xE2\x80\xBA Show Macro Knobs, or ask the agent."));
        for (const auto &d : mDials)
        {
            Rect r = d.rect();
            r.y -= mDialScroll.value();
            const double hv = std::max(hit(kKnob, d.m.id, r, dials, !d.leaving), d.m.id == mHeld ? 1.0 : 0.0), a = d.a.value();
            drawRoundedRect(t, r, radius::control(), Paint::filled(faded(lerpColor(palette::curvePlotBg(), palette::secondary(), 0.6 * hv), a)));
            const double R = std::clamp((r.h - 16.0) * 0.5, 14.0, 30.0), cx = r.x + 12.0 + R, cy = r.y + r.h * 0.5 + R * 0.12;
            const double turn = std::clamp(d.turn.value(), 0.0, 1.0);
            dial::arc(t, cx, cy, R, dial::kArc0, dial::kArc0 + dial::kArcSpan, faded(surface::knobTrack(), a), 5.0);
            dial::arc(t, cx, cy, R, dial::kArc0, dial::kArc0 + dial::kArcSpan * turn, faded(d.m.formula.empty() ? palette::primary() : palette::primaryAlpha(0.55), a), 5.0);
            words(t, number(turn * 100.0, 0) + "%", cx - R, cy, 2.0 * R, R < 18.0 ? 11.0 : 12.5, font::mono(), faded(palette::foreground(), a), 0.5);
            const double x = cx + R + 12.0;
            d.name.draw(t, x, r.y + r.h * 0.5 - 9.0, r.right() - 8.0 - x, 15.0, font::sansSemiBold(), faded(palette::foreground(), a));
            d.moves.draw(t, x, r.y + r.h * 0.5 + 11.0, r.right() - 8.0 - x, 12.0, font::sans(), faded(palette::secondaryForeground(), a));
        }
        mDialScroll.drawBar(t, dials.right());
        t.restore();
    }

    void LiveView::onOverlay(IRenderTarget &t) const
    {
        const double a = mMenu.value();
        if (a <= 0.001) return;
        // the modes, each a finger high; the two not built say so and cannot be chosen
        static const char *names[] = {N_("Live acoustic"), N_("Live beat"), N_("Live looping"), N_("Edit")};
        static const char *notes[] = {N_("macros and knobs, no clock"), N_("later"), N_("later"), N_("the full window")};
        const Rect chip = rectOf(kMode);
        const Rect box{chip.x, kBarH - 2.0 - 6.0 * (1.0 - a), kMenuW, 4.0 * kTarget + 8.0};
        drawRoundedRect(t, box, radius::control(), Paint::filledStroked(faded(palette::popover(), a), faded(palette::border(), a), 1.0));
        for (int i = 0; i < 4; ++i)
        {
            const Rect r{box.x + 4.0, box.y + 4.0 + i * kTarget, box.w - 8.0, kTarget};
            const bool can = i == 0 || i == 3;
            const double hv = hit(kMenuRow, std::to_string(i), r, Rect{0, 0, width.value(), height.value()}, mMenuOpen);
            if (i == 0 || (can && hv > 0.001)) drawRoundedRect(t, r, radius::control(), Paint::filled(faded(palette::whiteAlpha(i == 0 ? 0.08 : 0.07 * hv), a)));
            const Color ink = faded(can ? palette::foreground() : palette::mutedForeground(), a), sub = faded(can ? palette::secondaryForeground() : palette::mutedForeground(), a);
            const std::string note = tr(notes[i]);
            const double nw = std::min(r.w * 0.6, t.measureText(note, 12.0, font::sans()));
            words(t, note, r.right() - 10.0 - nw, r.y + r.h * 0.5, nw + 1.0, 12.0, font::sans(), sub);
            words(t, tr(names[i]), r.x + 10.0, r.y + r.h * 0.5, r.w - nw - 30.0, 14.0, font::sansMedium(), ink);
        }
    }
}
}
