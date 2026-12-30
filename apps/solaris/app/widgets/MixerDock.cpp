#include "MixerDock.h"
#include "MidiMenu.h"
#include "FaderLaw.h"
#include "ParamMenu.h"
#include "../../../interstellar/app/widgets/Glyphs.h"
#include "../../../interstellar/app/widgets/TextFit.h"
#include <algorithm>
#include <tuple>
#include <cmath>
#include <cstdio>
#include <set>

namespace arstro
{
namespace solaris_ui
{
    using namespace artboard;
    namespace textfit = interstellar_v1::textfit;
    namespace glyph = interstellar_v1::glyph;

    namespace
    {
        constexpr int kSlots = 4;              // a VCA's member rows (R-MIX-19)
        constexpr int kFxSlots = 3;            // R-FX-5b: the effects a card shows (with "+N more" and "+ Effect")
        constexpr double kTitleH = 9.75;       // space::u(3): a section's title row
        constexpr double kChipStep = 22.75;    // space::u(7)
        constexpr double kChipH = 19.5;        // space::u(6)
        constexpr double kSendH = 16.25;       // space::u(5)
        constexpr double kResizeH = 4.875;     // space::u(1.5): the dock's top edge, a grip
        constexpr double kMeterAttackMs = 40.0;
        constexpr double kFrameMs = 16.0;      // the shortest catch-up: one frame

        Color fade(Color c, double a) { c.a *= a; return c; }
        std::string q(const std::string &s) { return s.find_first_of(" \t\"") == std::string::npos && !s.empty() ? s : "\"" + s + "\""; }
        std::string num(double v, int d)
        {
            char b[32];
            std::snprintf(b, sizeof b, "%.*f", d, v);
            std::string s = b;
            if (s == "-0.0" || s == "-0") s = s.substr(1);
            return s;
        }
        std::string dbText(double db) { return db <= -119.95 ? "-inf" : (db > 0.049 ? "+" : "") + num(db, 1); }
        double meterLevel(float peak)
        {
            if (peak <= 1e-6f) return 0.0;
            return std::clamp((20.0 * std::log10((double)peak) + 60.0) / 66.0, 0.0, 1.0); // −60 … +6 dBFS
        }
        double rnd(double v, double step) { return std::round(v / step) * step; }

        /** Where everything on a card is, from its left edge, width and the body's top and height. */
        struct Geo
        {
            Rect chips[kSlots], sends[2], pan, zone, mute, solo, out; // chips: a VCA's members (R-MIX-19)
            Rect titles[2];        // R-FX-5b: "Generator" (or "Input") and "Effects", over their sections
            Rect gen;              // … where the sound comes from: an instrument's chip, an audio strip's clips, an input
            Rect fx[kFxSlots];     // … the effects' slots after it
            Rect arm;              // R-REC-1: an armable strip's R (empty for a bus and the master)
            Rect clip;             // R-METER-2: the clip light, over the meters (its hit area: `clipHit`)
            double readoutY = 0;
            // R-MIX-21: the rack's band (titles, generator, effects, sends) — as much of it as the dock's height leaves
            double rackTop = 0, rackH = 0, rackA = 1;
        };
        /** R-MIX-21 (user request 2026-12-03: "the sources and buses need to fit to the height, scroll will use for horizontal
         *  scroll"): a card is ALWAYS the body's height — never scrolled. Shorter than its full layout, the rack's band
         *  (generator, effects, sends: 154 px) gives way first, from its foot — the sends, then the last effects, then the
         *  generator — so pan, fader, M / S and the output keep their places relative to the foot; below that the fader's
         *  zone shrinks to its least. `hit`: a part not wholly in what is left of the band is EMPTY (no click lands on it);
         *  painting asks with `hit` false and clips to the band instead. */
        constexpr double kRackBand = 154.0;          // by+38 … by+192: titles, generator, effects, sends
        constexpr double kFullBody = 214.0 + 78.0 + 40.0;
        Geo geoOf(double x, double w, double by, double bh, bool hit = true)
        {
            Geo g;
            const double rackH = std::clamp(bh - (kFullBody - kRackBand), 0.0, kRackBand), lift = kRackBand - rackH;
            g.rackTop = by + 38.0;
            g.rackH = rackH;
            g.rackA = std::clamp(rackH / 46.0, 0.0, 1.0); // the last of it fades as it goes
            for (int k = 0; k < kSlots; ++k) g.chips[k] = Rect{x + 6.5, by + 38.0 + k * kChipStep, w - 13.0, kChipH};
            // R-FX-5b: a title, the generator; a title, the effects — the rest of the card 22 px lower than before, the
            // fader's zone (the flexible part) giving the room
            g.titles[0] = Rect{x + 6.5, by + 38.0, w - 13.0, kTitleH};
            g.gen = Rect{x + 6.5, by + 49.5, w - 13.0, kChipH};
            g.titles[1] = Rect{x + 6.5, by + 73.0, w - 13.0, kTitleH};
            for (int k = 0; k < kFxSlots; ++k) g.fx[k] = Rect{x + 6.5, by + 84.5 + k * kChipStep, w - 13.0, kChipH};
            for (int k = 0; k < 2; ++k) g.sends[k] = Rect{x + 6.5, by + 154.0 + k * kSendH, w - 13.0, kSendH};
            g.pan = Rect{x + 9.75, by + 192.0 - lift, w - 19.5, 13.0};
            g.zone = Rect{x + 6.5, by + 214.0 - lift, w - 13.0, std::max(24.0, bh - (214.0 - lift) - 78.0)};
            g.readoutY = g.zone.bottom() + 14.0;
            const double bw = (w - 13.0 - 3.25) * 0.5;
            g.mute = Rect{x + 6.5, g.zone.bottom() + 22.0, bw, 19.5};
            g.solo = Rect{g.mute.right() + 3.25, g.mute.y, bw, 19.5};
            g.out = Rect{x + 6.5, g.zone.bottom() + 45.5, w - 13.0, 19.5};
            g.clip = Rect{g.zone.x + g.zone.w * 0.62, g.zone.y + 0.5, 8.0, 3.25}; // above the meters (paintFader's mx)
            if (hit)
            {
                const double foot = g.rackTop + rackH + 0.5;
                auto cut = [&](Rect &r) { if (r.bottom() > foot) r.w = 0.0; };
                for (auto &r : g.chips) cut(r);
                for (auto &r : g.fx) cut(r);
                for (auto &r : g.sends) cut(r);
                for (auto &r : g.titles) cut(r);
                cut(g.gen);
            }
            return g;
        }
        /** R-FX-5b: a rack as a card shows it — its generator (an instrument, first) apart, then the effects' slots: every
         *  effect and "+ Effect", or the first, "+N more" and "+ Effect". A card's chip slots count the generator first. */
        struct RackView
        {
            bool gen = false;
            int effects = 0, shown = 0;
            bool more = false;
            int slots() const { return (gen ? 1 : 0) + shown; }
            int device(int slot) const // the device a slot shows; −1 for "+N more" and "+ Effect"
            {
                if (gen && slot == 0) return 0;
                const int j = slot - (gen ? 1 : 0);
                if (j < 0 || j >= shown - 1 || (more && j == 1)) return -1;
                return (gen ? 1 : 0) + j;
            }
            bool isMore(int slot) const { return more && slot - (gen ? 1 : 0) == 1; }
            bool isAdd(int slot) const { return slot == slots() - 1; }
        };
        RackView rackOf(const std::vector<solaris::DeviceModel> &d)
        {
            RackView r;
            r.gen = !d.empty() && d[0].instrument;
            r.effects = (int)d.size() - (r.gen ? 1 : 0);
            r.more = r.effects + 1 > kFxSlots;
            r.shown = r.more ? kFxSlots : r.effects + 1;
            return r;
        }
        Rect slotRect(const Geo &g, const RackView &r, int slot)
        {
            if (r.gen && slot == 0) return g.gen;
            const int j = slot - (r.gen ? 1 : 0);
            return j >= 0 && j < r.shown ? g.fx[j] : Rect{};
        }
        /** R-REC-1: an armable strip's M | S | R — the M/S row in three. */
        void armRow(Geo &g)
        {
            const double x = g.mute.x, all = g.solo.right() - x, bw = (all - 6.5) / 3.0;
            g.mute.w = bw;
            g.solo = Rect{x + bw + 3.25, g.mute.y, bw, g.mute.h};
            g.arm = Rect{x + 2.0 * (bw + 3.25), g.mute.y, bw, g.mute.h};
        }
        bool armable(const solaris::StripModel *s) { return s && (s->kind == "audio" || s->kind == "instrument"); }
        /** The clip light is small; the click it takes is not (a finger-friendly 16 × 9.75 around it). */
        Rect clipHit(const Rect &c) { return Rect{c.x - 4.0, c.y - 3.25, c.w + 8.0, 9.75}; }
        /** LUFS as the master's chip says it ("−14.2 LUFS"). */
        std::string lufsText(double v)
        {
            char b[32];
            std::snprintf(b, sizeof b, "%.1f LUFS", v);
            return b;
        }
        /** A strip's kind as words (the model's word is the grammar's): "instrument", "audio", "bus" — R-ACCESS-2. */
        std::string kindWord(const std::string &k)
        {
            if (k == "instrument") return tr("instrument");
            if (k == "audio") return tr("audio");
            if (k == "bus") return tr("bus");
            return k;
        }
        /** "→ text": the arrow DRAWN — the embedded Roboto has no U+2192 (app/NOTES.md); `text` words or data (shown). */
        void arrowText(IRenderTarget &t, const std::string &words, double x, double cy, double maxW, double px, const char *fam, const Color &c)
        {
            const std::string text = ::arstro::solaris_ui::shown(words);
            const double ay = std::round(cy) + 0.5;
            glyph::line(t, x, ay, x + 7.0, ay, c, 1.1);
            glyph::line(t, x + 4.5, ay - 2.5, x + 7.0, ay, c, 1.1);
            glyph::line(t, x + 4.5, ay + 2.5, x + 7.0, ay, c, 1.1);
            t.setFill(c);
            t.drawText(textfit::ellipsize(t, text, std::max(0.0, maxW - 11.0), px, fam), x + 11.0, textfit::baseline(cy, px), px, fam);
        }
        int hoverId(int part, const std::string &id, int index)
        {
            return (int)((std::hash<std::string>{}(id) * 31u + (size_t)part * 1009u + (size_t)(index + 7)) % 1000003u);
        }
        void chevron(IRenderTarget &t, double cx, double cy, double turn, const Color &c)
        {
            // a ">" turned by `turn` (0 = pointing right, 1 = pointing down): eased with the fold
            const double a = turn * M_PI * 0.5, ca = std::cos(a), sa = std::sin(a);
            auto P = [&](double x, double y) { return Point{cx + x * ca - y * sa, cy + x * sa + y * ca}; };
            const Point p0 = P(-2.0, -4.0), p1 = P(2.5, 0.0), p2 = P(-2.0, 4.0);
            glyph::line(t, p0.x, p0.y, p1.x, p1.y, c, 1.3);
            glyph::line(t, p1.x, p1.y, p2.x, p2.y, c, 1.3);
        }
    }

    double MixerDock::faderPos(double dB) { return solaris::faderPos(dB); } // the one law (FaderLaw.h): a MIDI control moves it too
    double MixerDock::faderDb(double pos) { return solaris::faderDb(pos); }

    MixerDock::MixerDock()
    {
        clipToBounds = true;
    }

    // ── the model ────────────────────────────────────────────────────────────────────────────

    void MixerDock::accessibles(std::vector<A11yNode> &out)
    {
        for (int t = 0; t < tabCount(); ++t)
        {
            const bool mixer = t < (int)mMixers.size();
            A11yNode n = a11yNode("dock.tab." + (mixer ? mMixers[(size_t)t].id : std::string("matrix")), "tab", mixer ? mMixers[(size_t)t].name : tr("Matrix"),
                                  worldRect(*this, tabRect(t)));
            n.checked = t == mTab;
            out.push_back(n);
        }
        std::vector<std::string> ids;
        if (!onMatrix()) // the matrix's cells: Not yet
            if (const auto it = mPages.find(mMixers[(size_t)mTab].id); it != mPages.end())
                for (const auto &c : it->second.cards)
                    if (!c.header && !c.gone) ids.push_back(c.id);
        ids.push_back("master");
        for (const auto &id : ids)
        {
            const bool master = id == "master";
            const solaris::StripModel *s = master ? nullptr : strip(id);
            if (!master && !s) continue;
            const Rect fr = faderRect(id);
            if (fr.w <= 1.0 || fr.x + fr.w < 0.0 || fr.x > width.value()) continue; // scrolled out of the page
            const std::string name = master ? tr("Master") : s->name;
            const double gain = master ? mModel.masterGain : s->gain;
            A11yNode f = a11yNode("dock." + id + ".fader", "slider", fillIn(tr("{1} fader"), name), worldRect(*this, fr), dbText(gain) + " dB");
            f.step = [this, id, gain, master](int dir, bool fine) {
                const double v = std::clamp(rnd(gain + dir * (fine ? 0.1 : 0.5), 0.1), -120.0, 12.0);
                send(master ? "set project.masterGain=" + num(v, 1) : "set " + id + ".gain=" + num(v, 1));
            };
            out.push_back(f);
            if (master)
            {
                A11yNode mono = a11yNode("dock.master.mono", "toggle", tr("Mono"), worldRect(*this, monoRect()), mModel.transport.mono ? tr("on") : tr("off"));
                mono.checked = mModel.transport.mono;
                out.push_back(mono);
                continue;
            }
            const double pan = s->pan;
            A11yNode p = a11yNode("dock." + id + ".pan", "slider", fillIn(tr("{1} pan"), name), worldRect(*this, panRect(id)),
                                  pan == 0.0 ? tr("centre") : fillIn(pan < 0 ? tr("{1} % left") : tr("{1} % right"), num(std::fabs(pan) * 100.0, 0)));
            p.step = [this, id, pan](int dir, bool fine) { send("set " + id + ".pan=" + num(std::clamp(rnd(pan + dir * (fine ? 0.01 : 0.05), 0.01), -1.0, 1.0), 2)); };
            out.push_back(p);
            for (const auto &[part, label, on] : {std::make_tuple(std::string("mute"), tr("{1} mute"), s->mute), std::make_tuple(std::string("solo"), tr("{1} solo"), s->solo)})
            {
                A11yNode t = a11yNode("dock." + id + "." + part, "toggle", fillIn(label, name), worldRect(*this, part == "mute" ? muteRect(id) : soloRect(id)), on ? tr("on") : tr("off"));
                t.checked = on;
                out.push_back(t);
            }
            if (const Rect ar = armRect(id); ar.w > 0)
            {
                A11yNode a = a11yNode("dock." + id + ".arm", "toggle", fillIn(tr("{1} record arm"), name), worldRect(*this, ar), mModel.armed == id ? tr("on") : tr("off"));
                a.checked = mModel.armed == id;
                out.push_back(a);
            }
        }
    }

    const solaris::StripModel *MixerDock::strip(const std::string &id) const
    {
        for (const auto &s : mModel.strips)
            if (s.id == id) return &s;
        return nullptr;
    }

    const MixerDock::Live *MixerDock::liveOf(const std::string &id) const
    {
        const auto it = mLive.find(id);
        return it == mLive.end() ? nullptr : &it->second;
    }

    std::string MixerDock::formulaOf(const std::string &address) const
    {
        for (const auto &b : mModel.bindings)
            if (b.address == address) return b.formula;
        return std::string();
    }

    double MixerDock::shownValue(const std::string &address) const
    {
        const auto it = mLiveOf.find(address);
        if (it != mLiveOf.end()) return it->second;
        if (address == "project.masterGain") return mModel.masterGain;
        const auto dot = address.find('.');
        const std::string id = address.substr(0, dot), field = dot == std::string::npos ? std::string() : address.substr(dot + 1);
        for (const auto &s : mModel.strips)
        {
            if (s.id == id) return field == "pan" ? s.pan : s.gain;
            for (const auto &sd : s.sends)
                if (sd.id == id) return sd.gain;
        }
        return 0.0;
    }

    std::string MixerDock::tagText(const std::string &address) const
    {
        const auto it = mTags.find(address);
        return it != mTags.end() && it->second.on ? it->second.to : std::string();
    }

    double MixerDock::tagAmount(const std::string &address) const
    {
        const auto it = mTags.find(address);
        return it == mTags.end() ? 0.0 : it->second.a.value();
    }

    std::string MixerDock::labelOf(const std::string &target) const
    {
        // words (Words.h): a menu keeps them, a drawn arrow shows them
        if (target == "master" || target.empty()) return say("Master");
        if (const auto *s = strip(target)) return s->name;
        for (const auto &p : mModel.ports)
            if (p.id == target) return say("{1} port", p.name);
        return target;
    }

    std::string MixerDock::pageKey(int t) const { return t >= 0 && t < (int)mMixers.size() ? mMixers[(size_t)t].id : std::string(); }

    void MixerDock::bind(const solaris::AppModel &m, bool interacting)
    {
        if (m.projectPath != mModel.projectPath)
        {
            // another song: nothing of the last one travels into it
            mLive.clear();
            mPages.clear();
            mTabs.clear();
            mFold.clear();
            mCells.clear();
            mTags.clear();
            mTab = 0;
            mHiInit = false;
            mEver = mBound = false;
            mScrollX.reset();
            mMxX.reset();
            mMxY.reset();
        }
        mModel = m;
        mMixers = m.mixers;
        mInteracting = interacting;
        mLiveOf.clear();
        for (const auto &b : m.bindings) mLiveOf[b.address] = b.live; // R-MIX-16: the value a bound control is drawn at
        mTab = std::clamp(mTab, 0, (int)mMixers.size());
        syncCards();
        syncTabs();
        mBound = true;
    }

    void MixerDock::syncCards()
    {
        static int ghostSerial = 0;
        std::set<std::string> live;
        for (const auto &mx : mMixers)
        {
            live.insert(mx.id);
            // wanted: processing order, strips feeding the same bus (two or more) gathered under its header
            std::map<std::string, std::vector<std::string>> byBus;
            for (const auto &id : mx.strips)
                if (const auto *s = strip(id))
                    if (strip(s->out)) byBus[s->out].push_back(id);
            struct Want { std::string key, id; bool header; };
            std::vector<Want> want;
            std::set<std::string> emitted;
            for (const auto &id : mx.strips)
            {
                const auto *s = strip(id);
                if (!s) continue;
                const auto g = byBus.find(s->out);
                if (g != byBus.end() && g->second.size() >= 2)
                {
                    if (emitted.insert(s->out).second)
                    {
                        want.push_back(Want{"fold:" + s->out, s->out, true});
                        for (const auto &mid : g->second) want.push_back(Want{"strip:" + mid, mid, false});
                    }
                    continue;
                }
                want.push_back(Want{"strip:" + id, id, false});
            }
            Page &pg = mPages[mx.id];
            // a card whose place among the others changed shrinks where it was and grows where it is
            std::vector<std::string> oldOrder, newOrder;
            std::set<std::string> wantKeys, oldKeys;
            for (const auto &w : want) wantKeys.insert(w.key);
            for (const auto &c : pg.cards)
                if (!c.gone) oldKeys.insert(c.key);
            for (const auto &c : pg.cards)
                if (!c.gone && wantKeys.count(c.key)) oldOrder.push_back(c.key);
            for (const auto &w : want)
                if (oldKeys.count(w.key)) newOrder.push_back(w.key);
            std::set<std::string> moved;
            for (size_t i = 0; i < oldOrder.size(); ++i)
                if (oldOrder[i] != newOrder[i]) moved.insert(oldOrder[i]);
            std::vector<Card> next;
            std::vector<bool> reused(pg.cards.size(), false);
            for (const auto &w : want)
            {
                bool found = false;
                for (size_t i = 0; i < pg.cards.size() && !found; ++i)
                    if (!reused[i] && !pg.cards[i].gone && pg.cards[i].key == w.key && !moved.count(w.key))
                    {
                        reused[i] = true;
                        next.push_back(pg.cards[i]);
                        found = true;
                    }
                if (!found)
                {
                    Card c;
                    c.key = w.key;
                    c.id = w.id;
                    c.header = w.header;
                    next.push_back(c);
                }
            }
            for (size_t i = 0; i < pg.cards.size(); ++i)
            {
                if (reused[i]) continue;
                Card c = pg.cards[i];
                if (!c.gone) { c.gone = true; c.key += "#" + std::to_string(++ghostSerial); }
                next.insert(next.begin() + (long)std::min(i, next.size()), c);
            }
            for (auto &c : next)
                if (!c.gone && !c.header)
                    if (const auto *s = strip(c.id)) c.snap = *s;
            pg.cards = std::move(next);
        }
        for (auto &kv : mPages)
            if (!kv.first.empty() && !live.count(kv.first))
                for (auto &c : kv.second.cards) c.gone = true; // a mixer deleted: its page empties as it fades
        mPages[""]; // the matrix
    }

    void MixerDock::syncTabs()
    {
        std::vector<std::pair<std::string, std::string>> want;
        for (const auto &mx : mMixers) want.emplace_back(mx.id, mx.name);
        want.emplace_back("+", "+");
        want.emplace_back("", say("Matrix")); // words: shown where drawn
        for (auto &t : mTabs) t.gone = true;
        for (const auto &w : want)
        {
            Tab *found = nullptr;
            for (auto &t : mTabs)
                if (t.key == w.first) found = &t;
            if (!found) { mTabs.emplace_back(); found = &mTabs.back(); found->key = w.first; }
            found->label = w.second;
            found->gone = false;
        }
        // keep them in the wanted order (a ghost stays where it was)
        std::vector<Tab> ordered;
        for (const auto &w : want)
            for (auto &t : mTabs)
                if (t.key == w.first && !t.gone) ordered.push_back(t);
        for (size_t i = 0; i < mTabs.size(); ++i)
            if (mTabs[i].gone) ordered.insert(ordered.begin() + (long)std::min(i, ordered.size()), mTabs[i]);
        mTabs = std::move(ordered);
    }

    // ── geometry ─────────────────────────────────────────────────────────────────────────────

    double MixerDock::stripsRight() const { return std::max(0.0, width.value() - kMasterW); }
    double MixerDock::bodyH() const { return std::max(height.value() - kTabsH, kMinBodyH); } // R-MIX-21: the dock's own
    double MixerDock::bodyTop() const { return kTabsH - mScrollY.value(); }

    const MixerDock::Page *MixerDock::shownPage() const
    {
        const auto it = mPages.find(pageKey(mTab));
        return it == mPages.end() ? nullptr : &it->second;
    }

    double MixerDock::cardWidth(const Card &c) const
    {
        const double in = c.placed ? c.in.value() : 0.0;
        if (c.header)
        {
            const auto f = mFold.find(c.id);
            const double fold = f == mFold.end() ? 0.0 : f->second.a.value();
            return in * (kFoldW + (kStripW - kFoldW) * fold);
        }
        const auto *s = strip(c.id);
        double fold = 0.0;
        if (s)
        {
            const auto f = mFold.find(s->out);
            if (f != mFold.end())
            {
                // folded only if it is in that bus's group on this page (two or more feeding it)
                int n = 0;
                for (const auto &o : mModel.strips) n += o.out == s->out && o.mixer == s->mixer ? 1 : 0;
                if (n >= 2) fold = f->second.a.value();
            }
        }
        return in * kStripW * (1.0 - fold);
    }

    bool MixerDock::cardX(const std::string &key, double &x, double &w) const
    {
        const Page *pg = shownPage();
        if (!pg || onMatrix()) return false;
        double cx = -mScrollX.value();
        for (const auto &c : pg->cards)
        {
            const double cw = cardWidth(c);
            if (c.key == key && !c.gone) { x = cx; w = cw; return cw > 0.5; }
            cx += cw;
        }
        return false;
    }

    Rect MixerDock::cardRect(const std::string &id) const
    {
        if (id == "master") return Rect{stripsRight(), bodyTop(), kMasterW, bodyH()};
        double x, w;
        return cardX("strip:" + id, x, w) ? Rect{x, bodyTop(), w, bodyH()} : Rect{};
    }

    Rect MixerDock::addLineRect() const
    {
        const Page *pg = shownPage();
        if (!pg || onMatrix() || mTab >= (int)mMixers.size()) return Rect{};
        double x = -mScrollX.value();
        for (const auto &c : pg->cards) x += cardWidth(c); // after the LIVE cards: it slides as they grow and shrink
        return addLineAt(x, bodyTop());
    }

    Rect MixerDock::faderRect(const std::string &id) const
    {
        const Rect c = cardRect(id);
        return c.w > 0 ? geoOf(c.x, c.w, c.y, c.h).zone : Rect{};
    }
    Rect MixerDock::panRect(const std::string &id) const
    {
        const Rect c = cardRect(id);
        return c.w > 0 && id != "master" ? geoOf(c.x, c.w, c.y, c.h).pan : Rect{};
    }
    Rect MixerDock::muteRect(const std::string &id) const
    {
        const Rect c = cardRect(id);
        if (c.w <= 0 || id == "master") return Rect{};
        Geo g = geoOf(c.x, c.w, c.y, c.h);
        if (armable(strip(id))) armRow(g);
        return g.mute;
    }
    Rect MixerDock::armRect(const std::string &id) const
    {
        const Rect c = cardRect(id);
        if (c.w <= 0 || id == "master" || !armable(strip(id))) return Rect{};
        Geo g = geoOf(c.x, c.w, c.y, c.h);
        armRow(g);
        return g.arm;
    }
    double MixerDock::armAmount(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->arm.value() : 0.0;
    }
    double MixerDock::phaseAmount(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->phase.value() : 0.0;
    }
    double MixerDock::widthAmount(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->widthOn.value() : 0.0;
    }
    double MixerDock::safeAmount(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->safe.value() : 0.0;
    }
    Rect MixerDock::monoRect() const
    {
        const Rect c = cardRect("master");
        if (c.w <= 0) return Rect{};
        const Geo g = geoOf(c.x, c.w, c.y, c.h);
        return Rect{g.pan.x, g.pan.y - 3.0, g.pan.w, g.pan.h + 6.0}; // the pan row, a touch taller: a button
    }

    double MixerDock::vcaAmount(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->vca.value() : 0.0;
    }

    double MixerDock::vcaDbShown(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->vcaDb.value() : 0.0;
    }

    double MixerDock::frozenAmount(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->frozen.value() : 0.0;
    }
    Rect MixerDock::soloRect(const std::string &id) const
    {
        const Rect c = cardRect(id);
        if (c.w <= 0 || id == "master") return Rect{};
        Geo g = geoOf(c.x, c.w, c.y, c.h);
        if (armable(strip(id))) armRow(g);
        return g.solo;
    }
    Rect MixerDock::outRect(const std::string &id) const
    {
        const Rect c = cardRect(id);
        return c.w > 0 ? geoOf(c.x, c.w, c.y, c.h).out : Rect{}; // the master's too (R-DEV-10)
    }
    Rect MixerDock::sendRect(const std::string &id, int i) const
    {
        const Rect c = cardRect(id);
        return c.w > 0 && id != "master" && i >= 0 && i < 2 ? geoOf(c.x, c.w, c.y, c.h).sends[i] : Rect{};
    }
    int MixerDock::chipSlots(const std::string &id) const
    {
        const auto *devs = id == "master" ? &mModel.masterDevices : (strip(id) ? &strip(id)->devices : nullptr);
        if (!devs || (id != "master" && strip(id)->kind == "vca")) return 0;
        return rackOf(*devs).slots(); // R-FX-5b: the generator, then the effects, "+N more", "+ Effect"
    }
    Rect MixerDock::chipRect(const std::string &id, int slot) const
    {
        const Rect c = cardRect(id);
        const auto *devs = id == "master" ? &mModel.masterDevices : (strip(id) ? &strip(id)->devices : nullptr);
        if (c.w <= 0 || !devs || slot < 0 || slot >= chipSlots(id)) return Rect{};
        return slotRect(geoOf(c.x, c.w, c.y, c.h), rackOf(*devs), slot);
    }
    Rect MixerDock::sectionRect(const std::string &id, int section) const
    {
        const Rect c = cardRect(id);
        const solaris::StripModel *s = id == "master" ? nullptr : strip(id);
        if (c.w <= 0 || section < 0 || section > 1 || (s && s->kind == "vca")) return Rect{};
        return geoOf(c.x, c.w, c.y, c.h).titles[section];
    }
    Rect MixerDock::generatorRect(const std::string &id) const
    {
        const Rect c = cardRect(id);
        const solaris::StripModel *s = id == "master" ? nullptr : strip(id);
        if (c.w <= 0 || (s && s->kind == "vca")) return Rect{};
        return geoOf(c.x, c.w, c.y, c.h).gen;
    }
    std::string MixerDock::sectionTitle(const std::string &id, int section) const
    {
        // R-FX-5b: where the sound is made — or, on a bus and the master, what comes in — and what shapes it
        if (section == 1) return tr("Effects");
        const solaris::StripModel *s = id == "master" ? nullptr : strip(id);
        return !s || s->kind == "bus" ? tr("Input") : tr("Generator");
    }
    std::vector<std::string> MixerDock::inputNames(const std::string &id) const
    {
        std::vector<std::string> v;
        if (id == "master")
        {
            for (const auto &s : mModel.strips)
                if (s.out == "master") v.push_back(s.name); // what is routed to it
            return v;
        }
        if (const solaris::StripModel *s = strip(id))
            for (const auto &f : s->fromStrips)
                if (const solaris::StripModel *o = strip(f)) v.push_back(o->name);
        return v;
    }
    std::string MixerDock::generatorText(const std::string &id) const
    {
        const solaris::StripModel *s = id == "master" ? nullptr : strip(id);
        if (id != "master" && !s) return std::string();
        if (s && !s->devices.empty() && s->devices[0].instrument) return s->devices[0].label; // the instrument: data
        if (!s || s->kind == "bus")
        {
            const auto names = inputNames(id);
            std::string joined;
            for (const auto &n : names) joined += (joined.empty() ? "" : ", ") + n;
            return !names.empty() ? joined : id == "master" ? tr("the mix") : tr("nothing yet");
        }
        return tr("Audio clips");
    }
    double MixerDock::fxSlotLive(const std::string &id, const std::string &dv) const
    {
        const auto it = mFx.find(id + ">" + dv);
        return it == mFx.end() || it->second.gone ? -1.0 : it->second.slot.value();
    }
    const std::vector<solaris::DeviceModel> *MixerDock::devicesOf(const std::string &id) const
    {
        return id == "master" ? &mModel.masterDevices : (strip(id) ? &strip(id)->devices : nullptr);
    }
    Rect MixerDock::fxDragRect() const
    {
        if (!fxDragging()) return Rect{};
        const Rect c = cardRect(mFxCard);
        if (c.w <= 0) return Rect{};
        const Geo g = geoOf(c.x, c.w, c.y, c.h);
        return Rect{g.fx[0].x, mFxY, g.fx[0].w, kChipH};
    }
    double MixerDock::fxAlphaLive(const std::string &id, const std::string &dv) const
    {
        const auto it = mFx.find(id + ">" + dv);
        return it == mFx.end() ? -1.0 : it->second.alpha.value();
    }
    Rect MixerDock::foldRect(const std::string &bus) const
    {
        double x, w;
        return cardX("fold:" + bus, x, w) ? Rect{x, bodyTop(), w, bodyH()} : Rect{};
    }
    double MixerDock::foldAmount(const std::string &bus) const
    {
        const auto it = mFold.find(bus);
        return it == mFold.end() ? 0.0 : it->second.a.value();
    }
    double MixerDock::faderLive(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->fader.value() : 0.0;
    }
    double MixerDock::panLive(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->pan.value() : 0.0;
    }
    double MixerDock::muteAmount(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->mute.value() : 0.0;
    }
    double MixerDock::meterLive(const std::string &id, int ch) const
    {
        const Live *l = liveOf(id);
        return l && ch >= 0 && ch < 2 ? l->meter[ch].value() : 0.0;
    }
    double MixerDock::rmsLive(const std::string &id, int ch) const
    {
        const Live *l = liveOf(id);
        return l && ch >= 0 && ch < 2 ? l->rms[ch].value() : 0.0;
    }
    double MixerDock::holdLive(const std::string &id, int ch) const
    {
        const Live *l = liveOf(id);
        return l && ch >= 0 && ch < 2 ? l->hold[ch].value() : 0.0;
    }
    double MixerDock::clipAmount(const std::string &id) const
    {
        const Live *l = liveOf(id);
        return l ? l->clip.value() : 0.0;
    }
    Rect MixerDock::clipRect(const std::string &id) const
    {
        const Rect c = cardRect(id);
        return c.w > 0 ? geoOf(c.x, c.w, c.y, c.h).clip : Rect{};
    }
    Rect MixerDock::loudnessRect() const
    {
        const Rect c = cardRect("master");
        if (c.w <= 0) return Rect{};
        const Geo g = geoOf(c.x, c.w, c.y, c.h);
        return Rect{g.mute.x, g.mute.y, g.solo.right() - g.mute.x, g.mute.h}; // the row a strip's mute and solo are on
    }

    Rect MixerDock::tabRect(int t) const
    {
        const std::string key = t == (int)mMixers.size() ? std::string() : pageKey(t);
        if (t < 0 || t > (int)mMixers.size()) return Rect{};
        for (const auto &tb : mTabs)
            if (tb.key == key && !tb.gone)
            {
                const auto w = mTabTextW.find(tb.label);
                const double tw = (w == mTabTextW.end() ? tb.label.size() * 6.0 : w->second) + 2.0 * space::padX();
                return Rect{tb.placed ? tb.x.value() : tb.xWant, 4.0, tw, kTabsH - 8.0};
            }
        return Rect{};
    }
    Rect MixerDock::addMixerRect() const
    {
        for (const auto &tb : mTabs)
            if (tb.key == "+" && !tb.gone) return Rect{tb.placed ? tb.x.value() : tb.xWant, 4.0, kTabsH - 8.0, kTabsH - 8.0};
        return Rect{};
    }
    Rect MixerDock::toggleRect() const { return Rect{width.value() - 6.5 - 21.125, 4.0, 21.125, kTabsH - 8.0}; }

    double MixerDock::pageAmount(int t) const
    {
        const auto it = mPages.find(t == (int)mMixers.size() ? std::string() : pageKey(t));
        return it == mPages.end() ? 0.0 : it->second.alpha.value();
    }

    Rect MixerDock::cellRect(const std::string &from, const std::string &to) const
    {
        if (!onMatrix()) return Rect{};
        int row = 0, rowOf = -1;
        for (const auto &mx : mMixers)
        {
            ++row; // its section row
            for (const auto &id : mx.strips)
            {
                if (id == from) rowOf = row;
                ++row;
            }
        }
        // the columns are the service's (R-MIX-9): the same `matrix print` prints
        const auto &cols = mModel.matrix.columns;
        const int colOf = (int)(std::find(cols.begin(), cols.end(), to) - cols.begin());
        if (rowOf < 0 || colOf >= (int)cols.size()) return Rect{};
        return Rect{kRowHeadW + colOf * kCellW - mMxX.value(), kTabsH + kColHeadH + rowOf * kCellH - mMxY.value(), kCellW, kCellH};
    }

    void MixerDock::layout()
    {
        const double W = width.value(), H = height.value();
        // tabs: measured widths (from the last paint), laid out left to right
        double x = space::padX();
        for (auto &tb : mTabs)
        {
            if (tb.gone) continue;
            const auto w = mTabTextW.find(tb.label);
            const double tw = tb.key == "+" ? kTabsH - 8.0 : (w == mTabTextW.end() ? tb.label.size() * 6.0 : w->second) + 2.0 * space::padX();
            tb.xWant = x;
            x += tw + (tb.key == "+" ? 13.0 : 3.25); // the matrix stands a little apart
        }
        // the shown page's horizontal extent
        double content = 0.0;
        if (const Page *pg = shownPage())
            for (const auto &c : pg->cards) content += cardWidth(c);
        if (!onMatrix()) content += kAddLineW;
        mScrollX.setExtent(0.0, stripsRight(), content);
        mScrollY.setExtent(kTabsH, std::max(0.0, H - kTabsH), bodyH());
        // the matrix's extents
        int rows = 0;
        const int cols = (int)mModel.matrix.columns.size();
        for (const auto &mx : mMixers) rows += 1 + (int)mx.strips.size();
        mMxX.setExtent(kRowHeadW, std::max(0.0, W - kRowHeadW), cols * kCellW);
        mMxY.setExtent(kTabsH + kColHeadH, std::max(0.0, H - kTabsH - kColHeadH), rows * kCellH);
    }

    // ── time ─────────────────────────────────────────────────────────────────────────────────

    void MixerDock::syncFx(double nowMs, bool fadeIn)
    {
        // R-FX-5a/5b: each card's effect chips, keyed — a rack changed anywhere slides them to their slots, eased; a chip
        // that comes fades in, one that goes fades out where it was
        for (auto &kv : mFx) kv.second.gone = true;
        auto want = [&](const std::string &card, const std::vector<solaris::DeviceModel> &d) {
            const RackView r = rackOf(d);
            for (int j = 0; j < r.shown; ++j)
            {
                const int slot = (r.gen ? 1 : 0) + j;
                std::string key;
                int kind = 0, more = 0;
                const solaris::DeviceModel *dev = nullptr;
                if (r.isAdd(slot)) { key = card + ">+add"; kind = 2; }
                else if (r.isMore(slot)) { key = card + ">+more"; kind = 1; more = r.effects - 1; }
                else { dev = &d[(size_t)r.device(slot)]; key = card + ">" + dev->id; }
                FxChip &c = mFx[key];
                c.card = card;
                c.kind = kind;
                c.more = more;
                c.dv = dev ? dev->id : std::string();
                c.label = dev ? dev->label : std::string();
                c.bypass = dev && dev->bypass;
                c.slotWant = j;
                c.gone = false;
            }
        };
        auto shown = [&](const std::string &card, std::vector<solaris::DeviceModel> d) {
            // R-FX-5a: a chip in hand — the others shown as if it were where it would land, so they make room
            if (fxDragging() && card == mFxCard)
                for (size_t i = 0; i < d.size(); ++i)
                    if (d[i].id == mFxDv)
                    {
                        const solaris::DeviceModel m = d[i];
                        d.erase(d.begin() + (long)i);
                        const size_t gen = !d.empty() && d[0].instrument ? 1 : 0;
                        d.insert(d.begin() + (long)std::min(d.size(), mFxEnd ? d.size() : gen + (size_t)mFxTo), m);
                        break;
                    }
            want(card, d);
        };
        for (const auto &s : mModel.strips)
            if (s.kind != "vca") shown(s.id, s.devices);
        shown("master", mModel.masterDevices);
        if (fxDragging())
            if (auto it = mFx.find(mFxCard + ">" + mFxDv); it != mFx.end()) it->second.gone = false; // in hand: never fading
        for (auto it = mFx.begin(); it != mFx.end();)
        {
            FxChip &c = it->second;
            if (!c.placed)
            {
                c.slot.set(c.slotWant);
                c.slotLast = c.slotWant;
                c.alpha.set(fadeIn ? 0.0 : 1.0);
                c.aLast = c.alpha.value();
                c.placed = true;
            }
            if (c.slotWant != c.slotLast) { c.slot.animateTo(c.slotWant, motion::kSelectMs, Easing::EaseOutCubic, nowMs); c.slotLast = c.slotWant; }
            const double aw = c.gone ? 0.0 : 1.0;
            if (aw != c.aLast) { c.alpha.animateTo(aw, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs); c.aLast = aw; }
            c.slot.update(nowMs);
            c.alpha.update(nowMs);
            if (c.gone && !c.alpha.isAnimating() && c.alpha.value() <= 0.001) it = mFx.erase(it);
            else ++it;
        }
    }

    void MixerDock::paintRack(IRenderTarget &t, const std::string &id, const std::vector<solaris::DeviceModel> &devs, double x, double w, double a, double ra,
                              const Color &col) const
    {
        // R-FX-5b: two labelled sections — where the sound comes from, then what shapes it
        const Geo g = geoOf(x, w, bodyTop(), bodyH(), false);
        if (g.rackH <= 0.5) return;
        a *= g.rackA;
        ra *= g.rackA;
        t.save();
        t.clipRect(x, g.rackTop, w, g.rackH); // R-MIX-21: what the dock's height leaves of the band
        struct Restore { IRenderTarget &t; ~Restore() { t.restore(); } } restoreAtEnd{t};
        const RackView rv = rackOf(devs);
        const double ids = idsShown(), px = 9.0, tracking = 0.13 * px;
        for (int sct = 0; sct < 2; ++sct)
        {
            const Rect tr = g.titles[sct];
            const std::string word = textfit::ellipsize(t, solaris_strings::upper(sectionTitle(id, sct)), tr.w, px, font::sansSemiBold(), tracking);
            t.setFill(fade(palette::mutedForeground(), ra)); // frozen, the titles recede with the rack
            t.drawText(word, tr.x, textfit::baseline(tr.y + tr.h * 0.5, px), px, font::sansSemiBold(), tracking);
        }
        {
            // the generator: an instrument is a chip that opens its window, in the strip's colour at its edge; anything
            // else (an audio strip's clips, a bus's or the master's input) is said, not pressed
            const Rect r = g.gen;
            if (rv.gen)
            {
                const auto &d = devs[0];
                const double hv = mHover.amount(hoverId((int)Part::Chip, id + ">", 0));
                const bool open = isDeviceOpen && isDeviceOpen(d.id);
                drawRoundedRect(t, r, radius::control(), Paint::filledStroked(fade(lerpColor(palette::secondary(), palette::popover(), hv), ra),
                                                                               fade(open ? palette::primary() : palette::whiteAlpha(0.0), ra), 1.0));
                drawRoundedRect(t, Rect{r.x, r.y + 3.0, 2.0, r.h - 6.0}, radius::pill(), Paint::filled(fade(col, ra)));
                drawNameWithId(t, d.label, d.id, r.x + 6.5, textfit::baseline(r.y + r.h * 0.5, 10.0), r.w - 11.5, 10.0, font::sansMedium(),
                               d.bypass ? palette::mutedForeground() : palette::foreground(), ids, ra);
            }
            else
            {
                drawRoundedRect(t, r, radius::control(), Paint::stroked(fade(palette::whiteAlpha(0.08), a), 1.0));
                t.setFill(fade(palette::mutedForeground(), a));
                const bool input = id == "master" || (strip(id) && strip(id)->kind == "bus");
                const auto names = input ? inputNames(id) : std::vector<std::string>{};
                if (names.empty())
                    t.drawText(textfit::ellipsize(t, generatorText(id), r.w - 10.0, 10.0, font::sans()), r.x + 5.0, textfit::baseline(r.y + r.h * 0.5, 10.0), 10.0, font::sans());
                else
                {
                    // the first that feeds it, by name (data), and how many more — a list would be words of its own
                    const std::string more = names.size() > 1 ? "+" + std::to_string(names.size() - 1) : std::string();
                    const double mw = more.empty() ? 0.0 : t.measureText(more, 10.0, font::mono()) + 4.0;
                    t.drawText(textfit::ellipsize(t, names[0], r.w - 10.0 - mw, 10.0, font::sans()), r.x + 5.0, textfit::baseline(r.y + r.h * 0.5, 10.0), 10.0, font::sans());
                    if (!more.empty()) t.drawText(more, r.right() - 5.0 - (mw - 4.0), textfit::baseline(r.y + r.h * 0.5, 10.0), 10.0, font::mono());
                }
            }
        }
        // the effects, each in its slot — eased, so a rack changed anywhere slides (R-FX-5a); the one in hand last, at the
        // pointer, on top
        const FxChip *held = nullptr;
        for (const auto &kv : mFx)
        {
            const FxChip &c = kv.second;
            const double ca = c.alpha.value() * ra;
            if (c.card != id || ca <= 0.001) continue;
            if (fxDragging() && id == mFxCard && c.dv == mFxDv) { held = &c; continue; }
            const Rect r{g.fx[0].x, g.fx[0].y + c.slot.value() * kChipStep, g.fx[0].w, kChipH};
            const double hv = c.gone ? 0.0 : mHover.amount(hoverId((int)Part::Chip, id + ">", (rv.gen ? 1 : 0) + (int)c.slotWant));
            const bool add = c.kind == 2, open = !c.dv.empty() && isDeviceOpen && isDeviceOpen(c.dv);
            const std::string label = add ? tr("+ Effect") : c.kind == 1 ? fillIn(tr("+{1} more"), std::to_string(c.more)) : c.label;
            if (add)
                drawRoundedRect(t, r, radius::control(), Paint::stroked(fade(palette::whiteAlpha(0.14 + 0.2 * hv), ca), 1.0));
            else
                drawRoundedRect(t, r, radius::control(), Paint::filledStroked(fade(lerpColor(palette::secondary(), palette::popover(), hv), ca),
                                                                               fade(open ? palette::primary() : palette::whiteAlpha(0.0), ca), 1.0));
            drawNameWithId(t, label, c.dv, r.x + 5.0, textfit::baseline(r.y + r.h * 0.5, 10.0), r.w - 10.0, 10.0, font::sans(),
                           add || c.kind == 1 || c.bypass ? palette::mutedForeground() : palette::foreground(), ids, ca);
        }
        if (held)
        {
            const Rect r{g.fx[0].x, mFxY, g.fx[0].w, kChipH}; // the pointer's — direct manipulation
            drawRoundedRect(t, Rect{r.x, r.y + 2.0, r.w, r.h}, radius::control(), Paint::filled(fade(surface::scrim(1.0), 0.35 * ra))); // lifted
            drawRoundedRect(t, r, radius::control(), Paint::filledStroked(fade(palette::popover(), ra), fade(palette::primary(), ra), 1.0));
            drawNameWithId(t, held->label, held->dv, r.x + 5.0, textfit::baseline(r.y + r.h * 0.5, 10.0), r.w - 10.0, 10.0, font::sans(),
                           held->bypass ? palette::mutedForeground() : palette::foreground(), ids, ra);
        }
    }

    void MixerDock::advance(double nowMs)
    {
        mNowMs = nowMs;
        const bool fadeIn = mEver && !reducedMotion();
        syncFx(nowMs, fadeIn); // R-FX-5a/5b
        // every strip's eased picture, and the master's
        const bool playing = mModel.transport.playing, started = playing && !mWasPlaying;
        mWasPlaying = playing;
        auto drive = [&](const std::string &id, double gain, double pan, bool mute, bool solo, bool audible, const float *peak, int colour,
                         const float *rms, const float *hold, bool clip) {
            Live &l = live(id);
            const solaris::StripModel *sm = id == "master" ? nullptr : strip(id);
            const bool frozen = sm && !sm->frozen.empty(); // R-PERF-3
            const bool draggingFader = mDragging && mPress.part == Part::Fader && mPress.id == id;
            const bool draggingPan = mDragging && mPress.part == Part::Pan && mPress.id == id;
            // R-MIX-16: a bound control is drawn at the value the model publishes — the engine's, while playing
            const std::string ga = id == "master" ? std::string("project.masterGain") : id + ".gain", pa = id + ".pan";
            const auto gl = mLiveOf.find(ga), pl = mLiveOf.find(pa);
            const bool gBound = gl != mLiveOf.end(), pBound = id != "master" && pl != mLiveOf.end();
            if (gBound) gain = gl->second;
            if (pBound) pan = pl->second;
            const std::string gBy = gBound ? formulaOf(ga) : std::string(), pBy = pBound ? formulaOf(pa) : std::string();
            if (gBy != l.gainBy) { l.gainBy = gBy; l.gainCatchUntil = nowMs + motion::kCatchUpMs; } // a new driver: ease to it first
            if (pBy != l.panBy) { l.panBy = pBy; l.panCatchUntil = nowMs + motion::kCatchUpMs; }
            const double f = faderPos(gain);
            const Color col = colour >= 0 ? surface::track(colour) : palette::secondaryForeground();
            if (!l.placed)
            {
                l.fader.set(f); l.faderLast = f;
                l.pan.set(pan); l.panLast = pan;
                l.mute.set(mute ? 1.0 : 0.0); l.muteLast = mute;
                l.solo.set(solo ? 1.0 : 0.0); l.soloLast = solo;
                l.arm.set(mModel.armed == id ? 1.0 : 0.0); l.armLast = mModel.armed == id;
                l.frozen.set(frozen ? 1.0 : 0.0); l.frozenLast = frozen;
                l.dim.set(audible ? 0.0 : 1.0); l.dimLast = !audible;
                l.colFrom = l.colTo = col; l.colT.set(1.0); l.colLast = colour;
                l.placed = true;
            }
            if (started) l.gainCatchUntil = l.panCatchUntil = nowMs + motion::kCatchUpMs; // play pressed mid-ease: finish it first
            // playing and bound, it follows the audio continuously (the playhead's idiom) — after easing onto a new
            // driver, landing exactly when the catch-up ends; stopped, a change eases
            auto follow = [&](AnimatedProperty &p, double target, bool bound, double until) {
                if (bound && playing && nowMs >= until) p.set(target);
                else if (bound && playing) p.animateTo(target, std::max(kFrameMs, until - nowMs), Easing::EaseOutCubic, nowMs);
                else p.animateTo(target, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs);
            };
            if (!draggingFader && (f != l.faderLast || (gBound && playing && l.fader.isAnimating())))
            {
                follow(l.fader, f, gBound, l.gainCatchUntil);
                l.faderLast = f;
            }
            if (!draggingPan && (pan != l.panLast || (pBound && playing && l.pan.isAnimating())))
            {
                follow(l.pan, pan, pBound, l.panCatchUntil);
                l.panLast = pan;
            }
            if (mute != l.muteLast) { l.mute.animateTo(mute ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.muteLast = mute; }
            if (solo != l.soloLast) { l.solo.animateTo(solo ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.soloLast = solo; }
            if (const bool arm = mModel.armed == id; arm != l.armLast) // R-REC-1
            {
                l.arm.animateTo(arm ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs);
                l.armLast = arm;
            }
            // R-MIX-19: a member's VCA — its tag fades in and out, the dB it adds eases as the VCA moves
            {
                const solaris::StripModel *vs = sm && !sm->vca.empty() ? strip(sm->vca) : nullptr;
                const bool member = vs != nullptr;
                const double vdb = member ? sm->vcaGain : l.vcaDbLast;
                if (member) l.vcaName = vs->name;
                if (!l.vcaInit) { l.vca.set(member ? 1.0 : 0.0); l.vcaDb.set(vdb); l.vcaLast = member; l.vcaDbLast = vdb; l.vcaInit = true; }
                if (member != l.vcaLast) { l.vca.animateTo(member ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.vcaLast = member; }
                if (vdb != l.vcaDbLast) { l.vcaDb.animateTo(vdb, motion::kCatchUpMs, Easing::EaseOutCubic, nowMs); l.vcaDbLast = vdb; }
            }
            // R-MIX-20: its Ø, its width tag (the number it shows kept while it fades out), a solo-safe bus's ring
            {
                const bool ph = sm && sm->phase, wd = sm && sm->width != 100.0, sf = sm && sm->soloSafe;
                if (wd) l.widthShown = sm->width;
                if (!l.toolsInit) { l.phase.set(ph ? 1.0 : 0.0); l.widthOn.set(wd ? 1.0 : 0.0); l.safe.set(sf ? 1.0 : 0.0); l.phaseLast = ph; l.widthLast = wd; l.safeLast = sf; l.toolsInit = true; }
                if (ph != l.phaseLast) { l.phase.animateTo(ph ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.phaseLast = ph; }
                if (wd != l.widthLast) { l.widthOn.animateTo(wd ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.widthLast = wd; }
                if (sf != l.safeLast) { l.safe.animateTo(sf ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.safeLast = sf; }
            }
            if (frozen != l.frozenLast) // R-PERF-3
            {
                l.frozen.animateTo(frozen ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
                l.frozenLast = frozen;
            }
            if (audible == l.dimLast) { l.dim.animateTo(audible ? 0.0 : 1.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); l.dimLast = !audible; }
            if (colour != l.colLast)
            {
                l.colFrom = lerpColor(l.colFrom, l.colTo, l.colT.value()); // from what is SHOWN: a retarget never jumps
                l.colTo = col;
                l.colT.set(0.0);
                l.colT.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
                l.colLast = colour;
            }
            for (int c = 0; c < 2; ++c)
            {
                const double m = meterLevel(peak[c]);
                if (m != l.meterLast[c])
                {
                    l.meter[c].animateTo(m, m > l.meter[c].value() ? kMeterAttackMs : motion::kMeterFallMs, Easing::EaseOutCubic, nowMs);
                    l.meterLast[c] = m;
                }
                l.meter[c].update(nowMs);
                // R-METER-2: the RMS core as the peak bar; the held line rises at once-ish and falls as the model says
                const double r = meterLevel(rms[c]), hd = meterLevel(hold[c]);
                if (r != l.rmsLast[c])
                {
                    l.rms[c].animateTo(r, r > l.rms[c].value() ? kMeterAttackMs : motion::kMeterFallMs, Easing::EaseOutCubic, nowMs);
                    l.rmsLast[c] = r;
                }
                if (hd != l.holdLast[c])
                {
                    l.hold[c].animateTo(hd, hd > l.hold[c].value() ? kMeterAttackMs : motion::kMeterFallMs, Easing::EaseOutCubic, nowMs);
                    l.holdLast[c] = hd;
                }
                l.rms[c].update(nowMs);
                l.hold[c].update(nowMs);
            }
            if (clip != l.clipLast)
            {
                l.clip.animateTo(clip ? 1.0 : 0.0, clip ? kMeterAttackMs : motion::kSelectMs, Easing::EaseOutCubic, nowMs);
                l.clipLast = clip;
            }
            l.clip.update(nowMs);
            l.fader.update(nowMs);
            l.pan.update(nowMs);
            l.mute.update(nowMs);
            l.solo.update(nowMs);
            l.arm.update(nowMs);
            l.frozen.update(nowMs);
            l.vca.update(nowMs);
            l.vcaDb.update(nowMs);
            l.phase.update(nowMs);
            l.widthOn.update(nowMs);
            l.safe.update(nowMs);
            l.dim.update(nowMs);
            l.colT.update(nowMs);
        };
        for (const auto &s : mModel.strips) drive(s.id, s.gain, s.pan, s.mute, s.solo, s.audible, s.peak, s.colour, s.rms, s.hold, s.clip);
        const auto &tr = mModel.transport;
        drive("master", mModel.masterGain, 0.0, false, false, true, tr.masterPeak, -1, tr.masterRms, tr.masterHold, tr.masterClip);
        // R-METER-1: the master's integrated loudness, caught up to (it is the meter's, not the user's); "—" fades in for none
        const double lufs = mModel.loudness.integrated;
        if (lufs != mLufsLast)
        {
            const bool on = lufs > -143.0;
            if (on) mLufs.animateTo(std::max(-70.0, lufs), motion::kCatchUpMs, Easing::EaseOutCubic, nowMs);
            mLufsOn.animateTo(on ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
            mLufsLast = lufs;
        }
        mLufs.update(nowMs);
        mLufsOn.update(nowMs);
        // R-MIX-20: the mono check — the listener's; lit while on
        if (!mMonoInit) { mMono.set(tr.mono ? 1.0 : 0.0); mMonoLast = tr.mono; mMonoInit = true; }
        if (tr.mono != mMonoLast) { mMono.animateTo(tr.mono ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); mMonoLast = tr.mono; }
        mMono.update(nowMs);
        // what drives each bound control: a tag that fades in and out, its text cross-fading when it changes
        std::set<std::string> boundNow;
        for (const auto &s : mModel.strips)
        {
            if (!s.gainFormula.empty()) boundNow.insert(s.id + ".gain");
            if (!s.panFormula.empty()) boundNow.insert(s.id + ".pan");
            for (const auto &sd : s.sends)
                if (!sd.gainFormula.empty()) boundNow.insert(sd.id + ".gain");
        }
        if (!mModel.masterGainFormula.empty()) boundNow.insert("project.masterGain");
        for (const auto &a : boundNow) mTags[a];
        for (auto &kv : mTags)
        {
            Tag &tg = kv.second;
            const bool on = boundNow.count(kv.first) > 0;
            const std::string text = on ? bindingText(formulaOf(kv.first), 13) : tg.to;
            if (!tg.placed)
            {
                tg.from = tg.to = text;
                tg.a.set(on && !fadeIn ? 1.0 : 0.0);
                tg.on = on && !fadeIn;
                tg.placed = true;
            }
            if (on != tg.on) { tg.a.animateTo(on ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); tg.on = on; }
            if (on && text != tg.to)
            {
                tg.from = tg.to;
                tg.to = text;
                tg.t.set(0.0);
                tg.t.animateTo(1.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs);
            }
            tg.a.update(nowMs);
            tg.t.update(nowMs);
        }

        // cards: grow in, shrink out
        for (auto &kv : mPages)
        {
            Page &pg = kv.second;
            for (auto &c : pg.cards)
            {
                const double want = c.gone ? 0.0 : 1.0;
                if (!c.placed) { c.in.set(fadeIn ? 0.0 : 1.0); c.inLast = c.in.value(); c.placed = true; }
                if (want != c.inLast) { c.in.animateTo(want, motion::kReflowMs, Easing::EaseOutCubic, nowMs); c.inLast = want; }
                c.in.update(nowMs);
            }
            pg.cards.erase(std::remove_if(pg.cards.begin(), pg.cards.end(),
                                          [](const Card &c) { return c.gone && !c.in.isAnimating() && c.in.value() <= 0.001; }),
                           pg.cards.end());
            pg.want = kv.first == pageKey(mTab) || (kv.first.empty() && onMatrix());
            if (!kv.first.empty() && onMatrix()) pg.want = false;
            if (!pg.placed) { pg.alpha.set(pg.want ? 1.0 : 0.0); pg.last = pg.want; pg.placed = true; }
            if (pg.want != pg.last) { pg.alpha.animateTo(pg.want ? 1.0 : 0.0, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs); pg.last = pg.want; }
            pg.alpha.update(nowMs);
        }
        for (auto it = mPages.begin(); it != mPages.end();)
        {
            bool live = it->first.empty();
            for (const auto &mx : mMixers) live |= mx.id == it->first;
            if (!live && it->second.alpha.value() <= 0.001 && !it->second.alpha.isAnimating()) it = mPages.erase(it);
            else ++it;
        }
        // folds, and the matrix's dots
        for (auto *map : {&mFold, &mCells})
            for (auto &kv : *map)
            {
                Toggle &tg = kv.second;
                tg.a.update(nowMs);
            }
        std::set<std::string> cellsNow;
        for (const auto &s : mModel.strips)
        {
            cellsNow.insert("m:" + s.id + ">" + (s.out.empty() ? std::string("master") : s.out));
            for (const auto &sd : s.sends) cellsNow.insert("s:" + s.id + ">" + sd.to);
        }
        for (const auto &k : cellsNow) mCells[k];
        for (auto &kv : mCells)
        {
            Toggle &tg = kv.second;
            const bool on = cellsNow.count(kv.first) > 0;
            if (!tg.placed) { tg.a.set(on && !fadeIn ? 1.0 : 0.0); tg.last = !fadeIn && on; tg.placed = true; }
            if (on != tg.last) { tg.a.animateTo(on ? 1.0 : 0.0, motion::kSelectMs, Easing::EaseOutCubic, nowMs); tg.last = on; }
        }
        // tabs: slide to their places, fade in and out; the highlight follows the shown one
        for (auto &tb : mTabs)
        {
            if (!tb.placed) { tb.x.set(tb.xWant); tb.xLast = tb.xWant; tb.in.set(fadeIn ? 0.0 : 1.0); tb.inLast = tb.in.value(); tb.placed = true; }
            if (tb.xWant != tb.xLast && !tb.gone) { tb.x.animateTo(tb.xWant, motion::kSlideMs, Easing::EaseOutCubic, nowMs); tb.xLast = tb.xWant; }
            const double want = tb.gone ? 0.0 : 1.0;
            if (want != tb.inLast) { tb.in.animateTo(want, motion::kCrossFadeMs, Easing::EaseOutCubic, nowMs); tb.inLast = want; }
            tb.x.update(nowMs);
            tb.in.update(nowMs);
        }
        mTabs.erase(std::remove_if(mTabs.begin(), mTabs.end(), [](const Tab &t) { return t.gone && !t.in.isAnimating() && t.in.value() <= 0.001; }), mTabs.end());
        const Rect hr = tabRect(mTab);
        double hx = space::padX(), hw = 0.0;
        for (const auto &tb : mTabs)
            if (!tb.gone && tb.key == (onMatrix() ? std::string() : pageKey(mTab)))
            {
                hx = tb.xWant;
                hw = hr.w;
            }
        if (!mHiInit) { mHiX.set(hx); mHiW.set(hw); mHiXLast = hx; mHiWLast = hw; mHiInit = true; }
        if (hx != mHiXLast) { mHiX.animateTo(hx, motion::kSlideMs, Easing::EaseOutCubic, nowMs); mHiXLast = hx; }
        if (hw != mHiWLast) { mHiW.animateTo(hw, motion::kSlideMs, Easing::EaseOutCubic, nowMs); mHiWLast = hw; }
        mHiX.update(nowMs);
        mHiW.update(nowMs);

        // R-LANE-8: a strip asked into view — once its page is the one shown and its card is measured: revealed, then ringed
        if (!mFocusWant.empty())
        {
            if (mFocusAsked < 0.0) mFocusAsked = nowMs;
            const Rect r = cardRect(mFocusWant);
            if (r.w > 1.0)
            {
                mScrollX.reveal(r.x + mScrollX.value(), r.w); // the card's place in the page, at the least travel
                mFocusId = mFocusWant;
                mFocusWant.clear();
                mFocusAmt.animateTo(1.0, motion::kHoverMs, Easing::EaseOutCubic, nowMs);
                mFocusUntil = nowMs + 900.0;
            }
            else if (nowMs - mFocusAsked > 1000.0) mFocusWant.clear(); // never shown (folded away, gone): given up
        }
        if (mFocusUntil > 0.0 && nowMs >= mFocusUntil)
        {
            mFocusAmt.animateTo(0.0, 600.0, Easing::EaseOutCubic, nowMs);
            mFocusUntil = -1.0;
        }
        mFocusAmt.update(nowMs);
        mScrollX.advance(nowMs);
        mScrollY.advance(nowMs);
        mMxX.advance(nowMs);
        mMxY.advance(nowMs);
        if (!isHovered()) mHover.clear();
        mHover.advance(nowMs);
        if (mBound) mEver = true;
        Segment::advance(nowMs);
    }

    void MixerDock::focusStrip(const std::string &id)
    {
        const solaris::StripModel *s = strip(id);
        if (!s) return;
        for (int i = 0; i < (int)mMixers.size(); ++i)
            if (mMixers[(size_t)i].id == s->mixer) setTab(i);
        if (id != mFocusId && mFocusAmt.value() > 0.001) mFocusAmt.animateTo(0.0, motion::kHoverMs, Easing::EaseOutCubic, mNowMs);
        mFocusWant = id;
        mFocusAsked = -1.0;
    }

    void MixerDock::setTab(int t)
    {
        t = std::clamp(t, 0, (int)mMixers.size());
        if (t == mTab) return;
        if (Page *pg = mPages.count(pageKey(mTab)) ? &mPages[pageKey(mTab)] : nullptr) pg->sx = mScrollX.value();
        mTab = t;
        mScrollX.reset(); // a new page: nowhere to travel from (the old one fades where it was)
    }

    // ── input ────────────────────────────────────────────────────────────────────────────────

    Cursor MixerDock::dragCursor() const { return mDragging && mPress.part == Part::Resize ? Cursor::ResizeV : Cursor::Default; }

    Cursor MixerDock::cursorAt(const Point &local) const
    {
        if (mDragging) return dragCursor();
        return hitAt(local).part == Part::Resize ? Cursor::ResizeV : Cursor::Default;
    }

    MixerDock::Hit MixerDock::hitAt(const Point &p) const
    {
        Hit h;
        if (p.y < kResizeH) { h.part = Part::Resize; return h; }
        if (p.y < kTabsH)
        {
            if (toggleRect().contains(p)) { h.part = Part::ToggleDock; return h; }
            if (addMixerRect().contains(p)) { h.part = Part::AddMixer; return h; }
            for (int t = 0; t < tabCount(); ++t)
                if (tabRect(t).contains(p)) { h.part = Part::Tab; h.index = t; return h; }
            return h;
        }
        if (onMatrix())
        {
            if (p.x < kRowHeadW || p.y < kTabsH + kColHeadH) return h;
            for (const auto &s : mModel.strips)
                for (const auto &c : mModel.matrix.columns)
                    if (cellRect(s.id, c).contains(p)) { h.part = Part::Cell; h.id = s.id; h.to = c; return h; }
            return h;
        }
        // the master
        if (p.x >= stripsRight())
        {
            h.id = "master";
            const Rect c = cardRect("master");
            const Geo g = geoOf(c.x, c.w, c.y, c.h);
            if (g.zone.contains(p)) h.part = Part::Fader;
            if (clipHit(g.clip).contains(p)) h.part = Part::Clip;
            if (loudnessRect().contains(p)) h.part = Part::Loudness;
            if (monoRect().contains(p)) h.part = Part::Mono; // R-MIX-20
            if (g.out.contains(p)) h.part = Part::Out;       // R-DEV-10: where the master goes — its ports and their devices
            const RackView rv = rackOf(mModel.masterDevices);
            for (int k = 0; k < rv.slots(); ++k)
                if (slotRect(g, rv, k).contains(p)) { h.part = Part::Chip; h.index = k; }
            return h;
        }
        const Page *pg = shownPage();
        if (!pg) return h;
        double cx = -mScrollX.value();
        for (const auto &c : pg->cards)
        {
            const double cw = cardWidth(c);
            if (!c.gone && cw > 0.5 && p.x >= cx && p.x < cx + cw)
            {
                h.id = c.id;
                if (c.header) { h.part = Part::Fold; return h; }
                Geo g = geoOf(cx, cw, bodyTop(), bodyH());
                if (armable(strip(c.id))) armRow(g); // R-REC-1: M | S | R
                h.part = Part::Header;
                const solaris::StripModel *cs = strip(c.id);
                const bool vca = cs && cs->kind == "vca"; // R-MIX-19: no rack, sends, pan or route to press
                const RackView rv = cs ? rackOf(cs->devices) : RackView{};
                for (int k = 0; k < rv.slots() && !vca; ++k)
                    if (slotRect(g, rv, k).contains(p)) { h.part = Part::Chip; h.index = k; }
                for (int k = 0; k < 2 && !vca; ++k)
                    if (g.sends[k].contains(p)) { h.part = Part::Send; h.index = k; }
                if (g.pan.contains(p) && !vca) h.part = Part::Pan;
                if (g.zone.contains(p)) h.part = Part::Fader;
                if (clipHit(g.clip).contains(p)) h.part = Part::Clip;
                if (g.mute.contains(p)) h.part = Part::Mute;
                if (g.solo.contains(p)) h.part = Part::Solo;
                if (g.arm.contains(p)) h.part = Part::Arm;
                if (g.out.contains(p) && !vca) h.part = Part::Out;
                return h;
            }
            cx += cw;
        }
        if (addLineRect().contains(p)) h.part = Part::AddLine;
        return h;
    }

    void MixerDock::openOut(const std::string &id, Point world)
    {
        const auto *s = strip(id);
        const bool master = id == "master";
        if ((!s && !master) || !onMenu) return;
        std::vector<cosmo_v2::ContextMenu::Item> items;
        const std::string cur = master ? std::string() : s->out.empty() ? std::string("master") : s->out;
        if (s)
            for (const auto &t : s->targets) // exactly what the service says it may feed (R-MIX-4)
                items.push_back({labelOf(t) + (t == cur ? "  \xC2\xB7 " + say("now") : std::string()), [this, id, t] { send("route " + id + " --to " + t); }});
        // R-DEV-10: the device of each port it feeds — this machine's, ONE settings line
        for (const auto &po : mModel.ports)
        {
            const bool fed = master ? std::find(mModel.masterOut.begin(), mModel.masterOut.end(), po.id) != mModel.masterOut.end() : po.id == cur;
            if (po.dir != "out" || !fed) continue;
            items.push_back({say("Device of {1}\xE2\x80\xA6", po.name), [this, name = po.name, dev = po.device, world] { if (onMenu) onMenu(deviceItems("out", name, dev), world); }});
        }
        // … and a new output, made and fed in ONE line: on the default device, or on one of this machine's
        std::vector<cosmo_v2::ContextMenu::Item> made = {{say("On the Default Device"), [this, id] { send("output add --from " + id); }}};
        for (const auto &d : devicesNow())
            if (d.dir == "out") made.push_back({d.name.empty() ? d.id : d.name, [this, id, dev = d.id] { send("output add --from " + id + " --device " + q(dev)); }});
        items.push_back({say("New Output\xE2\x80\xA6"), [this, made, world] { if (onMenu) onMenu(made, world); }});
        onMenu(items, world);
    }

    std::vector<solaris::DeviceInfo> MixerDock::devicesNow() { return onDevices ? onDevices() : mModel.devices; }

    std::vector<cosmo_v2::ContextMenu::Item> MixerDock::deviceItems(const std::string &dir, const std::string &port, const std::string &now)
    {
        // R-DEV-10 / R-REC-3: which device a port is, on this machine — `settings set port.<name>=<device>:0`, or none
        // of its own (the default output / input)
        std::vector<cosmo_v2::ContextMenu::Item> out;
        const std::string own = [&] {
            for (const auto &e : mModel.settings.ports)
                if (e.rfind(port + "=", 0) == 0) return e.substr(port.size() + 1, e.rfind(':') - port.size() - 1);
            return std::string();
        }();
        (void)now;
        const std::string dot = "  \xC2\xB7 " + say("now");
        out.push_back({say("System default") + (own.empty() ? dot : std::string()), [this, port] { send("settings set " + q("port." + port + "=")); }});
        for (const auto &d : devicesNow())
            if (d.dir == dir)
                out.push_back({(d.name.empty() ? d.id : d.name) + (d.id == own ? dot : std::string()), [this, port, dev = d.id] { send("settings set " + q("port." + port + "=" + dev + ":0")); }});
        return out;
    }

    void MixerDock::openAddLine(Point world)
    {
        // a line on THIS mixer: an audio line, a bus, or any instrument the registry has — one `strip add` each
        if (!onMenu || mTab >= (int)mMixers.size()) return;
        const std::string mx = mMixers[(size_t)mTab].id;
        std::vector<cosmo_v2::ContextMenu::Item> items = {
            {say("Audio line"), [this, mx] { send("strip add --kind audio --mixer " + mx); }},
            {say("Bus"), [this, mx] { send("strip add --kind bus --mixer " + mx); }},
            {say("VCA"), [this, mx] { send("strip add --kind vca --mixer " + mx); }},     // R-MIX-19: a fader for others
            {say("Audio Input"), [this] { send("input add"); }}};                       // R-REC-3: an input, its line and its track — ONE line
        for (const auto &t : mModel.deviceTypes)
            if (t.kind == "instrument")
            {
                const std::string type = t.name;
                items.push_back({t.label, [this, mx, type] { send("strip add --kind instrument --instrument " + type + " --mixer " + mx); }});
            }
        for (const auto &pl : mModel.plugins) // R-VST-6: another maker's instruments, as the scan found them
            if (pl.kind == "instrument")
                items.push_back({pl.name, [this, mx, pid = pl.id] { send("strip add --kind instrument --plugin " + pid + " --mixer " + mx); }});
        onMenu(std::move(items), world);
    }

    void MixerDock::openAddEffect(const std::string &id, Point world)
    {
        if (!onMenu) return;
        std::vector<cosmo_v2::ContextMenu::Item> items;
        for (const auto &t : mModel.deviceTypes)
            if (t.kind == "effect")
                items.push_back({t.label, [this, id, t] { send("device add " + id + " --type " + t.name); }});
        // R-INST-16: our own effects are gone (to be made again, one by one) — another maker's, as the scan found them
        for (const auto &pl : mModel.plugins)
            if (pl.kind == "effect")
                items.push_back({pl.name, [this, id, pid = pl.id] { send("device add " + id + " --plugin " + pid); }});
        if (items.empty())
        {
            cosmo_v2::ContextMenu::Item none{say("No Effects Yet"), [] {}};
            none.enabled = false;
            items.push_back(none);
        }
        onMenu(items, world);
    }

    void MixerDock::openSend(const solaris::SendModel &sd, const std::string &from, Point world)
    {
        if (!onMenu) return;
        std::vector<cosmo_v2::ContextMenu::Item> items;
        const std::string id = sd.id, to = sd.to;
        const bool pre = sd.pre;
        items.push_back({pre ? say("Post-fader") : say("Pre-fader"), [this, id, pre] { send("set " + id + ".pre=" + (pre ? "false" : "true")); }});
        items.push_back({say("Make It the Main Output"), [this, from, to, id] {
                             if (send("route " + from + " --to " + to)) send("send delete " + id);
                         }});
        items.push_back({say("Remove Send"), [this, id] { send("send delete " + id); }});
        onMenu(items, world);
    }

    bool MixerDock::openParam(const Hit &h, Point world)
    {
        // R-MIX-16: a fader, a pan, a send's level, the master fader — the device parameter's menu, shared
        if (!onMenu) return false;
        ParamTarget p;
        if (h.part == Part::Fader && h.id == "master") p.address = "project.masterGain";
        else if (h.part == Part::Fader && strip(h.id)) p.address = h.id + ".gain";
        else if (h.part == Part::Pan && strip(h.id)) p.address = h.id + ".pan";
        else if (h.part == Part::Send || h.part == Part::Cell)
        {
            const auto *s = strip(h.id);
            if (!s) return false;
            const int n = (int)s->sends.size();
            for (int k = 0; k < n; ++k)
            {
                const auto &sd = s->sends[(size_t)k];
                if ((h.part == Part::Send && k == h.index && !(h.index == 1 && n > 2)) || (h.part == Part::Cell && sd.to == h.to)) p.address = sd.id + ".gain";
            }
        }
        if (p.address.empty()) return false;
        p.formula = formulaOf(p.address);
        const double v = shownValue(p.address);
        p.value = h.part == Part::Pan ? num(v, 2) : dbText(v) + " dB";
        p.reset = "0"; // unity gain, the centre
        p.controls = controlsFor(mModel, p.address); // R-CTRL-1
        p.knobs = knobsOf(mModel);                   // R-CTRL-4
        p.pin = pinFor(mModel, p.address);           // R-LIVE-5
        PropertyHooks hk;
        hk.command = [this](const std::string &l) { return send(l); };
        hk.rename = [this](const std::string &cur, Point at, std::function<void(const std::string &)> done) { if (onRename) onRename(cur, at, std::move(done)); };
        hk.copy = [this](const std::string &text) { if (onCopy) onCopy(text); };
        hk.menu = [this](std::vector<cosmo_v2::ContextMenu::Item> items, Point at) { if (onMenu) onMenu(std::move(items), at); };
        onMenu(paramMenuItems(p, hk, world), world);
        return true;
    }

    bool MixerDock::handleGesture(const Gesture &g, const Point &local)
    {
        switch (g.type)
        {
        case Gesture::Type::Move:
        {
            const Hit h = hitAt(local);
            mHover.setHovered(h.part == Part::None || h.part == Part::Header ? -1 : hoverId((int)h.part, h.id + ">" + h.to, h.index));
            return true;
        }
        case Gesture::Type::Down:
            mPress = hitAt(local);
            mDragging = false;
            mLastSent.clear();
            mFxDv.clear();
            if (mPress.part == Part::Chip)
                if (const auto *devs = devicesOf(mPress.id))
                {
                    // R-FX-5a: an effect's chip may be dragged to its place — never the generator, "+N more" or "+ Effect"
                    const RackView rv = rackOf(*devs);
                    const int di = rv.device(mPress.index);
                    if (di >= (rv.gen ? 1 : 0))
                    {
                        const Rect r = chipRect(mPress.id, mPress.index);
                        mFxCard = mPress.id;
                        mFxDv = (*devs)[(size_t)di].id;
                        mFxGrabY = local.y - r.y;
                        mFxY = r.y;
                        mFxTo = mPress.index - (rv.gen ? 1 : 0);
                        mFxEnd = false;
                    }
                }
            if (mPress.part == Part::Fader)
            {
                const Rect z = faderRect(mPress.id);
                const double pos = std::clamp((z.bottom() - 6.0 - local.y) / std::max(1.0, z.h - 12.0), 0.0, 1.0);
                mGrab = std::fabs(pos - faderLive(mPress.id)) < 0.06 ? pos - faderLive(mPress.id) : 0.0; // on the thumb: keep the grab
            }
            if (mPress.part == Part::Send)
            {
                const auto *s = strip(mPress.id);
                mStart = s && mPress.index < (int)s->sends.size() ? s->sends[(size_t)mPress.index].gain : 0.0;
            }
            if (mPress.part == Part::Cell)
            {
                mStart = 0.0;
                if (const auto *s = strip(mPress.id))
                    for (const auto &sd : s->sends)
                        if (sd.to == mPress.to) mStart = sd.gain;
            }
            return true;
        case Gesture::Type::DragStart:
            mDragging = true;
            [[fallthrough]];
        case Gesture::Type::Drag:
        {
            if (!mDragging) return true;
            switch (mPress.part)
            {
            case Part::Resize:
                if (onResize) onResize(g.pos.y);
                break;
            case Part::Chip:
            {
                // R-FX-5a: the chip is the pointer's, up and down its card's effects; where it would land, a slot or past them
                const auto *devs = devicesOf(mFxCard);
                const Rect c = cardRect(mFxCard);
                if (mFxDv.empty() || !devs || c.w <= 0) break;
                const Geo gg = geoOf(c.x, c.w, c.y, c.h);
                const RackView rv = rackOf(*devs);
                const double top = gg.fx[0].y, bottom = gg.fx[std::max(0, rv.shown - 1)].y;
                mFxY = std::clamp(local.y - mFxGrabY, top, bottom);
                const int j = (int)std::lround((mFxY - top) / kChipStep), last = rv.more ? 0 : rv.effects - 1; // the last slot a device shows in
                mFxEnd = j > last;
                mFxTo = std::clamp(j, 0, std::max(0, last));
                break;
            }
            case Part::Fader:
            {
                const Rect z = faderRect(mPress.id);
                const double pos = std::clamp((z.bottom() - 6.0 - local.y) / std::max(1.0, z.h - 12.0) - mGrab, 0.0, 1.0);
                Live &l = live(mPress.id);
                l.fader.set(pos); // the pointer is the animation
                const double db = rnd(faderDb(pos), 0.1);
                l.faderLast = faderPos(db);
                const std::string line = mPress.id == "master" ? "set project.masterGain=" + num(db, 1) : "set " + mPress.id + ".gain=" + num(db, 1);
                if (line != mLastSent) { mLastSent = line; send(line); }
                break;
            }
            case Part::Pan:
            {
                const Rect r = panRect(mPress.id);
                double v = std::clamp((local.x - r.x) / std::max(1.0, r.w) * 2.0 - 1.0, -1.0, 1.0);
                if (std::fabs(v) < 0.03) v = 0.0; // the centre catches
                v = rnd(v, 0.01);
                Live &l = live(mPress.id);
                l.pan.set(v);
                l.panLast = v;
                const std::string line = "set " + mPress.id + ".pan=" + num(v, 2);
                if (line != mLastSent) { mLastSent = line; send(line); }
                break;
            }
            case Part::Send:
            case Part::Cell:
            {
                const auto *s = strip(mPress.id);
                if (!s) break;
                std::string sid;
                for (size_t k = 0; k < s->sends.size(); ++k)
                    if ((mPress.part == Part::Send && (int)k == mPress.index) || (mPress.part == Part::Cell && s->sends[k].to == mPress.to)) sid = s->sends[k].id;
                if (sid.empty()) break;
                const double d = mPress.part == Part::Send ? (g.pos.x - g.start.x) : (g.start.y - g.pos.y);
                const double gain = std::clamp(rnd(mStart + d * 0.1, 0.1), -60.0, 12.0);
                const std::string line = "set " + sid + ".gain=" + num(gain, 1);
                if (line != mLastSent) { mLastSent = line; send(line); }
                break;
            }
            default:
                break;
            }
            return true;
        }
        case Gesture::Type::Drop:
        case Gesture::Type::Up:
            if (fxDragging())
                if (const auto *devs = devicesOf(mFxCard))
                {
                    // R-FX-5a: where it was let go — the pointer was the animation — then ONE line; a refusal eases it home
                    const RackView rv = rackOf(*devs);
                    const int gen = rv.gen ? 1 : 0, n = (int)devs->size();
                    int from = -1;
                    for (int i = 0; i < n; ++i)
                        if ((*devs)[(size_t)i].id == mFxDv) from = i;
                    const int to = mFxEnd ? n - 1 : gen + mFxTo;
                    const Rect c = cardRect(mFxCard);
                    if (c.w > 0)
                        if (auto it = mFx.find(mFxCard + ">" + mFxDv); it != mFx.end())
                        {
                            const double at = (mFxY - geoOf(c.x, c.w, c.y, c.h).fx[0].y) / kChipStep;
                            it->second.slot.set(at);
                            it->second.slotLast = at;
                        }
                    const std::string dv = mFxDv;
                    mFxDv.clear();
                    if (from >= gen && to != from) send("device move " + dv + " --to " + std::to_string(to));
                }
            mFxDv.clear();
            mDragging = false;
            mPress = Hit{};
            return true;
        case Gesture::Type::Click:
        {
            const Hit h = hitAt(local);
            const Point world = g.pos;
            switch (h.part)
            {
            case Part::Tab: setTab(h.index); break;
            case Part::AddMixer: send("mixer add"); break;
            case Part::AddLine: openAddLine(world); break;
            case Part::ToggleDock: if (onToggle) onToggle(); break;
            case Part::Clip: send("meters clear"); break;                 // R-METER-2: every clip light out
            case Part::Loudness: if (onOpenLoudness) onOpenLoudness(); break; // R-METER-1
            case Part::Mono: send(std::string("transport mono ") + (mModel.transport.mono ? "off" : "on")); break; // R-MIX-20
            case Part::Mute:
                if (const auto *s = strip(h.id)) send("set " + h.id + ".mute=" + (s->mute ? "false" : "true"));
                break;
            case Part::Solo:
                if (const auto *s = strip(h.id)) send("set " + h.id + ".solo=" + (s->solo ? "false" : "true"));
                break;
            case Part::Arm: // R-REC-1: armed → disarmed; an audio line with no input asks which (the song's input ports)
                if (const auto *s = strip(h.id))
                {
                    if (mModel.armed == h.id) send("strip arm none");
                    else if (s->kind == "audio" && s->input.empty() && onMenu)
                    {
                        std::vector<cosmo_v2::ContextMenu::Item> ins;
                        const std::string id = h.id;
                        for (const auto &po : mModel.ports)
                            if (po.dir == "in") ins.push_back({"Arm with " + po.name, [this, id, pid = po.id] { send("strip arm " + id + " --input " + pid); }});
                        if (ins.empty()) ins.push_back({say("Add an Input Port (In)"), [this] { send("port add In --dir in"); }});
                        onMenu(std::move(ins), world);
                    }
                    else send("strip arm " + h.id);
                }
                break;
            case Part::Out: openOut(h.id, world); break;
            case Part::Fold:
            {
                Toggle &tg = mFold[h.id];
                const bool folded = !tg.last;
                tg.a.animateTo(folded ? 1.0 : 0.0, motion::kReflowMs, Easing::EaseOutCubic, mNowMs);
                tg.last = folded;
                tg.placed = true;
                break;
            }
            case Part::Chip:
            {
                const auto *devs = h.id == "master" ? &mModel.masterDevices : (strip(h.id) ? &strip(h.id)->devices : nullptr);
                if (!devs) break;
                const RackView rv = rackOf(*devs); // R-FX-5b: the generator, then the effects
                if (rv.isAdd(h.index)) { openAddEffect(h.id, world); break; }
                if (rv.isMore(h.index) && onMenu) // "+N": the rest of the rack
                {
                    std::vector<cosmo_v2::ContextMenu::Item> items;
                    for (const auto &d : *devs)
                    {
                        const std::string id = d.id;
                        items.push_back({d.label, [this, id] { if (onOpenDevice) onOpenDevice(id); }});
                    }
                    onMenu(items, world);
                    break;
                }
                if (rv.device(h.index) < 0) break;
                const std::string dv = (*devs)[(size_t)rv.device(h.index)].id;
                if (onOpenDevice) onOpenDevice(dv); // its window (R-WIN-1): opened, or brought forward
                break;
            }
            case Part::Send:
            {
                const auto *s = strip(h.id);
                if (!s) break;
                const int n = (int)s->sends.size();
                if (h.index == 1 && n > 2) { setTab((int)mMixers.size()); break; } // "+N more": the matrix has them all
                if (h.index < n) openSend(s->sends[(size_t)h.index], h.id, world);
                break;
            }
            case Part::Cell:
            {
                const auto *s = strip(h.id);
                if (!s) break;
                const std::string out = s->out.empty() ? std::string("master") : s->out;
                if (out == h.to) break; // its main output: every strip has exactly one
                for (const auto &sd : s->sends)
                    if (sd.to == h.to) { openSend(sd, h.id, world); return true; }
                if (std::find(s->targets.begin(), s->targets.end(), h.to) != s->targets.end()) send("send add " + h.id + " --to " + h.to);
                break;
            }
            default:
                break;
            }
            return true;
        }
        case Gesture::Type::DoubleClick:
        {
            const Hit h = hitAt(local);
            if (h.part == Part::Fader) send(h.id == "master" ? "set project.masterGain=0" : "set " + h.id + ".gain=0");
            if (h.part == Part::Header) // an instrument strip's name: its instrument's window ("a window of that synth")
                if (const auto *s = strip(h.id))
                    if (s->kind == "instrument" && !s->devices.empty() && onOpenDevice) onOpenDevice(s->devices[0].id);
            if (h.part == Part::Pan) send("set " + h.id + ".pan=0");
            if (h.part == Part::Cell)
                if (const auto *s = strip(h.id))
                    if (std::find(s->targets.begin(), s->targets.end(), h.to) != s->targets.end()) send("route " + h.id + " --to " + h.to);
            return true;
        }
        case Gesture::Type::RightClick:
        {
            const Hit h = hitAt(local);
            if (openParam(h, g.pos)) return true; // a number: its own menu (R-MIX-16)
            if (h.part == Part::Solo) // R-MIX-23: an S's right-click, while anything is soloed, unsolos every strip — ONE line
            {
                std::string line;
                for (const auto &s : mModel.strips)
                    if (s.solo) line += " " + s.id + ".solo=false";
                if (!line.empty()) { send("set" + line); return true; }
            }
            if (h.part == Part::Chip && onMenu)
            {
                // R-MIX-25 (user request 2026-12-21: "need to be able to delete the old plugin that is not available too"):
                // a device's own menu — opened, bypassed, or gone, ONE line each; an offline plugin's too (it is in the
                // song, whatever this machine has)
                const auto *devs = h.id == "master" ? &mModel.masterDevices : (strip(h.id) ? &strip(h.id)->devices : nullptr);
                const RackView rv = devs ? rackOf(*devs) : RackView{};
                if (devs && !rv.isAdd(h.index) && !rv.isMore(h.index) && rv.device(h.index) >= 0)
                {
                    const solaris::DeviceModel &d = (*devs)[(size_t)rv.device(h.index)];
                    const std::string dv = d.id, owner = h.id;
                    std::vector<cosmo_v2::ContextMenu::Item> items;
                    if (!d.offline) items.push_back({say("Open"), [this, dv] { if (onOpenDevice) onOpenDevice(dv); }});
                    else items.push_back({say("Try Loading Again"), [this, dv] { send("device reload " + dv); }});
                    const auto *os = strip(owner); // an instrument's first device — even one this build no longer knows
                    if (d.instrument || (os && os->kind == "instrument" && rv.device(h.index) == 0))
                        items.push_back({say("Delete Instrument"), [this, owner] { send("strip delete " + owner + " --with-clips"); }});
                    else
                    {
                        items.push_back({d.bypass ? say("Turn On") : say("Bypass"), [this, dv, b = d.bypass] { send("set " + dv + ".bypass=" + (b ? "false" : "true")); }});
                        items.push_back({say("Remove Effect"), [this, dv] { send("device remove " + dv); }});
                    }
                    onMenu(std::move(items), g.pos);
                    return true;
                }
            }
            if (h.part == Part::Tab && h.index < (int)mMixers.size() && onMenu)
            {
                const std::string id = mMixers[(size_t)h.index].id, name = mMixers[(size_t)h.index].name;
                const Point world = g.pos;
                onMenu({{say("Rename\xE2\x80\xA6"), [this, id, name, world] {
                             if (onRename) onRename(name, world, [this, id](const std::string &n) { send("set " + id + ".name=" + q(n)); });
                         }},
                        {say("Copy ID"), [this, id] { if (onCopy) onCopy(id); }},
                        {say("Delete mixer"), [this, id] { send("mixer delete " + id); }}},
                       world);
            }
            else if (h.part != Part::None && h.part != Part::Fold && h.id != "master" && strip(h.id) && onMenu)
            {
                const solaris::StripModel &s = *strip(h.id);
                const std::string id = s.id, name = s.name;
                const Point world = g.pos;
                std::vector<cosmo_v2::ContextMenu::Item> items = {
                    // R-MIX-22 (user request 2026-12-07: "can right click to mute or solo a bus"): first, ONE line each
                    {s.mute ? say("Unmute") : say("Mute"), [this, id, m = s.mute] { send("set " + id + ".mute=" + (m ? "false" : "true")); }},
                    {s.solo ? say("Unsolo") : say("Solo"), [this, id, so = s.solo] { send("set " + id + ".solo=" + (so ? "false" : "true")); }},
                    cosmo_v2::ContextMenu::Item::sep(),
                    {say("Rename\xE2\x80\xA6"), [this, id, name, world] {
                         if (onRename) onRename(name, world, [this, id](const std::string &n) { send("set " + id + ".name=" + q(n)); });
                     }},
                    {say("Copy ID"), [this, id] { if (onCopy) onCopy(id); }}}; // R-UI-11
                // its clips re-linked to another line of its kind, all in one (R-MIX-14)
                std::vector<cosmo_v2::ContextMenu::Item> to;
                if (s.clipCount > 0)
                    for (const auto &o : mModel.strips)
                        if (o.id != id && o.kind == s.kind)
                        {
                            const std::string oid = o.id;
                            to.push_back({o.name, [this, id, oid] { send("strip relink " + id + " --to " + oid); }});
                        }
                if (!to.empty())
                    items.push_back({say("Move Its Clips to \xE2\x96\xB8"), [this, to, world] { if (onMenu) onMenu(to, world); }});
                // a key for a later strip's compressor — exactly the service's keyTargets (R-MIX-15)
                std::vector<cosmo_v2::ContextMenu::Item> keys;
                for (const auto &k : s.keyTargets)
                    if (const auto *ks = strip(k))
                        keys.push_back({ks->name, [this, id, k] { send("send add " + id + " --to " + k + " --sidechain"); }});
                if (!keys.empty())
                    items.push_back({say("Sidechain to \xE2\x96\xB8"), [this, keys, world] { if (onMenu) onMenu(keys, world); }});
                if (s.kind == "audio") // R-REC-1: what it records, and when its input is heard through it
                {
                    std::vector<cosmo_v2::ContextMenu::Item> ins, mon;
                    for (const auto &po : mModel.ports)
                        if (po.dir == "in")
                            ins.push_back({po.name + (po.id == s.input ? "  \xC2\xB7 " + say("now") : std::string()), [this, id, pid = po.id] { send("set " + id + ".input=" + pid); }});
                    if (!s.input.empty()) ins.push_back({say("No Input"), [this, id] { send("set " + id + ".input=none"); }});
                    // R-REC-3: the device its input is, on this machine
                    for (const auto &po : mModel.ports)
                        if (po.id == s.input)
                            ins.push_back({say("Device of {1}\xE2\x80\xA6", po.name), [this, name = po.name, dev = po.device, world] { if (onMenu) onMenu(deviceItems("in", name, dev), world); }});
                    ins.push_back({say("Add an Input Port\xE2\x80\xA6"), [this, world] {
                                       if (onRename) onRename("In", world, [this](const std::string &n) { if (!n.empty()) send("port add " + q(n) + " --dir in"); });
                                   }});
                    items.push_back({say("Input\xE2\x80\xA6"), [this, ins, world] { if (onMenu) onMenu(ins, world); }});
                    for (const char *m : {"auto", "on", "off"})
                        mon.push_back({(m == std::string("auto") ? say("Auto (Stopped or Recording)") : m == std::string("on") ? say("On") : say("Off")) +
                                           (s.monitor == m ? "  \xC2\xB7 " + say("now") : std::string()),
                                       [this, id, m] { send("set " + id + ".monitor=" + m); }});
                    items.push_back({say("Monitor\xE2\x80\xA6"), [this, mon, world] { if (onMenu) onMenu(mon, world); }});
                }
                // R-PERF-3: its own sound frozen into it, or bounced onto a new strip — only a strip nothing feeds (the
                // service's fromStrips: outputs, sends and keys); a frozen one can always be unfrozen
                // R-MIX-19: the VCA it follows — None, or any VCA of the song (one line); a VCA follows none
                if (s.kind != "vca")
                {
                    std::vector<cosmo_v2::ContextMenu::Item> vcas;
                    for (const auto &o : mModel.strips)
                        if (o.kind == "vca")
                        {
                            const std::string oid = o.id;
                            vcas.push_back({o.name + (s.vca == oid ? "  \xC2\xB7 " + say("now") : std::string()), [this, id, oid] { send("set " + id + ".vca=" + oid); }});
                        }
                    if (!s.vca.empty()) vcas.push_back({say("None"), [this, id] { send("set " + id + ".vca=none"); }});
                    if (!vcas.empty()) items.push_back({say("VCA \xE2\x96\xB8"), [this, vcas, world] { if (onMenu) onMenu(vcas, world); }});
                }
                if (s.kind != "vca") // R-MIX-20: its polarity, its width; a bus's solo-safe — one line each
                {
                    items.push_back({say("Invert Phase") + (s.phase ? "  \xC2\xB7 " + say("on") : std::string()), [this, id, on = s.phase] { send("set " + id + ".phase=" + (on ? "off" : "on")); }});
                    std::vector<cosmo_v2::ContextMenu::Item> widths;
                    for (int pct : {0, 50, 100, 150, 200})
                        widths.push_back({std::to_string(pct) + " %" + (pct == 0 ? " " + say("(mono)") : std::string()) + (std::fabs(s.width - pct) < 1e-9 ? "  \xC2\xB7 " + say("now") : std::string()),
                                          [this, id, pct] { send("set " + id + ".width=" + std::to_string(pct)); }});
                    items.push_back({say("Width \xE2\x96\xB8"), [this, widths, world] { if (onMenu) onMenu(widths, world); }});
                    if (s.kind == "bus")
                        items.push_back({std::string("Solo-safe") + (s.soloSafe ? "  \xC2\xB7 on" : ""), [this, id, on = s.soloSafe] { send("set " + id + ".soloSafe=" + (on ? "false" : "true")); }});
                }
                if (s.kind != "vca") // a VCA carries no sound: nothing to freeze or bounce
                {
                    if (!s.frozen.empty()) items.push_back({say("Unfreeze"), [this, id] { send("strip unfreeze " + id); }});
                    else if (s.fromStrips.empty()) items.push_back({say("Freeze"), [this, id] { send("strip freeze " + id); }});
                    if (s.fromStrips.empty()) items.push_back({say("Bounce to a New Strip"), [this, id] { send("strip bounce " + id); }});
                }
                if (s.kind == "instrument") // R-MIDI-5: which named MIDI port plays it, whatever is chosen
                    items.push_back({say("MIDI Input\xE2\x80\xA6"), [this, id, now = s.midi, world] {
                                         if (onMenu) onMenu(midiInputItems(mModel.settings.midiPorts, id, now, [this](const std::string &l) { send(l); }), world);
                                     }});
                if (s.kind == "instrument") items.push_back({say("Duplicate Instrument"), [this, id] { send("strip duplicate " + id); }}); // R-LANE-7
                if (s.kind == "instrument") // R-LANE-6: an instrument goes with its clips — ONE line, one undo
                    items.push_back({say("Delete Instrument"), [this, id] { send("strip delete " + id + " --with-clips"); }});
                else items.push_back({say("Delete Strip"), [this, id] { send("strip delete " + id); }});
                onMenu(std::move(items), world);
            }
            return true;
        }
        case Gesture::Type::Scroll:
            if (onMatrix()) return g.shift ? mMxX.scrollBy(g.delta.y) : mMxY.scrollBy(g.delta.y);
            // R-MIX-21 (user request 2026-12-03: "scroll will use for horizontal scroll"): the cards fit the height, so the
            // wheel walks the strips sideways — Shift too
            return mScrollX.scrollBy(g.delta.y);
        default:
            return Segment::handleGesture(g, local);
        }
    }

    // ── paint ────────────────────────────────────────────────────────────────────────────────

    void MixerDock::paintTag(IRenderTarget &t, const std::string &address, const Rect &r, double alpha) const
    {
        // what drives a bound fader (R-MIX-16): "auto au_1", "= ch_3.gain" — faded in and out, its text cross-faded
        const auto it = mTags.find(address);
        if (it == mTags.end()) return;
        const Tag &tg = it->second;
        const double a = tg.a.value() * alpha;
        if (a <= 0.001) return;
        drawRoundedRect(t, r, radius::pill(), Paint::filled(palette::primaryAlpha(0.16 * a)));
        const double px = 8.5, k = tg.t.value();
        auto text = [&](const std::string &s, double amount) {
            if (amount <= 0.001 || s.empty()) return;
            const std::string e = textfit::ellipsize(t, s, r.w - 6.0, px, font::mono());
            t.setFill(fade(lerpColor(palette::primary(), palette::foreground(), 0.35), a * amount));
            t.drawText(e, r.x + (r.w - t.measureText(e, px, font::mono())) * 0.5, textfit::baseline(r.y + r.h * 0.5, px), px, font::mono());
        };
        text(tg.from, 1.0 - k);
        text(tg.to, k);
    }

    void MixerDock::paintFader(IRenderTarget &t, const Rect &z, const Live &l, double a, bool meters) const
    {
        const double trackX = z.x + z.w * 0.36, top = z.y + 6.0, bottom = z.bottom() - 6.0, span = bottom - top;
        // the scale: 0 dB a little brighter
        for (double db : {6.0, 0.0, -6.0, -12.0, -24.0, -48.0})
        {
            const double y = bottom - faderPos(db) * span;
            t.setStroke(fade(palette::whiteAlpha(db == 0.0 ? 0.3 : 0.12), a), 1.0);
            t.beginPath(); t.moveTo(trackX - 9.0, std::round(y) + 0.5); t.lineTo(trackX - 4.0, std::round(y) + 0.5); t.strokePath();
        }
        drawRoundedRect(t, Rect{trackX - 2.0, top, 4.0, span}, radius::pill(), Paint::filled(fade(palette::input(), a)));
        // the meters, L and R: green, amber above −12 dBFS, red above −3 — the peak a lighter bar, the RMS its solid core,
        // the held peak a line (R-METER-2)
        const double y12 = (48.0 / 66.0), y3 = (57.0 / 66.0);
        auto zoneColour = [&](double v) { return v >= y3 ? surface::meterHigh() : v >= y12 ? surface::meterMid() : surface::meterLow(); };
        for (int c = 0; c < 2 && meters; ++c) // a VCA carries no sound: no meter (R-MIX-19)
        {
            const double mx = z.x + z.w * 0.62 + c * 5.0;
            drawRoundedRect(t, Rect{mx, top, 3.0, span}, radius::hairline(), Paint::filled(fade(palette::whiteAlpha(0.05), a)));
            auto bar = [&](double lv, double alpha) {
                if (lv <= 0.001) return;
                auto seg = [&](double from, double to, const Color &col) {
                    const double f = std::min(lv, to);
                    if (f <= from) return;
                    drawRoundedRect(t, Rect{mx, bottom - f * span, 3.0, (f - from) * span}, radius::hairline(), Paint::filled(fade(col, a * alpha)));
                };
                seg(0.0, y12, surface::meterLow());
                seg(y12, y3, surface::meterMid());
                seg(y3, 1.0, surface::meterHigh());
            };
            bar(l.meter[c].value(), 0.45);
            bar(l.rms[c].value(), 1.0);
            const double hv = l.hold[c].value();
            if (hv > 0.001)
                drawRoundedRect(t, Rect{mx, std::round(bottom - hv * span) - 0.5, 3.0, 1.5}, 0.0, Paint::filled(fade(zoneColour(hv), a)));
        }
        // the clip light: a latch, lit red; a click puts every one out (`meters clear`)
        const double lit = l.clip.value();
        const Rect cl{z.x + z.w * 0.62, z.y + 0.5, 8.0, 3.25};
        if (meters) drawRoundedRect(t, cl, radius::hairline(), Paint::filled(fade(lerpColor(palette::whiteAlpha(0.08), surface::meterHigh(), lit), a)));
        // the thumb
        const double ty = bottom - l.fader.value() * span;
        drawRoundedRect(t, Rect{trackX - 10.0, ty - 4.5, 20.0, 9.0}, radius::control(), Paint::filledStroked(fade(palette::secondary(), a), fade(palette::foreground(), 0.8 * a), 1.0));
        t.setStroke(fade(palette::foreground(), a), 1.0);
        t.beginPath(); t.moveTo(trackX - 6.0, std::round(ty) + 0.5); t.lineTo(trackX + 6.0, std::round(ty) + 0.5); t.strokePath();
    }

    void MixerDock::paintCard(IRenderTarget &t, const solaris::StripModel &sm, double x, double w, double a) const
    {
        const solaris::StripModel *s = &sm;
        const std::string &id = sm.id;
        const Live *l = liveOf(id);
        if (!l || w < 1.0) return;
        const double by = bodyTop(), bh = bodyH();
        Geo g = geoOf(x, w, by, bh, false);
        if (armable(s)) armRow(g); // R-REC-1: M | S | R
        t.save();
        t.clipRect(x, kTabsH, w, height.value() - kTabsH); // a card narrowing (a fold, a removal) clips, never spills
        drawRoundedRect(t, Rect{x, by, w, bh}, 0.0, Paint::filled(fade(palette::card(), a)));
        t.setStroke(fade(palette::border(), a), 1.0);
        t.beginPath(); t.moveTo(x + w - 0.5, by); t.lineTo(x + w - 0.5, by + bh); t.strokePath();
        const double ca = a * (1.0 - 0.55 * l->dim.value()); // silenced by a solo, or muted: it recedes
        const Color col = lerpColor(l->colFrom, l->colTo, l->colT.value());
        drawRoundedRect(t, Rect{x + 6.5, by + 5.0, w - 13.0, 3.0}, radius::pill(), Paint::filled(fade(col, ca)));
        const double ids = idsShown(); // R-UI-11: View › Show IDs, eased
        drawNameWithId(t, s->name, id, x + 6.5, by + 21.0, w - 13.0, 11.0, font::sansMedium(), palette::foreground(), ids, ca);
        std::string sub = kindWord(s->kind);
        const bool isVca = s->kind == "vca"; // R-MIX-19: a fader for others — no sound, so no rack, pan, meter or route
        if (s->kind == "audio" || s->kind == "instrument") sub += " \xC2\xB7 " + fillIn(trn(s->clipCount, "{1} clip", "{1} clips"), std::to_string(s->clipCount));
        else if (isVca) sub = fillIn(tr("VCA \xC2\xB7 moves {1}"), std::to_string(s->members.size()));
        else sub += " \xC2\xB7 " + fillIn(tr("fed by {1}"), std::to_string(s->fromStrips.size()));
        // R-MIX-20: "Ø" and its width at the sub line's right, faded in; the sub gives them room as they come
        const std::string ws = num(l->widthShown, 0) + "%";
        const double pa = l->phase.value(), wa = l->widthOn.value();
        const double tw = (pa > 0.001 ? t.measureText("\xC3\x98 ", 9.0, font::sansMedium()) * pa : 0.0) + (wa > 0.001 ? t.measureText(ws, 9.0, font::mono()) * wa : 0.0);
        t.setFill(fade(palette::mutedForeground(), ca));
        t.drawText(textfit::ellipsize(t, sub, std::max(0.0, w - 13.0 - tw - (tw > 0.0 ? 3.0 : 0.0)), 9.0, font::sans()), x + 6.5, by + 33.0, 9.0, font::sans());
        {
            double tx = x + w - 6.5;
            if (wa > 0.001)
            {
                tx -= t.measureText(ws, 9.0, font::mono());
                t.setFill(fade(palette::secondaryForeground(), ca * wa));
                t.drawText(ws, tx, by + 33.0, 9.0, font::mono());
                tx -= 3.0;
            }
            if (pa > 0.001)
            {
                tx -= t.measureText("\xC3\x98", 9.0, font::sansMedium());
                t.setFill(fade(palette::primary(), ca * pa));
                t.drawText("\xC3\x98", tx, by + 33.0, 9.0, font::sansMedium());
            }
        }

        if (isVca)
        {
            // where a rack would be: whom it moves, a line each (the last says how many more)
            for (int k = 0; k < kSlots && k < (int)s->members.size(); ++k)
            {
                const Rect r = g.chips[k];
                const bool more = k == kSlots - 1 && (int)s->members.size() > kSlots;
                const solaris::StripModel *ms = strip(s->members[(size_t)k]);
                const std::string label = more ? fillIn(tr("+{1} more"), std::to_string(s->members.size() - (kSlots - 1))) : ms ? ms->name : s->members[(size_t)k];
                t.setFill(fade(palette::secondaryForeground(), ca));
                t.drawText(textfit::ellipsize(t, label, r.w - 10.0, 10.0, font::sans()), r.x + 5.0, textfit::baseline(r.y + r.h * 0.5, 10.0), 10.0, font::sans());
            }
            paintFader(t, g.zone, *l, ca, false);
            const std::string rv = dbText(faderDb(l->fader.value()));
            t.setFill(fade(palette::secondaryForeground(), ca));
            t.drawText(rv, x + (w - t.measureText(rv, 10.0, font::mono())) * 0.5, g.readoutY, 10.0, font::mono());
        }
        // the rack in its two sections (R-FX-5b) — frozen, it recedes (its devices idle) under a pill (R-PERF-3)
        const int slots = isVca ? 0 : chipSlots(id);
        const double fz = l->frozen.value(), ra = ca * (1.0 - 0.65 * fz); // its devices idle: they recede
        if (!isVca) paintRack(t, id, s->devices, x, w, ca, ra, col);
        if (fz > 0.001 && slots > 0 && g.rackH >= kRackBand - 0.5)
        {
            const Rect &top = g.gen, last = slotRect(g, rackOf(s->devices), slots - 1);
            const double cy = (top.y + last.y + last.h) * 0.5, px = 9.0, tr = 0.13 * px;
            const double pw = top.w, ph = kChipH; // a chip's size, over the rack's middle: nothing of a device peeks past it
            const std::string word = textfit::ellipsize(t, solaris_strings::upper(::arstro::solaris_ui::tr("Frozen")), pw - 6.5, px, font::sansSemiBold(), tr); // a narrow card: it fits or says less
            const double tw = textfit::width(t, word, px, font::sansSemiBold(), tr);
            const Rect pill{top.x + (top.w - pw) * 0.5, cy - ph * 0.5, pw, ph};
            drawRoundedRect(t, pill, radius::pill(), Paint::filledStroked(fade(palette::popover(), fz * ca), fade(palette::primary(), fz * ca), 1.0));
            t.setFill(fade(palette::primary(), fz * ca));
            t.drawText(word, pill.x + (pill.w - tw) * 0.5, textfit::baseline(cy, px), px, font::sansSemiBold(), tr);
        }
        // sends — in the rack's band, as much of it as is left (R-MIX-21)
        const int ns = (int)s->sends.size();
        t.save();
        t.clipRect(x, g.rackTop, w, g.rackH);
        for (int k = 0; k < std::min(ns, 2) && g.rackH > 0.5; ++k)
        {
            const Rect r = g.sends[k];
            const double hv = mHover.amount(hoverId((int)Part::Send, id + ">", k));
            if (hv > 0.001) drawRoundedRect(t, r, radius::control(), Paint::filled(palette::hoverWash(hv * ca)));
            if (k == 1 && ns > 2)
            {
                t.setFill(fade(palette::mutedForeground(), ca));
                t.drawText(textfit::ellipsize(t, fillIn(tr("+{1} in the matrix"), std::to_string(ns - 1)), r.w - 6.0, 9.0, font::sans()), r.x + 3.0, textfit::baseline(r.y + r.h * 0.5, 9.0), 9.0,
                           font::sans());
                continue;
            }
            const auto &sd = s->sends[(size_t)k];
            // its level as the model publishes it — the evaluated value when a formula drives it (R-MIX-16)
            const std::string gain = num(shownValue(sd.id + ".gain"), 1) + (sd.pre ? " P" : "");
            const double ta = tagAmount(sd.id + ".gain"), fw = t.measureText("\xC6\x92", 9.0, font::mono()) + 2.0;
            const double gw = t.measureText(gain, 9.0, font::mono()) + fw * ta, cyS = r.y + r.h * 0.5;
            // a sidechain key says so, in the solo amber: it is heard by a detector, not in the mix (R-MIX-15);
            // with Show IDs the send's own id takes the label's place (cross-faded)
            arrowText(t, sd.sidechain ? say("key {1}", ::arstro::solaris_ui::shown(labelOf(sd.to))) : labelOf(sd.to), r.x + 3.0, cyS, r.w - gw - 10.0, 9.0, font::sans(),
                      fade(sd.sidechain ? surface::solo() : palette::secondaryForeground(), ca * (1.0 - ids)));
            if (ids > 0.001)
            {
                t.setFill(fade(palette::primary(), ca * ids));
                t.drawText(textfit::ellipsize(t, sd.id, std::max(0.0, r.w - gw - 10.0), idPx(9.0), font::mono()), r.x + 3.0, textfit::baseline(cyS, idPx(9.0)),
                           idPx(9.0), font::mono());
            }
            t.setFill(fade(lerpColor(palette::mutedForeground(), palette::primary(), ta), ca));
            t.drawText(gain, r.right() - 3.0 - (gw - fw * ta), textfit::baseline(cyS, 9.0), 9.0, font::mono());
            if (ta > 0.001) // bound: "ƒ" before its level
            {
                t.setFill(fade(palette::primary(), ca * ta));
                t.drawText("\xC6\x92", r.right() - 3.0 - gw, textfit::baseline(cyS, 9.0), 9.0, font::mono());
            }
        }
        t.restore();
        // pan: from the centre
        if (!isVca)
        {
            const Rect r = g.pan;
            const double cy = r.y + r.h * 0.5, cx = r.x + r.w * 0.5, px = cx + l->pan.value() * r.w * 0.5;
            drawRoundedRect(t, Rect{r.x, cy - 1.5, r.w, 3.0}, radius::pill(), Paint::filled(fade(palette::input(), ca)));
            drawRoundedRect(t, Rect{std::min(cx, px), cy - 1.5, std::fabs(px - cx), 3.0}, radius::pill(), Paint::filled(fade(palette::primary(), ca)));
            t.setStroke(fade(palette::whiteAlpha(0.3), ca), 1.0);
            t.beginPath(); t.moveTo(std::round(cx) + 0.5, cy - 4.0); t.lineTo(std::round(cx) + 0.5, cy + 4.0); t.strokePath();
            drawCircle(t, px, cy, 4.0, Paint::filled(fade(palette::foreground(), ca)));
            const double pt = tagAmount(id + ".pan"); // bound: "ƒ" in the margin after it (R-MIX-16)
            if (pt > 0.001)
            {
                t.setFill(fade(palette::primary(), ca * pt));
                t.drawText("\xC6\x92", r.right() + 2.0, textfit::baseline(cy, 9.0), 9.0, font::mono());
            }
        }
        if (!isVca)
        {
            paintFader(t, g.zone, *l, ca);
            paintTag(t, id + ".gain", Rect{x + 6.5, g.pan.bottom() + 2.0, w - 13.0, 12.0}, ca);
            const std::string rd = dbText(faderDb(l->fader.value()));
            t.setFill(fade(lerpColor(palette::secondaryForeground(), palette::primary(), tagAmount(id + ".gain")), ca));
            t.drawText(rd, x + (w - t.measureText(rd, 10.0, font::mono())) * 0.5, g.readoutY, 10.0, font::mono());
        }
        // R-MIX-19: a member says whose fader also moves it, and what that adds — eased as the VCA moves; beside a bound
        // gain's tag it takes the right half
        if (const double va = l->vca.value(); va > 0.001)
        {
            const double bound = tagAmount(id + ".gain"), room = (w - 13.0) * (1.0 - 0.5 * bound);
            const std::string vt = fillIn(tr("VCA {1} {2}"), l->vcaName, dbText(l->vcaDb.value()));
            const std::string fit = textfit::ellipsize(t, vt, room, 9.0, font::sans());
            const double left = x + 6.5, right = x + w - 6.5 - t.measureText(fit, 9.0, font::sans());
            t.setFill(fade(palette::secondaryForeground(), va * ca));
            t.drawText(fit, left + (right - left) * bound, textfit::baseline(g.pan.bottom() + 8.0, 9.0), 9.0, font::sans()); // slides as the tag eases in
        }
        // mute and solo: the fill eases whoever changed them; solo is amber, never the accent
        auto toggle = [&](const Rect &r, const char *label, double on, const Color &onCol, int part) {
            const double hv = mHover.amount(hoverId(part, id + ">", -1));
            drawRoundedRect(t, r, radius::control(), Paint::filled(fade(lerpColor(lerpColor(palette::secondary(), palette::popover(), hv), onCol, on), a)));
            t.setFill(fade(lerpColor(palette::secondaryForeground(), palette::background(), on), a));
            t.drawText(label, r.x + (r.w - t.measureText(label, 10.0, font::sansMedium())) * 0.5, textfit::baseline(r.y + r.h * 0.5, 10.0), 10.0, font::sansMedium());
        };
        toggle(g.mute, "M", l->mute.value(), palette::whiteAlpha(0.82), (int)Part::Mute);
        toggle(g.solo, "S", l->solo.value(), surface::solo(), (int)Part::Solo);
        if (const double sf = l->safe.value(); sf > 0.001) // R-MIX-20: solo-safe — a ring on its S, in the solo amber
            drawRoundedRect(t, Rect{g.solo.x - 1.5, g.solo.y - 1.5, g.solo.w + 3.0, g.solo.h + 3.0}, radius::control(), Paint::stroked(fade(surface::solo(), sf * a), 1.0));
        if (g.arm.w > 0) toggle(g.arm, "R", l->arm.value(), palette::destructive(), (int)Part::Arm); // R-REC-1: armed, red
        // where it goes
        if (!isVca)
        {
            const Rect r = g.out;
            const double hv = mHover.amount(hoverId((int)Part::Out, id + ">", -1));
            drawRoundedRect(t, r, radius::control(), Paint::filled(fade(lerpColor(palette::input(), palette::popover(), hv), ca)));
            arrowText(t, labelOf(s->out), r.x + 5.0, r.y + r.h * 0.5, r.w - 10.0, 10.0, font::sans(), fade(palette::secondaryForeground(), ca));
        }
        t.restore();
    }

    void MixerDock::paintHeader(IRenderTarget &t, const std::string &bus, const std::string &mixer, double x, double w, double a) const
    {
        if (w < 1.0) return;
        const double by = bodyTop(), bh = bodyH();
        const double f = foldAmount(bus);
        const auto *b = strip(bus);
        const Live *l = liveOf(bus);
        int n = 0; // the group: the strips on THIS page feeding the bus
        for (const auto &s : mModel.strips)
            if (s.out == bus && s.mixer == mixer) ++n;
        t.save();
        t.clipRect(x, kTabsH, w, height.value() - kTabsH);
        const double hv = mHover.amount(hoverId((int)Part::Fold, bus + ">", -1));
        drawRoundedRect(t, Rect{x, by, w, bh}, 0.0, Paint::filled(fade(lerpColor(palette::muted(), palette::card(), hv), a)));
        t.setStroke(fade(palette::border(), a), 1.0);
        t.beginPath(); t.moveTo(x + w - 0.5, by); t.lineTo(x + w - 0.5, by + bh); t.strokePath();
        const Color col = l ? lerpColor(l->colFrom, l->colTo, l->colT.value()) : palette::secondaryForeground();
        drawRoundedRect(t, Rect{x + 6.5, by + 5.0, w - 13.0, 3.0}, radius::pill(), Paint::filled(fade(col, a)));
        chevron(t, x + kFoldW * 0.5, by + 22.0, 1.0 - f, fade(palette::secondaryForeground(), a));
        const std::string count = std::to_string(n);
        t.setFill(fade(palette::mutedForeground(), a));
        t.drawText(count, x + (kFoldW - t.measureText(count, 10.0, font::mono())) * 0.5, by + 44.0, 10.0, font::mono());
        if (f > 0.01) // folded: it says what it holds
        {
            const double tx = x + kFoldW - 4.0, tw = std::max(0.0, w - kFoldW - 2.0);
            arrowText(t, b ? b->name : bus, tx, by + 22.0, tw, 11.0, font::sansMedium(), fade(palette::foreground(), a * f));
            t.setFill(fade(palette::mutedForeground(), a * f));
            t.drawText(textfit::ellipsize(t, fillIn(trn(n, "{1} strip", "{1} strips"), std::to_string(n)), tw, 9.0, font::sans()), tx, by + 39.0, 9.0, font::sans());
        }
        t.restore();
    }

    void MixerDock::paintMaster(IRenderTarget &t, double a) const
    {
        const Live *l = liveOf("master");
        if (!l || a <= 0.001) return;
        const double x = stripsRight(), w = kMasterW, by = bodyTop(), bh = bodyH();
        const Geo g = geoOf(x, w, by, bh, false);
        t.save();
        t.clipRect(x, kTabsH, w, height.value() - kTabsH);
        drawRoundedRect(t, Rect{x, by, w, bh}, 0.0, Paint::filled(fade(palette::popover(), a)));
        t.setStroke(fade(palette::border(), a), 1.0);
        t.beginPath(); t.moveTo(x + 0.5, by); t.lineTo(x + 0.5, by + bh); t.strokePath();
        const double ids = idsShown();
        drawNameWithId(t, tr("Master"), "master", x + 6.5, by + 21.0, w - 13.0, 11.0, font::sansMedium(), palette::foreground(), ids, a);
        t.setFill(fade(palette::mutedForeground(), a));
        const size_t nd = mModel.masterDevices.size();
        t.drawText(textfit::ellipsize(t, nd ? fillIn(trn((long)nd, "{1} device", "{1} devices"), std::to_string(nd)) : tr("the mix"), w - 13.0, 9.0, font::sans()), x + 6.5, by + 33.0, 9.0,
                   font::sans());
        paintRack(t, "master", mModel.masterDevices, x, w, a, a, palette::secondaryForeground()); // R-FX-5b: its input, its effects
        // R-MIX-20: the mono check — the listener's; lit while on (a master has no pan: its row is free)
        {
            const Rect mr = monoRect();
            const double on = mMono.value(), hv = mHover.amount(hoverId((int)Part::Mono, "master>", -1));
            drawRoundedRect(t, mr, radius::control(), Paint::filled(fade(lerpColor(lerpColor(palette::secondary(), palette::card(), hv), palette::primary(), on), a)));
            t.setFill(fade(lerpColor(palette::secondaryForeground(), palette::primaryForeground(), on), a));
            const std::string mono = textfit::ellipsize(t, tr("Mono"), mr.w - 4.0, 9.0, font::sansMedium());
            t.drawText(mono, mr.x + (mr.w - t.measureText(mono, 9.0, font::sansMedium())) * 0.5, textfit::baseline(mr.y + mr.h * 0.5, 9.0), 9.0, font::sansMedium());
        }
        paintFader(t, g.zone, *l, a);
        paintTag(t, "project.masterGain", Rect{x + 6.5, g.pan.bottom() + 2.0, w - 13.0, 12.0}, a);
        const std::string rd = dbText(faderDb(l->fader.value()));
        t.setFill(fade(lerpColor(palette::secondaryForeground(), palette::primary(), tagAmount("project.masterGain")), a));
        t.drawText(rd, x + (w - t.measureText(rd, 10.0, font::mono())) * 0.5, g.readoutY, 10.0, font::mono());
        // R-METER-1: the integrated loudness, on a chip that opens the Loudness window
        {
            const Rect lr{g.mute.x, g.mute.y, g.solo.right() - g.mute.x, g.mute.h};
            const double hv = mHover.amount(hoverId((int)Part::Loudness, "master>", -1));
            drawRoundedRect(t, lr, radius::control(), Paint::filled(fade(lerpColor(palette::secondary(), palette::card(), hv), a)));
            const double on = mLufsOn.value();
            const double px = 10.0;
            auto centred = [&](const std::string &s, double alpha, const Color &col) {
                if (alpha <= 0.001) return;
                const std::string e = textfit::ellipsize(t, s, lr.w - 8.0, px, font::mono());
                t.setFill(fade(col, a * alpha));
                t.drawText(e, lr.x + (lr.w - t.measureText(e, px, font::mono())) * 0.5, textfit::baseline(lr.y + lr.h * 0.5, px), px, font::mono());
            };
            centred(lufsText(mLufs.value()), on, palette::foreground());
            centred("\xE2\x80\x94 LUFS", 1.0 - on, palette::mutedForeground()); // nothing measured yet
        }
        std::string outs;
        for (const auto &o : mModel.masterOut) outs += (outs.empty() ? "" : ", ") + ::arstro::solaris_ui::shown(labelOf(o));
        // R-DEV-10: fed to one port (as a new song's is), it names the DEVICE this machine plays it on — the strip is
        // narrow, and that is what the user asks of it; several ports are named
        if (mModel.masterOut.size() == 1)
            for (const auto &po : mModel.ports)
                if (po.id == mModel.masterOut[0]) outs = po.device.empty() ? tr("System default") : po.deviceLabel;
        arrowText(t, outs.empty() ? tr("no port") : outs, x + 6.5, g.out.y + g.out.h * 0.5, w - 13.0, 10.0, font::sans(), fade(palette::mutedForeground(), a));
        t.restore();
    }

    void MixerDock::paintPage(IRenderTarget &t, const std::string &key, double alpha) const
    {
        const auto it = mPages.find(key);
        if (it == mPages.end()) return;
        const Page &pg = it->second;
        const bool shown = key == pageKey(mTab) && !onMatrix();
        double cx = -(shown ? mScrollX.value() : pg.sx);
        t.save();
        t.clipRect(0, kTabsH, stripsRight(), height.value() - kTabsH);
        for (const auto &c : pg.cards)
        {
            const double cw = cardWidth(c);
            if (cx + cw > 0.0 && cx < stripsRight() && cw >= 1.0)
            {
                if (c.header) paintHeader(t, c.id, key, cx, cw, alpha);
                else paintCard(t, c.snap, cx, cw, alpha);
                if (!c.header && shown && c.id == mFocusId && mFocusAmt.value() > 0.001) // R-LANE-8: the strip asked for, ringed
                    drawRoundedRect(t, Rect{cx + 1.5, bodyTop() + 1.5, cw - 3.0, bodyH() - 3.0}, radius::control(),
                                    Paint::stroked(fade(palette::primary(), mFocusAmt.value() * alpha), 1.5));
            }
            cx += cw;
        }
        // "+ Strip" (R-UI-16: it read "+ Line", the code's word): after the last card, sliding with the cards as they grow and shrink (R-MIX-13)
        const Rect add = addLineAt(cx, bodyTop());
        if (add.x < stripsRight() && alpha > 0.001)
        {
            const double hv = shown ? mHover.amount(hoverId((int)Part::AddLine, ">", -1)) : 0.0;
            drawRoundedRect(t, add, radius::control(), Paint::stroked(fade(palette::whiteAlpha(0.14 + 0.2 * hv), alpha), 1.0));
            t.setFill(fade(lerpColor(palette::secondaryForeground(), palette::foreground(), hv), alpha));
            const std::string line = textfit::ellipsize(t, tr("+ Strip"), add.w - 6.0, 10.0, font::sans());
            t.drawText(line, add.x + (add.w - t.measureText(line, 10.0, font::sans())) * 0.5, textfit::baseline(add.y + add.h * 0.5, 10.0), 10.0, font::sans());
        }
        if (pg.cards.empty() && alpha > 0.001)
        {
            const double tx = add.right() + space::padX() * 2.0;
            t.setFill(fade(palette::mutedForeground(), alpha));
            t.drawText(textfit::ellipsize(t, tr("No strips on this mixer."), std::max(0.0, stripsRight() - tx - 13.0), 11.0, font::sans()), tx, kTabsH + 34.0, 11.0, font::sans());
            t.setFill(fade(palette::mutedForeground(), 0.75 * alpha));
            t.drawText(textfit::ellipsize(t, tr("\"+ Strip\" adds one here; a strip moved to this mixer shows up too."), std::max(0.0, stripsRight() - tx - 13.0), 10.0,
                                          font::sans()),
                       tx, kTabsH + 52.0, 10.0, font::sans());
        }
        t.restore();
    }

    void MixerDock::paintMatrix(IRenderTarget &t, double a) const
    {
        if (a <= 0.001) return;
        const double W = width.value(), H = height.value();
        const auto &cols = mModel.matrix.columns; // the service's (R-MIX-9): every route has a cell
        const double x0 = kRowHeadW - mMxX.value(), y0 = kTabsH + kColHeadH - mMxY.value();
        // the cells
        t.save();
        t.clipRect(kRowHeadW, kTabsH + kColHeadH, W - kRowHeadW, H - kTabsH - kColHeadH);
        int row = 0;
        for (const auto &mx : mMixers)
        {
            const double sy = y0 + row * kCellH;
            drawRoundedRect(t, Rect{kRowHeadW, sy, W - kRowHeadW, kCellH}, 0.0, Paint::filled(fade(palette::muted(), a)));
            ++row;
            for (const auto &id : mx.strips)
            {
                const auto *s = strip(id);
                const double y = y0 + row * kCellH;
                ++row;
                if (!s || y + kCellH < kTabsH + kColHeadH || y > H) continue;
                for (size_t c = 0; c < cols.size(); ++c)
                {
                    const Rect r{x0 + c * kCellW, y, kCellW, kCellH};
                    if (r.right() < kRowHeadW || r.x > W) continue;
                    const std::string to = cols[c];
                    const bool allowed = std::find(s->targets.begin(), s->targets.end(), to) != s->targets.end();
                    t.setStroke(fade(palette::border(), a), 1.0);
                    t.beginPath(); t.moveTo(r.right() - 0.5, r.y); t.lineTo(r.right() - 0.5, r.bottom()); t.moveTo(r.x, r.bottom() - 0.5); t.lineTo(r.right(), r.bottom() - 0.5); t.strokePath();
                    if (!allowed)
                    {
                        // hatched: routing cannot point backward (R-MIX-4)
                        t.save();
                        t.clipRect(r.x, r.y, r.w - 1.0, r.h - 1.0);
                        t.setStroke(fade(palette::whiteAlpha(0.035), a), 1.0);
                        for (double k = -r.h; k < r.w; k += 6.5) { t.beginPath(); t.moveTo(r.x + k, r.bottom()); t.lineTo(r.x + k + r.h, r.y); t.strokePath(); }
                        t.restore();
                        continue;
                    }
                    const double hv = mHover.amount(hoverId((int)Part::Cell, id + ">" + to, -1));
                    if (hv > 0.001) drawRoundedRect(t, Rect{r.x + 1.0, r.y + 1.0, r.w - 3.0, r.h - 3.0}, radius::control(), Paint::filled(palette::hoverWash(hv * a)));
                    const auto mi = mCells.find("m:" + id + ">" + to), si = mCells.find("s:" + id + ">" + to);
                    const double main = mi == mCells.end() ? 0.0 : mi->second.a.value(), snd = si == mCells.end() ? 0.0 : si->second.a.value();
                    if (main > 0.001) drawCircle(t, r.x + r.w * 0.5, r.y + r.h * 0.5, 3.0 + 1.0 * main, Paint::filled(fade(palette::primary(), a * main)));
                    if (snd > 0.001)
                        for (const auto &sd : s->sends)
                            if (sd.to == to)
                            {
                                // P pre-fader; K a sidechain key (R-MIX-15) — `matrix print`'s "pre" / "key"
                                const std::string txt = num(sd.gain, 1) + (sd.pre ? " P" : "") + (sd.sidechain ? " K" : "");
                                t.setFill(fade(palette::foreground(), a * snd));
                                t.drawText(txt, r.x + (r.w - t.measureText(txt, 10.0, font::mono())) * 0.5, textfit::baseline(r.y + r.h * 0.5, 10.0), 10.0, font::mono());
                            }
                }
            }
        }
        t.restore();
        // the row headers: mixer sections, then strips
        drawRoundedRect(t, Rect{0, kTabsH, kRowHeadW, H - kTabsH}, 0.0, Paint::filled(fade(surface::headerBg(), a)));
        t.save();
        t.clipRect(0, kTabsH + kColHeadH, kRowHeadW, H - kTabsH - kColHeadH);
        row = 0;
        for (const auto &mx : mMixers)
        {
            const double sy = y0 + row * kCellH;
            ++row;
            std::string label = mx.name;
            for (auto &ch : label) ch = (char)std::toupper((unsigned char)ch);
            t.setFill(fade(palette::mutedForeground(), a));
            t.drawText(textfit::ellipsize(t, label, kRowHeadW - 2.0 * space::padX(), 9.0, font::sansSemiBold()), space::padX(),
                       textfit::baseline(sy + kCellH * 0.5, 9.0), 9.0, font::sansSemiBold(), 0.13 * 9.0);
            for (const auto &id : mx.strips)
            {
                const auto *s = strip(id);
                const Live *l = liveOf(id);
                const double y = y0 + row * kCellH;
                ++row;
                if (!s) continue;
                if (l) drawRoundedRect(t, Rect{space::padX(), y + 7.0, 3.0, kCellH - 14.0}, radius::pill(), Paint::filled(fade(lerpColor(l->colFrom, l->colTo, l->colT.value()), a)));
                t.setFill(fade(palette::foreground(), a));
                t.drawText(textfit::ellipsize(t, s->name, kRowHeadW - 2.0 * space::padX() - 8.0, 11.0, font::sans()), space::padX() + 8.0,
                           textfit::baseline(y + kCellH * 0.5, 11.0), 11.0, font::sans());
            }
        }
        t.restore();
        // the column headers
        drawRoundedRect(t, Rect{kRowHeadW, kTabsH, W - kRowHeadW, kColHeadH}, 0.0, Paint::filled(fade(surface::headerBg(), a)));
        t.save();
        t.clipRect(kRowHeadW, kTabsH, W - kRowHeadW, kColHeadH);
        for (size_t c = 0; c < cols.size(); ++c)
        {
            const double x = x0 + c * kCellW;
            if (x + kCellW < kRowHeadW || x > W) continue;
            const std::string label = ::arstro::solaris_ui::shown(labelOf(cols[c]));
            t.setFill(fade(cols[c] == "master" ? palette::foreground() : palette::secondaryForeground(), a));
            t.drawText(textfit::ellipsize(t, label, kCellW - 8.0, 10.0, font::sans()), x + 4.0, kTabsH + kColHeadH - 10.0, 10.0, font::sans());
        }
        t.restore();
        t.setStroke(fade(palette::border(), a), 1.0);
        t.beginPath(); t.moveTo(0, kTabsH + kColHeadH - 0.5); t.lineTo(W, kTabsH + kColHeadH - 0.5); t.strokePath();
        t.beginPath(); t.moveTo(kRowHeadW - 0.5, kTabsH); t.lineTo(kRowHeadW - 0.5, H); t.strokePath();
        mMxY.drawBar(t, W - 5.0, a);
    }

    void MixerDock::onPaint(IRenderTarget &t) const
    {
        const double W = width.value(), H = height.value();
        drawRoundedRect(t, Rect{0, 0, W, H}, 0.0, Paint::filled(surface::stageBg()));
        // the pages: each fades as one layer, so a cross-fade never double-draws a half-visible card
        for (const auto &kv : mPages)
        {
            const double a = kv.second.alpha.value();
            if (a <= 0.001) continue;
            t.pushLayer(a);
            if (kv.first.empty()) paintMatrix(t, 1.0);
            else paintPage(t, kv.first, 1.0);
            t.popLayer();
        }
        const auto mp = mPages.find("");
        const double masterA = 1.0 - (mp == mPages.end() ? 0.0 : mp->second.alpha.value());
        paintMaster(t, masterA);
        // the strips' horizontal bar, only when there is somewhere to scroll (R6)
        if (!onMatrix() && mScrollX.scrollable())
        {
            const double view = stripsRight(), content = mScrollX.contentH();
            const double tw = std::max(24.0, view * view / content), tx = (view - tw) * (mScrollX.value() / mScrollX.maxScroll());
            drawRoundedRect(t, Rect{tx + 2.0, H - 5.0, tw - 4.0, 3.0}, radius::pill(), Paint::filled(palette::whiteAlpha(0.18)));
        }

        // the tab bar
        drawRoundedRect(t, Rect{0, 0, W, kTabsH}, 0.0, Paint::filled(surface::headerBg()));
        t.setStroke(palette::border(), 1.0);
        t.beginPath(); t.moveTo(0, 0.5); t.lineTo(W, 0.5); t.strokePath();
        t.beginPath(); t.moveTo(0, kTabsH - 0.5); t.lineTo(W, kTabsH - 0.5); t.strokePath();
        // R-FAM-5: the tabs switch a page — the current one has a 2 px accent underline (it slides, with mHiX / mHiW), no chip
        if (mHiW.value() > 0.5)
            drawRoundedRect(t, Rect{mHiX.value() + 4.0, kTabsH - 1.0 - kTabUnderline, std::max(0.0, mHiW.value() - 8.0), kTabUnderline}, 0.0, Paint::filled(palette::primary()));
        for (const auto &tb : mTabs)
        {
            const double ia = tb.in.value();
            if (ia <= 0.001) continue;
            const double x = tb.placed ? tb.x.value() : tb.xWant;
            if (tb.key == "+")
            {
                const Rect r{x, 4.0, kTabsH - 8.0, kTabsH - 8.0};
                const double hv = mHover.amount(hoverId((int)Part::AddMixer, "", -1));
                if (hv > 0.001) drawRoundedRect(t, r, radius::hairline(), Paint::filled(palette::hoverWash(hv * ia)));
                const Color c = fade(lerpColor(palette::mutedForeground(), palette::foreground(), hv), ia);
                glyph::line(t, r.x + r.w * 0.5, r.y + 6.0, r.x + r.w * 0.5, r.bottom() - 6.0, c, 1.3);
                glyph::line(t, r.x + 6.0, r.y + r.h * 0.5, r.right() - 6.0, r.y + r.h * 0.5, c, 1.3);
                continue;
            }
            const bool cur = !tb.gone && tb.key == (onMatrix() ? std::string() : pageKey(mTab));
            // measured in the WIDER weight whichever is shown: a tab's place must not depend on which tab is
            // chosen, or choosing one moves its neighbours and retargets the highlight mid-slide
            mTabTextW[tb.label] = t.measureText(::arstro::solaris_ui::shown(tb.label), 10.0, font::sansMedium()); // the words in the language drawn: the last pass's
            int ti = -1;
            for (int k = 0; k < tabCount(); ++k)
                if ((k == (int)mMixers.size() ? std::string() : pageKey(k)) == tb.key) ti = k;
            const double hv = ti >= 0 ? mHover.amount(hoverId((int)Part::Tab, "", ti)) : 0.0;
            t.setFill(fade(cur ? palette::foreground() : lerpColor(palette::mutedForeground(), palette::foreground(), 0.5 * hv), ia));
            t.drawText(::arstro::solaris_ui::shown(tb.label), x + space::padX(), textfit::baseline(kTabsH * 0.5, 10.0), 10.0, cur ? font::sansMedium() : font::sans());
        }
        // the chevron: fold the dock away / bring it back
        {
            const Rect r = toggleRect();
            const double hv = mHover.amount(hoverId((int)Part::ToggleDock, "", -1));
            if (hv > 0.001) drawRoundedRect(t, r, radius::hairline(), Paint::filled(palette::hoverWash(hv)));
            const bool low = H < kTabsH + 40.0; // folded away: it points up
            const Color c = lerpColor(palette::mutedForeground(), palette::foreground(), hv);
            const double cx = r.x + r.w * 0.5, cy = r.y + r.h * 0.5, d = low ? -1.0 : 1.0;
            glyph::line(t, cx - 4.0, cy - 2.0 * d, cx, cy + 2.0 * d, c, 1.3);
            glyph::line(t, cx, cy + 2.0 * d, cx + 4.0, cy - 2.0 * d, c, 1.3);
        }
        if (!onMatrix()) mScrollY.drawBar(t, stripsRight() - 5.0);
    }
}
}
