// SolarisService — macro knobs (R-CTRL-4): a position of the song's own that a MIDI control turns and parameters follow.
//
// A link is a FORMULA on the parameter (`KnobRange`, Bindings.h), so automation, `eval`, versions and undo know it already;
// what is here makes one, takes it away without a jump, and lists what a knob moves. Turning a knob is a `set
// kn_1.value=…`: `liveMessages` tells the running engine (or the monitor's) the number, and rebuilds nothing.
#include "Bindings.h"
#include "Format.h"
#include "SolarisService.h"
#include "device/Device.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace solaris
{
    using K = Command::Kind;

    namespace
    {
        bool numberOf(const Command &c, const char *flag, double lo, double hi, double &out, std::string &err)
        {
            double x = 0;
            if (!parseNumber(c.flag(flag), x) || !(x >= lo && x <= hi))
            {
                err = std::string("--") + flag + " is a number, " + canonicalNumber(lo) + " … " + canonicalNumber(hi) + " — got `" + c.flag(flag) + "`";
                return false;
            }
            out = x;
            return true;
        }
    }

    std::string SolarisService::knobControl(const Knob &k) const
    {
        return k.cc < 0 ? std::string() : (k.port.empty() ? std::string("any") : k.port) + " · CC " + std::to_string(k.cc);
    }

    bool SolarisService::letGo(const std::string &address, std::string &err)
    {
        // where the formula has it now — what is heard, or what it reads at the playhead — becomes its own value
        std::string stored;
        for (const auto &b : mModel.bindings)
            if (b.address == address)
            {
                AddressSpec sp;
                if (!describeAddress(mProject, address, sp, err)) return false;
                double v = std::clamp(b.live, sp.lo, sp.hi);
                if (sp.integer) v = std::round(v);
                return setAddress(address, canonicalNumber(v), stored, err);
            }
        err = address + " has no formula";
        return false;
    }

    bool SolarisService::linkKnob(const std::string &id, const std::string &address, const Command &c, std::string &err)
    {
        Project &p = mProject;
        AddressSpec sp;
        if (!describeAddress(p, address, sp, err)) return false;
        const Binding *was = p.binding(address);
        KnobRange r = rangeFor(p, sp), old;
        const bool linked = was && knobRange(was->formula, old);
        if (was && !linked) { err = address + " is driven by " + was->formula + " — `bind clear " + address + "` first"; return false; }
        if (linked) { r = old; } // its range kept: another knob takes it over, or the ends given are changed
        r.knob = id;
        if (c.has("from") && !numberOf(c, "from", sp.lo, sp.hi, r.from, err)) return false;
        if (c.has("to") && !numberOf(c, "to", sp.lo, sp.hi, r.to, err)) return false;
        if (r.curve == "glide" && !(r.from > 0.0 && r.to > 0.0)) r.curve = "lerp";
        if (r.curve == "fade" && r.from == -120.0 && r.to == -120.0) { err = "a range from silence to silence moves nothing"; return false; }
        // the first thing a knob moves decides where the KNOB is: linking changes no sound
        Knob *k = p.knob(id);
        if (!linked && readersOf(id + ".value").empty() && !p.binding(id + ".value")) k->value = r.position(sp.value);
        std::string stored;
        if (!setAddress(address, r.formula(), stored, err)) return false;
        changed("knob.linked", address);
        return true;
    }

    bool SolarisService::knobCommand(const Command &c, std::string &err)
    {
        Project &p = mProject;
        if (c.kind == K::KnobLearn && c.has("cancel"))
        {
            mKnobLearning.clear();
            refreshModel();
            mOutput = "not waiting\n";
            return true;
        }
        if (!requireOpen(err)) return false;
        if (c.kind == K::KnobList)
        {
            for (const auto &k : mModel.knobs)
            {
                mOutput += k.id + "\t" + k.name + "\t" + canonicalNumber(k.value) + "\t" + (k.control.empty() ? "no control" : k.control) + (k.problem.empty() ? "" : " (" + k.problem + ")") + "\n";
                for (const auto &d : k.destinations)
                    mOutput += "\t" + d.address + "\t" + d.owner + " · " + d.label + "\t" +
                               (d.curve.empty() ? d.formula : canonicalNumber(d.from) + " … " + canonicalNumber(d.to) + (d.unit.empty() ? "" : " " + d.unit)) + "\n";
            }
            if (mModel.knobs.empty()) mOutput = "no macro knobs\n";
            return true;
        }

        Knob *k = nullptr;
        if (c.kind == K::KnobAdd)
        {
            Knob n;
            n.id = p.nextId("kn");
            AddressSpec sp;
            if (c.has("link") && !describeAddress(p, c.flag("link"), sp, err)) return false;
            n.name = !c.args.empty() ? c.arg(0) : c.has("link") ? sp.label : "Knob " + std::to_string(p.knobs.size() + 1);
            p.knobs.push_back(n);
            k = &p.knobs.back();
        }
        else
        {
            if (c.args.empty()) { err = "which knob? (`knob list` names them)"; return false; }
            k = p.knob(c.arg(0));
            if (!k) { err = "no macro knob `" + c.arg(0) + "` (`knob list` names them)"; return false; }
        }
        const std::string id = k->id;
        switch (c.kind)
        {
        case K::KnobLearn:
            if (!ensureMidi(err)) return false; // nothing could be captured
            mKnobLearning = id;
            refreshModel();
            mOutput = "move a MIDI control for " + k->name + "\n";
            return true;
        case K::KnobLink:
            if (!linkKnob(id, c.arg(1), c, err)) return false;
            mOutput = id + "\n";
            return true;
        case K::KnobUnlink:
        {
            const auto readers = readersOf(id + ".value");
            if (std::find(readers.begin(), readers.end(), c.arg(1)) == readers.end()) { err = k->name + " does not move " + c.arg(1); return false; }
            if (!letGo(c.arg(1), err)) return false;
            changed("knob.unlinked", c.arg(1));
            return true;
        }
        case K::KnobDelete:
        {
            const auto readers = readersOf(id + ".value");
            for (const auto &a : readers)
            {
                KnobRange r;
                if (c.has("unbind") || knobRange(p.binding(a)->formula, r)) continue;
                err = id + " is read by a formula of its own: " + a + " " + p.binding(a)->formula + " — change it, or add --unbind (it stays at the value it has)";
                return false;
            }
            for (const auto &a : readers)
                if (!letGo(a, err)) return false;
            dropBindingsOf({id});
            p.knobs.erase(std::remove_if(p.knobs.begin(), p.knobs.end(), [&](const Knob &x) { return x.id == id; }), p.knobs.end());
            if (mKnobLearning == id) mKnobLearning.clear();
            changed("knob.deleted", id);
            return true;
        }
        default:
            break;
        }

        // add, set
        if (c.has("name")) k->name = c.flag("name");
        if (k->name.empty()) { err = "a name cannot be empty"; return false; }
        if (c.has("value") && !numberOf(c, "value", 0.0, 1.0, k->value, err)) return false;
        if (c.has("port"))
        {
            const std::string port = c.flag("port");
            if (port.empty() || port.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != std::string::npos)
            { err = "--port is a named MIDI port (`midi ports`), or any"; return false; }
            k->port = port == "any" ? std::string() : port; // one this machine lacks is kept (as a macro's), and said in the model
        }
        if (c.has("cc"))
        {
            double x = -1;
            if (c.flag("cc") == "none") { k->cc = -1; k->port.clear(); }
            else if (!parseNumber(c.flag("cc"), x) || x < 0 || x > 127 || x != std::floor(x)) { err = "--cc is a controller, 0 … 127, or none"; return false; }
            else k->cc = (int)x;
        }
        if (c.kind == K::KnobAdd && c.has("link") && !linkKnob(id, c.flag("link"), Command(), err)) return false;
        mOutput = id + "\n";
        if (std::string why; c.has("learn") && ensureMidi(why)) mKnobLearning = id; // no keyboard: made all the same
        changed(c.kind == K::KnobAdd ? "knob.added" : "knob.changed", id);
        return true;
    }

    bool SolarisService::knobMidi(const MidiEvent &e, const std::vector<std::string> &sources, std::map<std::string, std::string> &moved)
    {
        if (e.kind() != 0xB0 || !mOpen) return false;
        const std::string device = e.source < sources.size() ? sources[e.source] : std::string();
        const int n = e.d1 & 0x7F;
        if (!mKnobLearning.empty())
        {
            const Knob *k = mProject.knob(mKnobLearning);
            if (k)
            {
                std::string port;
                for (const auto &r : mSettings.midiPorts)
                    if (midiFeeds(mSettings.midiPorts, r.name, device)) { port = r.name; break; }
                mControlLines.push_back("knob set " + k->id + " --port " + (port.empty() ? "any" : port) + " --cc " + std::to_string(n));
                emit(Event(Event::Kind::KnobLearned).with("knob", k->id).with("port", port).with("cc", n));
            }
            mKnobLearning.clear();
            return true;
        }
        for (const auto &k : mProject.knobs)
        {
            if (k.cc != n || (!k.port.empty() && !midiFeeds(mSettings.midiPorts, k.port, device))) continue;
            const std::string address = k.id + ".value";
            if (!mProject.binding(address)) moved[address] = canonicalNumber(e.d2 / 127.0); // one an automation drives is not taken from it
        }
        return false;
    }

    std::string SolarisService::knobShape() const
    {
        std::string s;
        for (const auto &b : knobBindings(mProject)) s += b.address + b.formula + "\n";
        return s;
    }

    void SolarisService::knobModel()
    {
        mModel.knobLearning = mKnobLearning;
        mModel.knobs.clear();
        if (!mOpen) return;
        for (const auto &k : mProject.knobs)
        {
            KnobModel m;
            m.id = k.id;
            m.name = k.name;
            m.value = k.value;
            m.port = k.port;
            m.cc = k.cc;
            m.control = knobControl(k);
            if (k.cc >= 0 && !k.port.empty() && !midiRoute(k.port)) m.problem = "this machine has no MIDI port named " + k.port;
            if (const Binding *b = mProject.binding(k.id + ".value")) m.formula = b->formula;
            for (const auto &a : readersOf(k.id + ".value"))
            {
                AddressSpec sp;
                std::string why;
                if (!describeAddress(mProject, a, sp, why)) continue;
                KnobLinkModel d;
                d.address = a;
                d.owner = sp.owner;
                d.label = sp.label;
                d.unit = sp.unit;
                d.formula = mProject.binding(a)->formula;
                if (sp.kind == AddressSpec::DeviceParam)
                    if (const DeviceNode *n = mProject.device(sp.node))
                    {
                        const DeviceType *t = DeviceRegistry::find(n->type);
                        const std::string device = t ? t->label : n->pluginName;
                        if (!device.empty()) d.owner += " · " + device;
                    }
                KnobRange r;
                if (knobRange(d.formula, r)) { d.curve = r.curve; d.from = r.from; d.to = r.to; }
                m.destinations.push_back(std::move(d));
            }
            mModel.knobs.push_back(std::move(m));
        }
    }
}
}
