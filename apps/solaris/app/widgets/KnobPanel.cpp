#include "KnobPanel.h"
#include "ParamFormat.h"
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
        constexpr double kChipH = 22.0, kR = 21.0, kPi = 3.14159265358979323846;
        constexpr double kArc0 = 0.75 * kPi, kArcSpan = 1.5 * kPi; // from seven o'clock round to five
        constexpr double kDialTravel = 170.0;                       // pixels a hand moves for the whole turn
        constexpr double kSendMs = 33.0;

        std::string quoted(const std::string &s)
        {
            std::string out = "\"";
            for (char c : s)
            {
                if (c == '"' || c == '\\') out += '\\';
                out += c;
            }
            return out + "\"";
        }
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
    }

    double KnobPanel::Row::height() const
    {
        double links_ = 0.0;
        for (const auto &l : links) links_ += l.amount.value() * kLineH;
        return std::max(88.0, kTopH + links_ + kFootH);
    }

    const solaris::ParamModel *KnobPanel::param(const std::string &address) const
    {
        const auto dot = address.find('.');
        const std::string id = address.substr(0, dot), field = dot == std::string::npos ? std::string() : address.substr(dot + 1);
        const auto in = [&](const std::vector<solaris::DeviceModel> &ds) -> const solaris::ParamModel * {
            for (const auto &d : ds)
                if (d.id == id)
                    for (const auto &p : d.params)
                        if (p.name == field) return &p;
            return nullptr;
        };
        for (const auto &s : mModel.strips)
            if (const auto *p = in(s.devices)) return p;
        return in(mModel.masterDevices);
    }

    std::string KnobPanel::valueText(const std::string &address, double v) const
    {
        if (const auto *p = param(address)) return formatValue(*p, v);
        if (address.rfind("kn_", 0) == 0) return number(v * 100.0, 0) + " %";
        if (address.size() > 4 && address.compare(address.size() - 4, 4, ".pan") == 0) return number(v, 2);
        return v <= -119.95 ? "-inf dB" : number(v, 1) + " dB";
    }

    double KnobPanel::liveOf(const std::string &address, double own) const
    {
        for (const auto &b : mModel.bindings)
            if (b.address == address) return b.live;
        return own;
    }

    void KnobPanel::bind(const solaris::AppModel &m)
    {
        mModel = m;
        for (auto &r : mRows) r.leaving = true;
        for (const auto &x : m.knobs)
        {
            Row *row = nullptr;
            for (auto &r : mRows)
                if (r.m.id == x.id) row = &r;
            if (!row) { mRows.emplace_back(); row = &mRows.back(); }
            row->leaving = false;
            row->m = x;
            row->name.set(x.name);
            row->control.set(m.knobLearning == x.id ? say("Move a MIDI control\xE2\x80\xA6") : x.control.empty() ? say("Link to MIDI") : x.control);
            row->note.set(!x.problem.empty() ? x.problem : !x.formula.empty() ? fillIn(tr("driven by {1}"), bindingText(x.formula)) : x.destinations.empty() ? say("moves nothing yet") : std::string());
            for (auto &l : row->links) l.leaving = true;
            for (const auto &d : x.destinations)
            {
                Link *link = nullptr;
                for (auto &l : row->links)
                    if (l.m.address == d.address) link = &l;
                if (!link) { row->links.emplace_back(); link = &row->links.back(); }
                link->leaving = false;
                link->m = d;
                link->name.set(d.owner + "  \xC2\xB7  " + d.label);
                link->from.set(d.curve.empty() ? bindingText(d.formula, 22) : valueText(d.address, d.from));
                link->to.set(d.curve.empty() ? std::string() : valueText(d.address, d.to));
            }
        }
    }

    void KnobPanel::flush(double nowMs, bool now)
    {
        if (!mUnsent || mHeld.empty() || (!now && nowMs - mSentMs < kSendMs)) return;
        mUnsent = false;
        mSentMs = nowMs;
        send("set " + mHeld + ".value=" + storeText(mHeldAt, false));
    }

    void KnobPanel::advance(double nowMs)
    {
        flush(nowMs, false); // before the rows are walked: the line rebinds them
        double content = 0.0;
        for (auto &r : mRows)
        {
            if (!mPlaced) r.amount.to(1.0, 0.0, nowMs);
            else r.amount.placed = true; // one that comes later grows in from nothing
            r.amount.to(r.leaving ? 0.0 : 1.0, motion::kSelectMs, nowMs);
            if (r.m.id == mHeld) r.turn.to(mHeldAt, 0.0, nowMs);
            else r.turn.to(liveOf(r.m.id + ".value", r.m.value), motion::kCatchUpMs, nowMs);
            r.learning.to(!r.leaving && mModel.knobLearning == r.m.id ? 1.0 : 0.0, motion::kSelectMs, nowMs);
            for (LiveText *l : {&r.name, &r.control, &r.note}) l->advance(nowMs);
            for (auto &l : r.links)
            {
                if (!mPlaced) l.amount.to(1.0, 0.0, nowMs);
                else l.amount.placed = true;
                l.amount.to(l.leaving ? 0.0 : 1.0, motion::kSelectMs, nowMs);
                l.now.to(liveOf(l.m.address, l.m.from), motion::kCatchUpMs, nowMs);
                for (LiveText *x : {&l.name, &l.from, &l.to}) x->advance(nowMs);
            }
            r.links.erase(std::remove_if(r.links.begin(), r.links.end(), [](const Link &l) { return l.leaving && l.amount.value() <= 0.0; }), r.links.end());
            content += r.height() * r.amount.value();
        }
        mRows.erase(std::remove_if(mRows.begin(), mRows.end(), [](const Row &r) { return r.leaving && r.amount.value() <= 0.0; }), mRows.end());
        mEmpty.to(mModel.knobs.empty() ? 1.0 : 0.0, motion::kSelectMs, nowMs);
        mPlaced = true;
        mScroll.setExtent(kHeaderH, height.value() - kHeaderH - 12.0, content);
        mScroll.advance(nowMs);
        mHover.advance(nowMs);
    }

    Rect KnobPanel::rectOf(Part part, const std::string &knob, const std::string &address) const
    {
        for (const auto &h : mHits)
            if (h.part == part && (knob.empty() || h.knob == knob) && (address.empty() || h.address == address)) return h.r;
        return Rect{};
    }
    double KnobPanel::turned(const std::string &id) const
    {
        for (const auto &r : mRows) if (r.m.id == id) return r.turn.value();
        return 0.0;
    }
    double KnobPanel::rowAmount(const std::string &id) const
    {
        for (const auto &r : mRows) if (r.m.id == id) return r.amount.value();
        return 0.0;
    }
    double KnobPanel::learning(const std::string &id) const
    {
        for (const auto &r : mRows) if (r.m.id == id) return r.learning.value();
        return 0.0;
    }
    double KnobPanel::linkAmount(const std::string &id, const std::string &address) const
    {
        for (const auto &r : mRows)
            if (r.m.id == id)
                for (const auto &l : r.links) if (l.m.address == address) return l.amount.value();
        return 0.0;
    }

    // ── input ───────────────────────────────────────────────────────────────────────────────────

    const KnobPanel::Hit *KnobPanel::hitAt(const Point &p) const
    {
        for (const auto &h : mHits)
            if (h.r.contains(p) && (h.part == kAdd || p.y >= kHeaderH)) return &h;
        return nullptr;
    }

    int KnobPanel::hoverOf(const Hit &h) const
    {
        if (h.part == kAdd) return 0;
        for (size_t i = 0; i < mRows.size(); ++i)
        {
            if (mRows[i].m.id != h.knob) continue;
            const int base = 1 + (int)i * 512;
            if (h.address.empty()) return base + (int)h.part;
            for (size_t k = 0; k < mRows[i].links.size() && k < 120; ++k)
                if (mRows[i].links[k].m.address == h.address) return base + 16 + (int)k * 4 + ((int)h.part - (int)kFrom);
        }
        return -1;
    }

    void KnobPanel::openDestinations(const std::string &knob, const Point &world) const
    {
        if (!onMenu) return;
        const auto sub = [this, world](Items list) { return [this, world, list] { if (onMenu) onMenu(list, world); }; };
        const auto item = [this, knob](const std::string &label, const std::string &address, const std::string &formula) {
            cosmo_v2::ContextMenu::Item i{label, [this, knob, address] { send("knob link " + knob + " " + address); }};
            const std::string by = knobOf(formula);
            i.enabled = formula.empty() || (!by.empty() && by != knob); // one an automation drives is not taken from it
            return i;
        };
        const auto devices = [&](Items &out, const std::vector<solaris::DeviceModel> &ds) {
            for (const auto &d : ds)
            {
                Items groups, flat;
                std::vector<std::string> done;
                const auto labelOf = [&](const solaris::ParamModel &p) {
                    for (const auto &l : d.labels) if (l.first == p.name) return l.second;
                    return p.label;
                };
                for (const auto &p : d.params)
                    if (p.choices.empty()) flat.push_back(item(labelOf(p), d.id + "." + p.name, p.formula));
                if (flat.empty()) continue;
                if (flat.size() > 16 && d.groups.size() > 1)
                {
                    for (const auto &g : d.groups)
                    {
                        Items own;
                        for (const auto &p : d.params)
                        {
                            const auto dot = p.name.rfind('.');
                            if (p.choices.empty() && (dot == std::string::npos ? std::string() : p.name.substr(0, dot)) == g.prefix) own.push_back(item(labelOf(p), d.id + "." + p.name, p.formula));
                        }
                        if (!own.empty()) groups.push_back({(g.label.empty() ? d.label : g.label) + "\xE2\x80\xA6", sub(own)});
                    }
                }
                out.push_back({d.label + "\xE2\x80\xA6", sub(groups.empty() ? flat : groups)});
            }
        };
        Items items;
        for (const auto &s : mModel.strips)
        {
            if (s.kind == "vca") continue;
            Items own;
            devices(own, s.devices);
            own.push_back(item(say("Volume"), s.id + ".gain", s.gainFormula));
            own.push_back(item(say("Pan"), s.id + ".pan", s.panFormula));
            for (const auto &sd : s.sends)
            {
                std::string to = sd.to;
                for (const auto &o : mModel.strips) if (o.id == sd.to) to = o.name;
                own.push_back(item(say("Send to {1}", to), sd.id + ".gain", sd.gainFormula));
            }
            items.push_back({s.name + "\xE2\x80\xA6", sub(own)});
        }
        Items master;
        devices(master, mModel.masterDevices);
        master.push_back(item(say("Volume"), "project.masterGain", mModel.masterGainFormula));
        items.push_back({say("Master") + "\xE2\x80\xA6", sub(master)});
        onMenu(std::move(items), world);
    }

    void KnobPanel::editEnd(const Hit &h, const Point &world) const
    {
        for (const auto &k : mModel.knobs)
            for (const auto &d : k.destinations)
            {
                if (k.id != h.knob || d.address != h.address || !onRename) continue;
                if (d.curve.empty()) // a formula of the user's own: it is typed as one
                {
                    onRename(d.formula, world, [this, a = d.address](const std::string &s) { if (!s.empty()) send("set " + a + "=" + quoted(s[0] == '=' ? s : "=" + s)); });
                    return;
                }
                const std::string flag = h.part == kFrom ? "from" : "to";
                onRename(storeText(h.part == kFrom ? d.from : d.to, false), world, [this, id = k.id, a = d.address, flag](const std::string &s) {
                    if (!s.empty()) send("knob link " + id + " " + a + " --" + flag + " " + quoted(s));
                });
                return;
            }
    }

    void KnobPanel::openDial(const std::string &id, const Point &world) const
    {
        for (const auto &k : mModel.knobs)
        {
            if (k.id != id || !onMenu) continue;
            ParamTarget p;
            p.address = id + ".value";
            p.formula = k.formula;
            p.value = valueText(p.address, liveOf(p.address, k.value));
            p.learn = false; // its control is the song's (the chip), not this machine's
            PropertyHooks h;
            h.command = [this](const std::string &l) { return send(l); };
            h.rename = [this](const std::string &c, Point at, std::function<void(const std::string &)> done) { if (onRename) onRename(c, at, std::move(done)); };
            h.copy = [this](const std::string &t) { if (onCopy) onCopy(t); };
            Items items = paramMenuItems(p, h, world);
            if (k.cc >= 0) items.insert(items.begin(), {say("Forget its MIDI control"), [this, id] { send("knob set " + id + " --cc none"); }});
            onMenu(std::move(items), world);
        }
    }

    bool KnobPanel::handleGesture(const Gesture &g, const Point &local)
    {
        const Hit *found = hitAt(local);
        switch (g.type)
        {
        case Gesture::Type::Move:
            mHover.setHovered(found ? hoverOf(*found) : -1);
            return true;
        case Gesture::Type::Scroll:
            mScroll.scrollBy(g.delta.y);
            return true;
        case Gesture::Type::Down:
            mHeld.clear();
            if (found && found->part == kDial && g.button == PointerButton::Left)
                for (const auto &k : mModel.knobs)
                    if (k.id == found->knob && k.formula.empty())
                    {
                        mHeld = k.id;
                        mHeldAt = mHeldFrom = k.value;
                        mHeldY = local.y;
                    }
            return true;
        case Gesture::Type::DragStart:
        case Gesture::Type::Drag:
            if (!mHeld.empty())
            {
                const double to = std::clamp(mHeldFrom + (mHeldY - local.y) / kDialTravel, 0.0, 1.0);
                if (to != mHeldAt) { mHeldAt = to; mUnsent = true; }
            }
            return true;
        case Gesture::Type::Up:
        case Gesture::Type::Drop:
            flush(0.0, true); // where the hand let go, whatever was sent on the way
            mHeld.clear();
            return true;
        case Gesture::Type::RightClick:
            if (found && found->part == kDial) openDial(found->knob, g.pos);
            return true;
        case Gesture::Type::Click:
        {
            if (!found) return true;
            const Hit h = *found;
            const Point world{g.pos.x - local.x + h.r.x, g.pos.y - local.y + h.r.bottom() + 2.0};
            switch (h.part)
            {
            case kAdd:
                send("knob add --learn"); // made, and at once waiting for its control: ONE line
                mScroll.reveal(1e9, 0.0);
                break;
            case kName:
                for (const auto &k : mModel.knobs)
                    if (k.id == h.knob && onRename)
                        onRename(k.name, world, [this, id = k.id, was = k.name](const std::string &n) { if (!n.empty() && n != was) send("knob set " + id + " --name " + quoted(n)); });
                break;
            case kControl: send(mModel.knobLearning == h.knob ? std::string("knob learn --cancel") : "knob learn " + h.knob); break;
            case kRemove: send("knob delete " + h.knob + " --unbind"); break;
            case kLinkTo: openDestinations(h.knob, world); break;
            case kFrom: case kTo: editEnd(h, world); break;
            case kUnlink: send("knob unlink " + h.knob + " " + h.address); break;
            default: break;
            }
            return true;
        }
        default:
            return true;
        }
    }

    // ── paint ───────────────────────────────────────────────────────────────────────────────────

    void KnobPanel::onPaint(IRenderTarget &t) const
    {
        const double W = width.value(), H = height.value(), pad = space::padX();
        mHits.clear();
        const auto hit = [&](Part part, const std::string &knob, const std::string &address, const Rect &r, bool live) {
            if (!live) return 0.0;
            mHits.push_back({part, knob, address, r});
            return mHover.amount(hoverOf(mHits.back()));
        };
        const auto chip = [&](const Rect &r, const std::string *words, const LiveText *text, double hv, double lit, double a, const char *family) {
            drawChipField(t, r, hv, lit, a, palette::primary());
            if (text) text->draw(t, r.x + 6.0, r.y + r.h * 0.5, r.w - 12.0, 10.5, family, faded(chipInk(hv, lit), a), 0.5);
            else if (words)
            {
                const std::string s = textfit::ellipsize(t, *words, r.w - 10.0, 10.5, family);
                t.setFill(faded(chipInk(hv, lit), a));
                t.drawText(s, r.x + (r.w - t.measureText(s, 10.5, family)) * 0.5, textfit::baseline(r.y + r.h * 0.5, 10.5), 10.5, family);
            }
        };
        const auto cross = [&](const Rect &r, double hv, double a) {
            if (hv > 0.001) drawRoundedRect(t, r, radius::control(), Paint::filled(faded(palette::hoverWash(hv), a)));
            const Color c = faded(lerpColor(palette::mutedForeground(), palette::destructive(), hv), a);
            glyph::line(t, r.x + 5.5, r.y + 5.5, r.right() - 5.5, r.bottom() - 5.5, c, 1.3);
            glyph::line(t, r.right() - 5.5, r.y + 5.5, r.x + 5.5, r.bottom() - 5.5, c, 1.3);
        };
        const std::string plus = tr("+ Knob"), more = tr("+ Destination\xE2\x80\xA6");
        const Rect add{W - pad - 88.0, (kHeaderH - kChipH) * 0.5, 88.0, kChipH};
        chip(add, &plus, nullptr, hit(kAdd, "", "", add, true), 0.0, 1.0, font::sans());
        t.setFill(palette::mutedForeground());
        t.drawText(textfit::ellipsize(t, tr("One knob moves every number linked to it, here or from your MIDI keyboard."), W - 3.0 * pad - 88.0, 10.0, font::sans()), pad,
                   textfit::baseline(kHeaderH * 0.5, 10.0), 10.0, font::sans());
        t.setStroke(palette::border(), 1.0);
        t.beginPath(); t.moveTo(0, kHeaderH - 0.5); t.lineTo(W, kHeaderH - 0.5); t.strokePath();

        t.save();
        t.clipRect(0.0, kHeaderH, W, std::max(0.0, H - kHeaderH));
        if (mEmpty.value() > 0.001)
        {
            const char *lines[] = {N_("No macro knob yet."), N_("+ Knob, move the MIDI control that will turn it \xE2\x80\x94 or right-click any parameter \xE2\x80\xBA Macro Knob\xE2\x80\xA6")};
            for (int i = 0; i < 2; ++i)
            {
                t.setFill(faded(i ? palette::mutedForeground() : palette::foreground(), mEmpty.value()));
                const std::string s = textfit::ellipsize(t, tr(lines[i]), W - 2.0 * pad, i ? 10.5 : 12.0, font::sans());
                t.drawText(s, (W - t.measureText(s, i ? 10.5 : 12.0, font::sans())) * 0.5, kHeaderH + 54.0 + i * 20.0, i ? 10.5 : 12.0, font::sans());
            }
        }
        double y = kHeaderH - mScroll.value();
        for (const auto &r : mRows)
        {
            const double a = r.amount.value(), full = r.height(), h = full * a;
            if (h <= 0.01) continue;
            if (y + h < kHeaderH || y > H) { y += h; continue; }
            t.save();
            t.clipRect(0.0, y, W, h);
            const bool live = !r.leaving;
            const std::string &id = r.m.id;
            // the dial: its arc from the bottom, its cap and pointer, its place in words
            const double cx = pad + 26.0, cy = y + 34.0, turn = std::clamp(r.turn.value(), 0.0, 1.0);
            const Rect dial{cx - 26.0, cy - 26.0, 52.0, 66.0};
            const double hv = std::max(hit(kDial, id, "", dial, live), id == mHeld ? 1.0 : 0.0);
            const Color lit = r.m.formula.empty() ? palette::primary() : palette::primaryAlpha(0.55); // driven: no hand turns it
            arc(t, cx, cy, kR, kArc0, kArc0 + kArcSpan, faded(surface::knobTrack(), a), 3.0);
            arc(t, cx, cy, kR, kArc0, kArc0 + kArcSpan * turn, faded(lit, a), 3.0);
            drawCircle(t, cx, cy, kR - 5.0, Paint::filledStroked(faded(lerpColor(surface::knobCap(), palette::foreground(), 0.10 * hv), a), faded(palette::border(), a), 1.0));
            const double ang = kArc0 + kArcSpan * turn;
            glyph::line(t, cx + 5.0 * std::cos(ang), cy + 5.0 * std::sin(ang), cx + (kR - 7.0) * std::cos(ang), cy + (kR - 7.0) * std::sin(ang), faded(palette::foreground(), a), 1.8);
            const std::string pct = number(turn * 100.0, 0) + " %";
            t.setFill(faded(palette::foreground(), a));
            t.drawText(pct, cx - t.measureText(pct, 10.5, font::mono()) * 0.5, y + 73.0, 10.5, font::mono());

            const double x0 = pad + 64.0, c1 = y + 20.0;
            const Rect rm{W - pad - 18.0, c1 - 9.0, 18.0, 18.0};
            const double cw = std::clamp((W - x0) * 0.32, 70.0, 170.0);
            const Rect ctl{rm.x - 8.0 - cw, c1 - kChipH * 0.5, cw, kChipH}, name{x0, ctl.y, std::max(20.0, ctl.x - 8.0 - x0), kChipH};
            const double nhv = hit(kName, id, "", name, live);
            if (nhv > 0.001) drawRoundedRect(t, name, radius::control(), Paint::filled(faded(palette::hoverWash(nhv), a)));
            r.name.draw(t, name.x + 4.0, c1, name.w - 8.0, 12.5, font::sansMedium(), faded(palette::foreground(), a));
            chip(ctl, nullptr, &r.control, hit(kControl, id, "", ctl, live), r.learning.value(), a, font::sans());
            cross(rm, hit(kRemove, id, "", rm, live), a);

            // what it moves
            double ly = y + kTopH;
            const double vw = 62.0;
            for (const auto &l : r.links)
            {
                const double la = l.amount.value() * a, lh = kLineH * l.amount.value();
                if (lh <= 0.01) continue;
                t.save();
                t.clipRect(0.0, ly, W, lh);
                const double c = ly + kLineH * 0.5;
                const bool on = live && !l.leaving;
                const Rect un{W - pad - 18.0, c - 9.0, 18.0, 18.0};
                const double nowX = un.x - 8.0 - vw;
                const Rect to{nowX - 10.0 - vw, c - 10.0, vw, 20.0}, from{to.x - 18.0 - vw, c - 10.0, vw, 20.0};
                l.name.draw(t, x0 + 4.0, c, from.x - 8.0 - x0 - 4.0, 11.0, font::sans(), faded(palette::secondaryForeground(), la));
                if (l.m.curve.empty())
                {
                    const Rect whole{from.x, from.y, to.right() - from.x, from.h};
                    chip(whole, nullptr, &l.from, hit(kFrom, id, l.m.address, whole, on), 0.0, la, font::mono());
                }
                else
                {
                    chip(from, nullptr, &l.from, hit(kFrom, id, l.m.address, from, on), 0.0, la, font::mono());
                    chip(to, nullptr, &l.to, hit(kTo, id, l.m.address, to, on), 0.0, la, font::mono());
                    const Color ac = faded(palette::mutedForeground(), la);
                    glyph::line(t, from.right() + 4.0, c, to.x - 4.0, c, ac, 1.2);
                    glyph::line(t, to.x - 7.5, c - 3.0, to.x - 4.0, c, ac, 1.2);
                    glyph::line(t, to.x - 7.5, c + 3.0, to.x - 4.0, c, ac, 1.2);
                }
                const std::string now = textfit::ellipsize(t, valueText(l.m.address, l.now.value()), vw, 10.5, font::mono());
                t.setFill(faded(palette::primary(), la));
                t.drawText(now, nowX + vw - t.measureText(now, 10.5, font::mono()), textfit::baseline(c, 10.5), 10.5, font::mono());
                cross(un, hit(kUnlink, id, l.m.address, un, on), la);
                t.restore();
                ly += lh;
            }
            const double cf = ly + 14.0;
            const Rect dst{x0 + 4.0, cf - kChipH * 0.5, 104.0, kChipH};
            chip(dst, &more, nullptr, hit(kLinkTo, id, "", dst, live), 0.0, a, font::sans());
            r.note.draw(t, dst.right() + 10.0, cf, W - pad - dst.right() - 10.0, 10.0, font::sans(),
                        faded(r.m.problem.empty() ? palette::mutedForeground() : palette::destructive(), a));
            t.setStroke(faded(palette::border(), a), 1.0);
            t.beginPath(); t.moveTo(0.0, y + h - 0.5); t.lineTo(W, y + h - 0.5); t.strokePath();
            t.restore();
            y += h;
        }
        mScroll.drawBar(t, W - 2.0);
        t.restore();
    }
}
}
