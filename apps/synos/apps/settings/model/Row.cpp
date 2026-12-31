#include "Row.h"
#include "svc/Codec.h"
#include <cstdio>

namespace arstro
{
namespace settings
{
    const Row *Page::find(const std::string &row) const
    {
        for (const Group &g : groups)
            for (const Row &r : g.rows)
                if (r.id == row) return &r;
        return nullptr;
    }
    Row *Page::find(const std::string &row) { return const_cast<Row *>(static_cast<const Page *>(this)->find(row)); }

    std::string formatNumber(double v, int decimals)
    {
        char b[48];
        std::snprintf(b, sizeof b, "%.*f", decimals, v);
        // "-0" is what rounding a small negative number gives; nobody asks for it.
        if (std::string(b).find_first_not_of("-0.") == std::string::npos && b[0] == '-') return b + 1;
        return b;
    }

    std::string textOf(const Page &p)
    {
        std::string s;
        const auto add = [&s](const std::string &x) { s += x; s += '\x1f'; };
        for (const std::string *x : {&p.id, &p.title, &p.intro}) add(*x);
        for (const Group &g : p.groups)
        {
            add("[" + g.id);
            add(g.title);
            for (const Row &r : g.rows)
            {
                for (const std::string *x : {&r.id, &r.title, &r.sub, &r.icon, &r.value, &r.current, &r.text, &r.to, &r.line, &r.lineOff, &r.error, &r.moreLine}) add(*x);
                if (!r.secret) add(r.wanted);
                for (const auto &n : r.notes) add(std::to_string(n.first) + ":" + std::to_string(n.second));
                add(std::string{(char)('a' + (int)r.kind), (char)('a' + (int)r.tone), r.enabled ? '1' : '0', r.on ? '1' : '0', r.pending ? '1' : '0'});
                for (const double v : {r.number, r.min, r.max, r.step}) add(formatNumber(v, 3));
                for (const Option &o : r.options) { add(o.value); add(o.label); add(o.enabled ? "1" : "0"); }
                for (const auto &x : r.stats) { add(x.first); add(x.second); }
                for (const std::string &l : r.lines) add(l);
            }
        }
        return s;
    }

    std::string currentValue(const Row &r)
    {
        switch (r.kind)
        {
        case Row::Kind::Switch:
        case Row::Kind::Radio: return r.on ? "true" : "false";
        case Row::Kind::Slider:
        case Row::Kind::Stepper: return formatNumber(r.number, r.decimals);
        case Row::Kind::Choice:
        case Row::Kind::Chips:
        case Row::Kind::Swatches: return r.current;
        case Row::Kind::Button: return r.typed ? r.text : "";
        default: return "";
        }
    }

    std::string commandFor(const Row &r, const std::string &value)
    {
        if (!r.enabled || r.to.empty()) return "";
        const bool off = r.kind == Row::Kind::Switch && value == "false" && !r.lineOff.empty();
        std::string line = off ? r.lineOff : r.line;
        const size_t at = line.find("{}");
        if (at != std::string::npos) line.replace(at, 2, svc::quoteValue(value));
        return line;
    }
}
}
