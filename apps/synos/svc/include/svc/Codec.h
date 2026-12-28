/*
 *  synos_svc — Codec: text lines <-> commands and records (R-SVC-2, R-SVC-3), and the framing of a
 *  reply on the socket (R-SVC-12).
 *
 *  A record is `name key=value ...`: an event, or one line of `state`. A line with no name
 *  (`tempo=120`) is a record whose name is empty, so one function reads everything a service says.
 */
#pragma once
#include "svc/Spec.h"

namespace arstro
{
namespace svc
{
    /** The arguments of a command, already checked: a number here IS a number in its range. */
    class Args
    {
    public:
        bool has(const std::string &name) const;
        /** The value, or the default from the table, or "" / 0 / false. */
        std::string text(const std::string &name) const;
        double number(const std::string &name) const;
        int64_t integer(const std::string &name) const;
        bool flag(const std::string &name) const;
        /** Every value of a many() argument. */
        std::vector<std::string> list(const std::string &name) const;

        /** In the order given; for `set`, the keys to change. Defaults are not in here. */
        std::vector<std::pair<std::string, std::string>> given;
        std::vector<std::pair<std::string, std::string>> defaults;
    };

    struct Command
    {
        const CommandSpec *spec = nullptr;  // points into the Spec it was parsed with
        Args args;
    };

    bool parseCommand(const Spec &spec, const std::string &line, Command &out, std::string &error);
    std::string formatCommand(const Command &c);

    struct Record
    {
        std::string name;
        std::vector<std::pair<std::string, std::string>> fields;
        bool has(const std::string &key) const;
        std::string text(const std::string &key) const;     // "" when absent
        double number(const std::string &key, double otherwise = 0) const;
        bool flag(const std::string &key) const;            // "true"
    };
    using Event = Record;

    /** `name key=value ...` */
    std::string formatRecord(const Record &r);
    bool parseRecord(const std::string &line, Record &out);

    /** Build an event from its table: every field declared, legal, and the required ones present. */
    bool makeEvent(const Spec &spec, const std::string &name, const Pairs &fields, Event &out, std::string &error);

    /** Quote a value when the grammar needs it. A line break becomes \n, so it stays one line. */
    std::string quoteValue(const std::string &v);

    // ── the wire ─────────────────────────────────────────────────────────────────────────────
    //   payload lines, then `ok` or `error: <message>`; `[evt] ...` lines only between replies.
    //   A payload line that could be read as one of those, or starts with a backslash, is sent with
    //   one backslash in front, and the client takes one off.
    std::string encodeReply(const std::vector<std::string> &lines, bool ok, const std::string &error);
    enum class WireLine { Payload, Ok, Error, Event };
    /** Classify one received line; `content` is the payload, the message or the event text. */
    WireLine decodeLine(const std::string &line, std::string &content);
}
}
