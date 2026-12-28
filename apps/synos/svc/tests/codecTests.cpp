#include "Check.h"
#include <limits>
using namespace arstro::svc;

static std::string refused(Rig &r, const std::string &line)
{
    Command c;
    std::string e;
    return parseCommand(r.svc.spec(), line, c, e) ? "(accepted)" : e;
}

static void test_round_trip()
{
    Rig r;
    // Each pair: what a person may type, and the one form it is written back in.
    const std::pair<const char *, const char *> cases[] = {
        {"go 120", "go 120"},
        {"  go   120.50  mode=midi --fast", "go 120.5 mode=midi --fast"},
        {"go mode=midi 100000e-3 note=\"two words\"", "go mode=midi 100 note=\"two words\""},
        {"go back", "go back"},
        {"open \"a=b\"", "open \"a=b\""},
        {"open \"--fast\"", "open \"--fast\""},
        {"open \"\"", "open \"\""},
        {"open \"q\\\" b\\\\ n\\n\"", "open \"q\\\" b\\\\ n\\n\""},
        {"echo a b \"c d\"", "echo a b \"c d\""},
        {"set gain=-3 mute=on label=\"x=y z\"", "set gain=-3 mute=true label=\"x=y z\""},
        {"api --json", "api --json"},
    };
    for (const auto &k : cases)
    {
        Command c, again;
        std::string e;
        CHECK(parseCommand(r.svc.spec(), k.first, c, e));
        CHECK_EQ(e, "");
        CHECK_EQ(formatCommand(c), k.second);
        CHECK(parseCommand(r.svc.spec(), formatCommand(c), again, e));
        CHECK(again.spec == c.spec && again.args.given == c.args.given);
    }
    Command c;
    std::string e;
    parseCommand(r.svc.spec(), "open \"q\\\" b\\\\ n\\n\"", c, e);
    CHECK_EQ(c.args.text("path"), "q\" b\\ n\n");
    parseCommand(r.svc.spec(), "go 90", c, e);
    CHECK_EQ(c.args.text("mode"), "internal");
    CHECK(!c.args.has("mode") && !c.args.flag("fast") && !c.args.has("note"));
}

static void test_every_rejection_names_the_offender()
{
    Rig r;
    CHECK_EQ(refused(r, ""), "empty command");
    CHECK_EQ(refused(r, "fly 3"), "unknown command 'fly' — see help");
    r.svc.command("take start", {}, "", {});
    r.svc.command("take stop", {}, "", {});
    CHECK_EQ(refused(r, "take strat"), "unknown command 'take strat' — there is take start, take stop");
    const std::string usage = " — usage: go <bpm> [mode=internal|midi] [note=<text>] [--fast]";
    CHECK_EQ(refused(r, "go"), "missing <bpm>" + usage);
    CHECK_EQ(refused(r, "go abc"), "bpm: 'abc' is not a number");
    CHECK_EQ(refused(r, "go nan"), "bpm: 'nan' is not a number");
    CHECK_EQ(refused(r, "go 1e999"), "bpm: '1e999' is not a number");
    CHECK_EQ(refused(r, "go 12x"), "bpm: '12x' is not a number");
    CHECK_EQ(refused(r, "go 500"), "bpm: '500' is outside 20 to 300 bpm");
    CHECK_EQ(refused(r, "go 120 mode=usb"), "mode: 'usb' is not one of internal|midi");
    CHECK_EQ(refused(r, "go 120 mdoe=midi"), "unknown key 'mdoe' — keys: mode, note");
    CHECK_EQ(refused(r, "go 120 --slow"), "unknown flag '--slow'" + usage);
    CHECK_EQ(refused(r, "go 120 130"), "unexpected argument '130'" + usage);
    CHECK_EQ(refused(r, "go 120 mode=midi mode=midi"), "'mode' is given twice");
    CHECK_EQ(refused(r, "go 120 note=\"open"), "a quote is not closed");
    CHECK_EQ(refused(r, "open file=x"), "unknown key 'file' — usage: open <path>");
    CHECK_EQ(refused(r, "big 1.5"), "n: '1.5' is not a whole number");
    CHECK_EQ(refused(r, "big 99999999999999999999"), "n: '99999999999999999999' is not a whole number");
    CHECK_EQ(refused(r, "set"), "nothing to set — usage: set <key>=<value> ...");
    CHECK_EQ(refused(r, "set gain"), "expected key=value, got 'gain'");
    CHECK_EQ(refused(r, "set gian=3"), "unknown key 'gian' — keys: gain, source, mute, label");
    CHECK_EQ(refused(r, "set mute=maybe"), "mute: 'maybe' is not true|false");
    CHECK_EQ(refused(r, "set gain=13"), "gain: '13' is outside -60 to 12 dB");
    CHECK_EQ(refused(r, "set source=usb"), "source: 'usb' is not one of mic|line");
    CHECK_EQ(refused(r, "set gain="), "gain: '' is not a number");
}

static void test_numbers()
{
    CHECK_EQ(Value(100000).text, "100000");
    CHECK_EQ(Value(100000.0).text, "100000");
    CHECK_EQ(Value(0.1).text, "0.1");
    CHECK_EQ(Value(-0.0).text, "0");
    CHECK_EQ(Value(true).text, "true");
    CHECK_EQ(Value(std::numeric_limits<int64_t>::max()).text, "9223372036854775807");
    for (double v : {1e-9, 1.0 / 3, 6.02e23, 123456789.125, -2.5})
    {
        std::string out, e;
        CHECK(checkValue(number("x"), Value(v).text, out, e) && std::strtod(out.c_str(), nullptr) == v);
    }
}

static void test_records_and_events()
{
    Record r;
    CHECK(parseRecord("device id=1 name=\"Big Mic\" load=0.5", r));
    CHECK_EQ(r.name, "device");
    CHECK_EQ(r.text("name"), "Big Mic");
    CHECK(r.number("load") == 0.5 && r.number("none", 7) == 7);
    CHECK_EQ(formatRecord(r), "device id=1 name=\"Big Mic\" load=0.5");
    CHECK(parseRecord("tempo=120", r) && r.name.empty() && r.number("tempo") == 120);
    CHECK(!parseRecord("", r) && !parseRecord("a b", r));

    Rig rig;
    Event e;
    std::string err;
    CHECK(makeEvent(rig.svc.spec(), "tick", {{"why", "a b"}, {"n", 3}}, e, err));
    CHECK_EQ(formatRecord(e), "tick n=3 why=\"a b\"");   // the order of the table
    CHECK(!makeEvent(rig.svc.spec(), "tock", {}, e, err));
    CHECK_EQ(err, "undeclared event 'tock'");
    CHECK(!makeEvent(rig.svc.spec(), "tick", {}, e, err));
    CHECK_EQ(err, "event 'tick' needs the field 'n'");
    CHECK(!makeEvent(rig.svc.spec(), "tick", {{"n", 1}, {"m", 1}}, e, err));
    CHECK_EQ(err, "event 'tick' has no field 'm'");
    CHECK(!makeEvent(rig.svc.spec(), "tick", {{"n", "x"}}, e, err));
    CHECK_EQ(err, "event 'tick' n: 'x' is not a whole number");
}

static void test_wire()
{
    const std::vector<std::string> nasty = {"ok", "error: no", "error:", "[evt] tick n=1", "\\", "\\ok", "", "plain", "okay"};
    std::vector<std::string> back;
    std::istringstream in(encodeReply(nasty, true, ""));
    int ends = 0;
    for (std::string l; std::getline(in, l);)
    {
        std::string content;
        const WireLine k = decodeLine(l, content);
        CHECK(k == WireLine::Payload || k == WireLine::Ok);
        if (k == WireLine::Payload) back.push_back(content); else ++ends;
    }
    CHECK(back == nasty && ends == 1);
    std::string c;
    CHECK_EQ(encodeReply({}, false, "two\nlines"), "error: two lines\n");
    CHECK(decodeLine("error: x", c) == WireLine::Error && c == "x");
    CHECK(decodeLine("[evt] tick n=1", c) == WireLine::Event && c == "tick n=1");
}

static void test_bad_tables_are_found()
{
    Spec s;
    s.name = "x";
    s.commands = {{"a", {text("p").optional(), text("q")}, "", false, false}, {"a", {}, "", false, false}, {"b", {text("p").many(), text("q")}, "", false, false}};
    s.settings = {number("g").range(0, 1).def(5), text("n"), choice("c", {}).def("")};
    s.model = {number("g")};
    std::string all;
    for (const std::string &b : checkSpec(s)) all += b + "\n";
    for (const char *want : {"command 'a' argument 'q': required after an optional one", "command 'a': declared twice",
                             "command 'b' argument 'q': comes after one that takes every word", "key 'g': declared twice",
                             "key default g: '5' is outside 0 to 1", "key 'n': a settable key needs a default", "key 'c': a choice with no legal values"})
        CHECK(all.find(want) != std::string::npos);
    CHECK(checkSpec(Rig().svc.spec()).empty());
}

int main()
{
    test_round_trip();
    test_every_rejection_names_the_offender();
    test_numbers();
    test_records_and_events();
    test_wire();
    test_bad_tables_are_found();
    return finish();
}
