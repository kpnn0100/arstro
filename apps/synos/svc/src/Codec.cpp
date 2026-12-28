#include "svc/Codec.h"
#include <algorithm>
#include <charconv>

namespace arstro
{
namespace svc
{
    // ── words ────────────────────────────────────────────────────────────────────────────────
    namespace
    {
        struct Word
        {
            std::string text;
            bool quoted = false;                 // began with a quote: a plain value, whatever it holds
            size_t eq = std::string::npos;       // the first '=' written outside quotes
        };

        bool split(const std::string &line, std::vector<Word> &words, std::string &error)
        {
            Word cur;
            bool in = false, any = false;
            for (size_t i = 0; i < line.size(); ++i)
            {
                const char c = line[i];
                if (in)
                {
                    if (c == '\\' && i + 1 < line.size())
                    {
                        const char n = line[++i];
                        cur.text += n == 'n' ? '\n' : n == 'r' ? '\r' : n == 't' ? '\t' : n;
                    }
                    else if (c == '"') in = false;
                    else cur.text += c;
                }
                else if (c == '"')
                {
                    if (!any) cur.quoted = true;
                    in = any = true;
                }
                else if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                {
                    if (any) words.push_back(cur);
                    cur = Word{};
                    any = false;
                }
                else
                {
                    if (c == '=' && !cur.quoted && cur.eq == std::string::npos) cur.eq = cur.text.size();
                    cur.text += c;
                    any = true;
                }
            }
            if (in) { error = "a quote is not closed"; return false; }
            if (any) words.push_back(cur);
            return true;
        }

        const std::string *lookup(const std::vector<std::pair<std::string, std::string>> &v, const std::string &name)
        {
            for (const auto &p : v)
                if (p.first == name) return &p.second;
            return nullptr;
        }
        double toNumber(const std::string &s, double otherwise)
        {
            double v = 0;
            const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
            return r.ec == std::errc() && !s.empty() && r.ptr == s.data() + s.size() ? v : otherwise;
        }
        bool startsWith(const std::string &s, const char *p) { return s.rfind(p, 0) == 0; }
    }

    std::string quoteValue(const std::string &v)
    {
        // A leading '-' is quoted too, so a value "--x" is never read as a flag; a number is not.
        bool need = v.empty() || startsWith(v, "--");
        for (char c : v)
            if (c == ' ' || c == '"' || c == '\t' || c == '=' || c == '\n' || c == '\r') need = true;
        if (!need) return v;
        std::string o = "\"";
        for (char c : v)
        {
            if (c == '\n') o += "\\n";
            else if (c == '\r') o += "\\r";
            else if (c == '\t') o += "\\t";
            else
            {
                if (c == '"' || c == '\\') o += '\\';
                o += c;
            }
        }
        return o + "\"";
    }

    // ── arguments ────────────────────────────────────────────────────────────────────────────
    bool Args::has(const std::string &n) const { return lookup(given, n) != nullptr; }
    std::string Args::text(const std::string &n) const
    {
        const std::string *v = lookup(given, n);
        if (!v) v = lookup(defaults, n);
        return v ? *v : "";
    }
    double Args::number(const std::string &n) const { return toNumber(text(n), 0); }
    int64_t Args::integer(const std::string &n) const
    {
        const std::string s = text(n);
        int64_t v = 0;
        std::from_chars(s.data(), s.data() + s.size(), v);
        return v;
    }
    bool Args::flag(const std::string &n) const { return text(n) == "true"; }
    std::vector<std::string> Args::list(const std::string &n) const
    {
        std::vector<std::string> out;
        for (const auto &p : given)
            if (p.first == n) out.push_back(p.second);
        if (out.empty())
            if (const std::string *d = lookup(defaults, n)) out.push_back(*d);
        return out;
    }

    // ── commands ─────────────────────────────────────────────────────────────────────────────
    static std::string names(const std::vector<const Field *> &fields, const char *before)
    {
        std::string o;
        for (const Field *f : fields) o += (o.empty() ? "" : ", ") + (before + f->name);
        return o;
    }

    bool parseCommand(const Spec &spec, const std::string &line, Command &out, std::string &error)
    {
        std::vector<Word> w;
        if (!split(line, w, error)) return false;
        if (w.empty()) { error = "empty command"; return false; }

        // The longest name wins, so "take start" is not read as "take" with an argument.
        const CommandSpec *cmd = nullptr;
        size_t used = 0;
        std::string near;
        for (const CommandSpec &c : spec.commands)
        {
            std::vector<Word> n;
            std::string ignored;
            split(c.name, n, ignored);
            if (n[0].text == w[0].text) near += (near.empty() ? "" : ", ") + c.name;
            if (n.size() > w.size() || n.size() <= used) continue;
            bool same = true;
            for (size_t i = 0; i < n.size(); ++i) same = same && n[i].text == w[i].text;
            if (same) { cmd = &c; used = n.size(); }
        }
        if (!cmd)
        {
            error = near.empty() ? "unknown command '" + w[0].text + "' — see help"
                                 : "unknown command '" + line + "' — there is " + near;
            return false;
        }
        out = Command{};
        out.spec = cmd;
        const std::string usage = " — usage: " + cmd->name + (grammar(*cmd).empty() ? "" : " " + grammar(*cmd));

        std::vector<const Field *> positional, keys, flags;
        if (cmd->setsKeys)
            for (const Field &f : spec.settings) keys.push_back(&f);
        for (const Field &f : cmd->args)
            (f.style == Style::Positional ? positional : f.style == Style::Key ? keys : flags).push_back(&f);
        const auto named = [](const std::vector<const Field *> &v, const std::string &n) -> const Field * {
            for (const Field *f : v)
                if (f->name == n) return f;
            return nullptr;
        };

        size_t pos = 0;
        for (size_t i = used; i < w.size(); ++i)
        {
            const Word &a = w[i];
            const Field *f = nullptr;
            std::string raw = a.text;
            if (!a.quoted && startsWith(a.text, "--"))
            {
                f = named(flags, a.text.substr(2));
                if (!f) { error = "unknown flag '" + a.text + "'" + usage; return false; }
                raw = "true";
            }
            else if (a.eq != std::string::npos)
            {
                const std::string k = a.text.substr(0, a.eq);
                f = named(keys, k);
                if (!f)
                {
                    error = "unknown key '" + k + "'" + (keys.empty() ? usage : " — keys: " + names(keys, ""));
                    return false;
                }
                raw = a.text.substr(a.eq + 1);
            }
            else if (cmd->setsKeys) { error = "expected key=value, got '" + a.text + "'"; return false; }
            else if (pos < positional.size())
            {
                f = positional[pos];
                if (!f->rest) ++pos;
            }
            else { error = "unexpected argument '" + a.text + "'" + usage; return false; }

            if (!f->rest && out.args.has(f->name)) { error = "'" + f->name + "' is given twice"; return false; }
            std::string value;
            if (!checkValue(*f, raw, value, error)) return false;
            out.args.given.emplace_back(f->name, value);
        }
        if (cmd->setsKeys && out.args.given.empty()) { error = "nothing to set" + usage; return false; }
        for (const Field &f : cmd->args)
        {
            if (out.args.has(f.name)) continue;
            if (f.required) { error = "missing " + grammar(f) + usage; return false; }
            std::string v, ignored;
            if (f.hasDef && checkValue(f, f.defText, v, ignored)) out.args.defaults.emplace_back(f.name, v);
        }
        return true;
    }

    std::string formatCommand(const Command &c)
    {
        if (!c.spec) return "";
        std::string o = c.spec->name;
        for (const auto &p : c.args.given)
        {
            const Field *f = nullptr;
            for (const Field &x : c.spec->args)
                if (x.name == p.first) f = &x;
            if (f && f->style == Style::Flag) o += " --" + p.first;
            else if (f && f->style == Style::Positional) o += " " + quoteValue(p.second);
            else o += " " + p.first + "=" + quoteValue(p.second);
        }
        return o;
    }

    // ── records ──────────────────────────────────────────────────────────────────────────────
    bool Record::has(const std::string &k) const { return lookup(fields, k) != nullptr; }
    std::string Record::text(const std::string &k) const
    {
        const std::string *v = lookup(fields, k);
        return v ? *v : "";
    }
    double Record::number(const std::string &k, double otherwise) const { return toNumber(text(k), otherwise); }
    bool Record::flag(const std::string &k) const { return text(k) == "true"; }

    std::string formatRecord(const Record &r)
    {
        std::string o = r.name;
        for (const auto &f : r.fields) o += (o.empty() ? "" : " ") + f.first + "=" + quoteValue(f.second);
        return o;
    }

    bool parseRecord(const std::string &line, Record &out)
    {
        out = Record{};
        std::vector<Word> w;
        std::string ignored;
        if (!split(line, w, ignored) || w.empty()) return false;
        size_t i = 0;
        if (w[0].eq == std::string::npos) out.name = w[i++].text;
        for (; i < w.size(); ++i)
        {
            if (w[i].eq == std::string::npos) return false;
            out.fields.emplace_back(w[i].text.substr(0, w[i].eq), w[i].text.substr(w[i].eq + 1));
        }
        return true;
    }

    bool makeEvent(const Spec &spec, const std::string &name, const Pairs &fields, Event &out, std::string &error)
    {
        const EventSpec *e = spec.event(name);
        if (!e) { error = "undeclared event '" + name + "'"; return false; }
        out = Event{};
        out.name = name;
        for (const auto &p : fields)
            if (std::none_of(e->fields.begin(), e->fields.end(), [&](const Field &f) { return f.name == p.first; }))
            {
                error = "event '" + name + "' has no field '" + p.first + "'";
                return false;
            }
        // In the order of the table, whatever order the caller used: the line shape is an interface.
        for (const Field &f : e->fields)
        {
            const auto p = std::find_if(fields.begin(), fields.end(), [&](const auto &x) { return x.first == f.name; });
            if (p == fields.end())
            {
                if (!f.required) continue;
                error = "event '" + name + "' needs the field '" + f.name + "'";
                return false;
            }
            std::string v;
            if (!checkValue(f, p->second.text, v, error)) { error = "event '" + name + "' " + error; return false; }
            out.fields.emplace_back(f.name, v);
        }
        return true;
    }

    // ── the wire ─────────────────────────────────────────────────────────────────────────────
    std::string encodeReply(const std::vector<std::string> &lines, bool ok, const std::string &error)
    {
        std::string o;
        const auto put = [&o](const std::string &l) {
            if (l == "ok" || startsWith(l, "error:") || startsWith(l, "[evt] ") || startsWith(l, "\\")) o += '\\';
            o += l + "\n";
        };
        for (const std::string &l : lines)
        {
            size_t at = 0;
            for (size_t nl; (nl = l.find('\n', at)) != std::string::npos; at = nl + 1) put(l.substr(at, nl - at));
            put(l.substr(at));
        }
        if (ok) return o + "ok\n";
        std::string e = error;
        for (char &c : e)
            if (c == '\n' || c == '\r') c = ' ';
        return o + "error: " + e + "\n";
    }

    WireLine decodeLine(const std::string &line, std::string &content)
    {
        if (line == "ok") { content.clear(); return WireLine::Ok; }
        if (startsWith(line, "error:")) { content = line.substr(line.size() > 6 && line[6] == ' ' ? 7 : 6); return WireLine::Error; }
        if (startsWith(line, "[evt] ")) { content = line.substr(6); return WireLine::Event; }
        content = startsWith(line, "\\") ? line.substr(1) : line;
        return WireLine::Payload;
    }
}
}
