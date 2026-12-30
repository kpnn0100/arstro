#include "MacroPanel.h"
#include "ParamFormat.h"
#include "../../../interstellar/app/widgets/Glyphs.h"
#include <algorithm>
#include <cstdlib>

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
        /** A value as the grammar takes it inside a line: quoted, its quotes and backslashes escaped. */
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
        std::vector<std::string> split(const std::string &s, char by)
        {
            // outside quotes, the quotes taken off
            std::vector<std::string> out(1);
            bool in = false;
            for (size_t i = 0; i < s.size(); ++i)
            {
                if (s[i] == '\\' && in && i + 1 < s.size()) { out.back() += s[++i]; continue; }
                if (s[i] == '"') { in = !in; if (by == ';') out.back() += '"'; continue; }
                if (!in && (s[i] == by || (by == ';' && s[i] == '\n'))) out.emplace_back();
                else out.back() += s[i];
            }
            for (auto &x : out)
            {
                const auto a = x.find_first_not_of(' ');
                x = a == std::string::npos ? std::string() : x.substr(a, x.find_last_not_of(' ') - a + 1);
            }
            out.erase(std::remove(out.begin(), out.end(), std::string()), out.end());
            return out;
        }
    }

    const solaris::MacroModel *MacroPanel::macro(const std::string &id) const
    {
        for (const auto &m : mModel.macros)
            if (m.id == id) return &m;
        return nullptr;
    }

    std::vector<std::string> macroItems(const std::vector<solaris::StripModel> &strips, const std::vector<solaris::SceneModel> &scenes, const std::string &script, bool brief)
    {
        const auto stripName = [&](const std::string &id) {
            for (const auto &s : strips)
                if (s.id == id) return s.name;
            return id;
        };
        // each line as a person would say it; one this does not know is shown as it is written
        std::vector<std::string> out;
        auto put = [&](const std::string &s) { out.push_back(s); };
        for (const auto &line : split(script, ';'))
        {
            const auto w = split(line, ' ');
            if (w.size() > 1 && w[0] == "set")
            {
                for (size_t i = 1; i < w.size(); ++i)
                {
                    const auto eq = w[i].find('='), dot = w[i].find('.');
                    if (eq == std::string::npos || dot == std::string::npos || dot > eq) { put(w[i]); continue; }
                    const std::string id = w[i].substr(0, dot), field = w[i].substr(dot + 1, eq - dot - 1), v = w[i].substr(eq + 1);
                    if (field == "mute") { put(v == "on" || v == "true" ? say("{1} off", stripName(id)) : say("{1} on", stripName(id))); continue; }
                    std::string owner = stripName(id), label = field, value = v;
                    for (const auto &s : strips)
                        for (const auto &d : s.devices)
                            if (d.id == id)
                            {
                                owner = brief ? std::string() : s.name + " " + d.label;
                                for (const auto &p : d.params)
                                    if (p.name == field)
                                    {
                                        label = p.label;
                                        if (!brief) continue;
                                        char *end = nullptr;
                                        const double x = std::strtod(v.c_str(), &end);
                                        if (end && !*end && end != v.c_str()) value = paramfmt::formatValue(p, x);
                                        const auto stop = field.rfind('.'); // "Harmony Send", where a module's every "Send" is called so
                                        if (stop != std::string::npos && std::count_if(d.params.begin(), d.params.end(), [&](const solaris::ParamModel &o) { return o.label == p.label; }) > 1)
                                            for (const auto &g : d.groups)
                                                if (g.prefix == field.substr(0, stop) && label.rfind(g.label, 0) != 0)
                                                {
                                                    // a module's one main number is the module's: "Harmony 70 %"
                                                    const std::string leaf = field.substr(stop + 1);
                                                    label = leaf == "send" || leaf == "mix" || leaf == "amount" ? g.label : g.label + " " + label;
                                                }
                                    }
                            }
                    if (brief && field == "gain") { label = say("Volume"); value = v + " dB"; }
                    put((owner.empty() ? "" : owner + " ") + label + " " + value);
                }
            }
            else if (w.size() == 4 && w[0] == "midi" && w[1] == "transpose")
                put(w[3] == "0" ? say("{1} transpose back", w[2]) : w[2] + " " + w[3]);
            else if (w.size() == 2 && w[0] == "midi" && w[1] == "panic") put(say("End every held note"));
            else if (w.size() == 2 && w[0] == "transport" && w[1] == "play") put(say("Play"));
            else if (w.size() == 2 && w[0] == "transport" && w[1] == "stop") put(say("Stop"));
            else if (w.size() == 2 && w[0] == "launch")
            {
                std::string name = w[1];
                for (const auto &sc : scenes)
                    if (sc.id == w[1]) name = sc.name;
                put(say("Launch {1}", name));
            }
            else if (w.size() == 3 && w[0] == "strip" && w[1] == "arm") put(say("The keys play {1}", stripName(w[2])));
            else put(line);
        }
        return out;
    }

    std::string macroWords(const std::vector<solaris::StripModel> &strips, const std::vector<solaris::SceneModel> &scenes, const std::string &script)
    {
        std::string out;
        for (const auto &x : macroItems(strips, scenes, script)) out += (out.empty() ? "" : "  \xC2\xB7  ") + x;
        return out;
    }

    std::string MacroPanel::inWords(const std::string &script) const { return macroWords(mModel.strips, mModel.scenes, script); }

    void MacroPanel::bind(const solaris::AppModel &m)
    {
        mModel = m;
        for (auto &r : mRows) r.leaving = !macro(r.m.id);
        for (const auto &x : m.macros)
        {
            Row *row = nullptr;
            for (auto &r : mRows)
                if (r.m.id == x.id && !r.leaving) row = &r;
            if (!row) { mRows.emplace_back(); row = &mRows.back(); }
            row->m = x;
            const bool learning = m.macroLearning == x.id, recording = m.macroRecording == x.id;
            row->name.set(x.name);
            row->trigger.set(learning ? say("Press a key or move a control\xE2\x80\xA6") : x.trigger.empty() ? say("Capture a key") : x.trigger);
            row->does.set(x.script.empty() ? say("nothing yet") : inWords(x.script));
            row->again.set(x.again.empty() ? say("the same again") : inWords(x.again));
            row->onText.set(x.on ? say("On") : say("Off"));
            row->record.set(recording ? say("Stop recording") : say("Record"));
            row->problem.set(recording ? say("Move faders, knobs, mutes \xE2\x80\x94 they become this macro") : x.problem);
        }
    }

    void MacroPanel::advance(double nowMs)
    {
        for (auto &r : mRows)
        {
            if (!mPlaced) r.amount.to(1.0, 0.0, nowMs);
            else r.amount.placed = true; // one that comes later grows in from nothing
            r.amount.to(r.leaving ? 0.0 : 1.0, motion::kSelectMs, nowMs);
            r.on.to(r.m.on ? 1.0 : 0.0, motion::kSelectMs, nowMs);
            r.engaged.to(r.m.engaged ? 1.0 : 0.0, motion::kSelectMs, nowMs);
            r.learning.to(!r.leaving && mModel.macroLearning == r.m.id ? 1.0 : 0.0, motion::kSelectMs, nowMs);
            r.recording.to(!r.leaving && mModel.macroRecording == r.m.id ? 1.0 : 0.0, motion::kSelectMs, nowMs);
            if (r.ran >= 0 && r.m.runs != r.ran) // it ran: its light comes on and falls
            {
                r.flash.set(1.0);
                r.flash.animateTo(0.0, 600.0, Easing::EaseOutCubic, nowMs);
            }
            r.ran = r.m.runs;
            r.flash.update(nowMs);
            for (LiveText *l : {&r.name, &r.trigger, &r.does, &r.again, &r.onText, &r.record, &r.problem}) l->advance(nowMs);
        }
        mRows.erase(std::remove_if(mRows.begin(), mRows.end(), [](const Row &r) { return r.leaving && r.amount.value() <= 0.0; }), mRows.end());
        mEmpty.to(mModel.macros.empty() ? 1.0 : 0.0, motion::kSelectMs, nowMs);
        mPlaced = true;
        double content = 0.0;
        for (const auto &r : mRows) content += kRowH * r.amount.value();
        mScroll.setExtent(kHeaderH, height.value() - kHeaderH - 12.0, content);
        mScroll.advance(nowMs);
        mHover.advance(nowMs);
    }

    Rect MacroPanel::rectOf(Part part, const std::string &id) const
    {
        for (const auto &h : mHits)
            if (h.part == part && (id.empty() || h.owner == id)) return h.r;
        return Rect{};
    }

    double MacroPanel::rowAmount(const std::string &id) const
    {
        for (const auto &r : mRows) if (r.m.id == id) return r.amount.value();
        return 0.0;
    }
    double MacroPanel::flash(const std::string &id) const
    {
        for (const auto &r : mRows) if (r.m.id == id) return r.flash.value();
        return 0.0;
    }
    double MacroPanel::learning(const std::string &id) const
    {
        for (const auto &r : mRows) if (r.m.id == id) return r.learning.value();
        return 0.0;
    }
    double MacroPanel::recording(const std::string &id) const
    {
        for (const auto &r : mRows) if (r.m.id == id) return r.recording.value();
        return 0.0;
    }

    int MacroPanel::hoverOf(Part part, const std::string &owner) const
    {
        for (size_t i = 0; i < mRows.size(); ++i)
            if (part != kAdd && mRows[i].m.id == owner) return 1 + (int)i * 8 + (int)part - 2;
        return 0;
    }

    // ── input ───────────────────────────────────────────────────────────────────────────────────

    void MacroPanel::add(const std::string &id, const std::string &line, const std::string &back) const
    {
        const auto *m = macro(id);
        if (!m) return;
        const auto join = [](const std::string &a, const std::string &b) { return a.empty() ? b : a + "; " + b; };
        std::string out = "macro set " + id + " --do " + quoted(join(m->script, line));
        // a line that is taken back at the second press gives the macro one, holding what it did at both until now
        if (!back.empty()) out += " --again " + quoted(join(m->again.empty() ? m->script : m->again, back));
        else if (!m->again.empty()) out += " --again " + quoted(join(m->again, line));
        send(out);
    }

    void MacroPanel::openDo(const std::string &id, const Point &world) const
    {
        const auto *m = macro(id);
        if (!m || !onMenu) return;
        Items on, off, keys, ports, scenes;
        for (const auto &s : mModel.strips)
        {
            if (s.kind == "vca") continue;
            const std::string unmute = "set " + s.id + ".mute=false", mute = "set " + s.id + ".mute=true";
            on.push_back({s.name, [this, id, unmute, mute] { add(id, unmute, mute); }});
            off.push_back({s.name, [this, id, unmute, mute] { add(id, mute, unmute); }});
            if (s.kind == "instrument") keys.push_back({s.name, [this, id, line = "strip arm " + s.id] { add(id, line, ""); }});
        }
        for (const auto &p : mModel.settings.midiPorts)
            ports.push_back({p.name + "\xE2\x80\xA6", [this, id, world, n = p.name] {
                                 Items by;
                                 for (const char *step : {"+1", "-1", "+2", "-2", "+12", "-12"})
                                     by.push_back({n + " " + step, [this, id, n, step] { add(id, "midi transpose " + n + " " + step, ""); }});
                                 by.push_back({say("{1} transpose back", n), [this, id, n] { add(id, "midi transpose " + n + " 0", ""); }});
                                 if (onMenu) onMenu(std::move(by), world);
                             }});
        for (const auto &sc : mModel.scenes) scenes.push_back({sc.name, [this, id, line = "launch " + sc.id] { add(id, line, ""); }});
        auto sub = [this, world](Items list) { return [this, world, list] { if (onMenu) onMenu(list, world); }; };
        Items items;
        if (!on.empty()) items.push_back({say("Turn a channel on\xE2\x80\xA6"), sub(on)});
        if (!off.empty()) items.push_back({say("Turn a channel off\xE2\x80\xA6"), sub(off)});
        if (!ports.empty()) items.push_back({say("Transpose a MIDI port\xE2\x80\xA6"), sub(ports)});
        if (!keys.empty()) items.push_back({say("The keys play\xE2\x80\xA6"), sub(keys)});
        if (!scenes.empty()) items.push_back({say("Launch a scene\xE2\x80\xA6"), sub(scenes)});
        items.push_back({say("Play"), [this, id] { add(id, "transport play", ""); }});
        items.push_back({say("Stop"), [this, id] { add(id, "transport stop", ""); }});
        items.push_back({say("End every held note"), [this, id] { add(id, "midi panic", ""); }});
        items.push_back(cosmo_v2::ContextMenu::Item::sep());
        auto edit = [this, id, world](const char *flag, const std::string &now) {
            return [this, id, world, flag, now] {
                if (onRename) onRename(now.empty() ? "set " : now, world, [this, id, flag](const std::string &s) { send("macro set " + id + " --" + flag + " " + (s.empty() ? "none" : quoted(s))); });
            };
        };
        items.push_back({say("Type its lines\xE2\x80\xA6"), edit("do", m->script)});
        items.push_back({say("Type its second press\xE2\x80\xA6"), edit("again", m->again)});
        items.push_back({say("Its key also plays") + (m->through ? "  \xC2\xB7 " + say("on") : std::string()), [this, id, t = m->through] { send("macro set " + id + " --through " + (t ? "off" : "on")); }});
        items.push_back({say("Clear what it does"), [this, id] { send("macro set " + id + " --do none --again none"); }});
        onMenu(std::move(items), world);
    }

    bool MacroPanel::handleGesture(const Gesture &g, const Point &local)
    {
        auto at = [&]() -> const Hit * {
            for (const auto &h : mHits)
                if (h.r.contains(local) && (h.part == kAdd || local.y >= kHeaderH)) return &h;
            return nullptr;
        };
        switch (g.type)
        {
        case Gesture::Type::Move:
        {
            const Hit *h = at();
            mHover.setHovered(h ? hoverOf(h->part, h->owner) : -1);
            return true;
        }
        case Gesture::Type::Scroll:
            mScroll.scrollBy(g.delta.y);
            return true;
        case Gesture::Type::Click:
        {
            const Hit *found = at();
            if (!found) return true;
            const Hit h = *found;
            const Point world{g.pos.x - local.x + h.r.x, g.pos.y - local.y + h.r.bottom() + 2.0};
            if (h.part == kAdd)
            {
                send("macro add --learn"); // made, and at once waiting for its key: ONE line
                mScroll.reveal(1e9, 0.0);
                return true;
            }
            const auto *m = macro(h.owner);
            if (!m) return true;
            const std::string id = m->id;
            switch (h.part)
            {
            case kName: if (onRename) onRename(m->name, world, [this, id, was = m->name](const std::string &n) { if (!n.empty() && n != was) send("macro set " + id + " --name " + quoted(n)); }); break;
            case kTrigger: send(mModel.macroLearning == id ? std::string("macro learn --cancel") : "macro learn " + id); break;
            case kRun: send("macro run " + id); break;
            case kOn: send("macro set " + id + " --on " + (m->on ? "off" : "on")); break;
            case kRemove: send("macro delete " + id); break;
            case kDo: openDo(id, world); break;
            case kRecord: send(mModel.macroRecording == id ? std::string("macro record --stop") : "macro record " + id); break;
            default: break;
            }
            return true;
        }
        default:
            return true;
        }
    }

    // ── paint ───────────────────────────────────────────────────────────────────────────────────

    void MacroPanel::onPaint(IRenderTarget &t) const
    {
        const double W = width.value(), H = height.value(), pad = space::padX();
        mHits.clear();
        auto chip = [&](Part part, const std::string &owner, const Rect &r, const std::string *words, const LiveText *text, double lit, double a, const Color &litColour, bool live) {
            if (live) mHits.push_back({part, owner, r});
            const double hv = live ? mHover.amount(hoverOf(part, owner)) : 0.0;
            drawChipField(t, r, hv, lit, a, litColour);
            if (text) text->draw(t, r.x + 7.0, r.y + r.h * 0.5, r.w - 14.0, 10.5, font::sans(), faded(chipInk(hv, lit), a), 0.5);
            else if (words)
            {
                const std::string s = textfit::ellipsize(t, *words, r.w - 10.0, 10.5, font::sans());
                t.setFill(faded(chipInk(hv, lit), a));
                t.drawText(s, r.x + (r.w - t.measureText(s, 10.5, font::sans())) * 0.5, textfit::baseline(r.y + r.h * 0.5, 10.5), 10.5, font::sans());
            }
        };
        const std::string plus = tr("+ Macro"), doing = tr("+ Do\xE2\x80\xA6");
        chip(kAdd, std::string(), Rect{W - pad - 88.0, (kHeaderH - kChipH) * 0.5, 88.0, kChipH}, &plus, nullptr, 0.0, 1.0, palette::primary(), true);
        t.setFill(palette::mutedForeground());
        t.drawText(textfit::ellipsize(t, tr("A key or a button runs a macro \xE2\x80\x94 pressed again, it takes it back."), W - 3.0 * pad - 88.0, 10.0, font::sans()), pad,
                   textfit::baseline(kHeaderH * 0.5, 10.0), 10.0, font::sans());
        t.setStroke(palette::border(), 1.0);
        t.beginPath(); t.moveTo(0, kHeaderH - 0.5); t.lineTo(W, kHeaderH - 0.5); t.strokePath();

        t.save();
        t.clipRect(0.0, kHeaderH, W, std::max(0.0, H - kHeaderH));
        if (mEmpty.value() > 0.001)
        {
            const char *lines[] = {N_("No macro yet."), N_("+ Macro, press the key that will run it, then + Do\xE2\x80\xA6 or Record what it does.")};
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
            const double a = r.amount.value(), h = kRowH * a;
            if (h <= 0.01) continue;
            if (y + h < kHeaderH || y > H) { y += h; continue; }
            t.save();
            t.clipRect(0.0, y, W, h);
            const bool live = !r.leaving;
            const std::string &id = r.m.id;
            const double on = 0.45 + 0.55 * r.on.value(), fl = r.flash.value();
            if (fl > 0.001) drawRoundedRect(t, Rect{0.0, y, W, kRowH - 1.0}, 0.0, Paint::filled(faded(palette::primaryAlpha(0.22), a * fl)));
            const double c1 = y + 19.0;
            // its light: lit while its second press waits, bright as it runs
            drawRoundedRect(t, Rect{pad, c1 - 4.0, 8.0, 8.0}, radius::pill(),
                            Paint::filled(faded(lerpColor(palette::switchBackground(), palette::primary(), std::max(r.engaged.value(), fl)), a)));
            const Rect rm{W - pad - 18.0, c1 - 9.0, 18.0, 18.0}, onR{rm.x - 6.0 - 42.0, c1 - kChipH * 0.5, 42.0, kChipH}, run{onR.x - 6.0 - 26.0, onR.y, 26.0, kChipH};
            const double trW = std::clamp((W - 2.0 * pad) * 0.36, 60.0, 210.0);
            const Rect tg{run.x - 6.0 - trW, onR.y, trW, kChipH}, name{pad + 14.0, onR.y, std::max(20.0, tg.x - 8.0 - pad - 14.0), kChipH};
            if (live) mHits.push_back({kName, id, name});
            const double nhv = live ? mHover.amount(hoverOf(kName, id)) : 0.0;
            if (nhv > 0.001) drawRoundedRect(t, name, radius::control(), Paint::filled(faded(palette::hoverWash(nhv), a)));
            r.name.draw(t, name.x + 4.0, c1, name.w - 8.0, 12.5, font::sansMedium(), faded(palette::foreground(), a * on));
            chip(kTrigger, id, tg, nullptr, &r.trigger, r.learning.value(), a * on, palette::primary(), live);
            chip(kRun, id, run, nullptr, nullptr, 0.0, a * on, palette::primary(), live);
            glyph::play(t, Rect{run.x + 8.0, c1 - 5.0, 10.0, 10.0}, faded(palette::foreground(), a * on));
            chip(kOn, id, onR, nullptr, &r.onText, r.on.value(), a, palette::primary(), live);
            if (live) mHits.push_back({kRemove, id, rm});
            const double xhv = live ? mHover.amount(hoverOf(kRemove, id)) : 0.0;
            if (xhv > 0.001) drawRoundedRect(t, rm, radius::control(), Paint::filled(faded(palette::hoverWash(xhv), a)));
            const Color xc = faded(lerpColor(palette::mutedForeground(), palette::destructive(), xhv), a);
            glyph::line(t, rm.x + 5.5, rm.y + 5.5, rm.right() - 5.5, rm.bottom() - 5.5, xc, 1.3);
            glyph::line(t, rm.right() - 5.5, rm.y + 5.5, rm.x + 5.5, rm.bottom() - 5.5, xc, 1.3);
            // what it does, and what the next press does — the one that comes next brighter
            const double lx = pad + 18.0, tx = lx + 62.0, eng = r.engaged.value();
            const std::pair<const char *, const LiveText *> says[2] = {{N_("Press"), &r.does}, {N_("Again"), &r.again}};
            for (int k = 0; k < 2; ++k)
            {
                const double cy = y + 42.0 + k * 19.0, next = k ? eng : 1.0 - eng;
                t.setFill(faded(palette::mutedForeground(), a * on));
                t.drawText(textfit::ellipsize(t, tr(says[k].first), 58.0, 10.0, font::sans()), lx, textfit::baseline(cy, 10.0), 10.0, font::sans());
                says[k].second->draw(t, tx, cy, W - pad - tx, 11.0, font::sans(), faded(lerpColor(palette::mutedForeground(), palette::foreground(), 0.25 + 0.75 * next), a * on));
            }
            const double c3 = y + 89.0;
            const Rect dr{lx, c3 - kChipH * 0.5, 62.0, kChipH}, rec{dr.right() + 6.0, dr.y, 104.0, kChipH};
            chip(kDo, id, dr, &doing, nullptr, 0.0, a * on, palette::primary(), live);
            chip(kRecord, id, rec, nullptr, &r.record, r.recording.value(), a * on, palette::destructive(), live);
            r.problem.draw(t, rec.right() + 10.0, c3, W - pad - rec.right() - 10.0, 10.0, font::sans(),
                           faded(lerpColor(palette::destructive(), palette::mutedForeground(), r.recording.value()), a));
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
