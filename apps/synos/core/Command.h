/*
 *  synos-shell — Command and Event: the one way in and the one way out (R-CORE-2, R-CORE-3).
 *
 *  Both are described by a TABLE (commandSpecs / eventSpecs / settingSpecs). The parser, the
 *  formatter and the API document are all generated from those tables, so the document cannot
 *  name a command the shell does not have, and a new command cannot be reachable without being
 *  documented (arstro.rule §5).
 */
#pragma once
#include "Navigator.h"
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace shell
{
    enum class CommandKind
    {
        AppLaunch, AppClose, AppsRescan,
        NavHome, NavBack, NavRecents,
        TaskFocus, TaskConnected, TaskExited, TaskBackUnhandled,
        ShadeOpen, ShadeClose, ShadeToggle,
        Set,
        NotifyPost, NotifyDismiss, NotifyClear,
        Touch, Screen,
        // R-SYNOS-6 (2026-12-28): Live mode, lock, agent, toast, dialog, the media cards
        Live, Lock, Unlock,
        AgentAttach, AgentDetach,
        ToastShow, DialogAsk, DialogAnswer,
        CardOpen, Transport,
        ServiceReport, DisplayReport, BatteryReport, ShadeExtent, Tick,
        // R-TEXT, R-KEYB (2026-12-28): the keyboard and the text field that has the focus
        KeyboardShow, KeyboardHide, KeyboardKey, KeyboardType, KeyboardLayout,
        HardwareKey, HardwareType,
        TextFocus, TextBlur, TextReport, TextSelect
    };

    /** Who a line comes from. An agent may be refused what a person may do (R-LIVE-6). */
    enum class Origin { User, Agent };

    /** How a command's arguments are written; one parser per shape, shared by every command. */
    enum class ArgShape { None, Id, IdPage, Number, Fields, Touch, Size, OnOff, Answer, Time, Text };

    struct CommandSpec
    {
        CommandKind kind;
        const char *name;   // the leading words, e.g. "app launch"
        ArgShape shape;
        const char *args;   // the grammar of what follows, for the API document
        const char *help;
    };

    using Fields = std::vector<std::pair<std::string, std::string>>;

    struct Command
    {
        CommandKind kind = CommandKind::NavHome;
        Origin origin = Origin::User;
        std::string id;      // ArgShape::Id, IdPage; the answer of ArgShape::Answer; the text of Text
        std::string page;    // ArgShape::IdPage, "" when none was given
        int number = 0;      // ArgShape::Number, Answer
        bool on = false;     // ArgShape::OnOff
        double timeMs = 0;   // ArgShape::Time
        Fields fields;       // ArgShape::Fields
        TouchSample touch;   // ArgShape::Touch
        double w = 0, h = 0; // ArgShape::Size
    };

    const std::vector<CommandSpec> &commandSpecs();
    /** Take a leading `--origin user|agent` off `line` (R-LIVE-6). False: it names no known origin. */
    bool takeOrigin(std::string &line, Origin &origin, std::string &error);

    /** What a running shell's control socket and script understand besides the commands. They act on
     *  the host (frames, scripted fingers), so the service does not run them, but it documents them
     *  and decides which of them an agent may use in Live mode. */
    struct VerbSpec
    {
        const char *name;
        const char *args;
        bool query;      // only looks; changes nothing
        const char *help;
    };
    const std::vector<VerbSpec> &hostVerbSpecs();

    /** Parse one text line. On failure returns false and `error` names what was not understood. */
    bool parseCommand(const std::string &line, Command &out, std::string &error);
    std::string formatCommand(const Command &c);

    struct Event
    {
        std::string name;
        Fields fields;
    };
    struct EventSpec
    {
        const char *name;
        const char *fields;
        const char *help;
    };
    const std::vector<EventSpec> &eventSpecs();
    /** `name key=value ...` — the line the journal records, a socket sends and a test matches. */
    std::string formatEvent(const Event &e);

    struct SettingSpec
    {
        const char *key;
        const char *type;   // "bool" | "number" | "color" | "text" | "choice" | "info" (told by the host, never set)
        const char *def;
        double min, max;    // number only
        const char *help;
        const char *choices = "";  // choice only: "a|b"
    };
    const std::vector<SettingSpec> &settingSpecs();

    /** Quote a value for the text grammar when it holds a space, a quote or nothing at all. */
    std::string quoteValue(const std::string &v);
    /** Split a line into words, honouring "double quotes" and key="quoted value". */
    std::vector<std::string> splitWords(const std::string &line);
}
}
