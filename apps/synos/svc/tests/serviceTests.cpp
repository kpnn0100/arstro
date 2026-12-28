#include "Check.h"
#include <set>
#include <thread>
using namespace arstro::svc;

static void test_standard_commands()
{
    Rig r;
    CHECK_EQ(r.svc.run("ping").text(), "pong\n");
    CHECK_EQ(r.svc.run("version").text(), "synos-rig 1.2\n");
    CHECK(r.svc.run("help").text().find("go <bpm> [mode=internal|midi] [note=<text>] [--fast]  — Go.\n") != std::string::npos);
    CHECK_EQ(r.svc.run("get gain").text(), "gain=0\n");
    CHECK_EQ(r.svc.run("get rate").text(), "rate=48000\n");
    CHECK_EQ(r.svc.run("get device").text(), "device id=1 name=\"Big Mic\" load=0.5\ndevice id=2 name=x load=1\n");
    CHECK_EQ(r.svc.run("get gian").error, "unknown key 'gian' — keys: lastError, position, rate, gain, source, mute, label, device");
    CHECK_EQ(r.svc.run("watch").error, "watch needs a connection to the socket");
    CHECK_EQ(r.svc.run("api").text(), apiMarkdown(r.svc.spec()));
    CHECK_EQ(r.svc.run("api --json").text(), apiJson(r.svc.spec()));
}

static void test_state_is_stable()
{
    Rig r;
    const std::string a = r.svc.run("state").text();
    CHECK_EQ(a, "lastError=\"\"\nrate=48000\ndevice id=1 name=\"Big Mic\"\ndevice id=2 name=x\n"
                "setting gain=0\nsetting source=mic\nsetting mute=false\nsetting label=\"\"\n");
    CHECK_EQ(r.svc.run("state").text(), a);
    const std::string full = r.svc.run("state --full").text();
    CHECK(full.find("position=1\n") != std::string::npos && full.find("load=0.5") != std::string::npos);
    CHECK(r.svc.run("state --full").text() != full);
}

static void test_set_is_all_or_nothing()
{
    Rig r;
    std::string asked;
    bool agree = true;
    r.svc.onSet([&](const Args &a, std::string &e) {
        for (const auto &p : a.given) asked += p.first + "=" + p.second + ";";
        CHECK(r.svc.number("gain") != 6);  // nothing has changed yet
        if (!agree) e = "not now";
        return agree;
    });
    CHECK(!r.svc.run("set gain=3 source=line mute=perhaps").ok);
    CHECK(!r.svc.run("set gain=3 nope=1").ok);
    CHECK(r.svc.number("gain") == 0 && r.svc.text("source") == "mic" && asked.empty());
    CHECK(!r.saw("setting.changed"));

    agree = false;
    CHECK_EQ(r.svc.run("set gain=3 mute=on").error, "not now");
    CHECK(r.svc.number("gain") == 0 && !r.svc.flag("mute") && !r.saw("setting.changed"));

    agree = true;
    asked.clear();
    CHECK(r.svc.run("set gain=6 source=mic mute=on").ok);
    CHECK_EQ(asked, "gain=6;mute=true;");   // source did not change
    CHECK(r.svc.number("gain") == 6 && r.svc.flag("mute"));
    CHECK(r.saw("setting.changed key=gain value=6") && r.saw("setting.changed key=mute value=true") && !r.saw("setting.changed key=source"));
    std::string e;
    CHECK(!r.svc.set({{"gain", 99}}, e) && e == "gain: '99' is outside -60 to 12 dB");
}

static void test_a_rejection_leaves_three_traces()
{
    Rig r;
    const Result bad = r.svc.run("go fast");
    CHECK(!bad.ok);
    CHECK_EQ(bad.error, "bpm: 'fast' is not a number");
    CHECK(r.saw("rejected line=\"go fast\" message=\"bpm: 'fast' is not a number\""));
    CHECK_EQ(r.svc.lastError(), bad.error);
    r.svc.run("state");
    r.svc.run("echo x");
    CHECK_EQ(r.svc.run("get lastError").text(), "lastError=\"bpm: 'fast' is not a number\"\n");  // reading does not clear it
    CHECK(r.svc.run("go 100").ok);
    CHECK_EQ(r.svc.lastError(), "");
    CHECK_EQ(r.svc.run("open x").error, "cannot open x");   // the handler's own refusal is no different
    CHECK_EQ(r.svc.lastError(), "cannot open x");
    r.svc.command("throws", {}, "", [](const Args &, Reply &) { throw std::runtime_error("boom"); });
    CHECK_EQ(r.svc.run("throws").error, "internal error: boom");
}

static void test_the_authors_mistakes_are_reported()
{
    Rig r;
    r.svc.emit("tock");
    CHECK(r.saw("error message=\"undeclared event 'tock'\""));
    r.svc.field(integer("broken"), [] { return "abc"; });
    r.events.clear();
    r.svc.run("state");
    r.svc.run("state");
    CHECK(r.events.size() == 1 && r.saw("error message=\"model: broken: 'abc' is not a whole number\""));   // once, not per poll

    Rig dup;
    dup.svc.command("set", {}, "Mine.", {});
    std::string e;
    CHECK(!dup.svc.start(e));
    CHECK(e.find("command 'set': declared twice") != std::string::npos);
}

static void test_the_document_lists_exactly_what_is_declared()
{
    Rig r;
    const std::string md = apiMarkdown(r.svc.spec()), js = apiJson(r.svc.spec());
    // Read the names back out of both forms and compare with the table, both ways.
    std::set<std::string> want, inMd, inJs;
    for (const CommandSpec &c : r.svc.spec().commands) want.insert(c.name);
    std::istringstream in(md);
    bool commands = false;
    for (std::string l; std::getline(in, l);)
    {
        if (l.rfind("#", 0) == 0) commands = l == "## Commands";
        if (commands && l.rfind("| `", 0) == 0) inMd.insert(l.substr(3, l.find('`', 3) - 3));
    }
    const std::string row = "\n    {\"name\": \"";
    const size_t to = js.find("\"events\"");
    for (size_t at = js.find("\"commands\""); (at = js.find(row, at)) < to; at += row.size())
        inJs.insert(js.substr(at + row.size(), js.find('"', at + row.size()) - at - row.size()));
    CHECK(want.size() == 14 && inMd == want && inJs == want);
    for (const EventSpec &e : r.svc.spec().events) CHECK(md.find("| `" + e.name + "` |") != std::string::npos && js.find("\"name\": \"" + e.name + "\"") != std::string::npos);
    for (const Field &f : r.svc.spec().settings) CHECK(md.find("| `" + f.name + "` |") != std::string::npos && js.find("\"key\": \"" + f.name + "\"") != std::string::npos);
    CHECK(md.find("only `--full`") != std::string::npos);
    CHECK(md.find("internal\\|midi") != std::string::npos);   // a bare | would break the table
}

static void test_posts_ticks_and_fds()
{
    Rig r;
    int ticks = 0, order = 0, got = 0;
    bool home = true;
    const std::thread::id me = std::this_thread::get_id();
    r.svc.every(5, [&] { ++ticks; });
    std::vector<std::thread> workers;
    for (int w = 0; w < 4; ++w)
        workers.emplace_back([&] { for (int i = 0; i < 250; ++i) r.svc.post([&] { ++got; home = home && std::this_thread::get_id() == me; }); });
    workers.emplace_back([&] { r.svc.post("tick", {{"n", 77}}); });
    r.svc.post([&] { order = order * 10 + 1; });
    r.svc.post([&] { order = order * 10 + 2; });

    int p[2], bytes = 0;
    CHECK(::pipe(p) == 0);
    r.svc.addFd(p[0], POLLIN, [&](short) { char c; bytes += (int)::read(p[0], &c, 1); r.svc.removeFd(p[0]); });
    CHECK(::write(p[1], "ab", 2) == 2);

    const double until = nowMs() + 5000;
    while ((got < 1000 || ticks < 5 || !r.saw("tick n=77")) && nowMs() < until) r.svc.step(50);
    for (std::thread &t : workers) t.join();
    CHECK(got == 1000 && home && order == 12 && ticks >= 5 && r.saw("tick n=77"));
    CHECK(bytes == 1);   // removed inside its own callback
    CHECK(r.svc.fds().size() == 2 && r.svc.timeoutMs() >= 0 && r.svc.timeoutMs() <= 5);
    ::close(p[0]);
    ::close(p[1]);
    std::thread t([&] { r.svc.stop(); });
    r.svc.serve(false);
    t.join();
    CHECK(!r.svc.step(0));
}

int main()
{
    test_standard_commands();
    test_state_is_stable();
    test_set_is_all_or_nothing();
    test_a_rejection_leaves_three_traces();
    test_the_authors_mistakes_are_reported();
    test_the_document_lists_exactly_what_is_declared();
    test_posts_ticks_and_fds();
    return finish();
}
