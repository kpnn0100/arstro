#include "ParamMenu.h"
#include "../../../interstellar/app/widgets/TextFit.h"
#include <algorithm>
#include <cctype>

namespace arstro
{
namespace solaris_ui
{
    using namespace artboard;
    namespace textfit = interstellar_v1::textfit;

    namespace
    {
        std::string q(const std::string &s) { return s.find_first_of(" \t\"") == std::string::npos && !s.empty() ? s : "\"" + s + "\""; }
        std::vector<std::pair<std::string, std::string>> &names() { static std::vector<std::pair<std::string, std::string>> n; return n; }
        std::string body(const std::string &formula)
        {
            std::string b = formula.size() > 1 ? formula.substr(1) : std::string();
            const auto a = b.find_first_not_of(' '), z = b.find_last_not_of(' ');
            return a == std::string::npos ? std::string() : b.substr(a, z - a + 1);
        }
    }

    std::string automationOf(const std::string &formula)
    {
        const std::string b = body(formula);
        if (b.rfind("au_", 0) != 0 || b.size() < 4) return std::string();
        for (char c : b)
            if (!(std::isalnum((unsigned char)c) || c == '_')) return std::string();
        return b;
    }

    std::string knobOf(const std::string &formula)
    {
        const std::string b = body(formula);
        if (b.rfind("lerp(", 0) != 0 && b.rfind("glide(", 0) != 0 && b.rfind("fade(", 0) != 0) return std::string();
        const auto at = b.rfind(", kn_");
        const std::string tail = at == std::string::npos ? std::string() : b.substr(at + 2);
        const auto dot = tail.find(".value)");
        if (dot == std::string::npos || dot + 7 != tail.size() || std::count(b.begin(), b.end(), ',') != 2) return std::string();
        return tail.substr(0, dot);
    }

    std::string pinFor(const solaris::AppModel &m, const std::string &address)
    {
        for (const auto &p : m.pins)
            if (p.address == address) return p.automatic ? "add" : "delete";
        const std::string id = address.substr(0, address.find('.'));
        for (const auto &s : m.strips)
        {
            if (s.id == id) return "add";
            for (const auto &d : s.devices) if (d.id == id) return "add";
            for (const auto &sd : s.sends) if (sd.id == id) return "add";
        }
        return std::string();
    }

    std::vector<std::pair<std::string, std::string>> knobsOf(const solaris::AppModel &m)
    {
        std::vector<std::pair<std::string, std::string>> out;
        for (const auto &k : m.knobs) out.emplace_back(k.id, k.name);
        return out;
    }

    void setKnobNames(const solaris::AppModel &m) { names() = knobsOf(m); }

    std::string bindingText(const std::string &formula, size_t maxChars)
    {
        if (const std::string kn = knobOf(formula); !kn.empty()) // the user's own name for what moves it; its place is on the control
            for (const auto &n : names())
                if (n.first == kn) return n.second;
        const std::string au = automationOf(formula);
        if (!au.empty()) return fillIn(tr("auto {1}"), au); // an automation (R-ACCESS-2: said in the language drawn)
        // a link, or a formula — cut to the column: the whole formula is one `get` away, and its menu shows it
        std::string out = "= " + body(formula);
        if (out.size() > maxChars) out = out.substr(0, maxChars - 1) + "\xE2\x80\xA6";
        return out;
    }

    std::vector<std::string> controlsFor(const solaris::AppModel &m, const std::string &address)
    {
        std::vector<std::string> out;
        for (const auto &x : m.settings.mappings)
            if (x.address == address) out.push_back(x.cc);
        return out;
    }

    std::vector<cosmo_v2::ContextMenu::Item> paramMenuItems(const ParamTarget &p, const PropertyHooks &h, Point world)
    {
        std::vector<cosmo_v2::ContextMenu::Item> items;
        const std::string address = p.address;
        auto cmd = h.command;
        if (p.bindable)
        {
            if (automationOf(p.formula).empty())
            {
                items.push_back({say("Create Automation"), [cmd, address] { if (cmd) cmd("auto create " + address); }});
            }
            const std::string current = p.formula.empty() ? std::string("=") : p.formula;
            auto rename = h.rename;
            items.push_back({say("Formula\xE2\x80\xA6"), [rename, cmd, address, current, world] {
                                 if (!rename) return;
                                 rename(current, world, [cmd, address](const std::string &typed) {
                                     std::string f = typed;
                                     if (f.empty()) return;
                                     if (f[0] != '=') f = "=" + f;
                                     if (cmd) cmd("set " + address + "=" + q(f));
                                 });
                             }});
            if (!p.formula.empty()) items.push_back({say("Clear Binding"), [cmd, address] { if (cmd) cmd("bind clear " + address); }});
        }
        if (const std::string by = knobOf(p.formula); p.bindable && h.menu && (p.formula.empty() || !by.empty()))
        {
            // R-CTRL-4: a knob of the song's takes it — one that is there, or a new one named after it
            auto menu = h.menu;
            items.push_back({say("Macro Knob\xE2\x80\xA6"), [menu, cmd, address, world, by, knobs = p.knobs] {
                                 std::vector<cosmo_v2::ContextMenu::Item> list;
                                 for (const auto &k : knobs)
                                 {
                                     cosmo_v2::ContextMenu::Item i{k.second, [cmd, address, id = k.first] { if (cmd) cmd("knob link " + id + " " + address); }};
                                     i.enabled = k.first != by && k.first + ".value" != address;
                                     list.push_back(i);
                                 }
                                 if (!knobs.empty()) list.push_back(cosmo_v2::ContextMenu::Item::sep());
                                 if (by.empty()) list.push_back({say("New Macro Knob"), [cmd, address] { if (cmd) cmd("knob add --link " + address); }});
                                 for (const auto &k : knobs)
                                     if (k.first == by) list.push_back({say("Unlink From {1}", k.second), [cmd, address, by] { if (cmd) cmd("knob unlink " + by + " " + address); }});
                                 menu(std::move(list), world);
                             }});
        }
        if (p.bindable && !p.pin.empty())
        {
            const std::string line = "pin " + p.pin + " " + address;
            items.push_back({p.pin == "add" ? say("Pin to Live") : say("Unpin from Live"), [cmd, line] { if (cmd) cmd(line); }});
        }
        if (!p.reset.empty())
        {
            const std::string def = p.reset;
            items.push_back({say("Reset to Default"), [cmd, address, def] { if (cmd) cmd("set " + address + "=" + def); }});
        }
        if (p.bindable && p.learn)
        {
            // R-CTRL-1: the next MIDI control moved moves it; one that does, forgotten
            items.push_back({say("Learn MIDI CC"), [cmd, address] { if (cmd) cmd("map learn " + address); }});
            for (const auto &cc : p.controls) items.push_back({"Forget CC " + cc, [cmd, cc] { if (cmd) cmd("map remove " + cc); }});
        }
        // R-UI-11: the host's clipboard — an address to paste into a formula or a script
        auto copy = h.copy;
        items.push_back({say("Copy Address"), [copy, address] { if (copy) copy(address); }});
        if (!p.value.empty())
        {
            const std::string value = p.value;
            items.push_back({say("Copy Value"), [copy, value] { if (copy) copy(value); }});
        }
        if (p.bindable) items.push_back({say("Copy as Formula"), [copy, address] { if (copy) copy("=" + address); }});
        return items;
    }

    double idPx(double namePx) { return std::max(8.5, namePx - 1.5); }

    void drawNameWithId(IRenderTarget &t, const std::string &name, const std::string &id, double x, double baseline, double maxW, double px,
                        const char *nameFont, const Color &nameColour, double ids, double alpha)
    {
        const double a = std::clamp(ids, 0.0, 1.0);
        double idW = 0.0;
        const double ip = idPx(px);
        if (a > 0.001 && !id.empty()) idW = std::min(t.measureText(id, ip, font::mono()), maxW * 0.6);
        // the name gives way as the id arrives — by the EASED amount, so it narrows, never jumps (§1)
        const double room = std::max(0.0, maxW - (idW + 5.0) * a);
        Color nc = nameColour;
        nc.a *= alpha;
        t.setFill(nc);
        t.drawText(textfit::ellipsize(t, name, room, px, nameFont), x, baseline, px, nameFont);
        if (idW <= 0.0) return;
        Color ic = palette::primary();
        ic.a *= alpha * a;
        t.setFill(ic);
        const std::string shown = textfit::ellipsize(t, id, idW, ip, font::mono());
        t.drawText(shown, x + maxW - t.measureText(shown, ip, font::mono()), baseline, ip, font::mono());
    }
}
}
