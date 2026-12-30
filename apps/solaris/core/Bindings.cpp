#include "Bindings.h"
#include "Compile.h"
#include "Format.h"
#include "PluginDevice.h"
#include "device/Device.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace arstro
{
namespace solaris
{
    bool levelRead(const Project &p, const std::string &name, std::string &strip)
    {
        static const std::string kTail = ".level";
        if (name.size() <= kTail.size() || name.compare(name.size() - kTail.size(), kTail.size(), kTail) != 0) return false;
        const std::string id = name.substr(0, name.size() - kTail.size());
        const Strip *s = p.strip(id);
        if (!s || s->kind == "vca") return false;
        strip = id;
        return true;
    }

    bool describeAddress(const Project &p, const std::string &address, AddressSpec &out, std::string &err)
    {
        out = AddressSpec{};
        const auto dot = address.find('.');
        if (dot == std::string::npos || dot == 0 || dot + 1 >= address.size())
        {
            err = "`" + address + "` is not an address (<node>.<field>)";
            return false;
        }
        out.node = address.substr(0, dot);
        out.field = address.substr(dot + 1);
        const std::string &f = out.field;
        if (out.node == "project")
        {
            if (f == "bpm") { err = "project.bpm is the start of the tempo map — its changes are `tempo add --at <b> --bpm <v> [--ramp]` (R-TEMPO-1)"; return false; }
            if (f != "masterGain") { err = "project." + f + " is not a number a formula can drive (project.masterGain is)"; return false; }
            out.kind = AddressSpec::MasterGain;
            out.owner = "Master";
            out.label = "Gain";
            out.unit = "dB";
            out.lo = -120;
            out.hi = 12;
            out.value = p.header.masterGain;
            return true;
        }
        if (const Knob *k = p.knob(out.node)) // R-CTRL-4
        {
            if (f != "value") { err = out.node + "." + f + " is not a number a formula can drive (a knob's value is)"; return false; }
            out.kind = AddressSpec::Knob;
            out.owner = k->name;
            out.label = "Knob";
            out.value = k->value;
            return true;
        }
        if (const Strip *s = p.strip(out.node))
        {
            out.owner = s->name;
            if (f == "gain") { out.kind = AddressSpec::StripGain; out.label = "Gain"; out.unit = "dB"; out.lo = -120; out.hi = 12; out.value = s->gain; return true; }
            if (f == "pan") { out.kind = AddressSpec::StripPan; out.label = "Pan"; out.lo = -1; out.hi = 1; out.value = s->pan; return true; }
            err = out.node + "." + f + " is not a number a formula can drive (a strip's gain and pan are)";
            return false;
        }
        for (const auto &sd : p.sends)
            if (sd.id == out.node)
            {
                if (f != "gain") { err = out.node + "." + f + " is not a number a formula can drive (a send's gain is)"; return false; }
                const Strip *from = p.strip(sd.from);
                out.kind = AddressSpec::SendGain;
                out.owner = from ? from->name : sd.from;
                const Strip *to = p.strip(sd.to);
                out.label = "Send to " + (to ? to->name : sd.to);
                out.unit = "dB";
                out.lo = -120;
                out.hi = 12;
                out.value = sd.gain;
                return true;
            }
        for (const auto &r : p.racks)
            for (const auto &d : r.devices)
            {
                if (d.id != out.node) continue;
                if (d.type == "vst3")
                {
                    // R-VST-6: another maker's plugin — a parameter is a number 0 … 1 by its id (its title is the plugin's)
                    uint32_t id = 0;
                    if (!pluginParamId(f, id)) { err = out.node + " (" + (d.pluginName.empty() ? std::string("a plugin") : d.pluginName) + ") has no parameter `" + f + "` — a plugin's are p<id>"; return false; }
                    out.kind = AddressSpec::DeviceParam;
                    out.masterRack = r.track == "master";
                    const Strip *s = p.strip(r.track);
                    out.owner = out.masterRack ? std::string("Master") : (s ? s->name : r.track);
                    out.label = f;
                    out.lo = 0;
                    out.hi = 1;
                    out.paramIndex = -1;
                    out.value = 0;
                    for (const auto &kv : d.params)
                        if (kv.first == f) parseNumber(kv.second, out.value);
                    return true;
                }
                const DeviceType *t = DeviceRegistry::find(d.type);
                if (!t) { err = out.node + " is a `" + d.type + "`, which this build does not know"; return false; }
                const int i = t->paramIndex(f);
                if (i < 0)
                {
                    err = out.node + " (" + t->label + ") has no parameter `" + f + "`";
                    return false;
                }
                const ParamSpec &ps = t->params[(size_t)i];
                if (ps.isChoice()) { err = out.node + "." + f + " is a choice, not a number a formula can drive"; return false; }
                out.kind = AddressSpec::DeviceParam;
                out.masterRack = r.track == "master";
                const Strip *s = p.strip(r.track);
                out.owner = out.masterRack ? std::string("Master") : (s ? s->name : r.track);
                out.label = ps.label;
                out.unit = ps.unit;
                out.lo = ps.min;
                out.hi = ps.max;
                out.integer = ps.integer;
                out.paramIndex = i;
                out.value = ps.def;
                for (const auto &kv : d.params)
                    if (kv.first == f) parseParam(ps, kv.second, out.value);
                return true;
            }
        err = "`" + out.node + "` is no strip, send, device, knob or `project`";
        return false;
    }

    std::vector<OrderedBinding> orderBindings(const Project &p, std::vector<std::string> &problems)
    {
        std::vector<OrderedBinding> all;
        for (const auto &b : p.bindings)
        {
            OrderedBinding ob;
            ob.binding = &b;
            std::string err;
            if (!describeAddress(p, b.address, ob.spec, err)) { problems.push_back(b.address + ": " + err); continue; }
            if (!parseFormula(b.formula, ob.formula, err)) { problems.push_back(b.address + ": formula `" + b.formula + "`: " + err); continue; }
            bool ok = true;
            for (const auto &name : ob.formula.names)
            {
                if (const Automation *a = p.automation(name))
                {
                    if (!a->of.empty()) // R-AUTO-14: a clip's own curve drives the automation it is a copy of
                    {
                        problems.push_back(b.address + ": formula `" + b.formula + "` reads " + name + ", a copy of " + a->of + "'s curve — read " + a->of +
                                           " (its clips, copies included, are what it plays)");
                        ok = false;
                        break;
                    }
                    ob.reads.push_back(name);
                    continue;
                }
                std::string heard;
                if (levelRead(p, name, heard)) { ob.reads.push_back(name); continue; } // R-AUTO-15: a strip's level
                AddressSpec other;
                std::string why;
                if (describeAddress(p, name, other, why)) { ob.reads.push_back(name); continue; }
                problems.push_back(b.address + ": formula `" + b.formula + "` reads `" + name + "`, which is no automation and no number (" + why + ")");
                ok = false;
                break;
            }
            if (ok) all.push_back(std::move(ob));
        }
        // a link reads an earlier binding: Kahn's order, ties in file order
        std::map<std::string, size_t> at;
        for (size_t i = 0; i < all.size(); ++i) at[all[i].binding->address] = i;
        std::vector<int> pending(all.size(), 0);
        std::vector<std::vector<size_t>> readers(all.size());
        for (size_t i = 0; i < all.size(); ++i)
            for (const auto &name : all[i].reads)
            {
                const auto it = at.find(name);
                if (it == at.end()) continue; // an automation or an unbound address: a value already known
                ++pending[i];
                readers[it->second].push_back(i);
            }
        std::vector<OrderedBinding> out;
        std::vector<bool> done(all.size(), false);
        for (bool progress = true; progress;)
        {
            progress = false;
            for (size_t i = 0; i < all.size(); ++i)
                if (!done[i] && pending[i] == 0)
                {
                    done[i] = true;
                    progress = true;
                    for (size_t r : readers[i]) --pending[r];
                    out.push_back(all[i]);
                }
        }
        std::string loop;
        for (size_t i = 0; i < all.size(); ++i)
            if (!done[i]) loop += (loop.empty() ? "" : " → ") + all[i].binding->address;
        for (size_t i = 0; i < all.size(); ++i)
            if (!done[i]) problems.push_back(all[i].binding->address + ": a loop of links (" + loop + ") — a value cannot depend on itself");
        return out;
    }

    double KnobRange::at(double x) const
    {
        engine::Expr e;
        for (double v : {from, to, x}) { engine::ExprOp o; o.num = v; e.ops.push_back(o); }
        engine::ExprOp f;
        f.kind = engine::ExprOp::Fn;
        f.fn = curve == "glide" ? engine::ExprOp::Glide : curve == "fade" ? engine::ExprOp::Fade : engine::ExprOp::Lerp;
        e.ops.push_back(f);
        return e.eval(nullptr); // the engine's own
    }

    double KnobRange::position(double v) const
    {
        const auto amp = [](double dB) { return std::pow(10.0, dB / 20.0); };
        double a = from, b = to;
        if (curve == "glide") { a = std::log(std::fabs(from)); b = std::log(std::fabs(to)); v = std::log(std::max(1e-12, std::fabs(v))); }
        if (curve == "fade") { a = amp(from); b = amp(to); v = amp(v); }
        return a == b ? 0.0 : std::clamp((v - a) / (b - a), 0.0, 1.0);
    }

    std::string KnobRange::formula() const
    {
        return "=" + curve + "(" + canonicalNumber(from) + ", " + canonicalNumber(to) + ", " + knob + ".value)";
    }

    bool knobRange(const std::string &formula, KnobRange &out)
    {
        using engine::ExprOp;
        ParsedFormula f;
        std::string err;
        if (!parseFormula(formula, f, err) || f.names.size() != 1 || f.expr.ops.size() < 4) return false;
        const auto &ops = f.expr.ops;
        size_t i = 0;
        const auto number = [&](double &v) {
            if (i >= ops.size() || ops[i].kind != ExprOp::Num) return false;
            v = ops[i++].num;
            while (i < ops.size() && ops[i].kind == ExprOp::Neg) { v = -v; ++i; }
            return true;
        };
        if (!number(out.from) || !number(out.to) || i + 2 != ops.size() || ops[i].kind != ExprOp::Var || ops[i].index >= 0 || ops[i + 1].kind != ExprOp::Fn) return false;
        const auto fn = ops[i + 1].fn;
        if (fn != ExprOp::Lerp && fn != ExprOp::Glide && fn != ExprOp::Fade) return false;
        const std::string &n = f.names[0];
        if (n.rfind("kn_", 0) != 0 || n.size() < 7 || n.compare(n.size() - 6, 6, ".value") != 0) return false;
        out.knob = n.substr(0, n.size() - 6);
        out.curve = fn == ExprOp::Glide ? "glide" : fn == ExprOp::Fade ? "fade" : "lerp";
        return true;
    }

    KnobRange rangeFor(const Project &p, const AddressSpec &sp)
    {
        KnobRange r;
        r.curve = "lerp";
        r.from = sp.lo;
        r.to = sp.hi;
        if (sp.kind == AddressSpec::StripGain || sp.kind == AddressSpec::SendGain || sp.kind == AddressSpec::MasterGain)
        {
            r.curve = "fade";
            r.to = sp.value > -60.0 ? sp.value : 0.0;
        }
        else if (sp.kind == AddressSpec::DeviceParam && sp.paramIndex >= 0 && sp.lo > 0.0)
            for (const auto &rack : p.racks)
                for (const auto &d : rack.devices)
                    if (d.id == sp.node)
                        if (const DeviceType *t = DeviceRegistry::find(d.type); t && t->params[(size_t)sp.paramIndex].logScale) r.curve = "glide";
        return r;
    }

    std::vector<Binding> knobBindings(const Project &p)
    {
        std::vector<std::string> problems;
        std::vector<Binding> out;
        std::set<std::string> moved, still; // moved by a knob alone; driven by anything else
        for (const auto &ob : orderBindings(p, problems)) // a link reads an earlier one
        {
            bool knob = false, other = false;
            for (const auto &o : ob.formula.expr.ops) other = other || (o.kind == engine::ExprOp::Var && o.index >= 0); // the clock
            for (const auto &n : ob.reads)
            {
                std::string heard;
                if (p.automation(n) || levelRead(p, n, heard) || still.count(n)) other = true;
                else if (moved.count(n) || p.knob(n.substr(0, n.find('.')))) knob = true;
            }
            if (knob && !other) { out.push_back(*ob.binding); moved.insert(ob.binding->address); }
            else still.insert(ob.binding->address);
        }
        return out;
    }

    bool checkBinding(const Project &p, const std::string &address, const std::string &formula, std::string &err)
    {
        Project q = p;
        if (Binding *b = q.binding(address)) b->formula = formula;
        else q.bindings.push_back(Binding{address, formula, {}, {}});
        std::vector<std::string> problems;
        orderBindings(q, problems);
        for (const auto &x : problems)
            if (x.compare(0, address.size() + 1, address + ":") == 0)
            {
                err = x.substr(address.size() + 2);
                return false;
            }
        return true;
    }
}
}
