/*
 *  synos.settings — Row: what a page says, as plain data (R-SET-20).
 *
 *  A page is a list of groups and a group is a list of rows. A row knows what it shows and, when it
 *  can be changed, the command line that changes it. Nothing here knows a window or a socket: the
 *  view draws rows, `Pages` makes them, `Pending` marks the ones that wait for an answer.
 */
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace settings
{
    struct Option
    {
        std::string value, label;
        bool enabled = true;
    };

    enum class Tone { None, Good, Warn, Bad, Unknown };

    struct Row
    {
        enum class Kind
        {
            Value,     // a title and a word at the right
            Switch,
            Radio,     // one of several rows; `on` when it is the chosen one
            Button,    // a title and a button at the right
            Check,     // a coloured mark: one line of a report
            Choice,    // a few values side by side
            Chips,     // many values, wrapped
            Swatches,  // colours
            Slider,
            Stepper,   // a number with - and +
            Stats,     // a strip of numbers
            Bar,       // how full something is
            Text,      // a paragraph
            Code,      // lines to read or copy, in the fixed-width face
            Keys       // a piano keyboard: which keys are down (`notes`)
        };

        Kind kind = Kind::Value;
        std::string id;     // its own on its page; the same row keeps the same id
        std::string title;
        std::string sub;    // the second line; for a disabled row, why
        std::string icon;   // a name from view/Icons.h, or empty
        std::string value;  // the word at the right, or the button's label
        bool mono = false;  // `value` is a number
        bool enabled = true;
        bool on = false;               // Switch, Radio
        Tone tone = Tone::None;        // Check
        std::vector<Option> options;   // Choice, Chips, Swatches
        std::string current;           // ... the one in use; empty when it is none of them
        double number = 0, min = 0, max = 1, step = 0;  // Slider, Stepper; Bar: number of 0..1
        int decimals = 0;
        std::vector<std::pair<std::string, std::string>> stats;  // Stats: the figure, what it is
        std::vector<std::string> lines;                          // Code
        bool typed = false;            // Button: the new value is typed, in the shell's text dialog
        std::string text, hint;        // ... what is there now, and what an empty field says
        bool secret = false;           // ... and it is a password: hidden while it is typed, kept nowhere
        std::vector<std::pair<int, int>> notes;  // Keys: note and velocity
        bool lively = false;           // Bar: it follows a hand, so it hardly eases
        bool centred = false;          // Bar: it fills from the middle

        // ── Button: a second, smaller one that takes something away. It asks first. ──
        std::string moreLine;                    // its command; empty: there is none
        std::string moreTitle, moreBody, moreOk; // the question

        // ── changing it ──
        std::string to;       // audio, video, clock, control, guard, net, shell — or app: Settings itself
        std::string line;     // the command; {} is the new value, quoted when it must be
        std::string lineOff;  // Switch: the command for off, when it is another one
        bool asks = false;    // the service's `ok` only means asked: wait until the value is there

        // ── set by Pending ──
        bool pending = false;
        std::string wanted;   // the value that was asked for
        std::string error;    // why it did not happen, in the service's words
    };

    struct Group
    {
        std::string id, title;
        std::vector<Row> rows;
    };

    struct Page
    {
        std::string id, title, intro;
        std::vector<Group> groups;
        Row *find(const std::string &row);
        const Row *find(const std::string &row) const;
    };

    /** `v` with the row's number of decimals: the form in which it is sent and compared. */
    std::string formatNumber(double v, int decimals);
    /** Everything a page shows, as one text: two pages with the same text look the same. */
    std::string textOf(const Page &p);
    /** What the row shows now, in the form an action gives: "true", "48000", "120.0". */
    std::string currentValue(const Row &r);
    /** The command line that gives the row this value. "" when the row cannot do that. */
    std::string commandFor(const Row &r, const std::string &value);
}
}
