// SolarisService — the Live screen's lines and the numbers they show (R-LIVE-4/5).
//
// A pin is an address the SONG keeps, in the order it was pinned. A line nobody pinned anything on still shows something:
// what its macros and its macro knobs move, then its devices' first numbers, then its volume. Which lines, and which
// numbers, are answered HERE once, so a screen, a script and the user's agent see the same rows.
#include "Bindings.h"
#include "Format.h"
#include "SolarisService.h"
#include "device/Device.h"
#include <algorithm>

namespace arstro
{
namespace solaris
{
    using K = Command::Kind;

    namespace
    {
        constexpr size_t kFill = 3, kChosen = 6; // a line with nothing pinned: at least, and at most

        /** The strip whose line shows it: a device's, a send's source, the strip itself; "" the master's and a knob's. */
        std::string lineOf(const Project &p, const AddressSpec &sp)
        {
            if (sp.kind == AddressSpec::StripGain || sp.kind == AddressSpec::StripPan) return sp.node;
            if (sp.kind == AddressSpec::SendGain)
                for (const auto &s : p.sends)
                    if (s.id == sp.node) return s.from;
            if (sp.kind == AddressSpec::DeviceParam && !sp.masterRack)
                for (const auto &r : p.racks)
                    for (const auto &d : r.devices)
                        if (d.id == sp.node) return r.track;
            return std::string();
        }
    }

    bool SolarisService::pinCommand(const Command &c, std::string &err)
    {
        if (!requireOpen(err)) return false;
        Project &p = mProject;
        if (c.kind == K::PinList)
        {
            for (const auto &id : mModel.liveLines)
            {
                const Strip *s = p.strip(id);
                mOutput += id + "\t" + (s ? s->name : id) + "\n";
                for (const auto &x : mModel.pins)
                    if (x.strip == id) mOutput += "\t" + (x.automatic ? std::string("auto") : x.id) + "\t" + x.address + "\t" + x.label + "\t" + canonicalNumber(x.value) + (x.unit.empty() ? "" : " " + x.unit) + "\n";
            }
            if (mModel.liveLines.empty()) mOutput = "no live lines: an instrument or an input line is one\n";
            return true;
        }
        if (c.kind == K::PinDelete)
        {
            const auto at = std::find_if(p.pins.begin(), p.pins.end(), [&](const Pin &x) { return x.id == c.arg(0) || x.address == c.arg(0); });
            if (at == p.pins.end()) { err = "`" + c.arg(0) + "` is not pinned (`pin list` names what is)"; return false; }
            const std::string address = at->address;
            p.pins.erase(at);
            changed("pin.deleted", address);
            return true;
        }
        for (const auto &address : c.args)
        {
            AddressSpec sp;
            if (!describeAddress(p, address, sp, err)) return false;
            if (lineOf(p, sp).empty()) { err = address + " is on no line — a strip's own numbers, its devices' and its sends' can be pinned"; return false; }
            for (const auto &x : p.pins)
                if (x.address == address) { err = address + " is pinned already (" + x.id + ")"; return false; }
            Pin n;
            n.id = p.nextId("pn");
            n.address = address;
            p.pins.push_back(n);
            mOutput += n.id + "\n";
            changed("pin.added", address);
        }
        return true;
    }

    void SolarisService::pinModel()
    {
        mModel.liveLines.clear();
        mModel.pins.clear();
        if (!mOpen) return;
        const Project &p = mProject;

        std::map<std::string, std::vector<PinModel>> rows;
        const auto add = [&](const std::string &address, const std::string &id) {
            AddressSpec sp;
            std::string why;
            if (!describeAddress(p, address, sp, why)) return; // a parameter this build does not have: kept in the song, not shown
            PinModel m;
            m.id = id;
            m.automatic = id.empty();
            m.address = address;
            m.strip = lineOf(p, sp);
            if (m.strip.empty()) return;
            auto &row = rows[m.strip];
            for (const auto &x : row)
                if (x.address == address) return;
            m.label = sp.kind == AddressSpec::StripGain ? "Volume" : sp.label;
            m.unit = sp.unit;
            m.value = sp.value;
            m.min = sp.lo;
            m.max = sp.hi;
            m.integer = sp.integer;
            if (sp.kind == AddressSpec::DeviceParam)
                for (const auto &s : mModel.strips) // the device as the screens have it: the player's own names, a plugin's titles
                    for (const auto &d : s.devices)
                    {
                        if (d.id != sp.node) continue;
                        for (const auto &x : d.params)
                            if (x.name == sp.field) { m.label = x.label; m.logScale = x.logScale; m.unit = x.unit; }
                        // said so it can be told apart on a line of its own: a module's "Amount" with the module's name, an
                        // effect's "Mix" with the effect's; a name the player gave stands alone
                        const long same = std::count_if(d.params.begin(), d.params.end(), [&](const ParamModel &x) { return x.label == m.label; });
                        const auto dot = sp.field.rfind('.');
                        std::string of;
                        if (same > 1 && dot != std::string::npos)
                            for (const auto &g : d.groups)
                                if (g.prefix == sp.field.substr(0, dot)) of = g.label;
                        if (of.empty() && (&d != &s.devices.front() || s.kind != "instrument")) of = d.label;
                        if (!of.empty() && m.label.rfind(of, 0) != 0) m.label = of + " " + m.label;
                        for (const auto &l : d.labels)
                            if (l.first == sp.field) m.label = l.second;
                    }
            row.push_back(std::move(m));
        };
        for (const auto &x : p.pins) add(x.address, x.id);
        std::set<std::string> pinned;
        for (const auto &r : rows) pinned.insert(r.first);

        for (const auto &s : mModel.strips)
        {
            const Strip *st = p.strip(s.id);
            if (!st || (st->kind != "instrument" && st->input.empty() && !pinned.count(s.id))) continue;
            mModel.liveLines.push_back(s.id);
        }

        // nothing pinned on it: what its macros set, what its knobs move …
        std::vector<std::string> moved;
        for (const auto &m : p.macros)
            for (const std::string *script : {&m.script, &m.again})
            {
                std::string line;
                bool quote = false;
                const auto end = [&] {
                    std::string why;
                    const Command c = parseCommand(line, why);
                    if (why.empty())
                        for (const auto &f : c.fields) moved.push_back(f.first);
                    line.clear();
                };
                for (char ch : *script)
                {
                    if (ch == '"') quote = !quote;
                    if (!quote && (ch == ';' || ch == '\n')) end();
                    else line += ch;
                }
                if (line.find_first_not_of(' ') != std::string::npos) end();
            }
        for (const auto &k : mModel.knobs)
            for (const auto &d : k.destinations) moved.push_back(d.address);
        std::map<std::string, size_t> own; // chosen numbers other than the volume, which always comes last
        for (const auto &address : moved)
        {
            AddressSpec sp;
            std::string why;
            if (!describeAddress(p, address, sp, why) || sp.kind == AddressSpec::StripGain) continue;
            const std::string line = lineOf(p, sp);
            if (line.empty() || pinned.count(line) || own[line] >= kChosen - 1) continue;
            const size_t was = rows[line].size();
            add(address, std::string());
            own[line] += rows[line].size() - was;
        }
        // … each device's first number, while there is room, and the volume
        for (const auto &id : mModel.liveLines)
        {
            if (pinned.count(id)) continue;
            for (const auto &s : mModel.strips)
                if (s.id == id)
                    for (const auto &d : s.devices)
                        for (const auto &x : d.params)
                            if (x.choices.empty() && x.label != "Volume") // the line's own volume says it
                            {
                                if (rows[id].size() < kFill - 1) add(d.id + "." + x.name, std::string());
                                break;
                            }
            add(id + ".gain", std::string());
        }
        for (const auto &id : mModel.liveLines)
            for (auto &m : rows[id]) mModel.pins.push_back(std::move(m));
    }
}
}
