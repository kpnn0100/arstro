#include "MidiPortsView.h"
#include "../../../interstellar/app/widgets/Glyphs.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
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
        constexpr double kChipH = 22.0;
        std::string q(const std::string &s) { return s.empty() || s.find_first_of(" \t\";") != std::string::npos ? "\"" + s + "\"" : s; }
        std::string key(int n)
        {
            static const char *const names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            n = std::clamp(n, 0, 127);
            return std::string(names[n % 12]) + std::to_string(n / 12 - 1);
        }
        std::string signedNumber(int n) { return n > 0 ? "+" + std::to_string(n) : std::to_string(n); }
        std::string joined(const std::vector<std::string> &v)
        {
            std::string s;
            for (const auto &x : v) s += (s.empty() ? "" : ", ") + x;
            return s;
        }
        std::string now(bool is) { return is ? "  \xC2\xB7 " + say("now") : std::string(); }
        void head(IRenderTarget &t, const char *title, const char *note, double y, double room)
        {
            const std::string h = solaris_strings::upper(tr(title));
            t.setFill(palette::mutedForeground());
            t.drawText(h, 0.0, y, 9.0, font::sansSemiBold(), 0.13 * 9.0);
            size_t n = 0;
            for (char c : h) n += (c & 0xC0) != 0x80;
            const double x = t.measureText(h, 9.0, font::sansSemiBold()) + 0.13 * 9.0 * (double)n + 10.0;
            t.drawText(textfit::ellipsize(t, tr(note), std::max(0.0, room - x), 10.0, font::sans()), x, y, 10.0, font::sans());
        }
    }

    const solaris::MidiRouteModel *MidiPortsView::port(const std::string &name) const
    {
        for (const auto &r : mPorts)
            if (r.m.name == name && !r.leaving) return &r.m;
        return nullptr;
    }

    std::string MidiPortsView::freeName() const
    {
        for (int n = 1;; ++n)
            if (!port("midi" + std::to_string(n))) return "midi" + std::to_string(n);
    }

    void MidiPortsView::bind(const solaris::AppModel &m)
    {
        const auto &ports = m.settings.midiPorts;
        for (auto &d : mDevices)
        {
            d.leaving = true;
            for (const auto &x : m.midiDevices) d.leaving = d.leaving && x.id != d.id;
        }
        for (const auto &x : m.midiDevices)
        {
            DeviceRow *row = nullptr;
            for (auto &d : mDevices)
                if (d.id == x.id) row = &d;
            if (!row) { mDevices.emplace_back(); row = &mDevices.back(); row->id = x.id; }
            row->leaving = false;
            row->listening = x.listening;
            row->name.set(x.name.empty() ? x.id : x.name);
            std::string feeds;
            for (const auto &p : ports)
                for (const auto &f : p.from)
                    if (f == x.id || f == x.name) feeds += (feeds.empty() ? "" : ", ") + p.name;
            row->feeds.set(feeds);
        }
        // a rename keeps its row: the same place, one name gone and one come
        std::vector<PortRow *> standing;
        for (auto &r : mPorts)
            if (!r.leaving) standing.push_back(&r);
        if (standing.size() == ports.size())
            for (size_t i = 0; i < ports.size(); ++i)
                if (standing[i]->m.name != ports[i].name && !port(ports[i].name) &&
                    std::none_of(ports.begin(), ports.end(), [&](const auto &p) { return p.name == standing[i]->m.name; }))
                    standing[i]->m.name = ports[i].name;
        for (auto &r : mPorts) r.leaving = std::none_of(ports.begin(), ports.end(), [&](const auto &p) { return p.name == r.m.name; });
        for (const auto &p : ports)
        {
            PortRow *row = nullptr;
            for (auto &r : mPorts)
                if (r.m.name == p.name && !r.leaving) row = &r;
            if (!row) { mPorts.emplace_back(); row = &mPorts.back(); }
            row->m = p;
            row->name.set(p.name);
            row->from.set(p.from.empty() ? say("Nothing feeds it") : joined(p.from));
            row->transpose.set(signedNumber(p.transpose));
            row->live.set(p.shift ? say("{1} live", signedNumber(p.shift)) : std::string());
            row->range.set(m.midiLearning == p.name ? say("Press the lowest and the highest key\xE2\x80\xA6")
                           : p.low <= 0 && p.high >= 127 ? say("All keys") : key(p.low) + " \xE2\x80\x93 " + key(p.high));
            row->channel.set(p.channel > 0 ? say("Channel {1}", p.channel) : say("Any channel"));
            row->onText.set(p.on ? say("On") : say("Off"));
        }
        mLearning = m.midiLearning;
    }

    void MidiPortsView::advance(double nowMs)
    {
        for (auto &d : mDevices)
        {
            if (!mPlaced) d.amount.to(1.0, 0.0, nowMs);
            else if (!d.amount.placed) d.amount.placed = true; // it grows in from nothing
            d.amount.to(d.leaving ? 0.0 : 1.0, motion::kSelectMs, nowMs);
            d.on.to(d.listening ? 1.0 : 0.0, motion::kSelectMs, nowMs);
            d.named.to(d.feeds.text().empty() ? 0.0 : 1.0, motion::kCrossFadeMs, nowMs);
            d.name.advance(nowMs);
            d.feeds.advance(nowMs);
        }
        mDevices.erase(std::remove_if(mDevices.begin(), mDevices.end(), [](const DeviceRow &d) { return d.leaving && d.amount.value() <= 0.0; }), mDevices.end());
        for (auto &r : mPorts)
        {
            if (!mPlaced) r.amount.to(1.0, 0.0, nowMs);
            else if (!r.amount.placed) r.amount.placed = true;
            r.amount.to(r.leaving ? 0.0 : 1.0, motion::kSelectMs, nowMs);
            r.on.to(r.m.on ? 1.0 : 0.0, motion::kSelectMs, nowMs);
            r.connected.to(r.m.connected ? 1.0 : 0.0, motion::kSelectMs, nowMs);
            r.learning.to(!mLearning.empty() && mLearning == r.m.name ? 1.0 : 0.0, motion::kSelectMs, nowMs);
            // its piano: under the hand the range is the pointer's (no tween); a key lights at once and fades as it is let go
            const bool held = mGrabbed == r.m.name && mMoved;
            const int lo = held ? std::min(mAnchor, mEnd) : r.m.low, hi = held ? std::max(mAnchor, mEnd) : r.m.high;
            for (int p = kFirstKey; p <= kLastKey; ++p)
            {
                auto &k = r.keys[(size_t)(p - kFirstKey)];
                const bool down = std::find(r.m.held.begin(), r.m.held.end(), p) != r.m.held.end();
                k.in.to(p >= lo && p <= hi ? 1.0 : 0.0, held ? 0.0 : motion::kSelectMs, nowMs);
                k.held.to(down ? 1.0 : 0.0, down ? 30.0 : motion::kSelectMs, nowMs);
                const bool named = down || (held && (p == lo || p == hi)) || (!held && mHoverPort == r.m.name && mHoverPitch == p);
                k.named.to(named ? 1.0 : 0.0, held ? 0.0 : named ? 60.0 : motion::kHoverMs, nowMs); // dragged: the end is the pointer's, its name with it
            }
            for (LiveText *l : {&r.name, &r.from, &r.transpose, &r.live, &r.range, &r.channel, &r.onText}) l->advance(nowMs);
        }
        mPorts.erase(std::remove_if(mPorts.begin(), mPorts.end(), [](const PortRow &r) { return r.leaving && r.amount.value() <= 0.0; }), mPorts.end());
        const bool anyDevice = std::any_of(mDevices.begin(), mDevices.end(), [](const DeviceRow &d) { return !d.leaving; });
        const bool anyPort = std::any_of(mPorts.begin(), mPorts.end(), [](const PortRow &r) { return !r.leaving; });
        mNoDevices.to(anyDevice ? 0.0 : 1.0, motion::kSelectMs, nowMs);
        mNoPorts.to(anyPort ? 0.0 : 1.0, motion::kSelectMs, nowMs);
        mPlaced = true;
        mHover.advance(nowMs);
    }

    double MidiPortsView::height() const
    {
        double h = 2.0 * kHeadH + kGap + kDeviceH * (mNoDevices.value() + mNoPorts.value());
        for (const auto &d : mDevices) h += kDeviceH * d.amount.value();
        for (const auto &r : mPorts) h += kPortH * r.amount.value();
        return h;
    }

    double MidiPortsView::portAmount(const std::string &name) const
    {
        for (const auto &r : mPorts)
            if (r.m.name == name) return r.amount.value();
        return 0.0;
    }

    double MidiPortsView::learnAmount(const std::string &name) const
    {
        for (const auto &r : mPorts)
            if (r.m.name == name) return r.learning.value();
        return 0.0;
    }

    Rect MidiPortsView::rectOf(Part part, const std::string &owner) const
    {
        for (const auto &h : mHits)
            if (h.part == part && (owner.empty() || h.owner == owner)) return h.r;
        return Rect{};
    }

    // ── input ───────────────────────────────────────────────────────────────────────────────────

    int MidiPortsView::hoverOf(Part part, const std::string &owner) const
    {
        for (size_t i = 0; i < mDevices.size(); ++i)
            if (part == kNameDevice && mDevices[i].id == owner) return 1 + (int)i;
        for (size_t i = 0; i < mPorts.size(); ++i)
            if (part != kNameDevice && part != kAdd && mPorts[i].m.name == owner) return 64 + (int)i * 16 + (int)part;
        return 0; // Add
    }

    void MidiPortsView::hover(const Point &p, bool inside)
    {
        int id = -1;
        mHoverPort.clear();
        mHoverPitch = -1;
        if (inside)
            for (const auto &h : mHits)
                if (h.r.contains(p))
                {
                    id = hoverOf(h.part, h.owner);
                    if (h.part == kKeys) { mHoverPort = h.owner; mHoverPitch = keyAt(h.r, p); }
                }
        mHover.setHovered(id);
    }

    // ── the piano ───────────────────────────────────────────────────────────────────────────────

    namespace
    {
        bool black(int pitch) { const int n = pitch % 12; return n == 1 || n == 3 || n == 6 || n == 8 || n == 10; }
        int whitesBelow(int pitch) // from A0
        {
            int n = 0;
            for (int p = MidiPortsView::kFirstKey; p < pitch; ++p) n += !black(p);
            return n;
        }
        constexpr int kWhites = 52;
        constexpr double kKeysTop = 74.0, kKeysH = 40.0, kNamesH = 13.0;
    }

    Rect MidiPortsView::keyIn(const Rect &piano, int pitch)
    {
        const double ww = piano.w / kWhites, x = piano.x + whitesBelow(pitch) * ww;
        return black(pitch) ? Rect{x - ww * 0.31, piano.y, ww * 0.62, piano.h * 0.6} : Rect{x, piano.y, ww, piano.h};
    }

    int MidiPortsView::keyAt(const Rect &piano, const Point &at)
    {
        const Point p{std::clamp(at.x, piano.x, piano.right() - 0.01), std::clamp(at.y, piano.y, piano.bottom() - 0.01)};
        int found = kFirstKey;
        for (int k = kFirstKey; k <= kLastKey; ++k)
            if (keyIn(piano, k).contains(p) && (black(k) || !black(found) || !keyIn(piano, found).contains(p))) found = k;
        return found;
    }

    MidiPortsView::PortRow *MidiPortsView::row(const std::string &name)
    {
        for (auto &r : mPorts)
            if (r.m.name == name && !r.leaving) return &r;
        return nullptr;
    }

    Rect MidiPortsView::keyRect(const std::string &name, int pitch) const
    {
        const Rect piano = rectOf(kKeys, name);
        return piano.w > 0.0 && pitch >= kFirstKey && pitch <= kLastKey ? keyIn(piano, pitch) : Rect{};
    }

    double MidiPortsView::keyInRange(const std::string &name, int pitch) const
    {
        for (const auto &r : mPorts)
            if (r.m.name == name && pitch >= kFirstKey && pitch <= kLastKey) return r.keys[(size_t)(pitch - kFirstKey)].in.value();
        return 0.0;
    }

    double MidiPortsView::keyNamed(const std::string &name, int pitch) const
    {
        for (const auto &r : mPorts)
            if (r.m.name == name && pitch >= kFirstKey && pitch <= kLastKey) return r.keys[(size_t)(pitch - kFirstKey)].named.value();
        return 0.0;
    }

    double MidiPortsView::keyHeld(const std::string &name, int pitch) const
    {
        for (const auto &r : mPorts)
            if (r.m.name == name && pitch >= kFirstKey && pitch <= kLastKey) return r.keys[(size_t)(pitch - kFirstKey)].held.value();
        return 0.0;
    }

    bool MidiPortsView::press(const Point &p)
    {
        for (const auto &h : mHits)
            if (h.part == kKeys && h.r.contains(p))
            {
                const PortRow *r = row(h.owner);
                if (!r) return false;
                mGrabbed = h.owner;
                mGrabbedPiano = h.r;
                mGrabAt = p;
                mMoved = false;
                mAnchor = mEnd = keyAt(h.r, p);
                // taken by an end of the range that is there: the other end stays
                const int lo = std::max(r->m.low, kFirstKey), hi = std::min(r->m.high, kLastKey);
                if (lo > hi) return true;
                const double left = keyIn(h.r, lo).x, right = keyIn(h.r, hi).right();
                if (r->m.low > kFirstKey && std::abs(p.x - left) <= 5.0) mAnchor = hi;
                else if (r->m.high < kLastKey && std::abs(p.x - right) <= 5.0) mAnchor = lo;
                return true;
            }
        return false;
    }

    bool MidiPortsView::drag(const Point &p)
    {
        if (mGrabbed.empty()) return false;
        if (std::abs(p.x - mGrabAt.x) > 3.0) mMoved = true;
        mEnd = keyAt(mGrabbedPiano, Point{p.x, mGrabAt.y}); // sideways only: a hand that drifts up or down changes nothing
        return true;
    }

    bool MidiPortsView::release()
    {
        if (mGrabbed.empty()) return false;
        const std::string name = mGrabbed;
        mGrabbed.clear();
        PortRow *r = row(name);
        if (!mMoved || !r) return true;
        // the piano's own ends are open: a longer keyboard's keys pass too
        const int lo = std::min(mAnchor, mEnd), hi = std::max(mAnchor, mEnd);
        r->m.low = lo <= kFirstKey ? 0 : lo;    // it stays where it was let go while the line is on its way
        r->m.high = hi >= kLastKey ? 127 : hi;
        set(name, "--low " + std::to_string(lo <= kFirstKey ? 0 : lo) + " --high " + std::to_string(hi >= kLastKey ? 127 : hi));
        return true;
    }

    bool MidiPortsView::doubleClick(const Point &p)
    {
        for (const auto &h : mHits)
            if (h.part == kKeys && h.r.contains(p)) { set(std::string(h.owner), "--low 0 --high 127"); return true; }
        return false;
    }

    void MidiPortsView::paintKeys(IRenderTarget &t, const PortRow &r, const Rect &piano, double a) const
    {
        const Color wOff = surface::knobCap(), bOff = palette::background();
        auto keyColour = [&](int p) {
            const auto &k = r.keys[(size_t)(p - kFirstKey)];
            const Color base = black(p) ? lerpColor(bOff, machine::keyBottom(), k.in.value()) : lerpColor(wOff, machine::ivoryBottom(), k.in.value());
            // pressed: the accent where it passes, a quieter light where the range stops it
            return lerpColor(base, lerpColor(palette::mutedForeground(), palette::primary(), k.in.value()), k.held.value());
        };
        for (int pass = 0; pass < 2; ++pass) // the white keys, then the black over them
            for (int p = kFirstKey; p <= kLastKey; ++p)
            {
                if (black(p) != (pass == 1)) continue;
                const Rect k = keyIn(piano, p);
                drawRoundedRect(t, Rect{k.x + 0.5, k.y, std::max(1.0, k.w - 1.0), k.h}, radius::hairline(), Paint::filled(faded(keyColour(p), a)));
                if (p % 12 == 0) // each C named at its foot
                {
                    const std::string s = key(p);
                    t.setFill(faded(lerpColor(palette::mutedForeground(), machine::keyBottom(), r.keys[(size_t)(p - kFirstKey)].in.value()), a));
                    t.drawText(s, k.x + (k.w - t.measureText(s, 7.0, font::sans())) * 0.5, k.bottom() - 3.5, 7.0, font::sans());
                }
            }
        // the names of the keys pressed, pointed at, and at the ends being dragged — each over its key, none over another
        double after = -1e9;
        for (int p = kFirstKey; p <= kLastKey; ++p)
        {
            const auto &k = r.keys[(size_t)(p - kFirstKey)];
            const double on = k.named.value();
            if (on <= 0.01) continue;
            const std::string s = key(p);
            const double tw = t.measureText(s, 10.0, font::monoMedium());
            const Rect kr = keyIn(piano, p);
            const double x = std::clamp(kr.x + (kr.w - tw) * 0.5, piano.x, piano.right() - tw);
            if (x < after + 3.0) continue;
            after = x + tw;
            t.setFill(faded(lerpColor(palette::foreground(), palette::primary(), k.held.value() * k.in.value()), a * on));
            t.drawText(s, x, textfit::baseline(piano.y - kNamesH * 0.5 - 1.0, 10.0), 10.0, font::monoMedium());
        }
    }

    void MidiPortsView::set(const std::string &name, const std::string &flags) const
    {
        if (onCommand) onCommand("midi set " + q(name) + " " + flags);
    }

    std::vector<cosmo_v2::ContextMenu::Item> MidiPortsView::sources(const std::string &name, const std::function<void(const std::string &)> &pick) const
    {
        // the devices, then the other named ports — but none this one already feeds, however deep (the service refuses a circle)
        std::vector<cosmo_v2::ContextMenu::Item> items;
        const auto *self = port(name);
        auto has = [&](const std::string &s) { return self && std::find(self->from.begin(), self->from.end(), s) != self->from.end(); };
        for (const auto &d : mDevices)
            if (!d.leaving) items.push_back({d.name.text() + now(has(d.id)), [pick, id = d.id] { pick(id); }});
        std::set<std::string> below = {name};
        for (bool grew = true; grew;)
        {
            grew = false;
            for (const auto &r : mPorts)
                for (const auto &f : r.m.from)
                    if (!r.leaving && below.count(f) && below.insert(r.m.name).second) grew = true;
        }
        for (const auto &r : mPorts)
            if (!r.leaving && !below.count(r.m.name)) items.push_back({r.m.name + now(has(r.m.name)), [pick, n = r.m.name] { pick(n); }});
        return items;
    }

    bool MidiPortsView::click(const Point &p, const Point &world)
    {
        Hit hit{kAdd, std::string(), Rect{}};
        bool found = false;
        for (const auto &h : mHits)
            if (h.r.contains(p)) { hit = h; found = true; }
        if (!found) return false;
        const std::string name = hit.owner;
        const Point under{world.x - p.x + hit.r.x, world.y - p.y + hit.r.bottom() + 2.0};
        if (hit.part == kNameDevice) { if (onCommand) onCommand("midi add " + freeName() + " --from " + q(name)); return true; }
        if (hit.part == kAdd)
        {
            // what feeds it is the first thing it needs: the menu asks, and the line adds it with that
            const std::string n = freeName();
            auto items = sources(std::string(), [this, n](const std::string &from) { if (onCommand) onCommand("midi add " + n + " --from " + q(from)); });
            items.push_back({say("Nothing yet"), [this, n] { if (onCommand) onCommand("midi add " + n); }});
            if (onMenu) onMenu(std::move(items), under);
            return true;
        }
        const auto *r = port(name);
        if (!r) return true;
        switch (hit.part)
        {
        case kName:
            if (onRename) onRename(name, under, [this, name](const std::string &n) { if (!n.empty() && n != name) set(name, "--name " + q(n)); });
            break;
        case kFrom:
        {
            auto items = sources(name, [this, name](const std::string &from) { set(name, "--from " + q(from)); });
            if (!r->from.empty())
            {
                const std::string all = joined(r->from);
                items.push_back({say("One more as well\xE2\x80\xA6"), [this, name, r = r->from, under] {
                                     std::string list;
                                     for (const auto &f : r) list += (list.empty() ? "" : ",") + f;
                                     if (onMenu) onMenu(sources(name, [this, name, list](const std::string &from) { set(name, "--from " + q(list + "," + from)); }), under);
                                 }});
                items.push_back({say("Nothing"), [this, name] { set(name, "--from none"); }});
            }
            if (onMenu) onMenu(std::move(items), under);
            break;
        }
        case kDown: set(name, "--transpose " + std::to_string(r->transpose - 1)); break;
        case kUp: set(name, "--transpose " + std::to_string(r->transpose + 1)); break;
        case kRange:
            if (mLearning == name) { if (onCommand) onCommand("midi learn --cancel"); break; }
            if (onMenu)
                onMenu({{say("Learn from two keys\xE2\x80\xA6"), [this, name] { if (onCommand) onCommand("midi learn " + q(name)); }},
                        {say("All keys"), [this, name] { set(name, "--low 0 --high 127"); }},
                        {say("Lower half (up to B3)"), [this, name] { set(name, "--low 0 --high 59"); }},
                        {say("Upper half (from C4)"), [this, name] { set(name, "--low 60 --high 127"); }}},
                       under);
            break;
        case kChannel:
        {
            std::vector<cosmo_v2::ContextMenu::Item> items = {{say("Any channel") + now(r->channel <= 0), [this, name] { set(name, "--channel any"); }}};
            for (int c = 1; c <= 16; ++c)
                items.push_back({say("Channel {1}", c) + now(r->channel == c), [this, name, c] { set(name, "--channel " + std::to_string(c)); }});
            if (onMenu) onMenu(std::move(items), under);
            break;
        }
        case kOn: set(name, r->on ? "--on off" : "--on on"); break;
        case kRemove: if (onCommand) onCommand("midi remove " + q(name)); break;
        default: break;
        }
        return true;
    }

    // ── paint ───────────────────────────────────────────────────────────────────────────────────

    void MidiPortsView::paint(IRenderTarget &t, double w, double oy) const
    {
        mHits.clear();
        double y = oy;
        head(t, N_("MIDI devices"), N_("what is plugged in now"), y + kHeadH - 8.0, w);
        y += kHeadH;
        auto empty = [&](const char *words, double a) {
            if (a <= 0.001) return;
            t.save();
            t.clipRect(0.0, y, w, kDeviceH * a);
            t.setFill(faded(palette::mutedForeground(), 0.8 * a));
            t.drawText(textfit::ellipsize(t, tr(words), w, 11.0, font::sans()), 0.0, textfit::baseline(y + kDeviceH * 0.5, 11.0), 11.0, font::sans());
            t.restore();
            y += kDeviceH * a;
        };
        auto chip = [&](Part part, const std::string &owner, const Rect &r, const LiveText &text, double lit, double a, const Color &litColour, bool live, double align = 0.5) {
            if (live) mHits.push_back({part, owner, r});
            const double hv = live ? mHover.amount(hoverOf(part, owner)) : 0.0;
            drawChipField(t, r, hv, lit, a, litColour);
            text.draw(t, r.x + 8.0, r.y + r.h * 0.5, r.w - 16.0, 10.5, font::sans(), faded(chipInk(hv, lit), a), align);
        };
        auto dot = [&](double cy, double on, double a) {
            drawRoundedRect(t, Rect{1.0, cy - 3.5, 7.0, 7.0}, radius::pill(), Paint::filled(faded(lerpColor(palette::switchBackground(), palette::success(), on), a)));
        };

        for (const auto &d : mDevices)
        {
            const double a = d.amount.value(), h = kDeviceH * a;
            if (h <= 0.01) continue;
            t.save();
            t.clipRect(0.0, y, w, h);
            const double cy = y + kDeviceH * 0.5, bw = 150.0;
            dot(cy, d.on.value(), a);
            d.name.draw(t, 18.0, cy, w - bw - 34.0, 12.0, font::sans(), faded(palette::foreground(), a));
            const double named = d.named.value();
            // unnamed: the button that names it; named: what it is called
            if (named < 1.0)
            {
                LiveText label;
                const std::string words = say("Name it {1}", freeName());
                const Rect r{w - bw, cy - kChipH * 0.5, bw, kChipH};
                if (!d.leaving && named < 0.5) mHits.push_back({kNameDevice, d.id, r});
                const double hv = mHover.amount(hoverOf(kNameDevice, d.id));
                drawChipField(t, r, hv, 0.0, a * (1.0 - named), palette::primary());
                const std::string s = textfit::ellipsize(t, ::arstro::solaris_ui::shown(words), bw - 16.0, 10.5, font::sans());
                t.setFill(faded(chipInk(hv, 0.0), a * (1.0 - named)));
                t.drawText(s, r.x + (bw - t.measureText(s, 10.5, font::sans())) * 0.5, textfit::baseline(cy, 10.5), 10.5, font::sans());
            }
            if (named > 0.0) d.feeds.draw(t, w - bw, cy, bw, 11.0, font::mono(), faded(palette::secondaryForeground(), a * named), 1.0);
            t.restore();
            y += h;
        }
        empty(N_("No MIDI device \xE2\x80\x94 plug a keyboard in and it shows here."), mNoDevices.value());

        y += kGap;
        head(t, N_("MIDI ports"), N_("your own names \xE2\x80\x94 a song and a macro use these, whatever hardware is behind"), y + kHeadH - 8.0, w - 92.0);
        {
            const Rect r{w - 80.0, y + kHeadH - 22.0, 80.0, 20.0};
            mHits.push_back({kAdd, std::string(), r});
            const double hv = mHover.amount(0);
            drawChipField(t, r, hv, 0.0, 1.0, palette::primary());
            const std::string s = textfit::ellipsize(t, tr("+ Port"), r.w - 8.0, 10.5, font::sans());
            t.setFill(chipInk(hv, 0.0));
            t.drawText(s, r.x + (r.w - t.measureText(s, 10.5, font::sans())) * 0.5, textfit::baseline(r.y + r.h * 0.5, 10.5), 10.5, font::sans());
        }
        y += kHeadH;
        for (size_t i = 0; i < mPorts.size(); ++i)
        {
            const PortRow &r = mPorts[i];
            const double a = r.amount.value(), h = kPortH * a;
            if (h <= 0.01) continue;
            t.save();
            t.clipRect(0.0, y, w, h);
            const bool live = !r.leaving;
            const std::string &n = r.m.name;
            const double on = 0.45 + 0.55 * r.on.value(), c1 = y + 19.0, c2 = y + 45.0;
            // line one: its name, what feeds it, on, gone
            dot(c1, r.connected.value() * r.on.value(), a);
            const Rect nameR{14.0, c1 - kChipH * 0.5, 118.0, kChipH};
            if (live) mHits.push_back({kName, n, nameR});
            const double nhv = live ? mHover.amount(hoverOf(kName, n)) : 0.0;
            if (nhv > 0.001) drawRoundedRect(t, nameR, radius::control(), Paint::filled(faded(palette::hoverWash(nhv), a)));
            r.name.draw(t, 18.0, c1, nameR.w - 8.0, 12.5, font::sansMedium(), faded(palette::foreground(), a * on));
            const Rect rm{w - 20.0, c1 - 9.0, 18.0, 18.0}, onR{rm.x - 8.0 - 48.0, c1 - kChipH * 0.5, 48.0, kChipH};
            const double fx = nameR.right() + 8.0;
            const Rect from{fx, c1 - kChipH * 0.5, std::max(40.0, onR.x - 8.0 - fx), kChipH};
            chip(kFrom, n, from, r.from, 0.0, a * on, palette::primary(), live, 0.0);
            glyph::caretDown(t, Rect{from.right() - 18.0, c1 - 4.0, 10.0, 8.0}, faded(palette::mutedForeground(), a * on), 1.2);
            chip(kOn, n, onR, r.onText, r.on.value(), a, palette::primary(), live);
            if (live) mHits.push_back({kRemove, n, rm});
            const double xhv = live ? mHover.amount(hoverOf(kRemove, n)) : 0.0;
            if (xhv > 0.001) drawRoundedRect(t, rm, radius::control(), Paint::filled(faded(palette::hoverWash(xhv), a)));
            const Color xc = faded(lerpColor(palette::mutedForeground(), palette::destructive(), xhv), a);
            glyph::line(t, rm.x + 5.5, rm.y + 5.5, rm.right() - 5.5, rm.bottom() - 5.5, xc, 1.3);
            glyph::line(t, rm.right() - 5.5, rm.y + 5.5, rm.x + 5.5, rm.bottom() - 5.5, xc, 1.3);
            // line two: its filter — transpose, the keys it takes, the channel
            t.setFill(faded(palette::mutedForeground(), a * on));
            t.drawText(textfit::ellipsize(t, tr("Transpose"), 74.0, 10.5, font::sans()), 18.0, textfit::baseline(c2, 10.5), 10.5, font::sans());
            const Rect dn{96.0, c2 - kChipH * 0.5, 24.0, kChipH}, up{dn.right() + 36.0, dn.y, 24.0, kChipH};
            static const LiveText none;
            chip(kDown, n, dn, none, 0.0, a * on, palette::primary(), live);
            chip(kUp, n, up, none, 0.0, a * on, palette::primary(), live);
            glyph::minus(t, Rect{dn.x + 7.0, c2 - 5.0, 10.0, 10.0}, faded(palette::foreground(), a * on), 1.3);
            glyph::plus(t, Rect{up.x + 7.0, c2 - 5.0, 10.0, 10.0}, faded(palette::foreground(), a * on), 1.3);
            r.transpose.draw(t, dn.right() + 2.0, c2, 32.0, 11.0, font::mono(), faded(palette::foreground(), a * on), 0.5);
            r.live.draw(t, up.right() + 6.0, c2, 56.0, 10.0, font::sans(), faded(palette::primary(), a * on));
            const double rx = up.right() + 64.0, room = w - rx, chW = std::min(104.0, room * 0.35);
            chip(kRange, n, Rect{rx, c2 - kChipH * 0.5, std::max(30.0, room - chW - 8.0), kChipH}, r.range, r.learning.value(), a * on, palette::primary(), live);
            chip(kChannel, n, Rect{w - chW, c2 - kChipH * 0.5, chW, kChipH}, r.channel, 0.0, a * on, palette::primary(), live);
            // line three: the piano — the keys it takes, the ones pressed now
            const Rect piano{0.0, y + kKeysTop, w, kKeysH};
            if (live) mHits.push_back({kKeys, n, piano});
            paintKeys(t, r, piano, a * on);
            t.setStroke(faded(palette::border(), a), 1.0);
            t.beginPath(); t.moveTo(0.0, y + h - 0.5); t.lineTo(w, y + h - 0.5); t.strokePath();
            t.restore();
            y += h;
        }
        empty(N_("None yet \xE2\x80\x94 name a device above, or + Port."), mNoPorts.value());
    }
}
}
