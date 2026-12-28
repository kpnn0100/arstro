#include "svc/Spec.h"
#include "svc/Codec.h"
#include <charconv>
#include <cmath>
#include <set>

namespace arstro
{
namespace svc
{
    std::string Value::formatNumber(double v)
    {
        if (!std::isfinite(v)) return std::isnan(v) ? "nan" : v > 0 ? "inf" : "-inf";
        if (v == 0) return "0";  // and never "-0"
        char b[64];
        const double m = std::fabs(v);
        // Plain digits for everything a person would write that way: 100000, not 1e+05.
        const auto fmt = m >= 1e-5 && m < 1e15 ? std::chars_format::fixed : std::chars_format::general;
        const auto r = std::to_chars(b, b + sizeof b, v, fmt);
        return std::string(b, r.ptr);
    }

    static Field make(std::string name, Type t)
    {
        Field f;
        f.name = std::move(name);
        f.type = t;
        return f;
    }
    Field text(std::string name) { return make(std::move(name), Type::Text); }
    Field integer(std::string name) { return make(std::move(name), Type::Int); }
    Field number(std::string name) { return make(std::move(name), Type::Number); }
    Field boolean(std::string name) { return make(std::move(name), Type::Bool); }
    Field choice(std::string name, std::vector<std::string> legal)
    {
        Field f = make(std::move(name), Type::Choice);
        f.choices = std::move(legal);
        return f;
    }
    Field flag(std::string name)
    {
        Field f = make(std::move(name), Type::Bool);
        f.style = Style::Flag;
        f.required = false;
        return f;
    }

    template <class T>
    static const T *find(const std::vector<T> &v, const std::string &name)
    {
        for (const T &x : v)
            if (x.name == name) return &x;
        return nullptr;
    }
    const CommandSpec *Spec::command(const std::string &n) const { return find(commands, n); }
    const EventSpec *Spec::event(const std::string &n) const { return find(events, n); }
    const Field *Spec::setting(const std::string &n) const { return find(settings, n); }

    static std::string joined(const std::vector<std::string> &v)
    {
        std::string o;
        for (const std::string &s : v) o += (o.empty() ? "" : "|") + s;
        return o;
    }

    bool checkValue(const Field &f, const std::string &in, std::string &out, std::string &error)
    {
        const std::string who = f.name + ": '" + in + "' ";
        double v = 0;
        const char *b = in.data(), *e = in.data() + in.size();
        switch (f.type)
        {
        case Type::Text:
            out = in;
            return true;
        case Type::Bool:
            if (in == "true" || in == "on" || in == "1") out = "true";
            else if (in == "false" || in == "off" || in == "0") out = "false";
            else { error = who + "is not true|false"; return false; }
            return true;
        case Type::Choice:
            for (const std::string &c : f.choices)
                if (c == in) { out = in; return true; }
            error = who + "is not one of " + joined(f.choices);
            return false;
        case Type::Int:
        {
            int64_t n = 0;
            const auto r = std::from_chars(b, e, n);
            if (in.empty() || r.ec != std::errc() || r.ptr != e) { error = who + "is not a whole number"; return false; }
            out = std::to_string(n);
            v = (double)n;
            break;
        }
        case Type::Number:
        {
            const auto r = std::from_chars(b, e, v);
            if (in.empty() || r.ec != std::errc() || r.ptr != e || !std::isfinite(v)) { error = who + "is not a number"; return false; }
            out = Value(v).text;
            break;
        }
        }
        if ((f.hasMin && v < f.min) || (f.hasMax && v > f.max))
        {
            const std::string u = f.unitText.empty() ? "" : " " + f.unitText;
            error = who + (f.hasMax ? "is outside " + Value(f.min).text + " to " + Value(f.max).text : "is under " + Value(f.min).text) + u;
            return false;
        }
        return true;
    }

    // A name has to survive the grammar it is written in.
    static bool goodName(const std::string &n, bool words)
    {
        if (n.empty() || n.front() == ' ' || n.back() == ' ' || n.front() == '-') return false;
        for (char c : n)
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || (words && c == ' ')))
                return false;
        return n.find("  ") == std::string::npos;
    }

    static void checkFields(const std::string &where, const std::vector<Field> &fields, std::vector<std::string> &bad)
    {
        std::set<std::string> seen;
        for (const Field &f : fields)
        {
            const std::string at = where + " '" + f.name + "': ";
            if (!goodName(f.name, false)) bad.push_back(at + "a name is letters, digits, '-', '_' and '.'");
            if (!seen.insert(f.name).second) bad.push_back(at + "declared twice");
            if (f.type == Type::Choice && f.choices.empty()) bad.push_back(at + "a choice with no legal values");
            if (f.hasMin && f.hasMax && f.min > f.max) bad.push_back(at + "the range is empty");
            std::string out, err;
            if (f.hasDef && !checkValue(f, f.defText, out, err)) bad.push_back(where + " default " + err);
        }
    }

    std::vector<std::string> checkSpec(const Spec &s)
    {
        std::vector<std::string> bad;
        if (!goodName(s.name, false)) bad.push_back("service '" + s.name + "': a name is letters, digits, '-', '_' and '.'");
        std::set<std::string> seen;
        for (const CommandSpec &c : s.commands)
        {
            const std::string where = "command '" + c.name + "'";
            if (!goodName(c.name, true)) bad.push_back(where + ": a name is words of letters, digits, '-', '_' and '.'");
            if (!seen.insert(c.name).second) bad.push_back(where + ": declared twice");
            checkFields(where + " argument", c.args, bad);
            bool optional = false, rest = false;
            for (const Field &f : c.args)
            {
                if (f.style != Style::Positional)
                {
                    if (f.rest) bad.push_back(where + " argument '" + f.name + "': only a positional argument can be many");
                    continue;
                }
                if (rest) bad.push_back(where + " argument '" + f.name + "': comes after one that takes every word");
                if (optional && f.required) bad.push_back(where + " argument '" + f.name + "': required after an optional one");
                optional = optional || !f.required;
                rest = rest || f.rest;
            }
        }
        seen.clear();
        for (const EventSpec &e : s.events)
        {
            const std::string where = "event '" + e.name + "'";
            if (!goodName(e.name, false)) bad.push_back(where + ": a name is letters, digits, '-', '_' and '.'");
            if (!seen.insert(e.name).second) bad.push_back(where + ": declared twice");
            checkFields(where + " field", e.fields, bad);
        }
        // `get` reads the model, the settings and the lists by one name.
        std::vector<Field> keys = s.model;
        keys.insert(keys.end(), s.settings.begin(), s.settings.end());
        for (const ListSpec &l : s.lists)
        {
            keys.push_back(text(l.name));
            checkFields("list '" + l.name + "' field", l.fields, bad);
        }
        checkFields("key", keys, bad);
        for (const Field &f : s.settings)
            if (!f.hasDef) bad.push_back("key '" + f.name + "': a settable key needs a default");
        return bad;
    }

    std::string grammar(const Field &f)
    {
        std::string v = f.type == Type::Choice ? joined(f.choices) : f.type == Type::Bool ? "true|false" : "";
        if (v.empty())
            v = f.style == Style::Positional ? "<" + f.name + ">" : f.type == Type::Text ? "<text>" : "<n>";
        std::string o = f.style == Style::Flag ? "--" + f.name : f.style == Style::Key ? f.name + "=" + v : v;
        if (f.rest) o += " ...";
        return f.required ? o : "[" + o + "]";
    }
    std::string grammar(const CommandSpec &c)
    {
        if (c.setsKeys) return "<key>=<value> ...";
        std::string o;
        for (const Field &f : c.args) o += (o.empty() ? "" : " ") + grammar(f);
        return o;
    }
    std::string grammar(const EventSpec &e)
    {
        std::string o;
        for (const Field &f : e.fields) o += (o.empty() ? "" : " ") + grammar(f.key());
        return o;
    }
}
}
