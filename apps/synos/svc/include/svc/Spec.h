/*
 *  synos_svc — Spec: the tables a service is described by (R-SVC-1).
 *
 *  One type, Field, describes a command's argument, an event's field, a model field and a settable
 *  key alike. The parser, the dumps and the API document all read these tables and nothing else.
 *
 *      number("tempo").unit("bpm").range(20, 300).def("120").help("Beats per minute.")
 *      choice("mode", {"internal", "midi"}).key().optional()
 */
#pragma once
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace arstro
{
namespace svc
{
    enum class Type { Text, Int, Number, Bool, Choice };
    /** How an argument is written in a command line: `x`, `name=x` or `--name`. */
    enum class Style { Positional, Key, Flag };

    /** A value on its way into the text form. Numbers keep every digit they need and no more. */
    struct Value
    {
        std::string text;
        Value() = default;
        Value(const char *s) : text(s) {}
        Value(std::string s) : text(std::move(s)) {}
        template <class T, class = std::enable_if_t<std::is_arithmetic<T>::value>>
        Value(T v)
        {
            if constexpr (std::is_same<T, bool>::value) text = v ? "true" : "false";
            else if constexpr (std::is_integral<T>::value) text = std::to_string(v);
            else text = formatNumber((double)v);
        }
        static std::string formatNumber(double v);
    };

    using Pairs = std::vector<std::pair<std::string, Value>>;

    struct Field
    {
        std::string name;
        Type type = Type::Text;
        std::vector<std::string> choices;  // Type::Choice: the legal values
        std::string unitText, helpText, defText;
        double min = 0, max = 0;
        bool hasMin = false, hasMax = false, hasDef = false;
        bool required = true;
        bool rest = false;                 // the last positional argument, repeated
        bool isVolatile = false;           // model only: left out of the stable dump
        Style style = Style::Positional;

        Field unit(std::string u) const { Field f = *this; f.unitText = std::move(u); return f; }
        Field help(std::string h) const { Field f = *this; f.helpText = std::move(h); return f; }
        Field range(double lo, double hi) const { Field f = *this; f.min = lo; f.max = hi; f.hasMin = f.hasMax = true; return f; }
        Field atLeast(double lo) const { Field f = *this; f.min = lo; f.hasMin = true; return f; }
        /** The value when it is not given. An argument with a default is optional. */
        Field def(Value v) const { Field f = *this; f.defText = v.text; f.hasDef = true; f.required = false; return f; }
        /** May be left out. Args::has() tells; an event may omit the field. */
        Field optional() const { Field f = *this; f.required = false; return f; }
        /** Written `name=value`, in any order. */
        Field key() const { Field f = *this; f.style = Style::Key; return f; }
        /** The last positional argument may be given many times: Args::list(). */
        Field many() const { Field f = *this; f.rest = true; return f; }
        /** Model: depends on WHEN the dump is taken (a position, a load, a counter), so `state`
         *  leaves it out and `state --full` and `get` show it (R-SVC-8). */
        Field transient() const { Field f = *this; f.isVolatile = true; return f; }
    };

    Field text(std::string name);
    Field integer(std::string name);
    Field number(std::string name);
    Field boolean(std::string name);
    Field choice(std::string name, std::vector<std::string> legal);
    /** A command argument written `--name`: true when present. */
    Field flag(std::string name);

    struct CommandSpec
    {
        std::string name;          // the leading words, e.g. "transport start"
        std::vector<Field> args;
        std::string help;
        bool setsKeys = false;     // `set`: the arguments are the settable keys
        bool query = false;        // only reads: does not clear lastError
    };
    struct EventSpec
    {
        std::string name;
        std::vector<Field> fields;
        std::string help;
    };
    /** A list of like things in the model: one line `name field=value ...` for each. */
    struct ListSpec
    {
        std::string name;
        std::vector<Field> fields;
        std::string help;
    };

    /** Everything one service understands and says. Filled by Service; read by the codec and the
     *  document. */
    struct Spec
    {
        std::string name, version, help;
        std::vector<CommandSpec> commands;
        std::vector<EventSpec> events;
        std::vector<Field> model;
        std::vector<ListSpec> lists;
        std::vector<Field> settings;

        const CommandSpec *command(const std::string &name) const;
        const EventSpec *event(const std::string &name) const;
        const Field *setting(const std::string &key) const;
    };

    /** Check one value against a field and put it in its canonical form ("on" -> "true",
     *  "048" -> "48"). On failure `error` names the field, the value and what is legal. */
    bool checkValue(const Field &f, const std::string &in, std::string &out, std::string &error);

    /** What is wrong with the tables themselves; empty when nothing is (R-SVC-4). */
    std::vector<std::string> checkSpec(const Spec &s);

    /** `<bpm>`, `mode=internal|midi`, `[--json]`: one argument in a grammar line. */
    std::string grammar(const Field &f);
    std::string grammar(const CommandSpec &c);
    std::string grammar(const EventSpec &e);

    /** The generated API document (R-SVC-9). */
    std::string apiMarkdown(const Spec &s);
    std::string apiJson(const Spec &s);
}
}
